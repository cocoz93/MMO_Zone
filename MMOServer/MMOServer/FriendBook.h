// ==========================================================================
// CFriendBook — 한 사람의 친구 목록(존 서버 쪽 사본 · 12-16 친구 목록 설계 5-2절)
//
// [책임] 목록 줄(번호 · 이름 · 접속 여부)과 「지금 하는 요청」 하나를 든다. 네트워크 · DB 를 모른다 — 고치는 쪽은 CFriendHandler 하나.
// [정본] DB(character_friend). 입장 때 불러온 줄로 채우고, 추가 · 삭제는 DB 답이 온 뒤에만 고친다.
// [접속 여부] 월드 서버가 알려 준 값(상대도 나를 추가했을 때만 1) — 월드가 끊기면 전부 0 으로 되돌린다.
// [이름] 목록의 이름은 DB 의 정식 표기다 — 찾기는 글자 그대로 비교한다(CharacterName.h 「대소문자는 DB 비교 규칙이 판정 · 여기서 안 본다」).
// [스레드] 게임 스레드 단독.
// ==========================================================================
#pragma once

#include <Identity/CharacterName.h>
#include <Identity/GameIds.h>
#include <cstdint>
#include <vector>

struct FriendRow
{
    CharacterId id = NO_CHARACTER;
    char16_t    name[CHAR_NAME_MAX_LEN] = {};
    bool        online = false;
};

class CFriendBook
{
public:
    // 「한 번에 하나」 — 앞 요청의 DB 답 전에 온 요청은 BUSY
    enum class Op : uint8_t { IDLE, ADDING, REMOVING };

    bool loaded = false;   // 이름 있는 입장 — 목록을 쓸 수 있다(이름 없는 입장은 요청을 NO_CHARACTER 로 거절)
    bool listUnknown = false;   // 손님이 마지막으로 받은 목록이 UNKNOWN — 월드가 돌아오면 줄이 없어도 KNOWN 한 장으로 「모름」을 푼다(RESYNC 는 줄 있는 사람만 돈다)
    Op   op = Op::IDLE;
    char16_t    pendingName[CHAR_NAME_MAX_LEN] = {};   // 하는 중인 요청에 적힌 이름(거절 답에 그대로 돌려준다)
    CharacterId pendingId = NO_CHARACTER;              // 하는 중인 삭제의 대상

    const std::vector<FriendRow>& Rows() const { return _rows; }
    int  Count() const { return static_cast<int>(_rows.size()); }

    const FriendRow* FindId(CharacterId id) const;
    const FriendRow* FindName(const char16_t (&name)[CHAR_NAME_MAX_LEN]) const;   // 글자 그대로(뒤 칸까지)

    // 줄 하나 더함(접속 0) — 이미 있으면 false
    bool Add(CharacterId id, const char16_t (&name)[CHAR_NAME_MAX_LEN]);
    // 줄 하나 뺌 — 뺀 줄을 out 에. 없으면 false
    bool Remove(CharacterId id, FriendRow& out);
    // 접속 여부 — 줄이 없으면 false · changed = 값이 바뀌었나
    bool SetOnline(CharacterId id, bool online, bool& changed);
    // 월드가 끊겼다 — 전부 0
    void ClearOnline();
    // 월드에 알릴 번호들(목록 차례)
    void Ids(std::vector<int64_t>& out) const;
    void Clear() { _rows.clear(); }

private:
    std::vector<FriendRow> _rows;   // 많아야 FRIEND_LIST_MAX — 줄이 적어 선형으로 찾는다
};
