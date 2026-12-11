#pragma once
// 봇 테스트 공용 — 시험 DB. mysql.exe(로그인 경로 mmo_root)를 부르고 SQL 은 표준 입력으로 넣는다(따옴표 문제 없음)
//   _test 로 안 끝나는 DB 는 거부한다 — 일부 JS 테스트가 진짜 gamedb 에 쓰고 있었다(boss/db2s_lib.js:18)
#include <cstdlib>
#include <string>
#include <vector>

#include "Process.h"

namespace BotTest
{
    // 테스트 전용 캐릭터 번호 대역 — 개발용 입장은 2^31 이상이면서 명단 구간 [1조, 1000조) 밖이어야 한다
    //   (EntryHandler.h DEV_CHARACTER_ID_MIN · ROSTER_CHARACTER_ID_FIRST/END). 9000억대는 둘 다 맞는다.
    //   테스트마다 1000칸씩 나눠 다른 테스트·세션의 행과 안 겹치게
    inline int64_t TestCharacterId(int testNo, int n)
    {
        return 900000000000LL + static_cast<int64_t>(testNo) * 1000 + n;
    }

    class Db
    {
    public:
        Db()
        {
            // 경로를 바꾸려면 환경 변수 BOTTEST_MYSQL — 없으면 MySQL 8.0 기본 설치 자리
            wchar_t env[MAX_PATH]{};
            const DWORD n = ::GetEnvironmentVariableW(L"BOTTEST_MYSQL", env, MAX_PATH);
            _mysql = (n > 0 && n < MAX_PATH) ? std::wstring(env, n) : L"C:\\Program Files\\MySQL\\MySQL Server 8.0\\bin\\mysql.exe";
        }

        // mysql.exe 경로 — 기다리지 않고 따로 띄워야 하는 시험(잠금을 쥔 채 두는 연결)이 쓴다
        const std::wstring& Exe() const { return _mysql; }

        static bool IsTestDb(const std::string& db)
        {
            static const std::string tail = "_test";
            return db.size() > tail.size() && db.compare(db.size() - tail.size(), tail.size(), tail) == 0;
        }

        // 실행 — 성공이면 표준 출력(-N -B: 머리줄 없이 탭 구분), 실패면 ok=false 와 오류 문구
        std::string Run(const std::string& db, const std::string& sql, bool& ok) const
        {
            ok = false;
            if (!IsTestDb(db))
                return "시험 DB 가 아니라 거부: " + db;
            DWORD code = 0;
            const std::wstring args = L"--login-path=mmo_root --default-character-set=utf8mb4 -N -B " + Widen(db);
            std::string out = RunCapture(_mysql, args, sql, code);
            ok = (code == 0);
            return out;
        }

        bool Exec(const std::string& db, const std::string& sql, std::string* error = nullptr) const
        {
            bool ok = false;
            const std::string out = Run(db, sql, ok);
            if (!ok && error)
                *error = out;
            return ok;
        }

        // 한 줄의 탭 구분 칸들 — 행이 없으면 빈 벡터
        std::vector<std::string> Row(const std::string& db, const std::string& sql) const
        {
            bool ok = false;
            const std::string out = Run(db, sql, ok);
            std::vector<std::string> cells;
            if (!ok || out.empty())
                return cells;
            std::string line = out.substr(0, out.find('\n'));
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            size_t pos = 0;
            while (true)
            {
                const size_t tab = line.find('\t', pos);
                cells.push_back(line.substr(pos, tab == std::string::npos ? std::string::npos : tab - pos));
                if (tab == std::string::npos)
                    break;
                pos = tab + 1;
            }
            return cells;
        }

    private:
        std::wstring _mysql;
    };
}
