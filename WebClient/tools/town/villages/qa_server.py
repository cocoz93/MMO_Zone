from pathlib import Path
import configparser
import json
import os
import secrets
import shutil
import socket
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[4]
MYSQL = Path(os.environ.get("PROGRAMFILES", "C:/Program Files")) / "MySQL/MySQL Server 8.0/bin"
HIDDEN = subprocess.CREATE_NO_WINDOW


def allocate_ports():
    held = []
    try:
        for _ in range(4):
            sock = socket.socket()
            sock.bind(("127.0.0.1", 0))
            held.append(sock)
        return {name: s.getsockname()[1] for name, s in zip(("db", "game", "ws", "http"), held)}
    finally:
        for sock in held:
            sock.close()


def ready(process, port):
    for _ in range(300):
        if process.poll() is not None:
            raise RuntimeError(f"process exited {process.returncode} before opening {port}")
        try:
            with socket.create_connection(("127.0.0.1", port), 0.2):
                return
        except OSError:
            time.sleep(0.15)
    raise TimeoutError(f"port {port}")


def serve():
    if not (MYSQL / "mysqld.exe").is_file():
        raise FileNotFoundError(MYSQL / "mysqld.exe")
    work = Path(tempfile.mkdtemp(prefix="mmo-village-play-"))
    print("QA directory:", work, flush=True)
    binary = work / "bin"
    binary.mkdir()
    source = ROOT / "Run/bin"
    ports = allocate_ports()
    (work / "ports.json").write_text(json.dumps(ports))
    processes = []

    def spawn(command, label, cwd):
        with (work / (label + ".log")).open("ab") as log:
            process = subprocess.Popen(
                list(map(str, command)), cwd=cwd, stdout=log, stderr=subprocess.STDOUT, creationflags=HIDDEN
            )
        processes.append(process)
        return process

    def game_server():
        for file in source.glob("*.csv"):
            shutil.copy2(file, binary / file.name)
        game = spawn([binary / "MMOServer.exe"], "game", binary)
        ready(game, ports["game"])
        return game

    db_env = os.environ.copy()
    mysql = [
        str(MYSQL / "mysql.exe"),
        "--no-defaults",
        "--protocol=tcp",
        "--host=127.0.0.1",
        "--port=" + str(ports["db"]),
        "-u",
        "root",
    ]
    db_env.pop("MYSQL_PWD", None)
    try:
        for file in [source / "MMOServer.exe", *source.glob("*.dll")]:
            shutil.copy2(file, binary / file.name)
        datadir = "--datadir=" + str(work / "mysql-data")
        subprocess.run(
            [MYSQL / "mysqld.exe", "--no-defaults", "--initialize-insecure", datadir],
            check=True,
            cwd=work,
            creationflags=HIDDEN,
        )
        # Install an ephemeral local root password during server boot, before accepting QA connections.
        admin = secrets.token_hex(24)
        init = work / "bootstrap.sql"
        init.write_text("ALTER USER 'root'@'localhost' IDENTIFIED BY '" + admin + "';\n", encoding="ascii")
        db_env["MYSQL_PWD"] = admin
        db = spawn(
            [
                MYSQL / "mysqld.exe",
                "--no-defaults",
                datadir,
                "--bind-address=127.0.0.1",
                "--mysqlx=OFF",
                "--port=" + str(ports["db"]),
                "--innodb-buffer-pool-size=56M",
                "--init-file=" + str(init),
            ],
            "database",
            work,
        )
        ready(db, ports["db"])
        for file in (ROOT / "MMOServer/MMOServer/DB/schema.sql", ROOT / "AccountServer/DB/schema.sql"):
            subprocess.run(mysql, input=file.read_bytes(), check=True, env=db_env, creationflags=HIDDEN)
        init.unlink()
        password = secrets.token_hex(24)
        grant = (
            "CREATE USER 'village_qa'@'localhost' IDENTIFIED BY '" + password + "';"
            "GRANT ALL ON gamedb.* TO 'village_qa'@'localhost';GRANT ALL ON accountdb.* TO 'village_qa'@'localhost';"
        )
        subprocess.run(mysql, input=grant.encode(), env=db_env, check=True, creationflags=HIDDEN)
        cfg = configparser.ConfigParser(interpolation=None, inline_comment_prefixes=(";",))
        cfg.optionxform = str
        raw = (source / "MMOServerConfig.ini").read_bytes()
        try:
            settings = raw.decode("utf-8-sig")
        except UnicodeDecodeError:
            settings = raw.decode("cp949")
        cfg.read_string(settings)
        options = {
            "Server": {"Port": ports["game"], "MonitorEnabled": 0, "WorkerThreads": 2, "SendWorkers": 1},
            "Zone": {
                "AllowDevEnter": 1,
                "AllowDevAdmin": 0,
                "UseServerLink": 0,
                "PublicWsAddr": f"ws://127.0.0.1:{ports['ws']}",
            },
            "DB": {
                "Port": ports["db"],
                "User": "village_qa",
                "Host": "127.0.0.1",
                "Database": "gamedb",
                "PasswordFile": "qa.local.ini",
            },
        }
        for section, values in options.items():
            for k, v in values.items():
                cfg[section][k] = str(v)
        with (binary / "MMOServerConfig.ini").open("w", encoding="utf-8") as out:
            cfg.write(out, space_around_delimiters=False)
        (binary / "qa.local.ini").write_text("[DB]\nPassword=" + password + "\n", encoding="ascii")
        game = game_server()
        relay = spawn(
            ["node", "relay.js", "--ws", ports["ws"], "--server-port", ports["game"]],
            "relay",
            ROOT / "WebClient",
        )
        web = spawn(["node", "serve.js", "--port", ports["http"]], "http", ROOT / "WebClient")
        ready(relay, ports["ws"])
        ready(web, ports["http"])
        print("Ready. Create reload to load changed tables, or stop to end this instance.", flush=True)
        while not (work / "stop").exists():
            if (work / "reload").exists():
                game.terminate()
                game.wait()
                game = game_server()
                (work / "reload").unlink()
            if game.poll() is not None:
                raise RuntimeError("Game server exited; see game.log")
            time.sleep(0.25)
    finally:
        for process in reversed(processes):
            if process.poll() is None:
                if "db" in locals() and process == db:
                    subprocess.run(
                        mysql,
                        input=b"SHUTDOWN;",
                        env=db_env,
                        stdout=subprocess.DEVNULL,
                        stderr=subprocess.DEVNULL,
                        creationflags=HIDDEN,
                    )
                if process.poll() is None:
                    process.terminate()
                process.wait()


if __name__ == "__main__":
    serve()
