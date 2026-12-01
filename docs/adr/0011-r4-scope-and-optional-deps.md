# ADR-0011 R4 범위와 선택 의존성: 색인 DB 분리, 디렉터리 스냅샷 v3, automation·arc 모듈

상태: 승인 (2026-12-01, Coordinator, R4 계약. 범위는 사용자가 결정을 추천안에 맡김, PROGRESS 결정 기록 "R4 범위")

## 맥락
R3 기본 범위(R3-T00~T11)가 병합됐고 마감(2026-12-08)까지 기능을 더 넣는다. R3에서 미룬 것 가운데 새 패키지 없이 할 수 있는 것(색인 검색 SRC-013~015, 디렉터리 스냅샷·복원 HIS-013/014, 휴지통 자동 정리·용량 제한·보호 파일 TRASH-009/010/012, 파티션 DISK-002, 중복 DISK-012)과 새 패키지가 필요한 것(libarchive: PRE-014·docx/odt 비교·ARC-016, GtkSourceView 4: PRE-002, Poppler: PRE-005, VTE: DEV-001~003)이 섞여 있다. 패키지 설치는 사용자가 `sudo`로 해야 하고 에이전트는 `sudo`를 쓰지 않는다(AGENTS.md). WSL Ubuntu-24.04의 시스템 SQLite(3.45.1)에 FTS5와 trigram 토크나이저가 있음을 확인했다(Ubuntu 22.04는 3.37.2, trigram은 3.34부터).

걸리는 기존 규칙: SQLite는 `src/his`만 include한다(ARCHITECTURE §1). his DB는 단일 writer이고 손상 시 새로 만든다(상태 §3). 외부 프로그램은 argv로만 실행한다(ADR-0010 결정 3). SRS 자동화 공통 계약은 "기본 비활성; dry-run, 반복 제한, 작업별 승인; 자동 영구 삭제 금지", 압축 공통 계약은 "절대 경로, .. 탈출, 위험 링크 차단"이다.

## 결정
1. R4를 둘로 나눈다.
   - R4-A(새 패키지 없음, 바로 착수): SRC-013/014/015, HIS-013/014, TRASH-009/010/012, DISK-002/012, AUTO-004/008과 그 화면.
   - R4-B(선택 의존성, 사용자 설치 뒤): libarchive(PRE-014, docx·odt 내부 텍스트 비교, ARC-016 경로 검사), GtkSourceView 4(PRE-002), poppler-glib(PRE-005), VTE 2.91(DEV-001/002/003). R3-T12(선택 과제)는 R4-B로 대체한다.
   - BACK 전부, AUTO의 나머지, GStreamer(PRE-012/013)는 R4에서도 미룬다.
2. 색인(SRC-013~015)은 his DB에 넣지 않고 search 모듈이 따로 여는 `index.db`에 둔다. search는 `sqlite3.h`를 include할 수 있다(his와 search 둘만).
   - 색인은 다시 만들 수 있는 캐시다. his DB와 나누면 색인 손상·용량 초과·스키마 변경 때 `index.db`만 지우고 다시 만들 수 있고 이력은 그대로다. 큰 트리 색인 쓰기가 his 단일 writer(이벤트 기록·캡처)를 막지 않는다. his migration(v3)과 search 작업이 같은 파일을 만지지 않아 병렬로 할 수 있다.
   - 내용 색인은 FTS5 `tokenize='trigram case_sensitive 0'`이다. 한글은 unicode61 토크나이저에서 어절 하나가 토큰이라 부분 일치가 안 된다. trigram은 언어와 관계없이 부분 문자열(3글자 이상)을 찾고 R3 내용 검색(SRC-005, 부분 일치)과 뜻이 같다. 3글자 미만 내용 질의는 색인을 쓰지 않고 R3 순회 검색으로 한다.
   - 이름 색인은 FTS에 넣지 않고 일반 표의 casefold 이름 열을 `instr`로 찾는다(1~2글자 이름도 찾아야 함, 50만 행 순회는 수십 ms).
   - 색인 대상은 사용자가 켠 감시 루트뿐이다(기본 꺼짐). 감시가 이벤트 동기화(SRC-015)의 전제이고, 감시하지 않은 동안의 변경은 다시 감시할 때 (size, mtime) 비교 재탐색으로 맞춘다.
   - 열 때 FTS5나 trigram이 없으면(`CREATE VIRTUAL TABLE` 실패) Index::open이 NOT_SUPPORTED이고 ui는 R3 순회 검색만 쓴다.
3. 디렉터리 스냅샷(HIS-013/014)은 his DB 스키마 v3에 둔다. 내용은 기존 블롭 저장소(sha256 내용 주소, ref_count)를 함께 쓴다. 스냅샷 항목도 ref_count를 올리므로 보관 한도 정리가 스냅샷이 쓰는 블롭을 지우지 않는다.
   - 스냅샷에 담지 못한 항목(제외 경로, 한도 초과, 읽는 중 바뀜, 링크·특수 파일)도 "보관 안 됨" 항목으로 적는다. 복원은 스냅샷에 없는 항목만 "추가 항목"으로 보므로, 담지 못한 파일을 휴지통으로 보내는 일이 없다.
   - 복원은 계획(dry-run) → 확인(CONFIRMED) → 실행 순서다. 실행은 계획을 믿지 않고 다시 계산한다. 덮어쓸 현재 파일은 PRE_RESTORE 버전으로 먼저 보관하고 `fs::install_file`로 쓴다. 추가 항목 처리는 선택이며 `fs::trash`(휴지통)만 쓰고 영구 삭제하지 않는다.
4. 휴지통 정책(TRASH-009/010/012)은 trash 모듈이 `$XDG_CONFIG_HOME/filescope/trash.ini`(Glib::KeyFile, 원자적 저장, nav 즐겨찾기와 같은 방식)에 둔다. 자동 정리·용량 제한은 기본 꺼짐이고 켤 때 영구 삭제라는 확인을 한 번 받는다. 그 뒤 실행은 저장된 동의로 CONFIRMED를 넘긴다. 보호 항목은 자동 정리·용량 제한·비우기에서 빠지고 선택 삭제만 가능하다.
5. 디스크: 파티션(DISK-002)은 `/proc/self/mountinfo` 파서(순수 함수)와 마운트마다 `statvfs`다. 원격·FUSE 파일 시스템(nfs, cifs, smb3, sshfs 등)은 statvfs가 멈출 수 있어 기본으로 부르지 않는다. 중복(DISK-012)은 크기 → 앞 64KiB SHA-256 → 전체 SHA-256 3단계이며 해시는 his와 같은 `Glib::Checksum`(SHA-256)을 쓴다(새 해시 코드 없음). 순회 규칙은 ADR-0010 결정 4 그대로이고 같은 (dev, ino)는 중복이 아니다.
6. 자동화는 AUTO-004(확장자 조건)와 AUTO-008(이동) 두 개만 한다. 사용자가 누를 때만 도는 "정리 규칙" 한 번 실행이다.
   - 이유: 확장자 규칙은 disk·search의 확장자 규칙을 다시 쓰고, 이동은 `fs::move`(충돌 정책, 대상 재검증, job 진행·취소)를 그대로 쓴다. 트리거(AUTO-002/003)가 없으니 순환 방지(AUTO-017)가 필요 없고, 규칙 저장(AUTO-001)이 없으니 새 영속 데이터도 없다. 공통 계약의 dry-run(계획 미리보기), 작업별 승인(누를 때마다 확인), 반복 제한(한 번에 5000개), 자동 영구 삭제 금지(이동만)를 모두 지킨다. AUTO-015(시뮬레이션)는 공통 계약의 dry-run으로 일부 겹치지만 별도 기능 ID로 주장하지 않는다.
   - 모듈 이름은 `src/automation`(`filescope::automation`)이다. `auto`는 C++ 예약어라 이름 공간으로 쓸 수 없다. 의존은 core, fs, job, GLib.
7. 선택 의존성(R4-B)은 모두 빠져도 빌드와 모든 게이트가 통과해야 한다.
   - 루트 CMake가 `pkg_check_modules(<X> QUIET IMPORTED_TARGET <pc>)`로 찾고(`libarchive`, `gtksourceview-4`, `poppler-glib`, `vte-2.91`), 옵션 `FILESCOPE_WITH_<X>`(기본 ON, 끄면 찾지 않음)를 둔다. 찾으면 INTERFACE 타깃 `filescope_opt_<x>`가 그 패키지 링크와 `FILESCOPE_HAVE_<X>=1` 정의를 싣는다. 모듈 CMake는 그 타깃이 있을 때만 링크한다(루트와 모듈 소유권 분리 유지, ADR-0004).
   - libarchive가 없으면 `src/arc`를 빌드하지 않는다. 기능 코드는 `#if FILESCOPE_HAVE_<X>`로 감싸고 없으면 그 화면 요소를 숨긴다(R3의 git 없음은 비활성 표시였지만, 빌드 시 없는 기능은 사용자가 할 수 있는 일이 없으므로 숨긴다).
   - 패키지 없는 구성을 검증하는 `make minimal`(모든 `FILESCOPE_WITH_*` OFF, 별도 빌드 디렉터리, build·test·architecture·e2e)을 둔다. 패키지가 있는 구성은 기존 `make verify`다.
8. 압축은 새 모듈 `src/arc`(`filescope::arc`, 의존 core·GLib·libarchive)다. R4는 읽기만 한다: 목록, 항목 하나를 메모리로 읽기(4MiB 상한), docx·odt 문단 텍스트 추출(GMarkup, 새 XML 라이브러리 없음). 디스크로 풀기(추출)는 R4에 없다. ARC-016은 항목 이름 검사 함수(`is_safe_entry_name`: 절대 경로, `..` 요소, NUL, 빈 이름 거부)와 링크·장치 항목 표시로 다룬다. 위험 항목은 목록에 표시만 하고 읽기를 거부한다. 나중에 추출을 넣으면 같은 함수를 거친다.
9. GtkSourceView·Poppler·VTE는 ui만 include한다(gtkmm 래퍼가 없어 C API를 `Glib::wrap`·`gobj()`로 쓴다). VTE 셸은 `getpwuid(getuid())->pw_shell`을 argv 하나로 실행하고(`-c` 없음, 비어 있으면 터미널 비활성), 탐색기 → 터미널 방향은 새 탭의 작업 디렉터리로만 넘긴다. 셸 입력으로 `cd`를 흘려 넣지(`vte_terminal_feed_child`) 않는다(경로에 줄바꿈이 있으면 명령이 실행된다). 터미널 → 탐색기 방향은 OSC 7(`current-directory-uri-changed`)을 받아 이동 제안 또는 사용자가 켠 따라가기로만 한다.

## 대안
- 색인을 his DB v3에 넣음: 손상 시 이력까지 새로 만들게 되고, 색인 쓰기가 his 단일 writer를 막는다. migration이 his 작업에 묶여 병렬 작업이 안 된다. 기각.
- 새 모듈 `src/idx`: search 질의와 색인 질의 결과(Hit)가 같아 경계가 늘기만 한다. search 안에 둔다.
- FTS5 unicode61: 한글 부분 일치 불가. 기각. FTS5 contentless(`content=''`): 22.04 SQLite에 `contentless_delete`가 없어 행 삭제가 번거롭다. 본문을 FTS 표에 두고 크기 상한으로 다룬다.
- 스냅샷을 tar 묶음 파일로 저장: 같은 내용이 버전·스냅샷마다 중복 저장되고 새 형식 코드가 필요하다. 블롭 저장소 재사용이 단순하다. 기각.
- 휴지통 정책을 ui의 window.ini에: 정리 계획을 GTK 없이 테스트할 수 없다. trash 모듈 파일로 둔다.
- AUTO-002(이벤트 트리거) 포함: 순환 방지(AUTO-017)와 반복 제한이 함께 필요해 비싸다. 기각. AUTO-001(규칙 저장) 포함: 새 영속 형식·편집 화면이 필요하다. 기본 템플릿과 실행마다 고치기로 대신한다.
- 선택 패키지를 REQUIRED로: 설치하지 않은 환경(채점 환경, Ubuntu 22.04 최소 설치)에서 빌드가 깨진다. 기각.
- libgit2(R3에서 기각): 다시 보지 않는다.

## 결과
- 새 필수 패키지 없음. 선택 패키지 4개는 사용자가 설치한다(Ubuntu 24.04: `sudo apt install libarchive-dev libgtksourceview-4-dev libpoppler-glib-dev libvte-2.91-dev`).
- `index.db`는 his와 같은 데이터 디렉터리(`$XDG_DATA_HOME/filescope`, 0700)에 있다. 색인 본문은 사용자 파일 내용의 사본이므로 his 제외 경로(DB §8)를 똑같이 적용한다. 같은 목록을 search와 his가 따로 구현하므로 두 모듈 테스트가 DB §8 표의 같은 사례를 확인한다(shortcut: 목록이 바뀌면 두 곳을 함께 고친다. 세 번째 사용처가 생기면 core로 옮긴다).
- his DB v3를 R3 앱이 열면 NOT_SUPPORTED로 이력이 꺼진다(DB §4, 되돌리기 미지원).
- VTE·Poppler는 자체 스레드를 쓰고 시스템 라이브러리라 sanitizer 보고가 생길 수 있다. 억제는 그 라이브러리 이름으로만 하고 Coordinator가 승인한다(미결 E-21).
- OSC 7은 셸이 보내야 한다(Ubuntu bash는 `/etc/profile.d/vte-2.91.sh`). 보내지 않는 셸이면 터미널 → 탐색기 연동만 없다(미결 E-20).
- 검증: search 색인은 임시 data_dir의 실제 FTS5, his v2→v3 migration fixture, disk mountinfo 골든과 중복 fixture(하드 링크·같은 크기 다른 내용·앞 64KiB 같고 뒤가 다른 파일), arc는 사람이 만든 악성 아카이브 fixture(절대 경로, `../`, 링크, 큰 압축 비율), 선택 기능은 `make minimal`과 `make verify` 두 구성(TESTING §10).
