//
#include "ClientNetwork.h"
#include "GameInstance.h"
#include "../ServerCore/Base/Common/ErrorLog.h"
#include <cstring>
#include <cstddef>  // offsetof
#include <iostream>

CClientNetwork::CClientNetwork()
    : _socket(INVALID_SOCKET)
    , _connected(false)
    , _running(false)
    , _gameInstance(nullptr)
    , _recvBufferUsed(0)
{
}

CClientNetwork::~CClientNetwork()
{
    Disconnect();
}

bool CClientNetwork::Connect(const std::string& serverIp, int port)
{
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0)
    {
        LOG_ERROR_STREAM("WSAStartup failed");
        return false;
    }

    _socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (_socket == INVALID_SOCKET)
    {
        const int wsaErr = WSAGetLastError();
        LOG_WSA_ERROR_STREAM("socket creation failed: ", wsaErr);
        WSACleanup();
        return false;
    }

    SOCKADDR_IN serverAddr;
    ZeroMemory(&serverAddr, sizeof(serverAddr));
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(port);
    inet_pton(AF_INET, serverIp.c_str(), &serverAddr.sin_addr);

    if (connect(_socket, (SOCKADDR*)&serverAddr, sizeof(serverAddr)) == SOCKET_ERROR)
    {
        const int wsaErr = WSAGetLastError();
        LOG_WSA_ERROR_STREAM("connect failed: ", wsaErr);
        closesocket(_socket);
        _socket = INVALID_SOCKET;
        WSACleanup();
        return false;
    }

    _connected = true;
    _running = true;
    _recvBufferUsed = 0;

    // 수신 스레드 시작
    _recvThread = std::thread(&CClientNetwork::RecvThread, this);

    std::cout << "==================================" << std::endl;
    std::cout << "Connected to server: " << serverIp << ":" << port << std::endl;
    std::cout << "==================================" << std::endl;

    return true;
}

void CClientNetwork::Disconnect()
{
    _running = false;
    _connected = false;

    if (_socket != INVALID_SOCKET)
    {
        closesocket(_socket);
        _socket = INVALID_SOCKET;
    }

    if (_recvThread.joinable())
    {
        _recvThread.join();
    }

    WSACleanup();

    std::cout << "\nDisconnected from server." << std::endl;
}

// ==========================================================================
// 수신 스레드 — TCP 스트림 누적 + 패킷 조립
// ==========================================================================

void CClientNetwork::RecvThread()
{
    while (_running && _connected)
    {
        int space = RECV_BUFFER_SIZE - _recvBufferUsed;
        if (space <= 0)
        {
            LOG_ERROR_STREAM("Recv buffer overflow");
            _connected = false;
            _running = false;
            break;
        }

        int bytesReceived = recv(_socket, _recvBuffer + _recvBufferUsed, space, 0);

        if (bytesReceived <= 0)
        {
            if (_running)
            {
                LOG_ERROR_STREAM("\nConnection lost.");
            }
            _connected = false;
            _running = false;
            break;
        }

        _recvBufferUsed += bytesReceived;

        // 완성된 패킷을 반복 추출
        while (_recvBufferUsed >= static_cast<int>(sizeof(MsgHeader)))
        {
            const MsgHeader* header = reinterpret_cast<const MsgHeader*>(_recvBuffer);
            uint16_t packetSize = header->size;

            // 유효성 검사
            if (packetSize < sizeof(MsgHeader) || packetSize > RECV_BUFFER_SIZE)
            {
                LOG_ERROR_STREAM("Invalid packet size: " << packetSize);
                _connected = false;
                _running = false;
                return;
            }

            // 아직 패킷이 덜 도착했으면 대기
            if (_recvBufferUsed < static_cast<int>(packetSize))
                break;

            // 패킷 디스패치
            DispatchPacket(_recvBuffer, packetSize);

            // 처리한 패킷을 버퍼에서 제거
            int remaining = _recvBufferUsed - packetSize;
            if (remaining > 0)
                memmove(_recvBuffer, _recvBuffer + packetSize, remaining);
            _recvBufferUsed = remaining;
        }
    }
}

// ==========================================================================
// 패킷 전송
// ==========================================================================

bool CClientNetwork::SendPacket(const char* data, size_t length)
{
    if (!_connected)
    {
        return false;
    }

    int bytesSent = send(_socket, data, static_cast<int>(length), 0);
    if (bytesSent == SOCKET_ERROR)
    {
        const int wsaErr = WSAGetLastError();
        LOG_WSA_ERROR_STREAM("send failed: ", wsaErr);
        Disconnect();
        return false;
    }

    if (bytesSent < static_cast<int>(length))
    {
        LOG_ERROR_STREAM("Partial send: " << bytesSent << "/" << length);
        Disconnect();
        return false;
    }

    return true;
}

void CClientNetwork::SendMoveStart(uint8_t direction, float x, float y)
{
    MSG_C2S_MOVE_START msg;
    msg.header.size = sizeof(MSG_C2S_MOVE_START);
    msg.header.type = MsgType::C2S_MOVE_START;
    msg.direction = direction;
    msg.x = x;
    msg.y = y;

    SendPacket(reinterpret_cast<const char*>(&msg), sizeof(msg));
}

void CClientNetwork::SendMoveStop(uint8_t direction, float x, float y)
{
    MSG_C2S_MOVE_STOP msg;
    msg.header.size = sizeof(MSG_C2S_MOVE_STOP);
    msg.header.type = MsgType::C2S_MOVE_STOP;
    msg.direction = direction;
    msg.x = x;
    msg.y = y;

    SendPacket(reinterpret_cast<const char*>(&msg), sizeof(msg));
}

void CClientNetwork::SendChat(const wchar_t* message)
{
    MSG_C2S_CHAT msg{};
    msg.header.type = MsgType::C2S_CHAT;

    size_t len = wcslen(message);
    if (len > CHAT_MSG_MAX_LEN - 1)
        len = CHAT_MSG_MAX_LEN - 1;
    // 클라 내부 표현(wchar_t) → 와이어 문자 타입(ChatChar). 폭이 같다고 가정하지 않고 원소별로 옮긴다.
    for (size_t i = 0; i < len; ++i)
        msg.message[i] = static_cast<ChatChar>(message[i]);
    msg.message[len] = u'\0';

    uint16_t sendSize = static_cast<uint16_t>(
        sizeof(MsgHeader) + (len + 1) * sizeof(ChatChar));
    msg.header.size = sendSize;

    SendPacket(reinterpret_cast<const char*>(&msg), sendSize);
}

void CClientNetwork::SendZoneChange(int32_t targetMapId, int32_t targetChannelIndex)
{
    MSG_C2S_ZONE_CHANGE msg;
    msg.header.size = sizeof(MSG_C2S_ZONE_CHANGE);
    msg.header.type = MsgType::C2S_ZONE_CHANGE;
    msg.targetMapId = targetMapId;
    msg.targetChannelIndex = targetChannelIndex;

    SendPacket(reinterpret_cast<const char*>(&msg), sizeof(msg));
}

void CClientNetwork::SendHeartbeat()
{
    MSG_C2S_HEARTBEAT msg;
    msg.header.size = sizeof(MSG_C2S_HEARTBEAT);
    msg.header.type = MsgType::C2S_HEARTBEAT;

    SendPacket(reinterpret_cast<const char*>(&msg), sizeof(msg));
}

void CClientNetwork::SendEnterGame(int64_t devCharacterId)
{
    // 입장 요청 — 접속 직후 한 번. 서버는 이걸 받아야 캐릭터를 불러온다(USE_LOGIN).
    //   입장권 64바이트는 아직 안 쓴다 — 값 초기화로 0 을 채워 보낸다.
    MSG_C2S_ENTER_GAME msg{};
    msg.header.size = sizeof(msg);
    msg.header.type = MsgType::C2S_ENTER_GAME;
    msg.devCharacterId = devCharacterId;

    SendPacket(reinterpret_cast<const char*>(&msg), sizeof(msg));
}

// ==========================================================================
// 패킷 디스패치 — S2C 패킷 타입별 GameInstance 콜백 호출
// ==========================================================================

void CClientNetwork::DispatchPacket(const char* data, uint16_t size)
{
    if (!_gameInstance)
        return;

    const MsgHeader* header = reinterpret_cast<const MsgHeader*>(data);

    switch (header->type)
    {
    case MsgType::S2C_ZONE_INFO:
        if (size >= sizeof(MSG_S2C_ZONE_INFO))
            _gameInstance->OnZoneInfo(reinterpret_cast<const MSG_S2C_ZONE_INFO*>(data));
        break;

    case MsgType::S2C_CREATE_MY_PLAYER:
        if (size >= sizeof(MSG_S2C_CREATE_MY_PLAYER))
            _gameInstance->OnCreateMyPlayer(reinterpret_cast<const MSG_S2C_CREATE_MY_PLAYER*>(data));
        break;

    case MsgType::S2C_CREATE_OTHER_PLAYER:
        if (size >= sizeof(MSG_S2C_CREATE_OTHER_PLAYER))
            _gameInstance->OnCreateOtherPlayer(reinterpret_cast<const MSG_S2C_CREATE_OTHER_PLAYER*>(data));
        break;

    case MsgType::S2C_DELETE_PLAYER:
        if (size >= sizeof(MSG_S2C_DELETE_PLAYER))
            _gameInstance->OnDeletePlayer(reinterpret_cast<const MSG_S2C_DELETE_PLAYER*>(data));
        break;

    case MsgType::S2C_MOVE_START:
        if (size >= sizeof(MSG_S2C_MOVE_START))
            _gameInstance->OnMoveStart(reinterpret_cast<const MSG_S2C_MOVE_START*>(data));
        break;

    case MsgType::S2C_MOVE_STOP:
        if (size >= sizeof(MSG_S2C_MOVE_STOP))
            _gameInstance->OnMoveStop(reinterpret_cast<const MSG_S2C_MOVE_STOP*>(data));
        break;

    case MsgType::S2C_CHAT:
        if (size >= offsetof(MSG_S2C_CHAT, message) + sizeof(ChatChar))
            _gameInstance->OnChat(reinterpret_cast<const MSG_S2C_CHAT*>(data));
        break;

    case MsgType::S2C_SYNC_POSITION:
        if (size >= sizeof(MSG_S2C_SYNC_POSITION))
            _gameInstance->OnSyncPosition(reinterpret_cast<const MSG_S2C_SYNC_POSITION*>(data));
        break;

    case MsgType::S2C_ZONE_CHANGE_OK:
        if (size >= sizeof(MSG_S2C_ZONE_CHANGE_OK))
            _gameInstance->OnZoneChangeOk(reinterpret_cast<const MSG_S2C_ZONE_CHANGE_OK*>(data));
        break;

    case MsgType::S2C_ZONE_CHANGE_FAIL:
        if (size >= sizeof(MSG_S2C_ZONE_CHANGE_FAIL))
            _gameInstance->OnZoneChangeFail(reinterpret_cast<const MSG_S2C_ZONE_CHANGE_FAIL*>(data));
        break;

    case MsgType::S2C_ADMIN_LOGIN_OK:
        if (size >= sizeof(MSG_S2C_ADMIN_LOGIN_OK))
            _gameInstance->OnAdminLoginOk();
        break;

    case MsgType::S2C_ADMIN_LOGIN_FAIL:
        if (size >= sizeof(MSG_S2C_ADMIN_LOGIN_FAIL))
            _gameInstance->OnAdminLoginFail();
        break;

    case MsgType::S2C_ERROR:
        if (size >= sizeof(MSG_S2C_ERROR))
            _gameInstance->OnError(reinterpret_cast<const MSG_S2C_ERROR*>(data));
        break;

    case MsgType::S2C_SECTOR_UPDATES:
        // 가변 길이: 최소 크기 = header + count (entries 0개) — 채팅과 동일한 검증 패턴
        if (size >= offsetof(MSG_S2C_SECTOR_UPDATES, entries))
            _gameInstance->OnSectorUpdates(reinterpret_cast<const MSG_S2C_SECTOR_UPDATES*>(data));
        break;

    case MsgType::S2C_CREATE_PLAYER_BATCH:
        // 가변 길이: 최소 크기 = header + count — 엔트리 수는 핸들러가 header.size로 역산
        if (size >= offsetof(MSG_S2C_CREATE_PLAYER_BATCH, entries))
            _gameInstance->OnCreatePlayerBatch(reinterpret_cast<const MSG_S2C_CREATE_PLAYER_BATCH*>(data));
        break;

    case MsgType::S2C_DELETE_PLAYER_BATCH:
        if (size >= offsetof(MSG_S2C_DELETE_PLAYER_BATCH, entries))
            _gameInstance->OnDeletePlayerBatch(reinterpret_cast<const MSG_S2C_DELETE_PLAYER_BATCH*>(data));
        break;

    // 전투 (서버 USE_COMBAT) — 콘솔 클라는 전투를 그리지 않으므로 알고 넘긴다.
    //   빠뜨리면 아래 default 가 받을 때마다 콘솔에 한 줄을 찍는데, 렌더러가 커서를 맨 아래 줄에
    //   두고 있어 그 줄이 화면 전체를 한 줄 밀어 올린다 → 다음 프레임에 제자리로 다시 그려
    //   화면이 위아래로 떨린다(실측: 뱀이 있는 맵에서 25초에 102줄, 초당 약 4번).
    //   스탯은 체력이 바뀔 때(물약·레벨업) 오고, 몬스터가 생긴 뒤로는 공격·피해·죽음·부활도 늘 온다.
    case MsgType::S2C_ATTACK:
    case MsgType::S2C_DAMAGE:
    case MsgType::S2C_DEATH:
    case MsgType::S2C_RESPAWN:
    case MsgType::S2C_ACTOR_STATS:
        break;

    // 경험치·레벨 (서버 USE_EXP) — 이것만 상태바에 그린다. 숫자 하나라 흔들림이 없다.
    case MsgType::S2C_EXP:
        if (size >= sizeof(MSG_S2C_EXP))
            _gameInstance->OnExp(reinterpret_cast<const MSG_S2C_EXP*>(data));
        break;

    // 가방 (서버 USE_INVENTORY) — 콘솔 클라는 가방을 그리지 않으므로 알고 넘긴다(위 전투와 같은 이유).
    //   가방 전체는 입장 때 반드시 한 장 오므로, 빠뜨리면 접속할 때마다 모르는 타입 로그가 한 줄 찍힌다.
    case MsgType::S2C_INVENTORY:
    case MsgType::S2C_INVENTORY_SLOT:
    case MsgType::S2C_USE_ITEM_FAIL:
        break;

    // 땅의 아이템·줍기 (서버 USE_DROP) — 콘솔 클라는 땅의 아이템을 그리지 않고 줍지도 않는다(위 가방과 같은 이유).
    //   옆에서 뱀이 죽을 때마다 오므로, 빠뜨리면 모르는 타입 로그가 화면을 떨게 한다(ce692dd 와 같은 증상).
    case MsgType::S2C_GROUND_ITEM_CREATE:
    case MsgType::S2C_GROUND_ITEM_DELETE:
    case MsgType::S2C_PICKUP_FAIL:
        break;

    // 스탯·장착 (서버 USE_COMBAT · USE_EQUIP) — 콘솔 클라는 상태창을 그리지 않고 끼우지도 않는다(위 가방과 같은 이유).
    //   내 스탯은 입장 때 반드시 한 장 오므로, 빠뜨리면 접속할 때마다 모르는 타입 로그가 한 줄 찍힌다.
    case MsgType::S2C_MY_STATS:
    case MsgType::S2C_EQUIP_FAIL:
        break;

    // 스킬 (서버 USE_SKILL) — 콘솔 클라는 스킬을 쓰지도 그리지도 않는다(위 가방과 같은 이유).
    //   옆에서 사람이 시전할 때마다 SKILL_CAST 가 오므로, 빠뜨리면 모르는 타입 로그가 찍힌다.
    //   내 마력(ACTOR_MP)은 입장·존 이동 때 반드시 한 장 오므로, 빠뜨리면 그때마다 모르는 타입 로그가 찍힌다.
    //   지속 효과(ACTOR_BUFF, 서버 USE_COMBAT)는 본인에게만 오고 콘솔 클라는 스킬을 안 써서 올 일이 없지만, 전례대로 알고 넘긴다.
    //   남은 쿨타임(SKILL_COOLDOWN_REMAIN)도 본인에게만, 쿨타임이 남은 채 들어오거나 존을 넘을 때만 와서 올 일이 없다 — 같은 까닭으로 알고 넘긴다.
    //   외우던 주문이 끊긴 알림(SKILL_CANCEL, 12-09)도 SKILL_CAST 처럼 주변에 방송되므로 알고 넘긴다.
    case MsgType::S2C_SKILL_CAST:
    case MsgType::S2C_SKILL_FAIL:
    case MsgType::S2C_SKILL_CANCEL:
    case MsgType::S2C_ACTOR_MP:
    case MsgType::S2C_ACTOR_BUFF:
    case MsgType::S2C_SKILL_COOLDOWN_REMAIN:
        break;

    // 이동 속도(ACTOR_SPEED) — 운영자가 곁에서 /gm 을 켜고 끌 때 · 곁의 사람에게 속도 버프가 걸리고 풀릴 때 온다. 콘솔 클라는 속도를 CREATE 때 받은 값으로만 쓰고
    //   바뀐 속도는 반영하지 않는다 — 다음 CREATE(존 이동·재접속)까지 옛 속도로 앞질러 그리고 서버 좌표로 맞춘다. 모르는 타입 로그만 막는다.
    case MsgType::S2C_ACTOR_SPEED:
        break;

    // 파티(서버 USE_PARTY) — 콘솔 클라는 캐릭터를 눌러 고를 화면이 없어 파티를 맺지 않는다. 다만 웹 사람이 콘솔 캐릭터를 눌러
    //   초대하면 ASK 가, 시간이 지나면 ASK_END 가 온다 — 모르는 타입 로그만 막는다. 나머지 셋은 올 일이 없지만 전례대로 알고 넘긴다.
    case MsgType::S2C_PARTY_ASK:
    case MsgType::S2C_PARTY_ASK_END:
    case MsgType::S2C_PARTY_NOTICE:
    case MsgType::S2C_PARTY_INFO:
    case MsgType::S2C_PARTY_MEMBER:
        break;

    // 돈(서버 USE_INVENTORY) — 입장 때 가방 전체 뒤 한 장이 온다. 상점(USE_SHOP) 거절 — 콘솔 클라는 상점 화면이 없어 올 일이 없다.
    //   콘솔 클라는 가방·돈을 그리지 않는다(가방 패킷과 같은 처리) — 모르는 타입 로그만 막는다.
    case MsgType::S2C_MONEY:
    case MsgType::S2C_SHOP_FAIL:
        break;

    // 거래(서버 USE_TRADE) — 콘솔 클라는 캐릭터를 눌러 고를 화면이 없어 거래를 하지 않는다. 다만 웹 사람이 콘솔 캐릭터를 눌러
    //   신청하면 ASK 가, 시간이 지나면 ASK_END 가 온다 — 모르는 타입 로그만 막는다(파티와 같은 처리). 나머지 셋은 올 일이 없지만 전례대로 알고 넘긴다.
    case MsgType::S2C_TRADE_ASK:
    case MsgType::S2C_TRADE_ASK_END:
    case MsgType::S2C_TRADE_STATE:
    case MsgType::S2C_TRADE_END:
    case MsgType::S2C_TRADE_FAIL:
        break;

    // 1:1 결투(서버 USE_DUEL) — 콘솔 클라는 결투를 하지 않는다. 다만 웹 사람이 콘솔 캐릭터에게 신청하면 ASK 가, 시간이 지나면 ASK_END 가 온다 —
    //   모르는 타입 로그만 막는다(거래와 같은 처리). 나머지 셋은 올 일이 없지만 전례대로 알고 넘긴다.
    case MsgType::S2C_DUEL_ASK:
    case MsgType::S2C_DUEL_ASK_END:
    case MsgType::S2C_DUEL_START:
    case MsgType::S2C_DUEL_END:
    case MsgType::S2C_DUEL_FAIL:
        break;

    // 겉모습(서버 USE_EQUIP) — 무기를 든 사람이 곁에 나타나거나 곁에서 끼우고 벗을 때 온다. 콘솔 클라는 무기를 그리지 않는다
    //   (글자 한 칸이 캐릭터다) — 모르는 타입 로그만 막는다.
    case MsgType::S2C_ACTOR_LOOK:
        break;

    // 내 직업 — 입장 때 반드시 한 장 온다. 콘솔 클라는 기술을 안 쓰고 고르는 창도 없다(0 그대로) — 모르는 타입 로그만 막는다.
    case MsgType::S2C_MY_JOB:
        break;

    // 기술 효과 대상 — 곁에서 회복·남에게 거는 버프를 쓰면 온다. 콘솔 클라는 기술을 안 그린다 — 모르는 타입 로그만 막는다.
    case MsgType::S2C_SKILL_EFFECT:
        break;

    // 이름 · 몸 겉모습 — 콘솔 클라는 글자 한 칸이 캐릭터라 안 그린다. 모르는 타입 로그만 막는다.
    case MsgType::S2C_MY_NAME:
    case MsgType::S2C_ACTOR_NAME:
    case MsgType::S2C_MY_LOOK:
        break;

    // 우편(서버 USE_MAIL) — 콘솔 클라는 우편 창이 없고, 입장 번호를 안 내서 개발용 입장으로 들어온다(SendEnterGame).
    //   개발용 입장은 우편이 전부 거절되고 입장 때 수(MAIL_COUNT)도 안 와 올 일이 없다. 모르는 타입 로그만 막는다(전례).
    case MsgType::S2C_MAIL_LIST:
    case MsgType::S2C_MAIL_BODY:
    case MsgType::S2C_MAIL_RESULT:
    case MsgType::S2C_MAIL_COUNT:
        break;

    // 채널 — 콘솔 클라는 목록을 안 묻고 바꾸지도 않는다. 모르는 타입 로그만 막는다.
    case MsgType::S2C_CHANNEL_LIST:
    case MsgType::S2C_CHANNEL_MOVE:
        break;

    // 퀘스트(서버 USE_QUEST) — 콘솔 클라는 NPC 창이 없어 받기 · 완료 · 포기를 안 보낸다. 다만 ClientConfig 의 DevCharId 를 웹에서 퀘스트를
    //   받아 둔 번호로 두면 입장 때 진행 줄마다 STATE 가 오고, 그 퀘스트의 몬스터를 잡으면 센 수가 온다 — 모르는 타입 로그만 막는다(전례). FAIL 은 올 일이 없다.
    case MsgType::S2C_QUEST_STATE:
    case MsgType::S2C_QUEST_FAIL:
        break;

    // 친구 목록(서버 USE_FRIEND) — 콘솔 클라는 친구 창이 없다. ClientConfig 의 DevCharId 를 이름 있는(소유 행이 있는) 번호로 두면 입장 때 목록이 한 장(줄이 있으면 두 장) 오고,
    //   친구가 들어오고 나가면 바뀜 줄이 온다 — 모르는 타입 로그만 막는다(전례). 추가 · 삭제를 안 보내 FAIL 은 올 일이 없다.
    case MsgType::S2C_FRIEND_LIST:
    case MsgType::S2C_FRIEND_UPDATE:
    case MsgType::S2C_FRIEND_FAIL:
        break;

    default:
        LOG_ERROR_STREAM("Unknown message type: " << static_cast<int>(header->type));
        break;
    }
}
