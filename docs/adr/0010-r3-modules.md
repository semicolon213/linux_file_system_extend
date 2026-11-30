# ADR-0010 R3 모듈 배치: disk·pre·dev, git CLI, 디스크 집계 규칙

상태: 승인 (2026-11-30, Coordinator, R3 계약. 범위는 사용자 결정 2026-11-30 "R3 범위")

## 맥락
R3는 새 시스템 패키지 없이 하는 MVP다(PROGRESS 결정 기록 "R3 범위"). 디스크 분석(DISK-001/003/004/006/007/008/010/011/014), 미리보기 확장(PRE-004/009/010/015), 개발 도구(DEV-004/005/006/008/012/013)는 새 기능 영역이고, 검색·휴지통·이력·비교는 기존 모듈을 넓힌다. 이미 설치된 것은 glibmm/giomm(Glib::Regex, GPatternSpec, Gio::Subprocess), gdk-pixbuf(gtkmm 의존), cairomm, SQLite다. libgit2, libarchive, GtkSourceView, VTE, Poppler는 설치되어 있지 않고 R3에서 들이지 않는다.

SRS 공통 계약이 직접 걸린다. 디스크: "논리 크기와 할당 크기 구분; 하드 링크 중복 집계 방지; 기본적으로 마운트 경계 유지". 개발 도구: "명령은 argv로 실행; 명시적 사용자 실행만 허용". 미리보기: "크기 제한 및 취소". 그리고 R2 QA N2(기준 스냅샷 순회가 EACCES 외 오류 한 번에 조용히 끝남)는 `std::filesystem::recursive_directory_iterator`가 오류 뒤 계속 걸을 수 없어서 생겼다. 새 순회 코드에서 같은 문제를 다시 만들지 않아야 한다.

## 결정
1. 새 모듈 셋을 둔다(ARCHITECTURE §1·§3).
   - `src/disk`(`filescope::disk`): 사용량(statvfs), 디렉터리 용량 분석 worker, treemap 배치 순수 함수. 의존 core, GLib(glibmm), sigc++. mon의 루트 크기 색인(ADR-0006)과 합치지 않는다.
   - `src/pre`(`filescope::pre`): RFC 4180 CSV 파서, xxd 형식 HEX 서식, 바이트 구간 읽기. 의존 core, GLib(glibmm)만. GTK·gdk-pixbuf는 쓰지 않는다. 이미지 미리보기(PRE-004) 디코드는 R2 패널처럼 ui가 `Gdk::Pixbuf`로 한다.
   - `src/dev`(`filescope::dev`): `.git` 찾기, git 상태·로그 파싱과 실행, 프로젝트 표지 감지, 외부 편집기 실행. 의존 core, GLib/GIO(giomm), sigc++.
2. 기존 모듈 확장: 검색 조건(정규식·glob·크기·날짜·내용)은 search, 지정 위치 복원·충돌 정책·목록 거르기는 trash, 바이너리 비교는 diff(`compare_binary`, 순수 함수), 타임라인·이름 추적·체크포인트는 his(DB 스키마 v2)에 둔다. 다른 모듈 사이 의존은 늘리지 않는다.
3. git은 libgit2가 아니라 `git` 실행 파일을 argv로 부른다.
   - 실행은 `Gio::Subprocess`(argv 배열)만 쓴다. `system`, `popen`, `g_spawn_command_line_*`, `Glib::spawn_command_line_*`, `sh -c`는 쓰지 않는다(check-architecture.sh 검사).
   - 기계 형식만 읽는다: `git status --porcelain=v2 -z --branch`, `git log`의 고정 `--format`(필드 0x1F, 레코드 0x1E). 경로는 원본 바이트로 받는다(`-z`, quotepath 영향 없음).
   - 고정 인자와 환경: `git -C <repo> --no-optional-locks -c core.fsmonitor=false -c log.showSignature=false -c color.ui=false ...`, 환경 `LC_ALL=C`, `GIT_TERMINAL_PROMPT=0`, `GIT_OPTIONAL_LOCKS=0`. 사용자 경로 인자는 `--` 뒤에 둔다(공개 API 경로는 절대 경로라 `-`로 시작하지 않는다).
   - 한도: 실행당 10초(넘으면 프로세스를 끝내고 FAILED "timeout"), 표준 출력 16MiB(넘으면 TOO_LARGE).
   - `PATH`에 git이 없으면 상태·로그는 NOT_SUPPORTED다. `.git` 찾기와 프로젝트 감지는 파일 시스템만 보므로 git 없이도 된다.
4. 디스크 집계 규칙(DISK 공통 계약, DESIGN 인터페이스 §12):
   - 순회는 dirfd 기반이다. `openat(O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC)` → `fdopendir`, 항목마다 `fstatat(AT_SYMLINK_NOFOLLOW)`. 심볼릭 링크는 따라가지 않는다.
   - 마운트 경계: root와 `st_dev`가 다른 디렉터리는 들어가지 않고 `mount_points`에 적는다.
   - 크기는 정규 파일만 센다. 논리 크기 = `st_size`, 할당 크기 = `st_blocks * 512`. 디렉터리·링크·특수 파일 자체의 블록은 넣지 않는다.
   - 하드 링크: `st_nlink > 1`인 정규 파일은 `(st_dev, st_ino)` 집합으로 처음 만난 경로에만 더한다. 집합에는 nlink > 1인 파일만 넣는다(메모리).
   - 빈 파일은 크기 0인 정규 파일, 빈 폴더는 읽기에 성공했고 항목이 0개인 디렉터리, 끊어진 링크는 링크 대상 `fstatat`(따라감)이 ENOENT·ENOTDIR·ELOOP인 링크다.
   - 순회 오류: EACCES·EPERM 디렉터리는 `denied`에 적고 계속한다. ENOENT·ENOTDIR(순회 중 사라짐)은 조용히 건너뛴다. 그 밖의 오류는 그 하위만 건너뛰고 `errors` 수를 올린 뒤 계속한다. 순회 전체를 멈추는 것은 취소와 root 열기 실패뿐이다. his 기준 스냅샷 순회(R3-T00)도 같은 규칙을 따른다.
5. 이력 이름 추적(HIS-015)은 기존 버전 행을 고쳐 쓰지 않고 `renames` 표를 덧붙인다. 조회할 때 이름 변경 사슬을 거슬러 이전 경로의 버전을 함께 보인다(DESIGN DB §9).

## 대안
- disk를 mon 크기 색인에 붙임: mon 색인은 감시 루트만, 경로마다 집계(E-7), 할당 크기 없음이다. 감시하지 않는 폴더 분석과 하드 링크 1회 집계를 하려면 색인 규칙을 바꿔야 하고 1분봉 불변식(ADR-0006)이 흔들린다. 기각.
- `du` 실행 결과 파싱: 상위 N개, 확장자, 빈 폴더, 끊어진 링크를 얻으려면 결국 직접 걸어야 한다. 로캘·옵션 차이도 있다. 기각.
- `std::filesystem::recursive_directory_iterator`: 오류 뒤 계속 걸을 수 없고(R2-N2), `O_NOFOLLOW` dirfd 순회처럼 경로 교체(TOCTOU)를 막지 못한다. 새 코드에서 쓰지 않는다.
- libgit2: 새 패키지(libgit2-dev)이고 Ubuntu 22.04(1.1)와 24.04(1.7)의 API가 다르다. 사용자가 실제로 쓰는 git과 설정(safe.directory, 확장)이 다르게 동작할 수 있다. R3에서 기각, 필요하면 R4에서 다시 본다.
- `git status --porcelain=v1`: 브랜치·ahead/behind 머리가 없고 이름 변경 원래 경로 구분이 약하다. v2 + `-z`를 택한다.
- pre에서 `Gdk::Pixbuf`로 이미지 디코드: 모듈 규칙상 gdk-pixbuf는 GTK로 본다(ARCHITECTURE §1 diff 행과 같음). ui가 디코드한다.
- 이름 변경 때 versions.path를 새 경로로 고쳐 씀: 새 경로에 이미 버전이 있으면(덮어쓰는 mv) 번호가 충돌하고, 옛 경로 타임라인이 사라진다. 덧붙이는 표가 단순하고 되돌릴 수 있다. 기각.
- libarchive(PRE-014, docx·odt 비교), GtkSourceView(PRE-002): 새 패키지라 R3-T12 선택 과제로 미룬다. VTE(DEV-001~003), Poppler(PRE-005), GStreamer는 R4 이후.

## 결과
- 새 시스템 패키지는 없다. 실행 시 `git`이 있으면 DEV 상태·로그를 쓸 수 있다(ENGINEERING 의존성).
- 남는 위험: 신뢰하지 않는 저장소의 `.gitattributes` filter 드라이버는 `git status`가 파일을 다시 해시할 때 실행될 수 있다. `core.fsmonitor`는 끄지만 filter는 이름을 미리 알 수 없어 끌 수 없다. 터미널에서 그 폴더에 `git status`를 치는 것과 같은 수준의 위험이며, 상태 조회는 현재 사용자 소유 저장소에서만 자동으로 한다(미결 E-16).
- 할당 크기는 btrfs 압축·reflink 공유 블록을 반영하지 못한다(파일마다 st_blocks). 측정값은 "이 파일들이 차지하는 블록의 합"이다(미결 E-17).
- mon 루트 총용량(ADR-0006)은 경로마다 집계를 그대로 둔다. E-7의 "(dev, ino) 집계로 교체"는 disk 분석에만 적용하고 1분봉은 바꾸지 않는다.
- 검증: disk는 sparse 파일·하드 링크·링크 루프·권한 000·순회 중 삭제 fixture, dev는 고정 출력 골든 파싱과 임시 `git init` 저장소(git 없으면 NOT_RUN 사유), pre는 사람이 쓴 골든 파일(TESTING §9).
