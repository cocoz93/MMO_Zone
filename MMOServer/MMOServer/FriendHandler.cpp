#include "WorldLink.h"        // ★ 맨 앞 — 소켓 헤더(NetIoModel.h)가 Windows.h 보다 먼저 와야 한다(서버 간 패킷이 코어 헤더를 끌어온다)
#include "FriendHandler.h"

#if USE_FRIEND

#include <Common/ErrorLog.h>
#include <Identity/CharacterName.h>
#include <Lobby/PacketSend.h>              // 월드 패킷 읽기(Read)
#include <Monitoring/MetricsText.h>
#include <Protocol/Protocol.h>
#include <Protocol/ServerLinkProtocol.h>
#include <cassert>
#include <cstring>

#include "FriendBook.h"
#include "PacketBuild.h"                   // 머리 쓰기 · 닫기 · 이름 칸 쓰기
#include "PacketRoutes.h"
#include "Player.h"
#include "SerialBuffer.h"
#include "SessionHub.h"

using namespace PacketBuild;

static_assert(LINK_FRIEND_MAX == FRIEND_LIST_MAX, "월드 링크의 친구 상한과 웹 패킷의 친구 상한이 같아야 한다");
static_assert(LINK_NAME_CHARS == CHAR_NAME_MAX_LEN, "월드 링크의 이름 칸과 웹 패킷의 이름 칸이 같아야 한다");
static_assert(static_cast<int>(LinkFriendChange::ONLINE) == static_cast<int>(FriendChange::ONLINE)
           && static_cast<int>(LinkFriendChange::OFFLINE) == static_cast<int>(FriendChange::OFFLINE)
           && static_cast<int>(LinkFriendChange::REFRESH) == static_cast<int>(FriendChange::REFRESH),
              "서버 간 바뀜 값과 웹 패킷의 바뀜 값이 같아야 한다(NOTICE 를 그대로 UPDATE 로 넘긴다)");
static_assert(DB_ROSTER_NAME_BYTES >= CHAR_NAME_MAX_LEN * 3, "이름 6글자의 UTF-8(글자당 최대 3바이트)이 잡의 이름 칸에 들어가야 한다");

namespace
{
    void Add(std::atomic<int64_t>& value, int64_t n = 1) { value.fetch_add(n, std::memory_order_relaxed); }

    // 첫 0 뒤를 0 으로 다시 채운다 — 클라가 보낸 쓰레기를 넘기지 않는다(귓속말과 같다)
    void Tidy(char16_t (&cells)[CHAR_NAME_MAX_LEN])
    {
        int n = 0;
        while (n < CHAR_NAME_MAX_LEN && cells[n] != 0)
            ++n;
        for (int i = n; i < CHAR_NAME_MAX_LEN; ++i)
            cells[i] = 0;
    }

    void WriteRow(CSerialBuffer* buf, const FriendRow& row)
    {
        *buf << static_cast<int64_t>(ToInt(row.id));
        WriteNameCells(buf, row.name);
        *buf << static_cast<uint8_t>(row.online ? 1 : 0);
    }

    // 지표 라벨 — 자리 = 값
    constexpr const char* OP_LABELS[] = { "add", "remove" };
    constexpr const char* WHY_LABELS[] = { "enter", "world_reply", "world_down" };
    constexpr const char* CHANGE_LABELS[] = { "added", "removed", "online", "offline", "refresh" };
    constexpr const char* MODE_LABELS[] = { "login", "resync", "add", "remove", "moving" };
    constexpr const char* RESULT_LABELS[] = { "ok", "not_found", "self", "already", "full", "not_friend", "bad_name", "busy", "db_error", "no_character" };
    // 요청마다 생길 수 있는 결과(설계 8절) — 0 이어도 늘 쓴다
    constexpr FriendFail ADD_RESULTS[] = { FriendFail::NOT_FOUND, FriendFail::SELF, FriendFail::ALREADY, FriendFail::FULL,
                                           FriendFail::BAD_NAME, FriendFail::BUSY, FriendFail::DB_ERROR, FriendFail::NO_CHARACTER };
    constexpr FriendFail REMOVE_RESULTS[] = { FriendFail::NOT_FRIEND, FriendFail::BAD_NAME, FriendFail::BUSY, FriendFail::DB_ERROR, FriendFail::NO_CHARACTER };
    static_assert(sizeof(MODE_LABELS) / sizeof(MODE_LABELS[0]) == static_cast<size_t>(LinkFriendWatchMode::COUNT), "모드를 늘렸으면 라벨도");
}

bool CFriendHandler::RegisterRoutes(CPacketRoutes& routes)
{
    bool ok = routes.OnPlayer(MsgType::C2S_FRIEND_ADD, sizeof(MSG_C2S_FRIEND_ADD),
                              [this](CPlayer* p, CSerialBuffer* m) { RecvAdd(p, m); });
    ok = routes.OnPlayer(MsgType::C2S_FRIEND_REMOVE, sizeof(MSG_C2S_FRIEND_REMOVE),
                         [this](CPlayer* p, CSerialBuffer* m) { RecvRemove(p, m); }) && ok;
    return ok;
}

bool CFriendHandler::RegisterWorldRoutes()
{
    CPacketTable& world = _worldLink.Routes();
    bool ok = world.Register<LINK_FRIEND_STATUS>([this](SessionId, CSerialBuffer* m) { OnStatus(m); });
    ok = world.Register<LINK_FRIEND_NOTICE>([this](SessionId, CSerialBuffer* m) { OnNotice(m); }) && ok;
    return ok;
}

// ==========================================================================
// 입장 · 떠남 · 채널 이동
// ==========================================================================
void CFriendHandler::OnEntered(CPlayer* player, const DBResult* loaded)
{
    CFriendBook& book = player->_friends;
    book.loaded = (player->_name[0] != 0);
    if (!book.loaded)
        return;   // 이름 없는 입장 — 목록을 읽지도 보내지도 않는다(부하 더미의 패킷 수 그대로)

    if (loaded != nullptr)
    {
        for (const DBFriendRow& r : loaded->friends)
        {
            if (book.Count() >= FRIEND_LIST_MAX)
            {
                Add(_loadOverflow);   // 상한보다 많은 active 줄 — 손으로 고친 테이블. 친구 번호 순으로 앞 50만 싣는다
                SLOG_WARN("[FRIEND] load overflow -> row skipped (character={}, friend={})", player->_characterId, r.friendId);
                continue;
            }
            char16_t name[CHAR_NAME_MAX_LEN] = {};
            const bool fits = r.name.len <= sizeof(r.name.data);
            if (!fits || !CharacterName::FromUtf8(reinterpret_cast<const char*>(r.name.data), r.name.len, name))
            {
                Add(_loadBadName);
                SLOG_WARN("[FRIEND] load name unusable -> row skipped (character={}, friend={}, bytes={})", player->_characterId, r.friendId, r.name.len);
                continue;
            }
            book.Add(CharacterId{ r.friendId }, name);
        }
    }
    AddRows(book.Count());
    _byCharacter[ToInt(player->_characterId)] = player->_sessionId;

    // 줄이 있으면 월드 답 전까지 「모름」 · 줄이 없으면 알 것이 없다 — 월드가 붙어 있으면 KNOWN
    const bool up = _worldLink.IsUp();
    const uint8_t status = static_cast<uint8_t>((book.Count() == 0 && up) ? FriendListStatus::KNOWN : FriendListStatus::UNKNOWN);
    SendList(player, status, ListWhy::ENTER);
    if (book.Count() > 0 && up)
        SendWatchAll(player, static_cast<uint8_t>(LinkFriendWatchMode::LOGIN));
}

void CFriendHandler::OnLeaving(CPlayer* player)
{
    CFriendBook& book = player->_friends;
    if (!book.loaded)
        return;
    const auto it = _byCharacter.find(ToInt(player->_characterId));
    if (it != _byCharacter.end() && it->second == player->_sessionId)
        _byCharacter.erase(it);
    AddRows(-book.Count());
    book.Clear();
    book.loaded = false;   // 해제 직전이지만 두 번 불려도 게이지가 두 번 안 빠지게
}

void CFriendHandler::OnHandoff(CPlayer* player, int ttlSec)
{
    const CFriendBook& book = player->_friends;
    // 줄이 없으면 월드에 등록이 없다 — 누구에게도 보이지 않으니 미룰 알림도 없다
    if (!book.loaded || book.Count() == 0 || !_worldLink.IsUp())
        return;
    SendWatch(player, static_cast<uint8_t>(LinkFriendWatchMode::MOVING), nullptr, 0, ttlSec);
}

void CFriendHandler::OnWorldUp()
{
    // 등록 · 명단(3003 · 3004)은 이미 갔다 — 목록이 있는 사람을 줄 세워 틱마다 나눠 보낸다(설계 9절)
    _resync.clear();
    for (const auto& [characterId, session] : _byCharacter)
    {
        CPlayer* player = _sessionHub.FindPlayer(session);
        if (player == nullptr || ToInt(player->_characterId) != characterId)
            continue;
        if (player->_friends.Count() > 0)
            _resync.emplace_back(session, characterId);
        else if (player->_friends.listUnknown)
            SendList(player, static_cast<uint8_t>(FriendListStatus::KNOWN), ListWhy::WORLD_REPLY);   // 줄이 없으면 월드에 물을 것이 없다 — 「모름」만 푼다
    }
    _resyncPending.store(static_cast<int64_t>(_resync.size()), std::memory_order_relaxed);
}

void CFriendHandler::OnWorldDown()
{
    _resync.clear();
    _resyncPending.store(0, std::memory_order_relaxed);
    for (const auto& [characterId, session] : _byCharacter)
    {
        CPlayer* player = _sessionHub.FindPlayer(session);
        if (player == nullptr || ToInt(player->_characterId) != characterId || player->_friends.Count() == 0)
            continue;
        player->_friends.ClearOnline();
        SendList(player, static_cast<uint8_t>(FriendListStatus::UNKNOWN), ListWhy::WORLD_DOWN);
    }
}

void CFriendHandler::Tick()
{
    if (_resync.empty() || !_worldLink.IsUp())
        return;
    for (int n = 0; n < RESYNC_PER_TICK && !_resync.empty(); )
    {
        const auto [session, characterId] = _resync.front();
        _resync.pop_front();
        CPlayer* player = _sessionHub.FindPlayer(session);
        if (player == nullptr || ToInt(player->_characterId) != characterId)
            continue;   // 그새 나감 — 자리를 안 쓴다
        if (player->_friends.Count() == 0)
        {
            // 그새 줄을 다 지움 — 월드에 물을 것이 없으니 자리를 안 쓰고 「모름」만 푼다
            if (player->_friends.listUnknown)
                SendList(player, static_cast<uint8_t>(FriendListStatus::KNOWN), ListWhy::WORLD_REPLY);
            continue;
        }
        SendWatchAll(player, static_cast<uint8_t>(LinkFriendWatchMode::RESYNC));
        ++n;
    }
    _resyncPending.store(static_cast<int64_t>(_resync.size()), std::memory_order_relaxed);
}

// ==========================================================================
// 요청 — 먼저 걸린 하나로 거절. 거절은 DB · 목록 · 월드 어디에도 손대지 않는다(설계 7절)
// ==========================================================================
void CFriendHandler::RecvAdd(CPlayer* player, CSerialBuffer* msg)
{
    Add(_requests[OP_ADD]);
    MSG_C2S_FRIEND_ADD recv{};
    msg->GetData(reinterpret_cast<char*>(&recv), sizeof(recv));   // 크기는 등록 줄이 이미 맞췄다
    Tidy(recv.name);

    CFriendBook& book = player->_friends;
    if (!book.loaded)
        return Fail(player, OP_ADD, static_cast<uint8_t>(FriendFail::NO_CHARACTER), recv.name);
    if (book.op != CFriendBook::Op::IDLE)
        return Fail(player, OP_ADD, static_cast<uint8_t>(FriendFail::BUSY), recv.name);
    if (!CharacterName::IsValid(recv.name))
        return Fail(player, OP_ADD, static_cast<uint8_t>(FriendFail::BAD_NAME), recv.name);
    if (std::memcmp(recv.name, player->_name, sizeof(recv.name)) == 0)
        return Fail(player, OP_ADD, static_cast<uint8_t>(FriendFail::SELF), recv.name);   // 대소문자만 다른 내 이름은 DB 가 찾고 워커가 거른다
    if (book.Count() >= FRIEND_LIST_MAX)
        return Fail(player, OP_ADD, static_cast<uint8_t>(FriendFail::FULL), recv.name);
    if (book.FindName(recv.name) != nullptr)
        return Fail(player, OP_ADD, static_cast<uint8_t>(FriendFail::ALREADY), recv.name);

    DBFriendJob job{};
    job.op = DBFriendOp::ADD;
    job.sessionId = player->_sessionId;
    job.characterId = player->_characterId;
    const std::string utf8 = CharacterName::ToUtf8(recv.name);   // 형식을 통과한 이름 — 글자당 최대 3바이트라 칸에 들어간다(위 static_assert)
    job.name.len = static_cast<unsigned long>(utf8.size());
    std::memcpy(job.name.data, utf8.data(), utf8.size());
    if (!_store.RequestFriendJob(job))
        return Fail(player, OP_ADD, static_cast<uint8_t>(FriendFail::BUSY), recv.name);   // 큐 가득 · 워커 없음 — 회신이 안 온다

    book.op = CFriendBook::Op::ADDING;
    std::memcpy(book.pendingName, recv.name, sizeof(book.pendingName));
    book.pendingId = NO_CHARACTER;
}

void CFriendHandler::RecvRemove(CPlayer* player, CSerialBuffer* msg)
{
    Add(_requests[OP_REMOVE]);
    MSG_C2S_FRIEND_REMOVE recv{};
    msg->GetData(reinterpret_cast<char*>(&recv), sizeof(recv));
    Tidy(recv.name);

    CFriendBook& book = player->_friends;
    if (!book.loaded)
        return Fail(player, OP_REMOVE, static_cast<uint8_t>(FriendFail::NO_CHARACTER), recv.name);
    if (book.op != CFriendBook::Op::IDLE)
        return Fail(player, OP_REMOVE, static_cast<uint8_t>(FriendFail::BUSY), recv.name);
    if (!CharacterName::IsValid(recv.name))
        return Fail(player, OP_REMOVE, static_cast<uint8_t>(FriendFail::BAD_NAME), recv.name);
    const FriendRow* row = book.FindName(recv.name);   // 목록의 정식 표기와 글자 그대로 — 웹이 목록에서 골라 그 이름을 보낸다
    if (row == nullptr)
        return Fail(player, OP_REMOVE, static_cast<uint8_t>(FriendFail::NOT_FRIEND), recv.name);

    DBFriendJob job{};
    job.op = DBFriendOp::REMOVE;
    job.sessionId = player->_sessionId;
    job.characterId = player->_characterId;
    job.friendId = ToInt(row->id);
    if (!_store.RequestFriendJob(job))
        return Fail(player, OP_REMOVE, static_cast<uint8_t>(FriendFail::BUSY), recv.name);

    book.op = CFriendBook::Op::REMOVING;
    std::memcpy(book.pendingName, recv.name, sizeof(book.pendingName));
    book.pendingId = row->id;
}

// ==========================================================================
// DB 회신 — 사람을 세션 번호 + 캐릭터 번호로 다시 찾는다(우편과 같은 꼴)
// ==========================================================================
void CFriendHandler::OnFriendDbReply(const DBFriendReply& reply)
{
    CPlayer* player = _sessionHub.FindPlayer(reply.sessionId);
    if (player == nullptr || player->_characterId != reply.characterId)
    {
        Add(_dbGone);   // 나갔다(정상) — DB 는 이미 썼다. 다음 입장이 DB 에서 읽는다
        return;
    }
    CFriendBook& book = player->_friends;
    const CFriendBook::Op want = (reply.op == DBFriendOp::ADD) ? CFriendBook::Op::ADDING : CFriendBook::Op::REMOVING;
    if (book.op != want)
    {
        // 있을 수 없는 일 — 한 사람에게 친구 잡은 한 번에 하나다(op). 상태를 건드리지 않고 버린다
        Add(_dbGone);
        SLOG_ERROR("[FRIEND] reply not awaited (character={}, op={}, state={}, ok={})",
                   reply.characterId, static_cast<int>(reply.op), static_cast<int>(book.op), reply.ok);
        return;
    }
    book.op = CFriendBook::Op::IDLE;
    char16_t name[CHAR_NAME_MAX_LEN] = {};
    std::memcpy(name, book.pendingName, sizeof(name));

    static_assert(static_cast<int>(DBFriendOp::COUNT) == 2, "DBFriendOp 을 늘렸으면 회신 갈래를 여기에 더할 것");
    if (reply.op == DBFriendOp::ADD)
    {
        if (!reply.ok)
        {
            SLOG_ERROR("[FRIEND] add failed in DB (character={})", reply.characterId);
            return Fail(player, OP_ADD, static_cast<uint8_t>(FriendFail::DB_ERROR), name);
        }
        if (!reply.found || reply.deleted)
            return Fail(player, OP_ADD, static_cast<uint8_t>(FriendFail::NOT_FOUND), name);
        if (reply.self)
            return Fail(player, OP_ADD, static_cast<uint8_t>(FriendFail::SELF), name);
        const CharacterId friendId{ reply.foundId };
        if (book.FindId(friendId) != nullptr)
            return Fail(player, OP_ADD, static_cast<uint8_t>(FriendFail::ALREADY), name);   // 대소문자만 다른 이름으로 이미 있는 친구(DB 는 그대로 1)

        // 목록에는 DB 의 정식 표기 — 못 풀면(손으로 고친 행) 요청에 적힌 이름
        char16_t canonical[CHAR_NAME_MAX_LEN] = {};
        const bool fits = reply.name.len <= sizeof(reply.name.data);
        if (!fits || !CharacterName::FromUtf8(reinterpret_cast<const char*>(reply.name.data), reply.name.len, canonical))
            std::memcpy(canonical, name, sizeof(canonical));
        book.Add(friendId, canonical);
        AddRows(1);
        SendUpdate(player, static_cast<uint8_t>(FriendChange::ADDED), *book.FindId(friendId));
        Add(_results[OP_ADD][0]);
        const int64_t id = reply.foundId;
        if (!SendWatch(player, static_cast<uint8_t>(LinkFriendWatchMode::ADD), &id, 1, 0))
        {
            Add(_watchSkipped);   // 월드가 끊겼다 — 다시 붙을 때 RESYNC 가 덮는다
            // 끊길 때 줄이 없어 「모름」을 못 받은 사람 — 이제 줄이 생겼으니 알린다(다시 붙으면 RESYNC 의 KNOWN 이 푼다)
            if (!book.listUnknown)
                SendList(player, static_cast<uint8_t>(FriendListStatus::UNKNOWN), ListWhy::WORLD_DOWN);
        }
        return;
    }

    // REMOVE
    if (!reply.ok)
    {
        SLOG_ERROR("[FRIEND] remove failed in DB (character={}, friend={})", reply.characterId, reply.friendId);
        return Fail(player, OP_REMOVE, static_cast<uint8_t>(FriendFail::DB_ERROR), name);
    }
    FriendRow removed;
    if (!book.Remove(CharacterId{ reply.friendId }, removed))
    {
        // 목록을 바꾸는 길은 이 처리기의 회신 둘뿐이라 닿지 않는다 — 닿아도 요청한 줄을 뺐다고 답한다(DB 는 0 이다)
        removed.id = CharacterId{ reply.friendId };
        std::memcpy(removed.name, name, sizeof(removed.name));
        removed.online = false;
    }
    else
        AddRows(-1);
    SendUpdate(player, static_cast<uint8_t>(FriendChange::REMOVED), removed);
    Add(_results[OP_REMOVE][0]);
    const int64_t id = reply.friendId;
    if (!SendWatch(player, static_cast<uint8_t>(LinkFriendWatchMode::REMOVE), &id, 1, 0))
        Add(_watchSkipped);
}

// ==========================================================================
// 월드 패킷 — 받는 사람을 캐릭터 번호로 찾는다(이 존에 없으면 그새 나갔거나 옮겨 갔다)
// ==========================================================================
void CFriendHandler::OnStatus(CSerialBuffer* msg)
{
    LINK_FRIEND_STATUS head;
    if (!PacketSend::Read(msg, head) || head.count > LINK_FRIEND_MAX
        || static_cast<size_t>(msg->GetDataSize()) != sizeof(head) + size_t{ head.count } * sizeof(LinkFriendStatusRow))
    {
        _worldLink.CountPacketError();
        return;
    }
    Add(_worldRecv[W_STATUS]);
    CPlayer* player = FindByCharacter(head.to);
    if (player == nullptr)
    {
        Add(_worldGone[W_STATUS]);
        return;
    }
    CFriendBook& book = player->_friends;
    LinkFriendStatusRow rows[LINK_FRIEND_MAX];
    std::memcpy(rows, msg->GetReadBufferPtr() + sizeof(head), size_t{ head.count } * sizeof(LinkFriendStatusRow));
    for (int i = 0; i < head.count; ++i)
    {
        bool changed = false;
        if (!book.SetOnline(CharacterId{ rows[i].friendId }, rows[i].online != 0, changed))
            continue;   // 그새 지운 줄
        if (changed && head.mode == static_cast<uint8_t>(LinkFriendWatchMode::ADD))
            SendUpdate(player, static_cast<uint8_t>(FriendChange::REFRESH), *book.FindId(CharacterId{ rows[i].friendId }));
    }
    if (head.mode == static_cast<uint8_t>(LinkFriendWatchMode::LOGIN) || head.mode == static_cast<uint8_t>(LinkFriendWatchMode::RESYNC))
        SendList(player, static_cast<uint8_t>(FriendListStatus::KNOWN), ListWhy::WORLD_REPLY);
}

void CFriendHandler::OnNotice(CSerialBuffer* msg)
{
    LINK_FRIEND_NOTICE notice;
    if (!PacketSend::Read(msg, notice) || notice.change < static_cast<uint8_t>(LinkFriendChange::ONLINE)
        || notice.change > static_cast<uint8_t>(LinkFriendChange::REFRESH))
    {
        _worldLink.CountPacketError();
        return;
    }
    Add(_worldRecv[W_NOTICE]);
    CPlayer* player = FindByCharacter(notice.to);
    if (player == nullptr)
    {
        Add(_worldGone[W_NOTICE]);
        return;
    }
    CFriendBook& book = player->_friends;
    bool changed = false;
    if (!book.SetOnline(CharacterId{ notice.friendId }, notice.online != 0, changed))
    {
        Add(_noticeIgnored);   // 그새 지운 친구
        return;
    }
    SendUpdate(player, notice.change, *book.FindId(CharacterId{ notice.friendId }));   // LinkFriendChange 값 = FriendChange 값(위 static_assert)
    Add(_noticeApplied[notice.change]);
}

CPlayer* CFriendHandler::FindByCharacter(int64_t characterId) const
{
    const auto it = _byCharacter.find(characterId);
    if (it == _byCharacter.end())
        return nullptr;
    CPlayer* player = _sessionHub.FindPlayer(it->second);
    return (player != nullptr && ToInt(player->_characterId) == characterId) ? player : nullptr;
}

// ==========================================================================
// 보내기
// ==========================================================================
void CFriendHandler::Fail(CPlayer* player, OpSlot op, uint8_t reason, const char16_t (&name)[CHAR_NAME_MAX_LEN])
{
    CSerialBuffer* buf = CSerialBuffer::Alloc();
    BeginPacket(buf, MSG_S2C_FRIEND_FAIL::TYPE);
    *buf << reason;
    WriteNameCells(buf, name);
    FinalizePacket(buf);
    assert(buf->GetDataSize() == sizeof(MSG_S2C_FRIEND_FAIL));
    _sessionHub.SendPacket(player, buf);
    if (reason < RESULT_SLOTS)
        Add(_results[op][reason]);
}

void CFriendHandler::SendList(CPlayer* player, uint8_t status, ListWhy why)
{
    const CFriendBook& book = player->_friends;
    const int count = book.Count() < FRIEND_LIST_MAX ? book.Count() : FRIEND_LIST_MAX;
    CSerialBuffer* buf = CSerialBuffer::Alloc();
    BeginPacket(buf, MSG_S2C_FRIEND_LIST::TYPE);
    *buf << status;
    *buf << static_cast<uint8_t>(count);
    for (int i = 0; i < count; ++i)
        WriteRow(buf, book.Rows()[static_cast<size_t>(i)]);
    FinalizePacket(buf);
    assert(buf->GetDataSize() == static_cast<int>(offsetof(MSG_S2C_FRIEND_LIST, entries) + sizeof(FriendEntry) * static_cast<size_t>(count)));
    _sessionHub.SendPacket(player, buf);
    Add(_listSent[static_cast<int>(why)]);
    player->_friends.listUnknown = (status == static_cast<uint8_t>(FriendListStatus::UNKNOWN));
}

void CFriendHandler::SendUpdate(CPlayer* player, uint8_t change, const FriendRow& row)
{
    CSerialBuffer* buf = CSerialBuffer::Alloc();
    BeginPacket(buf, MSG_S2C_FRIEND_UPDATE::TYPE);
    *buf << change;
    WriteRow(buf, row);
    FinalizePacket(buf);
    assert(buf->GetDataSize() == sizeof(MSG_S2C_FRIEND_UPDATE));
    _sessionHub.SendPacket(player, buf);
    if (change < CHANGE_SLOTS)
        Add(_updateSent[change]);
}

bool CFriendHandler::SendWatch(CPlayer* player, uint8_t mode, const int64_t* ids, int count, int32_t waitSec)
{
    LINK_FRIEND_WATCH head{};
    head.characterId = ToInt(player->_characterId);
    head.mode = mode;
    head.waitSec = waitSec;
    if (!_worldLink.SendFriendWatch(head, ids, count))
        return false;
    if (mode < MODE_SLOTS)
        Add(_watchSent[mode]);
    return true;
}

bool CFriendHandler::SendWatchAll(CPlayer* player, uint8_t mode)
{
    player->_friends.Ids(_ids);
    if (SendWatch(player, mode, _ids.data(), static_cast<int>(_ids.size()), 0))
        return true;
    Add(_watchSkipped);
    return false;
}

void CFriendHandler::AddRows(int64_t delta)
{
    _rows.fetch_add(delta, std::memory_order_relaxed);
}

void CFriendHandler::WriteMetrics(std::ostringstream& ss) const
{
    const auto load = [](const std::atomic<int64_t>& value) { return value.load(std::memory_order_relaxed); };
    MetricsText::WriteHead(ss, "mmo_friend_requests_total", "Friend requests received (full-size packets), by op", "counter");
    for (int op = 0; op < OP_COUNT; ++op)
        ss << "mmo_friend_requests_total{op=\"" << OP_LABELS[op] << "\"} " << load(_requests[op]) << "\n";
    ss << "\n";
    MetricsText::WriteHead(ss, "mmo_friend_results_total", "Friend request results told to the player, by op and result", "counter");
    ss << "mmo_friend_results_total{op=\"add\",result=\"ok\"} " << load(_results[OP_ADD][0]) << "\n";
    for (const FriendFail f : ADD_RESULTS)
        ss << "mmo_friend_results_total{op=\"add\",result=\"" << RESULT_LABELS[static_cast<int>(f)] << "\"} " << load(_results[OP_ADD][static_cast<int>(f)]) << "\n";
    ss << "mmo_friend_results_total{op=\"remove\",result=\"ok\"} " << load(_results[OP_REMOVE][0]) << "\n";
    for (const FriendFail f : REMOVE_RESULTS)
        ss << "mmo_friend_results_total{op=\"remove\",result=\"" << RESULT_LABELS[static_cast<int>(f)] << "\"} " << load(_results[OP_REMOVE][static_cast<int>(f)]) << "\n";
    ss << "\n";
    MetricsText::WriteCounter(ss, "mmo_friend_db_gone_total", "Friend DB replies whose player had already left", load(_dbGone));
    MetricsText::WriteHead(ss, "mmo_friend_list_sent_total", "Friend lists sent, by why", "counter");
    for (int i = 0; i < static_cast<int>(ListWhy::COUNT); ++i)
        ss << "mmo_friend_list_sent_total{why=\"" << WHY_LABELS[i] << "\"} " << load(_listSent[i]) << "\n";
    ss << "\n";
    MetricsText::WriteHead(ss, "mmo_friend_update_sent_total", "Friend row updates sent, by change", "counter");
    for (int i = 0; i < CHANGE_SLOTS; ++i)
        ss << "mmo_friend_update_sent_total{change=\"" << CHANGE_LABELS[i] << "\"} " << load(_updateSent[i]) << "\n";
    ss << "\n";
    MetricsText::WriteHead(ss, "mmo_friend_watch_sent_total", "Friend watch packets sent to the world server, by mode", "counter");
    for (int i = 0; i < MODE_SLOTS; ++i)
        ss << "mmo_friend_watch_sent_total{mode=\"" << MODE_LABELS[i] << "\"} " << load(_watchSent[i]) << "\n";
    ss << "\n";
    MetricsText::WriteCounter(ss, "mmo_friend_watch_skipped_total", "Friend watch packets not sent because the world link was down", load(_watchSkipped));
    MetricsText::WriteHead(ss, "mmo_friend_world_recv_total", "Friend packets received from the world server, by kind", "counter");
    ss << "mmo_friend_world_recv_total{kind=\"status\"} " << load(_worldRecv[W_STATUS]) << "\n";
    ss << "mmo_friend_world_recv_total{kind=\"notice\"} " << load(_worldRecv[W_NOTICE]) << "\n\n";
    MetricsText::WriteHead(ss, "mmo_friend_world_gone_total", "Friend packets from the world server whose player was not on this zone server", "counter");
    ss << "mmo_friend_world_gone_total{kind=\"status\"} " << load(_worldGone[W_STATUS]) << "\n";
    ss << "mmo_friend_world_gone_total{kind=\"notice\"} " << load(_worldGone[W_NOTICE]) << "\n\n";
    MetricsText::WriteHead(ss, "mmo_friend_notice_applied_total", "Friend notices applied to a row and sent to the player, by change", "counter");
    ss << "mmo_friend_notice_applied_total{change=\"online\"} " << load(_noticeApplied[static_cast<int>(FriendChange::ONLINE)]) << "\n";
    ss << "mmo_friend_notice_applied_total{change=\"offline\"} " << load(_noticeApplied[static_cast<int>(FriendChange::OFFLINE)]) << "\n";
    ss << "mmo_friend_notice_applied_total{change=\"refresh\"} " << load(_noticeApplied[static_cast<int>(FriendChange::REFRESH)]) << "\n\n";
    MetricsText::WriteCounter(ss, "mmo_friend_notice_ignored_total", "Friend notices for a row the player had already removed", load(_noticeIgnored));
    MetricsText::WriteCounter(ss, "mmo_friend_load_overflow_total", "Loaded friend rows dropped because the list was already full", load(_loadOverflow));
    MetricsText::WriteCounter(ss, "mmo_friend_load_bad_name_total", "Loaded friend rows dropped because the name could not be read", load(_loadBadName));
    MetricsText::WriteGauge(ss, "mmo_friend_rows", "Friend rows held for players on this zone server", load(_rows));
    MetricsText::WriteGauge(ss, "mmo_friend_resync_pending", "Players waiting to resend their friend list to the world server", load(_resyncPending));
}

#endif // USE_FRIEND
