#pragma once
// ==========================================================================
// CWhisperRelay — 귓속말의 이름 찾기 (phase2-c1-whisper-design.md)
//
//   보낸 사람의 존 서버가 LINK_WHISPER 를 보낸다. 접속 장부에서 받는 이름을 찾아
//     있으면 → 받는 사람의 존 서버에 LINK_WHISPER_DELIVER + 보낸 사람의 존 서버에 LINK_WHISPER_RESULT(OK · 말을 실어)
//     없으면 → 보낸 사람의 존 서버에 LINK_WHISPER_RESULT(NO_TARGET)
//   받는 사람이 보낸 사람과 같은 존 서버여도 이 길을 탄다 — 찾기는 장부 한 곳(우편 도착 신호와 같은 문).
//   「없음」은 없는 이름과 접속 중 아님을 가르지 않는다 — 이름이 있는지 알려 주면 캐릭터 이름 탐색에 쓰인다.
//
//   로직 스레드 전용이라 락이 없다. 지표는 지표 스레드가 원자 값만 읽는다.
// ==========================================================================

#include "IOCPServer.h"   // 맨 앞 — 윈도 소켓 헤더 순서는 이 헤더가 맡는다
#include "MonitorManager.h"

#include <Link/LinkPeers.h>
#include <Lobby/PacketTable.h>
#include <atomic>
#include <cstdint>
#include <sstream>

#include "WorldPresence.h"

class CWhisperRelay
{
public:
    CWhisperRelay(CLinkPeers& zones, CMonitorManager& monitor, const CWorldPresence& presence);

    // 존 쪽 귓속말 하나 — false = 번호대 밖이거나 같은 번호를 두 번 등록했다
    bool RegisterRoutes(CPacketTable& zoneTable);

    void WriteMetrics(std::ostringstream& ss) const;   // 지표 스레드

private:
    void OnWhisper(SessionId zone, CSerialBuffer* msg);

    CLinkPeers&           _zones;
    CMonitorManager&      _monitor;
    const CWorldPresence& _presence;

    // 대조(조용해진 뒤) — received = forwarded + noTarget + sendFailed
    std::atomic<int64_t> _received{ 0 };
    std::atomic<int64_t> _forwarded{ 0 };      // 받는 사람의 존 서버로 DELIVER 를 넘김
    std::atomic<int64_t> _noTarget{ 0 };       // 장부에 그 이름이 없음
    std::atomic<int64_t> _sendFailed{ 0 };     // 받는 사람의 존 서버로 보내기가 실패(그새 끊김) — 보낸 사람에게는 NO_TARGET
    std::atomic<int64_t> _resultFailed{ 0 };   // 보낸 사람의 존 서버로 RESULT 보내기가 실패(그새 끊김) — 위 대조 밖
};
