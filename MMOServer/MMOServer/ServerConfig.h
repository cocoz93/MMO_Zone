#pragma once

// ==========================================================================
// ServerConfig — INI 파일 기반 서버 설정 로더
//
// [사용법]
//  ServerConfig config;
//  config.Load();  // 실행 파일 옆의 MMOServerConfig.ini 로드
//
// [INI 포맷]
//  [Server]
//  Mode=GameServer
//  Port=6000
//  MaxClients=1000
//  MonitorPort=9090
//
//  [MapDefault]        ← 맵의 운영 값 — 맵 목록·크기는 기획 데이터라 MapTable.csv (10-09)
//  SectorSize=20
//  MaxPlayersPerChannel=100
//
//  [Map1]              ← 개별 오버라이드 (없으면 MapDefault 적용, N = 맵 번호)
//  SectorSize=10
// ==========================================================================

#include <Identity/GameIds.h>
#include <string>
#include <iostream>
#include <cstdlib>      // strtol (ServerCores 범위 파싱)

#include <Protocol/ServerLinkProtocol.h>   // LINK_WS_ADDR_BYTES — 웹 주소 패킷 칸
#include <Identity/ChannelNumber.h>
#include <Config/IniFile.h>       // 플랫폼 독립 INI 리더 (GetPrivateProfile* 대체)
#include <Config/DbPassword.h>    // DB 암호 — 커밋되는 INI 밖의 파일에서 읽는다
#include "Platform/Platform.h"    // Platform::GetExecutableDir
#include "EnterGate.h"            // CEnterGate::TTL_SEC_DEFAULT
#include "Common.h"
#include <Common/ErrorLog.h>

// 맵 하나의 운영 값 — 섹터 크기는 시야·송신량, 채널 정원은 부하를, 빈 채널 유예는 쉬는 채널이 쥔 메모리를 조절한다.
//   맵 크기는 세계의 모양이라 기획 데이터(맵 표 MapTable.csv)다. 둘을 엮어 MapConfig 를 만드는 곳은 main.
struct MapOps
{
    int32_t sectorSize;
    int32_t maxPlayersPerChannel;   // 채널당 최대 인원 (소프트 리밋)
    int32_t channelIdleCloseSec;    // 일반 맵 동적 채널(번호 1 이상)이 사람 0 으로 이만큼 지나면 지운다(초) · 0 = 안 지움.
                                    //   채널 0 과 방 맵은 안 본다(방은 30초 정리마다 비면 바로 — CRoomMap::CloseEmptyRooms). 뜻은 CFieldMap::CloseIdleChannels
};

struct ServerConfig
{
    // ── 기본값은 여기 한 벌 (10-08 아키텍처 2차 검사 5번) ──
    //   INI 파일이 없을 때(Load 가 일찍 돌아감)도, 파일은 있는데 키가 없을 때(GetInt 의 세 번째 인자)도
    //   아래 멤버 초기값과 이 상수들을 쓴다. Load 안에 숫자를 다시 적지 말 것 — 한쪽만 고쳐지면 두 경우가 갈린다.
    static constexpr int    MAX_CLIENTS_DEFAULT = 1000;          // 범위 밖 값을 되돌릴 때도 이 값
    static constexpr int    MAX_CLIENTS_LIMIT   = 65535;         // 세션 인덱스가 SessionID 상위 16bit
    static constexpr MapOps DEFAULT_MAP_OPS     = { 20, 100, 600 };   // 섹터 크기 · 채널 정원 · 빈 채널 유예 10분
    //   유예 10분(11-16 사용자 결정) — 포털·부활·채널 지정으로 같은 맵에 곧 다시 오는 사람이 새 채널(몬스터를 전 구역 한 번에 깖)을 만들지 않을 만큼 길고,
    //   몰림(이벤트 맵 → 뒤이어 마을)이 끝난 채널이 다음 몰림까지 남아 쌓이지 않을 만큼 짧다. 시간 단위면 두 몰림의 채널이 함께 남는다
    static constexpr int32_t CHANNEL_IDLE_CLOSE_SEC_MAX = 86400;   // 하루 — 넘는 값은 오타로 본다(틱으로 바꿔도 int32 안: × 25 = 216만)

    ServerMode  mode         = ServerMode::GameServer;
    int         port         = 6000;
    int         maxClients   = MAX_CLIENTS_DEFAULT;
    int         monitorPort  = 9090;
    bool        monitorEnabled = false;
    unsigned long long affinityMask = 0;   // 프로세스를 묶을 CPU 코어 마스크 (0=미적용)
    int         workerThreads = 0;         // IOCP 워커 스레드 수 (0=서버 affinity 코어 수로 자동 산정)
    int         sendWorkers   = 0;         // 전용 송신 워커 수 (0/1=단일, 2+=uniqueId%K 워커 풀; A/B 실험용)
    int         rioWorkers    = 0;         // RIO 전송 워커 수 (USE_RIO_TRANSPORT=1 빌드 전용, 0=자동 2)
    int         completionBatch = 0;       // 완료 수거 방식 (0=GQCS 1건씩[기본], N>0=GQCSEx 최대 N건; IOCP 빌드 전용)
    int         sendDepth     = 1;         // 세션당 동시 송신 제출 상한 (1=기존 1-pending[기본], 2/4/8; 양팔 공통)

    // 게임 이벤트 큐(Worker→Game)가 이 길이를 넘으면 신규 accept 거절 (0=끄기).
    //   기본 60,000 = 한 틱 유입 추정 3,000의 20배 ≈ 게임 루프가 20틱(0.8초) 밀린 상태(메모리 약 88MB).
    //   순간 버스트로 몇 틱 밀리는 건 정상이라 그 위로 잡았다.
    //   ※ 기준 3,000은 추정 — 정상 큐 길이 미측정. mmo_event_queue_size 관측 후 재설정할 것.
    int         eventQueueAcceptLimit = 60000;

    // [Game] 플레이어 이동 속도(칸/초) — 0 이면 지금까지의 동작 그대로다(부하 시험 기준).
    //   부하 시험은 섹터를 자주 넘나들어야 시야 갱신 부하가 생기므로 사람을 25~50 무작위로 빠르게 둔다.
    //   그 속도는 캐릭터 키(약 2.4칸)의 10~20배/초라 게임으로 플레이하면 너무 빠르다.
    //   게임으로 플레이할 때만 INI 에 [Game] 을 넣는다 — 권장 사람 7(키의 3배/초).
    //   ★ 기본값을 0 으로 두는 이유: INI 에 [Game] 이 없으면 부하 시험의 속도 분포가 한 바이트도 안 바뀐다.
    //   몬스터 속도·존당 마릿수는 여기 없다 — 몬스터 표(MonsterTable.csv)·스폰 표(SpawnRegion.csv)에 있다(10-08).
    int         playerSpeed = 0;   // 0 = 25~50 무작위(CPlayer 생성자) · N>0 = 모든 플레이어 N

    // 게임스레드 코어 격리 (실험용) — GameCore INI에서 도출. 빈값/부적합이면 gameCore=-1, 마스크 0(=off).
    int                gameCore     = -1;  // 게임루프 전용 물리코어 (-1=격리 off). ServerCores 안의 코어여야 함.
    unsigned long long gameCoreMask = 0;   // 게임코어 HT 논리쌍 마스크
    unsigned long long ioCoreMask   = 0;   // ServerCores에서 게임코어를 뺀 나머지(=I/O 스레드용)

    // [DB] 저장 파이프라인 설정 (값은 USE_DB_WORKER 토글과 무관하게 항상 로드)
    //   Workers·SavePeriodSec·QueueMax 는 INI 필수 — 코드에 기본값이 없다. 없거나 0 이하면 InitDB 가 서버를 안 띄운다(10-07)
    std::string dbHost              = "127.0.0.1";
    int         dbPort              = 3306;
    std::string dbUser              = "root";
    std::string dbPassword;
    std::string dbPasswordError;            // 비어 있지 않으면 암호를 못 읽은 까닭 — DB 를 쓰는 빌드면 main 이 기동을 거절한다
    std::string dbDatabase          = "gamedb";
    int         dbWorkers           = 0;
    int         dbSavePeriodSec     = 0;    // dirty 저장 주기(초)
    int         dbRetrySec          = 60;   // 실패한 저장을 다시 싣는 간격(초) — 60 = 주기를 5분으로 늘리기 전의 값이라 재시도 간격이 그대로다
    int         dbReconnectMinSec   = 5;    // 재연결 실패 뒤 다시 해 보기까지(초) — DB 가 돌아오면 늦어도 5초 안에 붙고, 죽은 DB 는 분당 12회로 묶인다
    int         dbConnectTimeoutSec = 3;
    int         dbRwTimeoutSec      = 5;    // 읽기/쓰기 소켓 타임아웃(초) — DB 무응답 시 재연결 판단
    int         dbQueueMax          = 0;    // 백프레셔: 워커당 큐 상한(초과분 드롭)

    MapOps      mapDefault = DEFAULT_MAP_OPS;   // [MapDefault] — [MapN] 이 없는 맵의 운영 값

    // [Zone] 입장 규칙 — 개발용 설정 둘의 코드 기본은 「닫힘」이다. INI 가 없으면 입장 번호 없는 접속도 /gm 운영자 켜기도 안 받는다.
    //   유효 시간 2분은 사용자 결정(11-04) — mmo_enter_code_total{result="expired"} 가 쌓이면 5분으로 올린다.
    int         enterCodeTtlSec = CEnterGate::TTL_SEC_DEFAULT;
    bool        allowDevEnter   = false;   // 입장 번호 없이 들어오는 길(부하 더미 · 콘솔 · 시험 대본)
    bool        allowDevAdmin   = false;   // 채팅 /gm 으로 운영자 켜기 — 로그인 서버가 붙으면 계정 권한으로 옮긴다
    bool        useServerLink   = false;   // 캐릭터 서버에 접속할까 — 코드 기본은 끔. 부하 측정은 0 으로 돈다(측정 조건이 안 바뀌게)
    int         zoneServerId    = 1;       // 캐릭터 서버에 등록하는 번호
    int         channelBlock    = 100;     // 존 서버 한 대가 쓰는 보이는 채널 번호 수 — 필드 맵 채널 수 상한(최대 접속 ÷ 정원 = 60)에 여유를 둔 값(플랜 2절 13번). 모든 존 서버가 같아야 한다
    std::string publicWsAddr    = "ws://127.0.0.1:9000";   // 웹 브라우저가 접속할 주소 — relay.js 기본 포트. 캐릭터 서버가 웹에 그대로 넘긴다

    // [Mail] 우편 운영 값 — 기본값은 사용자 결정(mail-plan.md 1절 · 11-05) 그대로. 값은 USE_MAIL 과 무관하게 늘 읽는다([DB] 와 같은 꼴) · main 이 MailRules 로 넘긴다
    int         mailSendFee    = 100;   // 보내기 수수료(전) — 0 ~ 돈 상한(Item.h MONEY_MAX 1억)
    int         mailExpireDays = 30;    // 기한(일) — 1 ~ 365. 상한 1년 = 그보다 길면 기한이 사실상 없는 것과 같고 행만 쌓인다
    int         mailMaxUnread  = 50;    // 받는 사람의 살아 있는 우편 상한 — 1 ~ 100. 상한 100 = 목록이 한 번에 보여 주는 통 수(Protocol.h MAIL_LIST_MAX) — 넘으면 안 보이는 우편이 생긴다

    // 실행 파일 경로 기준으로 MMOServerConfig.ini 로드. 두 번째 존 서버는 --config 로 다른 파일 이름을 준다
    bool Load(const std::string& iniFileName = "MMOServerConfig.ini")
    {
        // 실행 파일 디렉토리 기준 INI 경로 (플랫폼 독립)
        std::string iniPath = Platform::GetExecutableDir() + iniFileName;

        CIniFile& ini = _ini;   // 맵별 운영 값([MapN])은 맵 표를 읽은 뒤 MapOpsOf 가 꺼내므로 들고 있는다
        if (!ini.Load(iniPath))
        {
            SLOG_INFO("[ServerConfig] {} not found. Using defaults.", iniFileName);
            return false;
        }

        // [Server] 섹션 — 키가 없으면 멤버 초기값(맨 위 한 벌)이 그대로 남는다
        const std::string modeStr = ini.GetString("Server", "Mode", "");
        if (!modeStr.empty())
            mode = ParseServerMode(modeStr);
        port        = ini.GetInt("Server", "Port", port);

        // INI에 음수를 적으면 파서(strtol)가 그대로 음수로 넘긴다.
        //   이 값이 GameServer::Init의 vector::assign에 들어가면 size_t로 확대되어 length_error를
        //   던지고, catch가 없어 "Init failed" 로그 대신 크래시 덤프를 남기며 죽는다.
        //   Start()의 범위 검사는 Init보다 뒤라 여기서 막지 않으면 도달하지 못한다.

        maxClients  = ini.GetInt("Server", "MaxClients", maxClients);
        if (maxClients <= 0 || maxClients > MAX_CLIENTS_LIMIT)
        {
            SLOG_ERROR("[ServerConfig] MaxClients({}) out of range (1~{}). Using default {}.",
                       maxClients, MAX_CLIENTS_LIMIT, MAX_CLIENTS_DEFAULT);
            maxClients = MAX_CLIENTS_DEFAULT;
        }
        monitorPort = ini.GetInt("Server", "MonitorPort", monitorPort);
        monitorEnabled = (ini.GetInt("Server", "MonitorEnabled", monitorEnabled ? 1 : 0) != 0);

        // ServerCores: 물리코어 범위("0-5")를 받아 논리코어 비트마스크로 변환
        // (HT 형제 자동 포함 — 한 물리코어를 서버/클라가 쪼개 쓰는 격리 깨짐을 방지)
        affinityMask = ParsePhysicalCoreMask(ini.GetString("Server", "ServerCores", ""));

        // GameCore: 게임루프를 고정할 물리코어 (빈값=격리 off). ServerCores 안의 코어여야 하며,
        //   나머지 코어로 I/O 스레드를 몰아 게임스레드 L2 캐시 간섭을 차단한다. (마스크는 아래서 도출)
        DeriveGameCoreIsolation(ini.GetString("Server", "GameCore", ""));

        // WorkerThreads: IOCP 워커 스레드 수 (0=서버 affinity 코어 수로 자동)
        workerThreads = ini.GetInt("Server", "WorkerThreads", workerThreads);

        // SendWorkers: 전용 송신 워커 수 (0/1=단일 스레드, 2+=uniqueId%K 워커 풀)
        //   분배 키가 sessionId 였을 때는 인덱스 비트가 쏠려 워커 한쪽만 일했다 — uniqueId 로 고쳤다.
        sendWorkers = ini.GetInt("Server", "SendWorkers", sendWorkers);

        // RioWorkers: RIO 전송 워커 수 (USE_RIO_TRANSPORT=1 빌드에서만 사용, 0=자동 2)
        rioWorkers = ini.GetInt("Server", "RioWorkers", rioWorkers);

        // CompletionBatch: 완료 수거 방식 A/B (IOCP 빌드 전용, 재빌드 없이 팔 전환)
        //   0 = GetQueuedCompletionStatus — 완료 1건마다 syscall 1회 (기존 동작, 기본값)
        //   N>0 = GetQueuedCompletionStatusEx — 한 번에 최대 N건 수거 (상한은 IOCPServer::Start에서 clamp)
        completionBatch = ini.GetInt("Server", "CompletionBatch", completionBatch);

        // SendDepth: 세션당 동시 송신 제출 상한 A/B (양팔 공통, 재빌드 없이 깊이 전환)
        //   1=기존 1-pending. 2의 거듭제곱만 유효하고(1/2/4/8) 그 외 값은 서버가 아래쪽으로 내린다.
        sendDepth = ini.GetInt("Server", "SendDepth", sendDepth);

        // EventQueueAcceptLimit: 게임 이벤트 큐 과부하 시 신규 accept 차단 임계 (0=끄기)
        eventQueueAcceptLimit = ini.GetInt("Server", "EventQueueAcceptLimit", eventQueueAcceptLimit);
        if (eventQueueAcceptLimit < 0)
            eventQueueAcceptLimit = 0;

        // [Game] 플레이어 이동 속도 — 없으면 0(지금까지의 동작). 음수는 0 으로 본다.
        playerSpeed = ini.GetInt("Game", "PlayerSpeed", playerSpeed);
        if (playerSpeed < 0) playerSpeed = 0;

        // [DB] 섹션 — DB 저장 파이프라인 (값은 파서가 narrow std::string으로 반환)
        dbHost              = ini.GetString("DB", "Host", dbHost);
        dbPort              = ini.GetInt("DB", "Port", dbPort);
        dbUser              = ini.GetString("DB", "User", dbUser);
        DbPassword::Read(ini, iniPath, dbPassword, dbPasswordError);
        dbDatabase          = ini.GetString("DB", "Database", dbDatabase);
        dbWorkers           = ini.GetInt("DB", "Workers", dbWorkers);
        dbSavePeriodSec     = ini.GetInt("DB", "SavePeriodSec", dbSavePeriodSec);
        dbRetrySec          = ini.GetInt("DB", "RetrySec", dbRetrySec);
        dbReconnectMinSec   = ini.GetInt("DB", "ReconnectMinSec", dbReconnectMinSec);
        dbConnectTimeoutSec = ini.GetInt("DB", "ConnectTimeoutSec", dbConnectTimeoutSec);
        dbRwTimeoutSec      = ini.GetInt("DB", "RwTimeoutSec", dbRwTimeoutSec);
        dbQueueMax          = ini.GetInt("DB", "QueueMax", dbQueueMax);

        // [Zone] 섹션 — 입장 규칙
        enterCodeTtlSec = ini.GetInt("Zone", "EnterCodeTtlSec", enterCodeTtlSec);
        if (enterCodeTtlSec <= 0)
        {
            SLOG_ERROR("[ServerConfig] EnterCodeTtlSec({}) out of range. Using default {}.", enterCodeTtlSec, CEnterGate::TTL_SEC_DEFAULT);
            enterCodeTtlSec = CEnterGate::TTL_SEC_DEFAULT;
        }
        allowDevEnter = (ini.GetInt("Zone", "AllowDevEnter", allowDevEnter ? 1 : 0) != 0);
        allowDevAdmin = (ini.GetInt("Zone", "AllowDevAdmin", allowDevAdmin ? 1 : 0) != 0);
        useServerLink = (ini.GetInt("Zone", "UseServerLink", useServerLink ? 1 : 0) != 0);
        zoneServerId = ini.GetInt("Zone", "ZoneServerId", zoneServerId);
        if (zoneServerId <= 0)
        {
            SLOG_ERROR("[ServerConfig] ZoneServerId({}) out of range. Using default 1.", zoneServerId);
            zoneServerId = 1;
        }
        channelBlock = ini.GetInt("Zone", "ChannelBlock", channelBlock);
        if (channelBlock < ChannelNumber::BLOCK_MIN || channelBlock > ChannelNumber::BLOCK_MAX)
        {
            SLOG_ERROR("[ServerConfig] ChannelBlock({}) out of range ({}~{}). Using default 100.", channelBlock, ChannelNumber::BLOCK_MIN, ChannelNumber::BLOCK_MAX);
            channelBlock = 100;
        }
        {
            const std::string addr = ini.GetString("Zone", "PublicWsAddr", publicWsAddr);
            if (addr.empty() || addr.size() >= LINK_WS_ADDR_BYTES)
                SLOG_ERROR("[ServerConfig] PublicWsAddr length {} out of range (1~{}). Using {}.", addr.size(), LINK_WS_ADDR_BYTES - 1, publicWsAddr);
            else
                publicWsAddr = addr;
        }

        // [Mail] 섹션 — 우편 운영 값. 범위 밖이면 기본값으로(오류 로그)
        mailSendFee = ini.GetInt("Mail", "MailSendFee", mailSendFee);
        if (mailSendFee < 0 || mailSendFee > 100000000)
        {
            SLOG_ERROR("[ServerConfig] MailSendFee({}) out of range (0~100000000). Using default 100.", mailSendFee);
            mailSendFee = 100;
        }
        mailExpireDays = ini.GetInt("Mail", "MailExpireDays", mailExpireDays);
        if (mailExpireDays < 1 || mailExpireDays > 365)
        {
            SLOG_ERROR("[ServerConfig] MailExpireDays({}) out of range (1~365). Using default 30.", mailExpireDays);
            mailExpireDays = 30;
        }
        mailMaxUnread = ini.GetInt("Mail", "MailMaxUnread", mailMaxUnread);
        if (mailMaxUnread < 1 || mailMaxUnread > 100)
        {
            SLOG_ERROR("[ServerConfig] MailMaxUnread({}) out of range (1~100). Using default 50.", mailMaxUnread);
            mailMaxUnread = 50;
        }

        // [MapDefault] 섹션 로드 — 맵 목록·크기는 맵 표(MapTable.csv)라 여기 없다
        mapDefault.sectorSize           = ini.GetInt("MapDefault", "SectorSize", mapDefault.sectorSize);
        mapDefault.maxPlayersPerChannel = ini.GetInt("MapDefault", "MaxPlayersPerChannel", mapDefault.maxPlayersPerChannel);
        mapDefault.channelIdleCloseSec  = ini.GetInt("MapDefault", "ChannelIdleCloseSec", mapDefault.channelIdleCloseSec);
        if (mapDefault.channelIdleCloseSec < 0 || mapDefault.channelIdleCloseSec > CHANNEL_IDLE_CLOSE_SEC_MAX)
        {
            SLOG_ERROR("[ServerConfig] [MapDefault] ChannelIdleCloseSec({}) out of range (0~{}). Using default {}.",
                       mapDefault.channelIdleCloseSec, CHANNEL_IDLE_CLOSE_SEC_MAX, DEFAULT_MAP_OPS.channelIdleCloseSec);
            mapDefault.channelIdleCloseSec = DEFAULT_MAP_OPS.channelIdleCloseSec;
        }

        // 맵 표로 옮겨 간 옛 키 — 남아 있어도 해는 없지만(표가 이긴다) INI 를 고친 사람이 "왜 안 바뀌지"가 되지 않게 알린다.
        //   [MapN] 의 Width·Height 는 맵 번호를 알아야 찾으므로 MapOpsOf 가 본다.
        if (ini.HasKey("Server", "MapCount"))
            SLOG_WARN("[ServerConfig] [Server] MapCount 는 더 이상 안 읽습니다 — 맵 목록은 MapTable.csv 의 줄입니다");
        if (ini.HasKey("MapDefault", "Width") || ini.HasKey("MapDefault", "Height"))
            SLOG_WARN("[ServerConfig] [MapDefault] Width·Height 는 더 이상 안 읽습니다 — 맵 크기는 MapTable.csv 에 있습니다");

        PrintConfig();
        return true;
    }

    // 이 맵의 운영 값 — [MapN](N = 맵 번호)이 있으면 그 값, 없으면 [MapDefault]. INI 가 없으면 기본값.
    //   맵 번호는 맵 표에서 오므로 main 이 표를 읽은 뒤 맵마다 부른다.
    MapOps MapOpsOf(MapId mapId) const
    {
        const std::string section = "Map" + std::to_string(ToInt(mapId));
        if (_ini.HasKey(section, "Width") || _ini.HasKey(section, "Height"))
            SLOG_WARN("[ServerConfig] [{}] Width·Height 는 더 이상 안 읽습니다 — 맵 크기는 MapTable.csv 에 있습니다", section);

        MapOps ops;
        ops.sectorSize           = _ini.GetInt(section, "SectorSize", mapDefault.sectorSize);
        ops.maxPlayersPerChannel = _ini.GetInt(section, "MaxPlayersPerChannel", mapDefault.maxPlayersPerChannel);
        ops.channelIdleCloseSec  = _ini.GetInt(section, "ChannelIdleCloseSec", mapDefault.channelIdleCloseSec);
        if (ops.channelIdleCloseSec < 0 || ops.channelIdleCloseSec > CHANNEL_IDLE_CLOSE_SEC_MAX)
        {
            SLOG_ERROR("[ServerConfig] [{}] ChannelIdleCloseSec({}) out of range (0~{}). Using [MapDefault] {}.",
                       section, ops.channelIdleCloseSec, CHANNEL_IDLE_CLOSE_SEC_MAX, mapDefault.channelIdleCloseSec);
            ops.channelIdleCloseSec = mapDefault.channelIdleCloseSec;
        }
        return ops;
    }

private:
    CIniFile _ini;   // Load 가 채운다 — 파일이 없으면 빈 채로 남아 GetInt 가 기본값을 준다

    // "0-5" 또는 "3" 형태의 물리코어 범위 → 논리코어 비트마스크.
    // 가정: 물리코어 k = 논리코어 2k, 2k+1 (Intel HT 표준 매핑).
    // 빈 문자열·숫자 아님 → 0(미적용).
    static unsigned long long ParsePhysicalCoreMask(const std::string& str)
    {
        const char* s = str.c_str();
        char* end = nullptr;
        long first = std::strtol(s, &end, 10);
        if (end == s) return 0;                          // 숫자로 시작 안 함
        long last = first;
        if (*end == '-') last = std::strtol(end + 1, &end, 10);
        if (first < 0 || last < first) return 0;
        if (last > 31) last = 31;                        // 64비트 마스크 상한 (물리코어 0~31)
        unsigned long long mask = 0;
        for (long k = first; k <= last; ++k)
            mask |= (0x3ull << (2 * k));                 // HT 형제 2논리코어
        return mask;
    }

    // GameCore 문자열 → gameCore/gameCoreMask/ioCoreMask 도출. affinityMask(ServerCores)가 선행돼야 함.
    // 빈값·비숫자·범위밖·ServerCores밖·남는코어없음 중 하나라도면 격리 off(전부 0/-1)로 두고 WARN.
    void DeriveGameCoreIsolation(const std::string& str)
    {
        gameCore = -1; gameCoreMask = 0; ioCoreMask = 0;
        if (str.empty())
            return;                                       // 빈값 = 격리 off (기본)

        const char* s = str.c_str();
        char* end = nullptr;
        long core = std::strtol(s, &end, 10);
        if (end == s || core < 0 || core > 31)
        {
            SLOG_WARN("[ServerConfig] GameCore '{}' 무시 — 물리코어 숫자(0~31)가 아님", str);
            return;
        }
        if (affinityMask == 0)
        {
            SLOG_WARN("[ServerConfig] GameCore={} 무시 — ServerCores 미설정(프로세스 미고정이라 격리 불가)", core);
            return;
        }
        const unsigned long long gm = (0x3ull << (2 * core));   // 게임코어 HT 논리쌍
        if ((gm & affinityMask) != gm)
        {
            SLOG_WARN("[ServerConfig] GameCore={} 무시 — ServerCores(0x{:X}) 밖의 코어", core, affinityMask);
            return;
        }
        const unsigned long long io = affinityMask & ~gm;       // 나머지 코어(=I/O)
        if (io == 0)
        {
            SLOG_WARN("[ServerConfig] GameCore={} 무시 — I/O에 남는 코어 없음(ServerCores 물리코어 2개 이상 필요)", core);
            return;
        }
        gameCore = static_cast<int>(core);
        gameCoreMask = gm;
        ioCoreMask   = io;
    }

    static ServerMode ParseServerMode(const std::string& s)
    {
        if (s == "GameCodiEchoTest")    return ServerMode::GameCodiEchoTest;
        if (s == "NetWorkLib_EchoTest") return ServerMode::NetWorkLib_EchoTest;
        if (s == "GameServer")          return ServerMode::GameServer;

        SLOG_WARN("[ServerConfig] Unknown Mode '{}'. Defaulting to GameServer.", s);
        return ServerMode::GameServer;
    }

    void PrintConfig() const
    {
        const char* modeName = "Unknown";
        switch (mode)
        {
        case ServerMode::GameCodiEchoTest:    modeName = "GameCodiEchoTest";    break;
        case ServerMode::NetWorkLib_EchoTest: modeName = "NetWorkLib_EchoTest"; break;
        case ServerMode::GameServer:          modeName = "GameServer";          break;
        }

        SLOG_INFO("[ServerConfig] Loaded from INI");
        SLOG_INFO("  Mode        : {}", modeName);
        SLOG_INFO("  Port        : {}", port);
        SLOG_INFO("  MaxClients  : {}", maxClients);
        SLOG_INFO("  MonitorPort : {}", monitorPort);
        SLOG_INFO("  MonitorOn   : {}", monitorEnabled ? "true" : "false");
        SLOG_INFO("  Affinity    : 0x{:X}", affinityMask);
        SLOG_INFO("  WorkerThr   : {} (0=auto)", workerThreads);
        SLOG_INFO("  SendWkr     : {} (0/1=single)", sendWorkers);
        SLOG_INFO("  RioWkr      : {} (0=auto 2, RIO build only)", rioWorkers);
        SLOG_INFO("  ComplBatch  : {} (0=GQCS one-at-a-time, N=GQCSEx cap)", completionBatch);
        SLOG_INFO("  SendDepth   : {} (1=1-pending, pow2 only: 1/2/4/8)", sendDepth);
        SLOG_INFO("  EvtQAccept  : {} (0=off, 넘으면 신규 accept 거절)", eventQueueAcceptLimit);
        if (gameCore >= 0)
            SLOG_INFO("  CoreIso     : ON GameCore={} game=0x{:X} io=0x{:X}", gameCore, gameCoreMask, ioCoreMask);
        else
            SLOG_INFO("  CoreIso     : off (GameCore 미설정)");
        SLOG_INFO("  DB          : {}:{} db={} user={} workers={} save={}s qmax={}",
                  dbHost, dbPort, dbDatabase, dbUser, dbWorkers, dbSavePeriodSec, dbQueueMax);
        SLOG_INFO("  MapDefault  : sector {} · channel cap {} · empty channel close {}s (0=off) (맵 목록·크기는 MapTable.csv)",
                  mapDefault.sectorSize, mapDefault.maxPlayersPerChannel, mapDefault.channelIdleCloseSec);
        SLOG_INFO("  Speed       : player {} (칸/초, 0=기본 — 25~50 무작위)", playerSpeed);
        SLOG_INFO("  Zone        : enter code ttl {}s · dev enter {} · dev admin {}",
                  enterCodeTtlSec, allowDevEnter ? "on" : "off", allowDevAdmin ? "on" : "off");
        SLOG_INFO("  ServerLink  : {} · zone server {} · web {}",
                  useServerLink ? "on" : "off", zoneServerId, publicWsAddr);
        SLOG_INFO("  Mail        : fee {} · expire {}d · max unread {}", mailSendFee, mailExpireDays, mailMaxUnread);
    }
};
