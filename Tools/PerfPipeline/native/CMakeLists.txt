# 성능 공정의 C++ 도구 — 표적 프로그램(perf_target) · 표본 도구(perf_sampler, 윈도만)
#   뿌리 CMakeLists.txt 는 컨텐츠 공정의 소스 지문 안이라 못 고친다 — 이 파일로 따로 짓는다(플랜 3절)
#   윈도: cmake -S Tools/PerfPipeline/native -B build-vs/perf-native -G "Visual Studio 17 2022" -A x64
#         cmake --build build-vs/perf-native --config Release
#   PERF_TARGET_SRC = 표적 소스 폴더. 연결부가 작업 사본(build-vs/perf-runs/<번호>/work)을 가리켜 따로 짓는다
#   Release 에 /Zi + 링크 /DEBUG — pdb 에 소스 줄 정보가 들어야 표본 도구가 줄까지 읽는다(플랜 2.4)
cmake_minimum_required(VERSION 3.20)
project(perf_native CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(PERF_TARGET_SRC "${CMAKE_CURRENT_SOURCE_DIR}/target" CACHE PATH "표적 소스 폴더(core/ · game/ 이 든 곳)")

file(GLOB PERF_TARGET_CORE CONFIGURE_DEPENDS "${PERF_TARGET_SRC}/core/*.cpp")
file(GLOB PERF_TARGET_GAME CONFIGURE_DEPENDS "${PERF_TARGET_SRC}/game/*.cpp")
add_executable(perf_target ${PERF_TARGET_CORE} ${PERF_TARGET_GAME})
target_include_directories(perf_target PRIVATE "${PERF_TARGET_SRC}")

if(MSVC)
    # /utf-8 = 소스(UTF-8 BOM)와 실행 글자를 UTF-8 로 · /Zi = 줄 정보 든 pdb · /O2 = 측정은 최적화된 빌드로
    target_compile_options(perf_target PRIVATE /W4 /utf-8 /permissive- /EHsc $<$<CONFIG:Release>:/Zi /O2>)
    # /OPT:NOICF = 몸이 같은 함수를 하나로 접지 않는다 — 접으면 표본 표에 엉뚱한 이름이 뜬다
    target_link_options(perf_target PRIVATE $<$<CONFIG:Release>:/DEBUG /OPT:REF /OPT:NOICF /INCREMENTAL:NO>)
    target_compile_definitions(perf_target PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    find_package(Threads REQUIRED)
    target_compile_options(perf_target PRIVATE -Wall -Wextra)
    target_link_libraries(perf_target PRIVATE Threads::Threads)
endif()

# 표본 도구 — 윈도 전용(SuspendThread · GetThreadContext · DbgHelp). 관리자 권한 없이 같은 사용자의 프로세스에 붙는다
if(WIN32)
    add_executable(perf_sampler sampler/sampler.cpp)
    target_link_libraries(perf_sampler PRIVATE dbghelp winmm)
    target_compile_options(perf_sampler PRIVATE /W4 /utf-8 /permissive- /EHsc)
    target_compile_definitions(perf_sampler PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
