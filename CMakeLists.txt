cmake_minimum_required(VERSION 3.20)
project(MMO LANGUAGES CXX)

# C++17 (기존 vcxproj: stdcpp17)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 단일구성 제너레이터(Ninja 등) 기본 Release — 기존 검증 기준
if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# MySQL 8.0 설치 경로 (필요 시 -DMYSQL_DIR=... 로 override)
set(MYSQL_DIR "C:/Program Files/MySQL/MySQL Server 8.0" CACHE PATH "MySQL install dir")

set(SRV_DIR   ${CMAKE_CURRENT_SOURCE_DIR}/MMOServer/MMOServer)   # 게임 계층
set(CORE_BASE ${CMAKE_CURRENT_SOURCE_DIR}/ServerCore/Base)       # 토대 계층
set(CORE_NET  ${CMAKE_CURRENT_SOURCE_DIR}/ServerCore/Network)    # 전송 계층

# ─────────────────────────────────────────────────────────────
#  LockFree 저장소 위치 — 이 저장소의 서브모듈 (github.com/cocoz93/LockFree)
#    소스에 상대경로를 박지 않는다. 박으면 폴더 배치가 코드에 들어가서
#    옮기는 순간 C1083으로 죽고, 원인이 에러 메시지에 안 보인다.
#    다른 자리에 둔 사본을 쓰려면 -DLOCKFREE_DIR=<경로> 로 넘길 것.
#    ※ ServerCore 도 같은 이름의 캐시 변수를 쓴다. 여기서 먼저 정하므로
#      서브모듈 쪽 기본값(형제 폴더)은 적용되지 않는다 — 의도한 동작이다.
# ─────────────────────────────────────────────────────────────
set(LOCKFREE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/LockFree/LockFree_Test"
    CACHE PATH "LockFree 저장소의 LockFree_Test 디렉터리")

if(NOT EXISTS "${LOCKFREE_DIR}/LockFree/LockFreeQueue.h")
    message(FATAL_ERROR
        "LockFree 서브모듈이 비어 있습니다: ${LOCKFREE_DIR}\n"
        "  git submodule update --init\n"
        "  또는 다른 사본을 쓰려면 -DLOCKFREE_DIR=<LockFree_Test 경로>")
endif()

# DB 워커는 MySQL 서버가 있어야 뜬다. 4단계(네트워크 뼈대) 검증에는 불필요하므로
#   리눅스 타겟에서는 기본 꺼 둔다. 5단계 실동작에서 -DMMO_USE_DB=ON으로 켠다.
#   ※ 라이브러리 정의보다 먼저 와야 한다 — 매크로를 세 타겟에 똑같이 걸어야 ODR이 깨지지 않는다.
option(MMO_USE_DB "리눅스 서버에서 DB 워커 사용" OFF)

# ─────────────────────────────────────────────────────────────
#  플랫폼 전역 옵션 — 타겟 정의보다 먼저
#    add_compile_options는 "이후 정의되는" 타겟에만 적용된다. 라이브러리를 아래에
#    정의하므로 여기서 걸어야 세 타겟이 같은 플래그로 컴파일된다.
# ─────────────────────────────────────────────────────────────
if(UNIX)
    # 16바이트 CAS(cmpxchg16b) — LockFree의 128비트 CAS는 이 플래그가 없으면 인라인되지 않고
    #   libatomic 호출로 내려간다. LockFreeCompat.h가 #error로 막아 두긴 했지만, 여기서
    #   전역으로 걸어야 앞으로 추가될 타겟(epoll 백엔드 등)이 빠뜨릴 일이 없다.
    #   (libatomic 링크는 불필요 — __sync 경로가 인라인이라 외부 호출이 남지 않는다)
    add_compile_options(-mcx16)

    # backtrace_symbols_fd가 함수명을 찍으려면 실행 파일의 심볼이 동적 심볼 테이블에 있어야 한다.
    #   기본 링크는 실행 파일 심볼을 export하지 않아, 크래시 로그가 주소만 남고 이름이 사라진다.
    #   (Windows는 PDB를 읽어 해결하므로 대응하는 설정이 없다)
    add_link_options(-rdynamic)
endif()

# ═════════════════════════════════════════════════════════════
#  ServerBaseLib — 토대 계층 (직렬화 버퍼 · 락프리 설정 · 코어 친화도 · 로거)
#    게임도 네트워크도 모른다. 위 두 계층이 공통으로 딛는 바닥이다.
#    컴파일 설정을 PUBLIC으로 거는 이유 — 소비자 타겟에 그대로 전파되어야
#    매크로가 갈리지 않는다(갈리면 구조체 레이아웃이 달라져 조용히 깨진다).
# ═════════════════════════════════════════════════════════════
add_library(ServerBaseLib STATIC
    ${CORE_BASE}/SerialBuffer.cpp
    ${CORE_BASE}/LockFreeConfig.cpp
    ${CORE_BASE}/CoreAffinity.cpp
    ${CORE_BASE}/Common/Logger.cpp
)

target_include_directories(ServerBaseLib PUBLIC
    ${CORE_BASE}               # <RingBuffer.h> · <Common/…> · "Platform/Platform.h"
    ${CORE_BASE}/ThirdParty    # spdlog·fmt·httplib (헤더온리 번들 — 리포에 담겨 있다)
    ${LOCKFREE_DIR}            # 형제 저장소 — <LockFree/…> 로 열린다
)

target_compile_features(ServerBaseLib PUBLIC cxx_std_17)

target_compile_definitions(ServerBaseLib PUBLIC
    USE_SPDLOG_LOGGER
)

if(WIN32)
    target_compile_definitions(ServerBaseLib PUBLIC
        _CONSOLE
        UNICODE
        _UNICODE
    )
endif()

if(MSVC)
    # 공통: UTF-8 소스, 표준 준수(/permissive-), SDL, 다중 컴파일
    target_compile_options(ServerBaseLib PUBLIC /utf-8 /permissive- /sdl /MP)
    # Release: 함수단위링크(/Gy)·인트린식(/Oi)·전체프로그램최적화(/GL)
    #   ※ PUBLIC이어야 라이브러리 경계를 넘어 인라인이 유지된다. PRIVATE으로 두면
    #     빌드는 되는데 경계에서 인라인이 끊겨 수치만 조용히 나빠진다.
    target_compile_options(ServerBaseLib PUBLIC $<$<CONFIG:Release>:/Gy /Oi /GL>)
endif()

if(UNIX)
    target_link_libraries(ServerBaseLib PUBLIC pthread)
endif()

# ═════════════════════════════════════════════════════════════
#  ServerNetworkLib — 전송 계층 (수용·세션·전송 팔)
#    게임 로직을 모른다. 와이어 헤더(NetHeader.h)까지만 안다.
#    전송 팔만 플랫폼별로 갈린다 — Windows는 IOCP/RIO, Linux는 epoll.
# ═════════════════════════════════════════════════════════════
add_library(ServerNetworkLib STATIC
    ${CORE_NET}/IOCPServer.cpp
    ${CORE_NET}/UdpEndpoint.cpp          # UDP 부품 — 설정 확인 · 통계 · 팔로 넘기기
)

if(WIN32)
    target_sources(ServerNetworkLib PRIVATE
        ${CORE_NET}/Transport_Iocp.cpp   # 완료포트 팔 (RIO 빌드에서는 빈 번역단위)
        ${CORE_NET}/Transport_Rio.cpp    # RIO 팔 (IOCP 빌드에서는 빈 번역단위)
        ${CORE_NET}/UdpEndpoint_Win.cpp  # UDP 부품 Windows 팔 둘(보통 · RIO — 빌드가 아니라 실행 때 고름)
    )
else()
    target_sources(ServerNetworkLib PRIVATE
        ${CORE_NET}/Transport_Epoll.cpp
        ${CORE_NET}/UdpEndpoint_Linux.cpp   # UDP 부품 리눅스 팔(recvmmsg · sendmmsg · epoll)
    )
endif()

target_include_directories(ServerNetworkLib PUBLIC
    ${CORE_NET}                          # "IOCPServer.h" · "RioApi.h" · "NetIoModel.h" · "NetHeader.h"
)

target_link_libraries(ServerNetworkLib PUBLIC ServerBaseLib)

# ══════════════════════════════════════════════
#  ServerCommonLib — 세 서버가 같이 쓰는 부품 (설정·표 읽기 · DB · 지표 · 종료 기다림 · 로비 고리 · 서버 간 연결)
#    게임 규칙을 모른다. 코어 저장소로 안 올리는 까닭 — MySQL 을 알고, 이 게임 묶음만 쓴다.
#    포함은 <Data/GameDataCsv.h> 처럼 ServerCommon 뿌리에서 쓴다.
# ══════════════════════════════════════════════
set(COMMON_DIR ${CMAKE_CURRENT_SOURCE_DIR}/ServerCommon)

add_library(ServerCommonLib STATIC
    ${COMMON_DIR}/Data/GameDataCsv.cpp
    ${COMMON_DIR}/Data/JobTable.cpp
    ${COMMON_DIR}/Db/DbConnection.cpp
    ${COMMON_DIR}/Db/DbPipeline.cpp
    ${COMMON_DIR}/Link/LinkConnector.cpp
    ${COMMON_DIR}/Link/ServerLinkConfig.cpp
    ${COMMON_DIR}/Link/LinkPeers.cpp
    ${COMMON_DIR}/Link/LinkRequests.cpp
    ${COMMON_DIR}/Deployment/Rollout.cpp
    ${COMMON_DIR}/Lobby/LobbyConfig.cpp
    ${COMMON_DIR}/Lobby/LobbyLoop.cpp
    ${COMMON_DIR}/Lobby/PacketTable.cpp
    ${COMMON_DIR}/Monitoring/CoreMetrics.cpp
    ${COMMON_DIR}/Monitoring/MetricsEndpoint.cpp
    ${COMMON_DIR}/Process/ShutdownWait.cpp
)

target_include_directories(ServerCommonLib PUBLIC
    ${COMMON_DIR}                        # <Data/…> · <Config/…> · <Db/…> · <Monitoring/…> · <Process/…> · <Lobby/…> · <Link/…>
    ${CMAKE_CURRENT_SOURCE_DIR}/Shared   # <Identity/…> · <Protocol/…> · <Text/…>
)

target_link_libraries(ServerCommonLib PUBLIC ServerNetworkLib)

if(WIN32)
    target_include_directories(ServerCommonLib PUBLIC ${MYSQL_DIR}/include)
    # libmysql.lib 는 소스의 #pragma comment(lib)로 자동 링크 → lib 디렉토리만 링크경로에
    target_link_directories(ServerCommonLib PUBLIC ${MYSQL_DIR}/lib)
else()
    target_include_directories(ServerCommonLib PUBLIC /usr/include/mysql)
    find_package(OpenSSL REQUIRED COMPONENTS Crypto)
    target_link_libraries(ServerCommonLib PUBLIC mysqlclient OpenSSL::Crypto)
endif()

# ═════════════════════════════════════════════════════════════
#  MMOServer / mmo_server — 게임 계층 실행 파일
#    이름을 플랫폼별로 가른 채 유지한다. Run/bin 의 exe 이름과 위치에
#    실행용 배치 15개가 걸려 있어서, 통일하면 그것들이 한꺼번에 깨진다.
# ═════════════════════════════════════════════════════════════
set(GAME_SOURCES
    ${SRV_DIR}/main.cpp
    ${SRV_DIR}/GameServer.cpp
    ${SRV_DIR}/SessionHub.cpp
    ${SRV_DIR}/SelfNotifier.cpp
    ${SRV_DIR}/SightBroadcaster.cpp
    ${SRV_DIR}/CharacterStore.cpp
    ${SRV_DIR}/PlayerPlacement.cpp
    ${SRV_DIR}/ItemHandler.cpp
    ${SRV_DIR}/PartyHandler.cpp
    ${SRV_DIR}/RewardHandler.cpp
    ${SRV_DIR}/CombatHandler.cpp
    ${SRV_DIR}/MonsterHandler.cpp
    ${SRV_DIR}/NpcHandler.cpp
    ${SRV_DIR}/NpcLookup.cpp
    ${SRV_DIR}/ShopHandler.cpp
    ${SRV_DIR}/StorageHandler.cpp
    ${SRV_DIR}/EnhanceHandler.cpp
    ${SRV_DIR}/TradeHandler.cpp
    ${SRV_DIR}/DuelHandler.cpp
    ${SRV_DIR}/MailHandler.cpp
    ${SRV_DIR}/AccountMailClient.cpp
    ${SRV_DIR}/MoveHandler.cpp
    ${SRV_DIR}/EnterGate.cpp
    ${SRV_DIR}/ZoneLink.cpp
    ${SRV_DIR}/ChannelListFlow.cpp
    ${SRV_DIR}/ChannelMoveFlow.cpp
    ${SRV_DIR}/WorldLink.cpp
    ${SRV_DIR}/LinkOnlineList.cpp
    ${SRV_DIR}/EntryHandler.cpp
    ${SRV_DIR}/JobHandler.cpp
    ${SRV_DIR}/ChatHandler.cpp
    ${SRV_DIR}/WhisperHandler.cpp
    ${SRV_DIR}/FriendBook.cpp
    ${SRV_DIR}/FriendHandler.cpp
    ${SRV_DIR}/CommandHandler.cpp
    ${SRV_DIR}/MapManager.cpp
    ${SRV_DIR}/SectorManager.cpp
    ${SRV_DIR}/Zone.cpp
    ${SRV_DIR}/Player.cpp
    ${SRV_DIR}/Character.cpp
    ${SRV_DIR}/CharacterComponents.cpp
    ${SRV_DIR}/Monster.cpp
    ${SRV_DIR}/MonsterAI.cpp
    ${SRV_DIR}/MonsterManager.cpp
    ${SRV_DIR}/Npc.cpp
    ${SRV_DIR}/NpcManager.cpp
    ${SRV_DIR}/GroundItemManager.cpp
    ${SRV_DIR}/Actor.cpp
    ${SRV_DIR}/Combat.cpp
    ${SRV_DIR}/CombatSystem.cpp
    ${SRV_DIR}/StatSystem.cpp
    ${SRV_DIR}/StatSync.cpp
    ${SRV_DIR}/ItemSystem.cpp
    ${SRV_DIR}/ShopSystem.cpp
    ${SRV_DIR}/StorageSystem.cpp
    ${SRV_DIR}/EnhanceSystem.cpp
    ${SRV_DIR}/EnhanceTable.cpp
    ${SRV_DIR}/TradeSystem.cpp
    ${SRV_DIR}/DuelSystem.cpp
    ${SRV_DIR}/MailSystem.cpp
    ${SRV_DIR}/SkillSystem.cpp
    ${SRV_DIR}/BuffSystem.cpp
    ${SRV_DIR}/PartyCopy.cpp
    ${SRV_DIR}/Room.cpp
    ${SRV_DIR}/LevelTable.cpp
    ${SRV_DIR}/GameDataFiles.cpp
    ${SRV_DIR}/MapTable.cpp
    ${SRV_DIR}/PortalTable.cpp
    ${SRV_DIR}/BlockTable.cpp
    ${SRV_DIR}/NpcTable.cpp
    ${SRV_DIR}/ItemTable.cpp
    ${SRV_DIR}/ShopTable.cpp
    ${SRV_DIR}/Inventory.cpp
    ${SRV_DIR}/MonsterTable.cpp
    ${SRV_DIR}/SpawnRegionTable.cpp
    ${SRV_DIR}/DropTable.cpp
    ${SRV_DIR}/BuffTable.cpp
    ${SRV_DIR}/SkillTable.cpp
    ${SRV_DIR}/MonsterSkillTable.cpp
    ${SRV_DIR}/QuestTable.cpp
    ${SRV_DIR}/QuestLog.cpp
    ${SRV_DIR}/QuestRules.cpp
    ${SRV_DIR}/QuestSystem.cpp
    ${SRV_DIR}/QuestHandler.cpp
    ${SRV_DIR}/DB/DBWorker.cpp
    ${SRV_DIR}/CooldownBuffBlob.cpp
    ${SRV_DIR}/RoomLockoutBlob.cpp
)

if(WIN32)

add_executable(MMOServer ${GAME_SOURCES})

set(MMO_ZONE_BUILD "1" CACHE STRING "Positive deployment build number")
set_property(SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/MMOServer/MMOServer/GameServer.cpp APPEND PROPERTY COMPILE_DEFINITIONS MMO_ZONE_BUILD=${MMO_ZONE_BUILD})
target_link_libraries(MMOServer PRIVATE ServerCommonLib)

target_include_directories(MMOServer PRIVATE
    ${SRV_DIR}                           # "BuildConfig.h" 등 게임 헤더 (DB/ 하위에서도 이름만으로 열린다)
    ${CMAKE_CURRENT_SOURCE_DIR}/Shared   # <Protocol/Protocol.h> — 게임 패킷 정의 (클라와 공유) · <World/WalkGrid.h> — 막힌 칸 격자 (콘솔 클라와 공유)
    ${MYSQL_DIR}/include                 # MySQL C API (DBWorker 전용)
)

if(MSVC)
    # 링크 옵션은 기존 MMOServer.vcxproj 가 내던 것과 같게 맞춰 둔다 — 실측 기준선이
    #   그 바이너리로 쌓여 있어서다. 2026-09-17 실측으로 확인한 두 가지:
    #
    #   /OPT:REF·/OPT:ICF 를 켜지 않는다 — 켜면 죽은 코드가 빠져 exe가 638KB 작아지지만
    #     (799,232 vs 1,477,632), 기존 vcxproj는 `/DEBUG` 탓에 링커가 이 둘을 자동으로 꺼 왔다.
    #     서버 한 대에서 도는 물건이라 크기 이득이 없다. 성능을 재 보고 싶으면 그때 A/B로.
    #
    #   /LTCG 가 아니라 /LTCG:incremental — 이 한 글자가 40,448B 를 갈랐다.
    #     기존 vcxproj가 증분 LTCG를 쓰고 있었고, 맞추니 차이가 512B(0.036%)로 줄었다.
    #     남은 512B는 lib 3개로 나눈 것 자체의 영향(분할 전후 비교에서도 같은 512B).
    target_link_options(MMOServer PRIVATE /SUBSYSTEM:CONSOLE /DEBUG
                        $<$<CONFIG:Release>:/LTCG:incremental>)
    # libmysql.lib 는 소스의 #pragma comment(lib)로 자동 링크 → lib 디렉토리만 링크경로에
    target_link_directories(MMOServer PRIVATE ${MYSQL_DIR}/lib)
endif()

# 배포 시험에서만 쓰는 DB 실패 주입 실행본. 일반 빌드·Run/bin과 분리한다.
add_executable(rollout_fault_server EXCLUDE_FROM_ALL ${GAME_SOURCES})
target_link_libraries(rollout_fault_server PRIVATE ServerCommonLib)
target_include_directories(rollout_fault_server PRIVATE $<TARGET_PROPERTY:MMOServer,INCLUDE_DIRECTORIES>)
target_compile_definitions(rollout_fault_server PRIVATE USE_DB_FAULT_INJECT=1)
target_link_directories(rollout_fault_server PRIVATE ${MYSQL_DIR}/lib)
set_target_properties(rollout_fault_server PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY_RELEASE ${CMAKE_CURRENT_BINARY_DIR}/fault
)

# 실제 코드가 달라지는 다음 버전 시험 전용. 일반 실행본에는 정의를 전달하지 않는다.
add_executable(rollout_patch_server EXCLUDE_FROM_ALL ${GAME_SOURCES})
target_link_libraries(rollout_patch_server PRIVATE ServerCommonLib)
target_include_directories(rollout_patch_server PRIVATE $<TARGET_PROPERTY:MMOServer,INCLUDE_DIRECTORIES>)
target_compile_definitions(rollout_patch_server PRIVATE MMO_TEST_ROLL_PATCH=1)
target_link_directories(rollout_patch_server PRIVATE ${MYSQL_DIR}/lib)
set_target_properties(rollout_patch_server PROPERTIES RUNTIME_OUTPUT_DIRECTORY_RELEASE ${CMAKE_CURRENT_BINARY_DIR}/patch)

# 출력물을 기존 .sln과 동일하게 Run/bin 에 (런타임 DLL·INI가 거기 있음)
set_target_properties(MMOServer PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY         ${CMAKE_CURRENT_SOURCE_DIR}/Run/bin
    RUNTIME_OUTPUT_DIRECTORY_RELEASE ${CMAKE_CURRENT_SOURCE_DIR}/Run/bin
    RUNTIME_OUTPUT_DIRECTORY_DEBUG   ${CMAKE_CURRENT_SOURCE_DIR}/Run/bin
)
endif()  # WIN32

if(UNIX)

add_executable(mmo_server ${GAME_SOURCES})

target_link_libraries(mmo_server PRIVATE ServerCommonLib mysqlclient)

target_include_directories(mmo_server PRIVATE
    ${SRV_DIR}                           # "BuildConfig.h" 등 게임 헤더 (DB/ 하위에서도 이름만으로 열린다)
    ${CMAKE_CURRENT_SOURCE_DIR}/Shared   # <Protocol/Protocol.h> — 게임 패킷 정의 (클라와 공유) · <World/WalkGrid.h> — 막힌 칸 격자 (콘솔 클라와 공유)
    /usr/include/mysql
)

# DB 워커 스위치는 게임 토글이다 — 코어 라이브러리가 아니라 게임 타겟에 건다.
#   BuildConfig.h 가 #ifndef 가드로 받으므로 여기서 정하면 그 값이 이긴다.
target_compile_definitions(mmo_server PRIVATE
    $<$<NOT:$<BOOL:${MMO_USE_DB}>>:USE_DB_WORKER=0>
)

set_target_properties(mmo_server PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/Run/bin)

# ─────────────────────────────────────────────────────────────
#  epoll 에코 PoC (Linux) — Phase 2 툴체인/이벤트 루프 검증용
#  게임서버 본체와 무관한 독립 실행파일 (LockFree 포팅 전 단계)
# ─────────────────────────────────────────────────────────────
add_executable(epoll_echo_poc
    ${SRV_DIR}/poc/epoll_echo_main.cpp
)
target_compile_features(epoll_echo_poc PRIVATE cxx_std_17)
set_target_properties(epoll_echo_poc PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/Run/bin)

# LockFree 헤더 리눅스 컴파일 검증 — 서버 본체가 리눅스에서 열리기 전(4단계)까지
#   이식 상태를 지키는 회귀 방지 타겟. 헤더는 형제 저장소를 본다(LockFreeConfig.h).
add_executable(lockfree_headers_check
    ${SRV_DIR}/poc/lockfree_headers_check.cpp
    ${CORE_BASE}/LockFreeConfig.cpp
)
target_include_directories(lockfree_headers_check PRIVATE
    ${CORE_BASE}
    ${CORE_BASE}/ThirdParty
    ${LOCKFREE_DIR}
)
target_compile_features(lockfree_headers_check PRIVATE cxx_std_17)
set_target_properties(lockfree_headers_check PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/Run/bin)

endif()  # UNIX

# ═══════════════════════════════════════════════════════════
#  AccountServer / account_server — 계정 서버 실행 파일
#    이름을 플랫폼별로 가르는 규칙은 존 서버와 같다. 출력도 같은 Run/bin(런타임 DLL·INI가 거기 있음)
# ═══════════════════════════════════════════════════════════
set(ACCOUNT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/AccountServer)

# 네트워크 없는 부품 — 단위 시험이 같이 빌드한다
set(ACCOUNT_LOGIC_SOURCES
    ${ACCOUNT_DIR}/AccountRules.cpp
    ${ACCOUNT_DIR}/AuthTokenLedger.cpp
    ${ACCOUNT_DIR}/AccountDb.cpp
)

set(ACCOUNT_SOURCES
    ${ACCOUNT_LOGIC_SOURCES}
    ${ACCOUNT_DIR}/main.cpp
    ${ACCOUNT_DIR}/AccountServer.cpp
    ${ACCOUNT_DIR}/AccountServerConfig.cpp
    ${ACCOUNT_DIR}/AccountLoginFlow.cpp
    ${ACCOUNT_DIR}/TokenCheckFlow.cpp
    ${ACCOUNT_DIR}/AccountMailFlow.cpp
    ${ACCOUNT_DIR}/AccountMetrics.cpp
)

if(WIN32)
    set(ACCOUNT_TARGET AccountServer)
else()
    set(ACCOUNT_TARGET account_server)
endif()

add_executable(${ACCOUNT_TARGET} ${ACCOUNT_SOURCES})
target_link_libraries(${ACCOUNT_TARGET} PRIVATE ServerCommonLib)
target_include_directories(${ACCOUNT_TARGET} PRIVATE ${ACCOUNT_DIR})
if(MSVC)
    target_link_options(${ACCOUNT_TARGET} PRIVATE /SUBSYSTEM:CONSOLE /DEBUG
                        $<$<CONFIG:Release>:/LTCG:incremental>)
endif()
set_target_properties(${ACCOUNT_TARGET} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY         ${CMAKE_CURRENT_SOURCE_DIR}/Run/bin
    RUNTIME_OUTPUT_DIRECTORY_RELEASE ${CMAKE_CURRENT_SOURCE_DIR}/Run/bin
    RUNTIME_OUTPUT_DIRECTORY_DEBUG   ${CMAKE_CURRENT_SOURCE_DIR}/Run/bin
)

# ═══════════════════════════════════════════════════════════
#  CharacterServer / character_server — 캐릭터 서버 실행 파일 (계정 서버와 같은 꼴)
# ═══════════════════════════════════════════════════════════
set(CHAR_DIR ${CMAKE_CURRENT_SOURCE_DIR}/CharacterServer)

# 네트워크 없는 부품 — 단위 시험이 같이 빌드한다
set(CHAR_LOGIC_SOURCES
    ${CHAR_DIR}/CharacterRules.cpp
    ${CHAR_DIR}/CharSessionTable.cpp
    ${CHAR_DIR}/ZoneDirectory.cpp
    ${CHAR_DIR}/LookTable.cpp
    ${CHAR_DIR}/CharacterDb.cpp
)

set(CHAR_SOURCES
    ${CHAR_LOGIC_SOURCES}
    ${CHAR_DIR}/main.cpp
    ${CHAR_DIR}/CharacterServer.cpp
    ${CHAR_DIR}/CharacterServerConfig.cpp
    ${CHAR_DIR}/CharLoginFlow.cpp
    ${CHAR_DIR}/RosterFlow.cpp
    ${CHAR_DIR}/SelectFlow.cpp
    ${CHAR_DIR}/HandoffFlow.cpp
    ${CHAR_DIR}/ZoneLinkFlow.cpp
    ${CHAR_DIR}/CharacterMetrics.cpp
)

if(WIN32)
    set(CHAR_TARGET CharacterServer)
else()
    set(CHAR_TARGET character_server)
endif()

add_executable(${CHAR_TARGET} ${CHAR_SOURCES})
target_link_libraries(${CHAR_TARGET} PRIVATE ServerCommonLib)
target_include_directories(${CHAR_TARGET} PRIVATE ${CHAR_DIR})
if(MSVC)
    target_link_options(${CHAR_TARGET} PRIVATE /SUBSYSTEM:CONSOLE /DEBUG
                        $<$<CONFIG:Release>:/LTCG:incremental>)
endif()
set_target_properties(${CHAR_TARGET} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY         ${CMAKE_CURRENT_SOURCE_DIR}/Run/bin
    RUNTIME_OUTPUT_DIRECTORY_RELEASE ${CMAKE_CURRENT_SOURCE_DIR}/Run/bin
    RUNTIME_OUTPUT_DIRECTORY_DEBUG   ${CMAKE_CURRENT_SOURCE_DIR}/Run/bin
)

# ═══════════════════════════════════════════════════════════
#  WorldServer / world_server — 월드 서버 실행 파일 (DB 없음 — 나머지는 캐릭터 서버와 같은 꼴)
# ═══════════════════════════════════════════════════════════
set(WORLD_DIR ${CMAKE_CURRENT_SOURCE_DIR}/WorldServer)

# 네트워크 없는 부품 — 단위 시험이 같이 빌드한다
set(WORLD_LOGIC_SOURCES
    ${WORLD_DIR}/WorldPresence.cpp
    ${WORLD_DIR}/ChannelTable.cpp
    ${WORLD_DIR}/PartySystem.cpp
    ${WORLD_DIR}/WorldMetrics.cpp
    ${WORLD_DIR}/FriendWatch.cpp
)

set(WORLD_SOURCES
    ${WORLD_LOGIC_SOURCES}
    ${WORLD_DIR}/main.cpp
    ${WORLD_DIR}/WorldServer.cpp
    ${WORLD_DIR}/WorldServerConfig.cpp
    ${WORLD_DIR}/PartyFlow.cpp
    ${WORLD_DIR}/AccountMailRelay.cpp
    ${WORLD_DIR}/MailSignalRelay.cpp
    ${WORLD_DIR}/WhisperRelay.cpp
    ${WORLD_DIR}/FriendRelay.cpp
)

if(WIN32)
    set(WORLD_TARGET WorldServer)
else()
    set(WORLD_TARGET world_server)
endif()

add_executable(${WORLD_TARGET} ${WORLD_SOURCES})
target_link_libraries(${WORLD_TARGET} PRIVATE ServerCommonLib)
target_include_directories(${WORLD_TARGET} PRIVATE ${WORLD_DIR})
if(MSVC)
    target_link_options(${WORLD_TARGET} PRIVATE /SUBSYSTEM:CONSOLE /DEBUG
                        $<$<CONFIG:Release>:/LTCG:incremental>)
endif()
set_target_properties(${WORLD_TARGET} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY         ${CMAKE_CURRENT_SOURCE_DIR}/Run/bin
    RUNTIME_OUTPUT_DIRECTORY_RELEASE ${CMAKE_CURRENT_SOURCE_DIR}/Run/bin
    RUNTIME_OUTPUT_DIRECTORY_DEBUG   ${CMAKE_CURRENT_SOURCE_DIR}/Run/bin
)

# ─────────────────────────────────────────────────────────────
#  시험 — 외부 라이브러리 없음, 실패하면 종료 값 1. 빌드 폴더에 남기고 Run/bin에 안 넣는다
# ─────────────────────────────────────────────────────────────
add_executable(core_link_test ${CMAKE_CURRENT_SOURCE_DIR}/Tests/CoreLinkTest.cpp)
target_link_libraries(core_link_test PRIVATE ServerNetworkLib)

# 자르기 부품(전체 길이 머리 · 몸 길이 머리 · 줄 단위)은 부품과 링만 · 큰 버퍼 풀은 서버를 띄워 본다
add_executable(framer_test ${CMAKE_CURRENT_SOURCE_DIR}/Tests/FramerTest.cpp)
target_link_libraries(framer_test PRIVATE ServerNetworkLib)
# 받은 것 넘길 곳(CRecvSink) — 서버를 하나 띄워 접속 · 받음 · 끊김이 큐 대신 부품으로 가는지 (서버는 프로세스에 하나라 자르기 시험과 따로)
add_executable(recv_sink_test ${CMAKE_CURRENT_SOURCE_DIR}/Tests/RecvSinkTest.cpp)
target_link_libraries(recv_sink_test PRIVATE ServerNetworkLib)
# UDP 부품(CUdpEndpoint) — 루프백 끝점 둘 · Windows 는 보통 · RIO 두 팔을 같은 대본으로 돌려 결과를 대조
add_executable(udp_endpoint_test ${CMAKE_CURRENT_SOURCE_DIR}/Tests/UdpEndpointTest.cpp)
target_link_libraries(udp_endpoint_test PRIVATE ServerNetworkLib)
# 접속 보탬 — 생성자 포트 0(듣기 없음) · 접속 알림 주소 · 끊긴 까닭 · 거절 알림. 판마다 프로세스를 따로 띄운다(서버는 프로세스에 하나)
#   Windows 는 이 프로세스의 듣기 소켓을 세려고 iphlpapi(GetExtendedTcpTable)
add_executable(conn_extras_test ${CMAKE_CURRENT_SOURCE_DIR}/Tests/ConnExtrasTest.cpp)
target_link_libraries(conn_extras_test PRIVATE ServerNetworkLib)
if(WIN32)
    target_link_libraries(conn_extras_test PRIVATE iphlpapi)
endif()

add_executable(server_common_test ${CMAKE_CURRENT_SOURCE_DIR}/Tests/ServerCommonTest.cpp)
target_link_libraries(server_common_test PRIVATE ServerCommonLib)

add_executable(server_link_test ${CMAKE_CURRENT_SOURCE_DIR}/Tests/ServerLinkTest.cpp)
target_link_libraries(server_link_test PRIVATE ServerCommonLib)

# 존의 입장 대기 명단은 게임 코드지만 표만 든다 — 게임을 안 띄우고 그 파일만 같이 빌드한다
add_executable(enter_gate_test ${CMAKE_CURRENT_SOURCE_DIR}/Tests/EnterGateTest.cpp ${SRV_DIR}/EnterGate.cpp)
target_include_directories(enter_gate_test PRIVATE ${SRV_DIR})
target_link_libraries(enter_gate_test PRIVATE ServerCommonLib)

# 보스방 잠금 열의 바이트 형식 — 게임 없이 그 파일만 같이 빌드한다
add_executable(room_lockout_test ${CMAKE_CURRENT_SOURCE_DIR}/Tests/RoomLockoutTest.cpp ${SRV_DIR}/RoomLockoutBlob.cpp)
target_include_directories(room_lockout_test PRIVATE ${SRV_DIR})
target_link_libraries(room_lockout_test PRIVATE ServerCommonLib)

# 우편 와이어의 바이트 규칙 — 글자 변환(UTF-16 ↔ UTF-8) · 첨부 바이트. 헤더뿐이라 게임 소스를 안 묶는다
add_executable(mail_wire_test ${CMAKE_CURRENT_SOURCE_DIR}/Tests/MailWireTest.cpp)
target_include_directories(mail_wire_test PRIVATE ${SRV_DIR})
target_link_libraries(mail_wire_test PRIVATE ServerCommonLib)

# 월드 서버의 파티 규칙 — 오프라인 규칙 표 · 복원 합치기. 서버를 안 띄운다
add_executable(world_party_test ${CMAKE_CURRENT_SOURCE_DIR}/Tests/WorldPartyTest.cpp ${WORLD_DIR}/PartySystem.cpp ${WORLD_DIR}/WorldPresence.cpp ${WORLD_DIR}/WorldMetrics.cpp)
target_include_directories(world_party_test PRIVATE ${WORLD_DIR})
target_link_libraries(world_party_test PRIVATE ServerCommonLib)

# 월드 서버의 친구 규칙 — 동의 규칙 여덟 칸 · 채널 이동 넷 · 다시 붙음 · 늦은 WATCH(12-16 친구 목록 설계 11절). 서버를 안 띄운다 · ctest 밖(구현 단계가 직접 돌린다)
add_executable(world_friend_test ${CMAKE_CURRENT_SOURCE_DIR}/Tests/WorldFriendTest.cpp ${WORLD_DIR}/FriendWatch.cpp ${WORLD_DIR}/WorldPresence.cpp)
target_include_directories(world_friend_test PRIVATE ${WORLD_DIR})
target_link_libraries(world_friend_test PRIVATE ServerCommonLib)

# 보이는 채널 번호 · 월드 서버의 채널 표 — 서버를 안 띄운다
add_executable(channel_test ${CMAKE_CURRENT_SOURCE_DIR}/Tests/ChannelNumberTest.cpp ${WORLD_DIR}/ChannelTable.cpp)
target_include_directories(channel_test PRIVATE ${WORLD_DIR})
target_link_libraries(channel_test PRIVATE ServerCommonLib)

# 계정 서버의 규칙 · 장부 · DB 문장 — 서버를 안 띄운다. 인자 <ini> <db> 를 주면 시험 DB 경쟁까지 본다
add_executable(account_unit_test ${CMAKE_CURRENT_SOURCE_DIR}/Tests/AccountUnitTest.cpp ${ACCOUNT_LOGIC_SOURCES})
target_include_directories(account_unit_test PRIVATE ${ACCOUNT_DIR})
target_link_libraries(account_unit_test PRIVATE ServerCommonLib)

# 캐릭터 서버의 규칙 · 장부 · 외형 표 · DB 문장 — 서버를 안 띄운다. 인자 <ini> <db> 를 주면 시험 DB 경쟁까지 본다
add_executable(character_unit_test ${CMAKE_CURRENT_SOURCE_DIR}/Tests/CharacterUnitTest.cpp ${CHAR_LOGIC_SOURCES})
target_include_directories(character_unit_test PRIVATE ${CHAR_DIR})
target_link_libraries(character_unit_test PRIVATE ServerCommonLib)

# 퀘스트 판정 · 사람별 진행 · 처치 세기 — 판정은 표 줄 · 진행 · 요청한 사람에 대해 본 것만 받아 게임을 안 띄운다(QuestRules.h)
add_executable(quest_rule_test ${CMAKE_CURRENT_SOURCE_DIR}/Tests/QuestRuleTest.cpp ${SRV_DIR}/QuestLog.cpp ${SRV_DIR}/QuestRules.cpp)
target_include_directories(quest_rule_test PRIVATE ${SRV_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/Shared)
target_link_libraries(quest_rule_test PRIVATE ServerCommonLib)
# ────────────────────────────────────────────────────────
#  봇 테스트 — 임시 폴더에 서버를 띄우고 봇으로 컨텐츠를 끝까지 돈다(Tests/BotTest). 윈도 전용(잡 객체 · CreateProcess)
#    돌리기: ctest --test-dir build-vs -C Release -L bot   · 주요 테스트만: -L critical
#    BOTTEST_RUNBIN = 복사해 갈 원본 실행 폴더. 원본은 안 건드린다(격리 폴더 사본만 바꾼다)
# ────────────────────────────────────────────────────────
if(WIN32)
    enable_testing()
    set(BOTTEST_RUNBIN "${CMAKE_CURRENT_SOURCE_DIR}/Run/bin" CACHE PATH "Template for isolated bot tests")
    function(add_bot_test name src labels)
        add_executable(${name} ${CMAKE_CURRENT_SOURCE_DIR}/Tests/BotTest/${src})
        target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Tests ${CMAKE_CURRENT_SOURCE_DIR}/Tests/BotTest)
        target_compile_definitions(${name} PRIVATE BOTTEST_RUNBIN="${BOTTEST_RUNBIN}" NOMINMAX)
        target_link_libraries(${name} PRIVATE ServerCommonLib ws2_32)   # 봇 소켓은 코어 송수신 계층을 안 거치고 직접 연다
        add_test(NAME ${name} COMMAND ${name})
        # 한 테스트 8분 상한 — 넘으면 멈춘 것으로 본다. labels 를 비우면 이름표 bot 하나(주변 회귀 — 주요 테스트 · 스모크가 아닌 것)
        if(labels)
            set(_labels "bot;${labels}")
        else()
            set(_labels "bot")
        endif()
        set_tests_properties(${name} PROPERTIES LABELS "${_labels}" TIMEOUT 480)
    endfunction()

    add_bot_test(bot_enter_move EnterMoveTest.cpp "smoke")
    # 표 검사 — 표마다 규칙을 어긴 줄을 심어 서버가 기동을 거부하는지 + 정상 표로는 뜨는지. 봇 없이 기동만 봐서 스모크로 (12-11 공정 E)
    add_bot_test(bot_tables TablesTest.cpp "smoke")
    add_bot_test(bot_save_reconnect SaveReconnectTest.cpp "critical")
    add_bot_test(bot_pickup PickupTest.cpp "critical")
    add_bot_test(bot_shop ShopTest.cpp "critical")
    add_bot_test(bot_trade TradeTest.cpp "critical")
    add_bot_test(bot_mail MailTest.cpp "critical")
    # 캐릭터 만들기·지우기는 지우기·복구가 틀리면 캐릭터가 통째로 사라진다 — 재활용 기준(reuse-criteria critical_candidate)대로 주요로 (12-10 사용자 결정)
    add_bot_test(bot_character CharacterTest.cpp "critical")
    # 아이템 버리기 — 가방에서 땅으로 옮겨 가는 길이라 틀리면 아이템이 두 벌이 되거나 사라진다(줍기 · 거래와 같은 까닭) — 주요로 (12-10 공정 2단계 C2)
    add_bot_test(bot_item_discard DiscardTest.cpp "critical")
    # 창고 — 가방 ↔ 창고로 옮겨 가는 길이라 틀리면 아이템이 두 벌이 되거나 사라진다(버리기 · 거래와 같은 까닭) — 주요로 (12-11 공정 2단계 C3)
    add_bot_test(bot_storage StorageTest.cpp "critical")
    # 가방 정리 — 칸을 합치고 옮기는 길이라 틀리면 아이템이 사라지거나 늘고, 옛 화면의 칸 번호로 엉뚱한 아이템을 버리거나 판다(창고 · 거래와 같은 까닭) — 주요로 (12-14 가방 정리)
    add_bot_test(bot_bag_sort BagSortTest.cpp "critical")
    # 장비 강화 — 돈을 내고 장비 한 칸의 단계를 올리고, 그 단계가 저장 · 거래 · 창고 · 정리를 지나간다. 틀리면 돈이 두 번 빠지거나 강화가 두 벌이 되거나 사라진다(거래 · 창고 · 정리와 같은 까닭) — 주요로 (12-16 장비 강화)
    #   T16(옛 DB 올리기)이 리포의 schema.sql 을 읽는다 — 리포 뿌리를 넣어 준다
    add_bot_test(bot_item_enhance ItemEnhanceTest.cpp "critical")
    target_compile_definitions(bot_item_enhance PRIVATE BOTTEST_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}")
    # 보호구 · 장신구 착용 칸 — 끼우기 · 빼기가 가방 칸과 착용 칸 다섯 사이에서 아이템을 옮기고, 다섯 칸이 저장 · 다시 접속을 지나간다. 틀리면 아이템이 두 벌이 되거나
    #   사라지고(맞바꾸기 · 불러오기 부위 불일치) 다시 접속하면 끼운 것이 빠진다(버리기 · 창고와 같은 까닭) — 주요로 (12-17 보호구 · 장신구 착용 칸 설계 5절)
    add_bot_test(bot_equip_parts EquipPartsTest.cpp "critical")
    # 주변 회귀 — 이름표 bot 만(공정의 주변 회귀 단계가 --except critical 로 돈다)
    add_bot_test(bot_zone_move ZoneMoveTest.cpp "")
    add_bot_test(bot_room_reward RoomRewardTest.cpp "")
    add_bot_test(bot_whisper WhisperTest.cpp "")
    # DB 업그레이드 — 지난 판의 기준 DB(Tests/BotTest/fixtures)에 새 schema.sql 을 덮고 새 서버로 옛 캐릭터의 가방 · 창고 · 돈을 대 본다(12-15 공정 다지기 4-C)
    #   schema.sql 과 기준 DB 를 리포에서 읽는다 — 리포 뿌리를 넣어 준다. 자기 DB 두 개(*_upgrade_test)는 make-test-db.js --suffix _upgrade_test 로 한 번 만든다
    add_bot_test(bot_db_upgrade DbUpgradeTest.cpp "")
    target_compile_definitions(bot_db_upgrade PRIVATE BOTTEST_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}")
    # 가방 정리 웹 화면 진짜 서버 판(12-15 4-E) — 화면 없는 크롬이 중계를 거쳐 이 서버 묶음에 붙는다. 크롬 · WebClient 의 ws 꾸러미가 필요하다
    add_bot_test(bot_web_bag_sort WebBagSortTest.cpp "")
    target_compile_definitions(bot_web_bag_sort PRIVATE BOTTEST_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}")
    # 폐가마 굴(맵 35) 뱀 — 표 세 줄(몬스터 · 드롭 · 출현 구역) + 진짜 서버에서 태어남 · 반격 · 경험치 · 리젠 · 드롭 200마리 표본 · 줍기(12-16).
    #   새 돈 길이 없고 줍기 · 드롭 길은 주요 시험 bot_pickup 이 지켜 주변 회귀로 둔다. 200마리라 약 2분 반(12-16 표를 넣은 판 150초 · 구현 전 판 17초)
    add_bot_test(bot_kiln_cave_snake KilnCaveSnakeTest.cpp "")
    # 폐가마 굴 2층(맵 36) — 포털 822 · 823 왕복 · 저장 · 막힌 칸 · 출현 · 길 이어짐 (12-15)
    add_bot_test(bot_map36 Map36Test.cpp "")
    # 검사 이동기 「배후 이동」(스킬 9 · 효과 move) — 고른 대상의 뒤 칸으로 순간 이동 · 못 가는 자리 거절 · castMs · 표 읽기 거부 (12-16).
    #   새 돈 · 아이템 길이 없어(자리 · 방향 · 마력 · 쿨타임만 바뀜) 주변 회귀로 둔다. 존 기동 다섯 번(두 판 + 기동 거부 셋) · 몬스터 기다림 포함 2~3분
    add_bot_test(bot_skill_blink SkillBlinkTest.cpp "")
    # 배후 이동 웹 화면 진짜 서버 판(12-16) — 화면 없는 크롬이 진짜 Tab · 키 6 · 두 번 클릭으로 누르고 소켓 요청 · 서버 지표 · DB 를 본다. 크롬 · WebClient 의 ws 꾸러미가 필요하다
    add_bot_test(bot_web_skill_blink WebSkillBlinkTest.cpp "")
    target_compile_definitions(bot_web_skill_blink PRIVATE BOTTEST_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}")
    # 장비 강화 웹 화면 · 진짜 서버 판 — 화면에서 대장장이 → 「강화」 줄 → 칸 0 → 「강화」를 진짜 마우스로 누르고, 나간 요청 · 서버 지표 · DB · 화면을 본다(12-16 장비 강화 설계 9절)
    #   크롬 판 스크립트(WebClient/tools/check-item-enhance-live.js)를 리포에서 띄운다 — 리포 뿌리를 넣어 준다
    add_bot_test(bot_web_item_enhance WebItemEnhanceTest.cpp "")
    target_compile_definitions(bot_web_item_enhance PRIVATE BOTTEST_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}")
    # 친구 목록 — 이름으로 추가 · 삭제 · 접속 여부(상대도 나를 추가했을 때만) · 들어옴 · 나감 알림 · 다른 존 서버 친구는 월드가 찾음 · 목록은 DB 에 남음 (12-16 친구 목록 설계 10절).
    #   아이템 · 돈이 안 오가 주변 회귀로 둔다. 서버 다섯 + 월드 다시 띄우기 · 존 2 죽이기 포함
    add_bot_test(bot_friend FriendTest.cpp "")
    # 친구 목록 웹 화면 · 진짜 서버 판 — 진짜 키 O · 진짜 마우스로 「추가」 · 「삭제」를 누르고, 나간 요청 · 서버 지표 · DB · 화면 · 나감 알림 줄을 본다(12-16 친구 목록 설계 12절)
    #   크롬 판 스크립트(WebClient/tools/check-friend-live.js)를 리포에서 띄운다 — 리포 뿌리를 넣어 준다
    add_bot_test(bot_web_friend WebFriendTest.cpp "")
    target_compile_definitions(bot_web_friend PRIVATE BOTTEST_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}")
    # 1:1 결투 — 신청 · 수락 · 두 사람 사이 평타의 막타가 체력 1 에서 멈추고 끝남(진 쪽은 안 죽음) · 맵 떠남 · 끊김 · 쓰러짐으로 끝 · 파티원 결투 (12-16 결투 설계 10절).
    #   결투는 체력만 바꾸고 아이템 · 돈 · 경험치가 오가는 길이 없어 주변 회귀로 둔다(주요 = 깨지면 아이템 · 돈 · 캐릭터가 사라지는 시험). 월드 · 존 서버 둘
    add_bot_test(bot_duel DuelTest.cpp "")
    # 1:1 결투 웹 화면 · 진짜 서버 판 — 진짜 마우스로 캐릭터 메뉴 「결투」 · 신청 창 「수락」을 누르고, 나간 요청 · 서버 지표 · DB · 화면(결투 상대 · 체력 1 · 안내 줄)을 본다(12-16 결투 설계 11절)
    #   크롬 판 스크립트(WebClient/tools/check-duel-live.js)를 리포에서 띄운다 — 리포 뿌리를 넣어 준다
    add_bot_test(bot_web_duel WebDuelTest.cpp "")
    target_compile_definitions(bot_web_duel PRIVATE BOTTEST_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}")
    # 보호구 · 장신구 착용 칸 웹 화면 · 진짜 서버 판 — 진짜 키 I · C · 진짜 마우스로 끼우기(가방 칸 두 번) · 빼기(상태창 칸 두 번) · 설명 올리기 · 거절 둘을 하고,
    #   나간 요청 · 서버 지표 · DB · 화면을 본다(12-17 착용 칸 설계 6절). 크롬 판 스크립트(WebClient/tools/check-equip-parts-live.js)를 리포에서 띄운다
    add_bot_test(bot_web_equip_parts WebEquipPartsTest.cpp "")
    target_compile_definitions(bot_web_equip_parts PRIVATE BOTTEST_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}")
    # 더미 QA — 공정의 QA 단계(몇 분 걸림). 회귀 실행기는 이름표 qa 를 따로 돌린다(--only qa)
    add_bot_test(bot_dummy_qa DummyQaTest.cpp "qa")
endif()

if(WIN32)
    add_custom_target(rolling_check DEPENDS MMOServer CharacterServer WorldServer AccountServer
        server_common_test server_link_test enter_gate_test channel_test world_party_test character_unit_test bot_zone_move)
    add_custom_target(rolling_regression DEPENDS rolling_check bot_enter_move bot_tables bot_save_reconnect
        bot_pickup bot_shop bot_trade bot_mail bot_character bot_item_discard bot_storage bot_room_reward)
endif()
