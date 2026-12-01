# 검증: 게이트, 완료 조건, 테스트

검증 문서는 이것 하나다. 강제는 `Makefile` 대상과 `scripts/`가 하며 이 문서는 무엇을 언제 돌리는지 정한다. 명령은 WSL `Ubuntu-24.04`에서 실행한다(AGENTS.md "명령").

## 1. 품질 게이트

| 게이트 | 명령 | 통과 기준 | 필수 대상 |
|---|---|---|---|
| G1 빌드 | `make build` | 종료 코드 0, 프로젝트 코드 경고 없음(경고=오류) | 모든 구현 작업 |
| G2 단위 | `make test` | 관련 테스트 전체 성공(라벨 `unit`) | 모든 구현 작업 |
| G3 통합 | `make integration` | 실제 임시 파일 시스템 시나리오 성공(라벨 `integration`) | 모든 구현 작업 |
| G4 스타일·의존성 | `make format-check lint architecture` | 위반 없음. `architecture`는 `scripts/check-architecture.sh`(모듈 금지 include, `_internal.hpp`/`_testing.hpp` 규칙, 비 ui 모듈의 gtkmm include 금지, `sqlite3.h`는 `src/his/`만, R2: libayatana-appindicator는 `src/ui/`만, diff·his·search·trash 금지 의존) | 모든 구현 작업 |
| G5 메모리 | `make asan ubsan` | sanitizer 오류 없음(누수 포함, `scripts/lsan.supp`는 GLib/GTK/glibmm/gtkmm 전역 할당만 억제). UBSan은 `-fno-sanitize-recover=undefined`로 첫 오류에서 테스트가 실패해야 한다 | C++ 코드 변경 |
| G6 동시성 | `make tsan` | 관련 모듈 경쟁 상태 없음 | 동시성 변경 |
| G7 GUI | `make e2e` | Xvfb 실행(`scripts/e2e-smoke.sh`), 사용자 시나리오 및 캡처 검증 | UI 변경 |
| G8 부하 | `make stress benchmark` | 합의된 기준 충족, 수치는 §5 형식으로 기록 | 성능·감시 변경 |

- `make verify`는 build, test, format-check, lint, architecture, asan, ubsan, tsan, e2e를 차례로 실행한다(G1, G2, G4~G7). G3·G8은 따로 실행한다.
- `integration`·`stress`·`benchmark`는 `ctest --preset debug -L <라벨> --no-tests=error`라 해당 라벨 테스트가 없으면 비0으로 끝난다. 이 경우 BLOCKED(또는 NOT_RUN)이며 PASS가 아니다. 해당 없음은 QA 근거와 함께 N/A로 적는다.
- 통합 시 적용 가능한 게이트 전체를 다시 실행한다. sanitizer는 별도 빌드에서 실행한다. 로그와 SHA를 보존한다.
- C++ sanitizer: 프리셋마다 `-fsanitize=<종류> -fno-omit-frame-pointer`를 컴파일과 링크 모두에 준다(libstdc++ 컨테이너 포함). UBSan은 `-fno-sanitize-recover=undefined`. TSan은 기존처럼 `setarch -R`로 실행한다. glibmm/gtkmm/sigc++는 계측되지 않은 시스템 라이브러리이므로, 그 안에서 난 TSan 보고를 억제해야 하면 `tests/tsan.supp`(Makefile tsan 타깃이 TSAN_OPTIONS로 적용)에 항목마다 이유를 적고 Coordinator 승인을 받는다(프로젝트 코드 보고는 억제 금지). 승인된 항목: `race:^g_queue_pop_tail$`(GLib 스레드 풀 큐 노드 해제 오탐, E-10, 8388c6c). 억제는 배포판 GLib(디버그 심볼 없음)에서 그대로 통과해야 한다. GUI LSan(E10)은 `scripts/lsan.supp`의 시스템 라이브러리 항목(fontconfig 캐시)만 억제한다. GLib 할당자를 거친 프로젝트 누수는 억제하지 않는다.

## 2. 완료 조건 (Definition of Done)

- 요구사항 ID와 수용 조건이 모두 연결됨.
- 정상·실패·경계 테스트 작성 및 실행.
- 메모리 소유권, 오류 반환, 취소 및 정리 경로 검토.
- 적용 가능한 Quality Gate 통과 및 증거 제출.
- UI 변경은 캡처, 키보드 탐색, 빈 화면·오류·로딩 검증 포함.
- 독립 QA가 동일 SHA를 PASS 판정.
- 통합 회귀 검사 성공 및 추적 문서 갱신.
미완료 항목이 있으면 DONE으로 이동하지 않는다.

## 3. 리뷰 체크리스트 (독립 QA)

- [ ] 요구사항과 diff 일치, 범위 외 변경 없음
- [ ] 실패 반환값(`core::Result`) 및 errno 처리, `Glib::Error`를 경계에서 잡음, 모듈·스레드 경계를 넘는 예외 없음
- [ ] RAII(앱 코드에 `new`/`delete`/`malloc` 없음), FD·watch·스레드 종료 경로 확인
- [ ] GTK 메인 스레드 규칙 및 큐 크기 제한
- [ ] 심볼릭 링크, 경로 탈출, 권한, 덮어쓰기 검증
- [ ] inotify 이동 cookie, overflow, 재귀 감시 누락 대응
- [ ] 외부 수정 충돌 및 취소 시 데이터 보존
- [ ] 실제 테스트 결과와 SHA 확인
- [ ] UI 상태·접근성·스크린샷 확인 (해당 시)
- [ ] 민감 정보 로그 노출 및 실제 사용자 파일 접근 없음
- [ ] 메모리·동시성: 소유권(값·unique_ptr·EventPtr), 잠금 순서와 잠금 중 금지 호출, 다른 스레드에서 sigc++·GTK 접근 없음, 소멸(shutdown) 반환 후 신호 없음(docs/DESIGN.md 메모리·스레드 부분)

## 4. 테스트 전략

GLib unit, 실제 임시 디렉터리 integration, Xvfb GUI smoke 및 실제 Ubuntu Wayland 수동 검증. 생성/수정/이동/삭제 외부 명령 테스트, overflow 강제 주입, 권한 오류, ENOSPC 모의, symlink loop, archive traversal, 취소 및 종료 경쟁. 실제 홈/시스템 경로 변경 금지. QA는 구현과 분리.

- 디렉터리·이름·라벨 규칙과 임시 경로·조건 대기 규칙은 docs/ARCHITECTURE.md §4.
- 함수별 최소 테스트(정상 1개 이상, 대표 실패 1개 이상, 권한 오류는 `chmod 000`, root면 skip)는 docs/ENGINEERING.md 오류 §6.
- 평가 시나리오 E01~E10은 harness/EVALS.md.

## 5. 성능 테스트와 기준 성능

1만/10만 파일 fixture, 초당 1000 이벤트, 10GB 복사(여유 용량 확인), 24시간 soak. monotonic clock으로 P50/P95/P99, RSS, CPU, queue depth, overflow 기록. NFR 목표와 비교. VM/호스트 사양 및 반복 횟수 기록.

기준 성능 기록 항목: SHA, Ubuntu, kernel, CPU, RAM, FS, fixture, 명령, 반복 횟수, 원시 결과, P95를 최초 실행 시 기록. 미측정은 NOT_RUN.

| 측정 | SHA | 환경 | 결과 |
| --- | --- | --- | --- |
| R2-T04 his 기록 부하(G8), 1회 | a0a85b1 | WSL Ubuntu-24.04, 디버그 빌드, ext4 임시 디렉터리 | 1,000건/초 10초 10,000건 전부 기록, 미기록 최대 100, 커밋 지연 P95 7.429ms(100건 단위 제출→flush, 단조 시계), 체크포인트 후 DB 1,466,368B, HIS_BACKLOG 0. 1MiB 블롭 100개 캡처 0.769초(130.12MiB/s) |
| R2-T05 기준 스냅샷 2만 파일, 작업자 보고 | 74fcebe | WSL Ubuntu-24.04, 디버그 빌드 | 46.381초(431개/초), 순회 중 load_history_async 응답 1.748ms(기준 1초) |
| R2-T08 1만 파일 재귀 검색, 작업자 보고 | 51cac30 | WSL Ubuntu-24.04, 디버그 빌드 | 2.018초, signal_hits 20묶음 |

## 6. 장애 주입

watch overflow synthetic injection 및 실제 부하 별도 검증; SQLite busy, 디스크 부족, 권한 거부, 파일 작업 중 외부 삭제, worker 취소, 강제 종료. 원본 보존과 gap 표시, 재동기화 확인.

## 7. 테스트 카탈로그

- docs/SRS.md의 기능 ID마다 테스트 ID `TC-<기능 ID>`가 하나 있다(394개, SRS 표 "완료 판정" 열).
- 각 TC의 기본 내용: 해당 기능의 정상 경로를 임시 fixture에서 실행하고 결과를 확인한다. 해당 기능에 적용되는 권한 오류, 취소, 외부 변경 및 모듈 공통 계약을 검증한다. 세부 입력/기대값은 구현 전 작업 명세에서 확정한다.
- 확정된 세부 Given/When/Then은 harness/TASKS.md 각 작업의 수용 조건이 정본이고, 요구사항·작업·테스트 연결은 harness/PROGRESS.md 추적표에 둔다.
- 현재 상태: 모든 TC가 NOT_RUN이다. 독립 QA가 실행해 PASS를 판정하면 추적표에 결과를 적는다.

## 8. R2 테스트 (제안, 2026-11-25)

R2 범위와 TC ID: TC-HIS-001, 005, 007, 008, 009, 011, 012, TC-MON-022, TC-TRASH-001, 002, 003, 005, 006, TC-SRC-001, 003, 004, TC-PRE-001, 003, TC-UI-012, 트레이·요약 창(기능 ID 없음, PRODUCT.md). 세부 Given/When/Then은 harness/TASKS.md R2 작업이 정본이다. 규칙은 §1~§7 그대로이고 아래만 더한다.

- 데이터 경로: his 테스트는 `Options::data_dir`를 `g_dir_make_tmp()` 아래로 준다. XDG_DATA_HOME도 임시 경로로 바꾼다(휴지통 테스트와 같음). 실제 `~/.local/share/filescope`를 만들지 않는다.
- DB 강제 종료 복구 (NFR-014): 테스트가 `fork()`한 자식에서 History를 열고 이벤트 기록·캡처를 반복하다가 부모가 SIGKILL한다(무작위 시점 20회). 또 `his_testing.hpp` 장애 지점(블롭 rename 뒤 커밋 전, 커밋 뒤 unlink 전)에서 자식이 `_exit`한다. 다시 연 뒤 `PRAGMA integrity_check`가 ok, blobs 행마다 파일 있음, 행 없는 블롭 파일 없음, tmp/ 비어 있음, ref_count가 versions 수와 같음을 확인한다.
- orphan 정리: 블롭 디렉터리에 행 없는 64자 hex 파일, tmp/ 잔여 파일, 행은 있는데 파일이 없는 블롭을 만들어 두고 열기 → 각각 삭제, 삭제, 행 정리. 64자 hex가 아닌 파일은 남는다.
- migration: user_version 0 DB → v1, 코드보다 큰 user_version → NOT_SUPPORTED이고 파일 바이트 불변. 손상 파일(무작위 바이트) → `history.db.corrupt-*`로 옮기고 새 DB.
- busy: 테스트가 별도 sqlite 연결로 `BEGIN EXCLUSIVE`를 쥔 채 기록 요청 → 재시도 뒤 DEGRADED, 잠금 해제 후 다음 기록 성공 → READY.
- 권한: data_dir를 0755로 만들어 두면 열 때 0700으로 고쳐짐. 생성 파일 모드 0600. 다른 소유자 디렉터리는 root가 필요하므로 NOT_RUN 사유 기록.
- diff 골든 테스트: `tests/diff/golden/<사례>.{before,after,expected}`. expected는 사람이 쓴 unified 형식(머리 `@@ -a,b +c,d @@`, 줄 기호)이고 구현 출력을 그대로 복사해 만들지 않는다. 사례: 빈 파일 양쪽, 한쪽만 빈 파일, 끝 줄바꿈 없음, CRLF, 같은 줄 반복, md 문서(제목·목록 수정), 비 UTF-8(→ BINARY). 성질 검사: 무작위 작은 입력 500쌍에서 결과를 before에 적용하면 after이고 added+deleted가 O(NM) LCS로 구한 최소값과 같다. 이미지 비교는 코드로 만든 RGBA 버퍼(한 칸만 바꿈, 크기 다름, 임계값 경계)로 검사하고 디코더를 쓰지 않는다.
- 트레이 테스트 한계: Xvfb와 `dbus-run-session`에는 StatusNotifier 호스트가 없어 AppIndicator가 표시줄에 연결되지 않는다. 그래서 (1) 메뉴 항목 목록을 만드는 순수 함수는 단위 테스트, (2) 연결 없음에서 창 닫기 = 종료(R1 동작 유지)는 ui-interaction, (3) 연결 있음 동작(창 닫아도 감시 유지, 메뉴로 다시 열기·종료)은 테스트용 `org.kde.StatusNotifierWatcher`를 같은 세션 버스에 띄워 재현하고, 재현이 안 되면 NOT_RUN 사유를 적고 실제 Ubuntu 수동 검증으로 넘긴다. 아이콘 모양과 Yaru 메뉴 표시는 수동 검증만 한다.
- 부하(G8): 초당 1000 이벤트 10초 동안 record_events → 미기록 이벤트 최대치, 기록 지연 P95, DB 크기, HIS_BACKLOG gap 발생 여부를 §5 형식으로 기록. 캡처 처리량(1MiB 파일 100개)과 기준 스냅샷 2만 파일 소요 시간도 기록한다. 측정 전 PASS 금지.

## 9. R3 테스트 (2026-11-30)

R3 범위와 TC ID: TC-SRC-002, 005, 006, 007, 008, 009, 012, TC-TRASH-004, 007, 008, 011, TC-HIS-002, 003, 006, 010, 015, TC-DISK-001, 003, 004, 006, 007, 008, 010, 011, 014, TC-PRE-004, 009, 010, 015, TC-DEV-004, 005, 006, 008, 012, 013, R2 QA N2(기능 ID 없음, R3-T00). 세부 Given/When/Then은 harness/TASKS.md R3 작업이 정본이다. 규칙은 §1~§8 그대로이고 아래만 더한다.

- G4 추가 검사(R3-T01): check-architecture.sh가 disk·pre·dev 금지 의존, src 전체의 셸 실행(`system(`, `popen(`, `g_spawn_command_line_`, `spawn_command_line_`, `"/bin/sh"`, `"sh", "-c"`), `git2.h` include를 거부한다. 위반 사례는 test_architecture.cpp가 임시 사본으로 확인한다.
- his migration v1→v2: 테스트가 DB §3 v1 스키마 SQL로 직접 만든 v1 DB fixture(RENAME·MOVE 이벤트, 제외 경로 old_path 포함)를 열기 → user_version 2, renames 채워짐(제외 경로 행 없음), files.moved_to 열 존재, 기존 versions·blobs 불변. user_version 3 → NOT_SUPPORTED, 파일 바이트 불변. migration 트랜잭션 안의 장애 지점(`his_testing.hpp`, 채우기 직후 커밋 전)에서 자식이 `_exit` → 다시 열면 v1이었다가 정상 migration, integrity_check ok.
- disk fixture: sparse 파일(`ftruncate`로 10MiB, 쓴 블록 없음 → logical 10MiB, allocated 거의 0), 같은 파일의 하드 링크 3개(한 번만 집계, hardlinks_deduplicated 2), 디렉터리 링크 루프, 끊어진 링크·루프 링크, 빈 파일·빈 폴더, 권한 000 디렉터리(root면 skip), 확장자 표 사례(`.bashrc`, `a.TAR.GZ`, `noext`, 17바이트 확장자). 마운트 경계는 root 없이 만들 수 없으므로 `disk_testing.hpp`의 st_dev 덮어쓰기로 확인하고, 실제 마운트(`/proc` 등) 확인은 NOT_RUN 사유와 함께 수동 기록으로 넘긴다. 기대값은 테스트가 lstat으로 따로 계산한 값과 비교한다(구현 함수 재사용 금지).
- pre 골든 테스트: `tests/pre/golden/<사례>.{csv,expected}`와 `<사례>.{bin,hex}`. expected는 사람이 쓴 것이고 구현 출력을 복사하지 않는다. CSV 사례: RFC 4180 예시(따옴표 안 쉼표·줄바꿈·`""`), CRLF/LF 혼합, BOM, 마지막 줄바꿈 없음, 필드 수가 다른 행, 빈 필드·빈 줄, 닫는 따옴표 뒤 글자(error_record), 끝나지 않은 따옴표, 비 UTF-8(NOT_SUPPORTED), 잘림 셋. HEX 사례: 0바이트, 1바이트, 15·16·17바이트, 모든 바이트 0x00~0xff, base_offset 0xfffffff0(9자리 넘어감), group_bytes 1·4·16. 이 환경에 `xxd`가 있으면 기본 옵션 사례를 `xxd` 출력과 바이트 비교하는 검사를 더하고, 없으면 그 검사만 NOT_RUN.
- dev 테스트: 파서는 고정 출력 골든(`tests/dev/golden/`, 사람이 쓴 status v2 `-z` 바이트·log 바이트: 1·2·u·?·! 레코드, 공백·비 UTF-8 경로, 이름 변경 origPath, detached, initial, upstream 없음, ahead/behind, 빈 출력, 잘린 레코드). 실행 테스트는 임시 디렉터리에 `git init`으로 저장소를 만든다. `HOME`·`XDG_CONFIG_HOME`은 임시 경로, `GIT_CONFIG_GLOBAL=/dev/null`, `GIT_CONFIG_NOSYSTEM=1`, 커밋 작성자는 `-c user.name=t -c user.email=t@t`로 준다. git이 없으면 실행 테스트는 NOT_RUN 사유를 남기고 파서 테스트만 돈다. NOT_SUPPORTED는 `PATH`를 빈 임시 디렉터리로 바꿔 확인한다. 셸 미사용 확인: 경로에 `$(touch pwned)`, `;`, 공백, 따옴표가 든 저장소에서 status가 성공하고 `pwned` 파일이 생기지 않는다. `core.fsmonitor`를 저장소 설정에 넣어도 실행되지 않는다(표지 파일이 생기지 않음).
- 검색 조건: 정규식 오류(`[`)는 start가 FAILED, 시간이 오래 걸리는 패턴(`(a+)+$`와 긴 이름)에서 검색이 끝나고 취소가 1초 안에 듣는다. 내용 검색 fixture는 UTF-8 텍스트, NUL 포함, 비 UTF-8, 4MiB 초과, FIFO(막히지 않음)를 섞는다.
- 부하·성능(G8): disk 1만·10만 파일 fixture 분석 시간과 RSS 증가, 1만 파일 내용 검색 시간, 타임라인 20만 이벤트 DB에서 subtree 조회 시간을 §5 형식으로 기록한다. 측정 전 PASS 금지. 판정 기준이 없는 항목은 수치만 기록한다(미결 E-18).
- ui(R3-T09~T11): 루트 DESIGN.md R3 화면이 승인되기 전에는 시작하지 않는다. treemap은 칸 수·accessible 설명·키보드 이동을 ui-interaction으로, 모양은 캡처와 수동 검증으로 확인한다. Quick Look은 Space 열기·닫기와 포커스 복귀를 ui-interaction으로 확인한다.

## 10. R4 테스트 (2026-12-01)

R4 범위와 TC ID. R4-A: TC-SRC-013, 014, 015, TC-HIS-013, 014, TC-TRASH-009, 010, 012, TC-DISK-002, 012, TC-AUTO-004, 008. R4-B(선택 의존성): TC-PRE-014, 002, 005, TC-ARC-016, TC-DEV-001, 002, 003. 세부 Given/When/Then은 harness/TASKS.md R4 작업이 정본이다. 규칙은 §1~§9 그대로이고 아래만 더한다.

- G4 추가 검사(R4-T00): check-architecture.sh가 search의 `sqlite3.h`는 통과시키고(his·search 둘만), automation 금지 의존과 다른 모듈의 `automation/`·`arc/` include를 거부한다. (R4-T10) `archive.h`·`archive_entry.h`는 src/arc만, `gtksourceview/`·`poppler.h`·`glib/poppler.h`·`vte/`는 src/ui만, 그리고 그 include가 `#if FILESCOPE_HAVE_<X>` 안에 있는지 확인한다. 위반 사례는 test_architecture.cpp가 임시 사본으로 확인한다.
- 선택 의존성 두 구성(R4-B): 패키지가 있는 구성은 `make verify`, 없는 구성은 `make minimal`(모든 `FILESCOPE_WITH_*` OFF, 별도 빌드 디렉터리, build·test·architecture·e2e)이다. R4-B 작업은 둘 다 0이어야 완료다. 없는 구성에서 선택 기능 테스트는 건너뛰지 않고 "그 기능 화면 요소가 없음"을 확인하는 테스트로 바뀐다. 패키지가 설치되지 않은 환경에서 있는 구성 검사는 NOT_RUN(사유: 패키지 없음)이다.
- 색인 DB(R4-T01): 실제 시스템 SQLite의 FTS5를 쓴다(가짜 금지). data_dir는 임시 경로. trigram 사례: 한글 부분 문자열("파일시스템" 안의 "시스템"), 영문 대소문자 무시, 3글자 미만 내용 질의 FAILED, 사용자 입력의 FTS 연산자 문자(`"`, `*`, `AND`, `NEAR(`)가 연산자로 해석되지 않음. 동기화는 실제 `mon::Watcher`를 ui 순서로 이어(R2-T05처럼) 만들기·수정·이름 변경·삭제·디렉터리 이동 뒤 2초 안에 질의 결과에 반영되는지 본다. 손상 fixture(앞 100바이트를 덮어쓴 index.db)와 user_version 2 fixture를 열면 새로 만들어진다. FTS5가 없는 SQLite는 이 환경에서 만들 수 없으므로 NOT_SUPPORTED 경로는 `search_testing.hpp`의 실패 주입으로 확인한다. 제외 경로 표(DB §8)는 his 테스트와 같은 사례 목록으로 `is_index_excluded`를 확인한다.
- his migration v2→v3(R4-T02): 테스트가 DB §3·§9 SQL로 직접 만든 v2 DB fixture(버전·renames·checkpoints 포함)를 열기 → user_version 3, 새 표 둘, 기존 행 불변. user_version 4 → NOT_SUPPORTED, 파일 바이트 불변. migration 트랜잭션 안 장애 지점과 스냅샷 만들기 도중(블롭 쓰기 뒤 COMMIT 전) `_exit` → 다시 열면 integrity_check ok, 블롭 불변식 성립, orphan 없음, 스냅샷 행 없음. ref_count 재계산이 버전 + 스냅샷 항목 합과 같다.
- 디렉터리 스냅샷 fixture: 일반 파일, 하위 디렉터리, 빈 디렉터리, 제외 경로(`.git/`, `.env`), 8MiB 초과 파일, 링크, FIFO, 권한 000 파일. 복원 사례: 바뀐 파일·지운 파일·지운 디렉터리·새로 생긴 파일·새로 생긴 디렉터리·파일 ↔ 디렉터리로 바뀐 경로, trash_extra 켬·끔. 보관 안 됨 항목은 어떤 경우에도 휴지통으로 가지 않는다(가장 중요한 불변식, 성질 검사로도 확인). HOME·XDG_DATA_HOME은 임시 경로(fs::trash가 임시 휴지통에 넣는다).
- 휴지통 정책(R4-T03): 임시 XDG 휴지통에 `.trashinfo` DeletionDate를 직접 쓴 fixture로 나이를 만든다(시계를 바꾸지 않음, plan_cleanup은 now_us 인자). 용량 사례는 크기를 아는 파일·디렉터리 트리. 보호 항목은 cleanup·empty 뒤에도 남는다. trash.ini 깨진 값(음수, 문자, 범위 밖)은 그 키만 기본값과 warning.
- disk(R4-T04): mountinfo 골든(`tests/disk/golden/mountinfo_*.txt`, 사람이 쓴 것: `\040` 공백 경로, 선택 필드 0·여러 개, bind 마운트, fuse.sshfs, nfs4, fuseblk, tmpfs, 깨진 줄)과 expected. 실제 `/proc/self/mountinfo`로 list_partitions가 `/` 항목을 담는지(WSL에서도) 확인한다. 중복 fixture: 같은 내용 3개, 같은 크기 다른 내용, 앞 64KiB가 같고 마지막 바이트만 다른 1MiB 파일 둘(전체 해시에서 갈림), 하드 링크(중복 아님), 0바이트 파일(제외), 순회 중 내용이 바뀌는 파일(테스트 훅). 기대값은 테스트가 따로 계산한 SHA-256(`Glib::Checksum`을 테스트에서 직접 호출, 구현 함수 재사용 금지).
- automation(R4-T05): plan은 파일 시스템 없이(lstat 대상 경로만 임시 디렉터리) 표 사례로, apply는 임시 디렉터리에서 실제 job 큐로. 확장자 판정은 disk 확장자 사례(`.bashrc`, `a.TAR.GZ`)와 같은 결과여야 한다.
- arc(R4-T11): 악성 아카이브 fixture는 테스트가 libarchive 쓰기 API로 실행 중에 만든다(바이너리 파일을 저장소에 넣지 않음): 절대 경로 `/etc/x`, `../x`, `a/../../x`, `\..\x`, 심볼릭 링크·하드 링크 항목, 문자 장치 항목, 1바이트 → 100MiB로 풀리는 항목(4MiB에서 TOO_LARGE, 메모리 증가 기록), 암호화 zip(만들 수 있을 때만, 아니면 NOT_RUN), 깨진 zip. docx·odt fixture는 최소 XML을 zip으로 만든다(사람이 쓴 expected 문단 목록).
- ui(R4-T06·T07·T12·T13): 루트 DESIGN.md R4 화면(2026-12-01 추천안 채택)이 기준이다. 색인 사용 여부(결과 띠 "색인" 표시), 스냅샷 복원 미리보기 수, 정리 규칙 미리보기 수, 중복 묶음 수는 ui-interaction으로, 모양은 캡처와 수동 검증으로 확인한다. 터미널은 Xvfb에서 셸을 `SHELL`이 아니라 `pw_shell`로 띄우므로 테스트는 `/bin/bash`가 있는 환경에서만 돌고(없으면 NOT_RUN), 탭을 닫은 뒤와 창 종료 뒤 셸 자식이 남지 않는지(`/proc`로 부모가 앱인 프로세스) 확인한다.
- 부하·성능(G8): 색인 1만·10만 파일 첫 색인 시간·index.db 크기·질의 시간(이름, 본문), 디렉터리 스냅샷 2천·2만 파일 만들기·계획 시간, 중복 찾기 1만 파일(같은 크기 묶음 비율을 기록) 시간을 §5 형식으로 기록한다. 측정 전 PASS 금지(미결 E-19).
