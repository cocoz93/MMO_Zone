# 존 서버 무점검 교체 시험

여러 존 묶음의 준비·승인·조회·복구 절차는 [대형 라이브 운영 절차](LIVE_RUNBOOK.md)를 참고한다.

기본값은 꺼짐이다. 계정·캐릭터·월드와 두 존이 같은 규약을 쓰는 격리 환경에서 검증한다. 게임에 도입하는 첫 배포에는 공통 서버와 웹 변경도 필요하다. 현재 실행 도구는 로컬 시험용이다. 실제 서비스에는 배포하지 않았다.

## 실행

Windows x64, Visual Studio 2022 C++ 빌드 환경, CMake, PowerShell 7, Node.js, MySQL 8 클라이언트와 서버, Chrome을 사용한다. 하위 저장소와 서버 빌드에 필요한 라이브러리를 먼저 준비한다. 기본 Chrome 경로가 다르면 CHROME_PATH로 지정한다.

1. 저장소 밖의 전용 시험 폴더 아래에 MySQL 데이터 폴더를 둔다. 127.0.0.1에서 3306 이외의 포트로 구동한다. 다른 시험과 이 인스턴스를 공유하지 않는다.
2. MMOServer/MMOServer/DB/schema.sql과 AccountServer/DB/schema.sql 사본의 gamedb, accountdb를 각각 gamedb_test, accountdb_test로 바꾸어 전용 인스턴스에 적용한다. 무점검용 표는 시험 시작 시 rolling_update.sql로 만든다. 시험이 끝나도 시험용 계정과 장부는 남는다.
3. 전용 인스턴스에 root, game_server, character_server, account_server를 준비한다. 시험기는 이 인스턴스에서만 같은 임시 암호를 사용한다. 시험 중 각 서버는 해당 스키마를 읽고 쓴다. 배포 제어에는 game_server가 gamedb_test의 배포 표를 조회·추가·갱신·삭제할 수 있어야 한다. 무점검 모드에서는 계정 DB와 게임 DB를 같은 MySQL 인스턴스에 두고, account_server와 character_server가 게임 DB의 zone_rollout에서 SELECT ... FOR SHARE를 실행할 수 있어야 한다. 권한 또는 접속 오류로 점검 여부를 확인할 수 없으면 저장을 중단한다. 서비스 계정과 암호를 재사용하지 않는다.
4. 전용 폴더의 local.ini는 아래 형식으로 만든다. 암호는 임의로 만든 영숫자로 바꿔 두 곳에 똑같이 적는다. 폴더는 본인만 읽을 수 있게 한다.

~~~ini
[client]
host=127.0.0.1
port=45321
user=root
password=<임시 암호>
[DB]
Password=<임시 암호>
~~~

저장소 루트에서 실행한다. 기본값은 Release 빌드 두 개를 만들고 기본 시험 13개를 차례로 실행한다. 직접 빌드할 때는 이 작업 폴더의 Run/bin을 사용하므로 다른 빌드와 공유하지 않는다.

~~~powershell
npm ci --prefix Tools/Rollout
$lab = Join-Path $env:LOCALAPPDATA 'Temp\mmo-rollout-test'
.\Tools\Rollout\verify.ps1 -TestRoot $lab -Users 32
.\Tools\Rollout\verify.ps1 -TestRoot $lab -UseExistingBuilds -Cases web,relay,trade,respawn
~~~

- 실행 파일은 시험 폴더 아래 hosts의 역할별 고정 위치에 둔다. 시험 자식 프로세스에만 MMO_TEST_LOOPBACK=1을 적용한다. 웹·게임·서버 간 연결·지표 조회는 PC 내부 주소만 쓴다. 방화벽 허용이나 알림 해제가 필요 없다.
- UseExistingBuilds는 해당 시험 폴더의 두 실행본과 bin의 공통 서버·설정을 재사용한다. 소스나 표를 바꾸면 다시 빌드한다. 서버는 별도 기동 번호를 쓴다. 같은 소스의 MMO_ZONE_BUILD 1과 2를 비교하며 실제 콘텐츠 두 버전의 호환성 검사는 별도로 필요하다.
- 캐릭터·월드 서버 양쪽의 계정 서버 연결 지표가 1일 때 첫 로그인을 시도한다. 계정 서버의 개발용 이름 로그인에서 토큰을 받고 캐릭터 서버와 일회용 존 입장권을 거친다. 두 존 모두 개발용 빈 입장권과 관리자 명령을 끈다. 시험이 시작한 자식만 정리한다.
- 개별 결과는 시험 폴더의 시나리오별 로그와 run-배포번호 아래에 남는다. web과 relay는 공지·도착 이미지와 조작 차단 시각을 남긴다. load는 양방향 화면 사본, 서버 집계와 클라이언트 측정 원자료를 남긴다. 결과 비교에는 대상 수와 도착 명단, 초과 틱, 저장 손실도 포함한다.

기본 시험 통과 후 아래 명령으로 같은 빌드의 결과를 새 폴더에 모은다. 생성한 index.html을 열면 게임 화면, 운영 화면 사본, 측정값과 원자료를 볼 수 있다.

~~~powershell
node Tools/Rollout/report.cjs $lab .\build-rollout\report
~~~

## 확장 시험과 유예 시간 실측

아래 묶음은 기본 13개 중 11개를 포함한 30개 시나리오다. 시험을 따로 실행할 때에는 빌드와 시험 표가 같은지 확인한다. 전체 30분 유예는 duration으로 따로 실행한다. 결과 폴더는 새 경로를 쓴다.

~~~powershell
$cases = @(
    'switch','web','relay','emergency','boundary','room','clear','field','respawn','trade','load',
    'balance','durationcheck','webroom','pausedroom','lastclear','latehit','mailbox',
    'beforeclaim','afterclaim','expired','retryarrival','lostnotice','lostcomplete','webcomplete',
    'commitlogout','commitmove','savedelay','savelost','saveerror'
)
.\Tools\Rollout\verify.ps1 -TestRoot $lab -Users 1024 -Cases $cases
.\Tools\Rollout\verify.ps1 -TestRoot $lab -UseExistingBuilds -Cases duration
node Tools/Rollout/report.cjs $lab .\build-rollout\extended --extended --duration
~~~

- load는 2~1,024명까지 받는다. 시험 캐릭터는 9개 마을에 분산되며, 일반 접속과 공지 후 채널 목록 조회, 이전 후 첫 정상 응답을 기록한다. 이전 중에 새 계정도 접속한다. 이동 전후의 상태, 양쪽 소유 순번, 이전 번호와 출발지 저장 기록을 전원 대조한다. reserve_to_receipt_ms는 예약부터 저장 트랜잭션 안에서 기록을 추가한 시점까지다. 커밋 지연이나 DB 단독 처리 시간을 뜻하지 않는다.
- balance는 테스트 사본의 금창약 회복량만 신버전에서 350으로 올린다. 양쪽 캐릭터의 체력과 남은 개수를 검사하고 구버전으로 복귀해 200 회복을 확인한다. 웹의 아이템 설명과 서버 간 패킷·저장 구조 변경은 대상에 없다.
- durationcheck는 17.5초로 줄여 마지막 안내를 확인한다. duration은 기본 30분을 그대로 사용하며, 두 시험 모두 잠수 중 사망과 마감 처리를 구분하려고 시험용 캐릭터의 체력을 50만으로 높인다. 30분 실측에서는 10분·5분·1분·10초 전 안내, 조기 이전 여부, 파티, 보상·재입장 제한, 출발지 정상 종료를 검사한다.
- webroom은 실제 웹에서 입장 취소와 수락을 검사한다. pausedroom은 일시정지가 최초 마감을 지나도 유예가 소모되지 않는지 확인한다. lastclear와 latehit는 보스 체력을 1로 두고 공지 수신 응답을 보류한 뒤 마감 직전과 직후에 공격한다. 클라이언트에서 처치 결과를 관측한 시각과 공격을 전송한 시각을 구분한다.
- mailbox는 계정 서버를 늦게 시작해 두 연결이 0에서 1로 바뀌는 것을 먼저 확인한 뒤 발신자·수신자 16쌍의 창고와 우편을 검사한다. beforeclaim과 afterclaim은 인수 전후 시험 프로세스의 종료 뒤 전체 긴급점검 유지와 재개 거절을 확인한다. expired, retryarrival, lostnotice, lostcomplete, webcomplete는 입장권과 알림 유실을 재현한다.
- 마지막 다섯 시험은 장애 주입을 허용한 별도 출발지 실행본 rollout_fault_server를 쓴다. 일반 MMOServer 빌드에는 주입 기능을 켜지 않는다. 저장 지연과 오류, 연결 단절, 커밋 성공 응답 유실 때 같은 소유 순번에 퇴장·이전 기록이 정확히 하나인지 검사한다.
- 시험 로그는 같은 이름으로 재실행하면 바뀐다. 개별 실행의 증거는 run-배포번호 폴더에 남는다. 보고서는 실행 번호·통과 여부·실행본 해시·도착 명단을 검사한 뒤 만든다. --duration을 생략하면 30분 시험은 집계하지 않는다.

### 자가검증 9건 추가

위 30건과 같은 실행본을 그대로 두고 다음 시험을 추가한다. 장애 주입용 실행본도 필요하다. 결과를 합칠 때 --audit는 확장 시험까지 포함하고, 별도 30분 유예 시험을 넣을 때만 --duration을 붙인다.

~~~powershell
$review = 'lostenter','losttarget','earlyinput','noack','dropfailed','dropcommit','emergencysave','webfreeze','webquit'
.\Tools\Rollout\verify.ps1 -TestRoot $lab -UseExistingBuilds -Cases $review
node Tools/Rollout/report.cjs $lab .\build-rollout\audit --audit --duration
~~~

- lostenter와 losttarget은 캐릭터를 불러오는 도중 연결을 끊는다. 출발지에서는 입장하지 못한 캐릭터가 명단에 남지 않아야 한다. 이때 기존 입장권의 유효 시간 120초가 지나기 전까지는 종료를 거절한다. 목적지에서 끊기면 출발지 명단을 남겨 다시 인수해야 한다.
- earlyinput은 도착 확인 전후에 물약을 한 번씩 쓴다. 확인 뒤 한 개만 차감되고 재접속에 쓰일 체력과 수량이 맞는지 검사한다. noack는 첫 공지와 재전송에 응답하지 않은 채 단축한 마감을 넘긴 뒤에 정상적인 저장과 이전이 이뤄지는지 확인한다.
- dropfailed와 dropcommit은 이전을 저장하던 중에 접속을 끊고, 각각 저장 실패와 커밋 응답 유실을 주입한다. 재접속 뒤 위치와 소유 순번을 대조하고 같은 이전의 출발지 최종 저장 기록이 한 건인지 검사한다. emergencysave는 저장에 900ms 지연을 넣고 도중에 긴급점검을 시작해 캐릭터 값과 장부가 변하지 않는지 확인한다.
- webfreeze는 입력 정지 안내를 웹에 전달하기 직전에 연결을 끊는다. webquit은 공지 후 캐릭터 선택으로 직접 나가 자동으로 다시 접속하지 않는지 확인한다.
- 별도로 측정한 Windows 메모리 표본이 load 실행 폴더에 memory.json으로 있으면 보고서에 포함한다. verify.ps1 자체는 프로세스 메모리를 수집하지 않는다.

공통 코드와 서버 연결을 따로 시험할 때도 해당 프로세스에 MMO_TEST_LOOPBACK=1을 지정하면 웹 포트를 127.0.0.1에만 연다. server_common_test에 격리된 DB 설정 파일을 인자로 주면 DB 요청 처리도 검사한다. 두 시험의 기본 동작은 그대로다.

### 교차검증 후 추가한 12건

앞의 39건과 실행본을 맞춘다. 잠금 시험에는 MySQL 8의 performance_schema.data_locks, data_lock_waits, threads 조회가 필요하다. 결과는 총 51건이며 별도 30분 실측은 포함하지 않는다. 수정 전 새로고침 화면이 있으면 보고서 명령에 "--before=경로.png"를 붙인다.

~~~powershell
$fixes = 'holdread','holderase','holdroster','holdaccount','crashstage','crashdone','reauth','webreload','admit','lockpause','lockauto','parallelclaim'
.\Tools\Rollout\verify.ps1 -TestRoot $lab -UseExistingBuilds -Cases $fixes
node Tools/Rollout/report.cjs $lab .\build-rollout\fixed --fixed
~~~

- `verify.ps1 -TestRoot $lab -UseExistingBuilds -Cases timerstay,timers`는 같은 존에 남는 경우와 서버를 옮기는 경우에 실제 이중공격을 쓴다. 30초 만료 전후의 피해와 체력, 공격력 복귀, 60초 재사용 대기 전후의 시전 결과를 확인한다. 이전 때는 DB와 도착지 남은 시간도 대조한다. 125ms는 이 로컬 시험의 관측 허용치다.
- 통합 회귀 시험은 `verify.ps1 -TestRoot $lab -UseExistingBuilds -Cases castmove,holdfriend,enhance`로 실행한다. 대치유 시전 중 중복 요청과 이전 후 재사용 시간, 긴급점검 직전 잠금에 걸린 친구 삭제, 최종 저장 후 장비 강화 수치만 달라진 경우를 검사한다.
- 추가 회귀 시험은 `verify.ps1`의 `-Cases prespawn,settle,shortlock,fleetlock,maillock`으로 실행한다. 기존 51건의 집계와 별개다. 새 표를 포함해 최신 `rolling_update.sql`을 사용한다.
- `prespawn`은 인수 후 맵에 배치되기 전에 접속을 끊고 일반 퇴장 저장 없이 취소 기록만 생기는지 확인한다. 다른 소유 순번과 정산 중복을 거부하고, 당사자 복귀 없이 교체를 마친 후 재입장을 확인한다. 기본 실행은 시험 DB 기록의 시각을 조정하며, `ROLL_REAL_GRACE=1`이면 실제 180초 유예가 지나기를 기다린다.
- `shortlock`과 `fleetlock`은 각각 약 165ms와 20초 이상 공용 행을 잠근다. 짧은 잠금에서는 로그인 성공, 긴 잠금에서는 실패를 확인한다. 둘 다 잠금 중 쓰기를 금지하고 해제 후 퇴장 저장을 대조한다. `maillock`은 수신자 묶음 잠금 중 DB 작업자 대기와 재연결 없이 발송이 한 번만 확정되는지 확인한다.
- holdread, holderase, holdroster, holdaccount는 편지 읽음·삭제, 캐릭터 삭제와 로그인 시각 갱신을 각각 대기시킨다. 긴급점검이 확정된 후 잠금을 풀어 기존 값이 보존되는지 확인한다.
- crashstage와 crashdone은 각각 준비 중인 구버전, 교체가 끝난 신버전의 프로세스를 종료한다. 전체 긴급점검 전환, 재기동과 재개 거절, 기존 소유권 기록 보존을 확인한다.
- reauth는 저장 완료 후와 인수 후에 연결을 끊는다. 새 로그인과 캐릭터 선택을 거쳐 이전을 마치고, 다른 계정과 중복 입장을 거절하는지 확인한다. webreload는 웹에서 도착 직전 새로고침하고 다시 입장해 도착 채널, 좌표와 이전 완료 기록을 검사한다.
- admit는 신버전 입장권을 남겨 둔 채 구버전을 종료하고 그 입장권으로 접속한다. 구버전의 미완료 작업은 lostenter 등에서 따로 확인한다.
- lockpause와 lockauto는 캐릭터 행을 잠그고 입장을 대기시킨 채 일시정지한다. 자동 시험은 출발지 지연 지표를 직접 설정한다. 일시정지 이후 8초 동안 잠금을 유지한 다음 풀고 재개와 정상 종료까지 확인한다.
- parallelclaim은 각 존에 처음 입장하는 두 캐릭터가 소유권 등록 중 명부를 읽으려고 동시에 대기하는지 확인한 다음 잠금을 푼다. 두 입장 응답과 캐릭터별 소유 존이 모두 일치해야 한다. 무점검 모드의 불러오기만 READ COMMITTED로 실행하고, 같은 캐릭터의 쓰기는 기존 characters 행 잠금으로 직렬화한다.

## 운영 화면과 명령

실행 중인 시험 배포의 설정 파일 경로를 MMO_ROLLING에 지정한다. 첫 줄은 공백으로 구분한 배포 번호, 기동 번호, DB 주소, 포트, 사용자, 게임 스키마다. 둘째 줄은 암호다. 파일은 저장소와 공개 웹 경로 밖에 둔다. 기동 번호는 공통 서버에서 0이고 두 존은 각각 다른 양수다. 배포 장부의 번호와 일치해야 한다. 설정을 생략하면 기존 방식으로 실행한다.

~~~powershell
node Tools/Rollout/control.cjs status
node Tools/Rollout/control.cjs serve 9075
node Tools/Rollout/control.cjs report .\build-rollout\snapshot.html
~~~

화면은 127.0.0.1에서만 열린다. 전체 대상은 전환 시점의 출발지 명단과 나중에 소진된 출발지 입장권을 합한 인원이다. 처리 완료는 도착 확인과 저장 후 종료를 합한 인원이다. 도착지 신규 접속자는 별도 집계한다. 저장한 화면은 읽기 전용이다. 명령행에서는 status로 조회한 단계 번호를 명령 뒤에 붙인다. 자동 시험과 수동 조작을 같은 배포에서 동시에 실행하지 않는다.

| 명령 | 작동 조건과 결과 |
|---|---|
| switch | 두 존의 등록·정원·동기화 및 목적지 시험 계정의 저장·재입장을 확인한 후 신규 배정을 변경한다. |
| undo | 이전 시작 전에만 신규 배정을 원래대로 돌린다. |
| start | 공지한 시각부터 30분간 보스전과 파티 방을 보호한다. 일반 사냥과 잠수는 예고 후 순서대로 옮긴다. |
| pause / resume | 남은 시간을 보존하고, 재개 조건을 확인한 뒤 종료 시각을 다시 공지한다. |
| reverse | 미확정 건이 없고 원래 서버에 자리가 있을 때 방향을 뒤집는다. 목적지 시험을 다시 마치고 switch와 start를 거친다. |
| finish | 출발지에 남은 접속·입장권·저장·이전·명단 대조 및 서버 응답을 확인한다. 도착지 신규 입장권은 종료를 막지 않는다. 서버가 종료를 승인하면 출발 존이 마지막으로 검사한 뒤 정상 종료한다. |
| emergency | 전체 긴급점검을 요청한다. 진행 명령을 지우고 신규 입장·게임 진행·퇴장 저장·일괄 저장·자동 이전을 차단한다. |

긴급점검은 자동으로 풀리지 않는다. 원인 확인 전에는 정상 종료를 통한 일괄 저장과 역방향 이전을 시도하지 않는다. 로그와 DB 사본을 보존하고 zone_lease의 소유 순번, characters의 확정값, zone_transfer의 단계와 양쪽 거래·보상 내역을 대조한다. 처리 중이던 거래나 저장의 결과가 불명확하면 미해결로 남긴다. 새 배포와 재개는 운영자가 별도 승인한다. 기존 장부를 자동으로 비우는 명령은 없다.

## 구현과 검증 범위

- ServerCommon/Deployment/Rollout.cpp가 단계 전환과 장부를 관리한다. 게임 스레드는 공개된 사본으로 판단한다. 캐릭터 인수와 저장 권한은 DBWorker의 저장 트랜잭션에서 확인한다. 접속자가 없다는 사실만으로 출발지를 종료하지 않는다. zone_release는 캐릭터 저장과 같은 트랜잭션에 기동 번호, 캐릭터, 소유 순번과 이전 번호를 기록한다. 커밋 응답이 유실되면 같은 기록만 성공으로 인정한다.
- 클라이언트가 도착 응답을 보낸 직후 마지막 안내를 받지 못한 경우, 서버는 같은 배포·계정·캐릭터·목적지·이전 번호와 확정 퇴장 기록을 검증하고 180초 이내에만 재입장을 허용한다. 다른 세션이 살아 있으면 거절한다. 이전 중 목적지 서버는 도착을 확정하기 전까지 도착 응답 외의 게임 입력을 받지 않는다. 마지막 안내가 유실된 경우 웹은 캐릭터 서버가 완료를 확인하고 목적지에서 캐릭터가 다시 생성된 후 조작을 재개한다.
- 공지를 받았지만 입력 정지 안내 전에 연결이 끊긴 웹도 이전 여부를 조회한다. 직접 캐릭터 선택으로 나가거나 긴급점검을 안내받았다면 자동 재접속하지 않는다. 복구할 이전이 없더라도 첫 재시도부터 180초까지 시도할 수 있다. 시간이 지나면 다음 재시도 때 캐릭터 선택으로 돌아간다.
- 출발지 공지에 계속 응답하지 않는 사용자는 공통 마감 시각에서 재전송 간격 2초가 지난 뒤부터 이전할 수 있다. 일시정지·보상 보호·저장·목적지 상태 확인은 유지한다. 목적지 도착 응답까지 없으면 미해결 상태가 남아 출발지 종료를 막는다.
- 서버 2개 사이의 교체를 대상으로 한다. 기본 채널이 존 전체 정원을 수용할 수 있는 설정만 허용하고 이전 대상만큼 신규 입장을 제한한다. 파티는 맵별 기본 채널로 간다. 배포 기능을 켜면 임의의 다른 존으로 직접 이동하는 요청을 제한한다.
- 일반 필드의 미획득 전리품과 사냥하던 몬스터 상태는 옮기지 않는다. 보스전과 던전의 바닥 보상은 수령 또는 만료를 기다린다. 신버전 필드 보스는 출발지 종료 승인 뒤에 출현한다. 배포 중에 맵별 채널 번호와 출현 표 순서가 유지돼야 한다.
- 시험용 room과 field는 유예를 7.6초로 줄인다. clear와 respawn은 시험 폴더의 출현 위치 또는 체력·출현 주기만 바꾼다. 기본 30분 유예는 duration에서 따로 검사한다. 이 시험들로 실제 서비스 부하 한도를 판정할 수 없다.
- 웹 측정은 조작 잠금이 표시된 때부터 풀릴 때까지다. 봇은 이전 시작 통지 수신부터 목적지에서 조작 재개 후 채널 목록 응답을 받기까지다. 화면에 표시되는 예약부터 도착 확인 저장까지의 DB 경과 시간과 구분한다.
