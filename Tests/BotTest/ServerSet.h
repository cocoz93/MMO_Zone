#pragma once
// 봇 테스트 공용 — 격리 폴더의 서버 띄우기·준비 대기·지표 읽기·기동 거부 판정
#include <chrono>
#include <cstdlib>
#include <map>
#include <string>
#include <thread>
#include <vector>

#include "Process.h"
#include "Sandbox.h"
#include "TestHelp.h"

namespace BotTest
{
    using Metrics = std::map<std::string, double>;

    // /metrics 본문 → 이름(라벨 포함) : 값
    inline Metrics ParseMetrics(const std::string& response)
    {
        Metrics out;
        const size_t bodyAt = response.find("\r\n\r\n");
        if (bodyAt == std::string::npos)
            return out;
        size_t pos = bodyAt + 4;
        while (pos < response.size())
        {
            size_t end = response.find('\n', pos);
            if (end == std::string::npos)
                end = response.size();
            std::string line = response.substr(pos, end - pos);
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (!line.empty() && line[0] != '#')
            {
                const size_t sp = line.rfind(' ');
                if (sp != std::string::npos)
                    out[line.substr(0, sp)] = std::atof(line.c_str() + sp + 1);
            }
            pos = end + 1;
        }
        return out;
    }

    class ServerSet
    {
    public:
        explicit ServerSet(Sandbox& sb) : _sb(sb)
        {
            // 지표를 소켓으로 읽는다 — 봇보다 먼저 쓰이므로 여기서도 켠다(안 켜면 socket() 이 실패해 「안 뜸」으로 보인다)
            static const bool started = Platform::SocketStartup();
            (void)started;
        }
        ServerSet(const ServerSet&) = delete;
        ServerSet& operator=(const ServerSet&) = delete;
        ~ServerSet()
        {
            // 다 죽이고 하나하나 끝날 때까지 기다린다 — 덜 끝난 프로세스가 DLL 을 쥐고 있으면
            //   격리 폴더 지우기가 중간에 멈춘다(12-10 통과 런 5번 모두 37개 중 23개가 남았다)
            ::TerminateJobObject(_job.Handle(), 1);
            for (auto& p : _procs)
            {
                ::WaitForSingleObject(p.pi.hProcess, 5000);
                ::CloseHandle(p.pi.hThread);
                ::CloseHandle(p.pi.hProcess);
            }
        }

        // 띄우고 /metrics 가 답할 때까지 기다린다. 시한 안에 안 뜨면 false(로그는 격리 폴더에 남는다)
        //   name = 같은 exe 를 둘 띄울 때 가르는 이름(둘째 존 서버 「zone2」) — Alive · Kill · Log 에 이 이름을 준다. 비우면 exe 이름
        bool Start(const std::string& exe, int monitorPort, int readyMs = 20000, const std::string& args = "", const std::string& name = "")
        {
            Proc p;
            p.exe = name.empty() ? exe : name;
            p.log = NextLog(p.exe, ".log");
            if (!Launch((_sb.Bin() / exe).wstring(), Widen(args), _sb.Bin().wstring(), p.log, _job.Handle(), p.pi))
                return false;
            _procs.push_back(p);
            return TestHelp::WaitUntil([&] { return !Read(monitorPort).empty() || !Alive(p.exe); }, readyMs) && Alive(p.exe);
        }

        // 기동 거부를 기대 결과로 — 시한 안에 스스로 끝나고(/metrics 도 안 뜨고) 끝값이 0 이 아니면 true
        bool ExpectBootFail(const std::string& exe, int monitorPort, int waitMs, DWORD& exitCode)
        {
            Proc p;
            p.exe = exe;
            p.log = NextLog(exe, ".bootfail.log");
            exitCode = static_cast<DWORD>(-1);
            if (!Launch((_sb.Bin() / exe).wstring(), L"", _sb.Bin().wstring(), p.log, _job.Handle(), p.pi))
                return false;
            _procs.push_back(p);
            bool sawMetrics = false;
            const bool ended = TestHelp::WaitUntil([&] {
                if (!Read(monitorPort).empty())
                    sawMetrics = true;
                return ::WaitForSingleObject(p.pi.hProcess, 0) == WAIT_OBJECT_0;
            }, waitMs);
            if (ended)
                ::GetExitCodeProcess(p.pi.hProcess, &exitCode);
            return ended && !sawMetrics && exitCode != 0;
        }

        Metrics Read(int monitorPort) const
        {
            return ParseMetrics(TestHelp::HttpGet("127.0.0.1", monitorPort, "/metrics"));
        }

        double Metric(int monitorPort, const std::string& key, double fallback = -1) const
        {
            const Metrics m = Read(monitorPort);
            const auto it = m.find(key);
            return it == m.end() ? fallback : it->second;
        }

        // 이름 + 라벨 여럿({…})을 다 더한 값 — 라벨로 갈린 카운터를 한 수로 본다. 하나도 없으면 fallback
        double MetricSum(int monitorPort, const std::string& name, double fallback = -1) const
        {
            const Metrics m = Read(monitorPort);
            double sum = 0;
            bool any = false;
            for (const auto& [k, v] : m)
            {
                if (k == name || k.compare(0, name.size() + 1, name + "{") == 0)
                {
                    sum += v;
                    any = true;
                }
            }
            return any ? sum : fallback;
        }

        // 강제 종료 — 저장할 틈 없이 죽는 경우(정전·작업 관리자)를 흉내 낸다
        bool Kill(const std::string& exe)
        {
            const Proc* p = Last(exe);
            if (!p)
                return false;
            ::TerminateProcess(p->pi.hProcess, 9);
            return ::WaitForSingleObject(p->pi.hProcess, 5000) == WAIT_OBJECT_0;
        }

        // 같은 exe 를 다시 띄웠으면 마지막 것을 본다
        bool Alive(const std::string& exe) const
        {
            const Proc* p = Last(exe);
            return p && ::WaitForSingleObject(p->pi.hProcess, 0) == WAIT_TIMEOUT;
        }

        std::string Log(const std::string& exe) const
        {
            const Proc* p = Last(exe);
            return p ? ReadBytes(fs::path(p->log)) : std::string{};
        }

    private:
        struct Proc
        {
            std::string exe;
            std::wstring log;
            PROCESS_INFORMATION pi{};
        };

        const Proc* Last(const std::string& exe) const
        {
            for (auto it = _procs.rbegin(); it != _procs.rend(); ++it)
                if (it->exe == exe)
                    return &*it;
            return nullptr;
        }

        // 로그 파일 이름 — 다시 띄우면 앞 로그를 덮지 않게 번호를 붙인다(MMOServer.exe.1.log …)
        std::wstring NextLog(const std::string& exe, const char* tag) const
        {
            int n = 0;
            for (const auto& p : _procs)
                if (p.exe == exe)
                    ++n;
            return (_sb.Root() / (exe + (n ? "." + std::to_string(n) : std::string{}) + tag)).wstring();
        }

        Sandbox& _sb;
        Job _job;
        std::vector<Proc> _procs;
    };
}
