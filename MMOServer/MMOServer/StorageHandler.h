// ==========================================================================
// CStorageHandler — 창고: 열기 · 맡기기 · 찾기 요청 (USE_STORAGE · phase2-c3-storage-design.md)
//
// [책임]
//  - 받은 패킷 셋의 처리기와 그 등록(RegisterRoutes — 열기 · 맡기기 · 찾기) — 컨텐츠 모듈이 자기 줄을 등록한다
//  - 요청이 가리킨 NPC 를 주변에서 찾기(NpcLookup::FindAround — 상점 · 퀘스트와 같이 쓴다)
//  - 결과 내보내기 — 열기 성공이면 창고 목록(S2C_STORAGE_LIST · 찬 칸만) · 맡기기 · 찾기 성공이면 가방 내보내기
//    (FlushInventory — 바뀐 두 칸의 칸 패킷 + 틱 끝 저장 요청) · 거절이면 S2C_STORAGE_FAIL(요청의 칸 · 사유)
//
// [경계]
//  판정·적용(사유 순서 · 넣기 · 빼기 · 지표)은 CStorageSystem. 칸 내보내기와 저장 요청은 CItemHandler::FlushInventory 한 곳 —
//  창고 칸도 가방 배열의 칸이라 칸 패킷(칸 번호 500~) · 저장 묶음이 가방과 같은 길이다(Inventory.h [창고]).
//  서버는 「창고를 열었다」는 상태를 안 든다 — 요청마다 처음부터 다시 본다(멀어지면 다음 요청이 NOT_IN_REACH · 상점과 같은 꼴).
//
// [모르는 것]
//  전투 · 보상 · 파티 · 입장 · NPC 깔기. 말 걸기(인사·메뉴)는 웹 혼자다(서버 왕복 없음).
// ==========================================================================
#pragma once

#include <Identity/GameIds.h>
#include <cstdint>

#include "BuildConfig.h"   // USE_STORAGE — 안 읽으면 아래 #if 가 조용히 0 이 된다

#if USE_STORAGE

class CPlayer;
class CSerialBuffer;
class CPacketRoutes;
class CSessionHub;
class CItemHandler;
class CStorageSystem;
class CMapManager;
enum class StorageReject : uint8_t;

class CStorageHandler
{
public:
    // ★ 참조만 든다 — 부르는 쪽(CGameServer)은 넘기는 것들(세션 허브 · CItemHandler · 창고 규칙 · 맵 관리자)보다 뒤에 이것을 선언해야 한다.
    CStorageHandler(CSessionHub& sessionHub, CItemHandler& itemHandler, CStorageSystem& storageSystem, CMapManager& mapManager)
        : _sessionHub(sessionHub), _itemHandler(itemHandler), _storageSystem(storageSystem), _mapManager(mapManager) {}

    // 받은 패킷 등록 — 열기 · 맡기기 · 찾기. 게임 서버의 등록(RegisterRoutes)이 부른다. false = 등록 실패(기동 거절).
    //   창고를 끈 빌드(USE_STORAGE 0)는 이 클래스가 없어 크기 줄도 없다 — 창고 요청은 분기 표가 조용히 버린다(USE_SHOP 0 과 같은 꼴).
    bool RegisterRoutes(CPacketRoutes& routes);

private:
    void RecvOpen(CPlayer* player, CSerialBuffer* pMsg);
    void RecvPut(CPlayer* player, CSerialBuffer* pMsg);
    void RecvTake(CPlayer* player, CSerialBuffer* pMsg);

    // 맡기기 · 찾기 결과 내보내기 — 통과(COUNT)면 FlushInventory, 거절이면 S2C_STORAGE_FAIL(요청의 칸 번호 그대로 · 와이어 값으로 옮겨서)
    void Finish(CPlayer* player, uint16_t slot, StorageReject reject);

    CSessionHub&    _sessionHub;      // 목록 · 거절 패킷(본인)
    CItemHandler&   _itemHandler;     // 칸 내보내기 + 틱 끝 저장 요청 한 곳
    CStorageSystem& _storageSystem;   // 판정·적용
    CMapManager&    _mapManager;      // 그 사람의 존(섹터) 찾기
};

#endif // USE_STORAGE
