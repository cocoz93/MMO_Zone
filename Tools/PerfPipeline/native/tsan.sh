#!/usr/bin/env bash
# 성능 공정의 동시성 관문(플랜 4.7) — WSL2 안에서 g++ -fsanitize=thread 로 짓고 setarch -R 로 돈다
#   부르는 쪽(lib/tsan.js · 표적 연결부)이 이 파일의 LF 사본을 「wsl -d <배포판> -e bash <사본> <명령> …」 으로 부른다
#   wsl bash -lc "..." 안에 $(...) 를 인라인으로 쓰면 비는 일이 있어(진행 파일 조각 1 메모) 명령은 이 파일에만 둔다
#   setarch -R = 주소 무작위화 끄기 — 안 끄면 TSAN 이 「FATAL: ThreadSanitizer: unexpected memory mapping」 으로 죽는다(조각 1 에서 확인)
#   산출물은 WSL 안 ~/perf-tsan/ — 리포의 build-tsan 이름을 안 쓴다(Run/bin 을 덮는 사고와 닿지 않게 — 플랜 3절)
#
#   명령                               끝 코드
#     env                              0 · 도구가 빠지면 20(빠진 이름을 찍는다)
#     check <src.cpp> <이름>           확인용 프로그램을 짓고 돈다 — 짓기 실패 30 · 그 밖은 프로그램의 끝 코드(경고가 나면 66)
#     build <소스 폴더> <이름>         표적(core/*.cpp · game/*.cpp)을 짓는다 — 소스 목록 지문(sha256)을 찍는다. 같으면 다시 안 짓는다
#                                      폴더 없음 31 · 짓기 실패 30 · 짓는 도중 소스가 바뀜 32
#     run <이름> <표적 인자…>          지은 표적을 돈다 — 실행 파일 없음 33 · 그 밖은 표적의 끝 코드(경고가 나면 66)
set -u
ROOT="$HOME/perf-tsan"
export TSAN_OPTIONS="exitcode=66 halt_on_error=0"
CXXFLAGS=(-std=c++17 -O1 -g -fsanitize=thread -pthread)

die() { echo "tsan.sh: $2" >&2; exit "$1"; }
name_ok() { [[ "$1" =~ ^[A-Za-z0-9._-]+$ ]] || die 2 "이름에 쓸 수 없는 글자: $1"; }

need_tools() {
  local miss=()
  command -v g++ >/dev/null 2>&1 || miss+=(g++)
  command -v setarch >/dev/null 2>&1 || miss+=(setarch)
  command -v sha256sum >/dev/null 2>&1 || miss+=(sha256sum)
  if [ "${#miss[@]}" -gt 0 ]; then die 20 "도구 없음: ${miss[*]}"; fi
}

# 표적 소스 목록 지문 — 「sha256  상대 경로」 줄을 경로 순으로. 부르는 쪽이 지금 작업 폴더와 대조한다
manifest() {
  local files
  mapfile -t files < <(find core game -type f \( -name '*.cpp' -o -name '*.h' \) | LC_ALL=C sort)
  [ "${#files[@]}" -gt 0 ] || return 1
  sha256sum "${files[@]}"
}

cmd="${1:-}"
shift || true
case "$cmd" in
  env)
    need_tools
    echo "g++ $(g++ -dumpfullversion)"
    echo "arch $(uname -m)"
    echo "setarch $(command -v setarch)"
    ;;
  check)
    [ $# -eq 2 ] || die 2 "쓰는 법: check <src.cpp> <이름>"
    need_tools
    name_ok "$2"
    [ -f "$1" ] || die 31 "확인용 소스 없음: $1"
    out="$ROOT/check/$2"
    mkdir -p "$out"
    rm -f "$out/prog"
    g++ "${CXXFLAGS[@]}" "$1" -o "$out/prog" || die 30 "확인용 프로그램 짓기 실패: $1"
    setarch "$(uname -m)" -R "$out/prog"
    exit $?
    ;;
  build)
    [ $# -eq 2 ] || die 2 "쓰는 법: build <소스 폴더> <이름>"
    need_tools
    name_ok "$2"
    cd "$1" 2>/dev/null || die 31 "소스 폴더 없음: $1"
    out="$ROOT/target/$2"
    mkdir -p "$out"
    manifest > "$out/sources.new" || die 31 "core · game 에 소스가 없음: $1"
    if [ -x "$out/perf_target" ] && cmp -s "$out/sources.new" "$out/sources.sha256"; then
      echo "build reused"
    else
      rm -f "$out/perf_target" "$out/sources.sha256"
      srcs=(core/*.cpp game/*.cpp)
      g++ "${CXXFLAGS[@]}" -I. "${srcs[@]}" -o "$out/perf_target" || die 30 "표적 짓기 실패: $1"
      manifest > "$out/sources.after" || die 32 "짓고 나서 소스 목록을 못 읽음"
      cmp -s "$out/sources.new" "$out/sources.after" || { rm -f "$out/perf_target"; die 32 "짓는 도중 소스가 바뀜"; }
      mv "$out/sources.new" "$out/sources.sha256"
      echo "build done"
    fi
    sed 's/^/source /' "$out/sources.sha256"
    echo "exe-sha256 $(sha256sum "$out/perf_target" | cut -d' ' -f1)"
    ;;
  run)
    [ $# -ge 1 ] || die 2 "쓰는 법: run <이름> <표적 인자…>"
    name_ok "$1"
    exe="$ROOT/target/$1/perf_target"
    shift
    [ -x "$exe" ] || die 33 "지은 표적 없음: $exe"
    setarch "$(uname -m)" -R "$exe" "$@"
    exit $?
    ;;
  *)
    die 2 "모르는 명령: ${cmd:-(없음)} — env · check · build · run"
    ;;
esac
