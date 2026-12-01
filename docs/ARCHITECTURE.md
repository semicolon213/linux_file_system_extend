# 아키텍처

상태: R1 계약 제안 (ARCH-001, 2026-11-24). ADR-0001(승인), ADR-0002~0005(ARCH-001 승인 범위), ADR-0006(제안, 변경량 1분봉), ADR-0007(승인, C++17 + gtkmm-3.0), ADR-0008(C++ 관용 규칙)을 따른다. R2 모듈(his, diff, search, trash)과 트레이는 R2 계약 제안(2026-11-25, ADR-0009)이다. R3 모듈(disk, pre, dev)과 기존 모듈 확장은 R3 계약(2026-11-30, ADR-0010)이다. R4 모듈(automation, 선택 의존성 arc), search 색인 DB, his 스키마 v3, 선택 의존성(libarchive, GtkSourceView 4, poppler-glib, VTE 2.91)은 R4 계약(2026-12-01, ADR-0011)이다.

Modular Monolith + Event-Driven + Layered. 단일 프로세스, GTK 메인 루프, inotify 전용 수신 스레드, bounded 전달 큐, 작업 큐 worker. SQLite 단일 writer는 R2에서 도입한다(DESIGN DB 스키마). 이벤트 전달은 관측 결과 전달용이며 명령 실행의 필수 경로가 아니다. 외부 서비스는 쓰지 않는다. 구현 언어는 C++17, GUI는 gtkmm-3.0(GTK3)이다.

## 0. 처리 흐름

파일 작업은 application command → job scheduler → filesystem adapter → 결과 이벤트 순서. watcher는 커널 이벤트 → normalizer → dispatcher → UI/history/index 순서. UI는 모델 갱신을 batch 처리한다. 초기 scan과 watch 등록 사이 변경은 재검증한다. 모듈별 내부 설계는 공개 계약 확정 후 작성한다.

## 1. 계층과 의존 방향

```
app (src/main.cpp)          조립, 수명 관리, 종료 순서
  └─ ui (src/ui)            gtkmm 위젯, 모델, 사용자 확인
       ├─ nav (src/nav)     목록 읽기, 이력, 경로 분해, 자동완성, 즐겨찾기
       ├─ fs  (src/fs)      파일 작업 (생성·이름 변경·복사·이동·삭제·휴지통·텍스트 저장)
       │    └─ job (src/job)  작업 큐, 진행률, 취소
       ├─ mon (src/mon)     inotify 감시, 이벤트 정규화·병합·전달, 루트별 크기 색인
       ├─ dash (src/dash)   세션 집계, 변경량 1분봉 링 버퍼, 헤더 지표 (GTK 없음)
       ├─ his (src/his)     R2: SQLite 이력, 블롭 저장소, 자동 버전, 복원·복구 (fs 사용)
       ├─ diff (src/diff)   R2: 줄 Diff, 이미지 비교, 내용 종류 판별 (순수 함수, GTK 없음)
       ├─ search (src/search) R2: 이름·확장자 재귀 검색 (기능 ID SRC), R4: 색인 DB(index.db, FTS5)
       ├─ trash (src/trash) R2: 홈 휴지통 목록·복원·삭제 (fs, job 사용)
       ├─ disk (src/disk)   R3: 사용량, 디렉터리 용량 분석, treemap 배치 (GTK 없음)
       ├─ pre (src/pre)     R3: CSV 파서, HEX 서식, 바이트 구간 읽기 (GTK 없음)
       ├─ dev (src/dev)     R3: .git 찾기, git CLI 상태·로그, 프로젝트 감지, 편집기 실행
       ├─ automation (src/automation) R4: 확장자 정리 규칙 계획·이동 제출 (fs, job 사용, GTK 없음)
       ├─ arc (src/arc)     R4-B 선택: libarchive 목록·항목 읽기, 항목 이름 검사, docx·odt 문단 추출 (GTK 없음)
       └─ core (src/core)   오류 모델, 경로 검증, 이벤트 타입, 공통 타입
```

규칙 (scripts/check-architecture.sh로 검사, G4). "GLib"은 C GLib/GIO와 C++ 바인딩 glibmm/giomm, sigc++를 함께 뜻한다. "GTK"는 gtk/gdk C 헤더와 gtkmm/gdkmm을 함께 뜻한다.

| 모듈 | 의존 가능 | 금지 |
|---|---|---|
| core | GLib(glibmm, GIO 오류 상수) | GTK, sigc++ 신호, 다른 모든 모듈 |
| dash | core, GLib | GTK, job, fs, mon, nav, ui |
| job | core, GLib/GIO(giomm), sigc++ | GTK, fs, mon, nav, dash, ui |
| fs | core, job, GLib/GIO(giomm) | GTK, mon, nav, dash, ui |
| mon | core, GLib(glibmm), sigc++ | GTK, fs, job, nav, dash, ui |
| nav | core, GLib/GIO(giomm), sigc++ | GTK, fs, job, mon, dash, ui |
| diff (R2) | core, GLib | GTK(gdk-pixbuf 포함), job, fs, mon, nav, dash, his, search, trash, ui |
| his (R2) | core, fs, GLib/GIO(giomm), sigc++, SQLite(`sqlite3.h`) | GTK, job, mon, nav, dash, diff, search, trash, ui |
| search (R2) | core, GLib/GIO(giomm), sigc++ | GTK, job, fs, mon, nav, dash, his, diff, trash, ui |
| trash (R2) | core, job, fs, GLib/GIO(giomm), sigc++ | GTK, mon, nav, dash, his, diff, search, ui |
| disk (R3) | core, GLib(glibmm), sigc++ | GTK, job, fs, mon, nav, dash, his, diff, search, trash, pre, dev, ui |
| pre (R3) | core, GLib(glibmm) | GTK(gdk-pixbuf 포함), sigc++ 신호, job, fs, mon, nav, dash, his, diff, search, trash, disk, dev, ui |
| dev (R3) | core, GLib/GIO(giomm), sigc++ | GTK, libgit2(`git2.h`), 셸 실행, job, fs, mon, nav, dash, his, diff, search, trash, disk, pre, ui |
| search (R4 추가) | 위 R2 행 + SQLite(`sqlite3.h`, 색인 DB만) | 위 R2 행 + automation, arc |
| automation (R4) | core, job, fs, GLib(glibmm) | GTK, sigc++ 신호, mon, nav, dash, his, diff, search, trash, disk, pre, dev, arc, ui, SQLite |
| arc (R4-B, 선택) | core, GLib(glibmm, GMarkup), libarchive(`archive.h`, `archive_entry.h`) | GTK, sigc++ 신호, job, fs, mon, nav, dash, his, diff, search, trash, disk, pre, dev, automation, ui, SQLite |
| ui | core, job, fs, mon, nav, dash, his, diff, search, trash, R3: disk, pre, dev, R4: automation, (있으면) arc, GTK3(gtkmm-3.0), libayatana-appindicator3, R4-B 선택: GtkSourceView 4, poppler-glib, VTE 2.91 | 모듈 내부 헤더 |
| app | 모든 공개 헤더 | 모듈 내부 헤더 |

- 다른 모듈의 공개 헤더(`src/<m>/<m>.hpp`, core는 `src/core/*.hpp` 중 `_internal.hpp`가 아닌 것)만 include한다. 내부 헤더는 `src/<m>/*_internal.hpp`로 이름 짓고 같은 모듈 안에서만 쓴다.
- `src/mon/mon_testing.hpp`처럼 `_testing.hpp`로 끝나는 헤더는 tests/에서만 include한다.
- 순환 의존 금지. mon은 UI를 호출하지 않는다(신호로만 전달).
- 기존 `src/app_info`(`filescope_info`)는 `app_info.hpp/.cpp`로 옮긴다(R0-002). app만 사용한다.
- SQLite(`sqlite3.h`)는 `src/his/`(R2)만 include한다. UI와 다른 모듈은 DB에 직접 접근하지 않고 his 공개 헤더를 거친다(check-architecture.sh 검사).
- (R2) libayatana-appindicator3(`libayatana-appindicator/`)는 `src/ui/`만 include한다. diff는 이미지를 디코드하지 않는다(ui가 `Gdk::Pixbuf`로 디코드해 RGBA 버퍼를 넘긴다).
- (R2) mon과 his는 서로 모른다. ui가 메인 스레드에서 mon 신호를 받아 his를 부른다(DESIGN 이벤트 §10). 사용자 파일 쓰기는 fs 함수만 한다(his 복원, trash 삭제 포함).
- (R3) 외부 프로그램 실행은 `Gio::Subprocess` argv로만 한다. `system(`, `popen(`, `g_spawn_command_line_`, `spawn_command_line_`, `"/bin/sh"`, `"sh", "-c"`는 src 전체에서 금지한다(check-architecture.sh 검사). `git2.h`(libgit2)는 어디서도 include하지 않는다(ADR-0010).
- (R3) disk·pre는 사용자 파일을 쓰지 않는다(읽기 전용). dev는 사용자 파일을 쓰지 않고 git도 읽기 명령(status, log)만 부른다. 이미지 디코드(PRE-004)와 treemap 그리기(DISK-004, Cairo)는 ui가 한다.
- (R4) SQLite는 `src/his`(history.db)와 `src/search`(index.db)만 include한다. 두 모듈은 서로의 DB 파일을 열지 않는다(ADR-0011 결정 2). 기존 모듈 행의 금지 목록에 `automation/`, `arc/`를 더한다(ui만 허용).
- (R4) automation은 사용자 파일을 직접 쓰지 않고 `fs::move`·`fs::create_dir`로만 옮긴다. disk 중복 찾기(DISK-012)와 파티션 목록(DISK-002)은 읽기 전용이고, 중복 항목을 휴지통으로 보내는 일은 ui가 기존 `fs::trash_many`로 한다.
- (R4-B) 선택 의존성은 빠져도 빌드된다(ADR-0011 결정 7). `archive.h`·`archive_entry.h`는 `src/arc`만, `gtksourceview/`·`poppler.h`(`glib/poppler.h`)·`vte/`는 `src/ui`만 include하고, 그 코드는 `#if FILESCOPE_HAVE_<X>` 안에 둔다(check-architecture.sh 검사). arc는 쓰기(추출·생성)가 없다. VTE 셸은 argv 하나(로그인 셸 경로)로 시작하고 셸 입력에 글자를 흘려 넣지 않는다(ADR-0011 결정 9).

## 2. 디렉터리 배치

공개 헤더를 `include/`로 따로 빼지 않는다(ADR-0008: 설치할 라이브러리가 아니고, 모듈 디렉터리 하나가 작업 하나의 허용 파일이 되는 ADR-0004 소유권을 유지한다).

```
src/
  main.cpp, app_info.{hpp,cpp}   app
  core/  error.{hpp,cpp}  path.{hpp,cpp}  types.hpp  event.{hpp,cpp}  fd.{hpp,cpp}  CMakeLists.txt
  job/   job.hpp  job_queue.cpp  job_internal.hpp  CMakeLists.txt
  fs/    fs.hpp  ops_*.cpp  ops_internal.hpp  CMakeLists.txt
  mon/   mon.hpp  mon_testing.hpp  watcher.cpp  normalizer.cpp  registry.cpp  mon_internal.hpp  CMakeLists.txt
  nav/   nav.hpp  listing.cpp  history.cpp  bookmarks.cpp  complete.cpp  CMakeLists.txt
  dash/  dash.hpp  dash.cpp  CMakeLists.txt
  diff/  diff.hpp  (R2)  CMakeLists.txt
  his/   his.hpp  his_testing.hpp  (R2, DB·블롭·캡처 파일 나눔은 작업이 정함)  CMakeLists.txt
  search/ search.hpp  (R2)  CMakeLists.txt
  trash/ trash.hpp  (R2)  CMakeLists.txt
  disk/  disk.hpp  disk_testing.hpp  (R3)  CMakeLists.txt
  pre/   pre.hpp  (R3)  CMakeLists.txt
  dev/   dev.hpp  dev_testing.hpp  (R3)  CMakeLists.txt
  automation/ automation.hpp  (R4)  CMakeLists.txt
  arc/   arc.hpp  (R4-B, libarchive가 있을 때만 빌드)  CMakeLists.txt
  ui/    ui.hpp  (창·모델·위젯 파일은 UI 작업이 정함)  CMakeLists.txt
tests/
  test_app_info.cpp              app_info
  core/ job/ fs/ mon/ nav/ dash/ diff/ his/ search/ trash/ disk/ pre/ dev/ automation/ arc/ ui/  단위 테스트 (모듈별 CMakeLists.txt)
  integration/                   실제 임시 파일 시스템 시나리오 (파일 이름 접두사로 소유 구분: fs_*, mon_*, his_*, search_*, trash_*, R3: disk_*, dev_*, R4: automation_*)
  support/                       공용 fixture 도우미 test_support.{hpp,cpp} (R0-002 소유)
```

모듈 안의 `.cpp` 파일 나눔은 예시이며 구현 작업이 정한다. 공개 헤더 이름과 위치는 고정이다.

## 3. 빌드 타깃

모든 타깃은 C++17(`CMAKE_CXX_STANDARD 17`, 확장 없음)이다. C 소스는 없다.

| 타깃 | 종류 | 소스 | 링크 (pkg-config) |
|---|---|---|---|
| filescope_info | STATIC | src/app_info.cpp | - |
| filescope_core | STATIC | src/core/*.cpp | glibmm-2.4, gio-2.0 |
| filescope_job | STATIC | src/job/*.cpp | core, giomm-2.4, sigc++-2.0, Threads |
| filescope_fs | STATIC | src/fs/*.cpp | core, job, giomm-2.4 |
| filescope_mon | STATIC | src/mon/*.cpp | core, glibmm-2.4, sigc++-2.0, Threads |
| filescope_nav | STATIC | src/nav/*.cpp | core, giomm-2.4, sigc++-2.0 |
| filescope_dash | STATIC | src/dash/*.cpp | core |
| filescope_diff (R2) | STATIC | src/diff/*.cpp | core |
| filescope_his (R2) | STATIC | src/his/*.cpp | core, fs, giomm-2.4, sigc++-2.0, sqlite3, Threads |
| filescope_search (R2) | STATIC | src/search/*.cpp | core, giomm-2.4, sigc++-2.0, Threads, R4: sqlite3 |
| filescope_trash (R2) | STATIC | src/trash/*.cpp | core, job, fs, giomm-2.4, sigc++-2.0 |
| filescope_disk (R3) | STATIC | src/disk/*.cpp | core, glibmm-2.4, sigc++-2.0, Threads |
| filescope_pre (R3) | STATIC | src/pre/*.cpp | core, glibmm-2.4 |
| filescope_dev (R3) | STATIC | src/dev/*.cpp | core, giomm-2.4, sigc++-2.0 |
| filescope_automation (R4) | STATIC | src/automation/*.cpp | core, job, fs, glibmm-2.4 |
| filescope_arc (R4-B) | STATIC (libarchive 있을 때만) | src/arc/*.cpp | core, glibmm-2.4, `filescope_opt_libarchive` |
| filescope_ui | STATIC | src/ui/*.cpp | core, job, fs, mon, nav, dash, gtkmm-3.0, R2: diff, his, search, trash, ayatana-appindicator3-0.1, R3: disk, pre, dev, R4: automation, (있으면) arc, `filescope_opt_gtksourceview`, `filescope_opt_poppler`, `filescope_opt_vte` |
| filescope_opt_<x> (R4-B) | INTERFACE (패키지를 찾았을 때만) | - | `PkgConfig::<X>` + 정의 `FILESCOPE_HAVE_<X>=1` (x = libarchive, gtksourceview, poppler, vte) |
| filescope | 실행 파일 | src/main.cpp | info, gtkmm-3.0, (있으면) ui |
| filescope_test_support | STATIC (테스트 전용) | tests/support/*.cpp | glibmm-2.4, giomm-2.4 |

- 모든 타깃은 루트 `filescope_configure_target()`(경고=오류, sanitizer)을 적용한다.
- `target_include_directories(<lib> PUBLIC ${PROJECT_SOURCE_DIR}/src)`로 include 경로는 `"core/error.hpp"`, `"mon/mon.hpp"` 형식이다.
- 루트 `CMakeLists.txt`·`Makefile`·`scripts/`·`tests/support/`는 단일 소유자(R0-002, 이후 변경은 Coordinator 배정)다. 루트는 `src/<m>/CMakeLists.txt`, `tests/<m>/CMakeLists.txt`가 있을 때만 `add_subdirectory`하고(m = core, job, fs, mon, nav, dash, R2의 diff, his, search, trash, R3의 disk, pre, dev, 그리고 ui. 의존 순서대로), `filescope_ui` 타깃이 있으면 실행 파일에 링크한다. 각 모듈 작업은 자기 하위 CMakeLists.txt만 소유한다(ADR-0004). R2 루트 변경(모듈 목록, `pkg_check_modules` sqlite3·ayatana-appindicator3-0.1, check-architecture.sh 규칙)은 R2-T01이 맡는다. R3 루트 변경(모듈 목록에 disk·pre·dev, check-architecture.sh의 R3 행과 셸 실행·libgit2 금지 규칙)은 R3-T01이 맡는다. R3는 새 `pkg_check_modules`가 없다. R4-A 루트 변경(모듈 목록에 automation, check-architecture.sh의 search SQLite 허용·automation 행)은 R4-T00이 맡고 새 `pkg_check_modules`가 없다. R4-B 루트 변경(선택 `pkg_check_modules(... QUIET IMPORTED_TARGET ...)` 넷, 옵션 `FILESCOPE_WITH_LIBARCHIVE`·`_GTKSOURCEVIEW`·`_POPPLER`·`_VTE`(기본 ON), `filescope_opt_<x>` INTERFACE 타깃, libarchive가 있을 때만 arc 모듈, `make minimal`·CMakePresets `minimal`, check-architecture.sh의 선택 헤더 규칙)은 R4-T10이 맡는다.

## 4. 테스트 디렉터리 규칙

- 단위 테스트: `tests/<m>/test_<m>_<주제>.cpp`, GLib `g_test`(C++에서 그대로 사용, ADR-0008), 테스트 경로 이름은 `/<m>/<주제>/<사례>`. ctest 이름 `<m>_<주제>`, 라벨 `unit`.
- 통합 테스트: `tests/integration/test_<m>_<주제>.cpp`, ctest 라벨 `integration`. `make integration`은 `ctest --preset debug -L integration --no-tests=error`.
- UI 테스트: `tests/ui/`(Xvfb, 라벨 `gui`), `make e2e`가 실행한다.
- 모든 파일 테스트는 `g_dir_make_tmp()`(또는 `Glib::dir_make_tmp()`)로 만든 경로 안에서만 쓰고 끝나면 그 경로만 지운다. 실제 홈·시스템 경로를 바꾸지 않는다. `HOME`, `XDG_CONFIG_HOME`, `XDG_DATA_HOME`은 테스트 프로세스에서 임시 경로로 바꾼다(휴지통 테스트 포함).
- 감시 테스트는 이벤트 대기에 고정 sleep 대신 메인 루프를 돌리며 조건+제한 시간(기본 2초)으로 기다린다(`tests/support`).

## 5. 런타임 구성

| 스레드 | 소유 | 하는 일 |
|---|---|---|
| main | GTK, app | 위젯, 모든 공개 신호 수신, 작은 동기 파일 작업 |
| mon watcher (Watcher당 1, `std::thread`) | mon | inotify read, 정규화, 병합, 배치 전달(`Glib::Dispatcher`) |
| job worker (1, `std::thread`) | job | 대기열 작업 실행 |
| GIO 작업 스레드 | nav, trash, ui | 디렉터리 목록·자동완성 (GTask), R2: 휴지통 목록, 변경 내용 패널 계산 |
| his (R2, 1, `std::thread`) | his | SQLite 단일 연결, 이벤트 기록, 캡처, 정리, 조회, 복원 |
| search worker (R2, 1, `std::thread`) | search | 디렉터리 순회 검색, R3: 내용·조건 검사 |
| disk worker (R3, Analyzer당 1, `std::thread`) | disk | 디렉터리 용량 분석 순회 |
| GIO 작업 스레드 (R3 추가) | dev, ui | git 실행 결과 파싱(dev), 미리보기 읽기·CSV 파싱·HEX 서식·이미지 디코드(ui가 pre 호출) |
| index (R4, Index당 1, `std::thread`) | search | index.db 단일 연결, 색인 순회·이벤트 반영·질의 |
| disk duplicate worker (R4, DuplicateFinder당 1, `std::thread`) | disk | 중복 찾기 순회와 해시 |
| GIO 작업 스레드 (R4 추가) | disk, ui | 파티션 목록(disk), (R4-B) arc 목록·읽기, PDF 페이지 그리기, docx·odt 문단 추출(ui가 arc 호출) |
| VTE 자식 프로세스 (R4-B, 터미널 탭마다 1) | ui | 로그인 셸. VTE가 거두고 탭을 닫으면 SIGHUP |

자세한 내용은 DESIGN 스레드. 오류 모델은 ENGINEERING 오류, 공개 선언은 DESIGN 인터페이스, 미결 사항(U-n, E-n)은 PROGRESS 미결 사항.

## 6. 단계별 도입

R1: core, job, fs, mon, nav, dash, ui. R2: his(SQLite, 자동 버전·복원), diff(줄 Diff·이미지 비교), search(기능 ID SRC, 디렉터리 이름은 `search`), trash(휴지통 관리), ui 트레이·요약 창·변경 내용 패널. pre 모듈은 R3로 미룬다(R2의 PRE-001/003은 fs::read_text/write_text와 ui 편집기로 충분하다). 변경 내용 패널과 Diff는 R2 이력에 의존한다. libarchive, GtkSourceView4, VTE, Poppler, libgit2는 해당 기능 릴리스에서 도입한다.

R3(2026-11-30 사용자 결정, ADR-0010): 새 시스템 패키지 없이 disk(사용량·용량 분석·treemap 배치), pre(CSV·HEX·구간 읽기), dev(git CLI·프로젝트 감지·편집기 실행)를 더하고 search(정규식·glob·크기·날짜·내용·복합), trash(지정 위치 복원·충돌 정책·거르기), diff(`compare_binary`), his(타임라인·이름 추적·체크포인트, DB v2)를 넓힌다. 의존성 변화:
- 새 pkg-config 패키지 없음. 정규식은 `Glib::Regex`, glob은 `GPatternSpec`(`g_pattern_spec_match`), 이미지는 `Gdk::Pixbuf`(ui), treemap은 cairomm(ui), git은 실행 시 `git` 프로그램(없으면 NOT_SUPPORTED)이다.
- libgit2는 들이지 않는다(git CLI로 대체, ADR-0010). libarchive(PRE-014, docx·odt 비교)와 GtkSourceView4(PRE-002)는 R3-T12 선택 과제이며, 하게 되면 패키지 설치 확인과 이 절·ADR 보완이 먼저다. VTE(DEV-001~003), Poppler(PRE-005), GStreamer는 R4 이후다.
- 자동화(AUTO)와 백업(BACK)은 R4로 옮긴다.

R4(2026-12-01 사용자 위임 추천안, ADR-0011): 둘로 나눈다.
- R4-A(새 패키지 없음): search 색인(SRC-013~015, 별도 `index.db`, FTS5 trigram, search가 SQLite를 쓰는 두 번째 모듈), his 디렉터리 스냅샷·복원(HIS-013/014, DB 스키마 v3), trash 자동 정리·용량 제한·보호(TRASH-009/010/012, `trash.ini`), disk 파티션·중복(DISK-002/012), 새 모듈 automation(AUTO-004/008). 의존성 변화 없음(SQLite·FTS5는 시스템 libsqlite3에 있음).
- R4-B(선택 의존성): libarchive → 새 모듈 arc(PRE-014, docx·odt 문단 비교, ARC-016 이름 검사), GtkSourceView 4(PRE-002), poppler-glib(PRE-005), VTE 2.91(DEV-001~003)는 ui. 모두 `pkg_check_modules QUIET`로 찾고 없으면 그 기능을 빌드하지 않고 화면에서 숨긴다. 패키지 없는 구성도 `make minimal`로 게이트를 돈다.
- 미룸: 백업(BACK), 나머지 AUTO, 압축 해제·생성, GStreamer(PRE-012/013), libgit2(쓰지 않음).

## 7. 모듈 경계 (전체 모듈)

모든 모듈은 공개 헤더를 통해서만 호출하며 내부 구조체와 DB 연결을 공유하지 않는다. 공통 core는 기능 모듈에 의존하지 않는다. watcher는 UI를 호출하지 않는다. 순환 의존 금지. 모듈 배치·의존은 §1(ADR-0004)이 정본이며 fs는 job 공개 헤더에 의존할 수 있다.

| 모듈 | 책임 |
|---|---|
| nav | 탐색 |
| fs | 파일 작업 |
| mon | 감시 |
| dash | 대시보드 |
| his | 이력 |
| diff | 비교 계산 (R2, 이력·미리보기 공용) |
| src | 검색 (디렉터리 `src/search`) |
| pre | 미리보기 (R3: CSV·HEX·구간 읽기, 이미지 디코드는 ui) |
| meta | 속성 |
| disk | 디스크 (R3) |
| trash | 휴지통 |
| arc | 압축 (R4-B 선택: 목록·항목 읽기·이름 검사, 추출·생성 없음) |
| job | 작업 큐 |
| dev | 개발 도구 (R3: git CLI, 프로젝트 감지, 편집기 실행) |
| sec | 보안 |
| auto | 자동화 (R4: 디렉터리·이름 공간 `automation`, `auto`는 C++ 예약어) |
| back | 백업 |
| sys | 장치 |
| ui | UI/UX |
| cfg | 설정 |

### R1 dash 배치 결정 (2026-11-24, 변경량 1분봉 추가, ADR-0006)
- 1분봉 집계(링 버퍼 30분 이상, R1은 60분), 세션 집계(DASH-001), 최근 1분 이벤트 수·반영 지연 P95(헤더 지표)는 ui가 아니라 `src/dash`(`filescope_dash`)에 둔다.
- 이유: 메인 창 하단 패널과 "새 창으로" 떼어 낸 차트 창이 같은 데이터를 봐야 하므로 위젯 밖에 모델이 있어야 하고, 봉 계산(시·고·저·종, 분 경계, 링 버퍼)은 GTK·Xvfb 없이 시간을 고정해 단위 테스트해야 한다.
- 의존: dash → core만. mon을 직접 구독하지 않고, ui가 mon `signal_events` 배치를 받아 `dash::Dash::add_events`로 넘긴다. dash는 GTK·파일 I/O·스레드를 쓰지 않는다(main 단일 스레드 객체).
- ui는 dash 결과를 그리기만 한다(차트는 `Gtk::DrawingArea` + `Cairo::Context`, 스타일은 루트 DESIGN.md와 시안).

## 8. ADR과 옛 문서 이름

결정 기록은 `docs/adr/`(ADR-0001~0011)에 있다. ADR 본문은 작성 당시 문서 이름을 그대로 쓰므로 아래 표로 새 위치를 찾는다. ADR-0002~0006의 C 함수·타입 이름은 DESIGN 인터페이스 §0 대응표로 C++ 이름을 찾는다.

| 옛 이름 | 새 위치 |
|---|---|
| INTERFACE_SPEC, EVENT_SPEC, THREADING_MODEL, STATE_MACHINE, MEMORY_MANAGEMENT, DATA_MODEL, DATABASE_SCHEMA, docs/architecture/DESIGN.md | docs/DESIGN.md 인터페이스·이벤트·스레드·상태·메모리·데이터 모델·DB 스키마 부분 (§0 처리 흐름은 이 문서) |
| ARCHITECTURE, MODULE_BOUNDARIES | 이 문서 (§7) |
| ERROR_HANDLING, SECURITY, CODING_RULES, BUILD, DEPENDENCIES, MEMORY_THREAD_RULES, ACCESSIBILITY, DESIGN_OWNERSHIP | docs/ENGINEERING.md (디자인 권한은 AGENTS.md) |
| PRD, ROADMAP / SRS, FEATURE_SPEC, NFR | docs/PRD.md / docs/SRS.md |
| TEST_PLAN, TEST_CASES, PERFORMANCE_TEST, BENCHMARK_BASELINE, FAULT_INJECTION, QUALITY_GATES, DEFINITION_OF_DONE, REVIEW_CHECKLIST | docs/TESTING.md |
| OPEN_QUESTIONS, TRACEABILITY | harness/PROGRESS.md |
| WORKFLOW, AGENT_ROLES, WORKTREE_RULES, FAILURE_POLICY, CONTEXT_MAP, prompts, templates | harness/WORKFLOW.md (CONTEXT_MAP은 AGENTS.md 표) |
| tasks/*.md | harness/TASKS.md |
| EVAL_SPEC | harness/EVALS.md |
