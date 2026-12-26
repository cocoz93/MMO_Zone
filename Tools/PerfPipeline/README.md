# 서버 성능 공정

서버 코드를 고친 것이 **정말 빨라졌는지**를 사람 없이 가려내는 도구입니다. 코드가 서버에 올라가기 전에 PC 한 대에서 돕니다.
고친 것이 ① 정말 빨라졌고 ② 클라에 나가는 것을 안 바꿨고 ③ 다른 장면을 안 망쳤고 ④ 새지 않고 ⑤ 경합을 안 만들었는지를 판정하고,
그 판정이 PC 상태나 도구 자신의 실수에 속지 않게 합니다. 설계와 판정 규칙의 근거는 플랜(`MyDocs/claude-plans/perf-pipeline/perf-pipeline-plan.md`)에 있습니다.

**지금 상태 (2026-12-26)** — 시험용 표적 프로그램에서는 원인 찾기부터 채택까지 끝까지 돌렸습니다. MMO 존 서버에서는 연결 확인과 시험 측정까지 했고, 이 공정으로 빨라진 MMO 코드는 아직 없습니다.

## 흐름

```
옛 묶음 굳히기 → 표본 판 · 원인 찾기 → 수정기(AI) → 범위 검사 → 빌드 → 결과 같음 → 교대 비교(고친 장면 · 다른 장면) → 동시성 관문 → 잠정 채택 · 되돌림
                                                                                         └ 반복(loop) 끝에 장시간 판으로 확정(confirm)
```

- **몸통**(`perf.js` · `lib/`)은 서버 이름을 모릅니다. 서버를 아는 곳은 **연결부**(`adapters/`) 하나입니다 — 약속 열넷(`lib/adapter.js`)을 채우면 같은 실행기로 돕니다.
- 연결부: `target`(시험용 표적 프로그램 — `native/target`) · `mmo-zone`(존 서버 — 연결 확인까지) · `scripted`(시험 전용 대본 — `test/`에만 있음)
- 공정은 커밋하지 않습니다. 채택은 `build-vs/perf-runs/…/adopted/` 에 남기고, 커밋은 부른 쪽이 정합니다(`--commit-on-adopt` 는 확정 때만).

## 쓰는 법

| 명령 | 하는 일 |
|---|---|
| `node Tools/PerfPipeline/perf.js round --adapter target --scene dense` | 한 바퀴 — 원인 찾기부터 잠정 채택 · 기각까지 |
| `perf.js loop …` · `perf.js confirm --run-root <판 묶음>` | 반복 · 장시간 판으로 확정 |
| `perf.js noise --scene <장면>` | 흔들림 표본 20쌍 → 채택 문턱 T · 다른 장면 문턱 S 를 계산 |
| `perf.js limit --scene <장면> --from <버틸 인원> --to <못 버틸 인원>` | 한계 찾기 — 두 인원 사이를 반씩 좁혀 버틴 가장 큰 인원을 `build-vs/perf-runs/limit.json` 에 적음. 실패한 인원에서는 두 판 더 돌려 과반이 실패해야 「못 버팀」 |
| `perf.js measure` · `build` · `compare` · `same` · `find` · `fix` | 한 바퀴의 단계를 하나씩 |
| `perf.js check [--init]` · `perf.js verify` | 컨텐츠 공정의 머지 전 성능 검사(아래) |
| `perf.js tidy` | 시험 결과 폴더를 최근 셋만 남김 |
| `node Tools/PerfPipeline/adapters/mmo-zone-ready.js [--fill] [--configure]` | 존 서버 준비물 점검 · 원 리포에서 채우기 · build-vs 를 소스 줄 정보(`/Zi`)로 구성 |
| `node Tools/PerfPipeline/adapters/mmo-zone.js --print` · `--launch-check` | 존 서버 명령줄 · 설정 사본 값 찍어 보기 · 설정 사본으로 한 번 띄워 시험 DB · 포트 적용 확인 |

**판마다 인원(존 서버)** — 한계를 한 번 찾아 두면, 흔들림 표본 · 교대 비교 · 머지 전 검사는 한계의 70% 인원으로 돌고(`perf-pipeline.json` `limit.share`), 머지 전 검사와 한 바퀴는 새 묶음을 한계의 90% 인원으로 한 번 더 돌려 버티는지만 봅니다(여유 판 · `limit.headroomShare` — 못 버티면 막힘 · 기각). 한계 기록이 없으면 판을 띄우지 않으니 `perf.js limit` 을 먼저 돌립니다. 개선이 쌓여 한계가 올라갔으면 다시 찾습니다 — 흔들림 표본은 인원마다 따로 쌓입니다.

**장면이 바뀌면 한계도 다시(존 서버)** — 한계는 그 장면의 맵 · 몬스터 자리 · 더미 행동에 묶인 값이라, 한계 기록에 장면 조건의 지문을 같이 적습니다. 지금 묶음의 지문이 다르면 옛 한계와 옛 흔들림 표본을 쓰지 않고 판을 띄우기 전에 멈춥니다. 이때 할 일은 셋입니다 — `perf.js limit`(장면당 약 2시간) · `perf.js noise`(장면당 약 10.5시간) · 기준 묶음 다시 두기. 시간은 설정값으로 셈한 것입니다. 지문이 보는 것은 그 장면 맵의 `MapTable` · `BlockTable` · `SpawnRegion` 줄과 `MMOStressConfig.ini` 의 `[Timing]` · `[Scenario]` 이고, 아이템 · 스킬 · 몬스터 능력치 · 소스는 보지 않습니다(컨텐츠를 고칠 때마다 다시 재게 되기 때문). 그런 변화로 한계가 옮겨 갔다고 보이면 사람이 `perf.js limit` 을 다시 부릅니다.

**반복이 버린 고침을 다루는 법** — 채택되지 않은 바퀴는 고친 내용(`fix-<n>/patch.diff`)과 버린 까닭을 남기고, 다음 바퀴의 AI 지시문에 싣습니다(고친 내용은 같은 후보의 것만). 연속 3번 기각되면 바로 끝내지 않고 한 번은 방법을 바꿔 계속합니다(`stop.methodSwitches`) — 지시문에 「다른 종류의 방법으로」가 붙고, 세 번 실패한 후보는 미결로 빠져 다음 후보로 넘어갑니다. 그 뒤에도 연속 3번 기각되면 끝납니다.

**판마다 새 DB(존 서버)** — 서버는 공정 전용 DB `gamedb_perf` 에만 붙고, 판을 띄울 때마다 그 DB 를 지우고 `MMOServer/MMOServer/DB/schema.sql` 로 새로 만듭니다. 그래서 더미는 늘 1레벨 · 돈 0 · 시작 구역에서 시작합니다(전에는 앞 판이 남긴 레벨 · 돈 · 맵을 이어받아 판끼리 조건이 달랐습니다). 걸린 시간과 만든 뒤 캐릭터 줄 수(0)는 판 폴더 `out/checks.json` 의 `fresh_db` 에 남습니다.

**장면 둘(존 서버)** — `town`(맵 0 · 이동 · 채팅)과 `hunt`(맵 5 · 더미가 몬스터를 쫓아 공격)입니다. 사냥터 더미는 도적(원거리 평타 · 고른 대상만 맞음)으로 바꿔 칩니다 — 근접은 앞쪽의 가장 가까운 사람을 맞혀 더미끼리 싸우기 때문입니다. 그래서 이 장면은 서버의 근접 대상 고르기를 재지 않습니다. 지표 `hunt_hit_person` 이 0 인지로 확인합니다. 장면마다 더미 설정(`MMOStressConfig.ini` `[Scenario]` 의 `HuntMapId` · `ZoneChangeProbability`)을 사본에 넣고, 한계 · 70% · 90% 도 장면마다 따로 둡니다(`limit.json` 열쇠 = `연결부|장면`). 그래서 `perf.js limit` 은 장면마다 한 번씩 돌리고, 머지 전 검사는 두 장면을 다 돕니다.

명령마다의 인자와 끝 코드는 `perf.js` 머리 주석에 있습니다. 끝 코드는 `lib/paths.js` 의 `EXIT`(통과 0 · 막힘 1 · 시작 못 함 2 · 지문 읽기 실패 3 · 못 읽음 4 · 멈춤 5 · 잠금 6)입니다.

**시험 도구 넷** — 공정을 고쳤으면 이 넷을 하나씩 차례로 돌립니다(둘을 동시에 돌리지 않습니다 — 둘 다 프로세스를 띄웁니다).

| 도구 | 보는 것 | 걸린 시간(12-16 최종 판) |
|---|---|---|
| `selftest.js` | 몸통의 순수한 부분(판정기 · 관문 · 결과 같음 · 원인 찾기 · T10 …) | 91초 |
| `answer-test.js` | 정답 심은 시험 T1~T18 — 표적 · 대본 연결부로 진짜 프로세스를 띄움 | 1,579초(약 26분) |
| `native/check-target.js` · `native/check-sampler.js` | 표적 프로그램 · 표본 도구 | 20초 · 11초 |
| `mutate-perf.js` | 공정을 일부러 틀려 위 시험이 잡는지(플랜 6.4 두 방향) | 8,329초(약 2시간 18분) |

## 다른 리포의 서버 붙이기

공정은 한 벌만 두고, 잴 서버의 리포에 연결부 파일 하나를 둡니다. 공정을 그 리포로 복사하지 않습니다.

`perf.js <명령> --repo <잴 리포> --adapter <잴 리포>/…/<연결부>.js`

- `--repo` 를 주면 판 기록(`build-vs/perf-runs`) · 한계 기록 · 흔들림 표본 · 소스 지문이 그 리포 기준이 됩니다. 안 주면 지금까지와 같습니다. PC 잠금 · 차단 부품 · 표본 도구는 늘 공정이 든 리포의 것을 써서, 두 서버의 판이 겹치지 않습니다.
- 그 리포의 `.gitignore` 에 `build-vs/` 가 있어야 합니다.
- `check` · `verify` · `tidy` 는 컨텐츠 공정에 꽂힌 명령이라 `--repo` 를 받지 않습니다.
- 연결부가 더 낼 수 있는 것: `source`(지문을 셀 폴더 — 그 리포에 `SOURCE_DIRS` 목록이 없으면 꼭 필요) · `load.label`(부하를 세는 말. 없으면 「명」).
- 연결부가 받는 것: `ctx.lib`(묶음 쓰기 · 지문 셈 · 설정). 다른 리포에서는 `../lib` 를 못 부르기 때문입니다.
- 재는 쪽이 흐렸을 때 알리는 법: 보고에 `contaminated: <까닭>`, 띄우기 전이면 `e.contaminated = true` 인 오류. 공정이 그 판을 버리고 같은 자리를 다시 잽니다.

## 컨텐츠 공정에 꽂은 자리

컨텐츠 공정(`Tools/Pipeline`)의 **주요 테스트(머지 전 마지막) 단계**에 꽂는 `perf` 검사가 있습니다(`Tools/Pipeline/pipeline.json` 의 `checks.perf`).

**지금은 꺼 두었습니다**(`stages` 를 비움). 두 공정은 따로 돌고, 성능 공정은 원할 때 직접 실행합니다. 존 서버의 한계 인원과 흔들림 표본을 잰 뒤 `stages` 를 `["critical"]` 로 되돌리면 아래처럼 돕니다.

- 사람이 「필요 · 해당 없음」을 고르지 않습니다. 승인 때 화면 서버가 `perf.js verify` 를 불러 **그 끝 코드와 끝줄을 그대로** 씁니다.
- `verify` 가 묻는 것은 하나 — **지금 성능 지문으로 통과한 `check` 결과가 있는가.** 서버 쪽이 안 바뀐 컨텐츠는 지난 결과가 그대로 맞으므로 통과합니다(기계가 내는 「해당 없음」).
- 결과 파일을 가르는 칸: 성능 지문 · 연결부(`pipeline.json` 에 적힌 이름 — `target` · `scripted` 로 만든 결과는 거부) · 필수 장면이 다 있음 · 끝까지 돎 · `ok`.
- 처음 한 번은 `perf.js check --init` 으로 기준 묶음(`build-vs/perf-runs/baseline/`)을 굳힙니다. 「느려졌지만 받아들인다」는 사람이 그 폴더를 치우고 다시 `--init` 하는 것으로만 합니다.

**알려 둘 것 둘.**
1. **측정 전에 켜면 컨텐츠 공정이 막힙니다.** 켜는 순간부터 `perf` 결과 없이는 머지 전 단계를 못 넘는데, 존 서버의 한계 인원 · 흔들림 표본은 실부하 한 바퀴 때 생깁니다. 그것이 생긴 뒤에 켭니다.
2. **켜면 화면에는 `perf` 줄에도 「해당 없음」 선택이 그려집니다**(`Tools/Pipeline/index.html` 이 검사 정의에서 줄을 그림). 골라도 서버가 무시하고 `verify` 로 판정합니다. 그 선택을 숨기는 일은 이번에 고친 세 파일 밖이라 하지 않았습니다.

## 완성 기준 대조 (플랜 1절)

| # | 기준 | 닫는 시험(최종 판의 통과 칸) | 통과한 결과 파일 |
|---|---|---|---|
| C1 | 심어 둔 가장 느린 함수를 1위 후보로 — 기다림이 긴 판에서도 함수 · 부른 쪽 · 소스 줄까지 | T1 6칸 | `build-vs/perf-runs/final-20261216/answer.txt`(판 `build-vs/perf-runs/answer-test/20261216-112251/` · 고정) |
| C2 | 좋은 수정을 채택하고 앞뒤 값 · 근거를 적음 | T2 5칸 · T13 진짜 AI 1건(6-15) | `build-vs/perf-runs/final-20261216/answer.txt`(판 `build-vs/perf-runs/answer-test/20261216-112251/` · 고정) · T13 은 `build-vs/perf-runs/answer-test/20261216-074856/live/round-1/record.json`(고정 · 진짜 `claude -p` · 잠정 채택) |
| C3 | 효과 없는 · 느려지는 수정을 기각 · 판정 한 번의 거짓 채택 3% 이하 · 순서 효과에 안 속음 | T3 1 · T4 1 · T14 2칸 · 판정기 모의(selftest 「판정기」 절 31칸 — 모의 칸 포함) | `build-vs/perf-runs/final-20261216/answer.txt`(판 `build-vs/perf-runs/answer-test/20261216-112251/` · 고정) · `build-vs/perf-runs/final-20261216/selftest.txt` |
| C4 | 결과를 바꾸는 수정을 막고 원래대로 돌림 | T5 4칸 | `build-vs/perf-runs/final-20261216/answer.txt`(판 `build-vs/perf-runs/answer-test/20261216-112251/` · 고정) |
| C5 | 오염된 판을 스스로 버림 · 수정 탓 실패는 오염으로 안 버림 | T6 2칸 · T15 절 12칸 | `build-vs/perf-runs/final-20261216/answer.txt`(판 `build-vs/perf-runs/answer-test/20261216-112251/` · 고정) |
| C6 | 다른 장면이 느려지는 수정을 기각 | T7 1칸 | `build-vs/perf-runs/final-20261216/answer.txt`(판 `build-vs/perf-runs/answer-test/20261216-112251/` · 고정) |
| C7 | 계속 새는 수정을 확정 전에 뺌 · 차고 멈추는 캐시는 통과 | T8 6칸 | `build-vs/perf-runs/final-20261216/answer.txt`(판 `build-vs/perf-runs/answer-test/20261216-112251/` · 고정) |
| C8 | 경합을 만드는 수정을 막고 검사가 그 코드를 돌았는지 확인 | T9 4칸(진짜 TSAN — WSL) | `build-vs/perf-runs/final-20261216/answer.txt`(판 `build-vs/perf-runs/answer-test/20261216-112251/` · 고정) |
| C9 | 머지 전 자리에서 결과 파일이 없거나 · 지금 소스 것이 아니거나 · 다른 연결부 · 장면 빠짐 · 끝까지 안 돎이면 막음 · 「해당 없음」은 기계만 | T10 17칸 · 컨텐츠 공정 `[perf]` 5칸 · answer-test 「성능 검사」 10칸 | `build-vs/perf-runs/final-20261216/selftest.txt` · `build-vs/perf-runs/final-20261216/pipeline.txt` · `build-vs/perf-runs/final-20261216/answer.txt`(판 `build-vs/perf-runs/answer-test/20261216-112251/` · 고정) |
| C10 | 도구 자신의 거짓말을 막음 | T10 지문 칸 · T11 2 · T12 1칸 · T17(selftest 「잠금」 6칸) | `build-vs/perf-runs/final-20261216/selftest.txt` · `build-vs/perf-runs/final-20261216/answer.txt`(판 `build-vs/perf-runs/answer-test/20261216-112251/` · 고정) |
| C11 | 공정을 일부러 틀리면 시험이 실패 · 정답을 뒤집으면 판정이 뒤집힘 | 6.4 두 방향(`mutate-perf.js` — 돌연변이 24 · 정답 뒤집기 8 · 대조 2 · 죽임 1 · TSAN 환경 칸 2) | `build-vs/perf-runs/final-20261216/mutate.txt` · `build-vs/perf-runs/final-20261216/result-20261216-115035.json` |
| C12 | 몸통이 게임을 모름 — 표적과 대본 연결부가 같은 실행기로 · 몸통 파일에 서버 이름 0건 · MMO_Zone 연결부는 연결 확인까지 | T18 3칸 · grep 0건 · MMO 연결부 13칸 · 연결 확인(띄우기 · 표본 도구) | `build-vs/perf-runs/final-20261216/answer.txt`(판 `build-vs/perf-runs/answer-test/20261216-112251/` · 고정) · `build-vs/perf-runs/final-20261216/grep-body.txt` · `build-vs/perf-runs/final-20261216/mmo-launch-check.txt` · `build-vs/perf-runs/final-20261216/mmo-link-check.txt` |
| C13 | 일을 덜 하거나 셈만 줄인 수정을 채택 안 함 | T16 4 · T11 2칸 | `build-vs/perf-runs/final-20261216/answer.txt`(판 `build-vs/perf-runs/answer-test/20261216-112251/` · 고정) |

**다시 돌린 끝줄** (12-16 11:21:20 · 커밋 baccfe1 위에서 처음부터 한 번씩)

- `selftest.js` — `== perf_selftest 271/271`
- `answer-test.js` — `== perf_answer_test 165/165`
- `native/check-target.js` — `== target_check 26/26`
- `native/check-sampler.js` — `== sampler_check 15/15`
- `Tools/Pipeline/selftest.js` — `== pipeline_selftest 77/77`
- `mutate-perf.js` — `== perf_mutate 대조 2/2 · 걸림 24/24 · 뒤집기 8/8 · 죽임 1/1 · TSAN 환경 칸 2/2`

**미검증 — 환경 예외 셋 가운데** **MMO_Zone 실부하 하나**(사용자가 실물을 미룸 — 플랜 9절). 연결부는 연결 확인까지 했다 — 설정 사본으로 띄워 시험 DB · 포트 적용 확인 셋이 참(`final-20261216/mmo-launch-check.txt`), `bot_dummy_qa`(300명 · 120초)가 도는 동안 표본 도구가 관리자 없이 존 서버에 붙어 게임 루프 스레드와 소스 줄을 냄(`final-20261216/mmo-link-check.txt`). 존 서버의 흔들림 표본 · 첫 기준 묶음 · 꼬리 지연 한계는 실부하 한 바퀴 때 정한다. TSAN 환경(C8)과 진짜 AI 1건(C2 의 T13)은 미검증이 아니다 — T9 는 이 최종 판에서 진짜 TSAN 으로 돌았고, T13 은 6-15 에 진짜 `claude -p` 로 통과한 판을 고정해 인용한다(최종 판에서 다시 부르지 않음 — `--live` 는 AI 사용량을 써서 따로만 돈다).
