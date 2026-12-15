#pragma once

#include <cstdlib>
#include <Link/SessionTag.h>

// 별도 프로세스로 띄우는 격리 시험에만 적용한다. 생성자 포트는 모든 주소에 열리므로
// 0을 주고 같은 세션 구분으로 루프백 리스너를 추가한다.
namespace LocalListener
{
    inline bool Only()
    {
        static const bool enabled=[] {
#ifdef _WIN32
            char value[2]{};
            size_t length=0;
            return getenv_s(&length, value, sizeof(value), "MMO_TEST_LOOPBACK")==0 && length==2 && value[0]=='1';
#else
            const char* value=std::getenv("MMO_TEST_LOOPBACK");
            return value && value[0]=='1' && !value[1];
#endif
        }();
        return enabled;
    }

    inline int DefaultPort(int port) { return Only() ? 0 : port; }
    inline const char* Address(const char* configured) { return Only() ? "127.0.0.1" : configured; }

    template<class Network>
    bool AddWeb(Network& network, int port)
    {
        return !Only() || port==0 || network.AddListener("127.0.0.1", port, static_cast<int>(SessionTag::Web));
    }
}
