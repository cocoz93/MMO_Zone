#pragma once
// 봇 테스트 공용 — 프로세스 띄우기. 서버는 잡 객체에 넣어 테스트가 어떻게 끝나든 같이 죽게 한다
#include <string>

#include <WinSock2.h>   // Windows.h 보다 먼저 — 거꾸로면 옛 winsock.h 와 겹쳐 재정의 오류
#include <Windows.h>

namespace BotTest
{
    inline std::wstring Widen(const std::string& s)
    {
        if (s.empty())
            return {};
        const int n = ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
        std::wstring w(static_cast<size_t>(n), L'\0');
        ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
        return w;
    }

    // 잡 객체 — 닫히면(테스트 프로세스가 끝나면) 안의 프로세스를 전부 죽인다. 고아 서버 0
    class Job
    {
    public:
        Job()
        {
            _h = ::CreateJobObjectW(nullptr, nullptr);
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
            info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            ::SetInformationJobObject(_h, JobObjectExtendedLimitInformation, &info, sizeof(info));
        }
        ~Job()
        {
            if (_h)
            {
                ::TerminateJobObject(_h, 1);
                // 다 죽을 때까지 잠깐 기다린다 — 바로 격리 폴더를 지우면 아직 쥔 파일 때문에 안 지워진다
                for (int i = 0; i < 100; ++i)
                {
                    JOBOBJECT_BASIC_ACCOUNTING_INFORMATION acc{};
                    if (!::QueryInformationJobObject(_h, JobObjectBasicAccountingInformation, &acc, sizeof(acc), nullptr) ||
                        acc.ActiveProcesses == 0)
                        break;
                    ::Sleep(30);
                }
                ::CloseHandle(_h);
            }
        }
        Job(const Job&) = delete;
        Job& operator=(const Job&) = delete;
        HANDLE Handle() const { return _h; }

    private:
        HANDLE _h = nullptr;
    };

    // 띄우기 — 표준 출력·오류를 logPath 로. 멈춘 채로 만들어 잡에 넣은 뒤 풀어서, 잡 밖에서 도는 순간이 없게
    inline bool Launch(const std::wstring& exe, const std::wstring& args, const std::wstring& cwd,
                       const std::wstring& logPath, HANDLE job, PROCESS_INFORMATION& out)
    {
        SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
        HANDLE log = ::CreateFileW(logPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                                   CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (log == INVALID_HANDLE_VALUE)
            return false;
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = nullptr;
        si.hStdOutput = log;
        si.hStdError = log;
        std::wstring cmd = L"\"" + exe + L"\"" + (args.empty() ? L"" : L" " + args);
        const BOOL ok = ::CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE,
                                         CREATE_SUSPENDED | CREATE_NO_WINDOW, nullptr, cwd.c_str(), &si, &out);
        ::CloseHandle(log);
        if (!ok)
            return false;
        if (job)
            ::AssignProcessToJobObject(job, out.hProcess);
        ::ResumeThread(out.hThread);
        return true;
    }

    // 짧은 도구 실행 — 표준 입력에 input 을 넣고 표준 출력을 모아 돌려준다(mysql 등). 시한 넘으면 죽인다
    inline std::string RunCapture(const std::wstring& exe, const std::wstring& args, const std::string& input,
                                  DWORD& exitCode, DWORD timeoutMs = 30000)
    {
        exitCode = static_cast<DWORD>(-1);
        SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
        HANDLE outR = nullptr, outW = nullptr, inR = nullptr, inW = nullptr;
        if (!::CreatePipe(&outR, &outW, &sa, 0) || !::CreatePipe(&inR, &inW, &sa, 0))
            return {};
        ::SetHandleInformation(outR, HANDLE_FLAG_INHERIT, 0);
        ::SetHandleInformation(inW, HANDLE_FLAG_INHERIT, 0);
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = inR;
        si.hStdOutput = outW;
        si.hStdError = outW;
        PROCESS_INFORMATION pi{};
        std::wstring cmd = L"\"" + exe + L"\"" + (args.empty() ? L"" : L" " + args);
        const BOOL ok = ::CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                                         nullptr, nullptr, &si, &pi);
        ::CloseHandle(outW);
        ::CloseHandle(inR);
        if (!ok)
        {
            ::CloseHandle(outR);
            ::CloseHandle(inW);
            return {};
        }
        DWORD written = 0;
        if (!input.empty())
            ::WriteFile(inW, input.data(), static_cast<DWORD>(input.size()), &written, nullptr);
        ::CloseHandle(inW);
        std::string result;
        char buf[4096];
        DWORD got = 0;
        while (::ReadFile(outR, buf, sizeof(buf), &got, nullptr) && got > 0)
            result.append(buf, got);
        ::CloseHandle(outR);
        if (::WaitForSingleObject(pi.hProcess, timeoutMs) != WAIT_OBJECT_0)
            ::TerminateProcess(pi.hProcess, 1);
        ::GetExitCodeProcess(pi.hProcess, &exitCode);
        ::CloseHandle(pi.hThread);
        ::CloseHandle(pi.hProcess);
        return result;
    }
}
