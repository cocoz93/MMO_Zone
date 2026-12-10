// ==========================================================================
// CWhisperHandler — 귓속말: 이름으로 한 사람에게만 가는 말 (phase2-c1-whisper-design.md)
//
// [책임]
//  - 보내는 쪽: C2S_WHISPER 를 받아 빈 말 · 나에게 · 월드 연결 없음을 거르고 월드 서버로 LINK_WHISPER 를 넘긴다
//  - 받는 쪽: 월드가 넘긴 LINK_WHISPER_DELIVER 를 그 사람에게 S2C_WHISPER(받음)로
//  - 보낸 쪽 답: LINK_WHISPER_RESULT — OK 면 S2C_WHISPER(보냄 확인) · 못 찾았으면 S2C_WHISPER_FAIL(NO_TARGET)
//
// [경계]
//  이름 찾기는 월드 서버의 접속 장부 한 곳(CWhisperRelay) — 받는 사람이 같은 존 서버여도 월드를 거친다.
//  이 존 서버는 보낸 말을 들고 기다리지 않는다 — 월드가 RESULT 에 말을 실어 돌려준다(그새 나간 사람에게는 버린다).
//
// [모르는 것]
//  차단 목록 · 귓속말 기록 · 도배 제한 · 운영자 귓속말 — 이번 범위 밖(설계 6절).
//
// [스레드] 게임 스레드 단독. WriteMetrics 만 지표 스레드(원자 값만 읽는다).
// ==========================================================================
#pragma once

#include <atomic>
#include <cstdint>
#include <sstream>

class CPlayer;
class CSerialBuffer;
class CPacketRoutes;
class CSessionHub;
class CWorldLink;

class CWhisperHandler
{
public:
    // ★ 참조만 든다 — 부르는 쪽(CGameServer)은 _sessionHub · _worldLink 보다 뒤에 이것을 선언해야 한다(멤버는 선언 순서로 세워진다)
    CWhisperHandler(CSessionHub& sessionHub, CWorldLink& worldLink)
        : _sessionHub(sessionHub), _worldLink(worldLink) {}

    // 클라 패킷 하나 — false = 등록 실패(기동 거절)
    bool RegisterRoutes(CPacketRoutes& routes);
    // 월드 서버 패킷 둘(DELIVER · RESULT) — 월드 처리표에 등록한다
    bool RegisterWorldRoutes();

    void WriteMetrics(std::ostringstream& ss) const;   // 지표 스레드

private:
    void RecvWhisper(CPlayer* player, CSerialBuffer* pMsg);
    void OnDeliver(CSerialBuffer* msg);
    void OnResult(CSerialBuffer* msg);
    void SendFail(CPlayer* player, uint8_t reason, const char16_t* toName);

    CSessionHub& _sessionHub;
    CWorldLink&  _worldLink;

    // 사유 칸 — WhisperFail 값이 곧 자리(0 은 안 쓴다)
    static constexpr int FAIL_SLOTS = 5;

    // 대조(조용해진 뒤 · 존 서버 전부 합) — 보낸 쪽: sent = echoed + fail{no_target} + gone{sender} · 받는 쪽: 월드 forwarded = delivered + gone{receiver}
    std::atomic<int64_t> _sent{ 0 };                  // 월드로 넘김
    std::atomic<int64_t> _fail[FAIL_SLOTS]{};         // 보낸 사람에게 실패를 알림(사유별)
    std::atomic<int64_t> _delivered{ 0 };             // 받는 사람에게 S2C_WHISPER(받음)을 보냄
    std::atomic<int64_t> _echoed{ 0 };                // 보낸 사람에게 S2C_WHISPER(보냄 확인)을 보냄
    enum Side : int { RECEIVER = 0, SENDER = 1, SIDE_COUNT = 2 };
    std::atomic<int64_t> _gone[SIDE_COUNT]{};         // 월드가 넘겼는데 그 사람이 그새 나감(받는 사람 · 보낸 사람)
};
