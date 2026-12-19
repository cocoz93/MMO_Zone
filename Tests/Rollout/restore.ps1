#requires -Version 7
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$TestRoot,
    [switch]$Outage,
    [ValidateRange(1025,65535)][int]$Port=45322,
    [string]$MySQLHome='C:\Program Files\MySQL\MySQL Server 8.0'
)
# 전용 시험 DB의 두 스키마만 백업한다. 운영 복원·잠금 해제에 사용하지 않는다.
$ErrorActionPreference='Stop'
$dd=(Resolve-Path -LiteralPath $TestRoot).Path
$repo=(Resolve-Path "$PSScriptRoot\..\..").Path
$bin="$MySQLHome\bin"
$local="$dd\local.ini"
$dir="$dd\restore-$([DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds())"
if($dd.StartsWith($repo,[StringComparison]::OrdinalIgnoreCase) -or $dd -match '[\s;]' -or $Port -eq 3306 -or
    (Get-NetTCPConnection -LocalPort $Port -State Listen -ErrorAction SilentlyContinue)){throw '별도의 시험 경로와 포트가 필요합니다.'}
function Test-CloneOwner {
    if(!(Test-Path "$dir\pid") -or $server.HasExited){return $false}
    $ownerId=[int](Get-Content "$dir\pid")
    # Windows용 MySQL은 감시 프로세스와 리스너 프로세스를 나눠 실행할 수 있다.
    if($ownerId -ne $server.Id){
        $worker=Get-CimInstance Win32_Process -Filter "ProcessId=$ownerId"
        if(!$worker -or $worker.ParentProcessId -ne $server.Id -or $worker.ExecutablePath -ne "$bin\mysqld.exe"){return $false}
    }
    return [bool](netstat.exe -ano -p TCP | Select-String -Quiet "^\s*TCP\s+127\.0\.0\.1:$Port\s+\S+\s+LISTENING\s+$ownerId\s*$")
}
function Start-RestoreClone {
    $launch=@('--no-defaults',"""--basedir=$MySQLHome""","--datadir=$data","--port=$Port",'--bind-address=127.0.0.1','--mysqlx=OFF',"--pid-file=$dir\pid","--log-error=$dir\clone.log",'--innodb-buffer-pool-size=128M','--max-connections=250','--skip-log-bin')
    if(Test-Path -LiteralPath $init){$launch+="--init-file=$init"}
    $script:server=Start-Process -FilePath "$bin\mysqld.exe" -ArgumentList $launch -WindowStyle Hidden -PassThru
    $env:MYSQL_TCP_PORT=[string]$Port
    for($i=0;$i -lt 80;$i++){
        if($server.HasExited){throw '복원 DB 시작 실패'}
        if(Test-CloneOwner){break}
        Start-Sleep -Milliseconds 250
    }
    if(!(Test-CloneOwner)){throw '복원 프로세스 불일치'}
    $target=& "$bin\mysql.exe" @argsDB -N -B -r -e "SELECT @@port,@@datadir"
    if($LASTEXITCODE -or $target -ne ($Port.ToString()+[char]9+$data+'\')){throw '복원 대상 불일치'}
}
$server=$null
$init=$null
$prior=@{}
foreach($key in 'PATH','NODE_PATH','ROLL_TEST_DIR','ROLL_RESTORE_DIR','MYSQL_TEST_LOGIN_FILE','MYSQL_PWD','MYSQL_HOST','MYSQL_TCP_PORT','ROLL_GRACE_MS','MMO_ROLLING','MMO_TEST_LOOPBACK','MMO_DB_FAULT','ROLL_CLEAR','ROLL_RESPAWN'){
    $prior[$key]=[Environment]::GetEnvironmentVariable($key)
}
Push-Location $repo
try{
    $env:MYSQL_TEST_LOGIN_FILE="$dd\empty.cnf"
    $source=& "$bin\mysql.exe" "--defaults-file=$local" -N -B -r gamedb_test -e "SELECT @@port,@@datadir"
    if($LASTEXITCODE){throw '원본 시험 DB 확인 실패'}
    $p,$d=$source -split "\t"
    if([int]$p -le 1024 -or [int]$p -in 3306,$Port -or [IO.Path]::TrimEndingDirectorySeparator($d) -ne "$dd\data"){throw '원본 시험 경로와 포트 불일치'}
    $env:MYSQL_HOST='127.0.0.1'
    $env:MYSQL_TCP_PORT=$p
    $env:MYSQL_PWD=((Get-Content -LiteralPath $local|Where-Object {$_ -cmatch '^password='}) -split '=',2)[1]
    if($env:MYSQL_PWD -cnotmatch '^[a-zA-Z0-9_]+$'){throw '시험용 설정 확인 필요'}
    $env:Path="$MySQLHome\lib;$bin;$env:Path"
    $env:NODE_PATH="$repo\Tools\Rollout\node_modules"
    $env:ROLL_TEST_DIR=$dd
    $env:ROLL_RESTORE_DIR=$dir
    $env:MMO_TEST_LOOPBACK='1'
    $env:MMO_ROLLING=$env:MMO_DB_FAULT=$env:ROLL_GRACE_MS=$env:ROLL_CLEAR=$env:ROLL_RESPAWN=$null
    New-Item -ItemType Directory -Path $dir | Out-Null
    Write-Output "restore $dir"
    node Tests/Rollout/restore.cjs seed
    if($LASTEXITCODE){throw '점검 직전 거래 시험 실패'}
    & "$bin\mysqldump.exe" "--defaults-file=$local" --single-transaction --skip-lock-tables --set-gtid-purged=OFF --no-tablespaces --skip-add-drop-table "--result-file=$dir\snapshot.sql" --databases accountdb_test gamedb_test
    if($LASTEXITCODE -or !(Get-Item "$dir\snapshot.sql").Length){throw '시험 백업 실패'}
    $data="$dir\data"
    & "$bin\mysqld.exe" --no-defaults "--basedir=$MySQLHome" "--datadir=$data" "--log-error=$dir\setup.log" --initialize-insecure
    if($LASTEXITCODE){throw '별도 데이터 폴더 준비 실패'}
    $init="$dir\setup.ini"
    $lines=@("ALTER USER 'root'@'localhost' IDENTIFIED BY '$env:MYSQL_PWD';")
    foreach($role in 'account_server','character_server','game_server'){
        $lines+="CREATE USER '$role'@'localhost' IDENTIFIED BY '$env:MYSQL_PWD';"
        foreach($db in 'gamedb_test','accountdb_test'){$lines+="GRANT ALL ON $db.* TO '$role'@'localhost';"}
    }
    Set-Content -LiteralPath $init -Encoding ascii -Value $lines
    $argsDB=@('--no-defaults','--user=root','--host=127.0.0.1',"--port=$Port")
    Start-RestoreClone
    Remove-Item -LiteralPath $init
    & "$bin\mysql.exe" @argsDB --default-character-set=utf8mb4 -e "source $($dir.Replace('\','/'))/snapshot.sql"
    if($LASTEXITCODE){throw '복원 실패'}
    node Tests/Rollout/restore.cjs verify
    if($LASTEXITCODE){throw '복구 검증 실패'}
    if($Outage){
        if(!(Test-CloneOwner)){throw '사본 종료 대상 불일치'}
        node Tests/Rollout/outage.cjs interrupt (Get-Content "$dir\pid")
        if($LASTEXITCODE -or !$server.WaitForExit(20000)){throw '사본 DB 단절 검증 실패'}
        Start-RestoreClone
        node Tests/Rollout/outage.cjs confirm (Get-Content "$dir\pid")
        if($LASTEXITCODE){throw '사본 재기동 후 점검 유지 검증 실패'}
    }
}finally{
    if($server -and !$server.HasExited){
        if(Test-CloneOwner){
            & "$bin\mysqladmin.exe" @argsDB shutdown
        }
        if(!$server.WaitForExit(10000)){$server.Kill();$server.WaitForExit()}
    }
    if($init -and (Test-Path -LiteralPath $init)){Remove-Item -LiteralPath $init}
    foreach($key in $prior.Keys){[Environment]::SetEnvironmentVariable($key,$prior[$key])}
    Pop-Location
}
