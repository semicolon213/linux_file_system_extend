# 작업 목록

작업 지시서의 정본이다. 상태 흐름과 작업 지시서 양식은 harness/WORKFLOW.md, 요구사항 연결은 harness/PROGRESS.md 추적표를 따른다.

## 등록 규칙

- 작업마다 harness/WORKFLOW.md §7 "작업 지시서" 양식으로 이 문서에 절을 추가한다. 상태는 harness/WORKFLOW.md §2를 따른다. 첫 작업은 설계 계약 확정, 다음은 빌드 및 검증 명령 구현이다. 선행 계약 없는 기능 작업은 READY로 지정하지 않는다.
- 상태 값은 Coordinator만 바꾼다. 아래 요약 표와 각 절의 "상태" 줄을 함께 고친다.

## 공통 지시 (모든 작업)

- 언어·GUI: C++17 + gtkmm-3.0(ADR-0007). C++ 관용 규칙은 ADR-0008, 코딩 규칙은 docs/ENGINEERING.md, 공개 선언은 docs/DESIGN.md 인터페이스가 정본이다.
- 빌드·테스트는 WSL `Ubuntu-24.04`에서 `make <target>`으로 한다(AGENTS.md "명령").
- Codex는 문서(docs/, harness/, AGENTS.md, CLAUDE.md, README.md)를 고치지 않는다. 계약과 다르게 해야 하면 구현을 멈추지 말고 차이를 인수인계에 보고하거나, 진행할 수 없으면 BLOCKED로 보고한다.
- 커밋 메시지에 `Co-Authored-By` 줄을 넣지 않는다.
- C 구현 참고: 이전 C 코드는 커밋 `b0da73b`에 있다(`git show b0da73b:src/job/fs_job.c` 등). 동작 참고용이며 계약은 docs/DESIGN.md C++ 판이 정본이다. 옛 C 이름 대응은 DESIGN 인터페이스 §0 표.

## 상태 요약 (2026-12-01)

| 작업 | 상태 | 선행 |
|---|---|---|
| R0-001 빌드·테스트 하네스 (C) | 대체됨 → R0-002 | - |
| R0-002 C++ 전환 (빌드 하네스) | APPROVED (b7ca5d3, R1 QA PASS 8c469a9) | ADR-0007, 의존성 설치 |
| R1-T01 core C++ 포팅 | APPROVED (1bdb270, R1 QA PASS 8c469a9) | R0-002 |
| R1-T02 job C++ 포팅 | APPROVED (91ba40b, R1 QA PASS 8c469a9) | R1-T01 |
| R1-T03 fs | APPROVED (74eb5ae, R1 QA PASS 8c469a9) | R1-T01, R1-T02 |
| R1-T04 mon | APPROVED (4cc1116, R1 QA PASS 8c469a9) | R1-T01 |
| R1-T05 nav C++ 포팅 | APPROVED (2eab368, R1 QA PASS 8c469a9) | R1-T01 |
| R1-T06 ui | APPROVED (a148ce3, R1 QA PASS 8c469a9) | R1-T03, R1-T04, R1-T05, R1-T07 |
| R1-T07 dash | APPROVED (08424c7, R1 QA PASS 8c469a9) | R1-T01 |
| R2-T00 R1 QA Low 정리 (N1~N3) | APPROVED (R2 QA PASS 767e00d, F07은 R3 QA 포함, 사용자 VM 수동 점검 결과 미수신) | R1 APPROVED |
| R2-T01 R2 빌드 기반 | APPROVED (R2 QA PASS 767e00d, F07은 R3 QA 포함, 사용자 VM 수동 점검 결과 미수신) | R1 APPROVED |
| R2-T02 fs R2 보조 API | APPROVED (R2 QA PASS 767e00d, F07은 R3 QA 포함, 사용자 VM 수동 점검 결과 미수신) | R2 계약 승인, R2-T00 |
| R2-T03 diff | APPROVED (R2 QA PASS 767e00d, F07은 R3 QA 포함, 사용자 VM 수동 점검 결과 미수신) | R2 계약 승인, R2-T01 |
| R2-T04 his 저장소 | APPROVED (R2 QA PASS 767e00d, F07은 R3 QA 포함, 사용자 VM 수동 점검 결과 미수신) | ADR-0009 승인, R2-T01 |
| R2-T05 his 자동 버전·복원 | APPROVED (R2 QA PASS 767e00d, F07은 R3 QA 포함, 사용자 VM 수동 점검 결과 미수신) | R2-T02, R2-T04 |
| R2-T06 mon 일시 정지 | APPROVED (R2 QA PASS 767e00d, F07은 R3 QA 포함, 사용자 VM 수동 점검 결과 미수신) | R2 계약 승인(완료) |
| R2-T07 trash | APPROVED (R2 QA PASS 767e00d, F07은 R3 QA 포함, 사용자 VM 수동 점검 결과 미수신) | R2 계약 승인, R2-T01, R2-T02 |
| R2-T08 search | APPROVED (R2 QA PASS 767e00d, F07은 R3 QA 포함, 사용자 VM 수동 점검 결과 미수신) | R2 계약 승인, R2-T01 |
| R2-T09 ui 변경 내용 패널 | APPROVED (R2 QA PASS 767e00d, F07은 R3 QA 포함, 사용자 VM 수동 점검 결과 미수신) | R2-T00, R2-T03, R2-T05 |
| R2-T10 ui 트레이·요약 창·일시 정지 | APPROVED (R2 QA PASS 767e00d, F07은 R3 QA 포함, 사용자 VM 수동 점검 결과 미수신) | R2-T06, R2-T09 |
| R2-T11 ui 검색·휴지통·미리보기 | APPROVED (R2 QA PASS 767e00d, F07은 R3 QA 포함, 사용자 VM 수동 점검 결과 미수신) | R2-T07, R2-T08, R2-T10, U-10 시안 확정 |
| R2-F01 his 종료 테스트 간헐 실패, GCC 고정 | APPROVED (R2 QA PASS 767e00d, F07은 R3 QA 포함, 사용자 VM 수동 점검 결과 미수신) | R2-T05 |
| R2-F02 트레이 생성 API 교체 (QA N1) | APPROVED (R2 QA PASS 767e00d, F07은 R3 QA 포함, 사용자 VM 수동 점검 결과 미수신) | R2 QA |
| R2-F03 새 Ubuntu LTS 빌드 호환 (트레이 deprecated) | APPROVED (R2 QA PASS 767e00d, F07은 R3 QA 포함, 사용자 VM 수동 점검 결과 미수신) | 사용자 수동 점검 |
| R2-F04 로그·집계 범위와 파일 메뉴 (사용자 결정) | APPROVED (R2 QA PASS 767e00d, F07은 R3 QA 포함, 사용자 VM 수동 점검 결과 미수신) | 사용자 수동 점검 |
| R2-F05 수동 점검 결함 묶음 (취소·덮어쓰기·휴지통·갱신·번호·감시 해제) | APPROVED (R2 QA PASS 767e00d, F07은 R3 QA 포함, 사용자 VM 수동 점검 결과 미수신) | R2-F04 |
| R3-T00 his 기준 스냅샷 순회 오류 처리 (R2 QA N2) | APPROVED (d3c7ed9, R3 QA PASS 2026-12-01) | R3 계약 (2026-11-30) |
| R3-T01 R3 빌드 기반 | APPROVED (d3c7ed9, R3 QA PASS 2026-12-01) | R3 계약 |
| R3-T02 search 조건 확장 | APPROVED (d3c7ed9, R3 QA PASS 2026-12-01) | R3 계약 |
| R3-T03 trash 지정 위치 복원·충돌 정책 | APPROVED (d3c7ed9, R3 QA PASS 2026-12-01) | R3 계약 |
| R3-T04 diff compare_binary | APPROVED (d3c7ed9, R3 QA PASS 2026-12-01) | R3 계약 |
| R3-T05 his 타임라인·이름 추적·체크포인트 (DB v2) | APPROVED (d3c7ed9, R3 QA PASS 2026-12-01) | R3-T00 |
| R3-T06 disk | APPROVED (d3c7ed9, R3 QA PASS 2026-12-01) | R3-T01 |
| R3-T07 pre | APPROVED (d3c7ed9, R3 QA PASS 2026-12-01) | R3-T01 |
| R3-T08 dev | APPROVED (d3c7ed9, R3 QA PASS 2026-12-01) | R3-T01 |
| R3-T09 ui 검색·휴지통·이력 화면 | APPROVED (d3c7ed9, R3 QA PASS 2026-12-01) | R3-T02~T05, R3-T07, R3 화면 시안 3c57c9c(2026-11-30 추천안 채택) |
| R3-T10 ui 디스크 화면 | APPROVED (d3c7ed9, R3 QA PASS 2026-12-01) | R3-T06, R3-T09, R3 화면 시안 3c57c9c(2026-11-30 추천안 채택) |
| R3-T11 ui 미리보기·개발 도구 화면 | APPROVED (d3c7ed9, R3 QA PASS 2026-12-01) | R3-T07, R3-T08, R3-T10, R3 화면 시안 3c57c9c(2026-11-30 추천안 채택) |
| R3-T12 libarchive·GtkSourceView (선택) | 대체됨 → R4-B (R4-T10~T12) | - |
| R4-T00 R4-A 빌드 기반 (automation 모듈, search SQLite 허용) | APPROVED (b78970e, R4 QA PASS 2026-12-02) | R4 계약 (2026-12-01) |
| R4-T01 search 색인·FTS5·이벤트 동기화 | APPROVED (b78970e, R4 QA PASS 2026-12-02) | R4 계약 |
| R4-T02 his 디렉터리 스냅샷·복원 (DB v3) | APPROVED (b78970e, R4 QA PASS 2026-12-02) | R4 계약 |
| R4-T03 trash 자동 정리·용량 제한·보호 | APPROVED (b78970e, R4 QA PASS 2026-12-02) | R4 계약 |
| R4-T04 disk 파티션·중복 | APPROVED (b78970e, R4 QA PASS 2026-12-02) | R4 계약 |
| R4-T05 automation 정리 규칙 | APPROVED (b78970e, R4 QA PASS 2026-12-02) | R4 계약 |
| R4-T06 ui 색인 검색·스냅샷·휴지통 정책 화면 | APPROVED (b78970e, R4 QA PASS 2026-12-02) | R4-T01, R4-T02, R4-T03, R3-T11 병합, R4 화면 시안(2026-12-01 추천안 채택, 이 계약 커밋) |
| R4-T07 ui 파티션·중복·정리 규칙 화면 | APPROVED (b78970e, R4 QA PASS 2026-12-02) | R4-T04, R4-T05, R4-T06, R4 화면 시안(2026-12-01 추천안 채택) |
| R4-T10 R4-B 선택 의존성 빌드 기반 | APPROVED (b78970e, R4 QA PASS 2026-12-02) | 사용자 apt 설치 확인 |
| R4-T11 arc (libarchive) | APPROVED (b78970e, R4 QA PASS 2026-12-02) | R4-T10 |
| R4-T12 ui 압축 탐색·문서 비교·코드 강조·PDF | APPROVED (b78970e, R4 QA PASS 2026-12-02) | R4-T10, R4-T11, R4-T07 |
| R4-T13 ui 내장 터미널 | APPROVED (b78970e, R4 QA PASS 2026-12-02) | R4-T10, R4-T12 |

의존 순서: R0-002 → R1-T01 → {R1-T02, R1-T04, R1-T05, R1-T07 병렬} → R1-T03(T02 필요) → R1-T06. 독립 QA는 R1 전체를 묶어 한 번 한다(R0-002 포함, PROGRESS 미결 사항 E-6).

R2 의존 순서: {R2-T00, R2-T01 병렬} → {R2-T02(T00 뒤), R2-T03, R2-T04, R2-T06, R2-T08 병렬} → {R2-T05(T02·T04 뒤), R2-T07(T02 뒤)} → R2-T09 → R2-T10 → R2-T11. ui 작업 셋은 같은 ui 파일을 쓰므로 순서대로 한다. 독립 QA는 R2 전체를 묶어 한 번 한다. 새 시스템 패키지 libsqlite3-dev 3.45.1, libayatana-appindicator3-dev 0.5.93은 WSL Ubuntu-24.04에 설치되어 있다(2026-11-25 확인).

파일 소유권: 루트 빌드 파일·scripts·tests/support·tests/integration/CMakeLists.txt·app 진입점은 R0-002, `src/<m>/**`·`tests/<m>/**`는 해당 모듈 작업, `tests/integration/test_<m>_*.cpp`는 해당 모듈 작업이 갖는다. 겹치지 않는다. 다른 작업의 파일을 바꿔야 하면 Coordinator에 보고한다. R2: 루트 빌드 파일·check-architecture.sh·tests/integration/CMakeLists.txt는 R2-T01, `src/fs/**`는 R2-T00 → R2-T02, `src/his/**`는 R2-T04 → R2-T05, `src/ui/**`·`src/main.cpp`·`tests/ui/**`·`scripts/e2e-*.sh`는 R2-T09 → R2-T10 → R2-T11 순서로 넘겨받는다(R2-T00은 ui.cpp 정렬 함수와 interaction.py 정렬 묶음만). 같은 파일을 두 작업이 동시에 갖지 않는다.

R3 의존 순서: {R3-T00, R3-T01, R3-T02, R3-T03, R3-T04 병렬} → {R3-T05(T00 뒤), R3-T06, R3-T07, R3-T08(T01 뒤) 병렬} → R3 화면 시안 승인 → R3-T09 → R3-T10 → R3-T11. R3-T12는 선택 과제로 따로 정한다. ui 작업 셋은 같은 ui 파일을 쓰므로 순서대로 한다. 독립 QA는 R3 전체를 묶어 한 번 한다. 새 시스템 패키지는 없다. WAITING은 선행 디자인을 기다리는 BLOCKED와 같은 뜻이며 시안 승인 뒤 Coordinator가 READY로 올린다.

R3 파일 소유권: 루트 빌드 파일·check-architecture.sh·tests/test_architecture.cpp·tests/integration/CMakeLists.txt는 R3-T01, `src/his/**`는 R3-T00 → R3-T05, `src/fs/**`는 R3-T03(`keep_both_name` 공개만), `src/search/**`는 R3-T02, `src/trash/**`는 R3-T03, `src/diff/**`는 R3-T04, `src/disk/**`는 R3-T06, `src/pre/**`는 R3-T07, `src/dev/**`는 R3-T08, `src/ui/**`·`src/main.cpp`·`tests/ui/**`·`scripts/e2e-*.sh`는 R3-T09 → R3-T10 → R3-T11. 모듈 테스트 디렉터리와 `tests/integration/test_<m>_*.cpp`는 해당 모듈 작업이 갖는다.

R4 의존 순서: {R4-T00, R4-T01, R4-T02, R4-T03, R4-T04, R4-T05 병렬 착수, R4-T01·T05는 R4-T00 병합 뒤 병합} → R4-T06(T01·T02·T03 뒤) → R4-T07(T04·T05·T06 뒤). R4-B: 사용자 패키지 설치 → R4-T10 → R4-T11 → R4-T12(T07 뒤) → R4-T13. ui 작업 넷(T06, T07, T12, T13)은 같은 ui 파일을 쓰므로 순서대로 한다. 독립 QA는 R4-A 전체를 묶어 한 번, R4-B 전체를 묶어 한 번 한다(R4-B가 마감 안에 못 끝나면 R4-A만). 선택 패키지(Ubuntu 24.04): `sudo apt install libarchive-dev libgtksourceview-4-dev libpoppler-glib-dev libvte-2.91-dev`. 설치를 사용자가 확인하면 Coordinator가 `pkg-config --modversion libarchive gtksourceview-4 poppler-glib vte-2.91`로 확인하고 R4-T10을 READY로 올린다.

R4 파일 소유권: 루트 `CMakeLists.txt`·check-architecture.sh·tests/test_architecture.cpp·tests/integration/CMakeLists.txt는 R4-T00 → R4-T10(`CMakePresets.json`·`Makefile`은 R4-T10만), `src/search/**`는 R4-T01, `src/his/**`는 R4-T02, `src/trash/**`는 R4-T03, `src/disk/**`는 R4-T04, `src/automation/**`는 R4-T05, `src/arc/**`는 R4-T11, `src/ui/**`·`src/main.cpp`·`tests/ui/**`·`scripts/e2e-*.sh`는 R4-T06 → R4-T07 → R4-T12 → R4-T13. 모듈 테스트 디렉터리와 `tests/integration/test_<m>_*.cpp`는 해당 모듈 작업이 갖는다. R4-A 모듈 작업 여섯은 서로 파일이 겹치지 않는다(fs·job·core 공개 헤더는 R4에서 아무도 바꾸지 않는다. 바꿔야 하면 Coordinator에 보고).

## R0-001 빌드·테스트 하네스 (C, 대체됨)

- 상태: 대체됨(ADR-0007, 2026-11-24). C17 하네스(121ef2f)는 R0-002가 C++로 다시 만든다. 독립 QA 대상에서 빠진다.

## R0-002 C++ 전환 (빌드 하네스)

- Task ID / 요구사항 ID: R0-002 / 빌드·테스트 하네스 (ENGINEERING 빌드·의존성·코딩 규칙, TESTING §1 품질 게이트 G1~G7 골격), ADR-0007
- 상태: BLOCKED (선행 조건: 사용자가 WSL Ubuntu-24.04에 `libgtkmm-3.0-dev`를 설치했다고 확인. 확인되면 READY)
- 목표: C17 빌드 하네스를 C++17 + gtkmm-3.0으로 바꾼다. 루트 CMake(`LANGUAGES CXX`), 프리셋, Makefile 대상(이름·의미 그대로), clang-format/clang-tidy C++ 설정, 아키텍처 검사, 테스트 지원 코드, `Gtk::Application` 기반 앱 진입점(창 제목 FileScope, `--smoke`)과 Xvfb smoke.
- 제외 범위: core/job/fs/mon/nav/dash/ui 모듈 구현(각 포팅·구현 작업), 시각 디자인.
- 기준 브랜치 / SHA: semicolon213/design-and-r0 @ 이 계약 커밋
- 선행 작업: ADR-0007 승인(완료), `libgtkmm-3.0-dev` 설치(사용자, sudo)
- 허용 파일: `CMakeLists.txt`(루트, 단독 소유), `CMakePresets.json`, `Makefile`, `.clang-format`, `.clang-tidy`, `.gitignore`, `.github/workflows/**`, `scripts/**`, `src/main.c`(삭제) → `src/main.cpp`, `src/app_info.{c,h}`(삭제) → `src/app_info.{hpp,cpp}`, `tests/test_app_info.c`(삭제) → `tests/test_app_info.cpp`, `tests/test_architecture.cpp`(신규), `tests/support/**`, `tests/integration/CMakeLists.txt`. 삭제만 허용: `src/core/**`, `src/job/**`, `src/nav/**`, `tests/core/**`, `tests/job/**`, `tests/nav/**`(이전 C 모듈. C++ 빌드에서 컴파일되지 않으므로 지우고, 각 포팅 작업이 새로 만든다)
- 변경 금지: `docs/**`, `harness/**`, `AGENTS.md`, `CLAUDE.md`, `README.md`, `PRODUCT.md`, 루트 `DESIGN.md`, `.impeccable/**`, `docs/design/prototype/**`
- 참조 계약: ENGINEERING 빌드·의존성·코딩 규칙, ARCHITECTURE §1~4, TESTING §1, ADR-0004, ADR-0007, ADR-0008, DESIGN 인터페이스 §7(app·`--smoke`)
- 구현 메모:
  - 루트 CMake: `project(filescope VERSION 0.1.0 LANGUAGES CXX)`, C++17 필수·확장 없음, `CMAKE_EXPORT_COMPILE_COMMANDS ON`. pkg-config IMPORTED_TARGET: gtkmm-3.0, glibmm-2.4, giomm-2.4, sigc++-2.0, glib-2.0, gio-2.0, gtk+-3.0. `filescope_configure_target()`(`-Wall -Wextra -Wpedantic -Werror`, sanitizer, UBSan은 `-fno-sanitize-recover=undefined`)와 `filescope_add_test()`(TSan `setarch -R`) 유지. `foreach(m core job fs mon nav dash ui)`로 `src/<m>/CMakeLists.txt`, `tests/<m>/CMakeLists.txt`가 있을 때만 add_subdirectory. `TARGET filescope_ui`가 있으면 실행 파일에 링크.
  - app: `src/main.cpp`가 `Gtk::Application::create(kAppId)`, `--smoke` 옵션(창 제목을 표준 출력에 찍고 idle에서 종료), activate에서 제목 FileScope 창. ui 모듈이 생기기 전에는 main.cpp가 빈 `Gtk::ApplicationWindow`를 쓴다. `app_info.hpp`는 `namespace filescope`에 `kAppId = "io.github.filescope"`, `kAppName = "FileScope"`, `app_name()`, `app_version()`.
  - Makefile: 대상 이름과 의미 그대로(`build test format-check lint architecture asan ubsan tsan e2e integration stress benchmark verify`). `format-check`·`lint`는 `src`, `tests`의 `*.cpp`·`*.hpp` 전부. `integration`/`stress`/`benchmark`는 `ctest --preset debug -L <라벨> --no-tests=error` 유지(테스트 없으면 비0).
  - `.clang-format`: LLVM 기반, 들여쓰기 4, 100열, `Standard: c++17`. `.clang-tidy`: ENGINEERING 코딩 규칙의 검사 묶음, `WarningsAsErrors: '*'`, `HeaderFilterRegex: '^(src|tests)/'`.
  - `scripts/check-architecture.sh`: `*.cpp`·`*.hpp` 검사. ARCHITECTURE §1 표의 금지 include(모듈 디렉터리, `gtk/`, `gdk/`, `gtkmm`, `gdkmm`, core의 `sigc++`), `_internal.hpp`/`_testing.hpp` 규칙, `sqlite3.h`는 `src/his/`만.
  - `tests/test_architecture.cpp`: 임시 디렉터리 사본에 위반(예: `src/core`가 `mon/mon.hpp` 또는 `gtkmm.h` include)을 넣고 스크립트가 비0으로 끝나는지 확인(이전 `test_core_architecture.c`를 옮김).
  - `tests/support`: `test_support.{hpp,cpp}`, `namespace filescope::test`. 임시 디렉터리 생성·재귀 정리(RAII 클래스, 소멸 시 정리), HOME/XDG 임시 경로 설정·복원, "메인 루프를 돌리며 조건 대기(제한 시간)" 도우미(`bool wait_until(const std::function<bool()>&, unsigned timeout_ms)`). g_test와 함께 쓴다.
  - `scripts/lsan.supp`는 glibmm/gtkmm 전역 할당 항목만 추가할 수 있다(항목마다 이유 주석). `scripts/e2e-smoke.sh`는 그대로 쓰거나 C++ 실행 파일 경로만 맞춘다.
- 수용 조건 (Given/When/Then):
  - Given `libgtkmm-3.0-dev`가 설치된 Ubuntu 24.04, When `make build`, Then 종료 코드 0, 프로젝트 경고 0, 저장소에 `*.c`/`*.h` 소스 없음.
  - When `make test`, Then `app_info`와 `architecture` g_test가 실제로 실행되어 성공(라벨 `unit`).
  - When `make e2e`, Then Xvfb에서 `Gtk::Application` 앱이 뜨고 출력이 정확히 `FileScope`이며 종료 코드 0.
  - When `make format-check lint architecture`, Then 위반 0. 의도적 위반 사본에서는 `architecture`가 비0.
  - When `make asan ubsan tsan`, Then 별도 빌드 디렉터리에서 실행되어 오류 0.
  - When `make integration`, `make stress`, `make benchmark`(테스트 없음), Then 비0 종료(PASS로 처리하지 않음).
  - When `make verify`, Then 위 게이트가 차례로 통과.
- 필수 테스트 / 게이트: G1, G2, G4, G5, G6, G7(smoke)
- 예상 위험 / 차단 조건: `libgtkmm-3.0-dev` 미설치면 시작하지 않고 BLOCKED. sigc++ 2.10의 함수형 표기(`sigc::signal<void(int)>`) 컴파일 여부를 smoke 코드나 테스트 하나로 확인해 보고(DESIGN 인터페이스 §0). glibmm/gtkmm 헤더가 `-Wpedantic`·clang-tidy 경고를 내면 SYSTEM include로 막고, 검사를 끄는 경우 이유와 함께 보고. TSan과 glibmm 전역 초기화의 억제 필요 여부.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R1-T01 core C++ 포팅

- Task ID / 요구사항 ID: R1-T01 core C++ 포팅 / SEC-001, SEC-003(경로 검증·보호), 공통 기반(오류 모델, Event, Entry, UniqueFd)
- 상태: BACKLOG (R0-002 병합 후 READY). 이전 C 구현(a3b7e0f, 7d90a5e, 병합 1de4d68)은 R0-002에서 지워지고 이 작업이 C++로 다시 만든다.
- 목표: `src/core`(error, path, types, fd, event)를 DESIGN 인터페이스 §1, DESIGN 이벤트 §1대로 C++로 구현한다. 수용 조건은 C 판과 같다.
- 제외 범위: job/fs/mon/nav/dash/ui 구현, SEC-002(fs 작업 몫), 루트 빌드 파일(R0-002 소유), 시각 디자인.
- 기준 브랜치 / SHA: R0-002 통합 커밋
- 선행 작업: R0-002
- 허용 파일: `src/core/**`, `tests/core/**`
- 변경 금지: 루트 CMake·Makefile·CMakePresets·scripts, `tests/support/**`, `src/main.cpp`, `src/app_info.*`, `src/{job,fs,mon,nav,dash,ui}/**`, docs, harness, 디자인 파일
- 참조 계약: ARCHITECTURE §1~4, DESIGN 인터페이스 §0~1, DESIGN 이벤트 §1, DESIGN 메모리, ENGINEERING 오류·보안·코딩 규칙, ADR-0002, ADR-0004, ADR-0008
- 구현 메모: `src/core/CMakeLists.txt`가 `filescope_core`(STATIC, include `src`, glibmm-2.4·gio-2.0 링크)를 정의하고 `filescope_configure_target()`을 적용한다. `tests/core/CMakeLists.txt`는 테스트 파일마다 실행 파일을 만들고 `filescope_core`, `filescope_test_support`에 링크, 라벨 `unit`.
- 수용 조건 (Given/When/Then):
  - Given errno 표의 각 값, When `core::error_code_from_errno`, Then ENGINEERING 오류 §2 대응과 일치. `error_from_errno(ENOENT, "open", p)`의 message가 `"open: <p 표시형>: <strerror>"` 형식.
  - Given `Gio::Error(Gio::Error::NOT_SUPPORTED, "x")`(또는 `G_IO_ERROR_NOT_SUPPORTED`의 `Glib::Error`), When `core::error_from_glib`, Then NOT_SUPPORTED이고 원본 message 보존. ENGINEERING 오류 §1 대응표의 나머지 코드와 다른 도메인(→FAILED)도 확인.
  - Given `Result<int>`와 `Result<void>`, Then 성공·실패 생성, `ok()`, `value()`, `error()`가 계약대로 동작(실패 Result의 `value()`는 테스트하지 않음: abort 계약).
  - Given 이름 "", "a/b", ".", "..", 내부 NUL 포함 이름, 256바이트 이름, When `core::validate_name`, Then 각각 INVALID_PATH 또는 NAME_TOO_LONG. Given "notes.md", Then 성공.
  - Given 상대 경로·내부 NUL 경로·PATH_MAX 이상 경로, When `core::validate_absolute`, Then 실패와 해당 코드.
  - Given "/usr/bin/x"(WRITE), "/"(REMOVE), HOME 경로(REMOVE), "/run/user/<uid>/a"(WRITE), 임시 디렉터리 하위(REMOVE), When `core::check_protected`, Then 앞 셋 PROTECTED_PATH, 뒤 둘 성공. READ는 모두 성공.
  - Given "/a//b/./c/../d", When `core::canonicalize`, Then "/a/b/d". `core::is_ancestor("/a/b", "/a/bc")`는 false.
  - Given `UniqueFd`, Then 소멸·`reset`·이동 대입에서 fd가 정확히 한 번 닫힌다(`fcntl(F_GETFD)`로 확인), `release` 뒤에는 닫지 않는다.
  - Given `EventPtr` 1개를 두 스레드가 복사·해제 10만 회, Then TSan·ASan 오류 없음과 마지막 해제에서 소멸(소멸 감지는 `std::weak_ptr`).
  - `core::to_string(EventKind::RESYNC_DONE)` == "RESYNC_DONE" 등 모든 kind.
- 필수 테스트 / 게이트: G1, G2, G4, G5, G6(EventPtr 공유 테스트)
- 예상 위험 / 차단 조건: 루트 빌드와 support는 R0-002 소유이므로 필요하면 보고만 한다. HOME 보호 테스트는 HOME을 임시 경로로 바꿔 실행.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R1-T02 job C++ 포팅

- Task ID / 요구사항 ID: R1-T02 job C++ 포팅 / JOB-001, JOB-002, JOB-003, JOB-008
- 상태: BACKLOG (R1-T01 병합 후 READY). 이전 C 구현(87e7761, 병합 49daab4)을 C++로 다시 만든다.
- 목표: `src/job` `job::JobQueue`를 DESIGN 인터페이스 §2, DESIGN 상태 §2, DESIGN 스레드대로 구현한다(동시 실행 1, FIFO, 10Hz 진행, 취소, 항목 결과, `std::thread` worker, `Glib::Dispatcher` 전달, sigc++ 신호).
- 제외 범위: 일시정지·재개(JOB-006/007), 우선순위·동시성 설정(JOB-009/010), 이력(JOB-011), 재시도(JOB-012), 파일 작업 본문(fs 몫).
- 기준 브랜치 / SHA: R1-T01 통합 커밋
- 선행 작업: R1-T01
- 허용 파일: `src/job/**`, `tests/job/**`
- 변경 금지: 루트 CMake·Makefile·scripts, `tests/support/**`, 다른 모듈, docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §0·§2, DESIGN 상태 §2, DESIGN 스레드 §1~5, DESIGN 메모리, ENGINEERING 오류 §4, ADR-0008
- 수용 조건 (Given/When/Then):
  - Given 작업 A, B를 차례로 제출, When 메인 루프 실행, Then `signal_state` 순서 A:QUEUED, B:QUEUED, A:RUNNING, A:DONE, B:RUNNING, B:DONE (B는 A 종료 전 RUNNING이 되지 않음). QUEUED는 `submit` 반환 전에 동기로 온다.
  - Given 본문이 worker에서 실행 중, When 메인 루프 반복, Then 메인 컨텍스트가 막히지 않는다(본문 실행 중 idle 처리기가 돈다).
  - Given 100ms 동안 진행을 1만 번 보고하는 본문, Then `signal_progress`는 2회 이하 + 종료 전 마지막 1회이고 마지막 값이 최종 값과 같다. bytes_total=-1이면 그대로 전달.
  - Given QUEUED 작업, When cancel, Then 즉시 CANCELLED(error CANCELLED), 본문 미실행, 본문 캡처 소멸 1회(메인 스레드).
  - Given cancellable을 확인하는 RUNNING 본문, When cancel, Then CANCELLED 하나만 통지되고 그 전 항목 결과는 `results()`로 조회된다.
  - Given 항목 3개 중 1개 실패를 기록하고 성공을 반환한 본문, Then FAILED + PARTIAL.
  - Given 실행 중 작업과 대기 작업, When `shutdown()`(또는 소멸), Then 반환 후 신호 없음, 모든 본문 캡처가 메인 스레드에서 소멸, 누수 없음.
  - Given shutdown 진행 중(본문 캡처의 소멸자 안에서), When submit, Then Error CANCELLED이고 넘긴 본문은 그 호출 안에서 소멸.
  - Given 예외를 던지는 본문(계약 위반 방어), Then 프로그램이 끝나지 않고 FAILED.
- 필수 테스트 / 게이트: G1, G2, G4, G5, G6
- 예상 위험 / 차단 조건: Dispatcher를 main에서 만들고 소멸해야 하는 glibmm 규칙과 합류 순서(TSan 확인). sigc++ 신호를 worker에서 만지지 않기.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R1-T03 파일 작업 (fs)

- Task ID / 요구사항 ID: R1-T03 파일 작업 / FS-001, FS-002, FS-004, FS-005, FS-006, FS-007, FS-008, FS-009, FS-010, FS-012, FS-014, FS-018, SEC-002 (FS-003·011·013은 ui 몫, API 지원만)
- 상태: BACKLOG (R1-T01·T02 병합 후 READY). 이전 C 시도는 중단·폐기(ADR-0007). C++ 계약으로 새로 시작한다.
- 목표: `src/fs` 공개 API(DESIGN 인터페이스 §3)를 ADR-0005 규칙으로 구현한다: 동기 생성·이름 변경·휴지통·텍스트 읽기/저장, 작업 큐 기반 복사·이동·일괄 휴지통·영구 삭제, 충돌 정책, 확인(`Confirmation::CONFIRMED`).
- 제외 범위: 실행 취소(FS-019), 일괄 이름 변경(FS-015), 휴지통 관리 화면(R2), UI.
- 기준 브랜치 / SHA: R1-T02 통합 커밋
- 선행 작업: R1-T01, R1-T02
- 허용 파일: `src/fs/**`, `tests/fs/**`, `tests/integration/test_fs_*.cpp`
- 변경 금지: 루트 CMake·Makefile·scripts, `tests/support/**`, 다른 모듈(core 포함, core 변경이 필요하면 Coordinator에 보고), docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §0·§3, ENGINEERING 보안 §1~4, ENGINEERING 오류, DESIGN 메모리 §3, DESIGN 상태 §2, ADR-0005, ADR-0008
- 수용 조건 (Given/When/Then): 모든 경로는 `g_dir_make_tmp` 아래, HOME/XDG는 임시 경로.
  - FS-001/002: Given 빈 디렉터리, When `create_file` "a.txt" / `create_dir` "d", Then 생성되고 절대 경로 반환. 같은 이름 다시 → EXISTS, 기존 내용 불변. 쓰기 권한 없는 디렉터리 → PERMISSION_DENIED. 이름 "a/b" → INVALID_PATH, 파일 미생성.
  - FS-008: Given a.txt와 b.txt, When `rename` a.txt→b.txt, Then EXISTS, 두 파일 내용 불변.
  - FS-004/005 (E07): Given 텍스트 파일 읽기 후 외부에서 내용 변경, When `write_text`(expected=읽은 stamp), Then CONFLICT, 외부 내용 유지. 변경 없을 때 저장은 성공, 모드 유지, 디렉터리에 `.filescope-*` 잔여 없음. 4MiB 초과 파일 read → TOO_LARGE. expected 없음 + `Confirmation::NONE` → NOT_CONFIRMED.
  - FS-006: Given 임시 XDG_DATA_HOME, When `trash`, Then 원본 사라지고 휴지통 files 디렉터리에 존재. 휴지통 미지원 경로(재현 불가하면 NOT_RUN 사유 기록) → NOT_SUPPORTED이고 원본 유지.
  - FS-007/014: Given 파일 3개, When `delete_permanently`(NONE), Then Error NOT_CONFIRMED(제출 안 됨), 3개 유지. CONFIRMED면 DONE, 모두 삭제. 그중 1개가 쓰기 권한 없는 디렉터리 안이면 FAILED(PARTIAL), 나머지 삭제, 항목 결과 3개.
  - FS-009/012: Given 하위 디렉터리·심볼릭 링크·FIFO가 있는 트리, When `copy`, Then 구조·내용·권한 비트·mtime 일치, 링크는 링크로, FIFO는 항목 실패(NOT_SUPPORTED), 상태 FAILED(PARTIAL).
  - FS-010: Given 같은 장치 이동, Then rename으로 처리(ino 유지). 디렉터리를 자기 하위로 이동 → 제출 시 INVALID_PATH.
  - FS-018: Given 대상에 같은 이름 존재, When 정책 FAIL / SKIP / KEEP_BOTH / OVERWRITE(CONFIRMED), Then 각각 EXISTS 실패 / skipped / "a (2).txt" 생성 / 대상 교체. OVERWRITE에 CONFIRMED 없음 → NOT_CONFIRMED. 디렉터리→파일 덮어쓰기는 항목 실패.
  - 취소 (E06): Given 64MiB 파일 복사 중, When cancel, Then CANCELLED, 대상 디렉터리에 부분 파일·임시 파일 없음, 원본 유지.
  - 보호 경로: Given "/usr/x"에 `create_file` 또는 "/" `delete_permanently`(CONFIRMED), Then PROTECTED_PATH, 시스템에 쓰기 시도 없음.
  - EXDEV 이동: 테스트 환경에 다른 장치(tmpfs 등)가 있으면 통합 테스트, 없으면 NOT_RUN 사유 기록(PASS 아님).
- 필수 테스트 / 게이트: G1, G2, G3, G4, G5, G6
- 예상 위험 / 차단 조건: ENOSPC 재현(작은 tmpfs는 root 필요하므로 쓰기 실패 주입 지점을 내부 함수로 두고 단위 테스트, 실제 재현은 NOT_RUN 기록). 휴지통 GIO 동작이 XDG 경로·마운트에 따라 다름. 테스트가 root로 돌면 권한 테스트 skip 처리 확인. `Gio::File::trash`가 던지는 `Glib::Error`를 경계에서 잡기.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R1-T04 감시 (mon)

- Task ID / 요구사항 ID: R1-T04 감시 / MON-001, 002, 003, 006, 008, 009, 010, 011, 012, 013, 014, 015, 016, 018, 019, 020, 021, 027, 028, 029, DASH-002·U-4 데이터 원천(루트 크기 색인, size_delta/root_total) (MON-017은 전달 계약까지, 화면 반영은 R1-T06)
- 상태: BACKLOG (R1-T01 병합 후 READY). 이전 C 시도는 중단·폐기(ADR-0007). C++ 계약으로 새로 시작한다.
- 목표: `src/mon` `mon::Watcher`를 DESIGN 인터페이스 §4, DESIGN 이벤트 전체(§8 크기 색인 포함), DESIGN 상태 §1, DESIGN 스레드대로 구현한다. 루트별 크기 색인을 재귀 등록·재탐색 순회에서 만들고 이벤트마다 size_delta/root_total을 채우며 루트 총용량 조회를 제공한다(ADR-0006).
- 제외 범위: 읽기 계열 이벤트(MON-004/005/007), 일시정지(MON-022), 필터(MON-024~026), 자체 이벤트 구분(MON-032), 이력 저장(R2).
- 기준 브랜치 / SHA: R1-T01 통합 커밋
- 선행 작업: R1-T01
- 허용 파일: `src/mon/**`, `tests/mon/**`, `tests/integration/test_mon_*.cpp`
- 변경 금지: 루트 CMake·Makefile·scripts, `tests/support/**`, 다른 모듈(core 포함, Event 필드 변경이 필요하면 Coordinator에 보고), docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §0·§1·§4, DESIGN 이벤트 §1~9, DESIGN 상태 §1, DESIGN 스레드, DESIGN 메모리 §4(색인 예산), ADR-0003, ADR-0006, ADR-0008
- 수용 조건 (Given/When/Then): 외부 변경은 테스트가 syscall 또는 argv 기반 `Glib::spawn_sync`(`g_spawn_sync`)로 만들고, 대기는 조건 + 2초 제한.
  - E01: Given 비재귀 루트, When 파일 생성·쓰기·닫기·chmod·삭제, Then CREATE, MODIFY, CLOSE_WRITE, ATTRIB, DELETE가 이 순서로 오고 CLOSE_WRITE의 `stat->size`가 쓴 크기와 같다.
  - MON-027: Given 한 파일에 4KiB 쓰기 100회를 빠르게, Then MODIFY 이벤트 수 < 100이고 merged_count 합이 수신한 IN_MODIFY 수와 같다. 중간에 같은 경로의 다른 kind가 끼면 그 앞뒤 MODIFY는 합쳐지지 않는다(정규화 단위 테스트).
  - MON-010/028: Given 루트 안 같은 디렉터리 rename, Then RENAME 1개(old_path, path, cookie≠0). 다른 하위 디렉터리로 이동 → MOVE 1개. 루트 밖으로 이동 → 시간창(50ms) 뒤 MOVED_OUT. 밖에서 안으로 → MOVED_IN.
  - MON-018/019 (E02): Given 재귀 루트, When `mkdir -p a/b/c` 직후 c 안에 파일 생성, Then a, b, c 감시 등록(watch_count 증가)과 그 파일의 CREATE(합성 또는 커널) 수신. a를 루트 밖으로 이동하면 a 하위 watch 해제(watch_count 감소). 디렉터리 rename 뒤 그 안 파일 수정 이벤트의 path가 새 경로.
  - MON-012/013/014: Given 루트 삭제, Then DELETE_SELF 이벤트와 STOPPED(ROOT_DELETED). 루트 이동 → MOVE_SELF, STOPPED(ROOT_MOVED). 실제 UNMOUNT는 root가 필요하면 NOT_RUN 사유 기록, 정규화 단위 테스트(원시 이벤트 버퍼 입력)로 대체 검증.
  - MON-016: Given 하위 디렉터리 삭제, Then IN_IGNORED 후 registry에서 제거(watch_count 감소), 이벤트로 노출되지 않음. remove_root 뒤 늦은 이벤트는 전달되지 않음.
  - MON-015/029 (E03): Given `mon::testing::inject_overflow`, Then OVERFLOW(gap_id=n) → 상태 DEGRADED→RESYNCING→ACTIVE → RESYNC_DONE(gap_id=n). 주입 직전·직후 만든 디렉터리도 재탐색 뒤 감시된다. `set_queue_capacity(16)`로 줄이고 파일 1000개 생성 → OVERFLOW 최소 1회, OVERFLOW 없이 이벤트가 빠지는 경우 없음.
  - MON-020/021: Given 루트 2개, Then 각 이벤트의 watch_id가 맞음. 겹치는 경로 add_root → EXISTS. 없는 경로 → NOT_FOUND. remove_root → STOPPED(USER).
  - 크기 색인 (DESIGN 이벤트 §8): Given 파일 a(100B), b(200B), 하위 디렉터리 d 안 c(300B)가 있는 재귀 루트, When 등록 완료(ACTIVE), Then WatchInfo·`root_total()` = 600B, file_count 3, total_known true. REGISTERING 중 받은 이벤트는 size_delta·root_total이 nullopt.
  - size_delta: Given 위 루트, When a에 50B 덧붙임 → c 삭제 → 새 파일 e(10B) 생성·쓰기 → d를 루트 밖으로 이동 → 밖의 디렉터리(파일 2개 합 70B)를 안으로 이동, Then 각 이벤트의 size_delta가 +50, −300, (CREATE 0 또는 10, 이후 MODIFY/CLOSE_WRITE 합계 10), −(d 하위 합), +70이고 매 이벤트 root_total이 실제 `du --apparent-size` 상당 합(테스트가 lstat으로 직접 계산)과 같다.
  - 불변식: 같은 루트 이벤트를 수신 순으로 따라갈 때 둘 다 값이 있는 구간에서 `root_total[n] = root_total[n-1] + size_delta[n]`. 병합된 MODIFY의 size_delta는 원시 변화 합.
  - 중복 CREATE: Given `mkdir -p a/b` 직후 b 안 파일 생성으로 합성 CREATE와 커널 CREATE가 모두 온 경우, Then 총용량은 한 번만 늘어난다(두 번째 size_delta=0).
  - 디렉터리 rename: Given 하위 파일이 있는 디렉터리 rename, Then RENAME size_delta=0, 이후 그 안 파일 수정의 size_delta가 정확(색인 경로가 따라옴).
  - overflow: Given 합성 overflow 주입 전후로 파일 크기를 바꿈, Then OVERFLOW는 nullopt, RESYNC_DONE의 size_delta = 재구축 총용량 − 유실 직전 총용량, 그 뒤 root_total이 실제 합과 같다.
  - 미상: Given 루트 DELETE_SELF, Then 그 이벤트와 이후 `root_total()`은 nullopt.
  - G8 메모리: 10만 파일(디렉터리 1만) fixture 재귀 등록 전후 RSS 차이와 등록 소요 시간을 기록(DESIGN 메모리 §4 예산 16MiB, 측정 전 PASS 금지).
  - 수명 (E10): Given 이벤트 폭주 중, When Watcher 소멸, Then 반환 후 신호 없음, ASan·TSan 오류 없음.
  - 정규화 단위 테스트: 원시 `struct inotify_event` 버퍼(버퍼 경계에 걸친 이벤트, cookie 짝, 모르는 wd)를 넣어 기대 이벤트 열과 비교한다(입구는 `mon_testing.hpp`).
  - G8: `tests/integration/test_mon_stress_*.cpp`로 초당 1000 이벤트 10초, 최종 디렉터리 상태와 수신 이벤트로 재구성한 상태가 일치하거나 gap이 표시됨. 수치는 TESTING §5 기준 성능 형식으로 기록(측정 전 PASS 금지).
- 필수 테스트 / 게이트: G1, G2, G3, G4, G5, G6, G8
- 예상 위험 / 차단 조건: 실제 커널 overflow·UNMOUNT는 root 없이 재현이 어렵다(합성으로 검증, 실제는 NOT_RUN 기록). WSL에서 Windows 경로(/mnt/c)는 inotify가 동작하지 않으므로 Linux 파일 시스템 임시 경로에서만 테스트. 타이밍 의존 테스트는 조건 대기로 안정화. 전달 큐·Dispatcher 수명(합류 후 소멸).
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R1-T05 nav C++ 포팅

- Task ID / 요구사항 ID: R1-T05 nav C++ 포팅 / NAV-001, NAV-002, NAV-003, NAV-004, NAV-005, NAV-010, NAV-013, NAV-014 (NAV-006 멀티 탭은 ui 몫)
- 상태: BACKLOG (R1-T01 병합 후 READY). 이전 C 구현(47f8824)을 C++로 다시 만든다.
- 목표: `src/nav` 공개 API(DESIGN 인터페이스 §5)를 구현한다: 비동기 디렉터리 목록(sigc++ 결과 슬롯), 이동 이력(`nav::History`), breadcrumb 분해, 자동완성, 홈, 즐겨찾기(`nav::Bookmarks`, `Glib::KeyFile`).
- 제외 범위: 위젯(ui 몫), 세션 복원(NAV-015), 최근 경로·파일(NAV-011/012), GTK 북마크 가져오기(미결 U-7).
- 기준 브랜치 / SHA: R1-T01 통합 커밋
- 선행 작업: R1-T01
- 허용 파일: `src/nav/**`, `tests/nav/**`
- 변경 금지: 루트 CMake·Makefile·scripts, `tests/support/**`, 다른 모듈, docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §0·§1(Entry)·§5, DESIGN 스레드 §1·§4, ENGINEERING 보안 §1, ENGINEERING 오류, SRS 탐색 공통 계약, ADR-0008
- 수용 조건 (Given/When/Then):
  - NAV-001/014: Given 파일 3개(숨김 1개), 디렉터리 1개, 심볼릭 링크 1개, 끊긴 링크 1개, When `list_dir_async`(show_hidden=false), Then 숨김 제외, 링크는 type=SYMLINK에 target_type 올바름, 끊긴 링크는 is_broken_link. show_hidden=true면 숨김 포함. "."과 ".."은 없음. 결과 슬롯은 메인 스레드에서 정확히 한 번 호출.
  - Given 권한 000 디렉터리, Then Error PERMISSION_DENIED. Given 이미 취소된 cancellable, Then CANCELLED.
  - Given 슬롯이 `sigc::trackable` 객체에 묶여 있고 완료 전에 그 객체가 소멸, Then 크래시·ASan 오류 없음(슬롯 호출 없음).
  - NAV-013: dirs_only=true면 디렉터리와 디렉터리를 가리키는 링크만.
  - NFR-003 준비: Given 1만 파일 fixture, When list_dir, Then 성공과 소요 시간 기록(목표 1초, 기록만 하고 판정은 G8).
  - NAV-002: push A, B, C → back=B, back=A, back=nullopt, forward=B, push D → forward 불가. 같은 경로 연속 push는 무시. 101번째 push에서 가장 오래된 항목 삭제. `parent("/")`=nullopt.
  - NAV-003: `breadcrumb("/home/u/p")` = {"/", "/home", "/home/u", "/home/u/p"}, `breadcrumb("/")` = {"/"}. 비 UTF-8 이름 바이트 보존.
  - NAV-004: Given 디렉터리 "proj", "prof", 파일 "pro.txt", When `complete_async("<tmp>/pro")`, Then 디렉터리 두 개만 이름순, max_results 준수.
  - NAV-010: Given 임시 XDG_CONFIG_HOME, When add 2개 → save → 다시 load, Then 같은 순서. 중복 add → EXISTS. 깨진 파일 load → Error(예외 아님), 파일 내용 불변.
  - NAV-005: 테스트 프로세스 시작 시 HOME을 임시 경로로 두면 `nav::home()`이 그 값.
- 필수 테스트 / 게이트: G1, G2, G4, G5
- 예상 위험 / 차단 조건: `Glib::get_home_dir`의 HOME 캐시 동작. 비 UTF-8 파일 이름 fixture 생성. `Glib::KeyFile`이 던지는 `Glib::Error`를 경계에서 잡기. giomm-2.4에 GTask 래퍼가 없으므로 C GTask 사용 시 결과 슬롯을 worker에서 만지지 않기.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R1-T06 메인 창 통합 (ui)

- Task ID / 요구사항 ID: R1-T06 메인 창 통합 / NAV-001~006, NAV-010, NAV-013, NAV-014, FS-001~014, FS-018, MON-017, JOB-003, JOB-008, SEC-002(확인 화면), DASH-001(세션 집계), DASH-002(변경량 1분봉), DASH-003(이벤트 로그), DASH-005(로그 칩·경로 거르기), 헤더 지표, UI P0(UI-001/005/007/011/012/015/016/018~022/025)의 화면 연결
- 상태: BACKLOG (R1-T03·T04·T05·T07 완료 후 착수. U-1/4/5/6/9 결정 완료, PROGRESS 미결 사항 결정 기록 참조)
- 목표: `src/ui`와 `src/main.cpp`로 gtkmm 메인 창(`ui::MainWindow`)을 만들고 nav/fs/mon/job/dash 공개 API를 연결한다. 외부 파일 변경이 새로고침 없이 목록·이벤트 로그·1분봉에 반영되고(MON-017), 파일 작업은 진행률·취소와 함께 수행된다.
- 시각 기준: 루트 DESIGN.md(승인)와 docs/design/prototype/main-window.html(하단 패널 [이벤트 로그 | 변경량 · 1분봉] 탭 포함). 루트 DESIGN.md "GTK3 구현 메모"의 위젯 대응(gtkmm 클래스로 읽기, DESIGN 인터페이스 §7), 색 토큰 CSS, 틱 보간, 모션 감소 규칙을 그대로 따른다. 색·간격·글꼴·레이아웃·아이콘을 새로 정하지 않는다. 시안에 없는 화면(U-6 목록)은 결정 U-6대로 루트 DESIGN.md 토큰·규칙 안에서 구현하고 코드에 `// design-pending: U-6` 표시를 달아 묶음 QA에서 화면을 확인받는다.
- 제외 범위: 변경 내용 패널(R2 이력 의존), 트레이·요약 창과 창 닫은 뒤 감시 유지(R2), 일시 정지(R2), 검색, 라이트 테마, 1분봉 시간 범위 변경(DASH-006, P1).
- 기준 브랜치 / SHA: R1-T03·T04·T05·T07 통합 커밋
- 선행 작업: R1-T03, R1-T04, R1-T05, R1-T07(dash) (R1-T02는 T03 경유)
- 허용 파일: `src/ui/**`, `src/main.cpp`, `tests/ui/**`, `scripts/e2e-*.sh`
- 변경 금지: 루트 CMake·Makefile·check-architecture.sh, 다른 모듈, `src/app_info.*`, docs, harness, `PRODUCT.md`, 루트 `DESIGN.md`, `.impeccable/**`, `docs/design/prototype/**`
- 참조 계약: DESIGN 인터페이스 전체(특히 §6 dash, §7 ui), DESIGN 스레드 §1·§4, DESIGN 상태(표시 규칙), DESIGN 이벤트 §6·§7·§8, ADR-0006, ADR-0008, ARCHITECTURE §7(dash 배치), ENGINEERING 보안 §3·§4, ENGINEERING 접근성, 루트 DESIGN.md Components·States·GTK3 구현 메모
- 수용 조건 (Given/When/Then): Xvfb, HOME·XDG 임시 경로, 테스트 fixture 안에서만.
  - NAV: Given 앱 시작, Then 홈 목록 표시. 폴더 더블클릭/Enter로 이동, Alt+←/→/↑로 뒤로/앞으로/상위, breadcrumb 항목 클릭으로 이동. 읽을 수 없는 폴더로 이동하면 기존 목록 유지 + 권한 오류 상태. Ctrl+T 새 탭, 탭마다 독립 이력. Ctrl+H 숨김 토글. 즐겨찾기 추가 후 재시작해도 사이드바에 남음. 트리 노드 펼치기는 비동기.
  - MON-017 (E01): Given 감시 루트 안 폴더를 보는 중, When 외부 `touch`·쓰기·`rm`·`mv`, Then 2초 안에 행 추가·크기 갱신·삭제 표시(취소선 후 제거)·이름 변경이 목록에 반영되고 루트 DESIGN.md Tick 규칙 적용, 모션 감소 설정이면 플래시 없음. 이벤트 수신→모델 반영 지연을 로그로 남김(NFR-002 측정 기록).
  - 변동 열 (U-4): Given 목록에 보이는 파일, When 외부에서 1.2KB 덧붙임 → 41KB 잘라냄, Then 변동 열이 이벤트 size_delta 그대로 `▲ +1.2 KB` → `▼ −41.0 KB`(직전 이벤트 대비, U+2212). 생성은 `● 신규`, 삭제는 `✕ 삭제`, 이동·속성은 보합 표기. size_delta가 nullopt면 수치를 표시하지 않고 accessible name에 "변동 알 수 없음"(표시 형식은 U-6 규칙, QA 화면 확인). ui는 이 값을 얻으려고 파일을 다시 stat하지 않는다.
  - DASH-003/005 이벤트 로그: Given 외부 변경, Then 로그 맨 위에 시각·이벤트·경로·값(size_delta) 행 추가, 최대 500행, 칩(전체/생성·삭제/수정/이동/속성)과 경로 거르기가 원본 기록을 바꾸지 않고 표시만 거름, 행 선택 시 목록에서 해당 파일 선택.
  - DASH-001 세션 집계·헤더 지표: Given 생성 2·수정 3·삭제 1 이벤트, Then 집계 숫자가 `Dash::counts()`와 같음. 헤더의 감시 경로 수, 최근 1분 이벤트 수(`events_last_minute`), 반영 지연 P95(ui가 모델 반영 직후 `record_latency`로 기록한 값)가 표시됨. 표본 없으면 지표는 비움.
  - DASH-002 변경량 1분봉: Given 하단 패널 "변경량 · 1분봉" 탭, Then 최근 30분 봉(`candles(30)`)을 `Gtk::DrawingArea` + `Cairo::Context`로 그림. 봉 색은 종가>시가 up, 종가<시가 down, 같으면 vol-mid(시안), 이벤트 없는 분은 봉 없음, 거래량 막대는 생성·수정·삭제를 쌓음, 오른쪽 축과 현재가 표시, 키보드 ←/→로 분 선택 시 시·고·저·종과 생성·수정·삭제 수를 툴팁과 accessible description으로 제공, Esc로 해제. 외부에서 파일을 키우고 줄이면 같은 분 봉의 고가·저가에 반영됨. level_known=false인 분은 봉을 그리지 않고 거래량만. "새 창으로"는 같은 Dash를 보는 별도 `Gtk::Window`를 열고 두 창이 함께 갱신됨. 탭 전환은 ←/→ 키로도 가능(시안).
  - 감시 상태: 감시하지 않는 폴더 → 조용한 띠 + "감시 시작"; 루트 삭제 → 반전 띠 + stale 목록 + "상위 폴더로 이동"; RESYNC_DONE → 조용한 overflow 띠와 목록 다시 읽기(E03).
  - FS: 새 파일, 새 폴더, 이름 변경(F2), 휴지통(Delete), 영구 삭제(Shift+Delete, 확인 화면 뒤 CONFIRMED), 복사·잘라내기·붙여넣기(Ctrl+C/X/V), 다중 선택, 기본 앱 열기. 붙여넣기 충돌은 `fs::find_conflicts` 결과로 정책을 고른 뒤 제출. 휴지통 미지원은 오류 표시, 자동 영구 삭제 없음. 텍스트 편집 저장 충돌은 경고, 무단 덮어쓰기 없음(E07).
  - JOB: 진행 중 작업의 진행률(미확정이면 indeterminate)과 취소 버튼, 취소 시 부분 결과 표시, 실행 중에도 목록 탐색 입력이 응답(NFR-015).
  - 접근성: 위 동작 모두 키보드로 가능, 보이는 포커스, 버튼·행 accessible name, 상태를 색 외 기호·문구로 구분.
  - 종료 (E10): 복사 작업·이벤트 폭주 중 창 닫기 → DESIGN 스레드 §4 순서로 정상 종료, ASan 누수 없음(lsan.supp 범위 밖).
  - 기존 `--smoke` 동작 유지(`make e2e` 통과).
- 필수 테스트 / 게이트: G1, G2, G3, G4, G5, G6, G7 (+ 실제 Ubuntu 수동 검증 기록: 캡처, 키보드 탐색, 빈·로딩·오류 상태)
- 예상 위험 / 차단 조건: 시안 없는 화면(U-6)과 R1 UI 범위(U-1) 미결. `Gtk::TreeView` 1만 행 갱신 성능. Xvfb와 실제 Wayland 차이. 글꼴·기호 렌더링은 실제 Ubuntu에서 재확인(루트 DESIGN.md §4). gtkmm 래퍼 없는 기능은 `gobj()`로 C API 사용.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R1-T07 dash 데이터 모델

- Task ID / 요구사항 ID: R1-T07 dash 데이터 모델 / DASH-001(세션 집계), DASH-002(변경량 1분봉), 헤더 지표(최근 1분 이벤트, 반영 지연 P95)
- 상태: BACKLOG (R1-T01 병합 후 READY). 이전 C 시도는 중단·폐기(ADR-0007). C++ 계약으로 새로 시작한다.
- 목표: `src/dash` `dash::Dash`를 DESIGN 인터페이스 §6대로 구현한다. GTK·파일 I/O·스레드 없이 시간을 인자로 받아 1분봉(시·고·저·종, 생성·수정·삭제 거래량, 링 버퍼 ≥30분)과 집계를 계산한다. 화면은 R1-T06.
- 제외 범위: 차트 그리기(ui), 시간 범위 변경(DASH-006), 영속 저장(R2), 이상 활동(DASH-015).
- 기준 브랜치 / SHA: R1-T01 통합 커밋
- 선행 작업: R1-T01
- 허용 파일: `src/dash/**`, `tests/dash/**`
- 변경 금지: 루트 CMake·Makefile·scripts, `tests/support/**`, 다른 모듈, docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §0·§1·§6, DESIGN 이벤트 §1·§8, ARCHITECTURE §7(dash 배치), ADR-0006, DESIGN 메모리 §4
- 수용 조건 (Given/When/Then): 테스트는 `core::make_event`로 만든 이벤트와 고정 시각을 쓴다.
  - 봉: Given 루트 1 기준값 1000B(분 0 시작), When 분 0 안에서 root_total 1200 → 900 → 1100 이벤트, Then 분 0 봉 = 시 1000, 고 1200, 저 900, 종 1100. 분 1 첫 이벤트 전 tick이면 분 1 시가 1100, has_events=false.
  - 다중 루트: Given 루트 A 500, B 300, When A 이벤트 root_total 600, Then 수준 900 (합). remove_root(B)는 수준 600으로 바뀌고 거래량은 그대로.
  - 거래량: Given CREATE 2(합성 1 포함), MODIFY 3(merged_count와 무관하게 3건), DELETE 1, CLOSE_WRITE 4, RENAME 1, Then creates 2, modifies 3, deletes 1. 세션 집계는 moves 1 포함.
  - 미상: Given root_total이 nullopt인 이벤트, Then 그 분 level_known=false, 거래량은 셈. 다음 값 있는 이벤트부터 수준 회복.
  - OVERFLOW가 있던 분은 has_gap=true.
  - 링 버퍼: capacity 10 요청 → 30으로 올림. 90분 흘린 뒤 `candles(100)`은 30개(가장 오래된 것부터), 메모리 증가 없음.
  - 시계 역행: 현재 분보다 과거 observed_at_us 이벤트는 현재 분에 들어감.
  - 지표: 최근 60초 경계(59.9초 포함, 60.1초 제외) 이벤트 수, 지연 표본 1..1024개 P95가 정렬 기준 값과 같음, 표본 없으면 nullopt.
- 필수 테스트 / 게이트: G1, G2, G4, G5
- 예상 위험 / 차단 조건: 분 경계는 UTC 60초 기준이라 30분 단위 시간대 오프셋 지역에서도 화면 분 표시와 맞는지 QA 확인.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R2 공통 (2026-11-25)

- 범위는 사용자 결정(PROGRESS 결정 기록 "R2 범위")과 docs/PRD.md §3. 계약은 DESIGN 인터페이스 §3·§4·§7 "R2 추가", §8~§11, 이벤트 §10, 스레드·상태·메모리 R2 항목, DB 스키마, ADR-0009(제안). R2 계약은 제안 상태이며 Coordinator·사용자 승인 뒤 계약이 필요한 작업을 READY로 올린다.
- 모든 파일 테스트는 임시 디렉터리 안, HOME·XDG_*는 임시 경로. his 테스트는 `Options::data_dir`도 임시 경로(TESTING §8).
- ui 작업의 시각 기준은 루트 DESIGN.md와 docs/design/prototype/(main-window.html, tray.html)이다. 색·간격·글꼴·레이아웃·아이콘을 새로 정하지 않는다. R2 화면(전체 이력, 이력 끔, 트레이 경로 4개 이상, 검색, 휴지통, 미리보기·저장 충돌)은 docs/design/prototype/r2-screens.html과 루트 DESIGN.md "R2 화면"을 따른다(U-10 시안 확정, 2026-11-25).
- 게이트 표기: G1 build, G2 test, G3 integration, G4 format-check·lint·architecture, G5 asan·ubsan, G6 tsan, G7 e2e, ui-interaction(`make ui-interaction`), G8 stress·benchmark. 병합 전 `make verify`.

## R2-T00 R1 QA Low 정리 (N1~N3)

- Task ID / 요구사항 ID: R2-T00 / FS-009·FS-018(N1), FS-010(N2), NAV-001·UI-005 목록 정렬(N3). 출처 docs/qa/r1-qa-report.md "새 발견 사항"
- 상태: READY
- 목표:
  - N1: 디렉터리 대상에 copy + OVERWRITE(CONFIRMED)일 때 대상을 먼저 지우지 않는다. move(F5)와 같은 staging 방식으로 대상을 같은 디렉터리의 `.filescope-*` 임시 디렉터리로 옮겨 두고 복사한다. 성공하면 백업을 지우고, 실패·취소면 부분 복사본을 지우고 백업을 되돌린다.
  - N2: EXDEV 이동 폴백에서 복사한 항목 목록(상대 경로, 종류, dev·ino·size·mtime_ns)을 남기고, 원본 삭제는 목록에 있고 stamp가 같은 항목만 한다. 목록에 없거나 바뀐 항목이 남은 디렉터리는 지우지 않고 그 항목을 CONFLICT로 기록한다.
  - N3: 파일 목록 정렬을 폴더 먼저 + 표시 이름의 `Glib::ustring::collate_key_for_filename` 비교로 바꾼다(file-2가 file-10 앞).
- 제외 범위: fs 공개 선언 변경(R2-T02), 정렬 열 선택·다중 정렬(UI-010, P1), 그 밖의 ui 동작.
- 기준 브랜치 / SHA: semicolon213/design-and-r0 @ 957dede
- 선행 작업: R1 APPROVED (완료)
- 허용 파일: `src/fs/**`(fs.hpp 공개 선언 제외, `fs_testing.hpp` 입구 추가 허용), `tests/fs/**`, `tests/integration/test_fs_*.cpp`, `src/ui/ui.cpp`(목록 정렬 비교 부분만), `tests/ui/interaction.py`(정렬 확인 묶음 추가만)
- 변경 금지: 루트 CMake·Makefile·scripts, `tests/support/**`, 다른 모듈, docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §3, ADR-0005, ENGINEERING 오류 §4(원본 보존)·보안 §1, docs/qa/r1-qa-report.md N1~N3
- 수용 조건 (Given/When/Then):
  - N1: Given 대상 디렉터리 d(파일 2개)와 같은 이름 원본 디렉터리, 복사 두 번째 항목에서 쓰기 실패를 주입(`fs_testing.hpp`), When copy(OVERWRITE, CONFIRMED), Then FAILED이고 대상 d의 내용·모드가 복사 전과 같으며 `.filescope-*` 잔여 없음. 실패 주입 없이는 d가 원본 내용으로 바뀌고 백업 잔여 없음. 큰 파일 복사 중 cancel(E06)도 d 복원.
  - N2: Given 원본 a/{x, sub/y}, EXDEV 폴백 경로(다른 장치 tmpfs가 없으면 `fs_testing.hpp`의 EXDEV 강제 입구), 복사 완료 직후·원본 삭제 전에 a/sub/z를 만드는 훅, When move, Then 대상에 x, y가 있고 원본의 x, y는 지워지며 a/sub/z와 그 부모는 남고 항목 결과에 CONFLICT, 상태 FAILED. 훅이 없으면 원본 전체 삭제(기존 테스트 유지).
  - N3: Given 이름 file-1, file-2, file-10, File-3과 폴더 b, A, When 목록 표시(LC_ALL=C.UTF-8), Then A, b, file-1, file-2, File-3, file-10 순서. 비 UTF-8 이름이 섞여도 크래시·GTK critical 없음.
  - 기존 fs 테스트와 ui-interaction 묶음 전부 통과.
- 필수 테스트 / 게이트: G1~G7, ui-interaction, `make verify`
- 예상 위험 / 차단 조건: staging 디렉터리는 대상과 같은 파일 시스템이어야 rename된다. collate key는 로캘을 따르므로 기대값은 C.UTF-8 기준으로 정한다. 실제 EXDEV 재현이 안 되면 강제 입구 결과와 함께 NOT_RUN 사유를 기록한다.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R2-T01 R2 빌드 기반

- Task ID / 요구사항 ID: R2-T01 / R2 모듈 빌드·의존 검사 (ARCHITECTURE §1·§3, ADR-0009)
- 상태: READY
- 목표: 루트 CMake에 `pkg_check_modules(SQLITE3 REQUIRED IMPORTED_TARGET sqlite3)`, `pkg_check_modules(AYATANA REQUIRED IMPORTED_TARGET ayatana-appindicator3-0.1)`(SYSTEM include)를 더하고, src·tests 모듈 목록을 `core job fs mon nav dash diff his search trash ui`로 늘린다(디렉터리가 있을 때만 add_subdirectory 유지). check-architecture.sh에 ARCHITECTURE §1 R2 행(diff, his, search, trash의 금지 include)과 "`libayatana-appindicator/`는 src/ui만" 규칙을 더한다. `tests/integration/CMakeLists.txt`는 `test_his_*`가 `filescope_mon`도 링크하게 한다(his 통합 테스트가 실제 Watcher를 씀).
- 제외 범위: 모듈 구현, 각 모듈 CMakeLists.txt(모듈 작업 소유), ui 링크(`src/ui/CMakeLists.txt`는 R2-T09~T11).
- 기준 브랜치 / SHA: semicolon213/design-and-r0 @ 957dede
- 선행 작업: R1 APPROVED (완료). 패키지 설치 확인됨(libsqlite3-dev 3.45.1, libayatana-appindicator3-dev 0.5.93)
- 허용 파일: `CMakeLists.txt`(루트), `scripts/check-architecture.sh`, `tests/test_architecture.cpp`, `tests/integration/CMakeLists.txt`, `Makefile`(필요할 때만, 대상 이름·의미 유지)
- 변경 금지: `src/**`, 모듈 테스트, `tests/support/**`, docs, harness, 디자인 파일
- 참조 계약: ARCHITECTURE §1~§4, ENGINEERING 빌드·의존성, ADR-0004, ADR-0009
- 수용 조건 (Given/When/Then):
  - Given 현재 트리, When `make build test architecture`, Then 0이고 기존 테스트 전부 통과(새 모듈 디렉터리가 없어도 됨).
  - Given 임시 사본에서 src/diff가 `gtkmm.h`, src/search가 `his/his.hpp`, src/trash가 `mon/mon.hpp`, src/fs가 `sqlite3.h`, src/his가 `libayatana-appindicator/app-indicator.h`를 include, When check-architecture.sh, Then 각각 비0(test_architecture.cpp 사례로 추가). src/his의 `sqlite3.h`, src/ui의 ayatana include는 통과.
  - pkg-config에 sqlite3나 ayatana가 없으면 configure가 패키지 이름을 담은 메시지로 실패한다(확인 방법은 인수인계에 적음, 실제 제거는 하지 않음).
- 필수 테스트 / 게이트: G1, G2, G4, G5, `make verify`
- 예상 위험 / 차단 조건: ayatana 헤더가 `-Wpedantic` 경고를 내면 SYSTEM include로 막는다. Ubuntu 22.04의 pkg-config 이름이 다를 수 있다(24.04만 확인).
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R2-T02 fs R2 보조 API

- Task ID / 요구사항 ID: R2-T02 / HIS-011·HIS-012·TRASH-005·TRASH-006의 파일 쓰기 기반 (DESIGN 인터페이스 §3 "R2 추가")
- 상태: VERIFY (e81de30 병합, R2 묶음 QA 대기)
- 목표: `fs::install_file`, `fs::remove_tree`를 계약대로 더한다. remove_tree는 기존 영구 삭제 코드를 쓴다.
- 제외 범위: 기존 함수 동작 변경, his·trash 구현.
- 기준 브랜치 / SHA: R2-T00 통합 커밋
- 선행 작업: R2-T00
- 허용 파일: `src/fs/**`, `tests/fs/**`, `tests/integration/test_fs_*.cpp`
- 변경 금지: 루트 빌드 파일·scripts, `tests/support/**`, 다른 모듈, docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §3(R2 추가 포함), ADR-0005, ENGINEERING 보안 §1·§2·§4, 오류 §4
- 수용 조건 (Given/When/Then):
  - Given target(내용 A, 모드 0640)과 source(내용 B)와 읽어 둔 target stamp, When install_file(expected=stamp), Then target 내용 B, 모드 0640, inode 바뀜(rename 교체), `.filescope-*` 잔여 없음, 반환 stamp가 lstat과 같음. mode=0600이면 0600.
  - Given 읽은 뒤 외부에서 target 수정, Then CONFLICT, target 불변. expected가 있는데 target 없음 → NOT_FOUND.
  - Given expected 없음, Then target이 없으면 생성, 있으면 EXISTS(내용 불변), 부모 없음 → NOT_FOUND.
  - source가 디렉터리·FIFO·심볼릭 링크 → NOT_SUPPORTED. target이 "/usr/x" → PROTECTED_PATH, 쓰기 시도 없음. 이미 취소된 cancellable → CANCELLED, 임시 파일 없음. 쓰기 실패 주입 → 오류, target 불변, 임시 파일 없음.
  - remove_tree: NONE → NOT_CONFIRMED, 트리 유지. CONFIRMED → 하위·링크까지 삭제, 링크 대상은 남음. 하위 하나가 권한 000 디렉터리 안이면 PERMISSION_DENIED를 돌려주고 나머지는 삭제(root면 skip). "/"·HOME → PROTECTED_PATH.
- 필수 테스트 / 게이트: G1~G6
- 예상 위험 / 차단 조건: install_file은 worker·his 스레드에서 불리므로 전역 상태를 쓰지 않는다.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R2-T03 diff

- Task ID / 요구사항 ID: R2-T03 / HIS-007, HIS-008(텍스트 줄 Diff, md 포함), HIS-009(이미지 비교 데이터)
- 상태: VERIFY (35111c2 병합, R2 묶음 QA 대기)
- 목표: `src/diff`를 DESIGN 인터페이스 §9대로 구현한다(classify, Myers 줄 Diff, 격자 이미지 비교). GTK·파일 I/O·스레드 없음.
- 제외 범위: docx·odt 내부 비교(R3), 단어 단위 Diff, 이미지 디코드(ui), 화면.
- 기준 브랜치 / SHA: R2-T01 통합 커밋
- 선행 작업: R2-T01
- 허용 파일: `src/diff/**`, `tests/diff/**`(골든 파일 `tests/diff/golden/**` 포함)
- 변경 금지: 루트 빌드 파일·scripts, `tests/support/**`, 다른 모듈, docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §9, 메모리 §4(R2 상한), TESTING §8(골든 테스트)
- 수용 조건 (Given/When/Then):
  - classify: PNG·JPEG·GIF·WebP·BMP 시그니처 → IMAGE, "hello\n"·md 문서·빈 입력 → TEXT, NUL 포함·잘못된 UTF-8 → BINARY, zip(`PK\x03\x04`, docx) → BINARY.
  - 골든: TESTING §8 사례마다 diff_lines 결과를 unified 형식으로 찍은 것이 사람이 쓴 expected와 같다.
  - 성질: 무작위 작은 입력 500쌍에서 결과를 before에 적용하면 after, added+deleted가 LCS 기반 최소값과 같다.
  - 끝 줄바꿈 없음 플래그, CRLF의 '\r' 보존, 줄 번호(old/new) 정확.
  - context 3: 사이가 6줄 이하인 변경 둘은 덩어리 1개, 7줄 이상이면 2개.
  - 한쪽 50001줄 → TOO_LARGE. 서로 다른 1만 줄 두 개(D > 5000) → too_complex, added/deleted는 각 쪽 전체 줄 수, 소요 시간 기록(1초 목표).
  - compare_images: 64×64 같음 → 영역 0. (20,20) 픽셀 한 채널 +30 → 영역 {16,16,16,16} 하나, +24 이하 → 0. 이웃한 두 칸 → 영역 1개. 떨어진 칸 10개, max_regions 8 → regions 8개(넓은 순), region_count 10. 64×64 → 64×80 → same_size=false, 아래 16줄 영역 포함. pixels null·stride 부족 → FAILED.
- 필수 테스트 / 게이트: G1, G2, G4, G5
- 예상 위험 / 차단 조건: Myers 구현의 메모리(편집 거리 한도로 제한). 골든 expected를 구현 출력으로 만들지 않는다(QA 확인 항목).
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R2-T04 his 저장소

- Task ID / 요구사항 ID: R2-T04 / HIS-001(SQLite 이력), NFR-014(강제 종료 후 integrity_check), HIS-005·HIS-007·HIS-012의 저장·조회 기반
- 상태: VERIFY (a0a85b1 병합, R2 묶음 QA 대기)
- 목표: `his::History`의 저장 부분을 DESIGN 인터페이스 §8과 DB 스키마 §1~§7대로 구현한다: open(데이터 디렉터리·권한·PRAGMA·migration·손상 처리), his 스레드·명령 큐·Dispatcher, record_events(events·sessions·gaps 기록), 블롭 저장소와 캡처 루틴(DB §5, 테스트 입구로 호출), 보관 한도 정리, 복구·orphan 정리, load_history_async·list_deleted_async·read_content_async, 삭제 표시, shutdown, `his_testing.hpp`.
- 제외 범위: 이벤트별 캡처 예약·지연·기준 스냅샷·제외 경로 판단·note_pause·restore·recover(R2-T05), 화면.
- 기준 브랜치 / SHA: R2-T01 통합 커밋
- 선행 작업: R2-T01, ADR-0009 승인
- 허용 파일: `src/his/**`, `tests/his/**`, `tests/integration/test_his_*.cpp`
- 변경 금지: 루트 빌드 파일·scripts, `tests/support/**`, 다른 모듈, docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §0·§1·§8, 이벤트 §10, 스레드 §1~§5(R2), 상태 §3, 메모리 §4, DB 스키마 전체, ENGINEERING 보안 §6, ADR-0008, ADR-0009
- 수용 조건 (Given/When/Then):
  - 열기: Given 없는 data_dir, Then 0700 디렉터리, history.db 0600, user_version 1, DB §3의 테이블·인덱스 존재. 0755로 미리 만든 디렉터리 → 0700으로 고침. user_version 99 DB → NOT_SUPPORTED, 파일 바이트 불변. 무작위 바이트 DB → `history.db.corrupt-*`로 옮기고 새 DB, signal_state(READY, Error) 1회.
  - HIS-001: Given CREATE·MODIFY·RENAME·OVERFLOW·RESYNC_DONE 이벤트 배치(`core::make_event`, 비 UTF-8 경로 포함), When record_events 후 flush, Then events 행의 필드가 같고(path 바이트 그대로, size_delta 미상은 NULL) gaps OVERFLOW 행이 열렸다 닫힘. data_dir 아래 경로 이벤트는 행 없음. 닫고 다시 열어도 행이 남음.
  - 캡처: Given 파일 A "1", 테스트 입구로 두 번 캡처 → 버전 1개. A를 "2"로 → 버전 2개(number 1, 2), 블롭 2개. 같은 내용 파일 B 캡처 → 블롭 수 그대로, ref_count 2. read_content가 바이트 그대로. 복사 중 파일을 바꾸는 테스트 훅 → 한 번 재시도 후 버전 없음, tmp/ 비어 있음. 8MiB 초과 → 버전 없음.
  - 한도 (DB §6): max_versions_per_file=3에서 다른 내용 5번 → 버전 number 3, 4, 5만, 참조 끊긴 블롭 파일 삭제. max_store_bytes를 작게 → 오래된 것부터 지우고 경로별 최신은 남음, 최신만으로 넘으면 DEGRADED(NO_SPACE). max_event_rows 초과 → 오래된 행부터 삭제.
  - 삭제 표시: 버전 있는 경로의 DELETE → load_history의 deleted_at_us 값, list_deleted_async(부모)에 포함, 이후 CLOSE_WRITE → 해제. 디렉터리 DELETE → 그 아래 전부 표시. "/a/b" 삭제가 "/a/bc"에 번지지 않음.
  - 복구 (NFR-014, TESTING §8): 자식 프로세스 SIGKILL 20회와 두 장애 지점 `_exit` 뒤 다시 열기 → integrity_check ok, 행 있으면 파일 있음, orphan·tmp 잔여 없음, ref_count 일치, 이전 세션 ended_at_us 채움과 gaps NOT_RUNNING.
  - orphan·busy·권한: TESTING §8 항목 그대로.
  - 수명 (E10): 1000개 배치 연속 기록과 조회를 섞다가 shutdown → 반환 후 슬롯·신호 없음, ASan·TSan 오류 없음. 미기록 이벤트 상한 초과 → 배치 버림과 gaps HIS_BACKLOG.
  - G8: TESTING §8 부하 수치 기록(측정 전 PASS 금지).
- 필수 테스트 / 게이트: G1~G6, G8
- 예상 위험 / 차단 조건: TSan 빌드에서 fork 뒤 자식이 스레드를 만들면 문제가 될 수 있다. 강제 종료 테스트는 자식에서 테스트 helper 실행 파일을 exec하는 방식을 우선한다. SQLite는 비계측 라이브러리라 TSan 억제가 필요하면 근거와 함께 보고(프로젝트 코드 억제 금지).
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R2-T05 his 자동 버전·복원

- Task ID / 요구사항 ID: R2-T05 / HIS-005(자동 버전), HIS-011(버전 복원), HIS-012(삭제 복구), E09(스냅샷 없는 삭제)
- 상태: VERIFY (74fcebe 병합, R2 묶음 QA 대기)
- 목표: 이벤트 §10 표의 처리(캡처 예약과 300ms 합치기, synthetic CREATE, 이동 계열), scan_root 기준 스냅샷(한도, 조회와 번갈아 처리), note_pause, `is_excluded`(DB §8), restore_async(PRE_RESTORE 캡처 → `fs::install_file`), recover_async, signal_version_added.
- 제외 범위: 이름 추적(HIS-015), 다른 위치 복원, 디렉터리 스냅샷·복원(HIS-013/014), 화면.
- 기준 브랜치 / SHA: R2-T04 통합 커밋(R2-T02 포함)
- 선행 작업: R2-T02, R2-T04
- 허용 파일: `src/his/**`, `tests/his/**`, `tests/integration/test_his_*.cpp`
- 변경 금지: 루트 빌드 파일·scripts, `tests/support/**`, 다른 모듈, docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §3(R2 추가)·§8, 이벤트 §10, DB 스키마 §5~§8, ADR-0009
- 수용 조건 (Given/When/Then): 통합 테스트는 실제 `mon::Watcher`와 History를 메인 루프에서 ui와 같은 순서로 잇는다(이벤트 §10 표).
  - HIS-005: Given 감시 루트와 scan_root 완료, notes.md("a\n")의 BASELINE v1, When 외부에서 "b\n"으로 덮어씀, Then 2초 안에 AUTO v2와 signal_version_added 1회. 300ms 안에 10번 쓰기 → 버전 1개(마지막 내용). 같은 내용 다시 쓰기 → 새 버전 없음.
  - 편집기 저장: 임시 파일에 쓰고 rename으로 notes.md 교체 → notes.md에 AUTO 버전, 임시 이름(`.goutputstream-x`)에는 버전 없음.
  - 제외: `.git/config`, `.ssh/id_rsa`, `node_modules/x.js`, `a.swp`, data_dir 안 파일 쓰기 → 버전 없음. is_excluded 단위 표(DB §8 규칙마다 해당·비해당 사례, `/a/.gitignore`와 `/a/keys.txt`는 제외 아님).
  - 기준 스냅샷: 파일 5개(하나 2MiB) 루트 → BASELINE 4개. History를 닫고 파일 하나를 바꾼 뒤 다시 열어 scan_root → 바뀐 파일만 새 BASELINE, gaps NOT_RUNNING 닫힘, 바뀌지 않은 파일은 새 버전 없음. baseline_max_files=3 → 3개에서 멈춤. 2만 파일 순회 중 load_history_async가 1초 안에 답함.
  - 일시 정지: note_pause(true) → 파일 변경(이벤트 없음) → note_pause(false), scan_root → 바뀐 파일 새 버전, gaps PAUSE 행, gap_after_latest 처리.
  - HIS-011: Given v1 "a", v2 "b"(현재), When restore_async(v1, NONE) → NOT_CONFIRMED, 파일 불변. CONFIRMED → 파일 "a", 모드는 v1에 저장된 mode, 현재 내용 "b"가 최신 v2와 같으므로 새 PRE_RESTORE 없이 v2 유지(DB §5.3 중복 생략), 이어 mon 이벤트로 AUTO 버전("a"). 현재 파일이 최신과 다르면(외부 수정 "c", 캡처 전) PRE_RESTORE("c") 생성 뒤 복원. 현재 파일이 8MiB 초과 → TOO_LARGE, 파일 불변. 파일 없음 → NOT_FOUND.
  - HIS-012: Given 버전 있는 파일을 외부 rm, Then deleted_at_us 기록, recover_async → 원래 경로에 내용 복원, 삭제 표시 해제. 같은 이름이 이미 있으면 EXISTS, 내용 불변. 부모 디렉터리가 사라졌으면 NOT_FOUND.
  - E09: 버전 없던 파일(제외 경로나 8MiB 초과) 삭제 → load_history의 versions가 비어 있음(ui가 복구 불가 표시).
  - 종료: 캡처 대기·기준 스냅샷 중 shutdown → 반환 후 신호 없음, tmp/ 비어 있음.
- 필수 테스트 / 게이트: G1~G6, G8(기준 스냅샷 2만 파일 소요 시간, 캡처 처리량 기록)
- 예상 위험 / 차단 조건: inotify 이벤트 타이밍(조건 대기 2초). 편집기마다 저장 방식이 달라 실제 gedit·vim·VS Code 저장은 수동 검증으로 확인한다.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R2-T06 mon 일시 정지

- Task ID / 요구사항 ID: R2-T06 / MON-022 (U-2 결정)
- 상태: VERIFY (82a7c77 병합, R2 묶음 QA 대기)
- 목표: `Watcher::pause/resume/paused`와 WatchState::PAUSED를 DESIGN 인터페이스 §4 "R2 추가", 상태 §1(R2 전이)대로 구현한다.
- 제외 범위: 루트별 일시 정지, 일시 정지 중 이벤트 보관, 화면(R2-T10).
- 기준 브랜치 / SHA: R2 계약 승인 커밋
- 선행 작업: R2 계약 승인
- 허용 파일: `src/mon/**`, `tests/mon/**`, `tests/integration/test_mon_*.cpp`
- 변경 금지: 루트 빌드 파일·scripts, `tests/support/**`, core(Event 필드), 다른 모듈, docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §4(R2 추가 포함), 이벤트 §5·§6·§8, 상태 §1, 스레드 §2, ADR-0003, ADR-0006
- 수용 조건 (Given/When/Then):
  - Given ACTIVE 루트, When pause, Then signal_state(PAUSED) 1회, 이후 파일 생성·수정·삭제에 signal_events 없음. When resume, Then signal_state(ACTIVE)의 total_bytes가 lstat으로 계산한 실제 합과 같고, 이후 이벤트가 오며 root_total 불변식이 성립.
  - 일시 정지 중 `mkdir -p a/b` 후 b 안 파일 생성 → 재개 뒤 그 파일 수정 이벤트 수신(동적 감시 유지).
  - 일시 정지 중 루트 삭제 → STOPPED(ROOT_DELETED) 전달. inject_overflow → 이벤트 없음, 재개 후 ACTIVE와 맞는 총용량.
  - 일시 정지 중 add_root → 등록 후 PAUSED. pause·resume을 두 번씩 → 알림은 한 번씩.
  - 일시 정지 중 Watcher 소멸 → 신호 없음, ASan·TSan 오류 없음(E10).
  - R1 mon 테스트·통합·stress 전부 통과.
- 필수 테스트 / 게이트: G1~G6, G8(기존 stress 재실행)
- 예상 위험 / 차단 조건: WatchState 값 추가로 다른 모듈의 분기가 바뀌지 않는지 확인(현재 ui는 if 사슬이라 컴파일은 된다). 화면 반영은 R2-T10.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R2-T07 trash

- Task ID / 요구사항 ID: R2-T07 / TRASH-001, TRASH-002, TRASH-003, TRASH-005, TRASH-006
- 상태: VERIFY (264d259 병합, R2 묶음 QA 대기)
- 목표: `src/trash`를 DESIGN 인터페이스 §11대로 구현한다(홈 휴지통 목록, 원위치 복원, 선택 삭제, 비우기).
- 제외 범위: 다른 마운트 휴지통(E-13), 지정 위치 복원·복원 충돌 처리·자동 정리(TRASH-004/011/009, R3), 화면.
- 기준 브랜치 / SHA: R2-T02 통합 커밋
- 선행 작업: R2-T01, R2-T02
- 허용 파일: `src/trash/**`, `tests/trash/**`, `tests/integration/test_trash_*.cpp`
- 변경 금지: 루트 빌드 파일·scripts, `tests/support/**`, 다른 모듈, docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §2·§3·§11, SRS 휴지통 공통 계약, ENGINEERING 보안 §2·§4, freedesktop Trash 규격
- 수용 조건 (Given/When/Then): HOME·XDG_DATA_HOME은 임시 경로.
  - TRASH-001/002: Given `fs::trash`로 a.txt, 디렉터리 d(파일 2개), 비 UTF-8 이름 파일을 버림, When list_async, Then Item 3개, original_path 정확(바이트 보존, Path= 이스케이프 해제), deleted_at_us가 버린 시각 ±2초, type·size 정확. .trashinfo 없는 files/ 항목 → info_missing. files/ 없는 info → 목록에 없음. 휴지통 디렉터리 없음 → 빈 목록.
  - TRASH-003: restore → 원래 위치에 같은 내용·모드로 생기고 files/·info/에서 사라짐. 원래 경로에 같은 이름 있음 → 항목 EXISTS, 양쪽 불변. 부모 없음 → NOT_FOUND. 3개 중 1개 실패 → FAILED(PARTIAL), 나머지 복원. Path=/usr/bin/x인 info → PROTECTED_PATH, 쓰기 시도 없음.
  - TRASH-006: delete_items(NONE) → NOT_CONFIRMED(제출 안 됨), 불변. CONFIRMED → 고른 항목의 files/·info/만 사라짐.
  - TRASH-005: empty(NONE) → 거부. CONFIRMED → files/·info/ 비고 디렉터리는 남음.
  - id "../x", "a/b", "" → 제출 전 INVALID_PATH.
  - 취소: 큰 트리 empty 중 cancel → CANCELLED, 남은 항목은 files/·info 짝 유지.
- 필수 테스트 / 게이트: G1~G6
- 예상 위험 / 차단 조건: DeletionDate는 시간대 없는 로컬 시각이다(테스트 TZ 고정). GLib `g_file_trash`가 실제로 쓰는 위치가 XDG_DATA_HOME/Trash인지 테스트 환경에서 확인.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R2-T08 search

- Task ID / 요구사항 ID: R2-T08 / SRC-001, SRC-003, SRC-004
- 상태: VERIFY (51cac30 병합, R2 묶음 QA 대기)
- 목표: `src/search` `search::Searcher`를 DESIGN 인터페이스 §10대로 구현한다(색인 없는 재귀 순회, 이름 부분 일치, 확장자 거르기, 취소, 접근 불가 기록, 10Hz 묶음 전달).
- 제외 범위: 내용·정규식·glob·크기·날짜 조건과 색인(SRC-005~015, R3), 화면.
- 기준 브랜치 / SHA: R2-T01 통합 커밋
- 선행 작업: R2-T01
- 허용 파일: `src/search/**`, `tests/search/**`, `tests/integration/test_search_*.cpp`
- 변경 금지: 루트 빌드 파일·scripts, `tests/support/**`, 다른 모듈, docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §0·§1·§10, 스레드 §1~§4(R2), SRS 검색 공통 계약, ENGINEERING 보안 §1
- 수용 조건 (Given/When/Then):
  - SRC-001: Given a/Notes.md, a/b/notes.txt, a/b/c/other.md, a/.hidden/notes.md, 비 UTF-8 이름 파일, When text "notes"(recursive), Then Notes.md, notes.txt만(대소문자 무시). show_hidden이면 .hidden/notes.md 포함. 비 UTF-8 이름도 크래시 없이 비교.
  - SRC-003: recursive=false → a 바로 아래 항목만.
  - SRC-004: extensions {"MD"}, text "" → Notes.md, other.md. "x.md.bak"은 제외.
  - 접근 불가: 하위 디렉터리 000 → Summary.denied에 포함, 나머지 결과 정상(root면 skip). 디렉터리 링크는 따라가지 않고 링크 루프에서 끝남.
  - max_results=10, 파일 100개 → hits 10, truncated.
  - 취소: 1만 파일 검색 중 cancel → signal_done(CANCELLED) 1회, 그 뒤 그 id의 hits 없음. 진행 중 start → 이전 검색 CANCELLED가 먼저, 새 결과는 새 id로만.
  - 전달: 1만 파일에서 signal_hits 묶음 ≤ 500개, 초당 10회 이하.
  - 수명: 검색 중 소멸 → 신호 없음, TSan 오류 없음. 1만 파일 재귀 검색 소요 시간 기록(NFR-007은 색인 검색 목표라 판정하지 않음).
- 필수 테스트 / 게이트: G1~G6
- 예상 위험 / 차단 조건: casefold는 로캘 영향이 적지만 테스트는 LC_ALL=C.UTF-8. /proc 같은 가상 파일 시스템은 마운트 경계 규칙으로 들어가지 않는다.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R2-T09 ui 변경 내용 패널

- Task ID / 요구사항 ID: R2-T09 / HIS-007, HIS-008, HIS-009, HIS-011, HIS-012의 화면, UI-012(패널 접기), 이벤트 §10 연결(mon → his)
- 상태: VERIFY (38c4cad 병합, R2 묶음 QA 대기)
- 목표: MainWindow가 `his::History`를 열고(실패해도 창은 뜸) 이벤트 §10대로 mon과 잇는다. 변경 내용 패널(머리, 요약 줄, 텍스트 줄 Diff, 이미지 나란히/겹쳐 밀기, 바이너리, 새 파일, 폴더, 삭제됨, 되돌리기 확인), "전체 이력" 버전 목록과 버전 선택 비교, 머리줄 패널 토글을 DESIGN 인터페이스 §7 "R2 추가"대로 만든다. `src/ui/CMakeLists.txt`에 diff·his 링크.
- 시각 기준: 루트 DESIGN.md "Change-Detail Panel", "GTK3 구현 메모"(위젯 대응, §2 변경 내용 패널), docs/design/prototype/main-window.html 패널. 시안의 복합 문서(md·docx 블록) 표시는 R2에 없다: md는 줄 Diff, docx·odt는 바이너리 표시. 시안 없는 화면(전체 이력 목록, 이력 끔 표시)은 U-10.
- 제외 범위: 트레이·요약 창·일시 정지(R2-T10), 검색·휴지통 화면(R2-T11), 단어 단위 문서 Diff(R3).
- 기준 브랜치 / SHA: R2-T05 통합 커밋(R2-T00, R2-T03 포함)
- 선행 작업: R2-T00, R2-T03, R2-T05
- 허용 파일: `src/ui/**`, `src/main.cpp`, `tests/ui/**`, `scripts/e2e-*.sh`
- 변경 금지: 루트 빌드 파일·check-architecture.sh, 다른 모듈, `src/app_info.*`, docs, harness, `PRODUCT.md`, 루트 `DESIGN.md`, `.impeccable/**`, `docs/design/prototype/**`
- 참조 계약: DESIGN 인터페이스 §7(R2 추가)·§8·§9, 이벤트 §10, 스레드 §1·§4, 상태 §3, ENGINEERING 접근성·보안 §4, 루트 DESIGN.md Components·States·GTK3 구현 메모
- 수용 조건 (Given/When/Then): Xvfb, HOME·XDG 임시 경로, 테스트 fixture 안에서만.
  - 연결·HIS-008: Given 감시 루트 안 notes.md 선택, When 외부에서 한 줄 추가·두 줄 삭제, Then 2초 안에 패널 요약 `+1 줄 추가`, `−2 줄 삭제`, 통합 줄 Diff(이전·현재 줄 번호, + / − 기호가 글자로), 메타 줄 `vN → vN+1`. md 파일도 줄 Diff.
  - HIS-009: PNG 두 버전 → 크기·용량·바뀐 영역 수 요약, 나란히 / 겹쳐 밀기 전환(키보드 가능), 겹쳐 밀기 `Gtk::Scale`이 ←/→로 움직임, 점선 상자 수 = region 수(accessible description 또는 캡처로 확인). 바이너리 → "바이너리 변경", 크기 증감, SHA-256.
  - HIS-007: "전체 이력"에서 이전 버전을 고르면 그 버전과 현재(최신) 버전을 비교해 보인다.
  - 새 파일(버전 1개) → 전체를 추가 줄로. 버전 없음 → 보관 없음 문구, gap_after_latest면 그 이유.
  - HIS-011: 되돌리기 → 인라인 확인(포커스는 취소, Esc로 닫음) → 확정 → 파일 내용이 그 버전, 토스트, 패널이 새 버전 반영. 취소 → 불변.
  - HIS-012: 외부 rm → 이벤트 로그 DELETE 행(또는 폴더 패널의 삭제 행) 선택 → 삭제 상태와 "vN 복원" → 누르면 파일 복원, 목록에 나타남. 같은 이름이 이미 생겼으면 오류 표시, 덮어쓰지 않음. 버전 없던 파일은 "복구할 버전이 없음"(E09).
  - UI-012: 머리줄 토글(키보드 가능)로 패널 숨김·보임, 재시작 후 유지.
  - 이력 끔: data_dir 권한 000 → 앱은 뜨고 이력 끔 표시, 패널은 이력 없음 문구, R1 기능 정상.
  - 응답성: 5만 줄 텍스트 두 버전 비교 중 목록 키 입력이 응답(NFR-015). 선택을 빠르게 바꾸면 마지막 파일 결과만 보임.
  - 접근성: 패널 버튼 accessible name, Diff 추가·삭제를 색 외 기호로 구분, 모션 감소 존중.
  - 종료 (E10): 패널 계산 중·캡처 중 창 닫기 → 스레드 §4 순서, ASan 누수 없음.
  - R1 ui-interaction 묶음 전부 통과, `--smoke` 유지.
- 필수 테스트 / 게이트: G1~G7, ui-interaction, `make verify` (+ 실제 Ubuntu 수동 검증 기록: 캡처, 키보드, 빈·로딩·오류 상태)
- 예상 위험 / 차단 조건: ui.cpp가 커서 패널을 별도 파일(src/ui 안)로 나누는 편이 낫다(구성은 작업이 정함). Pixbuf 디코드 메모리(8MiB 블롭 상한). `Gtk::TextView` 5만 줄 성능.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R2-T10 ui 트레이·요약 창·일시 정지

- Task ID / 요구사항 ID: R2-T10 / MON-022 화면, 트레이 아이콘·네이티브 메뉴·요약 창(PRODUCT.md, U-1·U-2 결정), 창 닫아도 감시 유지
- 상태: VERIFY (cde40b1 병합, R2 묶음 QA 대기)
- 목표: DESIGN 인터페이스 §7 "R2 추가"의 트레이(libayatana-appindicator3, `gobj()`로 C API), 메뉴 항목 목록을 만드는 순수 함수, 요약 창, 일시 정지 연결(Watcher + History), 창 닫기 동작(트레이 연결 시 숨김), `src/ui/CMakeLists.txt`에 ayatana 링크.
- 시각 기준: 루트 DESIGN.md "Tray Icon", "Tray Menu", "Summary Window", "GTK3 구현 메모" §3, docs/design/prototype/tray.html. 메뉴는 스타일하지 않는다(Yaru 테마).
- 제외 범위: 감시 폴더 변경 화면 신설(메뉴 "감시 폴더 변경…"은 메인 창을 보이는 것까지, 그 밖은 U-10), 시작 시 자동 실행, 루트별 일시 정지.
- 기준 브랜치 / SHA: R2-T09 통합 커밋(R2-T06 포함)
- 선행 작업: R2-T06, R2-T09
- 허용 파일: `src/ui/**`, `src/main.cpp`, `tests/ui/**`, `scripts/e2e-*.sh`, `scripts/lsan.supp`·`tests/tsan.supp`(ayatana·dbusmenu 시스템 라이브러리 항목만, 이유 주석, Coordinator 승인)
- 변경 금지: 루트 빌드 파일·check-architecture.sh, 다른 모듈, `src/app_info.*`, docs, harness, `PRODUCT.md`, 루트 `DESIGN.md`, `.impeccable/**`, `docs/design/prototype/**`
- 참조 계약: DESIGN 인터페이스 §4(R2 추가)·§7(R2 추가), 이벤트 §10, 스레드 §4(트레이), 상태 §1(PAUSED), TESTING §8(트레이 테스트 한계), ENGINEERING 접근성
- 수용 조건 (Given/When/Then):
  - 메뉴 모델(단위 테스트, `tests/ui/`): 감시 중(경로 3개) / 일시 정지 / 넘침 후 재검사 / 변경 없음 상태마다 항목 목록이 루트 DESIGN.md "Tray Menu" 순서·문구와 같고, 정보 줄은 비활성, 최근 변경 3건 최신순, 일시 정지면 "감시 재개".
  - 아이콘: 감시 중 / 일시 정지 / 넘침·오류마다 아이콘과 설명("FileScope: 감시 중" 등). 넘침 아이콘은 요약 창을 열면 감시 중으로 돌아감.
  - 요약 창: "요약 열기" → 제목 "FileScope 요약", 상태 줄, 최근 1분 N건(`events_last_minute`와 같음), 감시 경로와 범위 문구, 세션 집계(`counts()`와 같음, 0건 dim), 최근 변경 최대 5행, 빈 상태 문구. 외부 변경이 2초 안에 행으로. 행 선택 → 메인 창이 보이고 그 파일 선택, 패널 열림. Esc로 닫힘.
  - 일시 정지: 요약 창 버튼·메뉴로 pause → 외부 변경이 목록·로그·요약에 나타나지 않고 최근 1분 0, 일시 정지 표시(정지 아이콘, 흐림, 조용한 띠). 재개 → 이후 변경이 다시 나타나고 일시 정지 중 바뀐 파일은 패널에 새 버전으로 보임.
  - 창 닫기: 트레이 연결 없음(Xvfb 기본) → R1처럼 종료. 연결 있음(테스트용 StatusNotifierWatcher, TESTING §8) → 창 숨김, 그동안 외부 변경이 이력에 쌓임, "메인 창 열기"로 다시 보이면 숨긴 동안 변경이 목록·로그에 있음, "FileScope 종료" → 종료 순서. 연결 재현이 안 되면 NOT_RUN 사유와 수동 검증 항목으로 넘김.
  - 접근성: 요약 창 버튼 모두 키보드, accessible name, 상태를 색 외 모양·문구로 구분.
  - 종료 (E10): 요약 창이 열린 채, 일시 정지 중 종료 → 누수·경쟁 없음.
  - R1·R2-T09 ui-interaction 묶음 전부 통과.
- 필수 테스트 / 게이트: G1~G7, ui-interaction, `make verify` (+ 실제 Ubuntu 수동 검증: 아이콘 모양, Yaru 메뉴, Wayland·X11 요약 창 위치, 창 닫은 뒤 감시 유지)
- 예상 위험 / 차단 조건: 확장 없는 GNOME에서는 트레이가 없다(창 닫기 = 종료가 맞음). libayatana가 표시줄 없을 때 GtkStatusIcon 폴백 경고를 내면 `G_DEBUG=fatal-criticals`에 걸릴 수 있다(critical인지 확인 후 보고). ayatana·dbusmenu 내부 TSan·LSan 보고는 시스템 라이브러리 항목만 억제.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R2-T11 ui 검색·휴지통·미리보기

- Task ID / 요구사항 ID: R2-T11 / SRC-001, SRC-003, SRC-004, TRASH-001, TRASH-002, TRASH-003, TRASH-005, TRASH-006의 화면, PRE-001(텍스트 미리보기), PRE-003(텍스트 편집)
- 상태: VERIFY (c08cce1 병합, R2 묶음 QA 대기)
- 목표: DESIGN 인터페이스 §7 "R2 추가"의 검색 화면, 휴지통 화면, 텍스트 미리보기·편집 보강(UTF-8 검사, 읽기 전용 모드, 저장 충돌 선택)을 만든다. PRE-003은 R1 FS-005 편집기를 그대로 쓰고 새 편집기를 만들지 않는다. `src/ui/CMakeLists.txt`에 search·trash 링크.
- 시각 기준: 머리줄 검색 칸과 사이드바 "휴지통"은 docs/design/prototype/main-window.html. 검색 결과·휴지통 목록·미리보기·저장 충돌 화면은 docs/design/prototype/r2-screens.html과 루트 DESIGN.md "R2 화면"(U-10 시안 확정).
- 제외 범위: 내용·정규식 검색, 휴지통 검색·자동 정리, 코드 강조·이미지·PDF 미리보기(R3).
- 기준 브랜치 / SHA: R2-T10 통합 커밋(R2-T07, R2-T08 포함)
- 선행 작업: R2-T07, R2-T08, R2-T10, U-10, U-11
- 허용 파일: `src/ui/**`, `src/main.cpp`, `tests/ui/**`, `scripts/e2e-*.sh`
- 변경 금지: 루트 빌드 파일·check-architecture.sh, 다른 모듈, `src/app_info.*`, docs, harness, `PRODUCT.md`, 루트 `DESIGN.md`, `.impeccable/**`, `docs/design/prototype/**`
- 참조 계약: DESIGN 인터페이스 §3·§7(R2 추가)·§10·§11, ENGINEERING 보안 §4·접근성, SRS 검색·휴지통·미리보기 공통 계약
- 수용 조건 (Given/When/Then):
  - 검색: Given 현재 폴더 a(R2-T08 fixture), When 검색 칸에 "notes" 입력, Then 하위 결과가 경로와 함께 목록에 나타나고 진행·완료·접근 불가 수가 표시되며 Esc로 취소된다. 결과 행 Enter → 그 폴더로 이동하고 항목 선택. 확장자 거르기 입력(방식은 U-10)으로 md만. 결과 없음 상태 문구.
  - 휴지통: 사이드바 휴지통 개수가 실제 항목 수, 누르면 목록(이름, 원래 위치, 삭제 시각, 크기). 복원 → 원래 위치에 생기고 목록에서 빠짐, 충돌은 오류 표시·덮어쓰지 않음. 선택 삭제·비우기 → 확인 화면(개수, 첫 이름, 기본 포커스 취소) 뒤 CONFIRMED, 취소면 불변. 앱에서 휴지통으로 보낸 뒤 개수 갱신. 빈 휴지통 문구.
  - PRE-001: 텍스트 파일 미리보기 → 읽기 전용으로 내용 표시. 4MiB 초과 → 크기 한도 안내. 비 UTF-8·NUL → "텍스트로 열 수 없음", `G_DEBUG=fatal-criticals`에서 critical 없음.
  - PRE-003: 편집·저장 → 내용 저장, 이어 his 버전 생성. 외부 변경 뒤 저장(E07) → 다시 읽기 / 덮어쓰기 / 취소 선택, 덮어쓰기는 확인 뒤에만, 취소는 외부 내용 유지.
  - 키보드 접근, accessible name, 빈·로딩·오류 상태.
  - R1·R2 ui-interaction 묶음 전부 통과.
- 필수 테스트 / 게이트: G1~G7, ui-interaction, `make verify` (+ 실제 Ubuntu 수동 검증 기록)
- 예상 위험 / 차단 조건: 머리줄 검색 칸을 R1이 주소 입력·자동완성(NAV-004)으로 쓰고 있다(U-11). 1만 결과 목록 성능은 `Gtk::TreeView`로.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R2-F01 his 종료 테스트 간헐 실패, GCC 고정

- Task ID / 요구사항 ID: R2-F01 / HIS-005 테스트 안정성, ENGINEERING 빌드(GCC 고정)
- 상태: VERIFY (f6b1cd2 병합, R2 묶음 QA 대기)
- 목표: (1) `tests/integration/test_his_versions.cpp`의 `/his/versions/shutdown`이 약 33회 중 1회 실패한다(R2-T10 보고, 기준 17411e6에서 재현: `pending` 경로 버전 수 기대 0인데 baseline 스캔이 늦게 시작하면 pending 파일이 baseline에 들어감). 테스트가 스캔 시작이 아니라 baseline 완료(또는 pending 파일이 스캔 대상 밖임)를 확실히 보장하도록 고친다. 제품 코드 결함이면 근거를 보고하고 his 수정은 최소로 한다. (2) `CMakePresets.json`의 모든 configure preset에 `CMAKE_CXX_COMPILER=g++`를 고정한다(ENGINEERING 빌드 절, 사용자 결정 2026-11-25).
- 허용 파일: `tests/integration/test_his_*.cpp`, `src/his/**`(결함일 때만), `CMakePresets.json`
- 변경 금지: 다른 모듈, scripts, docs, harness, 억제 파일
- 수용 조건: 수정 후 TSan 빌드에서 `test_his_versions -p /his/versions/shutdown`을 200회 반복해 실패 0. 모든 preset으로 configure한 CMakeCache의 CMAKE_CXX_COMPILER가 g++.
- 필수 테스트 / 게이트: G1~G6, tsan 10회
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R2-F02 트레이 생성 API 교체 (R2 QA N1)

- Task ID / 요구사항 ID: R2-F02 / docs/qa/r2-qa-report.md R2-N1
- 상태: VERIFY (a12201c 병합. Coordinator 검증: 트레이 호스트 없는 ASan 실행 Wayland·X11 각 0/10, 수정 전 3/3. 1차 시도 set_icon_theme_path는 10/10 재현으로 폐기)
- 목표: `src/ui/tray.cpp`에서 트레이 표시기를 `app_indicator_new_with_path(...)` 대신 `app_indicator_new(id, icon_name, category)`로 만든다. 사용자 아이콘 폴더(`<exe 디렉터리>/tray-icons`)는 생성 전에 `gtk_icon_theme_append_search_path(gtk_icon_theme_get_default(), ...)`로 기본 아이콘 테마 검색 경로에 더한다. 아이콘 이름, 설명, 상태 전환 동작은 그대로다.
- 허용 파일: `src/ui/**`, `tests/ui/**`
- 변경 금지: 다른 모듈, 루트 빌드 파일, scripts, 억제 파일, docs, harness
- 수용 조건: 호스트 있는 `bash tests/ui/run.sh ./build/debug/filescope tray` 통과(IconThemePath 기대값이 바뀌면 테스트를 맞춘다). 아이콘이 실제로 사용자 폴더의 svg로 보이는지 테스트 fixture로 확인. 메모리 검사 실행 확인은 Coordinator가 따로 한다.
- 필수 테스트 / 게이트: make verify, make ui-interaction, make tsan 10회(종료 코드)
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R2-F03 새 Ubuntu LTS 빌드 호환 (트레이 deprecated)

- Task ID / 요구사항 ID: R2-F03 / NFR-018
- 상태: VERIFY (병합, 게이트 통과 d52523e: verify·integration·stress·benchmark·ui 0, tsan 10/10. 사용자 VM 재점검 대기)
- 배경: 사용자 VM(GCC 15.2, libayatana-appindicator3 0.5.94, glib 2.88)에서 `make build`가 `src/ui/tray.cpp:166` `app_indicator_new` deprecated 경고(-Werror)로 실패한다. 0.5.94는 라이브러리 전체를 deprecated로 표시한다(실행 시 경고도 나옴).
- 목표: 24.04(0.5.93)와 새 버전(0.5.94 이상) 모두 경고 없이 빌드된다. 트레이 동작은 그대로다. `-Werror`는 유지하고, 억제가 필요하면 `src/ui/tray.cpp`의 appindicator 호출 구간에만 `G_GNUC_BEGIN_IGNORE_DEPRECATIONS`/`G_GNUC_END_IGNORE_DEPRECATIONS`로 국소 적용한다. 대체 라이브러리(libayatana-appindicator-glib) 전환은 하지 않는다(24.04에 없음).
- 허용 파일: `src/ui/tray.cpp`
- 변경 금지: 다른 파일 전부
- 수용 조건: 24.04에서 게이트 통과. 다른 appindicator 호출(set_icon_full, set_status, set_menu 등)도 같은 구간에 들어가 있는지 확인. 새 버전 빌드는 사용자 VM에서 Coordinator가 확인한다.
- 필수 테스트 / 게이트: make verify, make ui-interaction, make tsan 10회(종료 코드)
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R2-F04 로그·집계 범위와 파일 메뉴 (사용자 결정)

- Task ID / 요구사항 ID: R2-F04 / UI-015, DASH-001, 루트 DESIGN.md "Event Log"·"Menu & Toast"(2026-11-26 추가 문단)
- 상태: VERIFY (병합, 게이트 통과 d52523e: verify·integration·stress·benchmark·ui 0, tsan 10/10. 사용자 VM 재점검 대기)
- 배경: 사용자 VM 수동 점검에서 (1) 홈을 감시하면 이력 저장 폴더(`~/.local/share/filescope/blobs`, `tmp/capture-*`)의 변경이 이벤트 로그와 집계에 계속 쌓였고, (2) 새 파일·새 폴더를 찾을 메뉴가 없었다(빈 폴더 화면 버튼과 단축키뿐).
- 목표:
  1. 이력 저장 폴더(ui의 history_dir_) 아래 경로의 이벤트는 이벤트 로그, 세션 집계, 1분봉, 헤더 지표, 변경 내용 패널 폴더 행 어디에도 반영하지 않는다(`his::is_excluded`가 맞으면 재사용).
  2. 이벤트 로그와 세션 집계는 현재 탭 폴더와 그 하위만 보인다. 탭 전환·폴더 이동 시 다시 계산한다. 이를 위해 ui가 세션 이벤트(경로, 이전 경로, 종류, 시각)를 메모리에 보관한다. 상한 200,000건, 넘으면 오래된 것부터 버리고 집계 칸 아래에 "오래된 기록 일부 제외"를 흐린 글자로 표시한다. 이동은 원래·새 경로 중 하나가 범위 안이면 포함. 1분봉·헤더 지표는 감시 전체 기준 유지(dash 변경 없음). 범위 판정은 경로 구성 요소 단위(`/a/b`는 `/a/bc`를 포함하지 않음).
  3. 파일 목록 우클릭 메뉴: 행 위는 기존 항목 + 단축키 표시 + 구분선 + 새 파일·새 폴더. 빈 곳 우클릭은 선택을 바꾸지 않고 새 파일·새 폴더·붙여넣기(클립보드 없으면 비활성), 감시하지 않는 폴더면 "이 폴더 감시 시작". Shift+F10·메뉴 키 동일.
  4. 헤더바 주소창 오른쪽 "새로 만들기" 아이콘 버튼(`list-add-symbolic`, 접근성 이름 "새로 만들기") → 새 파일 / 새 폴더 메뉴. 동작은 기존 `create_entry`.
- 허용 파일: `src/ui/**`(tray.cpp 제외), `tests/ui/**`
- 변경 금지: 다른 모듈, 루트 빌드 파일, scripts, 억제 파일, docs, harness
- 수용 조건: ui-interaction에 새 묶음 추가 — (a) data_dir 아래 파일 변경이 로그·집계에 0건, (b) 폴더 A, A/sub, B에서 이벤트를 낸 뒤 A로 가면 A·A/sub 이벤트만, B로 가면 B만 보이고 집계 숫자가 일치, `/a/bc` 경계 사례, (c) 빈 곳 우클릭 메뉴 항목과 비활성 상태, 메뉴로 새 폴더 생성, (d) 새로 만들기 버튼으로 새 파일 생성. 기존 R1·R2 묶음 통과.
- 필수 테스트 / 게이트: make verify, make ui-interaction, make stress, make tsan 10회(종료 코드)
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R2-F05 수동 점검 결함 묶음 (취소·덮어쓰기·휴지통·갱신·번호·감시 해제)

- Task ID / 요구사항 ID: R2-F05 / FS-006·FS-007(복사·충돌), FS-009(휴지통), NFR-015, UI-015, docs/DESIGN.md fs ConflictPolicy(2026-11-26 갱신)
- 상태: VERIFY (병합, 게이트 통과 d52523e: verify·integration·stress·benchmark·ui 0, tsan 10/10. 사용자 VM 재점검 대기)
- 배경(사용자 VM 수동 점검, Ubuntu 새 LTS, 테스트 폴더는 `/tmp/tmp.*`):
  - 큰 폴더(`/usr/share/icons` 사본) 붙여넣기 중 작업 띠 "취소"를 눌러도 취소 결과 띠가 나오지 않고 작업이 계속됐다. 정적 검토로는 job·fs 취소 경로에서 원인을 못 찾았다(복사 루프는 is_cancelled를 본다). 재현부터 한다.
  - 그 직후 Delete(휴지통으로 이동)가 아무 반응이 없었다. job 큐 작업자가 한 개라 앞의 복사가 끝날 때까지 대기했을 가능성, `/tmp`(tmpfs)는 홈 휴지통으로 못 옮기는 경우를 모두 의심한다.
  - 같은 이름 대화상자에서 "덮어쓰기"를 누르면 추가 확인 없이 바로 덮어쓴다.
  - 감시하지 않는 폴더를 보고 있을 때 터미널에서 만든 파일이 목록에 나타나지 않는다(감시 이벤트로만 다시 읽음).
  - "둘 다 유지"가 `이름 (2)`부터 시작한다. 사용자 결정: `(1)`부터.
- 목표:
  1. 취소: 큰 트리 복사·이동·삭제 중 "취소"가 1초 안에 멈추고 "작업을 취소했습니다 · 완료된 항목 N개" 띠를 띄우게 한다. 원인을 찾아 고치고 보고에 원인을 적는다.
  2. 대기 표시: 실행 중 작업 뒤에 대기 작업이 있으면 작업 띠에 "대기 N개"를 보인다. 대기 작업도 취소할 수 있다(띠의 취소는 실행 중 작업, 대기 작업은 실행 중 작업 취소 뒤 차례로 진행). job 작업자 수는 바꾸지 않는다.
  3. 휴지통 실패: 휴지통 이동이 실패하면(홈 휴지통으로 못 옮김, NOT_SUPPORTED 등) 반전 띠에 이유와 항목 수를 보이고 [영구 삭제…] 버튼을 준다(누르면 기존 영구 삭제 확인 창). 홈 휴지통(`$XDG_DATA_HOME/Trash`)이 아닌 곳(예: `/tmp/.Trash-UID`)으로 조용히 옮겨지지 않게, 대상이 홈 휴지통과 다른 파일 시스템이면 시도 전에 같은 실패로 처리한다.
  4. 덮어쓰기 확인: 같은 이름 대화상자에서 "덮어쓰기"를 고르면 두 번째 확인("N개 항목을 덮어씁니다. 덮어쓴 파일은 감시 중일 때만 이력에 남습니다", [취소](기본 포커스) [덮어쓰기](반전))를 거친 뒤에만 CONFIRMED로 실행한다.
  5. 목록 자동 갱신: 현재 탭 폴더가 감시 대상이 아니어도 `Gio::FileMonitor`(비재귀, 현재 폴더 하나)로 변경을 받아 목록을 다시 읽는다. 다시 읽기는 200ms로 묶고, 폴더를 옮기면 이전 모니터를 끊는다. 감시 이벤트·로그·집계에는 넣지 않는다(목록 갱신 전용).
  6. 번호: `fs` keep_both_path가 `(1)`부터 고른다.
  7. 감시 해제: UI에 `Watcher::remove_root`를 부르는 곳이 없어 감시를 끌 수 없다. 감시 중인 폴더를 보고 있으면 목록 위 띠의 "감시 시작" 자리에 "감시 중지" 버튼, 파일 목록 빈 곳 우클릭에 "이 폴더 감시 중지", 요약 창 감시 경로 행 오른쪽에 × 버튼(접근성 이름 "감시 중지: <경로>")을 둔다. 확인 창 없이 바로 해제하고 토스트 "감시를 중지했습니다"를 띄운다. 해제해도 로그·집계·이력은 지우지 않는다. 헤더 "감시 경로 N"과 트레이 메뉴·아이콘 상태가 바로 바뀐다.
- 허용 파일: `src/ui/**`(tray.cpp는 SummaryWindow 구현과 "감시 경로 없음" 상태 매핑만, 2026-11-27 Coordinator 허용), `src/fs/**`, `src/job/**`, `tests/ui/**`, `tests/fs/**`, `tests/job/**`, `tests/integration/test_fs_operations.cpp`
- 변경 금지: his, mon, search, trash 모듈, 루트 빌드 파일, scripts, 억제 파일, docs, harness
- 수용 조건: (a) ui-interaction에 2만 파일 트리 붙여넣기 → 취소 → 1초 안 취소 띠, 대상에 임시 파일 없음. (b) 복사 실행 중 Delete → "대기 1개" 표시, 복사 취소 후 휴지통 이동 완료. (c) 다른 파일 시스템 경로(테스트는 fs 쪽 장치 비교 함수를 테스트 훅으로 바꿔도 됨) 휴지통 실패 띠와 [영구 삭제…]. (d) 덮어쓰기 2단계, 첫 확인에서 Enter는 취소. (e) 감시 안 한 폴더에 외부 파일 생성 → 1초 안 목록 반영. (f) `x.txt` 충돌 시 `x (1).txt`, 이미 있으면 `x (2).txt`. (g) 감시 중지 버튼·빈 곳 메뉴·요약 창 × 각각으로 해제 → 헤더 경로 수 감소, 이후 그 폴더 변경이 로그에 안 들어옴. 기존 묶음 통과.
- 필수 테스트 / 게이트: make verify, make integration, make ui-interaction, make stress, make tsan 10회(종료 코드)
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

### R2-F06 미감시 폴더 갱신 시 스크롤 보존

- 출처: R2 묶음 QA(F03~F05) FAIL Major 1건(2026-11-27).
- 목표: 미감시 폴더가 백그라운드로 목록을 다시 읽을 때 스크롤 위치, 커서, 선택을 유지한다.
- 수용: ui-interaction "unwatched refresh preserves scroll position, selection and keyboard cursor" PASS. 휴지통 실패 띠 테스트의 클릭 타이밍도 보정했다(테스트만 수정).
- 상태: VERIFY (병합 후 make verify 0, ui-interaction 3/3 0. integration·stress·benchmark 0과 tsan 10/10은 앱 코드가 같은 3177336에서 확인)

## R3 공통 (2026-11-30)

- 범위는 사용자 결정(PROGRESS 결정 기록 "R3 범위")과 docs/PRD.md §3. 새 시스템 패키지 없는 MVP다. 계약은 DESIGN 인터페이스 §7~§11 "R3 추가", §12 disk·§13 pre·§14 dev, 이벤트 §10 R3 항목, 스레드·메모리·데이터 모델 R3 항목, DB §9, ADR-0010, 테스트 규칙은 TESTING §9.
- 모든 파일 테스트는 임시 디렉터리 안, HOME·XDG_*는 임시 경로. his 테스트는 `Options::data_dir`도 임시 경로. dev 실행 테스트는 `GIT_CONFIG_GLOBAL=/dev/null`, `GIT_CONFIG_NOSYSTEM=1`.
- R3 화면 시안: 루트 DESIGN.md에는 아직 R3 화면(검색 조건, 휴지통 복원 위치·충돌, 타임라인·체크포인트, 바이너리 비교, 디스크 사용량·분석·treemap, CSV·HEX·이미지 미리보기, Quick Look, Git 상태·로그·프로젝트 칩·편집기 메뉴)이 없다. 사용자가 Impeccable로 루트 DESIGN.md에 R3 화면을 더하고 승인하기 전에는 R3-T09~T11을 시작하지 않는다. 에이전트는 루트 DESIGN.md, PRODUCT.md, `.impeccable/`, `docs/design/prototype/`을 수정하지 않는다. → 2026-11-30 사용자가 결정을 추천안에 맡겨 Coordinator가 시안(3c57c9c)을 채택했다. 선행 모듈 작업이 끝나면 READY로 올린다.
- 게이트 표기는 R2 공통과 같다. 병합 전 `make verify`.

## R3-T00 his 기준 스냅샷 순회 오류 처리 (R2 QA N2)

- Task ID / 요구사항 ID: R3-T00 / docs/qa/r2-qa-report.md R2-N2(Low), HIS-005 기준 스냅샷, SRS HIS 공통 계약
- 상태: READY
- 목표: `src/his/his.cpp`의 기준 스냅샷 순회를 `std::filesystem::recursive_directory_iterator`에서 dirfd 명시 스택 순회(`openat(O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC)`, `fstatat(AT_SYMLINK_NOFOLLOW)`)로 바꾼다. 오류 규칙은 DESIGN 인터페이스 §8 R3 추가 마지막 항목(ADR-0010 결정 4): EACCES·EPERM·ENOENT·ENOTDIR은 그 항목만 건너뜀, 그 밖의 오류는 그 하위만 건너뛰고 계속, 하나라도 있었거나 root를 열지 못했으면 gaps SCAN_INCOMPLETE(kind 4) 행. 한도·조회 번갈아 처리·제외 경로 동작은 그대로.
- 제외 범위: 스키마 v2(R3-T05), 캡처 규칙 변경, 화면.
- 기준 브랜치 / SHA: semicolon213/design-and-r0 @ R3 계약 커밋
- 선행 작업: R3 계약 (완료)
- 허용 파일: `src/his/**`(his.hpp 공개 선언 제외, `his_testing.hpp` 입구 추가 허용), `tests/his/**`, `tests/integration/test_his_*.cpp`
- 변경 금지: 루트 빌드 파일·scripts, `tests/support/**`, 다른 모듈, docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §8(R3 추가), 이벤트 §10, DB §3·§6, ADR-0009, ADR-0010, docs/qa/r2-qa-report.md R2-N2
- 수용 조건 (Given/When/Then):
  - Given 루트 아래 a/(파일 3개), b/(파일 3개), c/(파일 3개)와 순회 중 디렉터리를 연 직후 부르는 테스트 훅, When 훅이 b를 지우고 scan_root, Then a·c의 파일 6개가 BASELINE을 받고 gaps에 SCAN_INCOMPLETE 행이 없다(사라진 것은 오류 아님).
  - Given 훅이 b 열기에 EIO를 주입, Then a·c 파일은 BASELINE, b 아래는 없음, gaps에 root의 SCAN_INCOMPLETE 행 1개(시작·끝 시각 채움), 그 뒤 load_history(a의 파일)의 gap_after_latest가 R2 규칙대로 계산된다.
  - 권한 000 하위 디렉터리(root면 skip) → 나머지 BASELINE, gap 없음. 디렉터리 링크 루프 → 끝남, 링크 아래 BASELINE 없음.
  - root가 scan_root 직후 사라짐 → 크래시·예외 없음, SCAN_INCOMPLETE 1개.
  - baseline_max_files 한도 멈춤 → gap 없음(R2와 같음). R2 기준 스냅샷 테스트(2만 파일 순회 중 조회 1초 안 포함) 전부 통과.
- 필수 테스트 / 게이트: G1~G6, G8(기준 스냅샷 2만 파일 재측정, R2 수치와 비교 기록)
- 예상 위험 / 차단 조건: 명시 스택 순회는 깊이마다 fd 하나라 깊은 트리에서 fd가 늘어난다(깊이 256 상한, 넘으면 그 하위 건너뜀과 SCAN_INCOMPLETE). his.cpp의 `namespace disk = std::filesystem` 별칭은 R3의 `filescope::disk`와 이름이 겹치므로 이 작업에서 별칭을 없애거나 이름을 바꾼다.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R3-T01 R3 빌드 기반

- Task ID / 요구사항 ID: R3-T01 / R3 모듈 빌드·의존 검사 (ARCHITECTURE §1·§3·§6, ADR-0010)
- 상태: READY
- 목표: 루트 CMake의 src·tests 모듈 목록을 `core job fs mon nav dash diff his search trash disk pre dev ui`로 늘린다(디렉터리가 있을 때만 add_subdirectory 유지). 새 `pkg_check_modules`는 없다. check-architecture.sh에 ARCHITECTURE §1 R3 행(disk·pre·dev 금지 include)을 더하고, 기존 모듈 행의 금지 목록에 `disk/`, `pre/`, `dev/`를 더한다(ui만 허용). src 전체의 셸 실행 패턴(`system(`, `popen(`, `g_spawn_command_line_`, `spawn_command_line_`, `"/bin/sh"`, `"sh", "-c"`)과 `git2.h` include를 거부하는 규칙을 더한다. pre가 gdk-pixbuf·sigc++ 신호를 include하면 거부한다.
- 제외 범위: 모듈 구현, 각 모듈 CMakeLists.txt(모듈 작업 소유), ui 링크(`src/ui/CMakeLists.txt`는 R3-T09~T11).
- 기준 브랜치 / SHA: semicolon213/design-and-r0 @ R3 계약 커밋
- 선행 작업: R3 계약 (완료)
- 허용 파일: `CMakeLists.txt`(루트), `scripts/check-architecture.sh`, `tests/test_architecture.cpp`, `tests/integration/CMakeLists.txt`(필요할 때만), `Makefile`(필요할 때만, 대상 이름·의미 유지)
- 변경 금지: `src/**`, 모듈 테스트, `tests/support/**`, docs, harness, 디자인 파일
- 참조 계약: ARCHITECTURE §1~§4·§6, ENGINEERING 빌드·의존성, ADR-0004, ADR-0010, TESTING §9
- 수용 조건 (Given/When/Then):
  - Given 현재 트리(disk·pre·dev 디렉터리 없음), When `make build test architecture`, Then 0이고 기존 테스트 전부 통과.
  - Given 임시 사본에서 src/disk가 `gtkmm.h`, src/disk가 `fs/fs.hpp`, src/pre가 `gdk-pixbuf/gdk-pixbuf.h`, src/pre가 `diff/diff.hpp`, src/dev가 `git2.h`, src/dev가 `job/job.hpp`, src/his가 `disk/disk.hpp`, src/search가 `pre/pre.hpp`를 include, When check-architecture.sh, Then 각각 비0(test_architecture.cpp 사례로 추가). src/ui의 `disk/disk.hpp`·`pre/pre.hpp`·`dev/dev.hpp`는 통과.
  - 임시 사본의 src/dev에 `popen(`, `system(`, `g_spawn_command_line_sync`, `Glib::spawn_command_line_async`, `{"sh", "-c"` → 각각 비0. 주석·문자열 안의 낱말 system(예: "file system")은 오탐하지 않는다(정규식이 호출 형태만 잡는지 사례로 확인).
  - 임시 사본에 최소 `src/disk/CMakeLists.txt`(`filescope_disk` 정적 라이브러리, 빈 cpp)를 두면 configure가 그 모듈을 포함한다.
- 필수 테스트 / 게이트: G1, G2, G4, G5, `make verify`
- 예상 위험 / 차단 조건: 셸 실행 패턴이 기존 코드(R1 FS-003 기본 앱 실행 등)에 걸리면 위반 위치를 보고하고 규칙을 넓히지 않는다(기존 코드가 argv 실행이면 통과해야 한다).
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R3-T02 search 조건 확장

- Task ID / 요구사항 ID: R3-T02 / SRC-002(재시작 규칙), SRC-005, SRC-006, SRC-007, SRC-008, SRC-009, SRC-012
- 상태: READY
- 목표: DESIGN 인터페이스 §10 "R3 추가"대로 Query에 name_mode·크기·날짜·내용 조건을, Summary에 content_skipped를 더하고 start 검증, 검사 순서, 내용 검사, 스레드별 패턴 컴파일을 구현한다. R2 동작(SUBSTRING, 조건 없음)은 그대로다.
- 제외 범위: 색인·FTS·이벤트 동기화(SRC-013~015), 권한·소유자 조건(SRC-010/011), 내용 일치 줄 위치·문맥, 300ms 입력 대기(ui, R3-T09), 화면.
- 기준 브랜치 / SHA: semicolon213/design-and-r0 @ R3 계약 커밋
- 선행 작업: R3 계약 (완료)
- 허용 파일: `src/search/**`, `tests/search/**`, `tests/integration/test_search_*.cpp`
- 변경 금지: 루트 빌드 파일·scripts, `tests/support/**`, 다른 모듈, docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §10(R3 추가 포함), 스레드 §1~§5(R3), 메모리 §4(R3), SRS 검색 공통 계약, TESTING §9
- 수용 조건 (Given/When/Then): LC_ALL=C.UTF-8.
  - SRC-007: Given Notes.md, notes.txt, other.md, `a[1].md`, When GLOB "*.MD", Then Notes.md, other.md, `a[1].md`(대소문자 무시, 이름 전체 맞춤). GLOB "note?.txt" → notes.txt. GLOB 빈 text → FAILED.
  - SRC-006: REGEX `^n.*s\.(md|txt)$` → Notes.md, notes.txt. REGEX `[` → start가 FAILED, signal_done 없음. REGEX `(a+)+$`와 이름이 a 30개 뒤 b인 파일 → 검색이 끝나고(맞지 않음) 다른 결과는 정상.
  - SRC-008: 크기 0, 10, 1000, 1MiB 파일과 디렉터리 → min 10, max 1000 → 10·1000 파일만, 디렉터리 없음. min > max → FAILED.
  - SRC-009: mtime을 `utimensat`로 정한 파일 셋 → after/before 경계(after 포함, before 제외) 정확. after ≥ before → FAILED.
  - SRC-005: content "Hello" → "say hello world"가 든 UTF-8 파일만. NUL 포함·비 UTF-8·content_max_file_bytes 초과 파일은 결과에 없고 content_skipped에 셈. FIFO는 막히지 않고 건너뜀(정규 파일이 아니라 content_skipped에 세지 않음).
  - SRC-012: GLOB "*.md" + min_size 5 + content "x" → 세 조건 모두 맞는 파일만. 내용은 앞 조건을 통과한 파일만 읽는다(`search_testing.hpp` 카운터 등 테스트 입구로 읽은 파일 수 확인).
  - SRC-002 재시작: 내용 검색 진행 중 start 재호출 → 이전 id CANCELLED가 먼저, 새 결과만 새 id. 1만 파일 내용 검색 중 cancel → 1초 안 CANCELLED.
  - R2 search 테스트 전부 통과.
- 필수 테스트 / 게이트: G1~G6, G8(1만 파일 내용 검색 시간 기록)
- 예상 위험 / 차단 조건: glibmm `Glib::Regex::match`는 match limit 실패를 false로만 알릴 수 있다. 테스트는 "끝나고 크래시 없음"만 판정한다. `g_pattern_spec_match`는 UTF-8 문자열 기준이라 casefold한 표시 이름을 넘긴다.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R3-T03 trash 지정 위치 복원·충돌 정책

- Task ID / 요구사항 ID: R3-T03 / TRASH-004, TRASH-007(거르기), TRASH-008, TRASH-011
- 상태: READY
- 목표: DESIGN 인터페이스 §11 "R3 추가"대로 `trash::find_conflicts`, `trash::restore_to`, `trash::filter_items`와 `fs::keep_both_name`(기존 내부 KEEP_BOTH 이름 함수를 공개로 옮김)을 구현한다. 기존 `trash::restore`는 restore_to로 위임해도 되고 동작은 그대로다.
- 제외 범위: 다른 마운트 휴지통(E-13), 자동 정리·용량 제한·보호 파일(TRASH-009/010/012), 화면.
- 기준 브랜치 / SHA: semicolon213/design-and-r0 @ R3 계약 커밋
- 선행 작업: R3 계약 (완료)
- 허용 파일: `src/trash/**`, `tests/trash/**`, `tests/integration/test_trash_*.cpp`, `src/fs/fs.hpp`(`keep_both_name` 선언 추가만), `src/fs/**`의 KEEP_BOTH 이름 함수 이동 부분, `tests/fs/**`(keep_both_name 테스트 추가만)
- 변경 금지: 루트 빌드 파일·scripts, `tests/support/**`, fs의 다른 동작, 다른 모듈, docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §2·§3·§11(R3 추가 포함), SRS 휴지통 공통 계약, ENGINEERING 보안 §2·§4, freedesktop Trash 규격
- 수용 조건 (Given/When/Then): HOME·XDG_DATA_HOME은 임시 경로.
  - keep_both_name: dir에 `x.txt` 없음 → `x.txt`, 있음 → `x (1).txt`, `x (1).txt`도 있음 → `x (2).txt`, 확장자 없는 `README` → `README (1)`. 기존 copy·move KEEP_BOTH 테스트 전부 통과.
  - TRASH-004: a.txt를 버린 뒤 restore_to({id, target_dir=D}, FAIL) → D/a.txt 생성(같은 내용·모드), 원래 위치에는 없음, files/·info/에서 사라짐. target_dir가 상대 경로·없는 경로·파일 → 제출 전 Error. info_missing 항목은 target_dir 없으면 NOT_FOUND, 있으면 D/<id>로 복원.
  - TRASH-011: 원래 위치에 같은 이름이 있을 때 find_conflicts가 그 id를 돌려줌. FAIL → 항목 EXISTS, 양쪽 불변. SKIP → skipped, 휴지통 항목 유지. KEEP_BOTH → `a (1).txt`로 복원, 기존 a.txt 불변. OVERWRITE(NONE) → 제출 전 NOT_CONFIRMED. OVERWRITE(CONFIRMED) → 기존 a.txt가 휴지통으로 들어가고(목록에 새 항목) 복원 항목이 a.txt가 됨, 영구 삭제 없음. 기존 대상이 디렉터리이고 복원 항목이 파일 → IS_DIRECTORY, 양쪽 불변.
  - OVERWRITE에서 기존 대상의 fs::trash가 실패(R2-F05 다른 장치 사전 실패 경로, 테스트 훅으로 장치 비교 대체 가능) → 항목 오류, 양쪽 불변.
  - 3개 중 1개 실패 → FAILED(PARTIAL), 나머지 복원. 보호 경로 target_dir(`/usr`) → PROTECTED_PATH, 쓰기 시도 없음.
  - TRASH-007/008 filter_items: 글자 "REPORT"로 report.pdf·old-report.txt가 걸러짐(casefold), 원래 경로 일부로도 맞음, 비 UTF-8 이름 크래시 없음. deleted_after/before 경계(after 포함, before 제외), 범위가 있으면 deleted_at_us 없는 항목 빠짐. 입력 순서 유지.
  - R2 trash 테스트 전부 통과.
- 필수 테스트 / 게이트: G1~G6
- 예상 위험 / 차단 조건: keep_both_name을 고른 뒤 renameat2(NOREPLACE) 사이 경쟁은 EEXIST면 다시 고르는 것으로 처리한다(최대 100회, 넘으면 EXISTS). fs 공개 선언 추가는 이 함수 하나뿐이다.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R3-T04 diff compare_binary

- Task ID / 요구사항 ID: R3-T04 / HIS-010(바이너리 비교 계산)
- 상태: READY
- 목표: DESIGN 인터페이스 §9 "R3 추가"의 `diff::compare_binary`를 구현한다. 같은 위치 바이트 비교, merge_gap 병합, max_ranges 자르기. GTK·파일 I/O·스레드 없음.
- 제외 범위: 삽입·삭제 정렬(bsdiff류), HEX 서식(pre, R3-T07), 화면.
- 기준 브랜치 / SHA: semicolon213/design-and-r0 @ R3 계약 커밋
- 선행 작업: R3 계약 (완료)
- 허용 파일: `src/diff/**`, `tests/diff/**`
- 변경 금지: 루트 빌드 파일·scripts, `tests/support/**`, 다른 모듈, docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §9(R3 추가 포함), 메모리 §4(R3)
- 수용 조건 (Given/When/Then):
  - 같은 입력 → changed_bytes 0, ranges 비어 있음, first_difference nullopt. 둘 다 빈 입력도 같음.
  - 1KiB 입력의 오프셋 100 한 바이트만 다름 → ranges {100,1}, changed_bytes 1, first_difference 100.
  - 오프셋 10과 15가 다름(사이 같은 바이트 4개, merge_gap 8) → 구간 1개 {10,6}, changed_bytes 2. merge_gap 3 → 구간 2개.
  - 길이만 다름(앞 100바이트 같고 after가 50바이트 더 김) → ranges 비어 있음, first_difference 100, old/new_size 정확.
  - 떨어진 차이 300곳, max_ranges 256 → ranges 256개(오프셋 순), range_count 300.
  - 성질: 무작위 입력 200쌍에서 ranges 밖 공통 구간 바이트는 모두 같고 changed_bytes는 직접 센 값과 같다.
  - 8MiB 두 입력 비교 시간 기록(100ms 목표, 판정 아님).
- 필수 테스트 / 게이트: G1, G2, G4, G5
- 예상 위험 / 차단 조건: 없음.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R3-T05 his 타임라인·이름 추적·체크포인트 (DB v2)

- Task ID / 요구사항 ID: R3-T05 / HIS-002, HIS-003, HIS-006, HIS-015, NFR-014(migration 중 강제 종료)
- 상태: READY (R3-T00 병합 뒤 착수)
- 목표: DB §9 스키마 v2 migration(채우기 포함), 이벤트 §10 R3 기록 규칙(renames 행, files.moved_to), DESIGN 인터페이스 §8 "R3 추가"의 load_timeline_async, create/list/delete_checkpoint_async, restore_to_async, FileHistory::previous_paths와 load_history_async의 이름 사슬, list_deleted_async의 moved_to 제외, DB §6의 renames·체크포인트 정리.
- 제외 범위: 디렉터리 스냅샷·복원(HIS-013/014), 스냅샷(HIS-004), 체크포인트의 버전 고정, 화면.
- 기준 브랜치 / SHA: R3-T00 통합 커밋
- 선행 작업: R3-T00
- 허용 파일: `src/his/**`, `tests/his/**`, `tests/integration/test_his_*.cpp`
- 변경 금지: 루트 빌드 파일·scripts, `tests/support/**`, 다른 모듈, docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §8(R3 추가 포함), 이벤트 §10, 스레드 §1~§5, 메모리 §4(R3), 데이터 모델 R3, DB §3·§4·§6·§9, ADR-0009, ADR-0010, TESTING §8·§9
- 수용 조건 (Given/When/Then): 통합 테스트는 R2-T05처럼 실제 `mon::Watcher`와 History를 ui 순서로 잇는다.
  - migration: TESTING §9 v1→v2 항목 전부(채우기, 제외 경로 행 없음, versions·blobs 불변, v3 거부, 트랜잭션 중 `_exit` 뒤 재시도). 새 DB는 v0→v1→v2를 거쳐 user_version 2.
  - HIS-015: Given notes.md v1 "a", v2 "b", When 외부 `mv notes.md doc.md` 뒤 doc.md를 "c"로 씀, Then load_history(doc.md)의 versions는 doc.md의 AUTO "c"와 notes.md의 v1·v2(최신 먼저), previous_paths = {notes.md}. list_deleted(부모)에 notes.md 없음. restore_to_async(notes.md의 v1, doc.md, CONFIRMED) → doc.md 내용 "a", PRE_RESTORE는 doc.md 경로. 사슬 밖 버전 id → NOT_FOUND, 파일 불변.
  - 디렉터리 이름 변경: d1/x.txt 버전 뒤 `mv d1 d2` → load_history(d2/x.txt)에 d1/x.txt 버전 포함. 사슬 a→b→a 순환 → 멈춤, 크래시 없음. 깊이 33 사슬 → 32단계까지만.
  - 편집기 저장(`.goutputstream-x` → notes.md rename) → renames 행 없음, 사슬 없음.
  - `mv a.txt b.txt`로 이미 버전 있는 b.txt를 덮어씀 → b.txt 이력에 b의 이전 버전과 a의 버전이 모두 보이고 번호 충돌 없음(각자 자기 경로 번호).
  - HIS-002: 파일 하나의 이벤트·버전·gap이 시간순(최신 먼저), 같은 시각 순서 규칙, limit 3 → 3개와 truncated, until_us로 다음 페이지 이어짐(겹침·빠짐 없음). limit 0·5001 → FAILED.
  - HIS-003: subtree=true로 d 아래 파일 둘의 이벤트·버전이 함께, `/a/b`가 `/a/bc`를 포함하지 않음. since_us 경계 포함.
  - HIS-006: create_checkpoint(root, "릴리스 전") → list에 1개, 생성 직전 300ms 안에 쓴 파일의 AUTO 버전이 체크포인트 시각보다 앞선다(대기 캡처 먼저 처리). 타임라인에 CHECKPOINT 항목. label 빈 문자열·201바이트·비 UTF-8 → FAILED. 101번째 생성 → 가장 오래된 것 삭제. delete 없는 id → NOT_FOUND.
  - 정리: renames 5만 초과 → 오래된 것부터 삭제, 버전 불변.
  - 강제 종료(NFR-014): R2 SIGKILL 20회 시험을 v2 스키마와 이름 변경 이벤트를 섞어 다시 실행, 불변식 동일.
  - 수명 (E10): 타임라인 조회·체크포인트 생성과 이벤트 기록을 섞다가 shutdown → 반환 후 슬롯·신호 없음, ASan·TSan 오류 없음.
  - R2 his 테스트 전부 통과(이름 변경이 없으면 load_history 결과는 R2와 같다).
- 필수 테스트 / 게이트: G1~G6, G8(20만 이벤트 DB에서 subtree 타임라인 조회 시간 기록)
- 예상 위험 / 차단 조건: 이름 사슬 조회가 깊으면 쿼리가 늘어난다(깊이 32 상한). renames 채우기를 SQL만으로 못 거르면 같은 트랜잭션에서 행을 읽어 `is_excluded`로 거른다. R2 앱이 v2 DB를 열면 이력이 꺼진다(DB §9, 되돌리기 미지원).
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R3-T06 disk

- Task ID / 요구사항 ID: R3-T06 / DISK-001, DISK-003, DISK-004(배치), DISK-006, DISK-007, DISK-008, DISK-010, DISK-011, DISK-014
- 상태: READY (R3-T01 병합 뒤 착수)
- 목표: `src/disk`를 DESIGN 인터페이스 §12대로 만든다: `usage`(statvfs), `Analyzer`(worker 1개, start·cancel·progress 10Hz·done 1회), 순회·집계 규칙(ADR-0010 결정 4: openat/NOFOLLOW, 마운트 경계 안 넘음, 논리·할당 크기, (dev, ino) 하드 링크 1회, 빈 파일·빈 폴더·끊어진 링크, 상위 N, 확장자), `layout_treemap`(squarified), `disk_testing.hpp`, `src/disk/CMakeLists.txt`(`filescope_disk`).
- 제외 범위: sunburst·오래된 파일·중복·캐시 분석(DISK-005/009/012/015), 파티션 목록(DISK-002), 결과 저장·추적, 삭제 등 쓰기, 그리기(ui), 화면.
- 기준 브랜치 / SHA: R3-T01 통합 커밋
- 선행 작업: R3-T01
- 허용 파일: `src/disk/**`, `tests/disk/**`, `tests/integration/test_disk_*.cpp`
- 변경 금지: 루트 빌드 파일·scripts, `tests/support/**`, 다른 모듈, docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §0·§1·§12, 스레드 §1~§5(R3), 메모리 §4(R3), SRS 디스크 공통 계약, ENGINEERING 보안 §1, ADR-0008, ADR-0010, TESTING §9
- 수용 조건 (Given/When/Then): 기대값은 테스트가 lstat으로 따로 계산한다.
  - DISK-001: usage(임시 디렉터리) 값이 테스트가 부른 statvfs와 같고 available ≤ free ≤ total. 상대 경로 → INVALID_PATH, 없는 경로 → NOT_FOUND.
  - 크기: 4KiB 파일(logical 4096, allocated ≥ 4096), sparse 10MiB(logical 10MiB, allocated < 1MiB), 빈 파일(0, 0). nodes[0].size가 직접 합과 같다. 디렉터리·링크 자체 크기는 들어가지 않는다.
  - 하드 링크: 1MiB 파일과 같은 디렉터리·다른 디렉터리 링크 2개 → files 1, logical 1MiB, hardlinks_deduplicated 2. 디렉터리 노드 합계도 처음 만난 경로 쪽에만 들어간다.
  - 마운트 경계: `disk_testing.hpp`로 하위 m의 st_dev를 바꾸면 m 아래 크기가 없고 mount_points에 m. 링크 루프(`ln -s .. loop`)는 따라가지 않고 끝남.
  - DISK-010/011/014: 빈 파일 2개, 빈 폴더 1개(빈 폴더만 담은 폴더는 빈 폴더 아님), 대상 없는 링크·루프 링크 → 각 목록과 count 정확, max_listed 1이면 목록 1개·count는 실제 수.
  - DISK-006: TESTING §9 확장자 사례(`.bashrc` 없음, `a.TAR.GZ` → "gz", 17바이트 확장자 없음) 집계와 metric 내림차순.
  - DISK-007/008: 크기가 다른 파일 60개, top_n 50 → 상위 50개 내림차순, metric LOGICAL·ALLOCATED가 sparse 파일 순위를 다르게 매김. largest_dirs는 root 제외, 깊이 제한 없음.
  - DISK-003/004: tree_depth 1이면 nodes는 root와 바로 아래 디렉터리만, 더 깊은 크기는 부모 합에 포함. max_nodes 초과도 같은 규칙. layout_treemap: 칸이 서로 겹치지 않고 기준 사각형 안, 각 칸 넓이 / 전체 넓이가 자식 크기 / 부모 크기와 1% 안에서 같음, 크기 0 자식 제외, min_area 미만 제외, 범위 밖 node → 빈 결과. 평균 가로세로 비가 단순 분할(slice)보다 나쁘지 않음.
  - 오류: 권한 000 하위(root면 skip) → denied, 나머지 정상. 디렉터리 연 직후 훅이 하위를 지움 → 크래시 없음, errors 0. EIO 주입 → errors 1, 계속.
  - 취소·수명: 10만 파일 분석 중 cancel → 1초 안 CANCELLED 1회, 진행 중 start → 이전 CANCELLED 먼저. 분석 중 소멸 → 신호 없음, ASan·TSan 오류 없음. progress 초당 10회 이하.
- 필수 테스트 / 게이트: G1~G6, G8(1만·10만 파일 분석 시간과 RSS 증가 기록)
- 예상 위험 / 차단 조건: WSL /tmp(ext4)의 st_blocks는 실제 Ubuntu와 같지만 drvfs(/mnt/c)는 다르다. 테스트 fixture는 /tmp 아래에 둔다. btrfs 압축·reflink는 반영하지 않는다(E-17).
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R3-T07 pre

- Task ID / 요구사항 ID: R3-T07 / PRE-009(CSV 파서), PRE-010(HEX 서식), PRE-004·PRE-015의 바이트 읽기 기반
- 상태: READY (R3-T01 병합 뒤 착수)
- 목표: `src/pre`를 DESIGN 인터페이스 §13대로 만든다: `read_window`, `parse_csv`(RFC 4180 + 관용), `format_hex`(xxd 기본 형식), `src/pre/CMakeLists.txt`(`filescope_pre`). 파싱·서식은 순수 함수다.
- 제외 범위: 이미지 디코드·Quick Look 창(ui, R3-T11), HEX 편집(PRE-011), Markdown·JSON·XML(PRE-006~008), 코드 강조(PRE-002, R3-T12).
- 기준 브랜치 / SHA: R3-T01 통합 커밋
- 선행 작업: R3-T01
- 허용 파일: `src/pre/**`, `tests/pre/**`(골든 파일 `tests/pre/golden/**` 포함)
- 변경 금지: 루트 빌드 파일·scripts, `tests/support/**`, 다른 모듈, docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §13, 메모리 §4(R3), SRS 미리보기 공통 계약, TESTING §9(골든 테스트)
- 수용 조건 (Given/When/Then):
  - parse_csv: TESTING §9 CSV 골든 사례마다 rows·columns·truncated·error_record가 사람이 쓴 expected와 같다. 입력 `a,"b,c","d""e"` CRLF `f,"g` LF `h",i` → 행 2개: [a] [b,c] [d"e] / [f] [g LF h] [i]. 닫는 따옴표 뒤 글자가 있는 3번째 레코드 → error_record 3, rows 2개. 비 UTF-8 → NOT_SUPPORTED. delimiter `"` → FAILED. '\t' 구분자 TSV 사례.
  - 잘림: 10001행 → rows 10000, truncated. 300열 → 256열, truncated. 70KiB 필드 → 64KiB 이하에서 UTF-8 글자 경계로 잘림, truncated.
  - format_hex: TESTING §9 HEX 골든 사례 전부 일치. 16바이트 `#include <stdio.`(base 0) → `00000000: 2369 6e63 6c75 6465 203c 7374 6469 6f2e  #include <stdio.` + 줄바꿈. 5바이트 사례는 hex 부분이 꽉 찬 줄과 같은 폭으로 공백 채움. base_offset 0xfffffff0에서 두 번째 줄 오프셋이 `100000000`. bytes_per_line 0·65, group_bytes 0 → FAILED. `xxd`가 있으면 기본 옵션 사례 교차 확인(없으면 그 검사만 NOT_RUN).
  - read_window: 1MiB 파일 offset 1000, max 4096 → 4096바이트, file_size 1MiB, 내용 일치. offset ≥ 크기 → 빈 성공. max 4MiB+1 → TOO_LARGE. 디렉터리·FIFO(막히지 않음)·링크 → NOT_SUPPORTED. 권한 000 → PERMISSION_DENIED(root면 skip).
  - 무작위 바이트 1만 개 입력에서 parse_csv·format_hex가 크래시·UB 없음(ASan·UBSan).
- 필수 테스트 / 게이트: G1, G2, G4, G5
- 예상 위험 / 차단 조건: 골든 expected를 구현 출력으로 만들지 않는다(QA 확인 항목).
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R3-T08 dev

- Task ID / 요구사항 ID: R3-T08 / DEV-004, DEV-005, DEV-006, DEV-008, DEV-012, DEV-013
- 상태: READY (R3-T01 병합 뒤 착수)
- 목표: `src/dev`를 DESIGN 인터페이스 §14대로 만든다: `find_git_root`(위로 찾기, 마운트 경계에서 멈춤), `find_git`, `parse_status_v2`·`parse_log`(순수), `status_async`·`log_async`(`Gio::Subprocess` argv, 고정 인자·환경, 10초·16MiB 한도, 취소 시 SIGKILL, 파싱은 메인 밖), `detect_project`, `find_editors`·`open_in_editor`, `src/dev/CMakeLists.txt`(`filescope_dev`). 셸을 쓰지 않고 git이 없으면 NOT_SUPPORTED.
- 제외 범위: 터미널(DEV-001~003), git Diff·worktree·gitignore(DEV-007/009/010/011), 빌드 실행·로그 tail(DEV-014/015), 쓰기 git 명령(commit, checkout 등), libgit2, 화면.
- 기준 브랜치 / SHA: R3-T01 통합 커밋
- 선행 작업: R3-T01
- 허용 파일: `src/dev/**`, `tests/dev/**`(골든 `tests/dev/golden/**` 포함), `tests/integration/test_dev_*.cpp`
- 변경 금지: 루트 빌드 파일·scripts, `tests/support/**`, 다른 모듈, docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §0·§1·§14, 스레드 §1~§5(R3), 메모리 §4(R3), SRS 개발 도구 공통 계약, ENGINEERING 보안, ADR-0010, TESTING §9
- 수용 조건 (Given/When/Then):
  - DEV-004: 임시 repo/.git 디렉터리와 repo/a/b → find_git_root(repo/a/b) = repo. `.git`이 "gitdir: ..." 파일인 worktree 형태도 찾음. `.git` 없는 트리 → nullopt. 마운트 경계 멈춤은 `dev_testing.hpp` 장치 덮어쓰기 입구로 확인. 상대 경로 → INVALID_PATH.
  - 파서: TESTING §9 dev 골든 전부. 공백·비 UTF-8 경로 바이트 보존, 타입 2의 origPath, detached(head 빈 문자열, detached true), initial(oid 빈 문자열), upstream 없음(ahead nullopt), `branch.ab +3 -1`, 잘린 레코드·모르는 첫 글자 → FAILED. log 0x1E·0x1F 분리, 제목에 공백·탭, 빈 출력 → 빈 목록, 필드 3개 → FAILED.
  - DEV-005/006 실행(git 있을 때): 임시 저장소(`git init -b main`)에서 커밋 1개, 파일 수정·추가(staged)·추적 안 함·이름 변경(`git mv`) → status_async 항목과 Change 값이 기대와 같고 branch.head = main. detached checkout → detached.
  - DEV-008: 커밋 3개 → log_async 최신 먼저 3개, max_count 2 → 2개, path 지정 → 그 파일을 바꾼 커밋만. max_count 0·10001 → FAILED.
  - 오류: PATH를 빈 디렉터리로 → status·log NOT_SUPPORTED, find_git_root·detect_project는 그대로 동작. 저장소 아닌 곳 → FAILED(stderr 첫 줄). 취소 → CANCELLED, 자식 프로세스 남지 않음(`/proc`로 확인). 10초 한도는 테스트 입구로 한도를 줄이고 느린 가짜 git(PATH 앞 임시 스크립트, 테스트 fixture)으로 FAILED "timeout". 16MiB 한도도 가짜 git으로 TOO_LARGE.
  - 보안: TESTING §9의 셸 문자 경로 저장소에서 status 성공·`pwned` 없음. 저장소 설정 `core.fsmonitor`가 표지 파일을 만드는 명령이어도 실행되지 않음. 부모 환경의 `GIT_DIR`이 다른 저장소를 가리켜도 결과는 repo_root 기준.
  - DEV-013: CMakeLists.txt + package.json → {CMAKE, NODE}, 표지 없음 → 빈 목록, 하위 폴더의 표지는 보지 않음.
  - DEV-012: PATH에 가짜 `code` 스크립트(받은 argv를 파일에 씀) → find_editors에 code, open_in_editor("code", 공백 든 절대 경로) → 스크립트가 argv 2개(경로 하나)로 받음. 없는 id → NOT_FOUND. 상대 경로 → INVALID_PATH.
  - 수명: status_async 진행 중 Cancellable 취소와 함께 테스트 종료 → 슬롯 1회(CANCELLED), ASan·TSan 오류 없음.
- 필수 테스트 / 게이트: G1~G6
- 예상 위험 / 차단 조건: WSL Ubuntu-24.04에 git이 없으면 실행 테스트는 NOT_RUN 사유를 기록한다(파서·NOT_SUPPORTED 테스트는 돌아야 한다). 가짜 git·편집기 스크립트는 테스트 임시 디렉터리에만 만든다(테스트 fixture 파일이며 src 셸 금지 규칙과 무관). `dev_testing.hpp`의 형태는 구현 작업이 정한다.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R3-T09 ui 검색·휴지통·이력 화면

- Task ID / 요구사항 ID: R3-T09 / SRC-002, SRC-005~009, SRC-012, TRASH-004, TRASH-007, TRASH-008, TRASH-011, HIS-002, HIS-003, HIS-006, HIS-010, HIS-015의 화면
- 상태: WAITING (루트 DESIGN.md R3 화면 시안 승인 대기)
- 목표: DESIGN 인터페이스 §7 "R3 추가"의 실시간 검색·검색 조건, 휴지통 삭제 시각 열·거르기·다른 위치 복원·충돌 선택, 타임라인(파일·폴더·이전 이름), 이전 이름 버전 되돌리기, 체크포인트 만들기·목록·비교, 바이너리 비교 표시를 만든다. `src/ui/CMakeLists.txt`에 pre 링크(HEX 표시).
- 시각 기준: 사용자가 승인한 루트 DESIGN.md R3 화면(아직 없음). 승인 전에는 착수하지 않는다.
- 제외 범위: 디스크 화면(R3-T10), 미리보기·개발 도구(R3-T11), 내용 일치 줄 표시.
- 기준 브랜치 / SHA: R3-T02~T05, T07 통합 커밋
- 선행 작업: R3-T02, R3-T03, R3-T04, R3-T05, R3-T07, R3 화면 시안 승인
- 허용 파일: `src/ui/**`, `src/main.cpp`, `tests/ui/**`, `scripts/e2e-*.sh`
- 변경 금지: 루트 빌드 파일·check-architecture.sh, 다른 모듈, `src/app_info.*`, docs, harness, `PRODUCT.md`, 루트 `DESIGN.md`, `.impeccable/**`, `docs/design/prototype/**`
- 참조 계약: DESIGN 인터페이스 §7(R2·R3 추가)·§8~§11(R3 추가)·§13, 이벤트 §10, 스레드 §4, ENGINEERING 접근성·보안 §4
- 수용 조건 (Given/When/Then): Xvfb, HOME·XDG 임시 경로.
  - SRC-002: 검색 칸에 한 글자씩 "note" 입력 → 마지막 입력 300ms 뒤 검색 1회(중간 검색은 취소), 칸을 비우면 결과 비움. 정규식 `[` → 칸 옆 오류, 결과 없음.
  - SRC-005~009/012: 조건 입력(이름 방식, 크기, 날짜, 내용)을 합쳐 R3-T02 fixture에서 기대 결과. 내용 건너뜀 수가 완료 줄에 보임.
  - TRASH-007/008: 삭제 시각 열 정렬, 거르기 칸 입력으로 목록이 줄고 개수 표시가 바뀜.
  - TRASH-004/011: 다른 위치로 복원 → 폴더 선택 → 그 위치에 생김. 같은 이름 충돌 → 충돌 대화상자 건너뛰기·둘 다 유지·덮어쓰기, 덮어쓰기는 2단계 확인(첫 확인 Enter는 취소), 덮어쓴 기존 항목이 휴지통 목록에 나타남.
  - HIS-002/015: notes.md → doc.md 이름 변경 뒤 doc.md 선택 → 전체 이력에 이전 이름 표시와 함께 notes.md 버전, 고르면 비교, 되돌리기 → doc.md 내용이 그 버전.
  - HIS-003: 폴더 선택 → 그 아래 이벤트·버전 시간순, 더 보기로 다음 페이지.
  - HIS-006: 체크포인트 만들기(이름 입력, 빈 이름 거부) → 목록, 고르면 그 뒤 바뀐 파일 목록과 파일별 비교, 정리돼 버전이 없으면 문구.
  - HIS-010: 바이너리 두 버전 → 바뀐 바이트·구간 수·첫 차이, 구간 선택 시 양쪽 HEX.
  - 접근성: 새 컨트롤 키보드 조작, accessible name, 빈·로딩·오류 상태. R1·R2 ui-interaction 묶음 전부 통과, `--smoke` 유지.
- 필수 테스트 / 게이트: G1~G7, ui-interaction, `make verify` (+ 실제 Ubuntu 수동 검증 기록)
- 예상 위험 / 차단 조건: 시안이 이 동작 계약과 다르면 구현을 멈추고 Coordinator에 보고한다.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R3-T10 ui 디스크 화면

- Task ID / 요구사항 ID: R3-T10 / DISK-001, DISK-003, DISK-004, DISK-006, DISK-007, DISK-008, DISK-010, DISK-011, DISK-014의 화면
- 상태: WAITING (루트 DESIGN.md R3 화면 시안 승인 대기)
- 목표: DESIGN 인터페이스 §7 "R3 추가"의 디스크 사용량, 분석 진행·취소, 결과 탭(디렉터리 용량, treemap Cairo 그리기, 확장자, 큰 파일·폴더, 빈 파일·폴더, 끊어진 링크), 결과 머리 문구, 행 Enter 이동. MainWindow가 `disk::Analyzer`를 소유하고 종료 순서에 넣는다. `src/ui/CMakeLists.txt`에 disk 링크.
- 시각 기준: 사용자가 승인한 루트 DESIGN.md R3 화면(아직 없음). treemap 색·글자·칸 테두리는 시안이 정한다.
- 제외 범위: 디스크 화면에서 삭제 등 쓰기, sunburst, 결과 저장.
- 기준 브랜치 / SHA: R3-T09 통합 커밋(R3-T06 포함)
- 선행 작업: R3-T06, R3-T09, R3 화면 시안 승인
- 허용 파일: `src/ui/**`, `src/main.cpp`, `tests/ui/**`, `scripts/e2e-*.sh`
- 변경 금지: 루트 빌드 파일·check-architecture.sh, 다른 모듈, `src/app_info.*`, docs, harness, `PRODUCT.md`, 루트 `DESIGN.md`, `.impeccable/**`, `docs/design/prototype/**`
- 참조 계약: DESIGN 인터페이스 §7(R3 추가)·§12, 스레드 §4, ENGINEERING 접근성
- 수용 조건 (Given/When/Then):
  - DISK-001: 현재 폴더 사용량(사용·여유·전체)이 statvfs 값과 같은 숫자로 표시.
  - 분석: R3-T06 fixture 폴더에서 분석 → 진행 표시 → 결과 탭마다 값이 Report와 같음(논리·할당 둘 다), 접근 불가·마운트 경계·하드 링크 1회 문구. 분석 중 취소 → 취소 표시, 폴더 이동해도 앱 응답(NFR-015).
  - DISK-004: treemap 칸 수가 layout_treemap 결과와 같고(accessible 설명 또는 캡처), 칸 클릭·Enter로 내려가고 Backspace(또는 시안의 키)로 올라옴, 방향키로 칸 이동, 포커스 칸의 이름·크기를 accessible 설명으로.
  - 큰 파일·빈 폴더·끊어진 링크 행 Enter → 그 위치로 이동하고 선택.
  - 종료 (E10): 분석 중 창 닫기 → 스레드 §4 순서, ASan 누수 없음. R1·R2·R3-T09 ui-interaction 묶음 전부 통과.
- 필수 테스트 / 게이트: G1~G7, ui-interaction, `make verify` (+ 실제 Ubuntu 수동 검증: treemap 캡처, 큰 홈 폴더 분석 시간)
- 예상 위험 / 차단 조건: 큰 결과 표는 `Gtk::TreeView`로. Cairo 그리기는 칸이 많으면 느릴 수 있어 min_area로 줄인다.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R3-T11 ui 미리보기·개발 도구 화면

- Task ID / 요구사항 ID: R3-T11 / PRE-004, PRE-009, PRE-010, PRE-015, DEV-004, DEV-005, DEV-006, DEV-008, DEV-012, DEV-013의 화면
- 상태: WAITING (루트 DESIGN.md R3 화면 시안 승인 대기)
- 목표: DESIGN 인터페이스 §7 "R3 추가"의 미리보기 보기 선택(이미지·CSV·텍스트·HEX), 이미지 크기 제한, HEX 페이지, Quick Look 창, Git 브랜치 표시·상태 열·로그·파일 로그, 자동 상태 조회 조건(현재 uid 소유 저장소), 프로젝트 칩, 편집기로 열기 메뉴. `src/ui/CMakeLists.txt`에 dev 링크.
- 시각 기준: 사용자가 승인한 루트 DESIGN.md R3 화면(아직 없음).
- 제외 범위: 코드 강조·압축 탐색(R3-T12), PDF·오디오·동영상, 터미널, git 쓰기 명령.
- 기준 브랜치 / SHA: R3-T10 통합 커밋(R3-T07, R3-T08 포함)
- 선행 작업: R3-T07, R3-T08, R3-T10, R3 화면 시안 승인
- 허용 파일: `src/ui/**`, `src/main.cpp`, `tests/ui/**`, `scripts/e2e-*.sh`
- 변경 금지: 루트 빌드 파일·check-architecture.sh, 다른 모듈, `src/app_info.*`, docs, harness, `PRODUCT.md`, 루트 `DESIGN.md`, `.impeccable/**`, `docs/design/prototype/**`
- 참조 계약: DESIGN 인터페이스 §7(R3 추가)·§9·§13·§14, 이벤트 §10(R3), 스레드 §2·§4, ENGINEERING 접근성·보안, ADR-0010
- 수용 조건 (Given/When/Then):
  - PRE-004: PNG·JPEG 미리보기 표시(창에 맞춰 축소). 33MiB 파일·9000×100 이미지 → 크기 한도 문구, 디코드 안 함. 깨진 PNG → 오류 문구, critical 없음.
  - PRE-009: data.csv → 표, 형식 오류 줄·잘림 문구, data.tsv → 탭 구분. 비 UTF-8 csv → HEX로.
  - PRE-010: 바이너리 → HEX 첫 페이지, 다음 페이지·오프셋 이동, 내용이 `pre::format_hex`와 같음.
  - PRE-015: 목록에서 Space → Quick Look 창, ↑/↓로 바뀜, Space·Esc로 닫고 포커스가 목록으로. 선택을 빠르게 바꾸면 마지막 파일만 보임.
  - DEV-004/006: 저장소 하위 폴더로 이동 → 브랜치 이름·ahead/behind 표시, 저장소 밖 → 숨김.
  - DEV-005: 수정·추가·추적 안 함 파일에 상태 열 글자 기호, 외부에서 파일 수정 → 1초 안 상태 갱신(소유 저장소). 소유자가 다른 저장소(테스트 입구로 uid 비교 대체)면 자동 조회 없이 버튼으로만.
  - DEV-008: 로그 목록, 파일 로그. git 없음(PATH 비움) → 비활성 표시와 NOT_SUPPORTED 문구, 다른 기능 정상.
  - DEV-013: CMake·Node 표지 폴더 → 칩 2개. DEV-012: 가짜 `code`가 PATH에 있으면 메뉴에 보이고 고르면 그 폴더 경로로 실행(R3-T08의 argv 기록 스크립트 재사용).
  - 접근성·종료: 새 컨트롤 키보드·accessible name, git 실행 중 창 닫기 → 자식 프로세스 남지 않음. R1·R2·R3-T09·T10 ui-interaction 묶음 전부 통과.
- 필수 테스트 / 게이트: G1~G7, ui-interaction, `make verify` (+ 실제 Ubuntu 수동 검증: 실제 저장소 상태 표시, VS Code 열기)
- 예상 위험 / 차단 조건: Space 키가 R1 목록의 다른 동작(타이핑 검색 등)과 겹치면 Coordinator에 보고한다. Pixbuf 디코드는 GIO 작업 스레드에서 한다.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R3-T12 libarchive·GtkSourceView (선택)

- Task ID / 요구사항 ID: R3-T12 / PRE-014(압축 탐색), docx·odt 내부 텍스트 비교(HIS-008 확장), PRE-002(코드 강조)
- 상태: 대체됨 → R4-B(R4-T10~T12, 2026-12-01 R4 계약). 아래는 기록용이다
- 목표: R3 기본 범위가 끝나고 여유가 있을 때만 한다. 착수 전에 (1) 사용자 결정과 WSL Ubuntu-24.04·22.04의 libarchive-dev, libgtksourceview-4-dev 설치 확인, (2) Coordinator가 ARCHITECTURE §1·§3·§6, DESIGN 인터페이스(아카이브 목록·읽기 API, SRS ARC 공통 계약의 경로 탈출 차단), ADR(새 ADR 또는 ADR-0010 보완), TESTING을 먼저 쓴다. 그 전에는 READY로 올리지 않는다.
- 제외 범위: 압축 해제·생성(ARC 기능), 아카이브 쓰기.
- 허용 파일 / 수용 조건 / 게이트: 계약 작성 때 정한다.
- 예상 위험 / 차단 조건: 새 패키지라 R3 "새 패키지 없음" 결정의 예외다. 악성 아카이브(E08) 검증이 필수다.

## R4 공통 (2026-12-01)

- 범위는 사용자 결정(추천안 위임, PROGRESS 결정 기록 "R4 범위")과 docs/PRD.md §3. R4-A는 새 패키지 없음, R4-B는 선택 의존성(사용자 설치 뒤)이다. 계약은 DESIGN 인터페이스 §7·§8·§10·§11·§12 "R4 추가", §15 automation·§16 arc, 이벤트 §10 R4 항목, 스레드·메모리·데이터 모델 R4 항목, DB §10 v3·§11 index.db, ADR-0011, 테스트 규칙은 TESTING §10.
- 모든 파일 테스트는 임시 디렉터리 안, HOME·XDG_*는 임시 경로. his·search 테스트는 `data_dir`도 임시 경로. 휴지통이 걸리는 테스트(스냅샷 복원의 추가 항목, 중복 휴지통, trash 정책)는 XDG_DATA_HOME을 임시 경로로 둔다.
- R4 화면 시안: 루트 DESIGN.md "R4 화면" 절(2026-12-01 Coordinator가 사용자 위임으로 추천안 채택, 이 계약 커밋). ui 작업은 선행 모듈 작업이 병합되면 READY로 올린다. 시안과 동작 계약이 다르면 구현을 멈추고 Coordinator에 보고한다. 에이전트는 루트 DESIGN.md, PRODUCT.md, `.impeccable/`, `docs/design/prototype/`을 수정하지 않는다.
- R4-B 작업은 선택 패키지가 없는 구성(`make minimal`)과 있는 구성(`make verify`) 둘 다 0이어야 완료다(TESTING §10). 게이트 표기는 R3 공통과 같다. 병합 전 `make verify`.

## R4-T00 R4-A 빌드 기반

- Task ID / 요구사항 ID: R4-T00 / R4 모듈 빌드·의존 검사 (ARCHITECTURE §1·§3·§6, ADR-0011 결정 2·6)
- 상태: READY
- 목표: 루트 CMake의 src·tests 모듈 목록에 `automation`을 더한다(`... disk pre dev automation ui`, 디렉터리가 있을 때만 add_subdirectory 유지). 새 `pkg_check_modules`는 없다. check-architecture.sh의 SQLite 규칙을 "src/his와 src/search만"으로 넓히고, ARCHITECTURE §1의 automation 행(금지: GTK, sigc++ 신호, mon, nav, dash, his, diff, search, trash, disk, pre, dev, arc, ui, SQLite)을 더하고, 기존 모듈 행의 금지 목록에 `automation/`, `arc/`를 더한다(ui만 허용). arc 행(R4-B)은 R4-T10이 더한다.
- 제외 범위: 모듈 구현, 각 모듈 CMakeLists.txt(모듈 작업 소유), 선택 의존성(R4-T10), ui 링크.
- 기준 브랜치 / SHA: semicolon213/design-and-r0 @ R4 계약 커밋
- 선행 작업: R4 계약 (완료)
- 허용 파일: `CMakeLists.txt`(루트), `scripts/check-architecture.sh`, `tests/test_architecture.cpp`, `tests/integration/CMakeLists.txt`(필요할 때만)
- 변경 금지: `src/**`, 모듈 테스트, `tests/support/**`, `Makefile`, `CMakePresets.json`, docs, harness, 디자인 파일
- 참조 계약: ARCHITECTURE §1~§4·§6, ADR-0004, ADR-0010, ADR-0011, TESTING §10
- 수용 조건 (Given/When/Then):
  - Given 현재 트리(automation 디렉터리 없음), When `make build test architecture`, Then 0이고 기존 테스트 전부 통과.
  - Given 임시 사본에서 src/search가 `sqlite3.h` include, When check-architecture.sh, Then 0. src/disk·src/trash·src/automation이 `sqlite3.h` → 각각 비0.
  - 임시 사본의 src/automation이 `gtkmm.h`, `search/search.hpp`, `his/his.hpp`, `mon/mon.hpp` include → 각각 비0. src/automation의 `fs/fs.hpp`·`job/job.hpp` → 0. src/his·src/search가 `automation/automation.hpp` 또는 `arc/arc.hpp` → 비0. src/ui의 `automation/automation.hpp` → 0(test_architecture.cpp 사례로 추가).
  - 임시 사본에 최소 `src/automation/CMakeLists.txt`(`filescope_automation` 정적 라이브러리, 빈 cpp)를 두면 configure가 그 모듈을 포함한다.
- 필수 테스트 / 게이트: G1, G2, G4, G5, `make verify`
- 예상 위험 / 차단 조건: R3 셸 실행 금지 규칙과 겹치는 부분은 바꾸지 않는다.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R4-T01 search 색인·FTS5·이벤트 동기화

- Task ID / 요구사항 ID: R4-T01 / SRC-013, SRC-014, SRC-015, SRS 검색 공통 계약(인덱스 지연 표시)
- 상태: READY (병합은 R4-T00 뒤. SQLite include가 R4-T00 규칙 전에는 architecture 검사에 걸린다)
- 목표: DESIGN 인터페이스 §10 "R4 추가"의 `search::Index`(열기·스키마·FTS5 trigram 확인, 색인 스레드, add_root·remove_root·roots·set_watched·apply_events·query_async, signal_root_changed, shutdown)와 `is_index_excluded`, DB §11 index.db를 구현한다. `src/search/CMakeLists.txt`에 `PkgConfig::SQLITE3` 링크. 기존 `Searcher` 동작은 그대로.
- 제외 범위: 감시 루트 자동 색인(사용자가 켠 루트만), 색인 질의의 정규식·glob, 일치 줄·문맥(SRC-017), 조건 저장(SRC-016), 화면(R4-T06).
- 기준 브랜치 / SHA: semicolon213/design-and-r0 @ R4 계약 커밋
- 선행 작업: R4 계약 (완료). 병합은 R4-T00 뒤
- 허용 파일: `src/search/**`(search.hpp 공개 선언은 DESIGN §10 R4 추가 그대로, `search_testing.hpp` 입구 추가 허용), `tests/search/**`, `tests/integration/test_search_*.cpp`
- 변경 금지: 루트 빌드 파일·scripts, `tests/support/**`, 다른 모듈(his 포함), docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §10(R2·R3·R4 추가), 이벤트 §10(R4), 스레드 §1~§5(R4), 메모리 §4(R4), DB §1·§2·§3(접두사 범위)·§8·§11, ADR-0010 결정 4, ADR-0011 결정 2, SRS 검색 공통 계약, TESTING §10
- 수용 조건 (Given/When/Then): data_dir·HOME·XDG는 임시 경로, LC_ALL=C.UTF-8.
  - 열기: 새 data_dir → index.db 0600, 디렉터리 0700, user_version 1, 표 셋. 손상 fixture(앞 100바이트 덮어씀)·user_version 2 fixture → 지우고 새로 만들어 성공(roots 비어 있음). `search_testing.hpp` 실패 주입으로 FTS5 생성 실패 → NOT_SUPPORTED, index.db 남지 않음.
  - SRC-013: 루트 아래 파일 1천 개(이름 `report-<n>.md`·`메모-<n>.txt` 섞음, 숨김 디렉터리 하나)를 add_root → READY 신호 뒤 query(text "REPORT-1") → 이름에 casefold 일치하는 파일만, show_hidden=false면 숨김 아래 없음. 확장자·크기·날짜 조건이 R3 Searcher와 같은 결과(같은 fixture, 같은 조건으로 두 경로 비교). max_results 10 → 10개와 truncated.
  - SRC-014: "파일시스템 확장 과제"가 든 UTF-8 파일, NUL 포함 파일, 비 UTF-8 파일, 1MiB 초과 파일 → content "시스템" → 첫 파일만. content "Hello"는 "say HELLO"를 찾음(대소문자 무시). content "ab"(2글자) → FAILED. 큰따옴표·별표·OR처럼 FTS 연산자 문자가 든 질의 → 크래시·SQL 오류 없이 그 글자열을 부분 문자열로 찾음.
  - SRC-015: 실제 `mon::Watcher`를 ui 순서(record_events와 같은 자리)로 잇고 → 새 파일 만들기·내용 수정·이름 변경·삭제·디렉터리 `mv` 뒤 각각 2초 안에 질의 결과가 맞음(이전 이름 없음, 새 이름 있음, 바뀐 내용으로 찾힘). 합성 OVERFLOW(mon_testing) → 루트 STALE, RESYNC_DONE 뒤 재탐색으로 READY, 그 사이 바뀐 파일이 반영됨. set_watched(false) → STALE, 감시 없이 바꾼 파일은 set_watched(true) 재탐색 뒤 반영(크기·mtime 같은 파일은 본문을 다시 읽지 않음: 테스트 입구 카운터).
  - 지연 표시: 이벤트 직후(sync_delay 안) 질의 → pending ≥ 1, stale은 루트 상태를 따름.
  - 겹침: 색인 루트 R의 하위 R/a를 add_root → EXISTS. remove_root(R) → 그 루트 항목 0, 질의 FAILED(루트 밖).
  - 제외: `.git/`, `node_modules/`, `.env`, `id_rsa`, data_dir 아래 파일은 색인 항목이 없다. `is_index_excluded`가 DB §8 표 사례에서 his 테스트와 같은 결과(같은 사례 목록을 두 테스트에 둔다).
  - 한도: 테스트 입구로 max_docs 100 → 101번째부터 색인 안 함, 루트 LIMITED. max_total_body_bytes 작게 → 그 뒤 파일은 이름으로만 찾힘, LIMITED.
  - 수명 (E10): 1만 파일 순회 중 질의·apply_events·remove_root를 섞다가 shutdown → 반환 후 슬롯·신호 없음, ASan·TSan 오류 없음.
  - R2·R3 search 테스트 전부 통과.
- 필수 테스트 / 게이트: G1~G6, G8(1만·10만 파일 첫 색인 시간, index.db 크기, 이름·본문 질의 시간 기록)
- 예상 위험 / 차단 조건: trigram 색인은 본문의 몇 배 크기가 될 수 있다(G8 기록, E-19). SQLite 접기와 `Glib::ustring::casefold` 차이는 판정하지 않는다(DESIGN §10 R4). WSL /tmp는 ext4라 실제 Ubuntu와 같다.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R4-T02 his 디렉터리 스냅샷·복원 (DB v3)

- Task ID / 요구사항 ID: R4-T02 / HIS-013, HIS-014, NFR-014(migration·스냅샷 중 강제 종료)
- 상태: READY
- 목표: DB §10 스키마 v3 migration, DESIGN 인터페이스 §8 "R4 추가"의 Limits 필드, create/list/delete_dir_snapshot_async, plan_dir_restore_async, restore_dir_async, DB §6·§7 R4 항목(스냅샷 정리, ref_count 재계산에 스냅샷 항목 포함, 블롭 사라짐 처리)을 구현한다.
- 제외 범위: 스냅샷 자동 생성·예약, 링크·권한·소유자 복원, 스냅샷끼리 비교 화면, 화면(R4-T06).
- 기준 브랜치 / SHA: semicolon213/design-and-r0 @ R4 계약 커밋
- 선행 작업: R4 계약 (완료)
- 허용 파일: `src/his/**`, `tests/his/**`, `tests/integration/test_his_*.cpp`
- 변경 금지: 루트 빌드 파일·scripts, `tests/support/**`, 다른 모듈(fs 공개 헤더 포함), docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §3(install_file, create_dir, trash)·§8(R2·R3·R4 추가), 이벤트 §10, 스레드 §1~§5, 메모리 §4(R4), DB §3~§10, ADR-0009, ADR-0010 결정 4, ADR-0011 결정 3, SRS 이력 공통 계약, TESTING §8·§9·§10
- 수용 조건 (Given/When/Then): HOME·XDG_DATA_HOME·data_dir는 임시 경로.
  - migration: TESTING §10 v2→v3 항목 전부(v2 fixture, 기존 행 불변, v4 거부, 트랜잭션 중 `_exit` 뒤 재시도). 새 DB는 v0→v1→v2→v3를 거쳐 user_version 3.
  - HIS-013: Given root/a.txt "1", root/d/b.txt "2", root/empty/, root/.git/config, root/.env, 9MiB 파일, 링크, When create_dir_snapshot_async(root, "전"), Then files 2(a·b), dirs 2(d, empty), not_stored 4(.git 디렉터리, .env, 9MiB, 링크), 블롭은 a·b 내용 둘, list에 1개. label 빈 문자열·201바이트·비 UTF-8 → FAILED. 같은 root 21번째 → 가장 오래된 것 삭제, 그 블롭 ref_count 감소.
  - 한도: 테스트 입구로 snapshot_max_files 3 → TOO_LARGE, 스냅샷 행 없음, 이번에 새로 쓴 블롭 파일 없음(이미 있던 블롭은 그대로).
  - HIS-014 계획: 스냅샷 뒤 a.txt를 "x"로 바꾸고, d/b.txt 지우고, empty/ 지우고, new.txt 만들고, extra/ 디렉터리(파일 2개) 만들고, .env 지움 → plan(trash_extra=false): RESTORE a.txt·d/b.txt, CREATE_DIR empty, TRASH_EXTRA 없음, .env는 UNRESTORABLE. plan(trash_extra=true): 위 + TRASH_EXTRA new.txt, extra(디렉터리 하나로), .git·9MiB 파일·링크는 어디에도 TRASH_EXTRA가 아님. 계획은 파일을 바꾸지 않는다(전후 트리 바이트 비교).
  - HIS-014 실행: restore_dir_async(NONE) → NOT_CONFIRMED, 트리 불변. CONFIRMED(trash_extra=true) → a.txt "1"(그 전 "x"는 PRE_RESTORE 버전으로 남음), d/b.txt "2", empty/ 있음, new.txt·extra/는 임시 휴지통에 있음(영구 삭제 없음), restored 2·created_dirs 1·trashed 2. 지금 a.txt 자리가 디렉터리로 바뀐 경우 → UNRESTORABLE, 그 디렉터리 불변.
  - 실패 계속: 권한 000 디렉터리 안 파일 복원 실패(root면 skip) → failed 1, 나머지 복원. 보호 경로 root(`/usr`) → 계획은 되지만 실행 항목이 PROTECTED_PATH로 failed, 쓰기 시도 없음.
  - 성질: 무작위 트리 변형 50회에서 stored = 0 항목과 그 아래 경로는 어떤 계획에서도 TRASH_EXTRA가 아니다. 복원 실행 뒤 다시 계획하면 RESTORE·CREATE_DIR·TRASH_EXTRA가 0(trash_extra=true, 실패 없을 때).
  - 블롭 공유: 스냅샷이 쓰는 블롭은 경로별 버전 한도 정리 뒤에도 남는다. 스냅샷 삭제 뒤 참조가 0이면 파일이 지워진다. ref_count 재계산(DB §7)이 버전 + 스냅샷 항목 합과 같다. 블롭 파일을 외부에서 지운 뒤 다시 열기 → 그 항목 stored 0, 계획에서 UNRESTORABLE.
  - 강제 종료(NFR-014): 스냅샷 만들기 도중(블롭 쓰기 뒤 COMMIT 전) SIGKILL 20회 → integrity_check ok, 불변식, orphan 없음, 스냅샷 행 없음.
  - 수명 (E10): 2천 파일 스냅샷·복원 중 record_events·load_history와 shutdown → 반환 후 슬롯 없음, 복원은 항목 사이에서 멈춤, ASan·TSan 오류 없음.
  - R2·R3 his 테스트 전부 통과.
- 필수 테스트 / 게이트: G1~G6, G8(2천·2만 파일 스냅샷 만들기·계획 시간 기록)
- 예상 위험 / 차단 조건: 복원 중 쓰기는 mon 이벤트로 돌아와 AUTO 버전을 만든다(정상, 이벤트 §10). 계획 비교에서 모든 파일을 읽어 해시하므로 큰 트리는 느리다(2만 파일 한도, G8 기록).
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R4-T03 trash 자동 정리·용량 제한·보호

- Task ID / 요구사항 ID: R4-T03 / TRASH-009, TRASH-010, TRASH-012, SRS 설정 공통 계약(trash.ini 원자 저장·안전 기본값)
- 상태: READY
- 목표: DESIGN 인터페이스 §11 "R4 추가"의 `Item::is_protected`, Policy·Settings, `settings_path`·`load_settings`·`save_settings`·`set_protected`, `plan_cleanup`(순수), `cleanup`(job), R2 `empty`의 보호 항목 제외를 구현한다.
- 제외 범위: 다른 마운트 휴지통(E-13), 정리 시점 결정(ui, R4-T06), 화면.
- 기준 브랜치 / SHA: semicolon213/design-and-r0 @ R4 계약 커밋
- 선행 작업: R4 계약 (완료)
- 허용 파일: `src/trash/**`, `tests/trash/**`, `tests/integration/test_trash_*.cpp`
- 변경 금지: 루트 빌드 파일·scripts, `tests/support/**`, 다른 모듈(fs 포함), docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §2·§3·§11(R2·R3·R4 추가), 메모리 §4(R4), SRS 휴지통·설정 공통 계약, ENGINEERING 보안 §4, ADR-0011 결정 4, TESTING §10
- 수용 조건 (Given/When/Then): HOME·XDG_DATA_HOME·XDG_CONFIG_HOME은 임시 경로. 나이는 `.trashinfo` DeletionDate를 직접 써서 만든다.
  - plan_cleanup(순수): 나이 40·20·10일 항목, max_age 30 → 40일 것만. 용량 3GiB·2GiB·1GiB(오래된 순, 크기 값만 넣음), max_total 4GiB → 가장 오래된 3GiB 하나. 보호된 40일 항목 → 나이·용량 모두에서 빠짐(합계에는 들어가 다음 오래된 것을 지움). deleted_at_us 없는 항목 → 나이 조건에서 빠지고 용량 조건에서는 가장 먼저. 두 조건 모두 꺼짐 → 빈 결과.
  - TRASH-009/010 cleanup: NONE → 제출 전 NOT_CONFIRMED. 두 조건 꺼진 policy → 제출 전 FAILED. CONFIRMED → 계획대로 files/·info/에서 사라지고 ItemResult ok, 나머지·보호 항목 남음. 디렉터리 항목 크기는 하위 정규 파일 합(링크 미추적). 실행 중 취소 → CANCELLED, 지운 것만 사라짐.
  - TRASH-012: set_protected(id, true) → trash.ini에 저장, list_async의 is_protected true. empty(CONFIRMED) → 보호 항목만 남고 ItemResult skipped. delete_items로 보호 항목을 고르면 지워짐. 없는 id → NOT_FOUND. 같은 id가 다른 DeletionDate로 다시 생기면 보호가 아님.
  - 설정: 파일 없음 → 기본값(둘 다 꺼짐, 30일, 5GiB). 깨진 값(max_age_days=-3, max_total_bytes=abc, 범위 밖) → 그 키만 기본값, warning 있음. save_settings 범위 밖 → FAILED, 파일 불변. 저장 도중 실패(테스트 입구로 rename 실패) → 기존 파일 불변. 파일 모드 0600.
  - R2·R3 trash 테스트 전부 통과(R2 empty 테스트는 보호 항목이 없을 때 결과가 같다).
- 필수 테스트 / 게이트: G1~G6
- 예상 위험 / 차단 조건: `empty` 동작 변경(보호 항목 제외)은 R4에서 정한 것이다. 기존 테스트가 이 때문에 깨지면 Coordinator에 보고한다(기존 테스트를 고치지 않는다).
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R4-T04 disk 파티션·중복

- Task ID / 요구사항 ID: R4-T04 / DISK-002, DISK-012, SRS 디스크 공통 계약
- 상태: READY
- 목표: DESIGN 인터페이스 §12 "R4 추가"의 `parse_mountinfo`(순수), `list_partitions`, `DuplicateFinder`(worker 1개, 3단계 해시, progress 10Hz, done 1회)를 구현한다. 해시는 his와 같은 `Glib::Checksum`(SHA-256).
- 제외 범위: 유사 이미지(DISK-013), 중복 삭제(ui가 fs::trash_many로, R4-T07), inode·I/O 통계(DISK-018/019), 화면.
- 기준 브랜치 / SHA: semicolon213/design-and-r0 @ R4 계약 커밋
- 선행 작업: R4 계약 (완료)
- 허용 파일: `src/disk/**`, `tests/disk/**`(골든 `tests/disk/golden/**` 포함), `tests/integration/test_disk_*.cpp`
- 변경 금지: 루트 빌드 파일·scripts, `tests/support/**`, 다른 모듈, docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §12(R3·R4 추가), 스레드 §1~§5(R4), 메모리 §4(R4), SRS 디스크 공통 계약, ADR-0010 결정 4, ADR-0011 결정 5, TESTING §9·§10
- 수용 조건 (Given/When/Then):
  - DISK-002 파서: TESTING §10 mountinfo 골든 전부 사람이 쓴 expected와 같음. `\040` → 공백, 선택 필드 0개·2개, `-` 뒤 fs_type·source, ro 옵션, 깨진 줄 → skipped_lines.
  - DISK-002 목록: 실제 `/proc/self/mountinfo`로 list_partitions → `/`를 mount_point로 하는 항목이 있고 그 usage가 `disk::usage("/")`와 같다. include_virtual=false면 proc·sysfs가 없다. REMOTE 판정 사례(fuse.sshfs, nfs4 → REMOTE, fuseblk → DEVICE)는 골든 텍스트를 입력으로 하는 테스트 입구로 확인(실제 원격 마운트는 NOT_RUN).
  - DISK-012: TESTING §10 중복 fixture → 같은 내용 3개가 한 묶음(paths 3, wasted = size × 2), 같은 크기 다른 내용은 묶음 없음, 앞 64KiB가 같고 끝만 다른 파일은 묶음 없음(둘 다 전체 해시까지 감), 하드 링크 쌍은 묶음 없음(hardlinks_skipped 1), 0바이트 제외, min_size 4096이면 작은 중복은 없음. sha256은 테스트가 직접 계산한 값과 같다.
  - 바뀜: 해시 중 테스트 훅이 파일을 고침 → 그 파일 제외, changed_during_scan 1, 크래시 없음.
  - 순회 오류·마운트: R3-T06과 같은 규칙(권한 000 → denied, `disk_testing.hpp` st_dev 덮어쓰기 → 들어가지 않음, 링크 루프 끝남).
  - 취소·수명: 1만 파일 해시 중 cancel → 1초 안 CANCELLED 1회, 진행 중 start → 이전 CANCELLED 먼저, 소멸 → 신호 없음, ASan·TSan 오류 없음. progress 초당 10회 이하, stage가 COLLECT → PARTIAL_HASH → FULL_HASH 순서.
  - R3 disk 테스트 전부 통과.
- 필수 테스트 / 게이트: G1~G6, G8(1만 파일 중복 찾기 시간, 같은 크기 묶음 비율 기록)
- 예상 위험 / 차단 조건: WSL의 `/proc/self/mountinfo`에는 drvfs(9p)·tmpfs가 많다. 판정 테스트는 골든으로 하고 실제 목록은 `/` 존재만 본다.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R4-T05 automation 정리 규칙

- Task ID / 요구사항 ID: R4-T05 / AUTO-004, AUTO-008, SRS 자동화 공통 계약(기본 비활성, dry-run, 반복 제한, 작업별 승인, 자동 영구 삭제 금지)
- 상태: READY (병합은 R4-T00 뒤. 모듈 목록에 automation이 들어가야 빌드된다)
- 목표: `src/automation`을 DESIGN 인터페이스 §15대로 만든다: `default_rules`, `plan`, `apply`, `src/automation/CMakeLists.txt`(`filescope_automation`, core·job·fs·glibmm).
- 제외 범위: 규칙 저장(AUTO-001), 트리거(AUTO-002/003), 파일명·크기·복합 조건(AUTO-005~007), 복사·이름 변경·압축·태그·알림·스크립트(AUTO-009~014), 시뮬레이션 화면(AUTO-015는 공통 계약 dry-run으로만), 이력(AUTO-016), 화면(R4-T07).
- 기준 브랜치 / SHA: semicolon213/design-and-r0 @ R4 계약 커밋
- 선행 작업: R4 계약 (완료). 병합은 R4-T00 뒤
- 허용 파일: `src/automation/**`, `tests/automation/**`, `tests/integration/test_automation_*.cpp`
- 변경 금지: 루트 빌드 파일·scripts, `tests/support/**`, 다른 모듈(fs·job 공개 헤더 포함), docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §2·§3·§12(확장자 규칙)·§15, ADR-0011 결정 6, SRS 자동화·파일 작업 공통 계약, TESTING §10
- 수용 조건 (Given/When/Then):
  - AUTO-004 plan: 후보 a.PNG, b.jpg, c.pdf, d(확장자 없음), .hidden.png, sub/(디렉터리), link.png(링크), Images/x.png(이미 대상 안) + default_rules(dir) → a·b → Images, c → Documents, d unmatched, .hidden.png skipped_hidden, sub·link skipped_not_regular, Images/x.png skipped_in_target. `a.TAR.GZ`는 "gz" 규칙(압축)에 맞음. 규칙 순서: png가 두 규칙에 있으면 앞 규칙.
  - 검증: 규칙 0개, 확장자 "", ".png", "a/b", 17바이트 확장자, 상대 target_dir, max_moves 0·5001 → FAILED. max_moves 2와 맞는 후보 3개 → moves 2, truncated.
  - create_dirs: 없는 Images → create_dirs에 있음, 이미 있으면 없음. plan은 파일을 바꾸지 않는다(전후 트리 비교).
  - AUTO-008 apply: 임시 디렉터리에서 실제 JobQueue → Images·Documents가 만들어지고 파일이 옮겨짐, 대상마다 작업 1개. 대상에 같은 이름 → SKIP이면 그 항목 skipped·원본 그대로, KEEP_BOTH면 `a (1).png`. OVERWRITE → 제출 전 FAILED, 파일 불변. target_dir 부모 없음 → 그 규칙 이동만 NOT_FOUND로 빠지고 나머지 제출.
  - 영구 삭제 없음: apply 어떤 경로에서도 정규 파일 수가 줄지 않는다(이동 전후 전체 정규 파일 수 같음).
- 필수 테스트 / 게이트: G1, G2, G3, G4, G5
- 예상 위험 / 차단 조건: 확장자 판정을 disk 내부 함수에서 가져오면 모듈 의존이 생긴다(automation → disk 금지). 같은 규칙을 automation 안에 짧게 다시 쓰고 TESTING §10의 같은 사례로 맞춘다.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R4-T06 ui 색인 검색·스냅샷·휴지통 정책 화면

- Task ID / 요구사항 ID: R4-T06 / SRC-013, SRC-014, SRC-015, HIS-013, HIS-014, TRASH-009, TRASH-010, TRASH-012의 화면
- 상태: BLOCKED (선행 모듈 R4-T01·T02·T03 병합 대기. 화면 시안은 이 계약 커밋에서 추천안 채택)
- 목표: DESIGN 인터페이스 §7 "R4 추가"의 색인 켜기·끄기, 검색의 색인 사용·지연 표시, 색인 루트 상태, 이벤트 §10 R4 연결(apply_events·set_watched), 디렉터리 스냅샷 만들기·목록·복원 미리보기·2단계 확인 복원, 휴지통 정리 설정·자동 정리 시점·보호 표시를 만든다. MainWindow가 `search::Index`를 소유하고 종료 순서(스레드 §4 R4)에 넣는다.
- 시각 기준: 루트 DESIGN.md "R4 화면 공통", "R4 색인 검색", "R4 디렉터리 스냅샷", "R4 휴지통 정리·보호" 절(2026-12-01 추천안 채택).
- 제외 범위: 파티션·중복·정리 규칙(R4-T07), R4-B 기능.
- 기준 브랜치 / SHA: R4-T01~T03 통합 커밋
- 선행 작업: R4-T01, R4-T02, R4-T03, R3-T11(병합됨, 035ab31)
- 허용 파일: `src/ui/**`, `src/main.cpp`, `tests/ui/**`, `scripts/e2e-*.sh`
- 변경 금지: 루트 빌드 파일·check-architecture.sh, 다른 모듈, `src/app_info.*`, docs, harness, `PRODUCT.md`, 루트 `DESIGN.md`, `.impeccable/**`, `docs/design/prototype/**`
- 참조 계약: DESIGN 인터페이스 §7(R2·R3·R4 추가)·§8·§10·§11(R4 추가), 이벤트 §10(R4), 스레드 §4, ENGINEERING 접근성·보안 §4
- 수용 조건 (Given/When/Then): Xvfb, HOME·XDG 임시 경로.
  - SRC-013/014: 감시 루트 사이드바 메뉴 "이 폴더 색인하기" → 루트 줄에 진행 → 준비됨. 검색 칸 "report" → 결과 띠에 "색인" 표시, 결과가 같은 조건의 R3 순회 검색과 같다. 내용 조건 "시스템" → 색인으로 찾음. 내용 2글자·정규식 → 색인 표시 없이 R3 검색.
  - SRC-015: 외부에서 파일 만들기 → 2초 안 같은 검색을 다시 하면 결과에 있음. 감시 중지 → 루트 줄 "오래됨"과 결과 띠 "색인이 오래됐을 수 있습니다". 이벤트 직후 검색 → "반영 대기 N개".
  - Index 열기 실패(테스트 입구로 NOT_SUPPORTED) → 색인 메뉴가 없고 R3 검색 정상.
  - HIS-013: 폴더 우클릭 "스냅샷 만들기…" → 메모 입력(빈 메모 거부) → 목록에 1개, 토스트.
  - HIS-014: 파일 하나 바꾸고 하나 지운 뒤 스냅샷 고르기 → 미리보기 "되돌릴 파일 2", [복원…] → 2단계 확인(첫 Enter는 돌아가기) → 두 파일이 스냅샷 내용. "추가 항목 휴지통으로" 켜면 미리보기에 휴지통 수가 나타나고 실행 뒤 휴지통 목록에 그 항목.
  - TRASH-009/010: [정리 설정…]에서 자동 정리 켜기 → 영구 삭제 확인 상자(기본 포커스 취소) → 확인 뒤 저장(trash.ini). 테스트 입구로 정리 시점을 당겨 → 40일 된 항목이 사라지고 토스트. 용량 제한도 같은 방식.
  - TRASH-012: 항목 우클릭 "보호" → 자물쇠 표시, 비우기 확인 문구에 "보호 항목 1개는 남습니다", 비운 뒤 그 항목만 남음.
  - 종료 (E10): 색인 순회 중·스냅샷 복원 중 창 닫기 → 스레드 §4 순서, ASan 누수 없음. 새 컨트롤 키보드·accessible name. R1~R3 ui-interaction 묶음 전부 통과, `--smoke` 유지.
- 필수 테스트 / 게이트: G1~G7, ui-interaction, `make verify` (+ 실제 Ubuntu 수동 검증: 홈 하위 폴더 색인 시간과 검색, 스냅샷 복원)
- 예상 위험 / 차단 조건: 검색 화면이 두 경로(Index, Searcher)를 갖게 된다. 결과 행·띠 모양은 같게 하고 다른 것은 "색인" 표시뿐이다.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R4-T07 ui 파티션·중복·정리 규칙 화면

- Task ID / 요구사항 ID: R4-T07 / DISK-002, DISK-012, AUTO-004, AUTO-008의 화면
- 상태: BLOCKED (선행 R4-T04·T05·T06 병합 대기)
- 목표: DESIGN 인터페이스 §7 "R4 추가"의 디스크 화면 [모든 파티션 ▾] 표, [중복] 결과 탭(찾기·진행·취소·묶음 트리·휴지통 보내기와 묶음당 하나 남기기 규칙), 정리 규칙 대화상자(기본 규칙 편집, 하위 폴더 포함, 미리보기, 충돌 수, 이동)를 만든다. MainWindow가 `disk::DuplicateFinder`를 소유한다. `src/ui/CMakeLists.txt`에 automation 링크.
- 시각 기준: 루트 DESIGN.md "R4 디스크: 파티션·중복", "R4 정리 규칙" 절(2026-12-01 추천안 채택).
- 제외 범위: 규칙 저장, 중복 영구 삭제, R4-B 기능.
- 기준 브랜치 / SHA: R4-T06 통합 커밋(R4-T04, R4-T05 포함)
- 선행 작업: R4-T04, R4-T05, R4-T06
- 허용 파일: `src/ui/**`, `src/main.cpp`, `tests/ui/**`, `scripts/e2e-*.sh`
- 변경 금지: 루트 빌드 파일·check-architecture.sh, 다른 모듈, `src/app_info.*`, docs, harness, `PRODUCT.md`, 루트 `DESIGN.md`, `.impeccable/**`, `docs/design/prototype/**`
- 참조 계약: DESIGN 인터페이스 §3·§7(R4 추가)·§12(R4 추가)·§15, 스레드 §4, ENGINEERING 접근성·보안 §4
- 수용 조건 (Given/When/Then):
  - DISK-002: [모든 파티션 ▾] → 표에 `/` 행(사용·전체가 statvfs와 같은 숫자), 행 Enter → 그 마운트 지점으로 이동. REMOTE 행(테스트 입구로 주입)은 "원격 · 읽지 않음"과 [크기 읽기].
  - DISK-012: R4-T04 fixture 폴더에서 [중복 찾기] → 단계 표시 → 묶음 1개(파일 3, 낭비 크기), 행 Enter → 위치 이동. 두 개 체크 → [휴지통으로…] → 확인 → 두 파일이 휴지통에 있고 행이 사라짐. 묶음 셋 다 체크 → 버튼 비활성과 "묶음마다 하나는 남겨야 합니다". 찾기 중 취소 → 취소 표시.
  - AUTO-004/008: 파일 섞인 폴더에서 "정리 규칙 실행…" → 기본 규칙 4개 → [미리보기] → 이동 목록과 "새로 만들 폴더 Images", 충돌 수. [N개 이동] → 작업 진행 띠 → 파일이 각 폴더로. 미리보기 전에는 이동 버튼 비활성. "하위 폴더 포함" 켜면 하위 파일도 후보(R3 Searcher). 충돌 정책은 건너뛰기·둘 다 유지 둘만.
  - 접근성·종료: 새 컨트롤 키보드·accessible name, 중복 찾기 중 창 닫기 → 신호 없음, ASan 누수 없음. R1~R3·R4-T06 ui-interaction 묶음 전부 통과.
- 필수 테스트 / 게이트: G1~G7, ui-interaction, `make verify` (+ 실제 Ubuntu 수동 검증: 실제 파티션 목록, 다운로드 폴더 정리)
- 예상 위험 / 차단 조건: 중복 결과 트리 체크 상태와 휴지통 보내기 뒤 행 제거가 엇갈리지 않게 한다(보낸 경로만 지움).
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R4-T10 R4-B 선택 의존성 빌드 기반

- Task ID / 요구사항 ID: R4-T10 / R4-B 선택 의존성 빌드·의존 검사 (ARCHITECTURE §1·§3·§6, ADR-0011 결정 7)
- 상태: BLOCKED (사용자 패키지 설치 대기: `sudo apt install libarchive-dev libgtksourceview-4-dev libpoppler-glib-dev libvte-2.91-dev`)
- 목표: 루트 CMake에 옵션 `FILESCOPE_WITH_LIBARCHIVE`·`FILESCOPE_WITH_GTKSOURCEVIEW`·`FILESCOPE_WITH_POPPLER`·`FILESCOPE_WITH_VTE`(기본 ON)와, 켜진 것만 `pkg_check_modules(<X> QUIET IMPORTED_TARGET <libarchive|gtksourceview-4|poppler-glib|vte-2.91>)`. 찾으면 INTERFACE 타깃 `filescope_opt_libarchive`·`_gtksourceview`·`_poppler`·`_vte`(링크 + `FILESCOPE_HAVE_<X>=1`)를 만들고 configure 출력에 찾음·없음을 한 줄씩 적는다. 모듈 목록에 `arc`를 더하되 `filescope_opt_libarchive`가 있을 때만 add_subdirectory. CMakePresets에 `minimal`(모든 WITH OFF, 별도 빌드 디렉터리)과 Makefile `minimal` 대상(build·test·architecture·e2e). check-architecture.sh에 arc 행과 선택 헤더 규칙(TESTING §10 G4 추가 검사).
- 제외 범위: arc 구현(R4-T11), ui 기능(R4-T12·T13), 각 모듈 CMakeLists.txt.
- 기준 브랜치 / SHA: 설치 확인 시점의 기준 브랜치 HEAD(R4-T00 포함)
- 선행 작업: 사용자 패키지 설치와 Coordinator의 `pkg-config --modversion` 확인
- 허용 파일: `CMakeLists.txt`(루트), `CMakePresets.json`, `Makefile`(기존 대상 이름·의미 유지, `minimal` 추가), `scripts/check-architecture.sh`, `tests/test_architecture.cpp`
- 변경 금지: `src/**`, 모듈 테스트, `tests/support/**`, docs, harness, 디자인 파일
- 참조 계약: ARCHITECTURE §1~§3·§6, ENGINEERING 빌드·의존성, ADR-0004, ADR-0011, TESTING §10
- 수용 조건 (Given/When/Then):
  - Given 네 패키지 설치, When `make build`, Then configure 출력에 넷 모두 "found", `filescope_opt_*` 타깃 넷. `make verify` 0.
  - `make minimal` → configure 출력에 넷 모두 "disabled", arc 디렉터리가 있어도 빌드하지 않음, build·test·architecture·e2e 0.
  - 하나만 끔(`-DFILESCOPE_WITH_VTE=OFF`) → 그 타깃만 없음, 빌드 0.
  - 임시 사본: src/his가 `archive.h`, src/arc가 `gtkmm.h`, src/arc가 `fs/fs.hpp`, src/ui가 `#if` 없이 `vte/vte.h`, src/disk가 `poppler.h` → 각각 비0. src/ui가 `#if FILESCOPE_HAVE_VTE` 안에서 `vte/vte.h` → 0.
- 필수 테스트 / 게이트: G1, G2, G4, G5, `make verify`, `make minimal`
- 예상 위험 / 차단 조건: Ubuntu 22.04의 버전(libarchive 3.6, gtksourceview 4.8, poppler 22.02, vte 0.68)에서도 같은 pc 이름이다. 최소 버전은 두지 않고 쓰는 API를 그 버전 안에서 고른다(작업자가 보고).
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R4-T11 arc (libarchive)

- Task ID / 요구사항 ID: R4-T11 / PRE-014(목록·항목 읽기), ARC-016(이름 검사·위험 항목 표시), docx·odt 문단 추출(HIS-008 확장), SRS 압축 공통 계약
- 상태: BLOCKED (패키지 설치 → R4-T10)
- 목표: `src/arc`를 DESIGN 인터페이스 §16대로 만든다: `is_safe_entry_name`, `list`, `read_entry`, `document_paragraphs`, `src/arc/CMakeLists.txt`(`filescope_arc`, core·glibmm·`filescope_opt_libarchive`). 디스크 쓰기 없음.
- 제외 범위: 추출·생성·암호 입력(ARC 나머지), 중첩 아카이브 열기, docx·odt 첨부 이미지, 화면.
- 기준 브랜치 / SHA: R4-T10 통합 커밋
- 선행 작업: R4-T10
- 허용 파일: `src/arc/**`, `tests/arc/**`
- 변경 금지: 루트 빌드 파일·scripts, `tests/support/**`, 다른 모듈, docs, harness, 디자인 파일
- 참조 계약: DESIGN 인터페이스 §0·§16, 메모리 §4(R4), SRS 압축·미리보기 공통 계약, ENGINEERING 보안, ADR-0011 결정 8, TESTING §10
- 수용 조건 (Given/When/Then): fixture는 테스트가 libarchive 쓰기 API로 임시 디렉터리에 만든다.
  - ARC-016: is_safe_entry_name — `a/b.txt`, `dir/` → true. 빈 이름, `/etc/x`, `../x`, `a/../../x`, `a/..`, `.`, `./.`, 백슬래시로 쓴 `..` 경로, NUL 포함 → false와 이유. 성질: 무작위 이름 1만 개에서 true인 이름을 임시 디렉터리 기준으로 합친 경로는 항상 그 디렉터리 안(테스트가 따로 정규화해 확인).
  - PRE-014 list: zip·tar.gz·tar.xz에 파일 3·디렉터리 1 → 항목 4, 이름·크기·종류 정확. 악성 fixture(TESTING §10) → 해당 항목 unsafe와 이유, 링크·장치 항목 unsafe. 항목 1만1개 → 1만 개와 truncated. 형식 모름(일반 텍스트 파일) → NOT_SUPPORTED. 깨진 zip → FAILED. 2GiB 초과는 테스트 입구로 한도를 줄여 TOO_LARGE.
  - read_entry: 안전한 파일 내용 일치. unsafe·디렉터리 → NOT_SUPPORTED, 없는 이름 → NOT_FOUND, 100MiB로 풀리는 항목 → TOO_LARGE(RSS 증가 64MiB 미만, 기록), 암호화 항목 → NOT_SUPPORTED. 실행 전후 임시 디렉터리 밖에 새 파일이 없음.
  - document_paragraphs: 최소 docx(문단 3, 탭·줄바꿈·w:t 여러 개) → 사람이 쓴 expected 문단 목록. 최소 odt(text:h 하나, text:p 둘, text:s c="3") → expected. zip이지만 둘 다 아님 → NOT_SUPPORTED. XML 깨짐 → FAILED. DOCTYPE 외부 엔티티가 든 XML → 엔티티를 풀지 않음(FAILED 또는 글자 그대로, 파일 접근 없음).
  - 무작위 바이트 1만 개 입력에서 list(임시 파일)·document_paragraphs가 크래시·UB 없음(ASan·UBSan).
- 필수 테스트 / 게이트: G1, G2, G4, G5, `make minimal`(arc 빌드 안 됨, 나머지 0)
- 예상 위험 / 차단 조건: 암호화 zip fixture를 libarchive 쓰기로 만들 수 없는 판이면 그 사례만 NOT_RUN. libarchive가 경로 이름을 로캘로 바꾸지 않게 바이트 이름(`archive_entry_pathname`)을 쓴다.
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R4-T12 ui 압축 탐색·문서 비교·코드 강조·PDF

- Task ID / 요구사항 ID: R4-T12 / PRE-014, PRE-002, PRE-005, ARC-016(화면 표시), docx·odt 내부 텍스트 비교의 화면
- 상태: BLOCKED (패키지 설치 → R4-T10, R4-T11, R4-T07)
- 목표: DESIGN 인터페이스 §7 "R4 추가" R4-B의 압축 목록 보기·항목 미리보기, docx·odt 문단 비교, GtkSourceView 텍스트 상자(언어 추측, 저장 규칙 유지), Poppler PDF 보기(페이지 이동, 암호 문서 문구)를 만든다. 모든 코드는 `#if FILESCOPE_HAVE_<X>` 안. `src/ui/CMakeLists.txt`에 있으면 arc·`filescope_opt_gtksourceview`·`filescope_opt_poppler` 링크.
- 시각 기준: 루트 DESIGN.md "R4 선택 기능: 압축·문서 비교·코드 강조·PDF" 절(2026-12-01 추천안 채택).
- 제외 범위: 압축 해제·생성, PDF 텍스트 선택·검색·양식·암호 입력, 터미널(R4-T13).
- 기준 브랜치 / SHA: R4-T11 통합 커밋(R4-T07 포함)
- 선행 작업: R4-T10, R4-T11, R4-T07
- 허용 파일: `src/ui/**`, `src/main.cpp`, `tests/ui/**`, `scripts/e2e-*.sh`
- 변경 금지: 루트 빌드 파일·check-architecture.sh, 다른 모듈, `src/app_info.*`, docs, harness, `PRODUCT.md`, 루트 `DESIGN.md`, `.impeccable/**`, `docs/design/prototype/**`
- 참조 계약: DESIGN 인터페이스 §7(R3·R4 추가)·§9·§13·§16, 스레드 §2·§4(R4), ENGINEERING 접근성·보안, ADR-0011 결정 7·8·9
- 수용 조건 (Given/When/Then):
  - PRE-014: zip 고르면 "압축 목록" 보기에 항목 표, 안전한 텍스트 항목 Enter → 텍스트 미리보기, 이미지 항목 → 이미지 미리보기. `../evil` 항목 → 경고 기호·이유 툴팁, 내용 보기 비활성. 디스크로 풀기 메뉴 없음.
  - docx·odt: 문단 하나를 바꾼 두 버전 → 변경 내용 패널에 줄 Diff(바뀐 문단만 −/+). 깨진 docx → 바이너리 비교와 "문서 내용을 읽지 못했습니다" 한 줄.
  - PRE-002: `.cpp`·`.py`·`.md` 미리보기에 강조(언어 이름이 모드 줄에), 모르는 확장자 → 강조 없음, 편집·저장·충돌 R2 테스트 통과.
  - PRE-005: 3쪽 PDF(테스트가 cairo PDF surface로 만든다) → 1쪽 그림, 다음·이전·번호로 이동, 페이지 수 표시. 암호 PDF(만들 수 있을 때만) → 문구. 64MiB 초과 → 크기 문구, 열지 않음.
  - 없는 구성(`make minimal`): 압축 목록·PDF 보기 선택지가 없고, 텍스트 상자는 R2 Gtk::TextView, docx 비교는 R3 바이너리 비교 그대로(ui-interaction의 minimal 사례).
  - 접근성: 새 컨트롤 키보드·accessible name. R1~R4-T07 ui-interaction 묶음 전부 통과(두 구성 모두).
- 필수 테스트 / 게이트: G1~G7, ui-interaction, `make verify`, `make minimal` (+ 실제 Ubuntu 수동 검증: 실제 docx 버전 비교, 큰 PDF)
- 예상 위험 / 차단 조건: GtkSourceView 버퍼로 바꾸면 R2 편집기 테스트의 위젯 찾기가 깨질 수 있다. 테스트 입구 이름을 유지한다. Poppler 그리기는 취소할 수 없어 큰 페이지는 끝까지 그린다(결과만 버림).
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.

## R4-T13 ui 내장 터미널

- Task ID / 요구사항 ID: R4-T13 / DEV-001, DEV-002, DEV-003, SRS 개발 도구 공통 계약(argv 실행, 명시적 사용자 실행)
- 상태: BLOCKED (패키지 설치 → R4-T10, R4-T12)
- 목표: DESIGN 인터페이스 §7 "R4 추가" R4-B 터미널: 하단 패널 [터미널] 탭, 터미널 탭 줄(최대 8), 새 탭(로그인 셸 argv, 작업 디렉터리), "이 폴더에서 터미널 열기", OSC 7 경로 표시·[여기로 이동]·"탐색기 따라가기", 셸 종료 표시·다시 시작, 종료 시 정리. `#if FILESCOPE_HAVE_VTE` 안, `src/ui/CMakeLists.txt`에 `filescope_opt_vte`.
- 시각 기준: 루트 DESIGN.md "R4 선택 기능: 터미널" 절(2026-12-01 추천안 채택).
- 제외 범위: 셸에 명령 입력 주입(`feed_child`), 분할 터미널, 프로필·색 설정, 빌드 실행(DEV-014).
- 기준 브랜치 / SHA: R4-T12 통합 커밋
- 선행 작업: R4-T10, R4-T12
- 허용 파일: `src/ui/**`, `src/main.cpp`, `tests/ui/**`, `scripts/e2e-*.sh`, `tests/tsan.supp`·`scripts/lsan.supp`(VTE 라이브러리 이름 억제가 필요할 때만, Coordinator 승인 뒤)
- 변경 금지: 루트 빌드 파일·check-architecture.sh, 다른 모듈, `src/app_info.*`, docs, harness, `PRODUCT.md`, 루트 `DESIGN.md`, `.impeccable/**`, `docs/design/prototype/**`
- 참조 계약: DESIGN 인터페이스 §7(R4 추가), 스레드 §1·§4(R4), ENGINEERING 보안, ADR-0011 결정 9, TESTING §10
- 수용 조건 (Given/When/Then): Xvfb, HOME·XDG 임시 경로, 셸은 `/bin/bash`(없으면 NOT_RUN).
  - DEV-001: [터미널] 탭 → 새 터미널, 셸 프롬프트가 뜨고 키 입력 `echo hi` Enter → 화면 글자에 hi(VTE 텍스트 조회로 확인).
  - DEV-002: 폴더 D에서 Ctrl+Shift+T → 새 탭의 셸 cwd가 D(`/proc/<pid>/cwd`). 이미 열린 탭의 셸 입력에 아무것도 쓰지 않는다(화면 글자로 확인). 셸에서 OSC 7(`ESC ] 7 ; file://<호스트>/tmp/x BEL`)을 printf로 보내면 탭 머리에 /tmp/x, [여기로 이동] → 목록이 /tmp/x. "탐색기 따라가기" 켜면 버튼 없이 이동. 이름에 줄바꿈이 든 폴더에서 새 탭 → 셸이 그 폴더에서 시작하고 아무 명령도 실행되지 않음.
  - DEV-003: 탭 3개 → 각자 다른 셸 pid, 탭 닫기 → 그 셸 종료(1초 안 `/proc`에서 사라짐), 9번째 새 탭 → 비활성.
  - 셸 종료: `exit 3` → "종료됨 (코드 3)"과 [다시 시작]. pw_shell 비움(테스트 입구) → 탭 없이 "셸을 찾지 못했습니다".
  - 종료: 셸 3개 연 채 창 종료 → 모든 셸이 1초 안 사라짐, ASan 누수 없음(VTE 억제는 승인된 것만). 없는 구성(`make minimal`) → [터미널] 탭 없음.
  - R1~R4-T12 ui-interaction 묶음 전부 통과(두 구성 모두).
- 필수 테스트 / 게이트: G1~G7, ui-interaction, `make verify`, `make minimal` (+ 실제 Ubuntu 수동 검증: GNOME에서 터미널 입력·한글·OSC 7 자동 동작)
- 예상 위험 / 차단 조건: VTE 내부 스레드의 TSan·LSan 보고(E-21). Xvfb에서 OSC 7을 보내는 셸 설정이 없으면 테스트는 printf로 직접 보낸다(E-20).
- 공통: WSL Ubuntu-24.04에서 빌드·테스트, Codex 문서 수정 금지, 커밋에 Co-Authored-By 금지.
