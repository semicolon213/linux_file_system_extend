# 기술 설계 (내부)

이 문서는 내부 기술 설계다. 루트 `DESIGN.md`는 시각 디자인(Impeccable, 사용자 소유)으로 별개 문서다.

- 상태: R1 계약 제안(ARCH-001, 2026-11-24), C++17 + gtkmm-3.0 판(ADR-0007, ADR-0008, 2026-11-24). R2 계약 제안(2026-11-25, ADR-0009): 인터페이스 §3·§4·§7의 "R2 추가", §8~§11, 이벤트 §10, 스레드·상태·메모리의 R2 항목, 데이터 모델 R2, DB 스키마. R3 계약(2026-11-30, ADR-0010): 인터페이스 §7~§11의 "R3 추가", §12 disk·§13 pre·§14 dev, 이벤트 §10의 R3 항목, 스레드·메모리·데이터 모델의 R3 항목, DB §9 스키마 v2. R4 계약(2026-12-01, ADR-0011): 인터페이스 §7·§8·§10·§11·§12의 "R4 추가", §15 automation·§16 arc(R4-B 선택), 이벤트 §10의 R4 항목, 스레드·메모리·데이터 모델의 R4 항목, DB §10 스키마 v3, DB §11 색인 DB. R1·R2·R3 계약은 바꾸지 않고 더하기만 한다(예외: R4 trash `empty`의 보호 항목 제외, 인터페이스 §11 R4 추가). 계층·모듈 배치·빌드 타깃은 docs/ARCHITECTURE.md, 결정 근거는 docs/adr/.
- 참조 표기: `DESIGN 인터페이스 §4`는 이 문서 "인터페이스" 부분의 §4를 뜻한다. 부분은 인터페이스, 이벤트, 스레드, 상태, 메모리, 데이터 모델, DB 스키마 순서다.
- 시그니처·수치를 바꾸려면 Coordinator 승인과 이 문서 갱신이 먼저다.

## 인터페이스 (R1 공개 API, R2·R3·R4 추가)

시그니처를 바꾸려면 Coordinator 승인과 이 부분 갱신이 먼저다. 아래 선언은 헤더에 들어갈 공개 부분이며, private 멤버와 구현 세부(pimpl 여부 등)는 구현 작업이 정한다.

### 인터페이스 §0 공통 규칙

- 언어: C++17. 이름 공간 `filescope::<모듈>`(core, job, fs, mon, nav, dash, ui, R2: his, diff, search, trash, R3: disk, pre, dev, R4: automation, arc). 자동화 모듈은 `auto`가 C++ 예약어라 `automation`으로 한다. 검색 모듈(기능 ID SRC)의 디렉터리와 이름 공간은 `src/src/`와 겹치지 않게 `search`로 한다. 공개 헤더 `src/<m>/<m>.hpp`(core는 여러 개), 내부 헤더 `*_internal.hpp`, 테스트 전용 헤더 `*_testing.hpp`(ADR-0008).
- 이름: 타입 `CamelCase`, 함수·변수 `snake_case`, `enum class` 값은 문서 용어와 같은 대문자(`ErrorCode::NOT_FOUND`, `JobState::QUEUED`, `EventKind::CREATE`). 이 덕분에 문서의 `PARTIAL`, `NOT_CONFIRMED`, `ACTIVE` 같은 표기가 코드 이름과 같다.
- 오류: 실패할 수 있는 함수는 `core::Result<T>`(성공 값 없음은 `core::Result<void>`)를 돌려준다. 실패는 `core::Error{code, message}` 하나로 표현하고 다른 오류 타입은 밖으로 내보내지 않는다(ADR-0002 원칙, ADR-0008 표현). 공개 함수와 신호 슬롯 밖으로 예외를 내보내지 않는다. glibmm/giomm의 `Glib::Error`는 그 호출을 감싼 함수에서 잡아 `core::error_from_glib()`로 바꾼다. 실패할 수 없는 함수는 `noexcept`를 붙일 수 있다(메모리 부족은 예외 아님, 아래 메모리 §1).
- 경로: `std::string`은 Linux 원본 바이트 경로(UTF-8 보장 없음, 내부 NUL 불허)다. 공개 API의 경로 인자는 절대 경로여야 한다(`core::validate_absolute`). 이름 인자(`name`)는 경로 구분자 없는 한 요소다. 화면 표시 문자열(`Glib::ustring`)은 ui가 `Glib::filename_display_name()`으로 만든다. 공개 API는 경로를 `Glib::ustring`으로 받거나 돌려주지 않는다. "없음"은 `std::optional`로 표현한다. 단 빈 문자열이 유효한 값이 될 수 없는 경로 필드(Event의 path·old_path, Progress::current_path)는 빈 문자열이 "없음"이다.
- 소유권: 반환 값은 값(`std::string`, `std::vector`, 구조체)이나 `std::unique_ptr`로 호출자에게 넘어간다. 입력 참조(`const T&`)는 호출 동안만 빌린다. 이벤트는 불변 공유 `core::EventPtr`(`std::shared_ptr<const core::Event>`). GObject는 `Glib::RefPtr`. 공개 API에 소유 raw 포인터가 없다. 스레드나 신호를 가진 객체(JobQueue, Watcher, MainWindow)는 복사·이동 불가다. History, Bookmarks, Dash는 일반 값 타입이다.
- 스레드 표기: `[main]` 메인 스레드 전용, `[any]` 어느 스레드든 가능, `[worker]` 작업 본문 안에서만. 공개 신호·슬롯은 모두 기본 메인 컨텍스트(메인 스레드)에서 호출된다.
- 콜백: 메인 스레드에서 호출되는 공개 콜백은 sigc++다. 여러 구독자가 받는 통지는 `sigc::signal<void(Args...)>`(접근자 `signal_<이름>()`), 1회성 비동기 결과는 `sigc::slot<void(Args...)>` 인자다. 다른 스레드에서 실행되는 함수(작업 본문)만 `std::function`이다(ADR-0008). ui 객체는 `sigc::trackable`(gtkmm 위젯은 이미 그렇다)에 `sigc::mem_fun`으로 연결해, 위젯이 먼저 사라지면 연결이 자동으로 끊기게 한다.
- 재진입: 신호 처리기 안에서 같은 객체의 공개 함수(cancel, remove_root 등)를 불러도 된다. 모듈 객체의 소멸자(또는 `shutdown()`)가 반환한 뒤에는 그 객체의 신호가 다시 호출되지 않는다. 신호 처리기 안에서 그 객체를 소멸시키지 않는다(다음 메인 루프 반복으로 미룬다).
- sigc++ 표기: libsigc++ 2.10의 함수형 표기 `sigc::signal<void(Args...)>`를 쓴다. 2.x 구표기 `sigc::signal<void, Args...>`와 같은 뜻이다. 대상 Ubuntu의 sigc++에서 함수형 표기가 컴파일되지 않으면 구표기로 바꾸고 Coordinator에 보고한다.

옛 C 이름과의 대응 (ADR, harness 기록의 옛 이름을 읽을 때):

| C (ADR-0002~0006, 이전 작업 기록) | C++ |
|---|---|
| `GError` + `FS_ERROR` 도메인, `FsErrorCode` `FS_ERROR_X` | `core::Error`, `core::ErrorCode::X` |
| `gboolean f(..., GError **error)` | `core::Result<void> f(...)` |
| `fs_set_error_from_errno`, `fs_propagate_gio_error` | `core::error_from_errno`, `core::error_from_glib` |
| `fs_path_*` | `core::validate_absolute`, `core::validate_name`, `core::path_join`, `core::canonicalize`, `core::is_ancestor`, `core::check_protected`, `core::check_access` |
| `FsEntry`, `FsFileType`, `FsWatchId` | `core::Entry`, `core::FileType`, `core::WatchId` |
| `FsEvent` + `fs_event_ref/unref` + getter, `fs_event_new_internal` | `core::Event`(공개 불변 구조체) + `core::EventPtr`, `core::make_event` |
| `FsJobQueue`, `FsJob`, `FsJobFunc` + `data`/`data_free` | `job::JobQueue`, `job::Job`, `job::JobBody`(`std::function`, 캡처가 data) |
| `fs_ops_*`, `FS_OPS_FLAG_CONFIRMED` | `fs::*`, `fs::Confirmation::CONFIRMED` |
| `FsWatcher`, `fs_mon_testing.h` | `mon::Watcher`, `mon/mon_testing.hpp` |
| `FsNavHistory`, `FsNavBookmarks`, `fs_nav_*` | `nav::History`, `nav::Bookmarks`, `nav::*` |
| `FsDash`, `FsDashCandle`, `FsDashCounts` | `dash::Dash`, `dash::Candle`, `dash::Counts` |
| `fs_ui_main_window_new`, `fs_ui_shutdown` | `ui::MainWindow::create`, `ui::MainWindow::shutdown` |
| `[main]` 콜백 + `user_data` | sigc++ 신호·슬롯 |
| `g_main_context_invoke_full` (스레드 → 메인) | `Glib::Dispatcher` + 잠금 아래 메시지 큐 |

### 인터페이스 §1 core (`src/core/`)

core는 GLib/glibmm(+ 오류 변환용 GIO 상수)만 쓴다. GTK·gtkmm·sigc++ 신호는 쓰지 않는다.

#### core/error.hpp
```cpp
namespace filescope::core {

enum class ErrorCode {
    FAILED,            // 분류 불가 (errno는 message에)
    NOT_FOUND,         // ENOENT
    PERMISSION_DENIED, // EACCES, EPERM, EROFS
    EXISTS,            // EEXIST, ENOTEMPTY(덮어쓰기 대상)
    NOT_DIRECTORY,     // ENOTDIR
    IS_DIRECTORY,      // EISDIR
    NO_SPACE,          // ENOSPC, EDQUOT (파일 쓰기)
    IO,                // EIO
    CROSS_DEVICE,      // EXDEV (fs 내부 폴백 판단용, 사용자에게 거의 노출 안 됨)
    LOOP,              // ELOOP, O_NOFOLLOW 위반
    NAME_TOO_LONG,     // ENAMETOOLONG, NAME_MAX/PATH_MAX 초과
    INVALID_PATH,      // 상대 경로, 빈 이름, '/', ".", "..", 내부 NUL, 자기 안으로 이동
    PROTECTED_PATH,    // SEC-003
    NOT_CONFIRMED,     // SEC-002: 위험 작업에 확인 없음
    NOT_SUPPORTED,     // 휴지통 미지원, 특수 파일 복사 등
    CONFLICT,          // 읽은 뒤 외부에서 바뀜 (FS-005 저장)
    TOO_LARGE,         // 텍스트 읽기 한도 초과
    CANCELLED,         // 사용자 취소
    WATCH_LIMIT,       // inotify_add_watch ENOSPC (max_user_watches)
    TOO_MANY_OPEN,     // EMFILE, ENFILE, inotify_init1 EMFILE
    PARTIAL,           // 일괄 작업 일부 실패 (항목별 결과 참조)
};

struct Error {
    ErrorCode code = ErrorCode::FAILED;
    std::string message; // 진단용 영어 한 줄 "<op>: <경로 표시형>: <strerror>" (ENGINEERING 오류 §3)
};

// 성공 값 T 또는 Error. C++17에 std::expected가 없어 core가 std::variant 위에 둔다.
template <typename T> class [[nodiscard]] Result {
  public:
    Result(T value);       // 암시적: return value; 로 성공
    Result(Error error);   // 암시적: return error; 로 실패
    bool ok() const noexcept;
    explicit operator bool() const noexcept; // ok()
    const T &value() const &;  // ok()가 아니면 계약 위반 → std::abort()
    T &value() &;
    T &&value() &&;
    const Error &error() const &; // ok()이면 계약 위반 → std::abort()
};
template <> class [[nodiscard]] Result<void> {
  public:
    Result() noexcept;     // 성공
    Result(Error error);
    bool ok() const noexcept;
    explicit operator bool() const noexcept;
    const Error &error() const &;
};

ErrorCode error_code_from_errno(int errnum) noexcept;                                  // [any]
// errno → 코드 + message "<op>: <path 표시형>: <strerror>"
Error error_from_errno(int errnum, std::string_view op, const std::string &path);       // [any]
// Glib::Error(G_IO_ERROR, G_FILE_ERROR, G_KEY_FILE_ERROR 등) → Error. 원본 message 보존
// G_IO_ERROR_NOT_SUPPORTED → NOT_SUPPORTED, G_IO_ERROR_CANCELLED → CANCELLED, 그 외 대응은 ENGINEERING 오류 §1
Error error_from_glib(const Glib::Error &error);                                        // [any]
Error make_error(ErrorCode code, std::string message);                                  // [any]

} // namespace filescope::core
```

#### core/path.hpp (경로 검증, SEC-001/003)
```cpp
namespace filescope::core {

Result<void> validate_absolute(const std::string &path); // [any] 절대·내부 NUL 없음·길이 ≤ PATH_MAX-1
Result<void> validate_name(const std::string &name);     // [any] 비지 않음, '/'·NUL 없음, "."/".." 아님, ≤ NAME_MAX 바이트
std::string path_join(const std::string &dir, const std::string &name); // [any]
// 정규화: 중복 '/', ".", ".." 를 문자열로만 정리(링크는 해석 안 함)
std::string canonicalize(const std::string &path);                       // [any]
bool is_ancestor(const std::string &ancestor, const std::string &path) noexcept; // [any] 같거나 하위면 true, 정규화된 입력 기준

enum class PathOp {
    READ,   // 탐색·읽기: 보호 경로에서도 허용
    WRITE,  // 생성·이름 변경·저장·복사 대상
    REMOVE, // 삭제·휴지통·이동 원본
};

// SEC-003. 보호 규칙은 ENGINEERING 보안 §2. 위반이면 PROTECTED_PATH
Result<void> check_protected(const std::string &path, PathOp op); // [any]
// SEC-001 사전 점검(UI 버튼 활성화용, 권고). 실제 판정은 작업 syscall 결과가 우선한다
Result<void> check_access(const std::string &path, PathOp op);    // [any]

} // namespace filescope::core
```

#### core/types.hpp
```cpp
namespace filescope::core {

using WatchId = std::uint32_t; // 감시 루트 ID, 0은 무효. mon이 발급하고 Event가 참조

enum class FileType { REGULAR, DIRECTORY, SYMLINK, OTHER };

struct Entry {
    std::string name;                     // 원본 바이트 이름
    FileType type = FileType::OTHER;      // lstat 기준
    FileType target_type = FileType::OTHER; // 심볼릭 링크면 stat 기준 대상 종류, 끊긴 링크는 OTHER
    bool is_broken_link = false;
    bool is_mount_point = false;          // st_dev가 부모와 다름
    bool is_hidden = false;               // 이름이 '.'로 시작
    std::uint64_t size = 0;               // lstat st_size
    std::uint32_t mode = 0, uid = 0, gid = 0;
    std::uint64_t dev = 0, ino = 0;       // 영구 ID 아님
    std::int64_t mtime_ns = 0;            // 1970 기준 ns
};

} // namespace filescope::core
```
Entry는 값 타입이다(복사·이동 자유, 해제 함수 없음).

#### core/fd.hpp
```cpp
namespace filescope::core {

// 파일 디스크립터 단독 소유. 소멸 시 close (EINTR 재시도 없음, Linux 규칙)
class UniqueFd {
  public:
    UniqueFd() noexcept = default;
    explicit UniqueFd(int fd) noexcept;
    UniqueFd(UniqueFd &&other) noexcept;
    UniqueFd &operator=(UniqueFd &&other) noexcept;
    UniqueFd(const UniqueFd &) = delete;
    UniqueFd &operator=(const UniqueFd &) = delete;
    ~UniqueFd();
    int get() const noexcept;        // 없으면 -1
    int release() noexcept;          // 소유 포기
    void reset(int fd = -1) noexcept;
    explicit operator bool() const noexcept;
};

} // namespace filescope::core
```
fs, mon, nav가 같은 RAII를 따로 만들지 않도록 core에 둔다. `DIR *`는 `std::unique_ptr<DIR, decltype(&closedir)>`로 감싼다(공개 타입 아님).

#### core/event.hpp
Event 구조와 kind는 DESIGN 이벤트 §1~2가 정본이다. Event는 공개 불변 구조체이며 getter와 별도 내부 헤더가 없다(C판의 `fs_event_internal.h`, getter, ref/unref는 `std::shared_ptr<const Event>`로 대체).
```cpp
namespace filescope::core {

using EventPtr = std::shared_ptr<const Event>;

// [any] Event 값을 옮겨 불변 공유 이벤트를 만든다. mon과 테스트(dash 테스트 포함)가 쓴다
EventPtr make_event(Event event);
const char *to_string(EventKind kind) noexcept; // [any] "CREATE" 등, 정적 문자열

} // namespace filescope::core
```

### 인터페이스 §2 job (`src/job/job.hpp`)

```cpp
namespace filescope::job {

using JobId = std::uint64_t; // 0은 무효

enum class JobState {
    QUEUED, RUNNING, PAUSED /* R1 미사용, JOB-006 예약 */,
    CANCELLED, FAILED, DONE,
};

struct Progress {
    std::uint64_t bytes_done = 0;
    std::int64_t bytes_total = -1;  // -1 = 미확정 → UI indeterminate
    std::uint32_t items_done = 0;
    std::int32_t items_total = -1;  // -1 = 미확정
    std::string current_path;       // 원본 경로, 없으면 빈 문자열
};

struct ItemResult {
    std::string path;                 // 원본 경로
    std::optional<core::Error> error; // 없으면 성공. 건너뜀은 EXISTS 등 원인 + skipped=true
    bool skipped = false;
};

class Job; // 작업 본문이 받는 worker 쪽 손잡이

// worker 스레드에서 실행되는 본문. 진행 보고는 Job의 report_*()로만 한다.
// 취소는 job.is_cancelled() 또는 job.cancellable()로 확인한다.
// 반환: 성공이면 Result<void>{}, 실패면 Error (취소는 CANCELLED).
// 본문이 필요한 데이터는 람다 캡처로 소유한다(C판의 data/data_free). 캡처는 이동 가능해야 하고,
// 복사할 수 없는 자원은 std::shared_ptr로 감싼다(std::function은 복사 가능 객체만 받는다).
using JobBody = std::function<core::Result<void>(Job &job)>;

class Job {
  public:
    const Glib::RefPtr<Gio::Cancellable> &cancellable() const noexcept; // [worker]
    bool is_cancelled() const noexcept;                                  // [worker]
    void report_total(std::int64_t bytes_total, std::int32_t items_total); // [worker]
    // 최근 진행 값을 덮어쓴다. current_path는 복사된다
    void report_progress(std::uint64_t bytes_done, std::uint32_t items_done,
                         const std::string &current_path);                 // [worker]
    void add_item_result(ItemResult result);                              // [worker]
};

class JobQueue {
  public:
    JobQueue();                 // [main] worker 스레드 1개 시작
    ~JobQueue();                // [main] shutdown()을 부른다
    JobQueue(const JobQueue &) = delete;
    JobQueue &operator=(const JobQueue &) = delete;

    // [main] 신규 제출 차단 → 실행 중 작업 취소 → worker 합류 → 대기 작업은 CANCELLED 통지 없이 폐기.
    // 모든 본문(JobBody와 캡처)은 이 안에서 메인 스레드에서 소멸한다. 반환 후 신호 없음. 두 번 불러도 된다.
    void shutdown();

    // [main] title: UI 표시용 UTF-8. 성공하면 body는 큐가 소유하고, 작업이 끝난 뒤 메인 스레드에서 소멸한다.
    // 실패(shutdown 중 → CANCELLED)하면 body는 이 호출 안에서 소멸한다.
    // QUEUED 상태 신호는 반환 전에 이 호출 안에서 동기로 보낸다.
    core::Result<JobId> submit(Glib::ustring title, JobBody body);
    // [main] 취소 요청. QUEUED면 즉시 CANCELLED, RUNNING이면 본문이 정리 후 CANCELLED. 이미 끝났거나 모르는 id면 false
    bool cancel(JobId id);
    JobState state(JobId id) const;                     // [main] 모르는 id → FAILED
    // [main] 끝난 작업의 항목별 결과 사본. 모르는 id이거나 끝나지 않았으면 빈 vector
    std::vector<ItemResult> results(JobId id) const;
    void forget(JobId id);                              // [main] 끝난 작업 기록 해제

    // [main에서 호출됨] error는 끝 상태(FAILED, CANCELLED)에서만 값이 있다
    sigc::signal<void(JobId, JobState, const std::optional<core::Error> &)> &signal_state();
    // [main에서 호출됨] progress는 호출 동안만 유효
    sigc::signal<void(JobId, const Progress &)> &signal_progress();
};

} // namespace filescope::job
```
- 동시 실행 1개(R1). 제출 순서(FIFO)대로 실행한다. JOB-009/010(우선순위, 동시성 설정)은 P1.
- 진행 신호는 작업당 최대 10Hz로 묶어 보내고, 종료 직전 마지막 값을 한 번 더 보낸다.
- 상태 신호 순서는 DESIGN 상태 §2의 전이만 따른다.
- 본문이 예외를 내보내면 worker 진입 함수가 잡아 FAILED(`FAILED`, message에 `what()`)로 처리한다. 예외를 계약 위반으로 보고 테스트에서 쓰지 않는다.

### 인터페이스 §3 fs (`src/fs/fs.hpp`)

```cpp
namespace filescope::fs {

// SEC-002: 영구 삭제·덮어쓰기·강제 저장에 필수. UI가 사용자 확인 후에만 CONFIRMED를 넘긴다
enum class Confirmation { NONE, CONFIRMED };

enum class ConflictPolicy {
    FAIL,      // 기본: 항목을 EXISTS로 실패 처리하고 다음 항목 진행
    SKIP,      // 건너뜀(skipped=true)
    KEEP_BOTH, // "이름 (1).확장자"부터 번호를 올려 비어 있는 이름 선택(2026-11-26 사용자 결정)
    OVERWRITE, // CONFIRMED 필요. 디렉터리→파일, 파일→디렉터리 덮어쓰기는 금지
};

// --- 동기 작업: 단일 syscall 수준. [any], R1 ui는 메인 스레드에서 호출 ---
// FS-001: O_CREAT|O_EXCL, 모드 0666 & ~umask. 반환: 생성된 절대 경로
core::Result<std::string> create_file(const std::string &dir, const std::string &name);
// FS-002: mkdir 0777 & ~umask
core::Result<std::string> create_dir(const std::string &dir, const std::string &name);
// FS-008: renameat2(RENAME_NOREPLACE). 같은 디렉터리 안에서만. 대상 존재 → EXISTS
core::Result<std::string> rename(const std::string &path, const std::string &new_name);
// FS-006 단일 항목: Gio::File::trash. 미지원이면 NOT_SUPPORTED (영구 삭제로 자동 전환 금지)
core::Result<void> trash(const std::string &path,
                         const Glib::RefPtr<Gio::Cancellable> &cancellable = {});

// 충돌 사전 조회: dest_dir 안에 sources의 basename과 같은 이름이 있는 sources 항목
core::Result<std::vector<std::string>> find_conflicts(const std::vector<std::string> &sources,
                                                      const std::string &dest_dir);

// --- FS-004/005 텍스트 ---
inline constexpr std::size_t kTextMaxBytes = 4u * 1024u * 1024u;

struct FileStamp { // 읽은 시점 식별. 저장 충돌 검사에 쓴다
    std::uint64_t dev = 0, ino = 0, size = 0;
    std::int64_t mtime_ns = 0;
    bool operator==(const FileStamp &other) const noexcept;
    bool operator!=(const FileStamp &other) const noexcept;
};

struct TextFile {
    std::string contents; // 바이트 그대로 (UTF-8 검사는 ui 책임)
    FileStamp stamp;
};

// 정규 파일만. 크기 > kTextMaxBytes → TOO_LARGE
core::Result<TextFile> read_text(const std::string &path);                       // [any]
// 같은 디렉터리 임시 파일에 쓰고 fsync 후 rename으로 교체, 원래 모드 유지.
// 현재 stamp가 expected와 다르면 쓰지 않고 CONFLICT. expected 없음(강제 저장)은 CONFIRMED 필요.
// 성공하면 새 stamp
core::Result<FileStamp> write_text(const std::string &path, const std::string &contents,
                                   const std::optional<FileStamp> &expected,
                                   Confirmation confirmation);                   // [any]

// --- 비동기 작업: job 큐에 제출. 검증 실패는 제출 전에 Error로 반환 [main] ---
// FS-009/012: 재귀 복사. 링크는 링크로 복사, 특수 파일은 항목 실패(NOT_SUPPORTED)
core::Result<job::JobId> copy(job::JobQueue &queue, const std::vector<std::string> &sources,
                              const std::string &dest_dir, ConflictPolicy policy,
                              Confirmation confirmation);
// FS-010/011/012: 같은 장치는 rename, EXDEV면 항목별 복사 완료 후 원본 삭제
core::Result<job::JobId> move(job::JobQueue &queue, const std::vector<std::string> &sources,
                              const std::string &dest_dir, ConflictPolicy policy,
                              Confirmation confirmation);
// FS-006/014: 여러 항목 휴지통. 미지원 항목은 항목 실패로 남긴다
core::Result<job::JobId> trash_many(job::JobQueue &queue, const std::vector<std::string> &paths);
// FS-007/014: 영구 삭제. CONFIRMED 아니면 NOT_CONFIRMED
core::Result<job::JobId> delete_permanently(job::JobQueue &queue,
                                            const std::vector<std::string> &paths,
                                            Confirmation confirmation);

} // namespace filescope::fs
```
- `sources`/`paths`는 제출 시 본문 캡처로 복사한다. 호출 뒤 호출자 vector를 바꿔도 된다.
- 모든 쓰기 작업은 시작 직전에 `core::validate_absolute`, `core::check_protected`를 다시 수행한다(SRS FS 공통 계약 "작업 전 대상 재검증").
- FS-003(기본 앱 열기)은 ui가 `Gio::AppInfo::launch_default_for_uri()`로 처리한다(디스플레이 문맥 필요). FS-013(다중 선택)과 FS-011 잘라내기 상태(앱 내부 클립보드)는 ui 책임이다.

#### R2 추가 (fs.hpp)

his 복원(HIS-011/012)과 trash 삭제(TRASH-005/006)가 파일을 직접 쓰지 않도록 fs에 둔다. 둘 다 동기 함수이며 worker나 his 스레드에서 부른다.
```cpp
namespace filescope::fs {

// [any] source(정규 파일)의 바이트를 target에 원자적으로 설치한다. target과 같은 디렉터리 임시 파일
// (.filescope-*)에 복사 → fsync → rename. mode가 있으면 그 권한 비트, 없으면 기존 target의 모드(없으면 0666 & ~umask).
// expected 있음: target의 현재 stamp가 다르면 쓰지 않고 CONFLICT, target 없음 → NOT_FOUND. rename으로 교체.
// expected 없음: target이 없어야 한다. renameat2(RENAME_NOREPLACE), 있으면 EXISTS.
// 검사: validate_absolute, check_protected(target, WRITE). 취소 → CANCELLED, 임시 파일 정리. 성공하면 새 stamp
core::Result<FileStamp> install_file(const std::string &target, const std::string &source,
                                     const std::optional<FileStamp> &expected,
                                     std::optional<std::uint32_t> mode,
                                     const Glib::RefPtr<Gio::Cancellable> &cancellable = {});
// [any] path(파일·링크·디렉터리)를 재귀로 영구 삭제한다. dirfd 순회, 링크는 따라가지 않는다.
// CONFIRMED 아니면 NOT_CONFIRMED, check_protected(path, REMOVE). 일부 실패해도 남은 항목을 계속 지우고 첫 오류를 돌려준다
core::Result<void> remove_tree(const std::string &path, Confirmation confirmation,
                               const Glib::RefPtr<Gio::Cancellable> &cancellable = {});

} // namespace filescope::fs
```
- 기존 `delete_permanently`의 본문과 같은 삭제 코드를 쓴다(새 구현을 따로 만들지 않는다).

### 인터페이스 §4 mon (`src/mon/mon.hpp`)

```cpp
namespace filescope::mon {

enum class WatchState { REGISTERING, ACTIVE, DEGRADED, RESYNCING, STOPPED, ERROR };

enum class WatchReason {
    NONE,
    USER,         // remove_root
    ROOT_DELETED, // 루트 DELETE_SELF
    ROOT_MOVED,   // 루트 MOVE_SELF
    UNMOUNTED,    // 루트 IN_UNMOUNT
    OVERFLOW,     // 커널 IN_Q_OVERFLOW 또는 전달 큐 포화
    WATCH_LIMIT,  // 하위 감시 일부 등록 실패
    LOST,         // 예상 못한 IN_IGNORED
    IO,           // 등록·재탐색 실패
};

enum class WatchMode { NON_RECURSIVE, RECURSIVE /* MON-018/019 */ };

struct WatchInfo {
    core::WatchId id = 0;
    std::string path;
    WatchMode mode = WatchMode::NON_RECURSIVE;
    WatchState state = WatchState::REGISTERING;
    WatchReason reason = WatchReason::NONE;
    std::uint32_t watch_count = 0; // 이 루트가 쓰는 inotify watch 수
    bool total_known = false;      // REGISTERING, STOPPED, ERROR, 재탐색 중이면 false
    bool total_partial = false;    // 감시 못 한 하위가 있어 합계가 일부만 (DESIGN 이벤트 §8)
    std::uint64_t total_bytes = 0; // 루트 총용량(정규 파일 st_size 합)
    std::uint64_t file_count = 0;  // 색인된 정규 파일 수
};

struct RootTotal {
    std::uint64_t total_bytes = 0;
    std::uint64_t file_count = 0;
    bool partial = false;
};

struct WatchUsage {
    std::uint32_t used = 0;  // 전체 watch 사용 수
    std::uint32_t limit = 0; // /proc/sys/fs/inotify/max_user_watches, 읽기 실패 시 0
};

class Watcher {
  public:
    // [main] inotify_init1(IN_NONBLOCK|IN_CLOEXEC) 후 watcher 스레드 시작. 실패 → Error
    // (EMFILE → TOO_MANY_OPEN). 생성자는 실패를 알릴 수 없으므로 팩터리로 만든다
    static core::Result<std::unique_ptr<Watcher>> create();
    // [main] 스레드 정지·합류, 모든 watch 해제, 미전달 배치 폐기. 반환 후 신호 없음
    ~Watcher();
    Watcher(const Watcher &) = delete;
    Watcher &operator=(const Watcher &) = delete;

    // [main] MON-020/021. 즉시 검사: 절대 경로, 존재하는 디렉터리(링크 따라가지 않음), 기존 루트와 겹치지
    // 않음(같거나 조상·자손이면 EXISTS). 통과하면 REGISTERING 상태로 ID 반환하고 등록 결과는
    // signal_state(ACTIVE/DEGRADED/ERROR)로 알린다
    core::Result<core::WatchId> add_root(const std::string &path, WatchMode mode);
    // [main] 감시 해제. STOPPED(USER) 상태 신호 후 ID 무효. 모르는 ID면 false
    bool remove_root(core::WatchId id);

    std::vector<WatchInfo> list_roots() const;               // [main] 현재 루트 사본
    WatchUsage usage() const;                                // [main] 상태 표시줄용
    // [main] 경로가 어떤 루트의 감시 범위 안인지 (ui "감시하지 않는 폴더" 띠). 없으면 0
    core::WatchId find_root(const std::string &path) const;
    // [main] 루트 총용량(DESIGN 이벤트 §8). main 쪽 사본이며 이미 전달된 마지막 이벤트(또는 상태 신호)
    // 시점 값이다. 모르는 ID이거나 total_known=false면 nullopt
    std::optional<RootTotal> root_total(core::WatchId id) const;

    // [main에서 호출됨] 배치 하나. vector는 호출 동안만 유효, 이벤트를 보관하려면 EventPtr를 복사한다
    sigc::signal<void(const std::vector<core::EventPtr> &)> &signal_events();
    // [main에서 호출됨] error: DEGRADED/ERROR/STOPPED(IO)에서 원인, 그 외 nullopt
    sigc::signal<void(const WatchInfo &, const std::optional<core::Error> &)> &signal_state();
};

} // namespace filescope::mon
```
- 루트 총용량이 정해지거나 크게 바뀌는 시점(REGISTERING→ACTIVE, RESYNC 완료)은 상태 신호의 WatchInfo로도 알린다. 이벤트별 변화는 Event의 size_delta/root_total로만 알린다(별도 신호 없음).

#### R2 추가: 일시 정지 (MON-022)

```cpp
namespace filescope::mon {
// WatchState에 PAUSED를 끝에 더한다: { REGISTERING, ACTIVE, DEGRADED, RESYNCING, STOPPED, ERROR, PAUSED }
class Watcher {
  public:
    // [main] 모든 루트의 이벤트 전달을 멈춘다. watcher 스레드는 계속 읽고 registry·크기 색인·동적 감시를
    // 갱신하지만 정규화한 이벤트(OVERFLOW·RESYNC_DONE 포함)를 버린다. ACTIVE·DEGRADED·RESYNCING 루트는
    // signal_state(PAUSED, reason NONE). 이미 일시 정지면 아무것도 하지 않는다
    void pause();
    // [main] 재개. PAUSED 루트를 내부 실제 상태(ACTIVE·DEGRADED, 재탐색 중이면 RESYNCING)로 알린다.
    // 상태 신호의 WatchInfo에 그 시점 총용량이 실린다. 일시 정지가 아니면 아무것도 하지 않는다
    void resume();
    bool paused() const; // [main]
};
}
```
- 일시 정지 중에도 STOPPED·ERROR 전이(루트 삭제·이동·해제, 감시 불가)는 그대로 알린다. 일시 정지 중 add_root한 루트는 등록을 마치면 PAUSED로 알린다.
- 일시 정지 중 유실(overflow)도 내부적으로 재탐색해 색인을 맞추지만 이벤트는 버린다. 버린 구간은 소비자가 PAUSED~재개 사이를 공백으로 본다(이벤트 §10).
- 버리는 이벤트도 원시 이벤트 정규화는 하므로 CPU 사용은 줄지 않는다. 감시를 아예 끄려면 remove_root다.

`src/mon/mon_testing.hpp` (tests 전용, 라이브러리에 포함):
```cpp
namespace filescope::mon::testing {
void inject_overflow(Watcher &watcher);                                  // [main] IN_Q_OVERFLOW 합성
void set_queue_capacity(Watcher &watcher, std::uint32_t capacity);       // [main] 포화 재현
void set_move_window_ms(Watcher &watcher, std::uint32_t ms);             // [main]
// [any] 정규화 단위 테스트용: 원시 struct inotify_event 버퍼를 넣고 기대 이벤트 열과 비교하는 입구는
// R1-T04가 이 헤더에 정한다(공개 API 아님)
}
```

### 인터페이스 §5 nav (`src/nav/nav.hpp`)

```cpp
namespace filescope::nav {

// 1회성 결과 슬롯. 메인 스레드에서 정확히 한 번 호출된다(취소되어도 CANCELLED로 호출).
// 슬롯이 끊긴 sigc::trackable(사라진 위젯)에 묶여 있었다면 호출은 아무 일도 하지 않는다
using ListDirSlot = sigc::slot<void(core::Result<std::vector<core::Entry>>)>;
using CompleteSlot = sigc::slot<void(core::Result<std::vector<std::string>>)>;

// [main] NAV-001/013/014: 디렉터리 목록. GIO 스레드 풀에서 openat+fdopendir+fstatat(AT_SYMLINK_NOFOLLOW).
// 항목 개별 stat 실패는 건너뛰지 않고 type=OTHER, size=0으로 남긴다.
// dirs_only: 트리용. show_hidden=false면 '.' 시작 이름 제외. "." ".."는 항상 제외.
// 실패: 권한 → PERMISSION_DENIED, 취소 → CANCELLED. slot은 worker에서 만지지 않는다
void list_dir_async(const std::string &path, bool show_hidden, bool dirs_only,
                    const Glib::RefPtr<Gio::Cancellable> &cancellable, ListDirSlot done);

// NAV-002: 탭 하나의 이동 이력. 순수 메모리, 파일 접근 없음. [any] (한 객체는 한 스레드에서만)
class History {
  public:
    static constexpr std::size_t kMaxEntries = 100;
    explicit History(std::string initial_path);
    const std::string &current() const noexcept;
    // 현재와 같으면 무시. 앞으로 이력 삭제. 최대 kMaxEntries, 넘으면 가장 오래된 것 삭제
    void push(const std::string &path);
    bool can_back() const noexcept;
    bool can_forward() const noexcept;
    std::optional<std::string> back();    // 불가하면 nullopt
    std::optional<std::string> forward(); // 불가하면 nullopt
};

// [any] 상위 경로, 루트 "/"면 nullopt. 이력에 push하는 것은 호출자
std::optional<std::string> parent(const std::string &path);

// [any] NAV-003: "/home/u/p" → {"/", "/home", "/home/u", "/home/u/p"}
std::vector<std::string> breadcrumb(const std::string &path);

// [main] NAV-004: 입력 문자열의 dirname을 읽어 basename 접두사로 시작하는 디렉터리 후보.
// 결과는 절대 경로, 이름순, 최대 max_results
void complete_async(const std::string &input, bool show_hidden, std::size_t max_results,
                    const Glib::RefPtr<Gio::Cancellable> &cancellable, CompleteSlot done);

// [any] NAV-005: Glib::get_home_dir() (HOME 환경 변수 우선, 테스트에서 임시 경로)
std::string home();

// NAV-010: 즐겨찾기. $XDG_CONFIG_HOME/filescope/bookmarks.ini (Glib::KeyFile), 원자적 저장. [main]
class Bookmarks {
  public:
    // 파일 없음은 빈 목록, 파싱 실패는 Error (원본 파일 덮어쓰지 않음)
    static core::Result<Bookmarks> load();
    const std::vector<std::string> &list() const noexcept;
    core::Result<void> add(const std::string &path); // 중복이면 EXISTS
    bool remove(const std::string &path);            // 없으면 false
    core::Result<void> save() const;                 // Glib::file_set_contents (원자적)
};

} // namespace filescope::nav
```
- NAV-006(멀티 탭)은 ui가 탭마다 History 하나를 둔다. NAV 공통 계약 "경로 접근 실패 시 기존 탭 유지": ui는 list_dir가 성공한 뒤에만 push와 모델 교체를 한다.
- 구현 메모: giomm-2.4에는 GTask 래퍼가 없으므로 nav는 C API `g_task_run_in_thread`를 내부에서 써도 된다. 결과 슬롯은 메인 스레드에서만 복사·호출한다.

### 인터페이스 §6 dash (`src/dash/dash.hpp`)

DASH-001(세션 집계), DASH-002(변경량 1분봉), DASH-003(이벤트 스트림 보관), 헤더 지표(최근 1분 이벤트, 반영 지연 P95)의 데이터 모델. GTK·파일 I/O·스레드를 쓰지 않는 순수 C++ 모듈이며 화면은 ui가 그린다. 한 Dash는 한 스레드(R1은 main)에서만 쓴다. 시간은 모두 호출자가 넘긴 값(테스트에서 고정 가능)을 쓴다.

```cpp
namespace filescope::dash {

struct Candle {
    std::int64_t minute_start_us = 0; // 벽시계(g_get_real_time) 기준 분 시작, 로컬 시간대와 무관한 UTC 60초 경계
    bool has_events = false;   // 이 분에 거래량이 있었나. false인 분은 봉을 그리지 않는다(시안)
    bool level_known = false;  // 시가~종가가 정해졌나(감시 루트 총용량이 하나라도 미상이면 false)
    bool has_gap = false;      // 이 분에 OVERFLOW가 있었다 (R1 화면 표시는 하지 않음, 데이터만)
    std::uint64_t open = 0, high = 0, low = 0, close = 0; // 바이트. 모든 감시 루트 총용량의 합
    std::uint32_t creates = 0, modifies = 0, deletes = 0; // 거래량: 정규화 이벤트 수 (CREATE·합성 CREATE / MODIFY / DELETE)
};

struct Counts { // 세션 누계 (DASH-001). moves = RENAME+MOVE+MOVED_IN+MOVED_OUT
    std::uint64_t creates = 0, modifies = 0, deletes = 0, moves = 0, attribs = 0;
};

class Dash {
  public:
    static constexpr std::uint32_t kMinCapacityMinutes = 30;
    static constexpr std::size_t kLatencySamples = 1024;
    // capacity_minutes: 보관할 분 수, 30 미만이면 30으로 올림. R1 ui는 60을 넘긴다
    explicit Dash(std::uint32_t capacity_minutes);

    // 루트 총용량 기준값. 루트 ACTIVE·RESYNC 완료 시 WatchInfo 값으로 호출. nullopt면 미상 처리
    void set_root_total(core::WatchId id, std::optional<std::uint64_t> total_bytes,
                        std::int64_t now_us);
    void remove_root(core::WatchId id, std::int64_t now_us);
    // mon signal_events의 배치를 그대로 넘긴다. 각 이벤트의 observed_at_us로 분을 정하고
    // root_total로 해당 루트 수준을 갱신해 고가·저가를 이벤트 단위로 반영한다
    void add_events(const std::vector<core::EventPtr> &events);
    // 이벤트가 없어도 분이 넘어가게 한다. ui가 1초 주기 타이머로 호출
    void tick(std::int64_t now_us);

    // 최근 n개 분(오래된 것부터, 현재 진행 중인 분 포함)
    std::vector<Candle> candles(std::uint32_t n) const;
    Counts counts() const;
    // now_us 기준 최근 60초 이벤트 수 (헤더 지표)
    std::uint32_t events_last_minute(std::int64_t now_us) const;
    // 반영 지연 표본(ui가 모델 반영 직후 monotonic 차이를 ns로 넘김). 최근 1024개로 P95 계산
    void record_latency(std::int64_t latency_ns);
    std::optional<std::int64_t> latency_p95_ns() const; // 표본 없으면 nullopt
};

} // namespace filescope::dash
```

봉 규칙(PRODUCT.md "변경량 1분봉"):
- 시가 = 그 분이 시작될 때의 총용량(= 직전 분 종가, 첫 분은 기준값), 고가/저가 = 그 분 안에서 관찰한 총용량의 최댓값/최솟값(시가 포함), 종가 = 그 분 마지막 총용량.
- 총용량 = 감시 루트별 마지막 root_total의 합. 루트 추가·제거·RESYNC는 수준을 바꾸지만 거래량은 늘리지 않는다.
- 이벤트의 root_total이 미상이면 그 루트 수준을 미상으로 두고, 해당 분의 level_known=false. 거래량은 계속 센다.
- 이벤트 observed_at_us가 현재 분보다 과거(시계 역행)면 현재 분에 넣는다. 보관 분 수를 넘으면 가장 오래된 분을 버린다(링 버퍼).
- OVERFLOW가 있던 분은 has_gap=true. 거래량은 받은 이벤트만 센다(유실분은 알 수 없음).

### 인터페이스 §7 ui (`src/ui/ui.hpp`)

```cpp
namespace filescope::ui {

class MainWindow : public Gtk::ApplicationWindow {
  public:
    // [main] app이 activate에서 호출. 모듈 객체(mon::Watcher, job::JobQueue, dash::Dash)는 창이 만들고 소유한다.
    // inotify 초기화 실패는 오류가 아니다: 경고 띠로 표시하고 창은 연다. Error는 창 자체를 만들 수 없을 때만
    static core::Result<std::unique_ptr<MainWindow>> create(const Glib::RefPtr<Gtk::Application> &app);
    ~MainWindow() override;
    // [main] 종료 순서(DESIGN 스레드 §4) 수행. 창 소멸 전에 app이 호출. 두 번 불러도 된다
    void shutdown();
};

} // namespace filescope::ui
```
- app(`src/main.cpp`)은 `Gtk::Application::create(kAppId)`로 앱을 만들고, `std::unique_ptr<ui::MainWindow>`를 소유한다. `signal_shutdown`에서 `shutdown()` 뒤 창을 해제한다. 위젯 자식은 `Gtk::make_managed`로 만든다.
- 시각 스타일은 루트 DESIGN.md(승인)와 docs/design/prototype/main-window.html을 따른다. ui 내부 파일 구성은 UI 작업이 정한다.
- 루트 DESIGN.md "GTK3 구현 메모"의 C 이름은 gtkmm 대응으로 읽는다: `GtkTreeView`/`GtkListStore`/`GtkTreeStore` → `Gtk::TreeView`/`Gtk::ListStore`/`Gtk::TreeStore`, `GtkDrawingArea` + cairo → `Gtk::DrawingArea::on_draw(const Cairo::RefPtr<Cairo::Context>&)`, `g_signal_connect_after(..."draw"...)` → `signal_draw().connect(slot, /*after=*/true)`, `GtkStack`/`GtkStackSwitcher` → `Gtk::Stack`/`Gtk::StackSwitcher`, CSS는 `Gtk::CssProvider`. gtkmm 래퍼가 없는 것(libayatana-appindicator3, `gtk_tree_view_get_background_area` 같은 일부 함수)은 `gobj()`로 C API를 직접 부른다.
- 기존 `--smoke` 옵션(창 제목 출력 후 종료)은 유지한다.

#### R2 추가 (변경 내용 패널, 트레이, 요약 창, 일시 정지, 검색·휴지통 화면)

공개 선언은 그대로다(`MainWindow::create`, `shutdown`). 아래는 ui 안의 동작 계약이다. 시각 기준은 루트 DESIGN.md "Change-Detail Panel", "Tray Icon", "Tray Menu", "Summary Window", "GTK3 구현 메모" §2·§3과 docs/design/prototype/main-window.html, tray.html이다. 시안이 없는 화면은 미결 U-10을 따른다.
- 소유: MainWindow가 R1 객체에 더해 `his::History`(열기 실패면 없음), `search::Searcher`, 트레이, 요약 창을 만들고 소유한다. 모듈 연결 순서와 호출 스레드는 이벤트 §10.
- 변경 내용 패널(UI-012 패널 접기 포함): 머리줄 "변경 내용 패널" 토글로 보이기·숨기기, 상태는 창 설정에 저장한다. 선택한 파일의 `load_history_async` 결과로 그린다. 최신 버전과 그 직전 버전(또는 "전체 이력"에서 고른 버전)을 `read_content_async`로 받아 `diff::classify`로 나눈다: TEXT(md 포함)는 `diff::diff_lines` 통합 줄 Diff, IMAGE는 `Gdk::Pixbuf`로 디코드 후 `diff::compare_images`(나란히 / 겹쳐 밀기), BINARY는 "바이너리 변경"과 크기 증감, SHA-256만. 버전이 하나뿐이면 새 파일 표시, 버전이 없으면 "보관된 버전 없음"(gap_after_latest면 그 이유). 폴더는 이 세션 하위 변경 행(이벤트 로그 원본).
- 패널 계산(블롭 읽기 결과의 디코드, diff)은 메인 스레드 밖에서 한다. ui는 nav와 같은 방식(C GTask, 결과는 메인에서만 처리)을 쓰고 job 큐는 쓰지 않는다(긴 복사가 패널을 막지 않게). 선택이 바뀌면 이전 계산은 `Gio::Cancellable`로 취소하고 결과를 버린다.
- 되돌리기(HIS-011): 패널 안 인라인 확인 상자(기본 포커스 취소) → 확정 시 `restore_async(id, CONFIRMED)`. 삭제된 파일(HIS-012): 이벤트 로그나 폴더 패널의 삭제 행을 고르면 `deleted_at_us`가 있는 기록을 보이고 "vN 복원"이 `recover_async`(확인 없음, 대상이 있으면 EXISTS 오류 표시). 결과는 토스트와 띠.
- 트레이: libayatana-appindicator3 C API를 `gobj()`로 부른다(ui에서만). 메뉴는 `Gtk::Menu`, 순서·문구는 루트 DESIGN.md "Tray Menu". 아이콘 상태는 감시 중 / 일시 정지 / 넘침·오류 세 가지이고 `app_indicator_set_icon_full`의 설명에 상태 문구를 넣는다. 메뉴 내용은 상태(경로 목록, 최근 변경 3건, 일시 정지 여부)에서 항목 목록을 만드는 순수 함수와 그 목록을 `Gtk::Menu`에 반영하는 부분으로 나눈다(단위 테스트용).
- 요약 창: `Gtk::Window` + `Gtk::HeaderBar`("FileScope 요약"), 내용은 같은 Watcher·Dash·이벤트 로그 원본을 읽는다(별도 집계 없음). 최근 변경 행을 누르면 메인 창을 보이고 그 파일을 선택해 패널을 연다.
- 일시 정지: 트레이 메뉴와 요약 창 버튼이 `Watcher::pause/resume`와 `History::note_pause`를 함께 부른다. 화면 표시는 루트 DESIGN.md(정지 아이콘, 55% 흐림, 조용한 띠).
- 창 닫기: 트레이가 표시줄에 연결돼 있으면(AppIndicator `connection-changed`로 연결 확인) 메인 창 닫기는 `hide()`이고 감시·이력은 계속된다. 연결이 없으면(Xvfb, 확장 없는 GNOME) R1과 같이 종료한다. 앱 다시 실행(activate)과 메뉴 "메인 창 열기"는 숨긴 창을 `present()`한다. "FileScope 종료"는 `Gtk::Application::quit()` → `signal_shutdown` → `shutdown()`.
- 검색 화면(SRC-001/003/004): 현재 폴더를 root로 `Searcher::start`, 결과는 묶음마다 목록에 더하고 접근 불가 경로 수와 진행·완료·취소를 표시한다. 휴지통 화면(TRASH-002/003/005/006): 사이드바 "휴지통"이 `trash::list_async` 결과를 보이고 복원·선택 삭제·비우기를 제출한다. 선택 삭제와 비우기는 영구 삭제 확인(ENGINEERING 보안 §4) 뒤 CONFIRMED.
- 텍스트 미리보기·편집(PRE-001/003): R1 FS-005 편집기를 그대로 쓰고 다음만 더한다. `fs::read_text` 결과가 UTF-8이 아니거나 NUL이 있으면 편집기를 열지 않고 "텍스트로 열 수 없음"을 표시한다(GTK에 잘못된 UTF-8을 넘기지 않는다). 미리보기는 같은 창의 읽기 전용 모드다. 저장 CONFLICT면 "다시 읽기 / 덮어쓰기 / 취소"를 묻고, 덮어쓰기는 확인 뒤 `write_text(expected=nullopt, CONFIRMED)`. 읽기·저장은 지금처럼 job 큐로 한다.

#### R3 추가 (검색 조건, 휴지통, 타임라인, 디스크, 미리보기, 개발 도구 화면)

공개 선언은 그대로다. 아래는 ui 안의 동작 계약이다. R3 화면 시안은 아직 없다. 루트 DESIGN.md에 R3 화면이 추가되고 사용자가 승인하기 전에는 R3-T09~T11을 시작하지 않는다(TASKS R3 공통). 시안이 생기면 이 절의 동작과 시안이 다를 때 Coordinator에 보고한다.
- 소유: MainWindow가 R2 객체에 더해 `disk::Analyzer`를 만들고 소유한다. dev 호출은 객체 없이 함수와 `Gio::Cancellable`(화면마다 하나)로 한다.
- 실시간 검색(SRC-002): 검색 칸 글자가 바뀌면 300ms 동안 입력이 없을 때 `Searcher::start`를 다시 부른다(진행 중 검색은 start가 취소한다). 빈 칸이면 검색을 취소하고 결과를 비운다. 정규식이 틀리면 start의 Error를 칸 옆에 보이고 이전 결과는 지운다.
- 검색 조건(SRC-005~009, 012): 이름 방식(부분 일치·glob·정규식), 크기 범위, 수정 날짜 범위, 내용 문자열을 한 Query에 담는다. 조건은 모두 AND다. 내용 검색에서 건너뛴 파일 수(Summary::content_skipped)를 완료 줄에 보인다.
- 휴지통(TRASH-004/007/008/011): 목록 열에 삭제 시각을 두고 그 열로 정렬한다(TRASH-007). 목록 위 거르기 칸은 `trash::filter_items`로 이름·원래 경로와 삭제 날짜 범위를 거른다(TRASH-008, 메모리에서만). "다른 위치로 복원"은 `Gtk::FileChooserDialog`(폴더 선택) 뒤 `restore_to`(TRASH-004). 복원 대상에 같은 이름이 있으면 R1 붙여넣기 충돌 대화상자를 다시 써서 건너뛰기·둘 다 유지·덮어쓰기를 고른다(TRASH-011). 덮어쓰기는 R2-F05와 같은 2단계 확인 뒤 CONFIRMED이고, 덮어쓴 기존 항목은 휴지통으로 간다고 확인 문구에 적는다.
- 타임라인(HIS-002/003/015): 파일을 고르면 변경 내용 패널의 "전체 이력"이 `load_timeline_async`(subtree=false, follow_renames=true) 결과를 시간순으로 보인다. 이름이 바뀐 이전 경로의 항목은 이전 이름을 함께 표시한다. 폴더를 고르면 subtree=true로 그 폴더 아래 이벤트·버전을 보인다(HIS-003). 더 보기는 until_us와 until_id를 마지막 항목의 시각·TimelineId로 다시 부른다(같은 시각 항목이 페이지 경계에 걸쳐도 빠지지 않음, 2026-11-30).
- 이전 이름의 버전 되돌리기(HIS-015): `restore_to_async(id, 현재 경로, CONFIRMED)`. 확인 상자는 R2 HIS-011과 같다.
- 체크포인트(HIS-006): 감시 루트 안에서 "체크포인트 만들기"(이름 입력, 1~200바이트 UTF-8) → `create_checkpoint_async`. 목록에서 체크포인트를 고르면 `load_timeline_async(root, subtree=true, since_us=created_at_us)`로 그 뒤 바뀐 파일을 보이고, 파일을 고르면 체크포인트 시각 이전 최신 버전과 현재 최신 버전을 비교한다.
- 바이너리 비교(HIS-010): BINARY 두 버전은 `diff::compare_binary` 결과(크기 증감, 바뀐 바이트 수, 바뀐 구간 수, 첫 차이 오프셋)를 보이고, 고른 구간 앞뒤를 `pre::format_hex`로 이전·이후 두 상자를 위아래로 보인다(패널 폭 때문에 줄당 8바이트, 루트 DESIGN.md R3 이력 절)(구간 시작 기준 앞 16바이트부터 최대 256바이트).
- 디스크(DISK-001/003/004/006/007/008/010/011/014): 사이드바 또는 메뉴의 "디스크 사용량"이 현재 폴더의 `disk::usage`(DISK-001, 동기 호출이지만 statvfs 한 번이라 메인에서 불러도 된다)와 "분석" 버튼을 보인다. 분석은 `Analyzer::start(현재 폴더)`이고 진행(파일 수, 바이트, 현재 폴더)과 취소를 보인다. 결과는 탭으로 나눈다: 디렉터리 용량 표(DISK-003), treemap(DISK-004, `disk::layout_treemap` 결과를 `Gtk::DrawingArea` + Cairo로 그림, 칸을 누르면 그 디렉터리로 내려가고 키보드로 칸 이동, 각 칸의 이름·크기를 accessible 설명으로), 확장자(DISK-006), 큰 파일(DISK-007), 큰 폴더(DISK-008), 빈 파일(DISK-010), 빈 폴더(DISK-011), 끊어진 링크(DISK-014). 논리 크기와 할당 크기는 둘 다 보이고 정렬 기준은 Report::metric이다. 접근 불가·마운트 경계·하드 링크 1회 집계 수는 결과 머리에 문구로 보인다. 항목 행 Enter는 그 위치로 이동하고 선택한다. 삭제 같은 쓰기 동작은 R3 디스크 화면에 넣지 않는다(기존 목록에서 한다).
- 미리보기(PRE-004/009/010/015): 고른 파일의 앞부분을 `pre::read_window`로 GIO 작업 스레드에서 읽고 보기를 고른다. `diff::classify`가 IMAGE면 이미지(PRE-004: `Gdk::Pixbuf::get_file_info`로 크기를 먼저 보고 파일 32MiB 이하·가로세로 각 8192px 이하일 때만 디코드, 창에 맞춰 축소), 확장자가 `.csv`·`.tsv`이고 TEXT면 CSV 표(PRE-009: `pre::parse_csv`, 구분자는 확장자로, 잘림·형식 오류 줄을 표 위에 문구로), 그 밖의 TEXT는 R2 텍스트 미리보기, 나머지는 HEX(PRE-010: `pre::format_hex`, 64KiB씩 페이지, 오프셋으로 이동). 계산은 선택이 바뀌면 `Gio::Cancellable`로 취소하고 결과를 버린다(R2 패널과 같은 방식).
- Quick Look(PRE-015): 파일 목록에서 Space를 누르면 고른 파일의 미리보기를 별도 `Gtk::Window`(전이 창, 모달 아님)로 연다. 창이 열린 채 목록에서 ↑/↓로 선택을 바꾸면 내용이 바뀐다. Space·Esc로 닫고 포커스는 목록으로 돌아간다. 보기 선택은 위 미리보기와 같다.
- 개발 도구(DEV-004/005/006/008/012/013): 폴더를 열 때 `dev::find_git_root`(GIO 작업 스레드)로 저장소면 경로 표시줄 옆에 브랜치 이름(DEV-006)과 ahead/behind를 보인다. 상태 조회(`dev::status_async`)는 저장소 루트 소유자가 현재 uid일 때만 폴더 진입과 mon 이벤트(500ms로 묶음) 때 자동으로 하고, 그 밖에는 "Git 상태 보기" 버튼으로만 한다(ADR-0010, E-16). 파일 목록에 상태 열(수정·추가·삭제·이름 변경·추적 안 함·충돌, 글자 기호로 색 외 구분)을 둔다(DEV-005). "Git 로그"는 `dev::log_async` 목록(해시 앞 8자, 작성자, 시각, 제목). 파일을 고르고 열면 그 파일 로그(DEV-008). git이 없으면 NOT_SUPPORTED 문구로 기능을 숨기지 않고 비활성 표시한다. 프로젝트 감지(DEV-013) 결과를 폴더 머리에 칩으로 보인다. "편집기로 열기"는 `dev::find_editors` 목록을 메뉴로 보이고 고르면 `dev::open_in_editor`(DEV-012, 사용자 클릭만).

#### R4 추가 (색인 검색, 디렉터리 스냅샷, 휴지통 정책, 파티션·중복, 정리 규칙, R4-B 선택 기능 화면)

공개 선언은 그대로다. 아래는 ui 안의 동작 계약이다. 시각 기준은 루트 DESIGN.md "R4 화면" 절들(2026-12-01 추천안 채택)이다. 시안과 이 절이 다르면 Coordinator에 보고한다.
- 소유: MainWindow가 R3 객체에 더해 `search::Index`(열기 실패·NOT_SUPPORTED면 없음, 색인 기능 숨김)와 `disk::DuplicateFinder`를 만들고 소유한다. 종료 순서는 스레드 §4 R4 항목.
- 색인(SRC-013/014/015): 감시 루트의 사이드바 메뉴와 루트 정보에 "이 폴더 색인하기"·"색인 끄기"가 있다(`Index::add_root`·`remove_root`). 연결 순서는 이벤트 §10 R4 항목(ui가 mon 신호를 받아 Index에 넘긴다). 검색 화면은 조건이 색인으로 풀 수 있고(이름 방식 SUBSTRING, 내용이 비었거나 3글자 이상, 정규식·glob 아님) root가 READY·LIMITED·STALE 색인 루트 안이면 `Index::query_async`를 쓰고, 아니면 R3 `Searcher`를 쓴다. STALE이면 결과 띠에 "오래됨" 안내와 [순회로 다시 검색](R3 `Searcher`로 재실행)을 함께 보인다(2026-12-01). 스냅샷 생성·복원 진행은 his API가 완료 슬롯만 주므로 숫자 없이 스피너로 보인다. 색인을 썼으면 결과 띠에 "색인" 표시와 지연(pending > 0이면 "반영 대기 N개", SRS 검색 공통 계약 "인덱스 지연 표시")을 보인다. 300ms 입력 대기·이전 질의 취소는 R3 실시간 검색과 같다(색인 질의는 결과를 버리는 방식으로 취소). 색인 루트 상태(SCANNING 진행, STALE, LIMITED)는 사이드바 루트 줄의 보조 글자와 툴팁으로 보인다.
- 디렉터리 스냅샷(HIS-013/014): 폴더 우클릭·폴더 이력 머리에 "스냅샷 만들기…"(메모 입력, 체크포인트와 같은 1~200바이트 규칙) → `create_dir_snapshot_async`. 진행 중에는 패널 띠(스피너, 취소 없음, 보통 수 초)를 보인다. 폴더 이력의 [타임라인 | 체크포인트 | 스냅샷] 분할 버튼의 스냅샷 목록에서 고르면 `plan_dir_restore_async`(trash_extra 체크 상태 그대로) 결과를 미리보기로 보인다: 되돌릴 파일·만들 폴더·휴지통으로 보낼 추가 항목·되돌릴 수 없는 항목 수와 목록. [복원…]은 2단계 확인(R2-F05 덮어쓰기 확인과 같은 형식) 뒤 `restore_dir_async(..., CONFIRMED)`, 결과(되돌림·만든 폴더·휴지통·실패 항목)는 토스트와 실패가 있으면 반전 띠 + [자세히].
- 휴지통 정책(TRASH-009/010/012): 휴지통 화면 도구줄 [정리 설정…] 팝오버가 `trash::load_settings`·`save_settings`를 쓴다. 자동 정리·용량 제한을 켜는 순간 "자동으로 영구 삭제됩니다" 확인 상자(기본 포커스 취소)를 한 번 거친다. 정책이 켜져 있으면 ui가 시작 60초 뒤와 그 뒤 6시간마다 `trash::cleanup(queue, policy, CONFIRMED)`를 제출하고 결과를 토스트("휴지통 자동 정리: N개 영구 삭제 · 용량")로 알린다(0개면 알리지 않음). 목록의 보호 항목은 자물쇠 표시, 우클릭·패널의 "보호"·"보호 해제"가 `set_protected`를 부른다. 비우기 확인 문구에 보호 항목 수("보호 항목 N개는 남습니다")를 넣는다.
- 파티션(DISK-002): 디스크 화면 사용량 줄의 [모든 파티션 ▾]이 GIO 작업 스레드에서 `disk::list_partitions()`를 부르고 표로 보인다. 행 Enter → 그 마운트 지점으로 이동하고 디스크 화면 대상도 그 폴더로 바꾼다. remote 항목은 크기 칸에 "원격 · 읽지 않음"과 [크기 읽기] 버튼(누르면 그 항목만 `disk::usage`를 GIO 스레드에서).
- 중복(DISK-012): 디스크 화면 결과 탭에 [중복]을 더한다. [중복 찾기]가 `DuplicateFinder::start(현재 대상, min_size)`이고 진행(단계: 크기 모으기 / 앞부분 해시 / 전체 해시, 파일 수, 바이트)과 취소를 보인다. 결과는 묶음(크기, 개수, 낭비 바이트 = 크기 × (개수 − 1)) 트리이고 행 Enter는 위치 열기. 행 체크로 고른 파일을 [휴지통으로…](확인 뒤 기존 `fs::trash_many`)로 보낸다. 한 묶음의 모든 파일을 고르면 [휴지통으로…]를 비활성으로 두고 "묶음마다 하나는 남겨야 합니다"를 보인다. 휴지통으로 보낸 뒤 결과는 다시 찾지 않고 그 행만 지운다.
- 정리 규칙(AUTO-004/008): 메인 메뉴와 폴더 빈 곳 우클릭의 "정리 규칙 실행…"이 대화상자를 연다. 규칙 표(이름, 확장자 목록, 대상 폴더)는 `automation::default_rules(현재 폴더)`로 채우고 이번 실행에서만 고칠 수 있다(저장 안 함). "하위 폴더 포함"을 켜면 R3 `Searcher`(extensions = 규칙 확장자 합집합)로 후보를 모으고, 끄면 현재 목록(nav)을 후보로 쓴다. [미리보기]가 `automation::plan`을 부르고 이동 목록(원래 위치 → 대상, 대상 폴더 새로 만듦 표시)과 `fs::find_conflicts` 충돌 수를 보인다. 충돌 정책은 R1 붙여넣기 충돌 선택(건너뛰기·둘 다 유지, 덮어쓰기는 이 화면에 없음). [N개 이동]이 `automation::apply`이고 진행은 기존 작업 진행 띠. 미리보기 없이 이동하는 버튼은 없다(SRS 자동화 공통 계약 dry-run·작업별 승인).
- (R4-B) 선택 기능은 `FILESCOPE_HAVE_<X>`가 없으면 그 메뉴·보기·탭을 만들지 않는다(숨김, R3 git 없음의 비활성 표시와 다름, ADR-0011 결정 7).
  - 압축 탐색(PRE-014): 미리보기 보기 선택에 "압축 목록"을 더한다(`arc::list`가 형식을 아는 파일. zip·tar·tar.gz·tar.xz·7z 등 libarchive가 여는 것). 표 열은 이름(경로), 크기, 수정 시각, 표시(암호화·위험). 위험 항목(`Entry::unsafe`)은 경고 기호와 이유 툴팁, 고를 수는 있지만 내용 보기는 비활성. 안전한 항목 Enter → `arc::read_entry`(4MiB) 결과를 미리보기 보기 선택(이미지·CSV·텍스트·HEX)에 넘긴다. 디스크로 풀기 버튼은 없다.
  - docx·odt 비교: 변경 내용 패널에서 두 버전이 BINARY이고 확장자가 `.docx`·`.odt`면 각 버전 바이트를 `arc::document_paragraphs`로 문단 목록으로 바꿔 `"\n"`으로 이은 뒤 `diff::diff_lines`로 통합 줄 Diff를 보인다(문단 = 줄). 추출 실패면 R3 바이너리 비교로 돌아가고 이유를 한 줄 보인다. 첨부 이미지 비교는 없다.
  - 코드 강조(PRE-002): 텍스트 미리보기·편집 상자를 `GtkSourceView`로 바꾼다. 언어는 `gtk_source_language_manager_guess_language(파일 이름, NULL)`, 못 찾으면 강조 없음. 줄 번호·현재 줄 강조는 R2 상자 규칙 그대로, 색 구성표는 루트 DESIGN.md R4 절. 저장·충돌·4MiB·UTF-8 규칙은 R2 그대로(버퍼만 바뀜).
  - PDF(PRE-005): 확장자 `.pdf`이거나 앞 5바이트가 `%PDF-`면 "PDF" 보기. GIO 작업 스레드에서 `poppler_document_new_from_file`(64MiB 이하 파일만) → 페이지 하나를 `Cairo::ImageSurface`(가로 최대 2048px)에 그린 뒤 메인에서 표시. 페이지 이동(이전·다음·번호), 암호 걸린 문서는 "암호로 보호된 PDF입니다" 빈 상태(암호 입력 없음). 링크·양식·스크립트 동작은 실행하지 않는다(그리기만, SRS 미리보기 공통 계약). 선택이 바뀌면 결과를 버린다(그리는 중 페이지는 끝까지 그린다).
  - 터미널(DEV-001/002/003): 하단 패널 탭에 [터미널]을 더하고 그 안에 터미널 탭 줄(`Gtk::Notebook`, 최대 8개)을 둔다. 새 탭은 `vte_terminal_spawn_async(argv={로그인 셸}, working_directory=현재 폴더, envv=부모 환경 + TERM=xterm-256color)`. 로그인 셸은 `getpwuid(getuid())->pw_shell`이고 비었거나 실행할 수 없으면 탭을 만들지 않고 "셸을 찾지 못했습니다"를 보인다. DEV-002: (1) "이 폴더에서 터미널 열기"(폴더 우클릭, Ctrl+Shift+T)는 그 폴더를 작업 디렉터리로 새 탭을 연다. 이미 열린 탭의 셸에 `cd`를 입력하지 않는다. (2) 탭의 `current-directory-uri-changed`(OSC 7)를 받으면 탭 머리에 그 경로를 보이고, "탐색기 따라가기"가 켜진 탭이면 파일 목록을 그 폴더로 옮긴다(기본 꺼짐, 꺼져 있으면 [여기로 이동] 버튼만). 셸이 끝나면 탭에 "종료됨 (코드 N)"과 [다시 시작]. 종료(스레드 §4)에서 모든 터미널 위젯을 해제해 자식에 SIGHUP을 보낸다.

### 인터페이스 §8 his (`src/his/his.hpp`, R2)

HIS-001(SQLite 이력), HIS-005(자동 버전), HIS-007(버전 비교용 내용 조회), HIS-011(버전 복원), HIS-012(삭제 복구). 저장 구조·한도·복구는 DB 스키마 부분, 결정 근거는 ADR-0009. `sqlite3.h`는 `src/his/` 안에서만 include한다.

```cpp
namespace filescope::his {

using VersionId = std::int64_t; // DB rowid, 0은 무효

enum class Origin {
    BASELINE,    // 감시 시작·재탐색·재개 때 만든 기준 스냅샷 (SRS HIS 공통 계약 "초기 스냅샷")
    AUTO,        // 쓰기 완료 이벤트로 만든 자동 버전 (HIS-005)
    PRE_RESTORE, // 복원 직전의 현재 내용 (되돌린 뒤에도 지금 버전이 이력에 남는다)
};

struct Version {
    VersionId id = 0;
    std::string path;            // 원본 바이트 절대 경로
    std::uint32_t number = 0;    // 경로별 버전 번호 1부터 (화면 "v6"). 정리로 지워져도 재사용하지 않는다
    std::int64_t captured_at_us = 0;
    Origin origin = Origin::AUTO;
    std::uint64_t size = 0;
    std::int64_t mtime_ns = 0;
    std::uint32_t mode = 0;
    std::string sha256;          // 소문자 hex 64자
};

struct FileHistory {
    std::string path;
    std::vector<Version> versions;              // 최신 먼저
    std::optional<std::int64_t> deleted_at_us;  // 마지막 기록이 삭제·감시 범위 밖 이동이면 그 시각
    bool gap_after_latest = false;              // 최신 버전 뒤에 유실·일시 정지·앱 미실행 구간이 있었다
};

// 기본값은 측정 전 가정 (미결 E-11, E-12)
struct Limits {
    std::uint32_t max_versions_per_file = 20;
    std::uint64_t max_file_bytes = 8u * 1024u * 1024u;       // 더 큰 파일은 버전을 만들지 않는다
    std::uint64_t max_store_bytes = 512u * 1024u * 1024u;    // 블롭 합계 상한
    std::uint64_t baseline_max_file_bytes = 1u * 1024u * 1024u;
    std::uint32_t baseline_max_files = 20000;                // 루트당 기준 스냅샷 파일 수
    std::uint64_t baseline_max_bytes = 128u * 1024u * 1024u; // 루트당 기준 스냅샷 바이트
    std::uint32_t capture_delay_ms = 300;                    // 경로별 마지막 쓰기 뒤 대기
    std::uint64_t max_event_rows = 200000;
    std::uint32_t event_retention_days = 30;
    std::uint32_t max_pending_events = 50000;                // his 스레드에 쌓인 미기록 이벤트 상한
};

struct Options {
    std::string data_dir; // 비면 Glib::get_user_data_dir() + "/filescope". 테스트는 임시 경로
    Limits limits;
};

enum class State {
    READY,    // 정상
    DEGRADED, // 기록 일부 실패(NO_SPACE, IO, 계속된 SQLITE_BUSY). 다음 요청에서 다시 시도한다
    DISABLED, // 열기·migration 실패. 모든 요청은 즉시 Error로 끝난다
};

using HistorySlot = sigc::slot<void(core::Result<FileHistory>)>;
using DeletedSlot = sigc::slot<void(core::Result<std::vector<FileHistory>>)>;
using ContentSlot = sigc::slot<void(core::Result<std::string>)>;
using RestoreSlot = sigc::slot<void(core::Result<fs::FileStamp>)>;

class History {
  public:
    // [main] 데이터 디렉터리 준비(0700, 소유자 확인), DB 열기·PRAGMA·migration, his 스레드 시작.
    // 복구(tmp 비우기, orphan 정리, 보관 한도 정리)는 스레드가 열기 직후 이어서 한다.
    // 실패: 디렉터리 소유자가 다름·권한 → PERMISSION_DENIED, 더 새 스키마 → NOT_SUPPORTED, 그 외 FAILED/IO
    static core::Result<std::unique_ptr<History>> open(Options options);
    ~History(); // [main] shutdown()
    History(const History &) = delete;
    History &operator=(const History &) = delete;
    // [main] 새 요청 거부 → 진행 중 트랜잭션 마침 → 미기록 이벤트는 한 트랜잭션으로 쓰고(상한 안) 대기 캡처는 버림
    // → 세션 종료 기록 → wal_checkpoint(TRUNCATE) → 닫기 → 스레드 합류 → Dispatcher 소멸. 반환 후 신호·슬롯 호출 없음
    void shutdown();
    State state() const; // [main]

    // [main] mon signal_events 배치. EventPtr만 복사해 his 스레드로 넘긴다(파일 I/O 없음)
    void record_events(const std::vector<core::EventPtr> &events);
    // [main] 루트가 ACTIVE·DEGRADED가 될 때마다(첫 등록, 재탐색 완료, 재개). 기준 스냅샷을 만든다
    void scan_root(const std::string &root, bool recursive);
    // [main] 일시 정지 시작·끝. 그 구간을 gaps에 기록한다
    void note_pause(bool paused);

    // 조회·복원. 결과 슬롯은 메인 스레드에서 정확히 한 번 호출된다. shutdown 뒤에는 호출되지 않는다
    void load_history_async(const std::string &path, HistorySlot done);   // [main]
    // [main] dir 아래(하위 포함)에서 지금 삭제 상태인 파일. 각 FileHistory의 versions는 최신 1개
    void list_deleted_async(const std::string &dir, DeletedSlot done);
    // [main] 버전 내용 바이트. 블롭이 없으면 NOT_FOUND
    void read_content_async(VersionId id, ContentSlot done);
    // [main] HIS-011. CONFIRMED 아니면 NOT_CONFIRMED. path가 없으면 NOT_FOUND(→ recover).
    // 순서: 현재 내용을 PRE_RESTORE로 캡처(못 하면 TOO_LARGE 등으로 실패, 파일 불변)
    //  → fs::install_file(expected = 캡처한 stamp, mode = 버전 mode). 성공하면 새 stamp
    void restore_async(VersionId id, fs::Confirmation confirmation, RestoreSlot done);
    // [main] HIS-012. 버전 내용을 원래 경로에 만든다(install_file expected 없음, 있으면 EXISTS).
    // 부모 디렉터리가 없으면 NOT_FOUND (다른 위치 복원은 R3)
    void recover_async(VersionId id, RestoreSlot done);

    sigc::signal<void(const Version &)> &signal_version_added();                         // [main에서 호출됨]
    sigc::signal<void(State, const std::optional<core::Error> &)> &signal_state();      // [main에서 호출됨]
};

// [any] 버전 대상에서 빼는 경로인가 (DB 스키마 "제외 경로"). data_dir 하위도 제외
bool is_excluded(const std::string &path, const std::string &data_dir);

} // namespace filescope::his
```
`src/his/his_testing.hpp` (tests 전용): `enum class FaultPoint { AFTER_BLOB_RENAME, AFTER_COMMIT_BEFORE_UNLINK }`와 `void set_fault(History &, FaultPoint)`(그 지점에서 `_exit(77)`, 자식 프로세스 테스트용), `void flush(History &)`(대기 캡처를 지연 없이 처리하고 끝날 때까지 메인 루프를 돌리지 않고 기다림). 그 밖의 입구는 구현 작업이 정한다.

#### R3 추가 (his.hpp)

HIS-002(파일 타임라인), HIS-003(디렉터리 타임라인), HIS-006(체크포인트), HIS-015(이름 추적). DB 스키마 v2(DB §9). 기존 선언은 그대로 두고 더한다. `load_history_async`의 결과는 R3에서 이름 변경 사슬의 이전 경로 버전도 담는다(아래 FileHistory 설명).

```cpp
namespace filescope::his {

// R3: FileHistory에 필드 추가
struct FileHistory {
    // ... R2 필드 그대로 (versions는 이전 경로 버전을 포함해 captured_at_us 최신 먼저)
    std::vector<std::string> previous_paths; // 이름 변경 사슬의 이전 경로, 최신 먼저. 없으면 비어 있음
};

using CheckpointId = std::int64_t; // 0은 무효

struct Checkpoint {
    CheckpointId id = 0;
    std::string root;            // 감시 루트 절대 경로
    std::string label;           // UTF-8, 1~200바이트
    std::int64_t created_at_us = 0;
};

enum class TimelineKind { EVENT, VERSION, GAP, CHECKPOINT };

struct TimelineEntry {
    TimelineKind kind = TimelineKind::EVENT;
    std::int64_t at_us = 0;                    // EVENT observed_at, VERSION captured_at, GAP started_at, CHECKPOINT created_at
    std::string path;                          // 그 시점의 경로 (이름 변경 전이면 이전 경로)
    std::string old_path;                      // EVENT의 RENAME·MOVE만, 그 외 빈 문자열
    std::optional<core::EventKind> event_kind; // EVENT만
    bool is_dir = false;                       // EVENT만
    std::optional<std::int64_t> size_delta;    // EVENT, 미상이면 nullopt
    std::optional<Version> version;            // VERSION만
    std::optional<std::int64_t> gap_ended_at_us; // GAP, 진행 중이면 nullopt
    std::optional<Checkpoint> checkpoint;      // CHECKPOINT만
};

struct TimelineQuery {
    std::string path;                     // 절대 경로
    bool subtree = false;                 // false: path 하나(HIS-002), true: path 아래 전체(HIS-003)
    bool follow_renames = true;           // HIS-015: 이름 변경 사슬을 따라 이전 경로 항목도 포함 (subtree=false일 때만)
    std::optional<std::int64_t> since_us; // 포함
    std::optional<std::int64_t> until_us; // 제외 (더 보기 페이지)
    std::optional<TimelineId> until_id;   // (시각, 종류, row_id) 순서의 제외 경계. TimelineId { TimelineKind kind; std::int64_t row_id; }, TimelineKind : std::uint8_t. GAP 범위: 전역, 같은·상위 루트, subtree면 하위 루트 포함
    std::uint32_t limit = 500;            // 최대 5000
};

struct Timeline {
    std::vector<TimelineEntry> entries; // at_us 최신 먼저, 같은 시각은 VERSION, EVENT, CHECKPOINT, GAP 순
    bool truncated = false;             // limit에서 잘림
};

using TimelineSlot = sigc::slot<void(core::Result<Timeline>)>;
using CheckpointSlot = sigc::slot<void(core::Result<Checkpoint>)>;
using CheckpointListSlot = sigc::slot<void(core::Result<std::vector<Checkpoint>>)>;
using DoneSlot = sigc::slot<void(core::Result<void>)>;

class History {
  public:
    // ... R2 선언 그대로

    // [main] HIS-002/003/015. limit 0이나 5000 초과 → FAILED. path는 validate_absolute
    void load_timeline_async(TimelineQuery query, TimelineSlot done);
    // [main] HIS-006. root는 지금 감시 중인 루트(ui가 넘김). label이 비었거나 200바이트 초과·UTF-8 아님 → FAILED.
    // his 스레드는 root 아래 대기 캡처를 먼저 끝낸 뒤 행을 넣는다(체크포인트 시각 이전 쓰기는 그 전에 버전이 된다).
    // 루트당 100개를 넘으면 가장 오래된 체크포인트를 지운다
    void create_checkpoint_async(const std::string &root, const Glib::ustring &label, CheckpointSlot done);
    // [main] root의 체크포인트, 최신 먼저
    void list_checkpoints_async(const std::string &root, CheckpointListSlot done);
    // [main] 없는 id → NOT_FOUND. 버전·이벤트는 지우지 않는다
    void delete_checkpoint_async(CheckpointId id, DoneSlot done);
    // [main] HIS-015. id 버전 내용을 target에 복원한다. id는 target의 이름 변경 사슬(target 자신 포함)에 속해야 한다
    // (아니면 NOT_FOUND). 순서와 오류는 restore_async와 같다(PRE_RESTORE는 target 경로로 캡처)
    void restore_to_async(VersionId id, const std::string &target, fs::Confirmation confirmation, RestoreSlot done);
};

} // namespace filescope::his
```
- 이름 사슬: path P의 사슬은 `renames`에서 to_path가 P(파일)이거나 P의 조상(디렉터리 이름 변경)인 가장 최근 행을 찾아 그 시각 이전의 from 경로로 옮겨 가며 만든다. 디렉터리 이름 변경은 from_path + P의 나머지 부분으로 이전 경로를 만든다. 깊이는 32단계, 같은 경로가 다시 나오면(순환) 멈춘다. 각 단계의 버전·이벤트는 그 이름 변경 시각보다 이전 것만 넣는다.
- 체크포인트는 시간 표지다. 버전을 고정하지 않으므로 보관 한도 정리(DB §6)로 체크포인트 이전 버전이 지워질 수 있다. ui는 체크포인트 이전 버전이 없으면 "체크포인트 시점 버전 없음"을 보인다.
- 삭제 목록: `list_deleted_async`는 files.moved_to가 있는 경로(이름 변경으로 사라진 경로)를 넣지 않는다.
- 기준 스냅샷 순회(R3-T00, R2 QA N2): 순회 규칙은 ADR-0010 결정 4와 같다. EACCES·EPERM·ENOENT·ENOTDIR는 그 항목만 건너뛴다. 그 밖의 오류는 그 하위만 건너뛰고 계속하며, 하나라도 있었거나 root를 열지 못했으면 순회가 끝날 때 gaps에 SCAN_INCOMPLETE(kind 4, root, 시작 = 순회 시작, 끝 = 순회 끝) 행을 넣는다. 한도(`baseline_max_*`)로 멈춘 것은 gap이 아니다(R2와 같음).

#### R4 추가 (his.hpp)

HIS-013(디렉터리 스냅샷), HIS-014(디렉터리 복원). DB 스키마 v3(DB §10). 결정 근거는 ADR-0011 결정 3. 기존 선언은 그대로 두고 더한다.

```cpp
namespace filescope::his {

// R4: Limits에 필드 추가 (측정 전 가정, 미결 E-19)
struct Limits {
    // ... R2 필드 그대로
    std::uint32_t snapshot_max_files = 20000;                  // 스냅샷 하나의 항목(파일+디렉터리) 수
    std::uint64_t snapshot_max_bytes = 256u * 1024u * 1024u;   // 스냅샷 하나가 새로 쓰는 블롭 바이트(이미 있는 블롭은 세지 않음)
    std::uint32_t snapshots_per_root = 20;                     // 같은 root의 스냅샷 수. 넘으면 가장 오래된 것을 지운다
};

using DirSnapshotId = std::int64_t; // 0은 무효

struct DirSnapshot {
    DirSnapshotId id = 0;
    std::string root;               // 절대 경로
    std::string label;              // UTF-8, 1~200바이트
    std::int64_t created_at_us = 0;
    std::uint32_t files = 0;        // 내용을 보관한 정규 파일 수
    std::uint32_t dirs = 0;         // stored = 1로 적은 디렉터리 수(root 제외, 제외 경로 디렉터리는 not_stored)
    std::uint32_t not_stored = 0;   // 적었지만 내용을 보관하지 못한 항목 수(아래 "보관 안 됨")
    std::uint64_t total_bytes = 0;  // 보관한 파일 크기 합
};

enum class DirRestoreAction {
    RESTORE,      // 지금 없거나 내용(sha256)·모드가 다름 → 스냅샷 내용으로 쓴다
    CREATE_DIR,   // 스냅샷에 있던 디렉터리가 지금 없음 → 만든다
    TRASH_EXTRA,  // 스냅샷에 없는 지금 항목(trash_extra일 때만) → fs::trash
    UNRESTORABLE, // 스냅샷에 적혔지만 내용이 없음(보관 안 됨, 블롭 사라짐) 또는 지금 종류가 다름(파일 ↔ 디렉터리) → 손대지 않음
};

struct DirRestoreItem {
    std::string path;              // 절대 경로
    DirRestoreAction action = DirRestoreAction::RESTORE;
    core::FileType type = core::FileType::REGULAR; // 스냅샷 쪽 종류(TRASH_EXTRA는 지금 종류)
    std::uint64_t size = 0;        // RESTORE: 스냅샷 크기
    std::string reason;            // UNRESTORABLE 이유(사람이 읽는 짧은 문장)
};

struct DirRestorePlan {
    DirSnapshotId snapshot = 0;
    std::vector<DirRestoreItem> items;   // RESTORE·CREATE_DIR·TRASH_EXTRA·UNRESTORABLE만(같은 항목은 넣지 않음), 경로 순
    std::uint32_t unchanged = 0;         // 이미 같은 항목 수
    bool truncated = false;              // items가 5000을 넘어 잘림(수 세기는 끝까지)
    std::uint32_t restore_count = 0, create_dir_count = 0, trash_count = 0, unrestorable_count = 0;
};

struct DirRestoreResult {
    std::uint32_t restored = 0, created_dirs = 0, trashed = 0;
    std::vector<std::pair<std::string, core::Error>> failed; // 경로와 이유, 최대 1000(넘으면 failed_more)
    bool failed_more = false;
    bool interrupted = false; // shutdown으로 중간에 멈춤(남은 항목은 손대지 않음)
};

using DirSnapshotSlot = sigc::slot<void(core::Result<DirSnapshot>)>;
using DirSnapshotListSlot = sigc::slot<void(core::Result<std::vector<DirSnapshot>>)>;
using DirRestorePlanSlot = sigc::slot<void(core::Result<DirRestorePlan>)>;
using DirRestoreSlot = sigc::slot<void(core::Result<DirRestoreResult>)>;

class History {
  public:
    // ... R2·R3 선언 그대로

    // [main] HIS-013. root는 validate_absolute, 디렉터리. label 규칙은 create_checkpoint_async와 같다(아니면 FAILED).
    // his 스레드가 root를 순회(ADR-0010 결정 4)해 정규 파일 내용을 블롭으로 보관하고(DB §5 1~4단계) 항목을 한 트랜잭션으로 넣는다.
    // 항목 수가 snapshot_max_files, 새 블롭 바이트가 snapshot_max_bytes를 넘으면 TOO_LARGE로 실패하고 아무것도 남기지 않는다
    // (이번에 새로 쓴 블롭 파일은 지운다. 못 지우면 다음 열기 orphan 정리). root를 열지 못하면 core::error_from_errno
    void create_dir_snapshot_async(const std::string &root, const Glib::ustring &label, DirSnapshotSlot done);
    // [main] root가 정확히 같은 스냅샷, 최신 먼저
    void list_dir_snapshots_async(const std::string &root, DirSnapshotListSlot done);
    // [main] 없는 id → NOT_FOUND. 항목의 블롭 ref_count를 내린 뒤 지운다
    void delete_dir_snapshot_async(DirSnapshotId id, DoneSlot done);
    // [main] HIS-014 dry-run. 지금 root를 같은 규칙으로 걸어 스냅샷과 비교한다. 파일·디스크를 바꾸지 않는다
    void plan_dir_restore_async(DirSnapshotId id, bool trash_extra, DirRestorePlanSlot done);
    // [main] HIS-014. CONFIRMED 아니면 NOT_CONFIRMED. 계획을 다시 계산해 그대로 실행한다(미리 받은 계획을 믿지 않음).
    // 순서: CREATE_DIR(얕은 것부터, fs::create_dir) → RESTORE(현재 파일이 있으면 PRE_RESTORE 캡처 뒤 fs::install_file(expected =
    // 캡처한 stamp, mode = 스냅샷 mode), 없으면 expected 없이) → TRASH_EXTRA(깊은 것부터, 위쪽 디렉터리가 통째로 추가 항목이면
    // 그 디렉터리 하나만 fs::trash). 항목 실패는 failed에 넣고 계속한다. 전체 실패(root 없음 등)만 Error
    void restore_dir_async(DirSnapshotId id, bool trash_extra, fs::Confirmation confirmation, DirRestoreSlot done);
};

} // namespace filescope::his
```
- 보관 안 됨: 순회 중 만난 항목은 모두 적는다. 내용을 보관하지 못한 항목(제외 경로 DB §8, `max_file_bytes` 초과, 읽기 거부, 읽는 중 바뀜 두 번, 링크·FIFO·소켓·장치)은 sha256 없는 항목(stored = 0)으로 적는다. 제외 경로 디렉터리(`.git`, `node_modules` 등)는 그 디렉터리 항목만 stored = 0으로 적고 들어가지 않는다. 복원 계획에서 stored = 0 항목과 그 아래는 UNRESTORABLE이거나(지금 없을 때) 손대지 않고(있을 때), 절대 TRASH_EXTRA가 되지 않는다.
- 비교 기준: 정규 파일은 지금 파일을 읽어 sha256과 mode(권한 비트)를 스냅샷과 비교한다(크기·mtime만으로 같다고 보지 않음). 디렉터리는 있는지만 본다(권한 복원 없음). 링크는 R4에서 복원하지 않는다.
- 복원 중 쓰기는 `fs::create_dir`·`fs::install_file`·`fs::trash`만 한다. 영구 삭제는 없다. 보호 경로·권한 오류는 fs가 낸 Error를 그대로 failed에 넣는다.
- 순회·비교·복원은 his 스레드에서 한다. 실행 중에도 이벤트 기록과 조회는 사이에 끼어 처리된다(R2 기준 스냅샷처럼 항목 256개마다 대기 명령 처리). shutdown은 항목 사이에서 멈추고 interrupted = true로 슬롯을 부르지 않고 끝낸다(shutdown 뒤 슬롯 없음 규칙).
- 스냅샷 블롭도 보관 한도 합계(`max_store_bytes`)에 들어간다. 버전 정리는 ref_count가 남은 블롭을 지우지 않으므로 스냅샷이 쓰는 내용은 스냅샷을 지울 때까지 남는다. 그래도 합계를 넘으면 R2 규칙대로 DEGRADED(NO_SPACE)다.

### 인터페이스 §9 diff (`src/diff/diff.hpp`, R2)

HIS-007/008/009의 비교 계산. GTK·파일 I/O·스레드가 없는 순수 함수다. core와 GLib(UTF-8 검사)만 쓴다. 이미지 디코드는 ui가 한다.

```cpp
namespace filescope::diff {

enum class ContentKind { TEXT, IMAGE, BINARY };
// [any] PNG·JPEG·GIF·WebP·BMP 시그니처면 IMAGE. 그 외 NUL이 없고 전체가 UTF-8로 유효하면 TEXT(md 포함).
// 나머지 BINARY. docx·odt(zip)는 R2에서 BINARY다(내부 블록 비교는 R3)
ContentKind classify(std::string_view bytes) noexcept;

enum class LineOp { CONTEXT, ADD, DELETE };
struct Line {
    LineOp op = LineOp::CONTEXT;
    std::uint32_t old_number = 0; // 1부터, 0은 없음(ADD)
    std::uint32_t new_number = 0; // 1부터, 0은 없음(DELETE)
    std::string text;             // 줄 끝 '\n' 제외, '\r'은 남김
};
struct Hunk {
    std::uint32_t old_start = 0, old_count = 0, new_start = 0, new_count = 0; // unified diff 머리와 같은 뜻
    std::vector<Line> lines;
};
struct TextDiff {
    std::vector<Hunk> hunks;           // 같으면 비어 있음
    std::uint32_t added = 0, deleted = 0;
    bool old_missing_newline = false;  // 마지막 줄에 '\n' 없음
    bool new_missing_newline = false;
    bool too_complex = false;          // 편집 거리 한도 초과: hunks 비움, added/deleted는 각 쪽 전체 줄 수
};
struct TextOptions {
    std::uint32_t context_lines = 3;
    std::uint32_t max_lines = 50000;          // 한쪽 줄 수가 넘으면 TOO_LARGE
    std::uint32_t max_edit_distance = 5000;   // Myers D 상한
};
// [any] 줄 단위 최소 편집(Myers). 결과를 before에 적용하면 after가 된다
core::Result<TextDiff> diff_lines(std::string_view before, std::string_view after,
                                  const TextOptions &options = {});

struct ImageView {                  // 비소유. RGBA 8비트, 행 간격 stride 바이트
    std::uint32_t width = 0, height = 0;
    std::size_t stride = 0;
    const std::uint8_t *pixels = nullptr;
};
struct Rect { std::uint32_t x = 0, y = 0, width = 0, height = 0; };
struct ImageDiff {
    bool same_size = true;
    std::vector<Rect> regions;      // after 좌표, 넓은 것부터 최대 max_regions
    std::uint32_t region_count = 0; // 잘리기 전 전체 영역 수 (화면 "바뀐 영역 N곳")
    std::uint64_t changed_pixels = 0;
};
struct ImageOptions {
    std::uint32_t cell = 16;       // 비교 격자 칸(px)
    std::uint8_t threshold = 24;   // 채널 차이가 이보다 크면 바뀐 픽셀
    std::uint32_t max_regions = 8;
};
// [any] 두 이미지의 공통 영역을 칸 단위로 비교해 바뀐 칸을 4방향으로 묶어 경계 상자로 만든다.
// 크기가 다르면 공통 영역 밖의 after 부분도 바뀐 영역이다. pixels가 null이거나 stride < width*4면 FAILED
core::Result<ImageDiff> compare_images(const ImageView &before, const ImageView &after,
                                       const ImageOptions &options = {});

} // namespace filescope::diff
```

#### R3 추가 (diff.hpp)

HIS-010(바이너리 비교). 같은 위치의 바이트끼리 비교한다(삽입·삭제 정렬 없음). 앞에 바이트가 끼어들면 그 뒤가 모두 바뀐 것으로 보인다. 이 한계는 화면 문구로 숨기지 않는다.

```cpp
namespace filescope::diff {

struct ByteRange {
    std::uint64_t offset = 0; // 두 쪽 공통 오프셋
    std::uint64_t length = 0;
};
struct BinaryDiff {
    std::uint64_t old_size = 0, new_size = 0;
    std::uint64_t changed_bytes = 0;               // 공통 길이 min(old, new) 안에서 다른 바이트 수
    std::vector<ByteRange> ranges;                 // 공통 길이 안의 바뀐 구간, 오프셋 순, 최대 max_ranges
    std::uint32_t range_count = 0;                 // 잘리기 전 전체 구간 수
    std::optional<std::uint64_t> first_difference; // 같으면 nullopt. 길이만 다르면 공통 길이 값
};
struct BinaryOptions {
    std::uint32_t merge_gap = 8;    // 같은 바이트가 이 수 이하로 끼인 두 구간은 하나로 합친다
    std::uint32_t max_ranges = 256;
};
// [any] 공통 길이 밖의 꼬리는 ranges에 넣지 않는다(old_size·new_size 차이로 보인다)
BinaryDiff compare_binary(std::string_view before, std::string_view after, const BinaryOptions &options = {});

} // namespace filescope::diff
```

### 인터페이스 §10 search (`src/search/search.hpp`, R2)

SRC-001(파일명), SRC-003(재귀), SRC-004(확장자). 색인 없이 디렉터리를 걷는다(SRC-013 색인·FTS는 R3). SRS 검색 공통 계약: 취소 가능, 접근 불가 경로 표시.

```cpp
namespace filescope::search {

using SearchId = std::uint64_t; // 0은 무효

struct Query {
    std::string root;                      // 절대 경로
    Glib::ustring text;                    // 이름 부분 일치. 표시 이름(Glib::filename_display_name)을 casefold해 비교. 비면 모든 이름
    std::vector<Glib::ustring> extensions; // 점 없이("md", "PNG"), casefold 비교. 비면 제한 없음
    bool recursive = true;
    bool show_hidden = false;              // false면 '.' 시작 항목과 그 하위를 건너뜀
    std::size_t max_results = 5000;
};

struct Hit {
    std::string path;  // 절대 원본 바이트 경로
    core::Entry entry; // lstat 기준 (nav 목록과 같은 필드)
};

struct Summary {
    std::size_t hits = 0;
    std::size_t dirs_scanned = 0;
    std::vector<std::string> denied; // 읽지 못한 디렉터리 (최대 100개, 넘으면 denied_more)
    bool denied_more = false;
    bool truncated = false;          // max_results에서 멈춤
};

class Searcher {
  public:
    Searcher();  // [main] worker 스레드 1개 시작
    ~Searcher(); // [main] 진행 중 검색 취소 → 합류 → Dispatcher 소멸. 반환 후 신호 없음
    Searcher(const Searcher &) = delete;
    Searcher &operator=(const Searcher &) = delete;

    // [main] root 검증(validate_absolute, 디렉터리) 실패는 Error. 진행 중 검색이 있으면 취소하고
    // 그 검색의 signal_done(CANCELLED)이 새 검색 결과보다 먼저 온다
    core::Result<SearchId> start(Query query);
    bool cancel(SearchId id); // [main] 모르거나 끝났으면 false

    // [main에서 호출됨] 결과 묶음. 최대 10Hz, 묶음당 최대 500개. vector는 호출 동안만 유효
    sigc::signal<void(SearchId, const std::vector<Hit> &)> &signal_hits();
    // [main에서 호출됨] 검색마다 정확히 한 번. 취소는 Error CANCELLED
    sigc::signal<void(SearchId, const core::Result<Summary> &)> &signal_done();
};

} // namespace filescope::search
```
- 순회는 dirfd 기반(`openat(O_DIRECTORY|O_NOFOLLOW)`, `fstatat(AT_SYMLINK_NOFOLLOW)`)이고 링크를 따라가지 않으며 root와 `st_dev`가 다른 디렉터리(마운트 경계)는 들어가지 않는다. 결과 순서는 순회 순서이고 정렬은 ui가 한다.

#### R3 추가 (search.hpp)

SRC-002(실시간 검색: 다시 시작 규칙은 기존 start 그대로, 300ms 입력 대기는 ui §7 R3), SRC-005(내용), SRC-006(정규식), SRC-007(glob), SRC-008(크기), SRC-009(날짜), SRC-012(복합 조건). 새 패키지 없이 `Glib::Regex`와 `GPatternSpec`(`g_pattern_spec_match`)을 쓴다. 색인(SRC-013~015)은 R4 이후다.

```cpp
namespace filescope::search {

enum class NameMode {
    SUBSTRING, // R2 동작: casefold 부분 일치
    GLOB,      // SRC-007: g_pattern_spec_match. 패턴과 표시 이름을 모두 casefold한 뒤 이름 전체와 맞춘다('*', '?'만, 경로 구분자 없음)
    REGEX,     // SRC-006: Glib::Regex(CASELESS | OPTIMIZE), 표시 이름에서 부분 일치(match)
};

// R3: Query에 필드 추가. 비어 있는(nullopt·빈 문자열) 조건은 적용하지 않고, 적용하는 조건은 모두 AND(SRC-012)
struct Query {
    // ... R2 필드 그대로 (text의 뜻은 name_mode가 정한다)
    NameMode name_mode = NameMode::SUBSTRING;
    std::optional<std::uint64_t> min_size;         // SRC-008, 바이트, 포함
    std::optional<std::uint64_t> max_size;         // 포함
    std::optional<std::int64_t> modified_after_ns; // SRC-009, mtime, 포함
    std::optional<std::int64_t> modified_before_ns;// 제외
    Glib::ustring content;                         // SRC-005, 비면 내용 조건 없음. casefold 부분 일치
    std::uint64_t content_max_file_bytes = 4u * 1024u * 1024u; // 이보다 큰 파일은 내용 검사를 건너뜀
};

// R3: Summary에 필드 추가
struct Summary {
    // ... R2 필드 그대로
    std::size_t content_skipped = 0; // 내용 조건이 있을 때 크기 초과·비 UTF-8·NUL·읽기 실패로 검사하지 못한 정규 파일 수
};

} // namespace filescope::search
```
- start 검증 추가: REGEX 패턴 컴파일 실패, GLOB·REGEX에서 text가 빔, min_size > max_size, modified_after_ns ≥ modified_before_ns → FAILED(메시지에 이유), 검색을 시작하지 않는다. 컴파일 검사는 start(main)에서 하고 worker는 같은 패턴을 자기 스레드에서 다시 컴파일해 쓴다(스레드 사이에 Regex·PatternSpec 객체를 넘기지 않는다).
- 크기·내용 조건이 하나라도 있으면 정규 파일만 결과가 된다(디렉터리·링크 제외). 날짜·이름 조건은 모든 종류에 적용한다.
- 검사 순서는 싼 것부터: 숨김 → 이름 → 크기·날짜(lstat 값) → 내용. 내용은 앞 조건을 모두 통과한 파일만 읽는다.
- 내용 검사(SRC-005): `openat(O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC)` 후 fstat이 정규 파일이고 크기가 content_max_file_bytes 이하일 때만 전체를 읽는다. NUL이 있거나 UTF-8이 아니면 건너뛴다(content_skipped). 맞춤은 `Glib::ustring::casefold` 뒤 부분 문자열 찾기다. 줄 위치·미리보기 문맥은 R3에 없다. 내용 검사 중에도 취소 확인은 파일마다 한다.
- 정규식 시간: PCRE2 기본 match limit에 걸려 맞춤이 실패하면(예외든 false든) 그 이름을 맞지 않음으로 보고 계속한다(검색 전체를 멈추지 않는다). 정규식은 이름에만 쓰고 내용에는 쓰지 않는다.

#### R4 추가 (search.hpp: 색인)

SRC-013(인덱스), SRC-014(FTS5), SRC-015(이벤트 동기화). 색인은 search가 따로 여는 `index.db`(DB §11)에 있고 his DB와 무관하다(ADR-0011 결정 2). search만 `sqlite3.h`를 include하는 두 번째 모듈이 된다. 기존 `Searcher`는 그대로다.

```cpp
namespace filescope::search {

struct IndexLimits {                                   // 측정 전 가정 (미결 E-19)
    std::uint64_t max_body_bytes_per_file = 1u * 1024u * 1024u; // 더 큰 파일은 이름·메타데이터만
    std::uint64_t max_total_body_bytes = 512u * 1024u * 1024u;  // 본문 합계. 넘으면 그 뒤 파일은 이름만(루트 LIMITED)
    std::uint32_t max_docs = 500000;                   // 전체 항목 수. 넘으면 그 루트 순회를 멈춤(LIMITED)
    std::uint32_t sync_delay_ms = 1000;                // 경로별 마지막 이벤트 뒤 대기(같은 경로 이벤트 합치기)
};

struct IndexOptions {
    std::string data_dir; // 비면 Glib::get_user_data_dir() + "/filescope". his와 같은 디렉터리 규칙(DB §1)
    IndexLimits limits;
};

enum class RootIndexState {
    SCANNING, // 첫 색인 또는 재탐색 중
    READY,    // 이벤트로 따라가는 중
    STALE,    // 감시가 멈췄거나 OVERFLOW 뒤 RESYNC_DONE 전. 결과는 주지만 오래됐을 수 있다
    LIMITED,  // 한도에 걸려 일부만 색인됨(이름 또는 본문)
};

struct IndexedRoot {
    std::string path;
    RootIndexState state = RootIndexState::SCANNING;
    std::uint64_t docs = 0;                     // 색인된 항목 수
    std::uint64_t pending = 0;                  // 반영 대기 중인 경로 수(sync_delay 안, 재탐색 남은 수 포함)
    std::optional<std::int64_t> last_scan_us;   // 마지막 전체·재탐색 완료 시각
};

struct IndexQuery {
    std::string root;                          // 절대 경로. 색인 루트 자신이거나 그 아래
    Glib::ustring text;                        // 이름 casefold 부분 일치. 비면 이름 조건 없음
    Glib::ustring content;                     // 본문 부분 일치(FTS5 trigram). 비거나 3글자 이상(UTF-8 글자 수)이어야 한다
    std::vector<Glib::ustring> extensions;     // R2 Query와 같은 뜻
    bool show_hidden = false;
    std::optional<std::uint64_t> min_size, max_size;                 // R3 Query와 같은 뜻
    std::optional<std::int64_t> modified_after_ns, modified_before_ns;
    std::size_t max_results = 5000;
};

struct IndexResult {
    std::vector<Hit> hits;   // 질의 뒤 lstat으로 다시 확인한 것만(사라진 경로는 뺌). core::Entry는 그 lstat 값
    bool truncated = false;  // max_results에서 멈춤
    bool stale = false;      // 질의 범위의 색인 루트가 READY가 아니었다
    std::uint64_t pending = 0; // 질의 시점 그 루트의 반영 대기 수 (화면 "반영 대기 N개")
};

using IndexSlot = sigc::slot<void(core::Result<IndexResult>)>;
using IndexDoneSlot = sigc::slot<void(core::Result<void>)>;

class Index {
  public:
    // [main] data_dir 준비(his와 같은 0700·소유자 규칙), index.db 열기·PRAGMA·스키마 확인, 색인 스레드 시작.
    // FTS5나 trigram 토크나이저가 없으면 NOT_SUPPORTED. 손상(SQLITE_CORRUPT·NOTADB)이거나 user_version이 다르면
    // index.db를 지우고 새로 만든다(색인은 캐시다. 루트 목록도 잃는다). 그 밖의 실패는 IO/FAILED
    static core::Result<std::unique_ptr<Index>> open(IndexOptions options);
    ~Index(); // [main] shutdown()
    Index(const Index &) = delete;
    Index &operator=(const Index &) = delete;
    // [main] 진행 중 순회 중단 → 쌓인 반영을 한 트랜잭션으로 쓰고 → 닫기 → 합류 → Dispatcher 소멸. 반환 후 신호·슬롯 없음
    void shutdown();

    // [main] 루트를 색인 대상으로 저장하고 전체 순회를 시작한다. 이미 있으면 그대로 성공. 다른 색인 루트와 겹치면(같음 제외
    // 조상·자손) EXISTS. path는 validate_absolute, 디렉터리
    void add_root(const std::string &path, IndexDoneSlot done);
    // [main] 루트와 그 항목을 지운다. 없으면 NOT_FOUND
    void remove_root(const std::string &path, IndexDoneSlot done);
    // [main] 색인 루트 목록의 사본(색인 스레드가 보낸 최근 상태)
    std::vector<IndexedRoot> roots() const;
    // [main] ui가 mon 상태를 넘긴다. watched=true(ACTIVE·DEGRADED가 됨)면 STALE·처음 연 루트를 (size, mtime_ns) 비교 재탐색,
    // false(STOPPED·ERROR·감시 해제·PAUSED)면 STALE. 색인 루트를 덮는 감시 루트가 바뀔 때마다 부른다
    void set_watched(const std::string &watch_root, bool watched);
    // [main] mon signal_events 배치. EventPtr만 복사해 색인 스레드로 넘긴다. 색인 루트 밖·data_dir 아래 경로는 버린다
    void apply_events(const std::vector<core::EventPtr> &events);
    // [main] content가 1~2글자, root가 어느 색인 루트에도 속하지 않음 → FAILED(ui는 Searcher로 돌아간다).
    // 결과 슬롯은 메인 스레드에서 정확히 한 번. shutdown 뒤에는 호출되지 않는다
    void query_async(IndexQuery query, IndexSlot done);

    sigc::signal<void(const IndexedRoot &)> &signal_root_changed(); // [main에서 호출됨] 상태·docs·pending 변화, 최대 2Hz
};

// [any] 색인에서 빼는 경로인가. his::is_excluded(DB §8)와 같은 목록을 search가 따로 구현한다(ADR-0011 결과)
bool is_index_excluded(const std::string &path, const std::string &data_dir);

} // namespace filescope::search
```
- 색인 항목: 색인 루트 아래 모든 항목(디렉터리 포함)의 경로·casefold 표시 이름·종류·크기·mtime_ns·숨김 여부. 본문은 정규 파일 중 크기가 `max_body_bytes_per_file` 이하이고 NUL이 없고 UTF-8로 유효한 것만 넣는다(R3 SRC-005 내용 검사와 같은 판정, `openat(O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC)`). 제외 경로(`is_index_excluded`)는 항목도 넣지 않고, 제외 디렉터리 아래로 들어가지 않는다.
- 순회: ADR-0010 결정 4 규칙(dirfd, 링크 미추적, 색인 루트의 마운트 경계 유지, 오류는 그 하위만 건너뜀). 500개마다 한 트랜잭션으로 쓰고, 그 사이 대기 질의를 처리한다(질의가 순회에 막히지 않음).
- 이벤트 반영(SRC-015): CLOSE_WRITE·CREATE·MOVED_IN·ATTRIB(파일) → 그 경로 다시 색인(sync_delay_ms 합치기). DELETE·MOVED_OUT → 항목 삭제(디렉터리면 접두사 범위 삭제). RENAME·MOVE → old_path 항목 삭제(디렉터리면 접두사 범위) 뒤 path 다시 색인(디렉터리면 그 아래 순회). OVERFLOW → 그 루트 STALE, RESYNC_DONE이 오면 재탐색. 다시 색인할 때 lstat 크기·mtime이 색인 값과 같으면 본문을 다시 읽지 않는다.
- 질의: 이름은 `instr(name_fold, ?)`, 본문은 `docs_fts MATCH ?`(질의 문자열을 큰따옴표 구로 감싸고 안의 `"`는 두 번 쓴다. 사용자 입력을 FTS 연산자로 해석하지 않는다), 확장자·크기·날짜·숨김·root 접두사는 SQL 조건. 결과 경로는 색인 스레드가 lstat으로 다시 확인한다. 정렬은 경로 바이트 순.
- 대소문자: 이름은 `Glib::ustring::casefold`, 본문은 trigram `case_sensitive 0`(SQLite 유니코드 접기)이라 R3 순회 검색과 일부 글자(예: 독일어 ß)에서 결과가 다를 수 있다. 화면에 따로 알리지 않는다.
- 색인은 사용자 파일을 쓰지 않는다. index.db와 -wal·-shm은 0600, data_dir 아래다.

### 인터페이스 §11 trash (`src/trash/trash.hpp`, R2)

TRASH-001(시스템 휴지통), 002(목록), 003(원위치 복원), 005(비우기), 006(선택 삭제). freedesktop 휴지통 규격의 홈 휴지통 `$XDG_DATA_HOME/Trash`(files/, info/*.trashinfo)를 직접 읽는다. 넣기는 R1 `fs::trash`(`Gio::File::trash`)가 같은 곳에 넣는다. `trash:///`(gvfsd-trash)를 쓰지 않는 이유는 데스크톱 세션 밖(Xvfb·테스트)에서 재현할 수 없기 때문이다. 다른 마운트의 `$topdir/.Trash-$uid`는 R2 목록에 없다(미결 E-13).

```cpp
namespace filescope::trash {

struct Item {
    std::string id;                            // files/ 아래 이름(원본 바이트). info/<id>.trashinfo와 짝
    std::string original_path;                 // .trashinfo Path= (URI 이스케이프 해제, 상대면 휴지통 기준으로 절대화)
    std::optional<std::int64_t> deleted_at_us; // DeletionDate= (로컬 시각), 없거나 깨지면 nullopt
    core::FileType type = core::FileType::OTHER; // files/<id> lstat
    std::uint64_t size = 0;                    // 정규 파일 lstat 크기, 그 외 0
    bool info_missing = false;                 // .trashinfo가 없거나 깨짐. 복원 불가, 삭제는 가능
};

using ListSlot = sigc::slot<void(core::Result<std::vector<Item>>)>;

std::string trash_dir(); // [any] Glib::get_user_data_dir() + "/Trash"
// [main] files/의 항목마다 Item. files/ 없는 .trashinfo는 목록에 넣지 않는다. GIO 스레드 풀, 슬롯은 메인에서 한 번
void list_async(const Glib::RefPtr<Gio::Cancellable> &cancellable, ListSlot done);
// [main] TRASH-003: 항목별 renameat2(RENAME_NOREPLACE)로 원래 경로에 옮긴 뒤 .trashinfo 삭제.
// 항목 실패: 원래 경로에 무엇이 있음 → EXISTS, 부모 없음 → NOT_FOUND, 다른 장치 → CROSS_DEVICE, info_missing → NOT_FOUND,
// 보호 경로 → PROTECTED_PATH. 항목 결과는 job ItemResult
core::Result<job::JobId> restore(job::JobQueue &queue, const std::vector<std::string> &ids);
// [main] TRASH-006: 고른 항목 영구 삭제(files/<id>는 fs::remove_tree, 그 뒤 .trashinfo). CONFIRMED 필요
core::Result<job::JobId> delete_items(job::JobQueue &queue, const std::vector<std::string> &ids,
                                      fs::Confirmation confirmation);
// [main] TRASH-005: 휴지통 전체 영구 삭제. CONFIRMED 필요. 제출 시점이 아니라 본문 실행 시점의 목록을 지운다
core::Result<job::JobId> empty(job::JobQueue &queue, fs::Confirmation confirmation);

} // namespace filescope::trash
```
- id는 `/`가 없는 이름이어야 한다(`core::validate_name`). 실패는 제출 전 INVALID_PATH.
- 순서: 복원은 파일을 먼저 옮기고 info를 지우며, 삭제는 파일을 먼저 지우고 info를 지운다. 중간에 끊기면 files/ 없는 info만 남고 목록에서 빠진다(SRS 휴지통 공통 계약: 지원 불가 시 영구 삭제로 자동 전환 금지는 R1 fs::trash가 지킨다).
- 휴지통 디렉터리의 변경도 감시 루트 안이면 mon 이벤트로 보인다. trash는 mon을 모른다.

#### R3 추가 (trash.hpp, fs.hpp)

TRASH-004(지정 위치 복원), TRASH-007(삭제 시간: Item::deleted_at_us로 정렬·거르기), TRASH-008(검색), TRASH-011(복원 충돌). 기존 `restore`는 `restore_to(..., ConflictPolicy::FAIL, NONE)`에 원래 위치 요청을 넘긴 것과 같다(동작 불변). 다른 마운트 휴지통(E-13)과 TRASH-009/010/012는 R4 이후다.

```cpp
namespace filescope::fs {
// [any] R3 공개로 옮김: dir 안에 name이 없으면 name, 있으면 KEEP_BOTH 규칙("이름 (1).확장자"부터)으로 비어 있는 이름.
// 기존 내부 함수(copy·move KEEP_BOTH가 쓰는 것)를 그대로 공개한다. 고른 뒤 실제 생성은 호출자가 NOREPLACE로 하고 EEXIST면 다시 부른다
core::Result<std::string> keep_both_name(const std::string &dir, const std::string &name);
} // namespace filescope::fs

namespace filescope::trash {

struct RestoreRequest {
    std::string id;                        // files/ 아래 이름
    std::optional<std::string> target_dir; // TRASH-004: 있으면 이 디렉터리(절대 경로)에 원래 이름으로. 없으면 원래 위치
};

// [any] TRASH-011: 대상 경로(target_dir 또는 원래 부모 + 원래 이름)에 이미 무엇이 있는 요청의 id. lstat만 한다.
// id 형식 오류는 INVALID_PATH, info_missing인데 target_dir 없음은 NOT_FOUND
core::Result<std::vector<std::string>> find_conflicts(const std::vector<RestoreRequest> &requests);

// [main] TRASH-004/011. 항목마다 대상 경로를 정해 renameat2(RENAME_NOREPLACE)로 옮긴 뒤 .trashinfo를 지운다.
// 대상 이름: 원래 이름(original_path의 마지막 요소). info_missing 항목은 target_dir이 있을 때만 복원하고 이름은 id.
// 충돌(대상에 무엇이 있음): FAIL → 항목 EXISTS, SKIP → skipped, KEEP_BOTH → fs::keep_both_name으로 고른 이름,
// OVERWRITE → CONFIRMED 필요(아니면 제출 전 NOT_CONFIRMED). 기존 대상을 fs::trash로 먼저 휴지통에 넣고(영구 삭제 없음) 옮긴다.
//   fs::trash 실패 → 항목 오류, 양쪽 불변. 디렉터리 대상에 파일 → IS_DIRECTORY, 파일 대상에 디렉터리 → NOT_DIRECTORY(R1 덮어쓰기 금지 규칙).
// 그 밖의 항목 오류와 검사(PROTECTED_PATH, 부모 없음 NOT_FOUND, CROSS_DEVICE)는 restore와 같다. target_dir 검증 실패
// (validate_absolute, 디렉터리 아님)는 제출 전 Error. 항목 결과는 job ItemResult
core::Result<job::JobId> restore_to(job::JobQueue &queue, const std::vector<RestoreRequest> &requests,
                                    fs::ConflictPolicy policy, fs::Confirmation confirmation);

struct ItemFilter {
    Glib::ustring text;                        // TRASH-008: 원래 이름 또는 원래 경로의 표시 이름에 casefold 부분 일치. 비면 조건 없음
    std::optional<std::int64_t> deleted_after_us;  // TRASH-007, 포함. 범위가 있으면 deleted_at_us 없는 항목은 빠진다
    std::optional<std::int64_t> deleted_before_us; // 제외
};
// [any] 메모리 거르기. 입력 순서 유지
std::vector<Item> filter_items(const std::vector<Item> &items, const ItemFilter &filter);

} // namespace filescope::trash
```

#### R4 추가 (trash.hpp: 정책·자동 정리·보호)

TRASH-009(자동 정리), TRASH-010(용량 제한), TRASH-012(보호 파일). 정책과 보호 목록은 `$XDG_CONFIG_HOME/filescope/trash.ini`(Glib::KeyFile)에 둔다(ADR-0011 결정 4). 홈 휴지통만 대상이다(E-13 그대로).

```cpp
namespace filescope::trash {

// R4: Item에 필드 추가
struct Item {
    // ... R2 필드 그대로
    bool is_protected = false; // TRASH-012. list_async가 trash.ini 보호 목록으로 채운다
};

struct Policy {
    bool auto_cleanup = false;                         // TRASH-009, 기본 꺼짐
    std::uint32_t max_age_days = 30;                   // 1~3650. 삭제 시각이 이보다 오래된 항목
    bool size_limit = false;                           // TRASH-010, 기본 꺼짐
    std::uint64_t max_total_bytes = 5ull * 1024 * 1024 * 1024; // 1MiB~16TiB. 넘으면 오래된 것부터 지워 이 값 아래로
};

struct ProtectedKey {          // 보호 항목 식별: id만으로는 다른 파일이 같은 id를 다시 받을 수 있어 삭제 시각을 함께 본다
    std::string id;
    std::string deletion_date; // .trashinfo DeletionDate= 문자열 그대로(없으면 빈 문자열)
};

struct Settings {
    Policy policy;
    std::vector<ProtectedKey> protected_items;
};

std::string settings_path(); // [any] Glib::get_user_config_dir() + "/filescope/trash.ini"
// [any] 파일이 없으면 기본값으로 성공. 깨진 값은 그 키만 기본값으로 두고 결과의 warning에 적는다(CFG 공통 계약: 안전 기본값과 오류 표시)
struct LoadedSettings { Settings settings; std::optional<core::Error> warning; };
LoadedSettings load_settings();
// [any] 범위 검사 실패 → FAILED, 파일은 그대로. 같은 디렉터리 임시 파일 + rename으로 원자 저장(nav 즐겨찾기와 같은 방식), 0600
core::Result<void> save_settings(const Settings &settings);
// [any] TRASH-012. 보호 목록에 넣거나 빼고 저장한다. 휴지통에 없는 id → NOT_FOUND
core::Result<void> set_protected(const std::string &id, bool is_protected);

struct SizedItem { Item item; std::uint64_t tree_bytes = 0; }; // files/<id> 전체 논리 크기(디렉터리는 하위 정규 파일 st_size 합, 링크 미추적)
// [any] 순수 함수. 지울 id 목록(오래된 것부터). 보호 항목, deleted_at_us 없는 항목(나이를 모름)은 나이 조건에서 빼고,
// 용량 조건에서는 deleted_at_us 없는 항목을 가장 오래된 것으로 본다. 보호 항목은 합계에는 넣되 지우지 않는다
std::vector<std::string> plan_cleanup(const std::vector<SizedItem> &items, const Policy &policy, std::int64_t now_us);
// [main] TRASH-009/010. CONFIRMED 필요(아니면 제출 전 NOT_CONFIRMED). policy의 두 조건이 모두 꺼져 있으면 제출 전 FAILED.
// job 본문이 휴지통 목록을 다시 읽고 → 항목 크기 계산(dirfd 순회, 취소 확인) → plan_cleanup → delete_items와 같은 순서로 영구 삭제.
// 보호 목록은 본문 시작 때 load_settings로 다시 읽는다. 항목 결과는 job ItemResult(지운 것 ok)
core::Result<job::JobId> cleanup(job::JobQueue &queue, const Policy &policy, fs::Confirmation confirmation);

} // namespace filescope::trash
```
- R2 `empty` 변경(R4): 본문 실행 시점에 보호 항목을 빼고 지운다. 보호 항목은 ItemResult skipped다. 보호 항목도 `delete_items`로 골라서 지우면 지운다(사용자가 고른 것). 지우거나 복원해 휴지통에서 사라진 id는 다음 `save_settings`·`set_protected` 때 보호 목록에서 정리한다.
- 자동 정리는 trash 모듈이 스스로 시작하지 않는다. 시점은 ui가 정한다(인터페이스 §7 R4 추가). 정책을 켤 때의 사용자 확인이 영구 삭제 동의이고 ui는 그 뒤 실행마다 CONFIRMED를 넘긴다.
- trash.ini 형식: 그룹 `[policy]`의 `auto_cleanup`, `max_age_days`, `size_limit`, `max_total_bytes`, 그룹 `[protected]`의 키 = id(KeyFile 키로 쓸 수 없는 바이트는 `Glib::uri_escape_string`), 값 = deletion_date.

### 인터페이스 §12 disk (`src/disk/disk.hpp`, R3)

DISK-001(사용량), DISK-003(디렉터리 용량), DISK-004(treemap 배치), DISK-006(확장자), DISK-007(큰 파일), DISK-008(큰 폴더), DISK-010(빈 파일), DISK-011(빈 폴더), DISK-014(끊어진 링크). 집계 규칙의 근거는 ADR-0010 결정 4. GTK·파일 쓰기가 없다. 의존은 core, glibmm, sigc++.

```cpp
namespace filescope::disk {

struct Usage {
    std::uint64_t total_bytes = 0;     // f_blocks * f_frsize
    std::uint64_t free_bytes = 0;      // f_bfree * f_frsize (root 예약분 포함)
    std::uint64_t available_bytes = 0; // f_bavail * f_frsize (일반 사용자가 쓸 수 있는 양, 화면 기본값)
    std::uint64_t total_inodes = 0;    // f_files, 파일 시스템이 모르면 0
    std::uint64_t free_inodes = 0;     // f_favail
    bool read_only = false;            // ST_RDONLY
};
// [any] DISK-001. statvfs 한 번. path는 validate_absolute, 실패는 core::error_from_errno
core::Result<Usage> usage(const std::string &path);

enum class Metric { LOGICAL, ALLOCATED };

struct Size {
    std::uint64_t logical = 0;   // st_size 합
    std::uint64_t allocated = 0; // st_blocks * 512 합
};

struct Options {
    std::string root;                  // 절대 경로, 디렉터리
    Metric metric = Metric::ALLOCATED; // 정렬·상위 N·treemap 기준
    bool show_hidden = true;           // false면 '.' 시작 항목과 그 하위를 건너뜀
    std::size_t top_n = 50;            // DISK-007/008, 1~1000
    std::uint32_t tree_depth = 4;      // nodes에 넣을 디렉터리 깊이(root가 0)
    std::size_t max_nodes = 20000;     // nodes 상한. 넘거나 tree_depth보다 깊은 디렉터리는 부모 합계에만 들어간다
    std::size_t max_listed = 1000;     // 빈 파일·빈 폴더·끊어진 링크 목록 각각의 상한
};

struct DirNode {                          // DISK-003/004
    std::string path;
    Size size;                            // 하위 전체 합
    std::uint64_t files = 0;              // 하위 전체 정규 파일 수(하드 링크는 한 번)
    std::vector<std::uint32_t> children;  // nodes 인덱스, metric 내림차순
};
struct DirTotal { std::string path; Size size; std::uint64_t files = 0; };     // DISK-008
struct FileItem { std::string path; Size size; std::int64_t mtime_ns = 0; };   // DISK-007
struct ExtStat { std::string ext; std::uint64_t files = 0; Size size; };       // DISK-006. ext ""는 확장자 없음

struct Report {
    Metric metric = Metric::ALLOCATED;
    std::vector<DirNode> nodes;             // nodes[0]이 root
    std::vector<ExtStat> extensions;        // metric 내림차순, 전부
    std::vector<FileItem> largest_files;    // metric 내림차순 상위 top_n
    std::vector<DirTotal> largest_dirs;     // root를 뺀 모든 디렉터리 중 metric 내림차순 상위 top_n (깊이 제한 없음)
    std::vector<std::string> empty_files;   // DISK-010, 순회 순서, max_listed까지
    std::vector<std::string> empty_dirs;    // DISK-011
    std::vector<std::string> broken_links;  // DISK-014
    std::uint64_t empty_files_count = 0, empty_dirs_count = 0, broken_links_count = 0; // 잘리기 전 수
    std::uint64_t files = 0, dirs = 0;      // 센 정규 파일(하드 링크 한 번)·디렉터리 수
    std::uint64_t hardlinks_deduplicated = 0; // 이미 센 (dev, ino)라 더하지 않은 경로 수
    std::vector<std::string> mount_points;  // 들어가지 않은 마운트 경계 디렉터리 (최대 100)
    std::vector<std::string> denied;        // 읽지 못한 디렉터리 (최대 100, 넘으면 denied_more)
    bool denied_more = false;
    std::uint64_t errors = 0;               // EACCES·EPERM·ENOENT·ENOTDIR 외 오류로 건너뛴 항목 수
};

struct Progress { std::uint64_t files = 0, dirs = 0; Size size; std::string current_dir; };

using AnalysisId = std::uint64_t; // 0은 무효

class Analyzer {
  public:
    Analyzer();  // [main] worker 스레드 1개 시작
    ~Analyzer(); // [main] 진행 중 분석 취소 → 합류 → Dispatcher 소멸. 반환 후 신호 없음
    Analyzer(const Analyzer &) = delete;
    Analyzer &operator=(const Analyzer &) = delete;

    // [main] 검증(validate_absolute, top_n 범위, root가 디렉터리이고 열림) 실패는 Error. 진행 중 분석이 있으면 취소하고
    // 그 signal_done(CANCELLED)이 새 분석 결과보다 먼저 온다
    core::Result<AnalysisId> start(Options options);
    bool cancel(AnalysisId id); // [main] 모르거나 끝났으면 false

    // [main에서 호출됨] 최대 10Hz. 인자는 호출 동안만 유효
    sigc::signal<void(AnalysisId, const Progress &)> &signal_progress();
    // [main에서 호출됨] 분석마다 정확히 한 번. 취소는 Error CANCELLED
    sigc::signal<void(AnalysisId, const core::Result<Report> &)> &signal_done();
};

struct TreemapRect {
    std::uint32_t node = 0;  // Report::nodes 인덱스
    std::uint32_t depth = 1; // 기준 노드의 자식이 1
    double x = 0, y = 0, width = 0, height = 0;
};
// [any] DISK-004. nodes[node]의 자식을 (x, y, width, height) 안에 squarified 방식으로 배치하고 depth 단계까지 재귀한다.
// 넓이는 metric 크기에 비례한다. 부모 크기에서 자식 합을 뺀 나머지(직접 담긴 파일, 깊이 밖 디렉터리)도 이름 없는 칸으로
// 자리를 차지하지만 결과에는 넣지 않는다(그래서 칸 넓이 비율이 부모 대비 실제 비율과 같다). 크기 0인 자식과 넓이가
// min_area 미만인 칸은 넣지 않는다. node 범위 밖이거나 width·height ≤ 0이면 빈 결과
std::vector<TreemapRect> layout_treemap(const Report &report, std::uint32_t node, double x, double y,
                                        double width, double height, std::uint32_t depth = 1,
                                        double min_area = 16.0);

} // namespace filescope::disk
```
- 순회·크기·하드 링크·마운트 경계·빈 항목·끊어진 링크·오류 규칙은 ADR-0010 결정 4 그대로다. 열린 디렉터리 fd는 깊이마다 하나이며(재귀 대신 명시 스택), 깊이 256을 넘는 하위는 errors로 세고 들어가지 않는다(fd 소진 방지).
- 확장자(DISK-006): 이름의 마지막 `.` 뒤 부분이다. 이름이 `.`으로 시작하고 다른 `.`이 없으면(`.bashrc`) 확장자 없음. ASCII 글자만 소문자로 바꾸고 바이트는 그대로 둔다. 길이가 1~16바이트가 아니면 확장자 없음.
- 정규 파일이 아닌 항목(링크, FIFO, 소켓, 장치)은 크기 0이고 files에 세지 않는다. dirs는 들어간 디렉터리 수다(root 포함).
- 크기 합은 overflow를 확인한다(메모리 §4).
- `src/disk/disk_testing.hpp`(tests 전용): 디렉터리 경로별 `st_dev` 덮어쓰기(마운트 경계 흉내)와 디렉터리를 연 직후 부르는 훅(순회 중 삭제·오류 주입)을 둔다. 이름과 형태는 구현 작업이 정한다.

#### R4 추가 (disk.hpp: 파티션·중복)

DISK-002(파티션), DISK-012(중복). 근거는 ADR-0011 결정 5. 쓰기 없음은 그대로다.

```cpp
namespace filescope::disk {

struct MountEntry {               // /proc/self/mountinfo 한 줄
    std::uint32_t mount_id = 0;
    std::string mount_point;      // 8진 이스케이프(\040 등) 풀어 원본 바이트
    std::string root;             // 그 파일 시스템 안의 마운트된 경로(bind 마운트면 "/" 아님)
    std::string fs_type;          // "ext4", "btrfs", "fuse.sshfs" 등(이스케이프 풀어서)
    std::string source;           // 장치("/dev/sda2") 또는 원본 이름
    bool read_only = false;       // 마운트 옵션 ro
    std::uint32_t major = 0, minor = 0;
};
// [any] 순수 함수. 형식이 깨진 줄은 건너뛰고 skipped_lines를 올린다
struct MountTable { std::vector<MountEntry> entries; std::uint32_t skipped_lines = 0; };
MountTable parse_mountinfo(std::string_view text);

enum class PartitionKind { DEVICE, VIRTUAL, REMOTE }; // VIRTUAL: proc, sysfs, cgroup*, tmpfs 등 장치 없는 것, REMOTE: 네트워크·FUSE

struct Partition {
    MountEntry mount;
    PartitionKind kind = PartitionKind::DEVICE;
    std::optional<Usage> usage;           // REMOTE는 기본 nullopt(부르지 않음), 실패도 nullopt
    std::optional<core::Error> usage_error;
};
struct PartitionOptions {
    bool include_virtual = false; // false면 VIRTUAL 빼기(tmpfs 중 /tmp·/dev/shm·/run/user/<uid>는 남김)
    bool query_remote = false;    // true면 REMOTE도 statvfs(멈출 수 있음)
};
// [any] DISK-002. /proc/self/mountinfo를 읽어(4MiB 상한) 나누고 마운트마다 disk::usage. 같은 (major, minor, root)가 여러 번이면
// 처음 것만(bind 중복 제거). 정렬은 mount_point 바이트 순. 파일을 못 읽으면 core::error_from_errno. GIO 작업 스레드에서 부른다
core::Result<std::vector<Partition>> list_partitions(const PartitionOptions &options = {});

struct DuplicateOptions {
    std::string root;               // 절대 경로, 디렉터리
    std::uint64_t min_size = 1;     // 이보다 작은 파일은 보지 않음(0 크기는 항상 제외)
    bool show_hidden = true;
    std::size_t max_groups = 1000;  // 낭비 바이트 내림차순 상위만
    std::uint32_t partial_bytes = 64u * 1024u; // 2단계 해시 범위(앞부분)
};
struct DuplicateGroup {
    std::uint64_t size = 0;
    std::string sha256;              // 소문자 hex 64자, 전체 내용
    std::vector<std::string> paths;  // 2개 이상, 경로 바이트 순. 같은 (dev, ino)는 처음 만난 하나만
    std::uint64_t wasted_bytes = 0;  // size × (paths 수 − 1)
};
struct DuplicateReport {
    std::vector<DuplicateGroup> groups;  // wasted_bytes 내림차순, 최대 max_groups
    std::uint64_t group_count = 0;       // 잘리기 전
    std::uint64_t wasted_bytes = 0;      // 잘리기 전 전체 합
    std::uint64_t files_scanned = 0, files_hashed = 0, bytes_hashed = 0;
    std::uint64_t changed_during_scan = 0; // 해시 앞뒤 fstat(크기·mtime)이 달라 뺀 파일 수
    std::uint64_t hardlinks_skipped = 0;
    std::vector<std::string> denied;     // Report와 같은 규칙(최대 100, denied_more)
    bool denied_more = false;
    std::uint64_t errors = 0;
};
enum class DuplicateStage { COLLECT, PARTIAL_HASH, FULL_HASH };
struct DuplicateProgress { DuplicateStage stage = DuplicateStage::COLLECT; std::uint64_t files = 0, bytes = 0, total = 0; };

class DuplicateFinder {   // Analyzer와 같은 수명·신호 규칙
  public:
    DuplicateFinder();  // [main] worker 스레드 1개 시작
    ~DuplicateFinder(); // [main] 진행 중 찾기 취소 → 합류 → Dispatcher 소멸. 반환 후 신호 없음
    DuplicateFinder(const DuplicateFinder &) = delete;
    DuplicateFinder &operator=(const DuplicateFinder &) = delete;
    // [main] 검증 실패(validate_absolute, 디렉터리, max_groups 1~10000, partial_bytes 4KiB~1MiB)는 Error.
    // 진행 중 찾기가 있으면 취소하고 그 CANCELLED가 먼저 온다
    core::Result<AnalysisId> start(DuplicateOptions options);
    bool cancel(AnalysisId id);
    sigc::signal<void(AnalysisId, const DuplicateProgress &)> &signal_progress();          // 최대 10Hz
    sigc::signal<void(AnalysisId, const core::Result<DuplicateReport> &)> &signal_done();  // 정확히 한 번
};

} // namespace filescope::disk
```
- 중복 3단계: (1) 순회(ADR-0010 결정 4, 정규 파일만, min_size 미만·0 제외, 같은 (dev, ino)는 한 번)로 크기별로 모은다. 크기가 하나뿐인 묶음은 버린다. (2) 남은 파일의 앞 `partial_bytes`를 SHA-256(`Glib::Checksum`, his 캡처와 같은 해시)으로 묶는다. 크기가 partial_bytes 이하인 파일은 이 해시가 전체 해시다. (3) 앞부분이 같은 파일만 전체를 64KiB씩 읽어 SHA-256. 파일 열기는 `openat(O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC)`, 읽기 전후 fstat의 크기·mtime_ns가 다르면 그 파일을 빼고 changed_during_scan을 올린다. 취소는 1MiB 읽을 때마다 확인한다.
- 원격·FUSE 마운트는 마운트 경계 규칙으로 들어가지 않는다(root가 그 안이면 그 파일 시스템 안은 본다).
- mountinfo 형식: `id parent major:minor root mount_point options [optional...] - fs_type source super_options`. `-` 구분자를 찾아 뒤를 읽는다(선택 필드 수가 정해져 있지 않다). REMOTE 판정은 fs_type이 `nfs`, `nfs4`, `cifs`, `smb3`, `smbfs`, `9p`, `afs`, `ceph`, `glusterfs`이거나 `fuse.`로 시작하는 것(`fuse.sshfs` 등)이다. `fuseblk`(로컬 NTFS·exFAT 장치)는 REMOTE가 아니다. VIRTUAL은 source가 `/dev/`로 시작하지 않고 fs_type이 REMOTE가 아닌 것이다.

### 인터페이스 §13 pre (`src/pre/pre.hpp`, R3)

PRE-009(CSV), PRE-010(HEX 조회)의 계산과 미리보기용 바이트 읽기. 파싱·서식 함수는 GTK·스레드·전역 상태가 없는 순수 함수이고, `read_window`만 파일을 읽는다(쓰지 않음). 의존은 core, glibmm(UTF-8 검사)뿐이다. PRE-004 이미지, PRE-015 Quick Look은 ui가 한다(인터페이스 §7 R3 추가).

```cpp
namespace filescope::pre {

struct Window {
    std::string bytes;
    std::uint64_t offset = 0;    // 요청한 offset
    std::uint64_t file_size = 0; // fstat 크기
};
// [any] path의 offset부터 최대 max_bytes를 읽는다. open(O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC) 후 fstat이 정규 파일이 아니면
// NOT_SUPPORTED. max_bytes가 4MiB를 넘으면 TOO_LARGE. offset이 파일 끝 이상이면 bytes가 빈 성공. 짧은 read는 끝까지 이어 읽는다
core::Result<Window> read_window(const std::string &path, std::uint64_t offset, std::size_t max_bytes);

struct CsvOptions {
    char delimiter = ',';                    // ui가 .tsv면 '\t'
    std::size_t max_rows = 10000;
    std::size_t max_columns = 256;
    std::size_t max_field_bytes = 64 * 1024;
};
struct CsvTable {
    std::vector<std::vector<std::string>> rows; // 레코드마다 필드. 첫 행을 머리로 볼지는 ui가 정한다
    std::size_t columns = 0;                    // 가장 긴 행의 필드 수 (max_columns 이하)
    bool truncated = false;                     // max_rows·max_columns·max_field_bytes 중 하나로 잘림
    std::optional<std::size_t> error_record;    // 형식 오류가 난 레코드 번호(1부터). rows는 그 앞 레코드까지
};
// [any] PRE-009. RFC 4180에 다음 관용을 더한다: 레코드 끝 CRLF 또는 LF, 맨 앞 UTF-8 BOM 제거, 마지막 레코드의 줄바꿈 생략,
// 행마다 다른 필드 수. 따옴표 필드 안에서는 구분자·CR·LF를 글자로 보고 `""`는 따옴표 하나다. 따옴표 없는 필드 중간의 `"`는 글자다.
// 형식 오류(error_record): 닫는 따옴표 뒤에 구분자·줄 끝·입력 끝이 아닌 글자, 따옴표 안에서 입력이 끝남.
// 잘림: max_columns를 넘는 필드는 버리고, max_field_bytes를 넘는 필드는 그 길이에서 자르되 UTF-8 글자 중간에서 자르지 않는다.
// text가 UTF-8이 아니면 NOT_SUPPORTED. delimiter가 '"', '\r', '\n', '\0'이면 FAILED. 빈 입력은 행 0개
core::Result<CsvTable> parse_csv(std::string_view text, const CsvOptions &options = {});

struct HexOptions {
    std::size_t bytes_per_line = 16; // 1~64
    std::size_t group_bytes = 2;     // 1~bytes_per_line
};
// [any] PRE-010. xxd 기본 출력과 같은 형식. 줄마다: 오프셋(base_offset + 줄 시작 위치, 소문자 hex 8자리, 넘으면 필요한 만큼)
// + ": " + 바이트의 소문자 hex 2자리를 group_bytes개씩 묶고 묶음마다 뒤에 공백 하나(줄 끝 묶음 포함) + 공백 하나 + ASCII(0x20~0x7e는
// 그대로, 나머지는 '.') + "\n". 마지막 줄의 hex 부분은 꽉 찬 줄과 같은 폭이 되게 공백으로 채운다. 옵션 범위 밖이면 FAILED. 빈 입력은 빈 문자열
core::Result<std::string> format_hex(std::string_view bytes, std::uint64_t base_offset = 0,
                                     const HexOptions &options = {});

} // namespace filescope::pre
```

### 인터페이스 §14 dev (`src/dev/dev.hpp`, R3)

DEV-004(Git 감지), DEV-005(Git 상태), DEV-006(브랜치), DEV-008(Log), DEV-012(IDE 연동), DEV-013(프로젝트 감지). git은 libgit2 없이 `git` 실행 파일을 argv로 부른다(ADR-0010). SRS 개발 도구 공통 계약: argv 실행, 명시적 사용자 실행만(자동 상태 조회는 현재 uid 소유 저장소만, ui §7 R3). 의존은 core, giomm, sigc++. 셸을 거치지 않는다.

```cpp
namespace filescope::dev {

// [any] DEV-004. dir부터 위로 올라가며 `.git`(디렉터리, 또는 "gitdir: "로 시작하는 정규 파일)이 있는 첫 디렉터리를 찾는다.
// 각 단계는 fstatat(AT_SYMLINK_NOFOLLOW)로 본다. st_dev가 바뀌는 곳(마운트 경계)과 "/"에서 멈춘다(git 기본 동작과 같음).
// 없거나 중간 단계 읽기가 거부되면 nullopt(오류 아님). dir은 validate_absolute 실패만 Error
core::Result<std::optional<std::string>> find_git_root(const std::string &dir);

// [any] PATH에서 git 절대 경로(Glib::find_program_in_path). 없으면 nullopt
std::optional<std::string> find_git();

enum class Change { UNMODIFIED, MODIFIED, TYPE_CHANGED, ADDED, DELETED, RENAMED, COPIED, UPDATED_UNMERGED }; // XY 글자 . M T A D R C U

struct StatusEntry {
    std::string path;      // 저장소 루트 기준 상대 원본 바이트 경로
    std::string orig_path; // 이름 변경·복사(타입 2)의 원래 경로, 그 외 빈 문자열
    Change index = Change::UNMODIFIED;    // X
    Change worktree = Change::UNMODIFIED; // Y
    bool untracked = false; // '?'
    bool ignored = false;   // '!' (기본 실행은 요청하지 않으므로 나오지 않음)
    bool unmerged = false;  // 'u'
};
struct Branch {                       // DEV-006
    std::string head;                 // branch.head, detached면 빈 문자열
    std::string oid;                  // branch.oid, "(initial)"이면 빈 문자열
    std::string upstream;             // branch.upstream, 없으면 빈 문자열
    std::optional<std::int32_t> ahead;  // branch.ab, upstream 없으면 nullopt
    std::optional<std::int32_t> behind;
    bool detached = false;
};
struct Status { Branch branch; std::vector<StatusEntry> entries; }; // entries는 출력 순서

struct Commit {
    std::string hash;        // 40자(SHA-1) 또는 64자(SHA-256) 소문자 hex
    std::string author;      // %an, UTF-8 보장 없음
    std::int64_t time_s = 0; // %at
    std::string subject;     // %s
};

// [any] 순수 파서 (고정 출력 골든 테스트용). 형식 오류 → FAILED(메시지에 바이트 오프셋)
core::Result<Status> parse_status_v2(std::string_view z_output);
core::Result<std::vector<Commit>> parse_log(std::string_view output);

using StatusSlot = sigc::slot<void(core::Result<Status>)>;
using LogSlot = sigc::slot<void(core::Result<std::vector<Commit>>)>;

// [main] DEV-005/006. repo_root는 find_git_root 결과(절대 경로). 실행 인자는 아래 표. 결과 슬롯은 메인에서 정확히 한 번.
// git 없음 → NOT_SUPPORTED, 종료 코드 ≠ 0 → FAILED(표준 오류 첫 줄, 최대 200바이트), 10초 초과 → FAILED "timeout"(SIGKILL),
// 표준 출력 16MiB 초과 → TOO_LARGE(SIGKILL), 취소 → CANCELLED(SIGKILL)
void status_async(const std::string &repo_root, const Glib::RefPtr<Gio::Cancellable> &cancellable, StatusSlot done);

struct LogQuery {
    std::string repo_root;
    std::optional<std::string> path; // DEV-008 파일 로그: 저장소 안 절대 경로
    std::uint32_t max_count = 200;   // 1~10000, 범위 밖이면 FAILED
};
// [main] DEV-008. 오류 규칙은 status_async와 같다
void log_async(LogQuery query, const Glib::RefPtr<Gio::Cancellable> &cancellable, LogSlot done);

enum class ProjectKind { CMAKE, MAKE, MESON, NODE, PYTHON, RUST, GO, JAVA_MAVEN, JAVA_GRADLE };
// [any] DEV-013. dir 바로 아래 표지 파일(아래 표)만 fstatat로 본다. 결과는 열거 순서, 중복 없음. 읽기 거부 → PERMISSION_DENIED
core::Result<std::vector<ProjectKind>> detect_project(const std::string &dir);

struct Editor {
    std::string id;           // 아래 표의 id
    std::string display_name; // 화면 이름 (UTF-8)
    std::string program;      // PATH에서 찾은 절대 경로
};
// [any] DEV-012. 아래 표의 편집기 중 PATH에 있는 것, 표 순서
std::vector<Editor> find_editors();
// [main] DEV-012. argv = {program, path}로 실행하고 기다리지 않는다(stdin 닫음, stdout·stderr 버림).
// id가 find_editors 결과에 없음 → NOT_FOUND. path는 validate_absolute(그래서 '-'로 시작하지 않는다). 실행 실패 → error_from_glib
core::Result<void> open_in_editor(const std::string &editor_id, const std::string &path);

} // namespace filescope::dev
```

git 실행 (GTask 작업 스레드에서 `posix_spawnp`, 셸 없음, 표준 출력·오류 파이프를 poll로 합계 16 MiB까지 읽고 넘으면 SIGKILL, 같은 스레드에서 `waitpid`. GLib 자식 감시는 TSan 경합 때문에 쓰지 않는다, 2026-12-01):

| 호출 | argv (`<git>`은 find_git 결과) |
|---|---|
| status_async | `<git> -C <repo_root> --no-optional-locks -c core.fsmonitor=false -c core.quotepath=false -c color.ui=false status --porcelain=v2 -z --branch --untracked-files=normal` |
| log_async | `<git> -C <repo_root> --no-optional-locks -c core.fsmonitor=false -c log.showSignature=false -c color.ui=false log --no-color --max-count=<n> --format=%H%x1f%an%x1f%at%x1f%s%x1e` + path가 있으면 `-- <path>` |

- 환경: 부모 환경을 물려받되 `LC_ALL=C`, `GIT_TERMINAL_PROMPT=0`, `GIT_OPTIONAL_LOCKS=0`을 넣고 `GIT_DIR`, `GIT_WORK_TREE`, `GIT_INDEX_FILE`, `GIT_CEILING_DIRECTORIES`는 지운다(물려받은 값이 다른 저장소를 가리키지 않게). 표준 입력은 닫는다.
- 출력 파싱은 메인 스레드 밖(GIO 작업 스레드)에서 하고 결과만 메인으로 넘긴다. 16MiB 한도는 읽는 동안 센다.
- status v2 레코드(NUL 끝): `# branch.oid|head|upstream|ab` 머리(그 밖의 `#` 머리는 무시), `1 XY sub mH mI mW hH hI path`, `2 XY sub mH mI mW hH hI Xscore path` 뒤 NUL과 `origPath`, `u XY sub m1 m2 m3 mW h1 h2 h3 path`, `? path`, `! path`. path는 고정 필드 뒤 나머지 전부다(공백 포함). 그 밖의 첫 글자는 형식 오류.
- log 레코드는 0x1E로 나누고 각 레코드 앞의 `\n`을 뗀다. 필드는 0x1F로 나누며 앞 세 필드 뒤 나머지가 subject다. 필드가 4개 미만이거나 %at가 정수가 아니면 형식 오류. 빈 출력(커밋 없음)은 빈 목록이다.

프로젝트 표지 (DEV-013):

| ProjectKind | 파일 |
|---|---|
| CMAKE | `CMakeLists.txt` |
| MAKE | `Makefile`, `makefile`, `GNUmakefile` |
| MESON | `meson.build` |
| NODE | `package.json` |
| PYTHON | `pyproject.toml`, `setup.py`, `requirements.txt` |
| RUST | `Cargo.toml` |
| GO | `go.mod` |
| JAVA_MAVEN | `pom.xml` |
| JAVA_GRADLE | `build.gradle`, `build.gradle.kts`, `settings.gradle` |

편집기 (DEV-012): `code`(Visual Studio Code), `codium`(VSCodium), `subl`(Sublime Text), `idea`(IntelliJ IDEA), `gnome-builder`(GNOME Builder). id는 실행 파일 이름과 같다. 목록 변경은 이 문서와 Coordinator 승인을 거친다.

`src/dev/dev_testing.hpp`(tests 전용): find_git_root의 디렉터리별 `st_dev` 덮어쓰기(마운트 경계 흉내)와 실행 한도(10초, 16MiB) 줄이기를 둔다. 이름과 형태는 구현 작업이 정한다.

### 인터페이스 §15 automation (`src/automation/automation.hpp`, R4)

AUTO-004(확장자 조건), AUTO-008(이동). 사용자가 누를 때만 도는 정리 규칙 한 번 실행이다(ADR-0011 결정 6). 트리거·규칙 저장·스크립트는 없다. 의존은 core, job, fs, glibmm. SRS 자동화 공통 계약: 기본 비활성(규칙 저장·자동 실행 없음), dry-run(`plan`이 파일을 바꾸지 않음), 반복 제한(한 번 5000개), 작업별 승인(ui가 계획을 보인 뒤 사용자가 누를 때만 `apply`), 자동 영구 삭제 금지(이동만).

```cpp
namespace filescope::automation {

struct Rule {
    Glib::ustring name;                     // 화면 이름("이미지"). 비어도 된다
    std::vector<std::string> extensions;    // AUTO-004. 점 없이, ASCII 소문자로 비교("png", "jpg"). disk 확장자 규칙과 같은 판정
    std::string target_dir;                 // AUTO-008. 절대 경로
};

struct Candidate {                          // nav 목록 항목 또는 search::Hit에서 만든다
    std::string path;                       // 절대 경로
    core::Entry entry;                      // lstat 기준
};

struct PlannedMove {
    std::string source;
    std::string target_dir;
    std::size_t rule_index = 0;             // 처음 맞은 규칙
};

struct Plan {
    std::vector<PlannedMove> moves;         // 입력 순서
    std::vector<std::string> create_dirs;   // 아직 없는 target_dir(apply가 만든다), 중복 없음
    std::size_t skipped_not_regular = 0;    // 디렉터리·링크·특수 파일
    std::size_t skipped_hidden = 0;         // include_hidden=false일 때 '.' 시작
    std::size_t skipped_in_target = 0;      // 이미 그 규칙의 target_dir 바로 안에 있음
    std::size_t unmatched = 0;              // 어느 규칙에도 맞지 않음
    bool truncated = false;                 // max_moves에서 멈춤
};

struct PlanOptions {
    bool include_hidden = false;
    std::size_t max_moves = 5000;           // 1~5000 (반복 제한)
};

// [any] 기본 템플릿: 이미지(png jpg jpeg gif webp bmp svg) → <dir>/Images, 문서(pdf doc docx odt txt md hwp hwpx xlsx pptx)
// → <dir>/Documents, 압축(zip tar gz xz bz2 7z rar) → <dir>/Archives, 오디오·동영상(mp3 wav flac ogg mp4 mkv webm mov) → <dir>/Media
std::vector<Rule> default_rules(const std::string &dir);
// [any] 검증(규칙 0개, 확장자 0개인 규칙, 형식이 틀린 확장자(빈 문자열·'.'·'/' 포함·16바이트 초과), target_dir가 절대 경로가 아님,
// max_moves 범위) 실패는 FAILED. 그 외에는 순수 함수다. 단 target_dir가 있는지는 lstat 한 번씩으로 본다(create_dirs 계산)
core::Result<Plan> plan(const std::vector<Candidate> &candidates, const std::vector<Rule> &rules, const PlanOptions &options = {});
// [main] create_dirs는 target_dir의 부모가 있을 때만 fs::create_dir로 만들고(부모가 없으면 그 규칙의 이동은 NOT_FOUND로 뺀다),
// target_dir마다 fs::move(queue, 그 대상의 sources, target_dir, policy, NONE)를 제출한다. OVERWRITE → 제출 전 FAILED
// (이 화면에서 덮어쓰기를 받지 않는다). 제출한 작업 id 목록. 하나라도 제출에 실패하면 그 앞에 제출한 작업은 그대로 두고 Error
core::Result<std::vector<job::JobId>> apply(job::JobQueue &queue, const Plan &plan, fs::ConflictPolicy policy);

} // namespace filescope::automation
```
- 이동은 `fs::move`가 하므로 작업 전 대상 재검증, 같은 장치 rename·EXDEV 폴백, 취소, 항목 결과, 보호 경로 거부가 R1 FS 공통 계약 그대로다. automation은 직접 rename·unlink하지 않는다.
- 규칙 순서가 우선이다(첫 번째로 맞은 규칙). 같은 실행에서 이동한 파일이 다른 규칙에 다시 걸리지 않는다(계획은 한 번 만든다).

### 인터페이스 §16 arc (`src/arc/arc.hpp`, R4-B 선택)

PRE-014(압축 탐색), docx·odt 문단 추출(HIS-008 확장, 버전 비교용), ARC-016(안전한 추출의 경로 검사 부분). libarchive가 있을 때만 빌드한다(`filescope_opt_libarchive`). 읽기만 하고 디스크에 쓰지 않는다(ADR-0011 결정 8). 의존은 core, glibmm(GMarkup), libarchive.

```cpp
namespace filescope::arc {

struct Limits {                                         // 측정 전 가정 (미결 E-19)
    std::uint64_t max_archive_bytes = 2ull * 1024 * 1024 * 1024; // 더 큰 파일은 TOO_LARGE
    std::uint32_t max_entries = 10000;                  // 목록 상한(truncated)
    std::uint64_t max_entry_bytes = 4u * 1024u * 1024u; // read_entry 결과 상한(넘으면 TOO_LARGE, 그만큼만 풀고 멈춤)
    std::uint64_t max_document_xml_bytes = 16u * 1024u * 1024u; // docx·odt 본문 XML 상한
};

struct Entry {
    std::string name;                   // 아카이브 안 경로 원본 바이트
    core::FileType type = core::FileType::OTHER; // REGULAR, DIRECTORY, SYMLINK(하드 링크 포함 링크류), OTHER(장치·FIFO)
    std::uint64_t size = 0;             // 헤더가 말하는 풀린 크기(믿지 않는다: 읽을 때 max_entry_bytes로 다시 막음)
    std::optional<std::int64_t> mtime_ns;
    bool encrypted = false;
    bool unsafe = false;                // ARC-016: 이름 검사 실패, 링크, 장치·FIFO
    std::string unsafe_reason;          // "절대 경로", "상위 경로(..)", "링크", "특수 파일" 등
};

struct Listing {
    std::string format;                 // archive_format_name (예: "ZIP 2.0 (deflation)")
    std::vector<Entry> entries;         // 아카이브 순서
    bool truncated = false;
};

// [any] ARC-016 이름 검사(순수). 빈 이름, '/'로 시작, NUL 포함, '..' 요소, 모든 요소가 '.'뿐인 이름 → false와 이유. Windows 구분자 '\\'도
// 구분자로 보고 같은 검사를 한다. 끝의 '/'(디렉터리 표시)는 허용한다
bool is_safe_entry_name(std::string_view name, std::string *reason = nullptr);
// [any] PRE-014. GIO 작업 스레드에서 부른다. path는 validate_absolute, 정규 파일. 형식을 모름 → NOT_SUPPORTED.
// 깨진 아카이브 → 읽은 데까지 목록과 함께 성공하지 않고 FAILED(메시지에 libarchive 오류 첫 줄). 취소는 항목마다 확인
core::Result<Listing> list(const std::string &path, const Limits &limits = {},
                           const Glib::RefPtr<Gio::Cancellable> &cancellable = {});
// [any] 이름이 정확히 같은 첫 항목의 내용. 없음 → NOT_FOUND, unsafe·디렉터리 → NOT_SUPPORTED, 암호화 → NOT_SUPPORTED("encrypted"),
// max_entry_bytes 초과 → TOO_LARGE. 디스크에 쓰지 않는다
core::Result<std::string> read_entry(const std::string &path, const std::string &name, const Limits &limits = {},
                                     const Glib::RefPtr<Gio::Cancellable> &cancellable = {});
// [any] docx(word/document.xml의 w:p 문단, w:t 글자, w:tab → '\t', w:br → '\n')·odt(content.xml의 text:p·text:h 문단, text:s → 공백(c 속성 수),
// text:tab → '\t', text:line-break → '\n')를 메모리 바이트에서 읽어 문단 목록(UTF-8)을 돌려준다. 형식 판별은 zip 안 파일 이름으로 한다.
// 둘 다 아니면 NOT_SUPPORTED, XML 오류 → FAILED, 본문 XML이 max_document_xml_bytes 초과 → TOO_LARGE
core::Result<std::vector<std::string>> document_paragraphs(std::string_view bytes, const Limits &limits = {});

} // namespace filescope::arc
```
- libarchive 사용: `archive_read_support_filter_all`, `archive_read_support_format_all`(raw 형식은 켜지 않음: 압축되지 않은 일반 파일을 아카이브로 오인하지 않게). 압축 폭탄은 풀린 바이트를 직접 세어 막는다(헤더 크기를 믿지 않음). 중첩 아카이브는 열지 않는다(항목 바이트를 넘길 뿐).
- XML은 `GMarkupParseContext`로 읽는다. GMarkup은 DTD·외부 엔티티를 처리하지 않는다(XXE 없음). 문단 수는 5만, 문단 하나는 64KiB에서 자른다.
- 디스크로 풀기(ARC-012 선택 추출 등)는 R4에 없다. 나중에 넣으면 모든 대상 경로가 `is_safe_entry_name`과 대상 디렉터리 안 확인(`openat` + `O_NOFOLLOW`, 링크 항목 생성 금지)을 거쳐야 한다(SRS 압축 공통 계약).

## 이벤트 (R1)

정규화·병합 정책은 ADR-0003. 수치(시간창, 큐 크기)는 측정 전 가정이며 G8 결과로 조정한다(미결 E-1).

### 이벤트 §1 Event (`src/core/event.hpp`)

```cpp
namespace filescope::core {

enum class EventKind {
    CREATE,      // MON-001  IN_CREATE
    DELETE,      // MON-002  IN_DELETE
    MODIFY,      // MON-003  IN_MODIFY
    CLOSE_WRITE, // MON-006  IN_CLOSE_WRITE
    ATTRIB,      // MON-011  IN_ATTRIB
    MOVED_OUT,   // MON-008  짝 없는 IN_MOVED_FROM: 감시 범위 밖으로 나감
    MOVED_IN,    // MON-009  짝 없는 IN_MOVED_TO: 감시 범위 밖에서 들어옴
    RENAME,      // MON-010/028  짝 맞춘 이동, 부모 디렉터리 같음
    MOVE,        // MON-028  짝 맞춘 이동, 부모 디렉터리 다름
    DELETE_SELF, // MON-012  감시 루트 자체 삭제
    MOVE_SELF,   // MON-013  감시 루트 자체 이동
    UNMOUNT,     // MON-014
    OVERFLOW,    // MON-015/029  유실 구간 시작
    RESYNC_DONE, // MON-029  유실 구간 재탐색 완료
};

enum class OriginHint { UNKNOWN }; // MON-032(P2)에서 확장. PID 아님

struct EventStat { // 정규화 시점 lstat 결과 (watcher 스레드)
    std::uint64_t size = 0;
    std::int64_t mtime_ns = 0;
    std::uint32_t mode = 0;
};

struct Event {
    std::uint64_t seq = 0;              // Watcher 안에서 단조 증가, 1부터. 병합되면 첫 이벤트 값
    std::int64_t observed_at_us = 0;    // g_get_real_time(), 첫 원시 이벤트 수신 시각
    std::int64_t monotonic_ns = 0;      // CLOCK_MONOTONIC, 첫 원시 이벤트 수신 시각 (지연 측정용)
    std::int64_t last_monotonic_ns = 0; // 병합된 마지막 원시 이벤트 수신 시각. 병합 없으면 monotonic_ns
    std::uint32_t raw_mask = 0;         // 병합된 원시 mask의 OR. 합성 이벤트는 0
    EventKind kind = EventKind::CREATE;
    bool synthetic = false;             // 커널 이벤트가 아니라 동적 감시 등록 직후 스캔으로 만든 것 (C판 FS_EVENT_FLAG_SYNTHETIC)
    WatchId watch_id = 0;               // 감시 루트 ID. OVERFLOW/RESYNC_DONE은 0(전체) 또는 해당 루트
    std::string path;                   // 절대 원본 바이트 경로. OVERFLOW/RESYNC_DONE은 루트 경로 또는 빈 문자열(없음)
    std::string old_path;               // RENAME/MOVE만. 그 외 빈 문자열
    std::uint32_t cookie = 0;           // 짝 맞춘 이동과 MOVED_OUT/IN의 커널 cookie, 그 외 0
    bool is_dir = false;                // IN_ISDIR
    OriginHint origin_hint = OriginHint::UNKNOWN;
    std::uint64_t gap_id = 0;           // OVERFLOW/RESYNC_DONE의 유실 구간 ID(1부터), 그 외 0
    std::uint32_t merged_count = 1;     // 병합된 원시 이벤트 수, 최소 1
    std::optional<EventStat> stat;      // lstat 실패하거나 DELETE/MOVED_OUT이면 nullopt (C판 stat_valid=FALSE)
    // 크기 색인(§8) 기준 값. 계산할 수 없으면 nullopt (C판 *_known=FALSE)
    std::optional<std::int64_t> size_delta;  // 이 이벤트로 바뀐 루트 총용량(바이트, 직전 색인 값 대비). 병합되면 합계
    std::optional<std::uint64_t> root_total; // 이 이벤트 적용 직후 watch_id 루트의 총용량. 병합되면 마지막 값
};

using EventPtr = std::shared_ptr<const Event>;

} // namespace filescope::core
```

- 소유권: 이벤트는 만든 뒤 바뀌지 않는다. `core::make_event()`가 `std::shared_ptr<const Event>`로 감싸고, 참조 수는 `shared_ptr`의 원자 카운터가 관리한다(C판 ref/unref 대체). 신호가 넘긴 vector는 호출 동안만 유효하고, 이벤트를 보관하려면 `EventPtr`를 복사한다. 여러 스레드가 같은 Event를 읽는 것은 안전하다(const).
- mon은 병합할 때 이미 공유된 Event를 고치지 않는다. 배치를 확정하기 전까지는 `Event` 값(공유 전)으로 병합하고, 배치를 보낼 때 `make_event`로 감싼다.
- stat 값은 이벤트보다 늦게 잰 값일 수 있다. ui는 크기 변동 표시에만 쓰고 정확한 상태가 필요하면 다시 읽는다.
- `seq`는 빠짐이 있을 수 있다(병합·유실). 유실 여부는 gap 이벤트로만 판단한다.
- stat 값은 이벤트보다 늦게 잰 값일 수 있다. ui는 크기 변동 표시에만 쓰고 정확한 상태가 필요하면 다시 읽는다.
- `seq`는 빠짐이 있을 수 있다(병합·유실). 유실 여부는 gap 이벤트로만 판단한다.

### 이벤트 §2 원시 mask와 kind 대응

등록 mask: `IN_CREATE | IN_DELETE | IN_MODIFY | IN_CLOSE_WRITE | IN_ATTRIB | IN_MOVED_FROM | IN_MOVED_TO | IN_DELETE_SELF | IN_MOVE_SELF | IN_DONT_FOLLOW | IN_ONLYDIR | IN_EXCL_UNLINK`. 읽기 계열(IN_ACCESS, IN_OPEN, IN_CLOSE_NOWRITE, MON-004/005/007)은 P1이며 R1은 등록하지 않는다. IN_UNMOUNT, IN_Q_OVERFLOW, IN_IGNORED는 커널이 항상 보낸다.

| 원시 | 조건 | 결과 |
|---|---|---|
| IN_CREATE | - | CREATE. IN_ISDIR이고 루트가 RECURSIVE면 §5 동적 감시 |
| IN_DELETE | - | DELETE |
| IN_MODIFY | - | MODIFY (§4 병합) |
| IN_CLOSE_WRITE | - | CLOSE_WRITE |
| IN_ATTRIB | 하위 항목 | ATTRIB (§4 병합) |
| IN_ATTRIB | 감시 디렉터리 자신(name 없음) | 부모 watch가 같은 변경을 보내므로 버림. 루트 자신이면 ATTRIB(path=루트) |
| IN_MOVED_FROM | - | §3 이동 짝 맞추기 대기 |
| IN_MOVED_TO | 대기 중 같은 cookie 있음 | RENAME 또는 MOVE |
| IN_MOVED_TO | 짝 없음 | MOVED_IN (디렉터리면 §5 등록) |
| IN_DELETE_SELF | 루트 | DELETE_SELF, 루트 STOPPED(ROOT_DELETED) |
| IN_DELETE_SELF | 하위 | 이벤트 없음(부모가 DELETE 보냄), registry 정리 |
| IN_MOVE_SELF | 루트 | MOVE_SELF, 루트 STOPPED(ROOT_MOVED). 새 경로는 알 수 없으므로 따라가지 않는다 |
| IN_MOVE_SELF | 하위 | 이벤트 없음(부모의 MOVED_FROM/TO로 처리) |
| IN_UNMOUNT | 루트 | UNMOUNT, 루트 STOPPED(UNMOUNTED) |
| IN_UNMOUNT | 하위 | UNMOUNT(path=그 디렉터리), 해당 하위 트리 registry 정리 |
| IN_IGNORED | 우리가 rm_watch했거나 앞선 DELETE_SELF/UNMOUNT 있음 | 이벤트 없음, wd 정리 |
| IN_IGNORED | 그 외, 루트 | 루트 ERROR(LOST) |
| IN_IGNORED | 그 외, 하위 | wd 정리 후 그 하위 디렉터리를 다시 등록 시도. 실패하면 루트 DEGRADED(LOST) |
| IN_Q_OVERFLOW | wd=-1 | §6 유실 처리 |
| 모르는 wd | - | 버림(제거된 watch의 늦은 이벤트), 디버그 로그만 |

### 이벤트 §3 MOVE cookie 매칭 (MON-008/009/010/028)

- IN_MOVED_FROM은 (cookie, 원래 경로, is_dir, 수신 monotonic)으로 대기 표에 넣는다.
- 같은 cookie의 IN_MOVED_TO가 오면 대기 항목을 빼서 짝 이벤트 하나를 만든다. `dirname(old_path) == dirname(path)`면 RENAME, 아니면 MOVE. 짝 이벤트의 seq·시각은 MOVED_FROM 기준이다.
- 시간창: 수신 후 50ms(`FS_MON_MOVE_WINDOW_MS`, 테스트에서 변경 가능) 안에 짝이 오지 않으면 MOVED_OUT으로 확정한다. 커널은 같은 rename의 두 이벤트를 보통 같은 read 버퍼에 연속으로 넣으므로 시간창은 버퍼 경계에 걸린 경우를 위한 여유다.
- 대기 중인 MOVED_FROM 뒤에 같은 cookie가 아닌 이벤트가 와도 순서를 지키기 위해 그 뒤 이벤트는 전달 배치에 그대로 들어간다. 짝 이벤트는 MOVED_FROM이 있던 위치에 놓인다.
- 디렉터리 이동 후 registry 처리:
  - RENAME/MOVE(범위 안): 해당 하위 트리의 wd 경로 접두사를 새 경로로 바꾼다. 새 부모가 RECURSIVE 루트 밖(다른 루트 포함)이면 MOVED_OUT과 MOVED_IN 처리와 같게 본다.
  - MOVED_OUT: 하위 트리의 watch를 모두 `inotify_rm_watch`하고 registry에서 뺀다.
  - MOVED_IN: §5 등록과 스캔.
- 감시 정지·overflow가 나면 대기 표를 비운다. 대기 항목은 MOVED_OUT으로 내보내지 않는다(재탐색이 상태를 맞춘다).

### 이벤트 §4 병합 (MON-027)

- 단위는 전달 배치(§7) 하나다. 배치를 넘어서 병합하지 않는다.
- 같은 배치 안에서 같은 (kind, path)인 MODIFY끼리, ATTRIB끼리만 병합한다. 먼저 온 이벤트 자리에 남기고 `merged_count`, `last_monotonic_ns`, `raw_mask`(OR), stat 값(마지막 값), `size_delta`(합계, 하나라도 미상이면 미상), `root_total`(마지막 값)을 갱신한다. 병합은 같은 루트의 다른 이벤트를 건너뛰어 뒤 위치로 옮기지 않으므로, 배치 순서대로 root_total을 따라가면 루트 총용량의 실제 경로와 같다(병합된 중간 값만 사라진다).
- 그 사이에 같은 path의 다른 kind(DELETE, MOVE, RENAME, CREATE, CLOSE_WRITE) 이벤트가 끼면 병합하지 않는다. 즉 순서가 바뀌는 병합은 없다.
- CREATE, DELETE, CLOSE_WRITE, 이동 계열, SELF 계열, OVERFLOW, RESYNC_DONE은 병합하지 않는다.

### 이벤트 §5 재귀·동적 감시 (MON-018/019)

- RECURSIVE 루트 등록: 루트에서 깊이 우선으로 디렉터리를 `openat(O_DIRECTORY|O_NOFOLLOW)`로 걷고 각 디렉터리에 watch를 건다. 심볼릭 링크는 따라가지 않는다. 루트와 `st_dev`가 다른 디렉터리(마운트 경계)는 등록하지 않는다(ADR-0003). 등록은 watcher 스레드가 한다.
- 비재귀 루트는 루트 디렉터리 하나만 감시한다.
- 동적 등록: RECURSIVE 루트 안에서 디렉터리 CREATE를 받으면 그 디렉터리와 하위를 등록한 뒤 바로 내용을 스캔해, 등록 전에 생긴 항목마다 CREATE(`FS_EVENT_FLAG_SYNTHETIC`, size_delta는 그 항목 크기)를 만든다. 이후 같은 항목의 커널 CREATE가 중복으로 오면 그대로 전달한다(소비자는 CREATE를 멱등 처리한다). 중복 CREATE의 size_delta는 색인에 이미 있는 크기 대비라 0이 되어 총용량이 두 번 늘지 않는다.
- 디렉터리 MOVED_IN은 하위를 등록하고 색인에 넣지만 하위 항목별 합성 이벤트는 만들지 않는다. MOVED_IN 이벤트 하나의 size_delta가 하위 전체 크기 합이다.
- watch 수 한도: `inotify_add_watch`가 ENOSPC면 그 디렉터리 아래는 등록을 멈추고 루트를 DEGRADED(WATCH_LIMIT)로 알린다(상태 신호의 Error `WATCH_LIMIT`, message에 미등록 디렉터리 수). 다른 디렉터리 감시는 계속한다. EACCES 디렉터리는 건너뛰고 수만 기록한다(DEGRADED로 바꾸지 않음, 미결 E-3).
- `inotify_add_watch`가 이미 등록된 wd를 돌려주면(같은 inode, 예: bind mount) 새 경로를 등록하지 않는다.
- 겹치는 루트(같거나 조상·자손)는 add_root가 거부한다(미결 U-3).

### 이벤트 §6 유실·overflow (MON-015/029)

유실 원인은 둘이다: 커널 IN_Q_OVERFLOW, 전달 큐 포화(§7). 처리는 같다.
1. 새 gap_id를 만든다. 대기 중인 MOVE 표를 비운다.
2. OVERFLOW 이벤트(watch_id=0, path 없음, gap_id)를 내보낸다. 큐 포화로 이미 배치를 못 넣는 상태라면 이벤트를 버리는 대신 "유실 표시"만 세워 두고, 큐에 자리가 나면 가장 먼저 OVERFLOW를 넣는다. 유실을 조용히 넘기지 않는다.
3. 모든 ACTIVE 루트를 DEGRADED(OVERFLOW) → RESYNCING으로 알리고, 각 루트를 처음 등록처럼 다시 걷는다: 사라진 디렉터리의 watch 제거, 새 디렉터리 watch 추가. 재탐색 중 생긴 커널 이벤트는 그대로 전달한다.
4. 끝나면 RESYNC_DONE(gap_id 같음)을 내보내고 루트를 ACTIVE로 돌린다. 재탐색이 실패한 루트는 ERROR(IO).
5. mon은 파일 목록 스냅샷을 갖지 않는다. 소비자(ui)는 RESYNC_DONE을 받으면 열려 있는 감시 범위 디렉터리를 다시 읽어 모델과 맞춘다(NFR-013). 잃어버린 개별 이벤트는 복원 불가로 표시한다(R2 이력은 gap 구간을 기록).
6. 재탐색 중 다시 overflow가 나면 진행 중 재탐색을 멈추고 새 gap_id로 1부터 다시 한다.

### 이벤트 §7 전달 (MON-017)

- watcher 스레드는 정규화한 이벤트를 현재 배치에 모으고, 배치에 첫 이벤트가 들어온 뒤 16ms가 지나거나 256개가 차면 메인 컨텍스트로 보낸다(`Glib::Dispatcher`, 스레드 §2).
- 메인 스레드에 아직 전달되지 않은 이벤트 총수의 상한은 8192개다. 상한을 넘으면 그 배치를 버리고 §6 유실 처리를 한다.
- 메인 스레드는 배치 하나를 `signal_events` 한 번으로 넘긴다. 상태 변화는 그 배치보다 먼저 일어난 것이면 먼저 `signal_state`로 넘긴다(같은 큐로 순서 보장).
- 목표: 원시 이벤트 수신부터 signal_events 호출까지 P95 ≤ 50ms(NFR-002의 100ms 중 ui 몫 50ms를 남긴다). 측정 전 목표다.

### 이벤트 §8 크기 색인과 size_delta (변경량 1분봉, 목록 변동 열)

결정과 대안 비교는 ADR-0006. 메모리 예산은 DESIGN 메모리 §4.

- 색인: watcher 스레드가 감시 디렉터리 노드마다 `이름 → 크기` 표를 둔다(경로 전체를 키로 쓰지 않는다). 크기는 `lstat`의 `st_size`(논리 크기)이고 정규 파일만 더한다. 디렉터리·심볼릭 링크·특수 파일은 0이다. 루트 총용량은 색인 합계를 따로 들고 있어 조회가 O(1)이다.
- 범위: RECURSIVE 루트는 감시 중인 디렉터리 전체, 비재귀 루트는 루트 바로 아래 정규 파일만. 감시하지 못한 디렉터리(권한 없음, WATCH_LIMIT, 마운트 경계)는 빠지고 그 루트는 `total_partial=true`(WatchInfo)다.
- 구축: 루트 등록·재탐색 때 재귀 등록과 같은 순회에서 `fstatat(dirfd, name, AT_SYMLINK_NOFOLLOW)`로 채운다. 등록이 끝나 ACTIVE가 되기 전(REGISTERING)에는 루트 총용량이 미상이고 그 사이 이벤트의 size_delta·root_total도 미상이다.
- 하드 링크는 경로마다 따로 더한다(중복 집계, 미결 E-7). 희소 파일은 논리 크기.

| kind | size_delta 계산 | 색인 갱신 |
|---|---|---|
| CREATE (파일) | 새 lstat 크기 − 색인 크기(없으면 0) | 추가·갱신 |
| CREATE (디렉터리) | 0 (하위 항목은 합성 CREATE가 각자 운반) | 노드 추가 |
| MODIFY, CLOSE_WRITE, ATTRIB | 새 lstat 크기 − 색인 크기 | 갱신 |
| DELETE | −색인 크기 | 삭제 |
| MOVED_OUT | −하위 전체 합(파일이면 그 크기) | 하위 노드 삭제 |
| MOVED_IN | +하위 전체 합(스캔 결과) | 하위 노드 추가 |
| RENAME, MOVE (같은 루트 안) | 0 | 노드·이름만 옮김 |
| DELETE_SELF, MOVE_SELF, UNMOUNT(루트) | 미상 | 루트 색인 폐기 |
| UNMOUNT(하위) | −하위 합 | 하위 삭제 |
| OVERFLOW | 미상 | 재탐색에서 재구축 |
| RESYNC_DONE | 재구축 후 총용량 − 유실 직전 총용량 | 재구축 결과로 교체 |

- 미상이 되는 경우: lstat 실패(사이에 삭제됨 등)면서 색인에도 없음, 루트가 REGISTERING, 루트 색인 폐기 뒤. 미상인 이벤트도 색인은 할 수 있는 만큼 갱신한다(lstat 실패한 MODIFY는 색인 값을 유지).
- 순서 보장: size_delta와 root_total은 watcher 스레드가 이벤트를 정규화하는 순서대로 계산한다. 같은 루트 이벤트를 수신 순으로 따라가면 `root_total[n] = root_total[n-1] + size_delta[n]`이 성립한다(둘 다 known일 때). 테스트 불변식으로 쓴다.
- 소비자: ui 파일 목록 변동 열(직전 이벤트 대비 증감, PROGRESS 미결 사항 U-4)과 dash 1분봉(ARCHITECTURE §7)은 이 두 값만 쓰고 파일을 다시 stat하지 않는다.

### 이벤트 §9 자체 이벤트

R1은 앱이 직접 한 파일 작업의 이벤트도 외부 이벤트와 똑같이 전달한다(origin_hint=UNKNOWN). 구분은 MON-032(P2). 내부 읽기로 인한 피드백은 읽기 계열 mask를 등록하지 않으므로 생기지 않는다.

### 이벤트 §10 이력 연결 (R2)

mon과 his는 서로 모른다(ARCHITECTURE §1). ui(MainWindow)가 메인 스레드에서 둘을 잇는다. 규칙은 ADR-0008 그대로다: 모듈 경계는 `core::Result`, 메인 스레드 통지는 sigc++, his 스레드 → 메인은 `Glib::Dispatcher`.

| 시점 (main) | ui가 부르는 것 | his 스레드가 하는 일 |
|---|---|---|
| `Watcher::signal_events` 배치 | `dash.add_events(batch)` 뒤 `history->record_events(batch)` | 배치를 한 트랜잭션으로 events에 쓰고 아래 표대로 캡처 예약·삭제 표시·gap 기록 |
| `Watcher::signal_state`가 ACTIVE·DEGRADED (REGISTERING·RESYNCING·PAUSED에서 온 경우) | `history->scan_root(info.path, info.mode == RECURSIVE)` | 기준 스냅샷 순회(DB 스키마 "기준 스냅샷") |
| 사용자가 일시 정지·재개 | `watcher->pause()` 또는 `resume()`와 `history->note_pause(paused)` | gaps(PAUSE) 열기·닫기 |
| 패널·복원 요청 | `load_history_async` 등 | 조회·복원 후 결과를 Dispatcher로 메인에 전달 |

his 스레드의 이벤트별 처리 (경로가 제외 경로면 캡처하지 않는다, 이벤트 행 기록은 data_dir 아래만 뺀다):

| kind | 처리 |
|---|---|
| CLOSE_WRITE (파일) | 캡처 예약 |
| RENAME, MOVE, MOVED_IN (파일) | path 캡처 예약(편집기의 임시 파일 → 원래 이름 저장 방식). old_path의 버전은 old_path에 남는다. old_path는 삭제 표시. (R3) RENAME·MOVE는 old_path가 제외 경로가 아니면 renames 행을 넣고 old_path의 files.moved_to에 path를 적는다(HIS-015, DB §9) |
| CREATE (파일, synthetic) | 캡처 예약(등록 전에 이미 쓰인 파일). 커널 CREATE는 이어서 오는 CLOSE_WRITE를 기다린다 |
| DELETE, MOVED_OUT (파일) | 그 경로에 버전이 있으면 files.deleted_at_us 기록, 대기 캡처 취소 |
| DELETE, MOVED_OUT, RENAME·MOVE의 old_path (디렉터리) | 그 경로 아래 모든 파일에 삭제 표시. (R3) RENAME·MOVE는 is_dir=1인 renames 행 하나를 넣고 아래 파일마다 moved_to를 새 경로로 적는다 |
| 같은 경로 CREATE·CLOSE_WRITE (삭제 표시 있음) | 삭제 표시 해제 (R3: moved_to도 지움) |
| OVERFLOW | gaps(OVERFLOW) 열기. RESYNC_DONE에서 닫기 |
| MODIFY, ATTRIB, SELF 계열 | 이벤트 행만 기록 |

- 캡처 예약은 경로별 `capture_delay_ms`(300ms) 동안 같은 경로 이벤트를 합친 뒤 한 번 실행한다. 실행 시 lstat해 정규 파일이 아니거나 `max_file_bytes` 초과거나 읽기 거부(EACCES)면 버전을 만들지 않는다(오류 아님, 디버그 로그). 최신 버전과 sha256이 같으면 새 버전을 만들지 않는다.
- 복원·복구가 만든 파일 변경도 mon 이벤트로 돌아와 AUTO 버전이 된다(내용이 바뀐 경우만). 이 덕분에 "되돌린 결과"도 이력에 남는다. 임시 파일 `.filescope-*`는 제외 경로다.
- 앱이 꺼져 있던 동안의 변경은 알 수 없다. 이전 세션이 끝난 뒤 첫 scan_root까지를 gaps(NOT_RUNNING)로 본다.
- (R3) ui 연결 추가: 체크포인트 만들기는 사용자 명령에서만 `create_checkpoint_async`를 부른다. dev 상태 자동 갱신은 같은 `Watcher::signal_events` 배치에서 현재 폴더의 저장소 안 경로가 있을 때 500ms로 묶어 `dev::status_async`를 부른다(his와 무관). disk 분석 결과는 mon 이벤트로 갱신하지 않는다(다시 분석해야 한다).
- (R4) 색인 연결(SRC-015): his와 같은 자리에서 ui가 search::Index를 부른다. mon과 search는 서로 모른다.

| 시점 (main) | ui가 부르는 것 | 색인 스레드가 하는 일 |
|---|---|---|
| `Watcher::signal_events` 배치 | `history->record_events(batch)` 뒤 `index->apply_events(batch)` | 색인 루트 안 경로만 골라 경로별 sync_delay 대기 뒤 다시 색인·삭제(인터페이스 §10 R4 추가). OVERFLOW는 그 루트 STALE |
| `Watcher::signal_state`가 ACTIVE·DEGRADED (REGISTERING·RESYNCING·PAUSED에서 온 경우) | `index->set_watched(info.path, true)` | 그 감시 루트에 덮인 색인 루트 중 STALE·처음 연 것을 (size, mtime_ns) 비교 재탐색 → READY |
| STOPPED·ERROR·PAUSED·감시 해제 | `index->set_watched(info.path, false)` | 덮인 색인 루트를 STALE로 |
| 사용자가 "이 폴더 색인하기" | `index->add_root(path)` | 전체 순회 → READY(감시 중이 아니면 STALE) |
- (R4) 디렉터리 스냅샷 복원·정리 규칙 이동·휴지통 자동 정리·중복 휴지통 보내기가 만든 변경도 mon 이벤트로 돌아와 이력(AUTO 버전)과 색인에 반영된다. 따로 알리지 않는다. 디렉터리 스냅샷 만들기는 mon 이벤트를 쓰지 않는다(그 순간 순회).

## 스레드 (R1)

### 스레드 §1 스레드와 책임

| 스레드 | 수 | 소유 데이터 | 하는 일 |
|---|---|---|---|
| main (GTK) | 1 | 위젯, 모델, nav::History, nav::Bookmarks, dash::Dash, mon::Watcher·job::JobQueue 객체 | UI, 모든 공개 신호·슬롯, 동기 파일 작업 |
| mon watcher | Watcher당 1 (`std::thread`) | inotify fd, wd registry, 크기 색인, MOVE 대기 표, 현재 배치 | poll, read, 정규화, 병합, 재귀 등록, 재탐색 |
| job worker | JobQueue당 1 (`std::thread`, 대기열은 `std::condition_variable`로 깨움) | 실행 중 작업의 본문 데이터 | JobBody 실행 |
| GIO 작업 스레드 | GLib 풀 | GTask 데이터 | nav 목록·자동완성, (R2) trash 목록, ui 패널 계산(디코드·diff) |
| his (R2) | History당 1 (`std::thread`) | SQLite 연결(단 하나), 캡처 대기 표, 기준 스냅샷 순회 상태 | 이벤트 기록, 캡처(파일 읽기·해시·블롭 쓰기), 보관 한도 정리, 조회, 복원·복구 |
| search worker (R2) | Searcher당 1 (`std::thread`) | 진행 중 검색의 순회 상태 | 디렉터리 순회와 이름 비교, (R3) 크기·날짜·내용 검사, 자기 Regex·PatternSpec |
| disk worker (R3) | Analyzer당 1 (`std::thread`) | 진행 중 분석의 순회 스택, (dev, ino) 집합, 상위 N 힙, 노드 표 | 용량 분석 순회와 집계 |
| GIO 작업 스레드 (R3 추가) | GLib 풀 | GTask 데이터 | dev git 출력 파싱·find_git_root, ui 미리보기(pre::read_window·parse_csv·format_hex, Pixbuf 디코드) |
| git 자식 프로세스 (R3) | 호출마다 1 (별도 프로세스) | 없음 | `Gio::Subprocess`. 메인 컨텍스트의 child watch가 거둔다 |
| index (R4) | Index당 1 (`std::thread`) | index.db 연결(단 하나), 경로별 반영 대기 표, 순회 상태 | 색인 순회, 이벤트 반영, 질의, 결과 lstat |
| disk duplicate worker (R4) | DuplicateFinder당 1 (`std::thread`) | 크기별 묶음 표, 해시 결과 | 중복 찾기 순회와 SHA-256 |
| GIO 작업 스레드 (R4 추가) | GLib 풀 | GTask 데이터 | ui가 부르는 disk::list_partitions, (R4-B) arc::list·read_entry·document_paragraphs, Poppler 페이지 그리기 |
| job worker (R4 추가) | 기존 1 | - | trash::cleanup 본문(크기 계산·영구 삭제), automation::apply가 제출한 fs::move |
| VTE 자식 프로세스 (R4-B) | 터미널 탭마다 1 | 없음 | 로그인 셸. VTE가 메인 컨텍스트에서 거둔다 |

- GTK 위젯과 `Gtk::TreeModel`은 main에서만 만진다.
- 공개 신호·슬롯(이벤트, 감시 상태, 작업 상태·진행, nav 결과 슬롯)은 모두 main(기본 메인 컨텍스트)에서 호출된다. sigc++ 객체(signal, slot, connection)는 main에서만 만들고 복사하고 호출한다. 다른 스레드는 sigc++를 만지지 않는다.
- 모듈 객체는 만든 스레드(main)에서만 공개 함수를 부른다. 예외는 DESIGN 인터페이스에 `[any]`로 표시한 함수다.
- 모든 스레드 진입 함수(watcher 루프, worker 루프)는 예외를 잡는다. 새어 나온 예외는 해당 루트 ERROR(IO) 또는 작업 FAILED로 바꾸고 스레드를 끝내지 않는다. 메인 스레드 신호 처리기(ui)도 예외를 내보내지 않는다(glibmm은 처리기 예외를 `Glib::exception_handlers`로 보내고 계속 돌지만, 그 경로를 정상 흐름으로 쓰지 않는다).

### 스레드 §2 스레드 간 통신

| 방향 | 수단 |
|---|---|
| main → watcher | 명령 큐(`std::mutex` + `std::deque`: ADD_ROOT, REMOVE_ROOT, INJECT_OVERFLOW, STOP) + `eventfd` 깨우기. watcher는 `poll({inotify_fd, eventfd})`로 기다리며 시간창 만료까지 timeout을 둔다 |
| watcher → main | 배치·상태 변화를 담은 메시지를 전달 큐(`std::mutex` + `std::deque`)에 넣고 잠금 밖에서 `Glib::Dispatcher::emit()`. main의 dispatcher 처리기가 큐를 모두 꺼내 순서대로 신호를 보낸다. 미전달 이벤트 수는 `std::atomic` 카운터로 세고 상한 8192(DESIGN 이벤트 §7) |
| main → worker | 작업 레코드를 잠금 아래 대기열에 넣고 `std::condition_variable::notify_one` |
| worker → main | 상태·진행 메시지를 전달 큐에 넣고 `Glib::Dispatcher::emit()`. 진행은 작업당 최근 값 하나만 두고 10Hz로 덮어쓰기 |
| 취소 | `Glib::RefPtr<Gio::Cancellable>` (작업마다 하나, nav는 호출자가 넘긴 것) |
| main → his (R2) | 명령(이벤트 배치, scan_root, note_pause, 조회·복원 요청, STOP)을 잠금 아래 deque에 넣고 `std::condition_variable` 깨우기. 미기록 이벤트 수가 `max_pending_events`를 넘으면 그 배치는 넣지 않고 gaps(HIS_BACKLOG)만 기록한다. 결과 슬롯은 main이 요청 ID 표에 보관하고 his 스레드에는 ID만 넘긴다 |
| his → main (R2) | 결과·버전 추가·상태 메시지를 전달 큐에 넣고 `Glib::Dispatcher::emit()`. main이 요청 ID로 슬롯을 찾아 호출 |
| main → search, search → main (R2) | job과 같은 방식(조건 변수 깨우기, 전달 큐 + Dispatcher). 결과 묶음은 10Hz로 모은다 |
| main → disk, disk → main (R3) | search와 같은 방식. 진행은 분석당 최근 값 하나만 두고 10Hz로 덮어쓰기, 결과 Report는 전달 큐 메시지가 소유하고 신호 반환 후 해제 |
| dev (R3) | GThreadPool(상한 있음) 작업 스레드: `posix_spawnp` → poll 읽기(16 MiB 상한) → `waitpid` → 파싱 → 호출 컨텍스트에 미리 만든 완료 소스를 깨워 결과 슬롯은 메인 컨텍스트에서(GTask 유휴 소스 경합 회피, 2026-12-01). 취소는 호출자의 `Gio::Cancellable`을 poll 루프에서 확인해 자식 SIGKILL |
| ui 미리보기 (R3) | R2 패널 계산과 같다(C GTask, 결과는 메인에서만 처리, 선택이 바뀌면 Cancellable 취소) |
| main → index, index → main (R4) | his와 같은 방식(명령 deque + 조건 변수, 전달 큐 + Dispatcher, 결과 슬롯은 main의 요청 ID 표). 상태 알림은 루트당 최근 값 하나, 2Hz |
| main → duplicate, duplicate → main (R4) | disk Analyzer와 같다 |
| ui 파티션·압축·PDF (R4) | ui 미리보기와 같다(C GTask). Poppler 문서 객체는 그 작업 안에서만 쓰고 다른 스레드로 넘기지 않는다. 결과 `Cairo::ImageSurface`는 작업이 끝난 뒤 메인으로 넘어가 메인만 만진다 |

- `Glib::Dispatcher`는 객체(Watcher, JobQueue)마다 하나이며 main에서 만들고 main에서 소멸한다(glibmm 규칙). `emit()`만 다른 스레드에서 부른다.
- 상태와 이벤트 배치가 같은 전달 큐를 지나므로 순서가 유지된다(DESIGN 이벤트 §7).
- `Glib::MainContext::invoke`, `Glib::signal_idle()`/`signal_timeout()`은 다른 스레드에서 쓰지 않는다(sigc++ 슬롯을 다른 스레드에서 만들게 된다).
- registry와 MOVE 대기 표는 watcher 스레드만 만지므로 잠금이 없다. main의 조회 함수(`list_roots`, `usage`, `find_root`, `root_total`)는 watcher가 상태 메시지로 보낸 사본(main 소유)을 읽는다.

### 스레드 §3 잠금

| 잠금 (`std::mutex`) | 보호 대상 | 순서 |
|---|---|---|
| `JobQueue` 큐 잠금 | 대기열, 작업 표, 상태 값, 종료 플래그 | 1 |
| `Job` 진행 잠금 | 최근 진행 값, 항목 결과 vector | 2 (큐 잠금 안에서 잡을 수 있음, 반대는 금지) |
| `Watcher` 명령 큐 잠금 | 명령 deque | 다른 잠금과 같이 잡지 않음 |
| 전달 큐 잠금 (Watcher, JobQueue 각각) | 메인으로 갈 메시지 deque | 말단: 이 잠금을 쥔 채 다른 잠금을 잡지 않음 |
| (R2) `History` 명령 큐 잠금, `Searcher` 명령 잠금 | 명령 deque, 종료 플래그 | 다른 잠금과 같이 잡지 않음 |
| (R2) 전달 큐 잠금 (History, Searcher 각각) | 메인으로 갈 메시지 deque | 말단 |
| (R3) `Analyzer` 명령 잠금 | 명령 deque, 종료 플래그 | 다른 잠금과 같이 잡지 않음 |
| (R3) 전달 큐 잠금 (Analyzer) | 메인으로 갈 메시지 deque | 말단 |
| (R4) `Index` 명령 큐 잠금, `DuplicateFinder` 명령 잠금 | 명령 deque, 종료 플래그 | 다른 잠금과 같이 잡지 않음 |
| (R4) 전달 큐 잠금 (Index, DuplicateFinder 각각) | 메인으로 갈 메시지 deque | 말단 |

- (R2) SQLite 연결은 his 스레드만 쓰므로 프로세스 안 잠금이 없다. SQLite 자체 잠금(다른 프로세스, 예: sqlite3 CLI)은 DB 스키마 "동시성"의 busy 재시도로 다룬다.

- 잠금은 `std::lock_guard`/`std::unique_lock`으로만 잡는다(수동 lock/unlock 금지).
- 잠금을 쥔 채 신호 호출, GTK 호출, 파일 I/O, `Glib::Dispatcher::emit()`을 하지 않는다.
- 새 잠금이 필요하면 이 표에 순서를 먼저 추가한다(Coordinator 승인).

### 스레드 §4 종료 순서

app의 `signal_shutdown`(Gio::Application) 또는 창 닫기에서 `ui::MainWindow::shutdown()`이 다음 순서로 수행한다.
1. ui가 새 사용자 명령을 막는다(작업 제출 버튼 비활성).
2. `mon::Watcher` 소멸(`std::unique_ptr` reset): STOP 명령 → 스레드 합류 → watch 해제 → inotify fd 닫기 → 전달 큐에 남은 메시지 폐기 → Dispatcher 소멸. 합류 뒤 Dispatcher를 없애므로 이미 emit된 알림이 있어도 처리기가 불리지 않는다.
3. `job::JobQueue::shutdown()`: 새 제출 거부 → 실행 중 작업 취소 → worker 합류(`std::thread::join`) → 임시 파일 정리는 작업 본문이 취소 경로에서 끝낸다 → 대기 작업 폐기 → 모든 본문을 main에서 소멸 → 전달 큐 폐기.
4. (R2) `search::Searcher` 소멸(진행 중 검색 취소 → 합류), `his::History::shutdown()`(인터페이스 §8의 순서: 미기록 이벤트 쓰기, 세션 종료 기록, checkpoint, 닫기, 합류). Watcher가 먼저 멈췄으므로 그 뒤 새 이벤트는 없다. 진행 중 복원은 install_file이 끝나거나 취소된 뒤 합류한다(원본 보존 규칙 그대로). (R3) `disk::Analyzer` 소멸(진행 중 분석 취소 → 합류)은 Searcher와 같은 자리에서 한다. dev와 미리보기의 Cancellable을 모두 취소한다(git 자식은 SIGKILL, 결과 슬롯은 CANCELLED로 오거나 끊긴 슬롯이라 아무 일도 없다).
   (R4) `disk::DuplicateFinder` 소멸(Analyzer와 같은 자리), `search::Index::shutdown()`(his shutdown 앞. Watcher가 먼저 멈췄으므로 새 이벤트 없음, 쌓인 반영은 한 트랜잭션으로 쓰거나 버린다. 색인은 캐시라 버려도 다음 감시 때 재탐색으로 맞는다). his의 디렉터리 복원 진행 중이면 항목 사이에서 멈춘다(인터페이스 §8 R4 추가). 파티션·압축·PDF 작업의 Cancellable을 취소한다.
5. 위젯 해제(R2: 트레이 indicator, 요약 창 포함. R4-B: 터미널 위젯을 해제해 셸에 SIGHUP. 해제 뒤 자식이 남지 않는지는 TESTING §10).

- 콜백 수명: UI 처리기가 객체 수명 뒤에 실행되지 않도록 sigc++ 자동 연결 해제(ui 객체는 `sigc::trackable`), nav 비동기는 `Gio::Cancellable` 취소, mon·job은 "합류 후 Dispatcher 소멸"로 막는다. nav 결과 슬롯은 취소되어도 `CANCELLED`로 호출되며(대상 위젯이 이미 사라졌으면 끊긴 슬롯이라 아무 일도 없다), 호출자는 CANCELLED일 때 위젯을 만지지 않는다. 소멸자·shutdown 반환 후 신호는 없다.

트레이로 창 없이 감시를 계속하는 동작(R2, U-1 결정): 트레이가 연결돼 있으면 메인 창 닫기는 `hide()`일 뿐 이 순서를 시작하지 않는다. 이 순서는 `Gtk::Application`의 `signal_shutdown`(트레이 "FileScope 종료", 트레이 없이 창 닫기, 세션 종료)에서만 시작한다(인터페이스 §7 R2 추가).

### 스레드 §5 검증

- G6(TSan): mon 통합 테스트(실제 이벤트 + overflow 주입 + 종료), job 테스트(진행 중 취소, 종료 중 제출)를 TSan 빌드에서 실행한다.
- 종료 경쟁(E10): 작업 실행 중·이벤트 폭주 중 소멸(shutdown) 후 신호가 오지 않음을 테스트로 확인한다.
- (R2) his: 이벤트 폭주 중 record_events와 조회를 섞고 shutdown, 캡처 중 shutdown. search: 검색 중 start 재호출과 소멸. 모두 TSan 빌드에서 실행한다.
- (R3) disk: 분석 중 start 재호출과 소멸. search: 내용 검색 중 취소·소멸. dev: git 실행 중 취소와 창 종료(자식 프로세스가 남지 않음). his: 타임라인 조회·체크포인트 생성과 이벤트 기록을 섞고 shutdown. 모두 TSan 빌드에서 실행한다.
- (R4) search Index: 순회 중 질의·apply_events·remove_root를 섞고 shutdown. disk DuplicateFinder: 해시 중 start 재호출과 소멸. his: 디렉터리 스냅샷·복원 중 이벤트 기록·조회와 shutdown. 모두 TSan 빌드에서 실행한다. (R4-B) VTE·Poppler는 시스템 라이브러리 스레드 보고가 생길 수 있다. 억제는 라이브러리 이름 단위로만 하고 Coordinator 승인을 받는다(미결 E-21).

## 상태 전이 (R1)

UI는 실제 상태 전이만 표시한다. 아래에 없는 전이는 버그다.

### 상태 §1 감시 루트 (mon::WatchState)

```
          add_root
             │
       REGISTERING ──등록 실패(루트 open/watch 실패)──► ERROR(IO)
             │ 루트 watch 성공
             ├── 하위 일부 ENOSPC ──► DEGRADED(WATCH_LIMIT)
             ▼
          ACTIVE ◄──────────── RESYNCING ──재탐색 실패──► ERROR(IO)
             │                    ▲
             │ overflow/큐 포화   │ 즉시
             └──► DEGRADED(OVERFLOW)

 모든 상태 ──remove_root──► STOPPED(USER)
 ACTIVE/DEGRADED/RESYNCING ──루트 DELETE_SELF──► STOPPED(ROOT_DELETED)
                          ──루트 MOVE_SELF──► STOPPED(ROOT_MOVED)
                          ──루트 IN_UNMOUNT──► STOPPED(UNMOUNTED)
                          ──예상 못한 루트 IN_IGNORED──► ERROR(LOST)
```

| 상태 | 의미 | UI 표시 (루트 DESIGN.md States) |
|---|---|---|
| REGISTERING | 재귀 등록 중 | 감시 표시는 아직 감시 안 함 |
| ACTIVE | 정상 | 감시 중 점 |
| DEGRADED(WATCH_LIMIT) | 일부 하위 미감시, 나머지 동작 | 경고 띠(문구·스타일은 디자인 결정, 미결 U-5) |
| DEGRADED(OVERFLOW) → RESYNCING | 유실 후 재탐색 중 | 재탐색 완료 시 조용한 overflow 띠 |
| STOPPED(ROOT_DELETED) | 루트 사라짐 | 반전 띠 + 목록 stale |
| STOPPED(USER) | 사용자 해제 | 감시 안 함 점 |
| ERROR | 감시 불가 | 반전 띠 |

- STOPPED와 ERROR는 끝 상태다. 다시 감시하려면 add_root로 새 ID를 받는다.
- DEGRADED(WATCH_LIMIT)는 자동 회복하지 않는다(한도가 늘었는지 알 수 없음). overflow 재탐색이 일어나면 그때 다시 시도하고 결과로 상태를 정한다.
- 일시 정지(PAUSED, MON-022)는 R1에 없다. R2(U-2 결정)에서 다음 전이를 더한다.

```
 ACTIVE/DEGRADED/RESYNCING ──pause()──► PAUSED ──resume()──► 내부 실제 상태(ACTIVE/DEGRADED/RESYNCING)
 REGISTERING ──등록 완료(일시 정지 중)──► PAUSED
 PAUSED ──remove_root / 루트 DELETE_SELF·MOVE_SELF·UNMOUNT / IN_IGNORED──► STOPPED·ERROR (R1과 같은 이유)
```

| 상태 | 의미 | UI 표시 (루트 DESIGN.md Tray·Summary Window) |
|---|---|---|
| PAUSED | 감시는 유지, 이벤트 전달 안 함 | 정지 아이콘, 요약 창 55% 흐림, 조용한 띠 |

### 상태 §2 작업 (JobState)

```
 submit ─► QUEUED ──worker 시작──► RUNNING ──본문 성공──► DONE
             │                      │ ──본문 Error(취소 아님)──► FAILED
             │ cancel               │ ──취소 요청 후 본문 반환──► CANCELLED
             └────► CANCELLED        └ (PAUSED ↔ RUNNING: JOB-006/007, P1, R1 미구현)
```

| 상태 | 끝 상태 | 상태 신호 error |
|---|---|---|
| QUEUED | 아니오 | nullopt |
| RUNNING | 아니오 | nullopt |
| PAUSED | 아니오 | R1에서는 나오지 않음 |
| DONE | 예 | nullopt. 단 항목 중 skipped가 있을 수 있음 |
| FAILED | 예 | 대표 오류. 일부 항목만 실패하면 `PARTIAL`, 전부 같은 원인이면 그 코드 |
| CANCELLED | 예 | `CANCELLED`. 이미 끝난 항목 결과는 `results()`로 볼 수 있다(JOB 공통 계약 "취소 시 부분 결과") |

- 판정 순서: 취소 요청이 있었고 본문이 CANCELLED Error를 돌려주면 CANCELLED. 본문이 성공을 돌려도 항목 결과에 실패가 있으면 FAILED(PARTIAL).
- 취소 요청이 RUNNING 중에 오면 상태 신호는 보내지 않고(취소 요청 중 표시는 ui 몫) 본문이 반환한 뒤 CANCELLED 하나만 보낸다.
- 치명 오류(NO_SPACE, CANCELLED, 원본 디렉터리 읽기 실패)는 남은 항목을 진행하지 않는다. 그 밖의 항목 오류는 기록하고 다음 항목으로 간다.

### 상태 §3 이력 (his::State, R2)

```
 open 성공 ──► READY ──기록 실패(NO_SPACE·IO·busy 재시도 소진)──► DEGRADED ──다음 기록 성공──► READY
 open 실패 ──► (History 없음, ui는 이력 끔 띠)        열린 뒤 DB 손상 감지 ──► DISABLED (끝 상태)
```
- DEGRADED에서도 조회·복원은 시도한다. 실패한 기록의 이벤트는 버리고 gaps(HIS_BACKLOG)로 남긴다(가능하면).
- DISABLED는 재시작해야 풀린다. 열 때 손상(SQLITE_CORRUPT, SQLITE_NOTADB)이면 DB를 `history.db.corrupt-<시각>`으로 옮기고 새로 만든다(이력은 잃지만 앱은 동작). 이 경우 open은 성공하고 signal_state(READY, Error IO "history reset")로 한 번 알린다.

## 메모리 (R1)

함수별 소유권은 인터페이스 부분의 선언(값, 참조, `std::unique_ptr`, `EventPtr`)이 정본이다.

### 메모리 §1 할당과 RAII

- 자원은 모두 RAII 객체가 소유한다. 앱 코드(src/, tests/)에 `new`/`delete`, `malloc`/`free`, `g_malloc`/`g_free` 직접 호출이 없다. 단독 소유는 `std::make_unique`, 공유는 `std::make_shared`(이벤트만), 위젯 자식은 `Gtk::make_managed`(gtkmm 3.24).
- C API가 돌려준 메모리는 받는 즉시 소유 객체로 감싼다: `g_free` 대상은 `std::unique_ptr<char, decltype(&g_free)>` 또는 `Glib::convert_return_gchar_ptr_to_stdstring`, `GError*`는 `Glib::Error`(소유 인수) 후 `core::error_from_glib`, libc `realpath` 등은 `std::unique_ptr<char, decltype(&free)>`.
- GObject는 `Glib::RefPtr`(gtkmm 래퍼) 또는 C 객체를 `Glib::wrap(ptr, /*take_copy=*/false)`로 받는다. `g_object_unref` 직접 호출 없음.
- 메모리 부족(`std::bad_alloc`)은 잡지 않는다. GLib의 `g_malloc`처럼 프로그램을 끝낸다. 예외 금지 규칙(ENGINEERING 오류 §1)의 유일한 예외다.

### 메모리 §2 소유권 요약

| 대상 | 규칙 |
|---|---|
| 공개 함수 반환 (`std::string`, `std::vector`, 구조체, `Result<T>`) | 값으로 호출자에게 넘어감 |
| 팩터리 반환 (`Watcher::create`, `MainWindow::create`) | `std::unique_ptr`, 호출자 단독 소유 |
| 신호 인자 (`const std::vector<EventPtr>&`, `const Progress&`, `const std::optional<Error>&`, `const WatchInfo&`) | 빌려줌, 호출 동안만 유효. 보관하려면 복사 |
| Event | 불변, `std::shared_ptr<const Event>`. 전달 큐 메시지가 배치 vector를 소유하고 신호 반환 후 해제. 보관은 EventPtr 복사 |
| 작업 본문 (`JobBody`와 캡처) | submit 성공 시 큐가 소유, 끝난 뒤 main에서 소멸. submit 실패 시 submit 안에서 소멸 |
| 입력 경로 (`const std::string&`, `const std::vector<std::string>&`) | 호출 동안만 빌림. 비동기 작업은 필요한 만큼 복사해 둔다 |
| `core::Error` | 값 타입. 복사·이동 자유 |

### 메모리 §3 자원 해제 (오류 경로 포함)

- fd: `O_CLOEXEC`로 열고 받는 즉시 `core::UniqueFd`로 감싼다. 모든 반환 경로에서 소멸자가 닫는다.
- `DIR *`: `std::unique_ptr<DIR, decltype(&closedir)>`. `fdopendir`에 넘긴 fd는 DIR이 소유하므로 `UniqueFd::release()` 후 넘긴다.
- inotify: Watcher 소멸 시 wd를 모두 rm_watch할 필요는 없고 fd close로 정리되지만, registry 메모리는 모두 해제한다.
- 임시 파일: 복사·텍스트 저장 중 만든 `.filescope-*` 임시 파일은 실패·취소 경로에서 `unlinkat`한다(E06). 작은 RAII 가드(성공 시 dismiss)로 구현해도 된다.
- 전달 큐 메시지: 합류 후 Dispatcher와 함께 폐기되므로 객체 소멸 뒤 실행되는 메시지가 없다(스레드 §4).

### 메모리 §4 크기와 한도

- 크기 계산은 `__builtin_add_overflow`(또는 GLib `g_uint64_checked_add`)로 overflow를 확인한다.
- 고정 크기 경로 버퍼를 쓰지 않는다. inotify read 버퍼만 고정 크기(최소 `sizeof(struct inotify_event) + NAME_MAX + 1`, 권장 64KiB, `alignas(struct inotify_event)`)이며 이벤트 경계를 `len` 필드로 넘는다.
- 상한: 전달 큐 8192 이벤트, 이동 이력 100개, 텍스트 읽기 4MiB, 이벤트 로그 UI 500행(루트 DESIGN.md), dash 분 링 버퍼 60개(≥30), 지연 표본 1024개. job 대기열은 상한 없음(R1, 사용자 조작 단위라 작음; 미결 E-4).
- mon 크기 색인(DESIGN 이벤트 §8, ADR-0006) 예산: 정규 파일 10만 개(디렉터리 1만 개 가정) 기준 색인 + watch registry 합계 16MiB 이하. 산정: 파일 항목당 이름 할당(평균 이름 16B → 할당 단위 32B, `std::string` SSO는 15B까지라 대부분 힙) + 해시 슬롯(`std::unordered_map` 노드·버킷, 약 40B) + 크기 8B ≈ 80B → 8MiB, 디렉터리 노드(경로 조각, 표 머리, wd) 약 200B × 1만 ≈ 2MiB, 여유 6MiB. 경로 전체 문자열은 저장하지 않는다(필요할 때 노드 부모를 따라 조립). NFR-009(기본 RSS 150MiB)에 포함된다.
- 검증: R1-T04 G8에서 10만 파일 fixture를 재귀 등록하기 전후 RSS 차이를 기록한다(측정 전 PASS 금지). 예산 초과는 FAIL이 아니라 Coordinator 보고 후 E-1과 함께 조정.
- (R2) 상한: his 미기록 이벤트 5만 개, 캡처 대상 파일 8MiB(캡처는 64KiB 버퍼로 흘려 쓰고 파일 전체를 메모리에 올리지 않는다), `read_content_async` 결과 8MiB, 블롭 저장소 512MiB, 이벤트 행 20만, diff 한쪽 5만 줄·편집 거리 5000, 검색 결과 5000·묶음 500·접근 불가 목록 100. 패널 이미지 디코드는 ui가 8MiB 블롭 상한 안에서만 한다. 수치는 측정 전 가정(미결 E-11, E-12).
- (R3) 상한: 검색 내용 검사 파일 4MiB(한 번에 한 파일), 타임라인 한 번 5000항목, 체크포인트 루트당 100, renames 5만 행, compare_binary 구간 256, disk 노드 2만·상위 N 1000·목록 각 1000·마운트·거부 목록 100·디렉터리 깊이 256, (dev, ino) 집합은 nlink > 1 파일만, pre read_window 4MiB·CSV 1만 행·256열·필드 64KiB, HEX 페이지 64KiB, 이미지 미리보기 파일 32MiB·8192×8192px, git 출력 16MiB·실행 10초·로그 1만 커밋. 수치는 측정 전 가정(미결 E-18).
- (R4) 상한: 색인 본문 파일당 1MiB·합계 512MiB·항목 50만·반영 대기 경로 표 10만(넘으면 그 루트 STALE 후 재탐색), 색인 질의 결과 5000, 디렉터리 스냅샷 항목 2만·새 블롭 256MiB·루트당 20개, 복원 계획 목록 5000·실패 목록 1000, 휴지통 정리 크기 계산은 항목마다 dirfd 순회(깊이 256), 중복 찾기 묶음 1000·앞부분 해시 64KiB·읽기 버퍼 64KiB, mountinfo 4MiB, 정리 규칙 이동 5000, (R4-B) 아카이브 2GiB·목록 1만·항목 읽기 4MiB·문서 XML 16MiB·문단 5만, PDF 파일 64MiB·페이지 가로 2048px, 터미널 탭 8개·스크롤백 1만 줄. 수치는 측정 전 가정(미결 E-19).

### 메모리 §5 검증

G5: `make asan ubsan`(누수 포함, `scripts/lsan.supp`는 GLib/GTK/glibmm/gtkmm 전역 할당만 억제). Valgrind는 선택.

## 데이터 모델

R1 메모리 모델은 확정 제안(ARCH-001), 영속 모델은 R2 계약 제안(2026-11-25, 아래 DB 스키마, ADR-0009).

### R1 (메모리)
| 모델 | 정의 위치 | 비고 |
|---|---|---|
| core::Entry | DESIGN 인터페이스 §1 core/types.hpp | name(원본 바이트), type, target_type, size, mode, uid, gid, dev, ino, mtime_ns, is_mount_point, is_hidden. dev/inode는 영구 ID가 아니며 재사용될 수 있다 |
| core::Event | DESIGN 이벤트 §1 | 불변, `std::shared_ptr<const Event>` |
| Job | DESIGN 인터페이스 §2 | id, state(DESIGN 상태 §2), 진행(bytes/items), 항목 결과 |
| Watch 루트 | DESIGN 인터페이스 §4 mon::WatchInfo | id, path, mode, state, reason, watch_count, total_bytes·file_count·total_known·total_partial. wd·generation·크기 색인은 mon 내부 |
| 1분봉·세션 집계 | DESIGN 인터페이스 §6 dash::Candle, dash::Counts | dash 메모리 링 버퍼(60분). 영속 저장 없음 |
| 이동 이력 | nav::History | 탭당, 최대 100 |
| 즐겨찾기 | nav::Bookmarks | 유일한 R1 영속 데이터(Glib::KeyFile) |

화면 표시 문자열(display_name)은 모델에 두지 않고 ui가 그릴 때 만든다.

### R2 (영속)
| 모델 | 정의 위치 | 비고 |
|---|---|---|
| his::Version | DESIGN 인터페이스 §8, versions 테이블 | 경로별 번호, origin(BASELINE/AUTO/PRE_RESTORE), sha256로 블롭 참조. 완전한 캡처만 저장(불완전 캡처는 버림) |
| his::FileHistory | 인터페이스 §8, files·versions·gaps | 삭제 표시와 최신 버전 뒤 공백 여부 |
| 이벤트 기록 | events 테이블 | core::Event 필드 일부. 화면 이벤트 로그(500행, 메모리)와 별개 |
| 블롭 | blobs 테이블 + `blobs/` 파일 | 내용 주소(sha256), 참조 수 |
| 휴지통 항목 | 인터페이스 §11 trash::Item | 영속 데이터는 시스템 휴지통 자체, FileScope는 저장하지 않음 |
| 검색 결과 | 인터페이스 §10 | 메모리만 |

작업 이력(jobs), 감시 루트 목록 저장(watches), 파일 색인(file_index), 설정(settings)은 R2에 없다. 감시 루트 재시작 복원과 색인 검색은 R3에서 다시 정한다.

### R3
| 모델 | 정의 위치 | 비고 |
|---|---|---|
| 이름 변경 기록 | renames 테이블(DB §9) | 덧붙이기만. 조회 때 이름 사슬을 만든다(인터페이스 §8 R3 추가) |
| his::Checkpoint | checkpoints 테이블, 인터페이스 §8 R3 추가 | 시간 표지. 버전을 고정하지 않는다 |
| his::Timeline | 인터페이스 §8 R3 추가 | events·versions·gaps·checkpoints를 시간순으로 합친 조회 결과, 메모리만 |
| disk::Report, disk::Usage | 인터페이스 §12 | 메모리만. 분석할 때마다 새로 만든다 |
| pre::CsvTable, HEX 문자열 | 인터페이스 §13 | 메모리만 |
| dev::Status, dev::Commit, ProjectKind | 인터페이스 §14 | 메모리만. 원본은 저장소와 git |

감시 루트 재시작 복원, 파일 색인(SRC-013~015, 사용자 결정으로 미룸), 설정 저장(CFG)은 R3 범위 밖이다. 이후 릴리스에서 다시 정한다.

### R4
| 모델 | 정의 위치 | 비고 |
|---|---|---|
| 색인 항목·본문 | index.db(DB §11), 인터페이스 §10 R4 추가 | 다시 만들 수 있는 캐시. 손상·버전 불일치면 지우고 새로 만든다 |
| 색인 루트 목록 | index.db roots 표 | 사용자가 켠 감시 루트. index.db와 함께 사라질 수 있다(다시 켜야 함) |
| his::DirSnapshot, 스냅샷 항목 | dir_snapshots·dir_snapshot_entries(DB §10) | 블롭 저장소 공유(ref_count). stored = 0 항목은 내용 없음 |
| his::DirRestorePlan | 인터페이스 §8 R4 추가 | 메모리만. 실행 때 다시 계산 |
| trash::Settings | `$XDG_CONFIG_HOME/filescope/trash.ini` | 정책·보호 목록. 휴지통 항목 자체는 여전히 시스템 휴지통 |
| disk::Partition, DuplicateReport | 인터페이스 §12 R4 추가 | 메모리만 |
| automation::Rule, Plan | 인터페이스 §15 | 메모리만. 규칙 저장 없음(AUTO-001 범위 밖) |
| arc::Listing, 문단 목록 | 인터페이스 §16 | 메모리만 (R4-B) |

감시 루트 재시작 복원, 설정 저장(CFG 전반), 규칙 저장(AUTO-001)은 R4에도 없다.

## DB 스키마 (SQLite)

상태: R2 계약 제안(2026-11-25, ADR-0009). R3 스키마 v2(2026-11-30, ADR-0010)는 §9. R4 스키마 v3(2026-12-01, ADR-0011)는 §10, search 색인 DB(index.db, his DB와 별개)는 §11. R1(탐색·파일 작업·감시·작업 큐)은 DB를 쓰지 않는다(ARCH-001 결정). R1의 영속 데이터는 즐겨찾기 파일 하나(`$XDG_CONFIG_HOME/filescope/bookmarks.ini`, DESIGN 인터페이스 §5)뿐이다. 여기 수치는 측정 전 가정이다(미결 E-11, E-12).

의존 관계: PRODUCT.md의 "변경 내용 표시"(텍스트 줄 Diff, 이미지 전후 비교)와 되돌리기는 직전 버전 보관(HIS-001/005)이 전제다. docx·odt 내부 텍스트 블록·첨부 이미지 비교는 R3(libarchive)이고 R2는 바이너리로 다룬다.

### DB §1 데이터 디렉터리

```
$XDG_DATA_HOME/filescope/          0700 (Glib::get_user_data_dir() + "/filescope")
  history.db, history.db-wal, history.db-shm   0600
  blobs/<sha256 앞 2자>/<sha256 64자>            0600, 하위 디렉터리 0700
  tmp/                                          쓰는 중인 블롭. 열 때 비운다
```
- 디렉터리가 없으면 0700으로 만든다. 있으면 소유자가 현재 uid인지 확인하고(아니면 PERMISSION_DENIED, 이력 끔), group·other 권한 비트가 있으면 0700으로 고친다. 파일은 `O_CREAT|O_EXCL|O_CLOEXEC`, 0600으로 만들고 DB 파일도 sqlite가 열기 전에 0600으로 미리 만든다(-wal·-shm은 sqlite가 DB 파일 권한을 따른다).
- data_dir은 보호 경로 검사(`check_protected`) 대상이 아니다(HOME 아래). 대신 his가 이 디렉터리 밖에는 블롭을 쓰지 않는다. 사용자 파일 쓰기는 `fs::install_file`만 한다.

### DB §2 연결과 동시성

- 연결은 his 스레드에서 하나만 연다(`sqlite3_open_v2`, `SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE|SQLITE_OPEN_NOMUTEX`). 다른 스레드는 DB를 만지지 않는다. 단일 writer다.
- PRAGMA: `journal_mode=WAL`, `synchronous=NORMAL`(WAL에서 손상 없이 마지막 몇 트랜잭션만 잃을 수 있다), `foreign_keys=ON`, `busy_timeout=2000`, `temp_store=MEMORY`. 문장은 prepared statement로 재사용하고 값은 bind로만 넣는다(문자열 조합 금지). 경로는 BLOB으로 bind한다(UTF-8 보장 없음).
- busy 재시도: busy_timeout 뒤에도 SQLITE_BUSY·SQLITE_LOCKED면 트랜잭션 전체를 100ms, 200ms, 400ms 뒤 최대 3번 다시 한다. 그래도 실패하면 그 작업을 포기하고 DEGRADED(상태 §3). 같은 앱은 `Gtk::Application` 단일 인스턴스라 경합은 외부 도구(sqlite3 CLI 등)뿐이다.
- 이벤트 배치는 배치당 트랜잭션 하나. 캡처 하나는 블롭 파일을 먼저 쓰고 그 뒤 트랜잭션 하나(§5).
- 종료 시 `PRAGMA wal_checkpoint(TRUNCATE)` 후 닫는다. 실행 중 checkpoint는 sqlite 기본(wal_autocheckpoint 1000 페이지).

### DB §3 스키마 v1

```sql
-- PRAGMA user_version = 1
CREATE TABLE sessions(
  id INTEGER PRIMARY KEY,
  started_at_us INTEGER NOT NULL,
  ended_at_us INTEGER            -- NULL이면 비정상 종료
);
CREATE TABLE events(
  id INTEGER PRIMARY KEY,
  session_id INTEGER NOT NULL REFERENCES sessions(id),
  seq INTEGER NOT NULL,           -- core::Event seq (세션 안에서만 의미)
  observed_at_us INTEGER NOT NULL,
  kind INTEGER NOT NULL,          -- core::EventKind 값 (순서 고정, 끝에만 추가)
  path BLOB NOT NULL,
  old_path BLOB,                  -- RENAME/MOVE만
  is_dir INTEGER NOT NULL,
  raw_mask INTEGER NOT NULL,
  merged_count INTEGER NOT NULL,
  gap_id INTEGER NOT NULL DEFAULT 0,
  size_delta INTEGER              -- 미상이면 NULL
);
CREATE INDEX events_time ON events(observed_at_us);
CREATE INDEX events_path ON events(path, observed_at_us);

CREATE TABLE blobs(
  sha256 BLOB PRIMARY KEY,        -- 32바이트
  size INTEGER NOT NULL,
  ref_count INTEGER NOT NULL CHECK(ref_count >= 0),
  created_at_us INTEGER NOT NULL
) WITHOUT ROWID;

CREATE TABLE files(
  path BLOB PRIMARY KEY,
  last_number INTEGER NOT NULL,   -- 마지막으로 준 버전 번호 (재사용 안 함)
  deleted_at_us INTEGER           -- 삭제 표시, NULL이면 있음
) WITHOUT ROWID;
CREATE INDEX files_deleted ON files(deleted_at_us) WHERE deleted_at_us IS NOT NULL;

CREATE TABLE versions(
  id INTEGER PRIMARY KEY,
  path BLOB NOT NULL REFERENCES files(path),
  number INTEGER NOT NULL,
  captured_at_us INTEGER NOT NULL,
  origin INTEGER NOT NULL,        -- 0 BASELINE, 1 AUTO, 2 PRE_RESTORE
  size INTEGER NOT NULL,
  mtime_ns INTEGER NOT NULL,
  mode INTEGER NOT NULL,
  sha256 BLOB NOT NULL REFERENCES blobs(sha256),
  UNIQUE(path, number)
);
CREATE INDEX versions_path ON versions(path, number DESC);
CREATE INDEX versions_age ON versions(captured_at_us);

CREATE TABLE gaps(
  id INTEGER PRIMARY KEY,
  kind INTEGER NOT NULL,          -- 0 OVERFLOW, 1 PAUSE, 2 NOT_RUNNING, 3 HIS_BACKLOG, (R3) 4 SCAN_INCOMPLETE
  started_at_us INTEGER NOT NULL,
  ended_at_us INTEGER,            -- NULL이면 진행 중
  root BLOB                       -- 해당 루트, 전체면 NULL
);
```
- 경로 접두사 조회(디렉터리 아래 전체)는 `path >= :dir || '/' AND path < :dir || '0'`(`'0'`은 `'/'` 다음 바이트) 범위로 한다. LIKE를 쓰지 않는다(바이트 경로, 와일드카드 문자).
- `gap_after_latest`는 그 경로 최신 버전 captured_at_us 뒤에 시작한(또는 그때 열려 있던) gaps 행이 있으면 true다.

### DB §4 migration

- 버전은 `PRAGMA user_version`. 코드에 v0→v1, v1→v2 … 함수 배열을 두고 열 때 현재 값부터 순서대로 각각 한 트랜잭션(`BEGIN IMMEDIATE`)으로 실행한 뒤 user_version을 올린다.
- user_version이 코드가 아는 값보다 크면(새 버전 앱이 쓴 DB) 아무것도 바꾸지 않고 open이 NOT_SUPPORTED로 실패한다.
- migration 실패는 롤백하고 open 실패(이력 끔)다. 자동 삭제·재생성은 손상(상태 §3)일 때만 한다.
- (R3) 코드가 아는 최신 버전은 2다. v1→v2는 DB §9. 새로 만드는 DB도 v0→v1→v2를 차례로 거친다(별도 v2 생성 SQL을 두지 않는다).
- (R4) 코드가 아는 최신 버전은 3이다. v2→v3는 DB §10. 새 DB는 v0→v1→v2→v3. index.db(DB §11)는 이 migration 규칙을 따르지 않는다(버전이 다르면 지우고 새로 만든다).

### DB §5 블롭 저장소와 캡처 순서

내용 주소(sha256) 파일 저장소다. 같은 내용은 한 번만 저장한다(파일·버전 사이 중복 제거). 압축하지 않는다.
1. 대상 열기: `open(O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK)` 후 `fstat`이 정규 파일인지, 크기가 한도 안인지 확인한다(FIFO에서 막히지 않게 O_NONBLOCK).
2. `tmp/`에 0600 임시 파일을 만들고 64KiB씩 복사하며 `Glib::Checksum`(SHA-256)으로 해시한다. 끝나고 다시 `fstat`해 크기·mtime이 처음과 다르면(쓰는 중 바뀜) 임시 파일을 지우고 `capture_delay_ms` 뒤 한 번 더 시도한다. 두 번째도 바뀌면 이번 캡처는 버린다(불완전 버전은 저장하지 않는다, SRS HIS 공통 계약 "재시도").
3. 최신 버전과 sha256이 같으면 임시 파일을 지우고 끝낸다.
4. `fsync(임시 파일)` → 블롭이 이미 있으면 임시 파일 삭제, 없으면 `rename(tmp, blobs/xx/<hex>)` 후 `fsync(blobs/xx)`.
5. 트랜잭션: blobs upsert(ref_count+1) → files upsert(last_number+1, deleted_at_us NULL) → versions insert → 보관 한도 정리(§6)로 ref_count가 0이 된 블롭 행 삭제 → COMMIT.
6. COMMIT 뒤에 ref_count 0이 된 블롭 파일을 unlink하고 `signal_version_added`를 보낸다.
- 불변식: blobs 행이 있으면 파일이 있다(파일을 먼저 쓰고 행을 나중에 넣는다). 파일만 있고 행이 없는 것은 orphan이다(§7에서 정리).

### DB §6 보관 한도 (자동 정리)

| 한도 | 기본값 | 넘으면 |
|---|---|---|
| 경로별 버전 수 | 20 | 그 경로의 가장 오래된 버전부터 지운다. 최신 버전은 지우지 않는다 |
| 캡처 대상 파일 크기 | 8MiB | 버전을 만들지 않는다(패널은 "보관 한도 초과") |
| 블롭 합계 | 512MiB | 전체에서 가장 오래된 버전부터 지워 90%(약 460MiB) 아래로 내린다. 각 경로의 최신 버전과 삭제 표시된 파일의 최신 버전은 남긴다. 그래도 넘으면 새 캡처를 멈추고 DEGRADED(NO_SPACE) |
| 기준 스냅샷 | 파일 1MiB 이하, 루트당 2만 개·128MiB | 그 루트 순회를 멈춘다(나머지 파일은 첫 쓰기부터 버전이 생긴다) |
| 이벤트 행 | 20만 행, 30일 | 열 때와 1만 행 기록마다 오래된 것부터 지운다 |
| (R3) renames 행 | 5만 행 | 이벤트 행 정리 때 오래된 것부터 지운다. 지워지면 그 이름 사슬만 끊기고 버전은 남는다 |
| (R3) 체크포인트 | 루트당 100 | 만들 때 그 루트의 가장 오래된 것부터 지운다 |
| (R4) 디렉터리 스냅샷 | 루트당 20, 하나당 항목 2만·새 블롭 256MiB | 만들 때 그 루트의 가장 오래된 스냅샷을 지운다(항목 ref_count 내림). 하나당 한도를 넘으면 만들지 않는다(TOO_LARGE) |
| (R4) 블롭 합계와 스냅샷 | 512MiB에 포함 | 버전 정리는 스냅샷이 참조하는 블롭을 지우지 않는다(ref_count). 스냅샷 블롭만으로 넘으면 R2처럼 DEGRADED(NO_SPACE), 스냅샷은 자동으로 지우지 않는다 |

- 블롭 디스크 공간 부족(ENOSPC)은 그 캡처만 실패시키고 DEGRADED로 알린다. 사용자 파일에는 영향이 없다.

### DB §7 복구와 orphan 정리

열기 직후 his 스레드가 순서대로 한다(조회 요청은 이 작업 사이에 끼어 처리된다).
1. `tmp/` 안의 파일을 모두 지운다(이전 실행이 쓰다 만 블롭).
2. sessions에서 ended_at_us가 NULL인 행에 마지막 events 시각을 넣고, 이전 세션 끝부터 지금까지를 gaps(NOT_RUNNING)로 연다(첫 scan_root에서 닫는다).
3. 블롭 디렉터리를 걸어 blobs 행이 없는 파일(orphan)을 지운다. 이름이 64자 hex가 아닌 파일은 건드리지 않고 경고만 남긴다.
4. blobs 행이 있는데 파일이 없으면 그 블롭을 참조하는 versions와 blobs 행을 지우고 경고를 남긴다(외부에서 지운 경우).
5. ref_count를 versions에서 다시 세어 맞지 않으면 고친다. (R4) v3부터는 versions와 dir_snapshot_entries(sha256 NOT NULL) 참조 수의 합이다.
   (R4) 4단계에서 블롭 파일이 없으면 그 블롭을 참조하는 dir_snapshot_entries는 행을 지우지 않고 sha256을 NULL, stored를 0으로 바꾼다(복원 계획에서 UNRESTORABLE "보관 내용 사라짐").
6. 보관 한도 정리(§6).
- 이 순서는 어느 단계에서 다시 끊겨도 다음 열기에서 처음부터 다시 해도 안전하다(멱등).
- NFR-014: 캡처·이벤트 기록 중 프로세스를 강제 종료(SIGKILL)한 뒤 다시 열면 `PRAGMA integrity_check`가 ok이고, 위 불변식(행 있으면 파일 있음)이 성립하며, orphan이 남지 않아야 한다(TESTING §8).

### DB §8 제외 경로 (민감·소음)

`his::is_excluded`가 판단한다. 제외 경로는 버전을 만들지 않는다. 이벤트 행은 data_dir 아래만 기록하지 않는다(자기 쓰기 반복 방지).

| 종류 | 규칙 (경로 요소 또는 파일 이름, 바이트 비교) |
|---|---|
| 자기 데이터 | data_dir 아래 전체, `$XDG_DATA_HOME/Trash` 아래 전체 |
| 민감 디렉터리 | 경로 요소 `.ssh`, `.gnupg`, `.password-store`, `.pki`, `keyrings` |
| 민감 파일 | `.env`, `.env.*`, `.netrc`, `.pgpass`, `id_rsa*`, `id_ed25519*`, `id_ecdsa*`, `*.pem`, `*.key`, `*.p12`, `*.pfx`, `*.kdbx` |
| 소음 디렉터리 | 경로 요소 `.git`, `.hg`, `.svn`, `node_modules`, `__pycache__`, `.cache`, `.venv` |
| 임시 파일 | `.filescope-*`, `*.swp`, `*.swx`, `*~`, `.#*`, `.goutputstream-*`, `4913` |

- 목록 변경은 이 문서와 Coordinator 승인을 거친다. 사용자 설정으로 바꾸는 것(제외 경로 MON-024 등)은 R3 범위 밖이다(2026-11-30 R3 범위 결정).
- 파일 내용과 경로는 로그에 쓰지 않는다(ENGINEERING 오류 §3). 블롭은 사용자 홈 안 0700 디렉터리에만 있다.

### DB §9 스키마 v2 (R3)

HIS-015(이름 추적)와 HIS-006(체크포인트)을 위한 추가다. v1 테이블과 열은 그대로 두고 더하기만 한다. 결정 근거는 ADR-0010 결정 5.

```sql
-- v1 → v2 (BEGIN IMMEDIATE 한 트랜잭션, 끝에 PRAGMA user_version = 2)
CREATE TABLE renames(
  id INTEGER PRIMARY KEY,
  at_us INTEGER NOT NULL,         -- 이벤트 observed_at_us
  from_path BLOB NOT NULL,
  to_path BLOB NOT NULL,
  is_dir INTEGER NOT NULL
);
CREATE INDEX renames_to ON renames(to_path, at_us);
CREATE INDEX renames_from ON renames(from_path, at_us);

ALTER TABLE files ADD COLUMN moved_to BLOB;  -- 이름 변경으로 사라진 경로면 새 경로, 그 외 NULL

CREATE TABLE checkpoints(
  id INTEGER PRIMARY KEY,
  created_at_us INTEGER NOT NULL,
  root BLOB NOT NULL,
  label BLOB NOT NULL             -- UTF-8, 1~200바이트
);
CREATE INDEX checkpoints_root ON checkpoints(root, created_at_us);

-- 기존 이벤트에서 이름 변경 기록을 채운다 (kind 7 RENAME, 8 MOVE: core::EventKind 값)
INSERT INTO renames(at_us, from_path, to_path, is_dir)
  SELECT observed_at_us, old_path, path, is_dir FROM events
  WHERE kind IN (7, 8) AND old_path IS NOT NULL ORDER BY id;
```
- 채우기 단계에서 old_path가 제외 경로(DB §8)인 행은 넣지 않는다(편집기 임시 파일 → 원래 이름 저장이 사슬을 만들지 않게). SQL만으로 거르기 어려우면 같은 트랜잭션 안에서 행을 읽어 `is_excluded`로 거른 뒤 넣는다. 기존 files 행의 moved_to는 채우지 않는다(NULL).
- 이후 기록 규칙은 이벤트 §10의 R3 항목이다. renames 행은 고치지 않고 정리(DB §6)로만 지운다.
- 접두사 조회(디렉터리 이름 변경으로 이전 경로 만들기, HIS-003 subtree)는 §3과 같은 바이트 범위 비교를 쓴다.
- 강제 종료 안전: migration은 한 트랜잭션이라 중간에 끊기면 v1 그대로 남고 다음 열기에서 다시 한다. NFR-014 검증(TESTING §8)에 migration 도중 SIGKILL 사례를 더한다(TESTING §9).
- v2 DB를 R2 앱이 열면 user_version 2 > 1이라 NOT_SUPPORTED로 이력이 꺼진다(DB §4 규칙). 되돌리기는 지원하지 않는다.

### DB §10 스키마 v3 (R4)

HIS-013/014(디렉터리 스냅샷·복원)를 위한 추가다. v1·v2 테이블과 열은 그대로 두고 더하기만 한다. 결정 근거는 ADR-0011 결정 3.

```sql
-- v2 → v3 (BEGIN IMMEDIATE 한 트랜잭션, 끝에 PRAGMA user_version = 3)
CREATE TABLE dir_snapshots(
  id INTEGER PRIMARY KEY,
  created_at_us INTEGER NOT NULL,
  root BLOB NOT NULL,             -- 절대 경로
  label BLOB NOT NULL,            -- UTF-8, 1~200바이트
  files INTEGER NOT NULL,         -- 내용을 보관한 정규 파일 수
  dirs INTEGER NOT NULL,
  not_stored INTEGER NOT NULL,
  total_bytes INTEGER NOT NULL
);
CREATE INDEX dir_snapshots_root ON dir_snapshots(root, created_at_us);

CREATE TABLE dir_snapshot_entries(
  snapshot_id INTEGER NOT NULL REFERENCES dir_snapshots(id),
  rel_path BLOB NOT NULL,         -- root 기준 상대 경로(원본 바이트, '/' 구분, 앞에 '/' 없음)
  type INTEGER NOT NULL,          -- core::FileType 값 (0 REGULAR, 1 DIRECTORY, 2 SYMLINK, 3 OTHER)
  size INTEGER NOT NULL,          -- 정규 파일 st_size, 그 외 0
  mtime_ns INTEGER NOT NULL,
  mode INTEGER NOT NULL,          -- st_mode 권한 비트(07777)
  stored INTEGER NOT NULL,        -- 1: 내용(정규 파일) 또는 존재(디렉터리)를 복원할 수 있음, 0: 보관 안 됨(인터페이스 §8 R4 추가)
  sha256 BLOB REFERENCES blobs(sha256), -- 정규 파일이고 stored = 1일 때만, 그 외 NULL
  PRIMARY KEY(snapshot_id, rel_path)
) WITHOUT ROWID;
CREATE INDEX dir_snapshot_entries_blob ON dir_snapshot_entries(sha256) WHERE sha256 IS NOT NULL;
```
- `ON DELETE CASCADE`를 쓰지 않는다. 스냅샷 삭제는 한 트랜잭션에서 항목의 sha256마다 blobs.ref_count를 내리고 → 항목 행 → 스냅샷 행 순서로 지운 뒤, ref_count가 0이 된 블롭은 R2 §5 6단계처럼 COMMIT 뒤에 파일을 지운다.
- 만들기 순서: 순회하며 블롭 파일을 먼저 쓰고(DB §5 1~4단계, 같은 내용은 이미 있는 블롭 재사용) 마지막에 한 트랜잭션으로 blobs upsert(ref_count + 항목 수) → dir_snapshots → dir_snapshot_entries → 루트당 20개 정리. 불변식(행이 있으면 블롭 파일이 있다)은 R2와 같다. 끊기면 이번에 쓴 블롭은 orphan으로 남았다가 다음 열기에서 지워진다(§7 3단계).
- 쓰지 않는 열·표: 이벤트·버전·renames·checkpoints는 바뀌지 않는다. 스냅샷은 타임라인(HIS-002/003)에 항목으로 넣지 않는다(목록은 따로 조회).
- 강제 종료 안전: migration은 한 트랜잭션이라 끊기면 v2 그대로 남고 다음 열기에서 다시 한다. NFR-014 검증에 v2→v3 migration 도중 SIGKILL 사례와 스냅샷 만들기 도중 SIGKILL 사례를 더한다(TESTING §10).
- v3 DB를 R3 앱이 열면 user_version 3 > 2라 NOT_SUPPORTED로 이력이 꺼진다(DB §4). 되돌리기는 지원하지 않는다.

### DB §11 색인 DB (index.db, R4)

SRC-013/014/015. search::Index가 단독으로 연다. his DB와 다른 파일이고 서로 열지 않는다(ADR-0011 결정 2).

```
$XDG_DATA_HOME/filescope/          0700 (his와 같은 디렉터리, 같은 소유자·권한 규칙)
  index.db, index.db-wal, index.db-shm   0600
```

```sql
-- PRAGMA user_version = 1 (index 스키마 버전. his 버전과 무관)
CREATE TABLE roots(
  id INTEGER PRIMARY KEY,
  path BLOB NOT NULL UNIQUE,      -- 색인 루트 절대 경로
  added_at_us INTEGER NOT NULL,
  last_scan_us INTEGER,           -- 마지막 전체·재탐색 완료, 없으면 NULL
  limited INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE docs(
  id INTEGER PRIMARY KEY,         -- docs_fts rowid와 같다
  root_id INTEGER NOT NULL REFERENCES roots(id),
  path BLOB NOT NULL UNIQUE,
  name_fold TEXT NOT NULL,        -- 표시 이름(Glib::filename_display_name)을 casefold한 UTF-8
  ext TEXT NOT NULL,              -- 확장자 casefold(R2 search 확장자 규칙), 없으면 ''
  type INTEGER NOT NULL,          -- core::FileType 값
  size INTEGER NOT NULL,
  mtime_ns INTEGER NOT NULL,
  hidden INTEGER NOT NULL,        -- 경로 요소 중 '.'으로 시작하는 것이 있음
  body_state INTEGER NOT NULL     -- 0 본문 있음, 1 텍스트 아님, 2 크기 초과, 3 합계 한도, 4 읽기 실패, 5 해당 없음(정규 파일 아님)
);
CREATE INDEX docs_root ON docs(root_id);
CREATE VIRTUAL TABLE docs_fts USING fts5(body, tokenize = 'trigram case_sensitive 0');
```
- 연결·PRAGMA는 DB §2와 같다(WAL, synchronous=NORMAL, busy_timeout 2000, 값은 bind로만, 경로는 BLOB). 단일 writer는 색인 스레드다.
- 본문은 `docs_fts`의 rowid = docs.id 행에만 있다. 항목 삭제는 같은 트랜잭션에서 docs와 docs_fts 행을 함께 지운다. 디렉터리 아래 전체 삭제는 DB §3과 같은 바이트 범위 비교로 docs.id를 골라 지운다.
- 열기: 파일이 없으면 만들고 위 스키마를 한 트랜잭션으로 넣는다. user_version이 1이 아니거나, `PRAGMA quick_check`가 ok가 아니거나, 손상 오류면 index.db·-wal·-shm을 지우고 새로 만든다(이력 DB와 달리 보관하지 않는다). FTS5·trigram이 없으면 `CREATE VIRTUAL TABLE`이 실패하고 open은 NOT_SUPPORTED이며 파일을 남기지 않는다.
- 크기: 본문 합계는 docs의 body_state = 0 행 size 합으로 센다(실제 DB 파일은 trigram 색인 때문에 본문의 몇 배일 수 있다, 미결 E-19). 종료 때 `wal_checkpoint(TRUNCATE)`. VACUUM은 하지 않는다(remove_root 뒤 파일이 줄지 않는다).
- 제외 경로는 색인하지 않는다(인터페이스 §10 R4 추가 `is_index_excluded`, DB §8 표와 같음). data_dir 아래는 항상 제외다(자기 쓰기 반복 방지).
