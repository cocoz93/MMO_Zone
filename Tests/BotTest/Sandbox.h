#pragma once
// 봇 테스트 공용 — 격리 폴더. Run/bin 원본을 안 건드리고 임시 폴더에 복사해 다른 포트로 띄운다
//   왜: 원본을 바꿔치기·복원하던 JS 테스트는 중간에 죽으면 흔적이 남아 뒤 테스트가 연쇄로 실패했다(12-09 4건)
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <WinSock2.h>   // Windows.h 보다 먼저 — 거꾸로면 옛 winsock.h 와 겹쳐 재정의 오류
#include <Windows.h>

#ifndef BOTTEST_RUNBIN
#error "BOTTEST_RUNBIN(원본 Run/bin 경로)을 CMake 가 넣어 줘야 한다"
#endif

namespace BotTest
{
    namespace fs = std::filesystem;

    inline std::string ReadBytes(const fs::path& p)
    {
        std::ifstream f(p, std::ios::binary);
        return { std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>() };
    }

    inline bool WriteBytes(const fs::path& p, const std::string& s)
    {
        std::ofstream f(p, std::ios::binary | std::ios::trunc);
        f.write(s.data(), static_cast<std::streamsize>(s.size()));
        return static_cast<bool>(f);
    }

    // [section] 안의 key=값 줄에서 값만 바꾼다 — 바이트 그대로(글자 변환 없음).
    //   런타임 INI 는 CP949 무BOM 이어야 해서(폴더 CLAUDE.md), 읽고 다시 쓰는 동안 한글 주석을 안 건드린다
    inline bool SetIniValue(std::string& text, const std::string& section, const std::string& key, const std::string& value)
    {
        std::string current;
        size_t pos = 0;
        while (pos < text.size())
        {
            size_t end = text.find('\n', pos);
            if (end == std::string::npos)
                end = text.size();
            size_t lineEnd = end;
            if (lineEnd > pos && text[lineEnd - 1] == '\r')
                --lineEnd;
            size_t s = pos;
            while (s < lineEnd && (text[s] == ' ' || text[s] == '\t'))
                ++s;
            if (s < lineEnd && text[s] == '[')
            {
                const size_t close = text.find(']', s);
                if (close != std::string::npos && close < lineEnd)
                    current = text.substr(s + 1, close - s - 1);
            }
            else if (current == section && text.compare(s, key.size(), key) == 0)
            {
                size_t e = s + key.size();
                while (e < lineEnd && (text[e] == ' ' || text[e] == '\t'))
                    ++e;
                if (e < lineEnd && text[e] == '=')
                {
                    text.replace(e + 1, lineEnd - (e + 1), value);
                    return true;
                }
            }
            pos = end + 1;
        }
        return false;
    }

    // 포트 한 벌 — 열네 개를 붙은 번호로 받는다(묶음 시작 + 0~13 · 11 은 더미 클라 감시 포트 · 12·13 은 둘째 존 서버). 원래 포트(6000~9096)와 안 겹치고
    //   윈도 동적 포트(49152~)보다 아래다. 묶음은 pid 로 고르고, 하나라도 못 열면 다음 묶음으로 간다
    //   — 다른 서버가 쓰는 포트(12-09 z2_zone_link 의 6301)와 윈도가 막아 둔 구간(netsh … excludedportrange)을 피한다
    struct Ports
    {
        int zone, zoneMon, chr, chrMon, acc, accMon, world, worldMon, accLink, chrLink, worldLink, dummyMon, zone2, zone2Mon;
    };

    constexpr int PORT_BASE = 30000;
    constexpr int PORT_STRIDE = 16;   // 한 묶음 열네 개 + 여유
    constexpr int PORT_SLOTS = 900;   // 30000 + 899 × 16 + 13 = 44397 < 49152

    // 지금 이 포트를 열 수 있나
    inline bool PortFree(int port)
    {
        const SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET)
            return false;
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(static_cast<u_short>(port));
        a.sin_addr.s_addr = htonl(INADDR_ANY);
        const bool ok = ::bind(s, reinterpret_cast<const sockaddr*>(&a), sizeof(a)) == 0;
        ::closesocket(s);
        return ok;
    }

    class Sandbox
    {
    public:
        explicit Sandbox(const std::string& name)
        {
            const DWORD pid = ::GetCurrentProcessId();
            WSADATA wsa;
            ::WSAStartup(MAKEWORD(2, 2), &wsa);   // 포트 검사에 소켓이 필요하다. 짝 정리는 프로세스 끝에 맡긴다
            bool found = false;
            for (int i = 0; i < PORT_SLOTS && !found; ++i)
            {
                const int b = PORT_BASE + static_cast<int>((pid + static_cast<DWORD>(i)) % PORT_SLOTS) * PORT_STRIDE;
                found = true;
                for (int k = 0; k <= 13 && found; ++k)
                    found = PortFree(b + k);
                if (found)
                    _ports = { b, b + 1, b + 2, b + 3, b + 4, b + 5, b + 6, b + 7, b + 8, b + 9, b + 10, b + 11, b + 12, b + 13 };
            }
            if (!found)
                _errors.push_back("빈 포트 묶음을 못 찾음");

            // 폴더는 테스트 이름마다 고정 — 서버가 모든 주소에 열려(IOCPServer.cpp INADDR_ANY) 윈도 방화벽이 exe 경로마다 묻는다.
            //   pid 를 붙였더니 매 실행 새 경로라 경고가 매번 떴다(12-10). 같은 테스트를 동시에 둘 돌리지 않는다(DB 행도 겹친다)
            _root = fs::temp_directory_path() / "bottest" / name;
            std::error_code ec;
            fs::remove_all(_root, ec);
            _bin = _root / "bin";
            fs::create_directories(_bin, ec);

            const fs::path src = fs::u8path(BOTTEST_RUNBIN);
            for (const auto& e : fs::directory_iterator(src))
            {
                if (!e.is_regular_file())
                    continue;
                const std::string ext = e.path().extension().string();
                if (ext == ".exe" || ext == ".dll" || ext == ".csv" || ext == ".ini")
                {
                    fs::copy_file(e.path(), _bin / e.path().filename(), fs::copy_options::overwrite_existing, ec);
                    if (ec)
                        _errors.push_back("복사 실패 " + e.path().filename().string() + " : " + ec.message());
                }
            }

            // 포트 · 시험 DB — 원래 서버와 안 겹치게, 진짜 DB 에 안 쓰게
            Ini("MMOServerConfig.ini", "Server", "Port", _ports.zone);
            Ini("MMOServerConfig.ini", "Server", "MonitorPort", _ports.zoneMon);
            Ini("MMOServerConfig.ini", "DB", "Database", "gamedb_test");
            // 둘째 존 서버(ZoneServerId=2) — 띄우는 시험만 띄운다(ServerSet::Start 의 --config). 안 띄워도 포트 · DB 는 맞춰 둔다
            Ini("MMOServerConfig.zone2.ini", "Server", "Port", _ports.zone2);
            Ini("MMOServerConfig.zone2.ini", "Server", "MonitorPort", _ports.zone2Mon);
            Ini("MMOServerConfig.zone2.ini", "DB", "Database", "gamedb_test");
            Ini("CharacterServerConfig.ini", "Server", "Port", _ports.chr);
            Ini("CharacterServerConfig.ini", "Server", "MonitorPort", _ports.chrMon);
            Ini("CharacterServerConfig.ini", "DB", "Database", "gamedb_test");
            Ini("AccountServerConfig.ini", "Server", "Port", _ports.acc);
            Ini("AccountServerConfig.ini", "Server", "MonitorPort", _ports.accMon);
            Ini("AccountServerConfig.ini", "DB", "Database", "accountdb_test");
            Ini("WorldServerConfig.ini", "Server", "Port", _ports.world);
            Ini("WorldServerConfig.ini", "Server", "MonitorPort", _ports.worldMon);
            Ini("ServerLink.ini", "Account", "InternalAddr", "127.0.0.1:" + std::to_string(_ports.accLink));
            Ini("ServerLink.ini", "Character", "InternalAddr", "127.0.0.1:" + std::to_string(_ports.chrLink));
            Ini("ServerLink.ini", "World", "InternalAddr", "127.0.0.1:" + std::to_string(_ports.worldLink));
        }

        // 통과면 지우고, 실패했거나 Keep() 했으면 로그를 보게 남긴다
        ~Sandbox()
        {
            if (_keep)
            {
                std::printf("[sandbox] 남김: %s\n", _root.string().c_str());
                return;
            }
            // 프로세스가 끝나도 파일 잠금이 잠깐 남을 수 있어 몇 번 다시 시도한다
            for (int i = 0; i < 30; ++i)
            {
                std::error_code ec;
                fs::remove_all(_root, ec);
                if (!fs::exists(_root, ec))
                    return;
                ::Sleep(100);
            }
            std::printf("[sandbox] 다 못 지움: %s\n", _root.string().c_str());
        }

        Sandbox(const Sandbox&) = delete;
        Sandbox& operator=(const Sandbox&) = delete;

        const fs::path& Bin() const { return _bin; }
        const fs::path& Root() const { return _root; }
        const Ports& P() const { return _ports; }
        const std::vector<std::string>& Errors() const { return _errors; }
        void Keep() { _keep = true; }

        // INI 한 칸 바꾸기 — 못 찾으면 오류로 쌓는다(조용히 기본값으로 떨어지지 않게)
        bool Ini(const std::string& file, const std::string& section, const std::string& key, const std::string& value)
        {
            const fs::path p = _bin / file;
            std::string text = ReadBytes(p);
            if (text.empty() || !SetIniValue(text, section, key, value) || !WriteBytes(p, text))
            {
                _errors.push_back("INI 못 고침 " + file + " [" + section + "] " + key);
                return false;
            }
            return true;
        }
        bool Ini(const std::string& file, const std::string& section, const std::string& key, int value)
        {
            return Ini(file, section, key, std::to_string(value));
        }

        // 테이블 바꿔 끼우기 — 격리 폴더 안의 사본만 바뀐다(테이블 검사 · 일부러 틀리기)
        std::string ReadTable(const std::string& csv) const { return ReadBytes(_bin / csv); }
        bool ReplaceTable(const std::string& csv, const std::string& content) { return WriteBytes(_bin / csv, content); }

    private:
        fs::path _root;
        fs::path _bin;
        Ports _ports{};
        std::vector<std::string> _errors;
        bool _keep = false;
    };
}
