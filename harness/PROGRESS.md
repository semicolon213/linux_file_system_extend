# 진행 상태

Coordinator가 갱신한다. 작업별 ID, 담당, 기준 SHA, 상태, 차단 사유, QA 증거를 기록한다. 작업 상세 상태는 harness/TASKS.md 상태 요약.

## 1. 현재 상태 (2026-12-01)

| 단계 | 상태 |
|---|---|
| 요구사항·설계 계약 | R1 계약 승인(ARCH-001, 8615d98). 사용자 결정 U-1~U-9 기록 완료(§3 결정 기록). C++17 + gtkmm-3.0 판으로 갱신(ADR-0007 승인, ADR-0008 제안, 2026-11-24) |
| 디자인 (메인 창, 트레이) | APPROVED (사용자 확정, 커밋 6d621d5). 루트 PRODUCT.md·DESIGN.md, docs/design/prototype. 언어 변경과 무관하게 유효 |
| 빌드·테스트 하네스 | R0-002 C++ 전환 APPROVED (b7ca5d3) |
| R0-002, R1-T01~T07 | APPROVED (R1 묶음 QA PASS, 8c469a9, docs/qa/r1-qa-report.md). 실제 Ubuntu 수동 검증(보고서 끝 체크리스트 15항목)은 사용자 수행 대기 |
| R2 계약 | 승인 (2026-11-25, Coordinator, ad49d0b): DESIGN R2 추가·DB 스키마, ARCHITECTURE R2 모듈, ADR-0009(제안), TESTING §8, TASKS R2-T00~T11. |
| R2 작업 | R2-T00~T11·F01 R2 묶음 QA PASS(3e49268). R2-F02(N1) 병합·해소 확인. 수동 점검 1차 결함 R2-F03~F05 병합(d52523e, VERIFY). APPROVED는 사용자 실제 Ubuntu 수동 점검(docs/qa/r2-qa-report.md 끝 1~30항목) 뒤 |
| R3 계약 | 승인 (2026-11-30, Coordinator, 사용자 결정 "R3 범위"): PRD §3, ARCHITECTURE R3 모듈(disk·pre·dev)·§6, DESIGN R3 추가·§12~§14·DB §9 v2, ADR-0010, TESTING §9, TASKS R3-T00~T12 |
| R3 작업 | R3-T00~T08 READY(T05는 T00 뒤, T06~T08은 T01 뒤). R3-T09~T11 WAITING(루트 DESIGN.md R3 화면 시안 승인 필요). R3-T12 BACKLOG(선택) |
| R4 계약 | 승인 (2026-12-01, Coordinator, 사용자 추천안 위임 "R4 범위"): PRD §3, ARCHITECTURE(automation·arc·search SQLite·선택 의존성), DESIGN R4 추가·§15·§16·DB §10 v3·§11 index.db, ADR-0011, TESTING §10, TASKS R4-T00~T13, 루트 DESIGN.md R4 화면(추천안 채택) |
| R4 작업 | R4-A: R4-T00~T05 READY(T01·T05는 T00 뒤 병합), R4-T06·T07 BLOCKED(선행 모듈). R4-B: R4-T10~T13 BLOCKED(사용자 패키지 설치). R3-T12는 R4-B로 대체 |
| R5~ | PLANNED (백업 BACK, 나머지 AUTO, 압축 해제·생성, GStreamer) |

### 이력

- 2026-11-24: 제품 맥락(PRODUCT.md)과 메인 창·트레이 디자인 확정. ADR-0001 승인. R0-001은 개발 패키지 미설치로 BLOCKED 등록(98cc49b) → READY, Codex 배정(6a0c810) → VERIFY(121ef2f, cec5a7f).
- 2026-11-24: ARCH-001 계약 제안(8615d98)과 승인, R1-T01 배정(6c680c3). 사용자 결정 기록(7a8a406), 변경량 1분봉 추가(64ad2b4~6f64a98), E-7·E-9 결정(48cb551).
- 2026-11-24: R1-T01(1de4d68), R1-T05(47f8824), R1-T02(49daab4) 병합.
- 2026-11-24: 문서를 핵심 문서 체계로 통합(AGENTS.md 목차, docs/ 6개, harness/ 4개). 옛 문서 이름 대응은 docs/ARCHITECTURE.md §8.
- 2026-11-24: 구현 언어를 C++17 + gtkmm-3.0으로 전환(사용자 결정, 수업 요구사항). ADR-0007·0008, docs/DESIGN.md 인터페이스 C++ 판, ARCHITECTURE·ENGINEERING·TESTING 갱신. 작업 재편: R0-002 신설(BLOCKED, gtkmm 설치 대기), R1-T01/T02/T05는 C++ 포팅, R1-T03/T04/T07의 C 시도는 중단·폐기 후 BACKLOG.
- 2026-11-24: C++ 판 R0-002, R1-T01/T02/T05/T07 병합(VERIFY). R1-T04 mon 병합(4cc1116, 병합 후 build/test/integration/format-check/lint/architecture/asan/ubsan 0; tsan은 nav 테스트 1회 GLib 내부 경합 보고 후 3회 재실행 모두 0, E-10).
- 2026-11-24: R1-T03 fs 병합(74eb5ae, 작업자 보고는 tsan의 nav 간헐 실패(E-10)로 failed, 병합 후 Coordinator 재실행 게이트 0·tsan 5회 0). R1-T06 ui 착수, E-10 수정 작업 병행.
- 2026-11-25: Codex 모델 gpt-6.2-sol 전환(사용자). R1-FIX-01 tsan 안정화 병합(7252b74), 병합 후 게이트 0·tsan 10회 0.
- 2026-11-25: R1-T06 ui 병합(a148ce3, fast-forward). GUI LSan의 fontconfig 종료 시 캐시 보고는 최소 GTK 창에서도 재현되어 scripts/lsan.supp에 leak:libfontconfig.so.1 승인(Coordinator). 병합 후 make verify 0. R1 구현 완료, 묶음 QA 착수.
- 2026-11-25: R1 묶음 독립 QA(a8d89fa) FAIL. 게이트는 모두 0. F1 Critical: EXDEV 이동 폴백이 복사 실패 원본까지 삭제(데이터 손실, fs.cpp:437-443·522-526). F2: lsan.supp GLib 패턴이 프로젝트 누수를 가림. F3: R1-T06 UI 동작 테스트·수동 검증 기록 없음. F4 재귀 TOCTOU, F5 OVERWRITE 이동 대상 선삭제, F6 tsan 억제 범위, F7 job 종료 UAF 가능성, F8 화면(빈 띠 60px, 1분봉 축 라벨 겹침, 0건 dim). 수정 배정: R1-FIX-02(fs·job·억제), R1-FIX-03(UI 테스트·화면). 세션 집계 0건 dim은 메인 창에도 적용(Coordinator 결정). 실제 Ubuntu 수동 검증은 사용자 환경 필요.
- 2026-11-25: R1-FIX-03(791367c, UI 동작 테스트 make ui-interaction 12묶음, F8 화면, UI 누수) 병합. R1-FIX-02 첫 제출(9aefa0d)은 디버그 심볼 GLib 전제로 기본 환경 tsan 10/10 실패라 반려, 재제출(8388c6c: nav 완료를 GTask 밖으로, tsan.supp는 race:^g_queue_pop_tail$ 하나, lsan.supp는 fontconfig만) 병합. 병합 후 verify·integration·stress·benchmark·ui-interaction 0, 기본 GLib tsan 10회 0. E-10 억제 범위 축소로 F2·F6 해소. e2e 간헐 실패(빈 smoke 출력)와 취소 문구 덮어쓰기는 FIX-03 후속.
- 2026-11-25: R1-FIX-03 후속(1408171: e2e 전용 D-Bus로 간헐 실패 해소, 실패 단계·stderr 출력, 미감시 띠와 취소 결과 띠 동시 표시) 병합. 병합 후 make verify 3회 0, ui-interaction 0. R1 재QA 착수.
- 2026-11-25: R1 재QA PASS(8c469a9). F1~F8 해소 재현 확인. 새 발견 Low: N1 copy+OVERWRITE 디렉터리 대상 선삭제(fs.cpp:473), N2 EXDEV 이동 후 원본 검사가 최상위만(fs.cpp:614-623), N3 목록 사전순 정렬 → R2 착수 전 정리 작업으로 배정 예정. R0-002·R1 APPROVED.
- 2026-11-25: R2 범위 사용자 결정(§3 결정 기록 "R2 범위"). R2 계약 제안: DESIGN 인터페이스 §3·§4·§7 R2 추가와 §8 his·§9 diff·§10 search·§11 trash, 이벤트 §10 이력 연결, DB 스키마 확정안, ARCHITECTURE R2 모듈, ADR-0009(제안), TESTING §8, ENGINEERING 보안 §6, PRD 릴리스 줄. 작업 R2-T00~T11 등록(N1~N3은 R2-T00). 패키지 확인: libsqlite3-dev 3.45.1, libayatana-appindicator3-dev 0.5.93 설치됨(WSL Ubuntu-24.04, dpkg -s).
- 2026-11-25: R2 계약·ADR-0009 승인(Coordinator). U-10 사용자 결정: 시안 없는 R2 화면(검색 결과, 휴지통 목록, 버전 목록, 미리보기·저장 충돌, 이력 끔)은 Impeccable로 시안을 먼저 확정한 뒤 구현. U-11 사용자 결정: 머리줄 칸은 시안대로 "이 폴더에서 검색", 주소 입력은 Ctrl+L·경로 표시줄 편집으로 이동. R2-T00·T01 Codex 착수.
- 2026-11-25: U-10 R2 화면 시안 확정(사용자 승인): docs/design/prototype/r2-screens.html, 루트 DESIGN.md "R2 화면" 절.
- 2026-11-25: R2-T01(4849475), R2-T00(7e980f5), R2-T06(82a7c77) 병합. 병합 상태 게이트 직접 재실행: verify·integration·stress·ui-interaction 0, tsan 10/10(배포판 GLib). 컴파일러 GCC(g++) 고정 결정(사용자): ENGINEERING 빌드 절, CMakePresets 고정은 다음 빌드 파일 작업에서.
- 2026-11-25: R2-T08(51cac30), R2-T02(e81de30), R2-T03(35111c2), R2-T04(a0a85b1) 병합. 병합 상태 게이트 직접 재실행: verify·integration·stress·ui-interaction 0, tsan 10/10. G8 his 기록 부하 수치는 TESTING §5. ADR-0009 블롭 경로 예시를 DESIGN DB §1에 맞춤. 미실행: 타 UID 권한 검사(R2-T04), 기준 스냅샷 2만 파일(R2-T05). Orca run을 run_b93fd9e78a9c로 새로 만듦.
- 2026-11-25: R2-T07(264d259), R2-T05(74fcebe) 병합. 병합 상태 게이트 직접 재실행(각각): verify·integration·stress·benchmark·ui-interaction 0, tsan 10/10. HIS-011 수용 조건을 DB §5.3 중복 생략에 맞춤(37a152b). 미검증: gedit·VS Code 실제 저장의 자동 버전(R2 QA·수동 점검 대상). TASKS 요약 표 R2 상태 갱신.
- 2026-11-25: R2-T09(38c4cad) 병합. 병합 상태 게이트 직접 재실행: verify·integration·stress·benchmark·ui-interaction 0, tsan 10/10. 작업자 보고: GUI TSan(앱 실행) 종료 1, 배포판 GLib gdbus 스레드 malloc/free 경쟁이 기준 2a81905에서도 재현(억제 미추가, QA 기록 대상). 한글 글꼴 데스크톱 시각 확인 미실행.
- 2026-11-25: R2-T10(cde40b1) 병합. 병합 상태 게이트 직접 재실행: verify·integration·stress·benchmark·ui-interaction 0, tsan 10/10. 작업자 보고: test_his_versions /his/versions/shutdown 간헐 실패(약 1/33, 기준 17411e6 재현) → R2-F01 등록(GCC preset 고정 포함). 실제 GNOME 트레이·Wayland/X11 위치 확인과 GUI TSan(GLib gdbus 보고) NOT_RUN.
- 2026-11-26: R2-F01(f6b1cd2: his 종료 테스트 수정, CMakePresets g++ 고정), R2-T11(c08cce1) 병합. 병합 상태 게이트 직접 재실행(각각): verify·integration·stress·benchmark·ui-interaction 0, tsan 10/10. 루트 DESIGN.md 검색 진행 띠를 search 계약(진행 중 찾은 수만, 완료 시 폴더·접근 불가 수)에 맞춤. 작업자 보고 위험: 트레이 호스트 없는 Wayland ASan에서 libayatana-appindicator 읽기 오류(기준 재현) → R2 QA 판정 대상. R2 묶음 독립 QA 착수.
- 2026-11-26: R2 묶음 독립 QA PASS(a5ed03f, 보고서 3e49268). 게이트 전부 0, tsan 10/10, shutdown 200회 0 실패, 기준 스냅샷 2만 파일 34.3초·조회 1.75ms. 발견: N1 Medium(트레이 호스트 없을 때 libayatana-appindicator 범위 밖 읽기, ASan 10/10 크래시, 일반 빌드 0/20) → R2-F02 배정. N2 Low(기준 스냅샷 순회가 EACCES 외 오류에 조용히 종료, 데이터 손실 없음) → R3 후보로 수용. GUI TSan 보고는 R1부터 있던 시스템 라이브러리 보고로 판정(회귀 아님).
- 2026-11-26: R2-F02(a12201c) 병합: 트레이 아이콘을 svg 절대 경로로 넘기고 아이콘 테마 경로 API를 쓰지 않음. Coordinator 직접 검증(coord/asan-tray.sh): 트레이 호스트 없는 ASan 실행 수정 전 Wayland·X11 3/3 → 수정 후 각 0/10. 1차(set_icon_theme_path)는 10/10 재현. 병합 상태 게이트: verify·integration·stress·benchmark·ui-interaction 0, tsan 10/10. Codex 보안 필터가 라이브러리 메모리 오류 분석을 막아 첫 작업자를 중단하고 지시를 API 교체로 좁혀 재배정함. 실제 GNOME 패널 아이콘 표시는 수동 점검 대상.
- 2026-11-26: 사용자 VMware Ubuntu(새 LTS, GCC 15.2, libayatana-appindicator3 0.5.94) 수동 점검 1차: 묶음 2(이력)·3(트레이)·4(트레이 없음 크래시)·10~12·15·16~29·검색·저장 충돌 통과. 발견: 새 Ubuntu 빌드 실패(deprecated -Werror), 홈 감시 시 이력 폴더 자기 감지 루프, 메뉴·감시 해제 없음, 둘 다 유지 (2) 시작, 덮어쓰기 추가 확인 없음, /tmp 휴지통 실패 무표시, 미감시 폴더 미갱신, 큰 복사 취소 불가. 사용자 결정: 이벤트 로그·세션 집계는 현재 폴더 기준, 파일 메뉴는 우클릭·별도 버튼, 둘 다 유지는 (1)부터. R2-F03·F04·F05 등록.
- 2026-11-27: R2-F03(6b9f39a, tray 호출 구간 deprecated 국소 억제), R2-F04(ce62d5c, 이력 폴더 이벤트 제외·현재 폴더 기준 로그·집계·우클릭 메뉴·새로 만들기 버튼), R2-F05(ebfe104, 취소 원인: 완료 토스트가 취소 버튼 클릭을 가로챔; 덮어쓰기 2단계, 홈 휴지통 외 장치 사전 실패와 [영구 삭제], 대기 N개, 미감시 폴더 Gio 모니터 갱신, (1)부터 번호, 감시 중지 3곳, 트레이 "감시 경로 없음" 상태) 병합. F03·F04 병합 상태 tsan 1/10 실패는 병렬 작업자 부하 중 발생, 단독 20회 0/20. 최종 d52523e 게이트: verify·integration·stress·benchmark·ui-interaction 0, tsan 10/10. README 재작성. 남은 것: 사용자 VM 재빌드·재점검(9·휴지통·미리보기 비 UTF-8 문구·13·14), F03~F05 독립 QA는 R2 APPROVED 전 묶음으로.
- 2026-11-27: F03~F05 묶음 QA FAIL(Major: 미감시 폴더 외부 변경 때마다 스크롤이 맨 위로 튐; Minor: 하위 폴더에서 감시 중지 시 상위 루트 전체 해제(사용자 결정 대기), 일시 정지 폴더 자동 갱신 없음(보류)). R2-F06(3177336, db18279) 병합: 스크롤·커서·선택 보존. 첫 병합 뒤 ui-interaction의 휴지통 실패 테스트가 실패했는데, 원인은 띠가 다 펼쳐지기 전 클릭(테스트 타이밍, 12회 중 7회)이어서 대기를 추가했다. 병합 후 verify 0, ui-interaction 3/3 0. F06 기준 QA 재요청 예정.
- 2026-12-01: R2-F07(7f235be, 하위 폴더 감시 중지 확인 창) 병합. R3-T00~T08 병합(75dd939, 3787a2f, f0d5fda, d1ebd2b, da436bc, 2975fde, a82c0a7, 04f2be0, 1227c6e). 계약 정정: g_pattern_spec_match, 검색 내용 상한 4 MiB 고정, 타임라인 (시각, TimelineId) 커서, dev는 GSubprocess 대신 posix_spawnp(GLib 자식 감시 TSan 경합). 18f059b 묶음 게이트: verify·integration·stress·benchmark 0, tsan 10/10, ui-interaction 실패(queued-cancel 선택이 미감시 폴더 백그라운드 재적재와 겹쳐 풀림, R3-F01로 T09 뒤 수정). /run/user tmpfs(791M)가 작업자 잔여물로 차서 게이트가 실패한 적 있음, 정리함. R3-T09 착수.
- 2026-12-01: R3 독립 QA 1차 FAIL(UI 테스트 2건, Medium 2·Low 3) → R3-F03·F04 수정, F6·F7은 R4-T04·T02에 포함. F04 재QA PASS(d3c7ed9), 조용한 환경 ui-interaction 3/3 0, verify 0, tsan 5/5. R3 APPROVED. 부하가 높을 때 his 기준 벤치(90s)·statvfs 비교·UI 타이밍 테스트가 흔들림을 확인함(statvfs는 R4-T04에서 허용 오차로 수정). R4 계약(7ebdfee) 확정, R4-T00·T01·T02·T03·T05·T10 병합.
- 2026-12-02: R4-T04·T06·T07·T11·T12·T13 병합. R4 독립 QA PASS(b78970e): lint·verify 구성·minimal·integration·stress·benchmark 0, ui-interaction 3/3, tsan 5/5. R4 APPROVED. Low 2건(스냅샷 G8 측정이 -m perf 전용, make minimal에 선택 기능 없음 UI 검사 미포함)은 R4-F01. 알려진 비결함: libayatana 96바이트 누수, GUI TSan의 GLib/Pango/Cairo 보고. 긴 묶음 검사가 메모리 부족으로 두 번 강제 종료됨 → 게이트를 나눠 실행.
- 2026-12-02: 사용자 VM(Ubuntu, GCC 15.2, GLib 2.88, VTE 0.80+) 빌드 실패 2건 수정: his/store.cpp dangling-pointer 오탐 회피(a2bfc81), VTE termprop API 분기와 -Wno-error=deprecated-declarations(b647875, deprecated 경고는 표시하되 빌드는 멈추지 않음, 나머지 -Werror 유지). VTE 0.80.3/0.84.0·GLib 2.88 헤더와 GCC 15.2로 terminal_panel.cpp 무진단 컴파일 확인. 수동 점검표 C:/Users/khk21/Documents/FileScope_수동점검표.txt(88항목) 전달.
- 2026-11-30: R3 범위 사용자 결정(권장안 채택, §3 결정 기록 "R3 범위"). R3 계약 확정: PRD §3, ARCHITECTURE(disk·pre·dev 모듈·빌드 타깃·스레드·§6 의존성), DESIGN(인터페이스 §7~§11 R3 추가, §12 disk·§13 pre·§14 dev, 이벤트 §10, 스레드·메모리·데이터 모델 R3, DB §9 v2), ADR-0010, TESTING §9, ENGINEERING 의존성(libgit2 → git CLI). 작업 R3-T00~T12 등록. R2 QA N2는 R3-T00으로 수용. R3 화면은 루트 DESIGN.md 시안이 없어 R3-T09~T11은 WAITING.
- 2026-12-01: R4 범위 사용자 결정(마감 2026-12-08까지 계속, 결정을 추천안에 위임, §3 결정 기록 "R4 범위"). R4 계약 확정: PRD §3, ARCHITECTURE(automation·arc(선택) 모듈, search의 SQLite 허용, 선택 의존성 INTERFACE 타깃, 스레드, §6), DESIGN(인터페이스 §7·§8·§10·§11·§12 R4 추가, §15 automation, §16 arc, 이벤트 §10, 스레드·메모리·데이터 모델 R4, DB §10 v3·§11 index.db), ADR-0011, TESTING §10, ENGINEERING 의존성, TASKS R4-T00~T13, 루트 DESIGN.md R4 화면(Coordinator가 사용자 위임으로 추천안 채택). R4-A 모듈 작업 R4-T00~T05 READY, ui R4-T06·T07 BLOCKED(선행 모듈), R4-B R4-T10~T13 BLOCKED(패키지 설치). R3-T12는 R4-B로 대체.

## 2. 요구사항 추적표

아래는 계획 항목이며 구현 또는 테스트 통과를 의미하지 않는다. 테스트 계획의 세부 Given/When/Then은 작업 지시서(harness/TASKS.md)가 정본이고, TC ID는 docs/TESTING.md §7를 따른다.

작업: R1-T01 core(002), R1-T02 job(003), R1-T03 fs(004), R1-T04 mon(005), R1-T05 nav(006), R1-T06 ui(007), R1-T07 dash(008).

### R1 P0

| 요구사항 | 작업 | 테스트 계획 | 상태 |
|---|---|---|---|
| NAV-001 | R1-T05, R1-T06 | TC-NAV-001: list_dir 항목·링크·권한 오류·취소, 화면 이동 | PLANNED |
| NAV-002 | R1-T05, R1-T06 | TC-NAV-002: 이력 back/forward/상한, Alt+←/→/↑ | PLANNED |
| NAV-003 | R1-T05, R1-T06 | TC-NAV-003: breadcrumb 분해, 비 UTF-8 보존, 클릭 이동 | PLANNED |
| NAV-004 | R1-T05, R1-T06 | TC-NAV-004: 디렉터리 후보 이름순·상한 (화면은 U-6) | PLANNED |
| NAV-005 | R1-T05, R1-T06 | TC-NAV-005: HOME 임시 경로 | PLANNED |
| NAV-006 | R1-T06 | TC-NAV-006: 탭별 독립 이력 | PLANNED |
| NAV-010 | R1-T05, R1-T06 | TC-NAV-010: 저장·재로드·중복·깨진 파일 | PLANNED |
| NAV-013 | R1-T05, R1-T06 | TC-NAV-013: dirs_only, 비동기 펼치기 | PLANNED |
| NAV-014 | R1-T05, R1-T06 | TC-NAV-014: show_hidden 토글 | PLANNED |
| FS-001 | R1-T03, R1-T06 | TC-FS-001: 생성·중복·권한 오류·잘못된 이름 | PLANNED |
| FS-002 | R1-T03, R1-T06 | TC-FS-002: 폴더 생성·중복 | PLANNED |
| FS-003 | R1-T06 | TC-FS-003: 기본 앱 실행 요청(argv, shell 없음) | PLANNED |
| FS-004 | R1-T03 | TC-FS-004: 읽기, 4MiB 한도 | PLANNED |
| FS-005 | R1-T03, R1-T06 | TC-FS-005: stamp 충돌(E07), 원자 저장, 모드 유지 | PLANNED |
| FS-006 | R1-T03, R1-T06 | TC-FS-006: 임시 XDG 휴지통, 미지원 시 자동 영구 삭제 없음 | PLANNED |
| FS-007 | R1-T03, R1-T06 | TC-FS-007: CONFIRMED 없으면 거부, 확인 후 삭제 | PLANNED |
| FS-008 | R1-T03, R1-T06 | TC-FS-008: NOREPLACE 충돌 | PLANNED |
| FS-009 | R1-T03, R1-T06 | TC-FS-009: 트리 복사, 링크·FIFO, 취소 정리(E06) | PLANNED |
| FS-010 | R1-T03, R1-T06 | TC-FS-010: 같은 장치 rename, EXDEV 폴백, 자기 하위 거부 | PLANNED |
| FS-011 | R1-T06 | TC-FS-011: 잘라내기 후 붙여넣기 = 이동 | PLANNED |
| FS-012 | R1-T03, R1-T06 | TC-FS-012: 붙여넣기 = 복사/이동 제출 | PLANNED |
| FS-013 | R1-T06 | TC-FS-013: 다중 선택 일괄 작업 | PLANNED |
| FS-014 | R1-T03, R1-T06 | TC-FS-014: 일괄 삭제 부분 실패(PARTIAL) | PLANNED |
| FS-018 | R1-T03, R1-T06 | TC-FS-018: FAIL/SKIP/KEEP_BOTH/OVERWRITE | PLANNED |
| MON-001 | R1-T04 | TC-MON-001: CREATE (E01) | PLANNED |
| MON-002 | R1-T04 | TC-MON-002: DELETE (E01) | PLANNED |
| MON-003 | R1-T04 | TC-MON-003: MODIFY (E01) | PLANNED |
| MON-006 | R1-T04 | TC-MON-006: CLOSE_WRITE, stat size | PLANNED |
| MON-008 | R1-T04 | TC-MON-008: 밖으로 이동 → MOVED_OUT | PLANNED |
| MON-009 | R1-T04 | TC-MON-009: 안으로 이동 → MOVED_IN | PLANNED |
| MON-010 | R1-T04 | TC-MON-010: 같은 디렉터리 RENAME | PLANNED |
| MON-011 | R1-T04 | TC-MON-011: ATTRIB | PLANNED |
| MON-012 | R1-T04, R1-T06 | TC-MON-012: 루트 DELETE_SELF → STOPPED, stale 표시 | PLANNED |
| MON-013 | R1-T04 | TC-MON-013: 루트 MOVE_SELF → STOPPED | PLANNED |
| MON-014 | R1-T04 | TC-MON-014: UNMOUNT 정규화 단위 테스트(실제는 E-2) | PLANNED |
| MON-015 | R1-T04 | TC-MON-015: 합성 overflow → OVERFLOW 이벤트 | PLANNED |
| MON-016 | R1-T04 | TC-MON-016: IN_IGNORED registry 정리, 비노출 | PLANNED |
| MON-017 | R1-T04, R1-T06 | TC-MON-017: 외부 변경 → 목록 반영 2초 안, 지연 기록 | PLANNED |
| MON-018 | R1-T04 | TC-MON-018: 재귀 등록, 링크·마운트 경계 미추적 (E02) | PLANNED |
| MON-019 | R1-T04 | TC-MON-019: mkdir -p 직후 파일 CREATE(합성) | PLANNED |
| MON-020 | R1-T04 | TC-MON-020: 루트 2개 watch_id 구분 | PLANNED |
| MON-021 | R1-T04, R1-T06 | TC-MON-021: 등록·해제·겹침 거부, "감시 시작" 띠 | PLANNED |
| MON-027 | R1-T04 | TC-MON-027: 배치 내 MODIFY 병합, 순서 보존 | PLANNED |
| MON-028 | R1-T04 | TC-MON-028: cookie 짝·시간창 만료 | PLANNED |
| MON-029 | R1-T04, R1-T06 | TC-MON-029: gap → 재탐색 → RESYNC_DONE, 큐 포화 (E03) | PLANNED |
| JOB-001 | R1-T02 | TC-JOB-001: FIFO, 동시 1개 | PLANNED (C 구현은 C++ 포팅 대상, ADR-0007) |
| JOB-002 | R1-T02, R1-T06 | TC-JOB-002: 메인 루프 비차단, 실행 중 UI 입력(NFR-015) | PLANNED |
| JOB-003 | R1-T02, R1-T06 | TC-JOB-003: 10Hz 진행, indeterminate | PLANNED |
| JOB-008 | R1-T02, R1-T06 | TC-JOB-008: QUEUED/RUNNING 취소, 부분 결과 | PLANNED |
| SEC-001 | R1-T01, R1-T06 | TC-SEC-001: 권한 사전 점검은 권고, 실제 syscall 오류 표시 | PLANNED |
| SEC-002 | R1-T03, R1-T06 | TC-SEC-002: CONFIRMED 없는 위험 작업 거부 | PLANNED |
| SEC-003 | R1-T01, R1-T03 | TC-SEC-003: 보호 경로 거부(쓰기 시도 없음) | PLANNED |
| DASH-001 | R1-T07, R1-T06 | TC-DASH-001: 세션 집계·헤더 지표(최근 1분, 반영 지연 P95) | PLANNED |
| DASH-002 | R1-T04, R1-T07, R1-T06 | TC-DASH-002: 루트 크기 색인·size_delta/root_total 불변식(T04), 1분봉 시·고·저·종·거래량·링 버퍼(T07), 하단 패널 탭·새 창·키보드 툴팁(T06). P1을 사용자 결정으로 R1에 포함 | PLANNED |
| DASH-003 | R1-T06 | TC-DASH-003: 이벤트 로그 500행, 행 선택 시 목록 선택 | PLANNED |
| DASH-005 | R1-T06 | TC-DASH-005: 칩·경로 거르기가 원본을 바꾸지 않음 | PLANNED |

### R2 (데모 핵심, 2026-11-25 사용자 결정)

| 요구사항 | 작업 | 테스트 계획 | 상태 |
|---|---|---|---|
| HIS-001 | R2-T04, R2-T09 | TC-HIS-001: events·gaps 기록, 재열기 후 유지, 강제 종료 후 integrity_check(NFR-014), orphan 정리 | PLANNED |
| HIS-005 | R2-T04, R2-T05 | TC-HIS-005: 쓰기 완료·편집기 rename 저장 → 자동 버전, 300ms 합치기, 같은 내용 무시, 제외 경로, 기준 스냅샷, 보관 한도 | PLANNED |
| HIS-007 | R2-T03, R2-T04, R2-T09 | TC-HIS-007: 버전 내용 조회, 전체 이력에서 고른 버전과 최신 비교 | PLANNED |
| HIS-008 | R2-T03, R2-T09 | TC-HIS-008: Myers 줄 Diff 골든·성질 검사(md 포함), 패널 통합 줄 Diff | PLANNED |
| HIS-009 | R2-T03, R2-T09 | TC-HIS-009: 격자 이미지 비교 영역, 패널 나란히·겹쳐 밀기 | PLANNED |
| HIS-011 | R2-T02, R2-T05, R2-T09 | TC-HIS-011: CONFIRMED 필요, PRE_RESTORE 보관 후 install_file, 인라인 확인 | PLANNED |
| HIS-012 | R2-T02, R2-T05, R2-T09 | TC-HIS-012: 삭제 표시, 원래 경로 복구, 같은 이름 있으면 EXISTS, 버전 없으면 복구 불가(E09) | PLANNED |
| MON-022 | R2-T06, R2-T10 | TC-MON-022: PAUSED 전이, 일시 정지 중 이벤트 없음·색인 유지, 재개 후 총용량 일치, 트레이·요약 창 표시 | PLANNED |
| UI-012 | R2-T09 | TC-UI-012: 변경 내용 패널 토글, 재시작 후 유지 | PLANNED |
| 트레이·요약 창 (기능 ID 없음, PRODUCT.md) | R2-T10 | 메뉴 모델 단위 테스트, 요약 창 지표가 dash와 같음, 창 닫아도 감시 유지(연결 재현 또는 수동 검증, E-14) | PLANNED |
| SRC-001 | R2-T08, R2-T11 | TC-SRC-001: 이름 부분 일치(casefold), 숨김, 비 UTF-8 | PLANNED |
| SRC-003 | R2-T08, R2-T11 | TC-SRC-003: 재귀·비재귀, 링크 미추적, 접근 불가 기록, 취소 | PLANNED |
| SRC-004 | R2-T08, R2-T11 | TC-SRC-004: 확장자 거르기 | PLANNED |
| TRASH-001 | R2-T07, R2-T11 | TC-TRASH-001: 홈 휴지통(XDG_DATA_HOME/Trash) 읽기, 미지원 시 자동 영구 삭제 없음 | PLANNED |
| TRASH-002 | R2-T07, R2-T11 | TC-TRASH-002: 목록(원래 경로·삭제 시각·크기), info 없음·깨짐 처리 | PLANNED |
| TRASH-003 | R2-T07, R2-T11 | TC-TRASH-003: 원위치 복원, 충돌 EXISTS, 부모 없음 NOT_FOUND | PLANNED |
| TRASH-005 | R2-T02, R2-T07, R2-T11 | TC-TRASH-005: 비우기 CONFIRMED 필요 | PLANNED |
| TRASH-006 | R2-T02, R2-T07, R2-T11 | TC-TRASH-006: 선택 삭제 CONFIRMED 필요 | PLANNED |
| PRE-001 | R2-T11 | TC-PRE-001: 읽기 전용 미리보기, 4MiB 한도, 비 UTF-8 거부 | PLANNED |
| PRE-003 | R2-T11 (R1 FS-005 편집기 재사용) | TC-PRE-003: 저장, 외부 변경 충돌 선택(E07) | PLANNED |
| R1 QA N1~N3 | R2-T00 | copy OVERWRITE 대상 보존, EXDEV 원본 삭제는 복사한 항목만, 자연 순서 정렬 | PLANNED |

### R3 (새 패키지 없는 MVP, 2026-11-30 사용자 결정)

| 요구사항 | 작업 | 테스트 계획 | 상태 |
|---|---|---|---|
| R2 QA N2 | R3-T00 | 기준 스냅샷 순회 중 삭제·EIO·권한 000·링크 루프, SCAN_INCOMPLETE gap | PLANNED |
| SRC-002 | R3-T02, R3-T09 | TC-SRC-002: 진행 중 재시작 시 이전 취소 먼저, 300ms 입력 대기 1회 검색 | PLANNED |
| SRC-005 | R3-T02, R3-T09 | TC-SRC-005: casefold 내용 일치, NUL·비 UTF-8·4MiB 초과 건너뜀 수, FIFO 비차단 | PLANNED |
| SRC-006 | R3-T02, R3-T09 | TC-SRC-006: Glib::Regex 이름 일치, 잘못된 패턴 FAILED, 느린 패턴 종료 | PLANNED |
| SRC-007 | R3-T02, R3-T09 | TC-SRC-007: g_pattern_spec_match 이름 전체 일치(대소문자 무시) | PLANNED |
| SRC-008 | R3-T02, R3-T09 | TC-SRC-008: 크기 범위(포함), 정규 파일만, min > max FAILED | PLANNED |
| SRC-009 | R3-T02, R3-T09 | TC-SRC-009: mtime 범위(after 포함, before 제외) | PLANNED |
| SRC-012 | R3-T02, R3-T09 | TC-SRC-012: 조건 AND, 싼 조건 먼저(내용은 통과 파일만 읽음) | PLANNED |
| TRASH-004 | R3-T03, R3-T09 | TC-TRASH-004: 지정 디렉터리 복원, info 없는 항목은 지정 위치만 | PLANNED |
| TRASH-007 | R3-T03, R3-T09 | TC-TRASH-007: 삭제 시각 열 정렬, 날짜 범위 거르기 | PLANNED |
| TRASH-008 | R3-T03, R3-T09 | TC-TRASH-008: 이름·원래 경로 casefold 거르기 | PLANNED |
| TRASH-011 | R3-T03, R3-T09 | TC-TRASH-011: find_conflicts, FAIL·SKIP·KEEP_BOTH·OVERWRITE(기존 대상은 휴지통으로, 영구 삭제 없음) | PLANNED |
| HIS-002 | R3-T05, R3-T09 | TC-HIS-002: 파일 타임라인 시간순·페이지·limit 검증 | PLANNED |
| HIS-003 | R3-T05, R3-T09 | TC-HIS-003: 디렉터리 subtree 타임라인, 경로 경계 | PLANNED |
| HIS-006 | R3-T05, R3-T09 | TC-HIS-006: 체크포인트 생성 전 대기 캡처 처리, 목록·삭제·루트당 100, 그 뒤 변경 비교 | PLANNED |
| HIS-010 | R3-T04, R3-T09 | TC-HIS-010: compare_binary 구간·병합·자르기, 패널 HEX 나란히 | PLANNED |
| HIS-015 | R3-T05, R3-T09 | TC-HIS-015: renames 사슬(파일·디렉터리·순환·깊이 32), 이전 이름 버전 restore_to, v1→v2 migration | PLANNED |
| DISK-001 | R3-T06, R3-T10 | TC-DISK-001: statvfs 사용량 일치. P0, R3 배정(사용자 결정) | PLANNED |
| DISK-003 | R3-T06, R3-T10 | TC-DISK-003: 디렉터리 용량 트리, 깊이·노드 상한 | PLANNED |
| DISK-004 | R3-T06, R3-T10 | TC-DISK-004: squarified 배치 비율·겹침 없음, Cairo 그리기·키보드 | PLANNED |
| DISK-006 | R3-T06, R3-T10 | TC-DISK-006: 확장자 규칙과 집계 | PLANNED |
| DISK-007 | R3-T06, R3-T10 | TC-DISK-007: 큰 파일 상위 N, 논리·할당 기준 | PLANNED |
| DISK-008 | R3-T06, R3-T10 | TC-DISK-008: 큰 폴더 상위 N(root 제외) | PLANNED |
| DISK-010 | R3-T06, R3-T10 | TC-DISK-010: 빈 파일 목록·수 | PLANNED |
| DISK-011 | R3-T06, R3-T10 | TC-DISK-011: 빈 폴더(항목 0개) 목록·수 | PLANNED |
| DISK-014 | R3-T06, R3-T10 | TC-DISK-014: 끊어진 링크(ENOENT·ENOTDIR·ELOOP) | PLANNED |
| DISK 공통 계약 | R3-T06 | 논리·할당 구분(sparse), (dev, ino) 하드 링크 1회, 마운트 경계 유지(E-7은 disk에만 적용) | PLANNED |
| PRE-004 | R3-T07, R3-T11 | TC-PRE-004: Pixbuf 디코드, 32MiB·8192px 한도, 깨진 이미지 | PLANNED |
| PRE-009 | R3-T07, R3-T11 | TC-PRE-009: RFC 4180 골든, 형식 오류·잘림, TSV | PLANNED |
| PRE-010 | R3-T07, R3-T11 | TC-PRE-010: xxd 형식 골든, 64KiB 페이지 | PLANNED |
| PRE-015 | R3-T07, R3-T11 | TC-PRE-015: Space Quick Look 열기·닫기·포커스 복귀, 선택 따라 갱신 | PLANNED |
| DEV-004 | R3-T08, R3-T11 | TC-DEV-004: .git 위로 찾기(gitdir 파일 포함), 마운트 경계 멈춤 | PLANNED |
| DEV-005 | R3-T08, R3-T11 | TC-DEV-005: porcelain v2 -z 파싱, argv 실행·셸 미사용, fsmonitor 끔, git 없음 NOT_SUPPORTED | PLANNED |
| DEV-006 | R3-T08, R3-T11 | TC-DEV-006: branch 머리(detached·initial·upstream·ahead/behind) | PLANNED |
| DEV-008 | R3-T08, R3-T11 | TC-DEV-008: log 고정 형식 파싱, 파일 로그, max_count | PLANNED |
| DEV-012 | R3-T08, R3-T11 | TC-DEV-012: 편집기 목록, argv {program, path} 실행 | PLANNED |
| DEV-013 | R3-T08, R3-T11 | TC-DEV-013: 프로젝트 표지 표 | PLANNED |
| R3 빌드·의존 규칙 | R3-T01 | disk·pre·dev 금지 include, 셸 실행·libgit2 금지 검사 | PLANNED |

### R4 (2026-12-01 사용자 추천안 위임)

| 요구사항 | 작업 | 테스트 계획 | 상태 |
|---|---|---|---|
| SRC-013 | R4-T01, R4-T06 | TC-SRC-013: index.db 이름 색인, casefold 일치, R3 Searcher와 같은 결과, 한도 LIMITED | PLANNED |
| SRC-014 | R4-T01, R4-T06 | TC-SRC-014: FTS5 trigram 본문(한글 부분 일치, 대소문자 무시, 3글자 미만 FAILED, 연산자 문자 무해) | PLANNED |
| SRC-015 | R4-T01, R4-T06 | TC-SRC-015: 실제 Watcher 이벤트 2초 안 반영, OVERFLOW·감시 중지 STALE → 재탐색, 반영 대기 표시 | PLANNED |
| HIS-013 | R4-T02, R4-T06 | TC-HIS-013: 디렉터리 스냅샷(블롭 공유, 보관 안 됨 항목, 한도 TOO_LARGE, 루트당 20), v2→v3 migration | PLANNED |
| HIS-014 | R4-T02, R4-T06 | TC-HIS-014: 계획(dry-run) → CONFIRMED 복원, PRE_RESTORE, 추가 항목은 휴지통만, 보관 안 됨 항목 불변 성질 | PLANNED |
| TRASH-009 | R4-T03, R4-T06 | TC-TRASH-009: 나이 기준 자동 정리, 기본 꺼짐, 켤 때 확인, CONFIRMED | PLANNED |
| TRASH-010 | R4-T03, R4-T06 | TC-TRASH-010: 용량 한도 오래된 것부터, 디렉터리 크기 합 | PLANNED |
| TRASH-012 | R4-T03, R4-T06 | TC-TRASH-012: 보호 목록(trash.ini, id + 삭제 시각), 정리·비우기에서 제외 | PLANNED |
| DISK-002 | R4-T04, R4-T07 | TC-DISK-002: mountinfo 골든 파싱, `/` statvfs 일치, REMOTE statvfs 안 함 | PLANNED |
| DISK-012 | R4-T04, R4-T07 | TC-DISK-012: 크기 → 앞 64KiB → 전체 SHA-256, 하드 링크 제외, 바뀐 파일 제외, 휴지통 보내기는 묶음당 하나 남김 | PLANNED |
| AUTO-004 | R4-T05, R4-T07 | TC-AUTO-004: 확장자 규칙 계획(첫 규칙 우선, 숨김·비정규·대상 안 건너뜀), 계획은 파일 불변 | PLANNED |
| AUTO-008 | R4-T05, R4-T07 | TC-AUTO-008: fs::move 제출, 충돌 SKIP·KEEP_BOTH만, 영구 삭제 없음, 5000개 제한 | PLANNED |
| R4-A 빌드·의존 규칙 | R4-T00 | search SQLite 허용, automation 금지 의존 | PLANNED |
| PRE-014 | R4-T11, R4-T12 (R4-B) | TC-PRE-014: libarchive 목록·항목 메모리 읽기(4MiB), 위험 항목 표시·읽기 거부 | PLANNED (패키지 설치 대기) |
| ARC-016 | R4-T11, R4-T12 (R4-B) | TC-ARC-016: 이름 검사(절대·`..`·NUL·백슬래시), 링크·장치 항목 unsafe. 디스크 추출은 R4에 없어 경로 검사 부분만 | PLANNED (패키지 설치 대기) |
| docx·odt 내부 텍스트 비교 (HIS-008 확장) | R4-T11, R4-T12 (R4-B) | arc::document_paragraphs 골든, 패널 문단 줄 Diff | PLANNED (패키지 설치 대기) |
| PRE-002 | R4-T12 (R4-B) | TC-PRE-002: GtkSourceView 언어 추측 강조, R2 편집·저장 규칙 유지 | PLANNED (패키지 설치 대기) |
| PRE-005 | R4-T12 (R4-B) | TC-PRE-005: Poppler 페이지 그리기·이동, 64MiB 한도, 암호 문서 문구 | PLANNED (패키지 설치 대기) |
| DEV-001 | R4-T13 (R4-B) | TC-DEV-001: VTE 터미널 탭, 로그인 셸 argv | PLANNED (패키지 설치 대기) |
| DEV-002 | R4-T13 (R4-B) | TC-DEV-002: 새 탭 작업 디렉터리, OSC 7 이동 제안·따라가기, 셸 입력 주입 없음 | PLANNED (패키지 설치 대기) |
| DEV-003 | R4-T13 (R4-B) | TC-DEV-003: 탭 8개, 탭 닫으면 셸 종료, 창 종료 시 자식 없음 | PLANNED (패키지 설치 대기) |
| R4-B 선택 의존성 빌드 | R4-T10 | `make verify`·`make minimal` 두 구성, 선택 헤더 규칙 | PLANNED (패키지 설치 대기) |

### R4 이후 (참고)

| 요구사항 | 작업 | 테스트 계획 | 상태 |
|---|---|---|---|
| BACK 전부, AUTO의 나머지(001~003, 005~007, 009~018), ARC의 나머지(추출·생성), PRE-012/013(GStreamer), docx·odt 첨부 이미지 비교, 그 밖의 P1·P2 | R5 이후 | R4 결정으로 미룸 | PLANNED |

추가 열(구현 SHA, 테스트 경로, 증거 경로, QA 판정)은 통합 시 Integration이 채운다. UI P0와 CFG-001 행은 U-9 결정 범위로 R1-T06 수용 조건에서 추적한다. 변동 열(U-4)은 MON-017 행과 R1-T06 수용 조건에서 추적한다.

## 3. 미결 사항과 결정 기록 (ARCH-001 기준)

계약 문서에서 `미결 U-n`/`E-n`으로 참조한다. U는 사용자 결정이 필요한 것, E는 기술 확인(측정·환경)으로 닫을 수 있는 것이다. 닫으면 결정과 날짜를 적고 관련 문서를 고친다.

### 사용자 결정 필요

| ID | 질문 | 영향 | 현재 계약의 기본값 |
|---|---|---|---|
| U-1 | R1 화면 범위: 이벤트 로그·세션 집계·헤더 지표(DASH-001/003/005는 P0지만 PRD §3 릴리스에 릴리스 미배정), 트레이·요약 창(PRODUCT.md 요구, 기능 ID 없음), 창을 닫아도 감시 유지 동작을 R1에 넣는가 | R1-T06 범위, DESIGN 스레드 §4 종료 시점 | R1 제외, 변경 내용 패널은 R2(이력 의존) |
| U-2 | 트레이·요약 창의 "일시 정지"는 MON-022(P2)다. 트레이를 넣는다면 일시 정지도 같은 릴리스로 당기는가 | mon 상태 머신에 PAUSED 추가 | R1에 없음 |
| U-3 | 겹치는 감시 루트(같음, 조상, 자손) 등록을 거부해도 되는가 | add_root 동작 | 거부(FS_ERROR_EXISTS), ADR-0003 |
| U-4 | 파일 목록 "변동" 열의 기준: 직전 이벤트 대비인가, 감시(세션) 시작 대비인가 | ui 모델 | 미정. 루트 DESIGN.md는 표시 형식만 정함 |
| U-5 | DEGRADED(WATCH_LIMIT, 일부 하위 미감시)와 ERROR 상태의 띠 문구·형태 | ui 상태 표시 | 시안 없음 |
| U-6 | 시안 없는 R1 화면: 작업 진행률·취소, 붙여넣기 충돌 정책 선택, 영구 삭제 확인, 텍스트 편집(FS-005), 새 이름 입력(생성·이름 변경), 주소 입력·자동완성(NAV-004) | R1-T06 | GTK 기본 위젯, 스타일 없음, `design-pending` 표시 |
| U-7 | 시스템 클립보드(Nautilus 호환 복사·붙여넣기)와 GTK 북마크(~/.config/gtk-3.0/bookmarks) 연동 여부 | fs/ui, nav | 앱 내부 클립보드, 자체 bookmarks.ini |
| U-8 | 보호 경로 목록에 /opt, /srv, /mnt, /media를 넣는가, /var 전체 보호가 맞는가(/var/www 개발 사용) | ENGINEERING 보안 §2 | 표의 목록 |
| U-9 | PRD §3 릴리스에 릴리스가 배정되지 않은 P0 ID(UI-001/005/007/011/012/015/016/018~022/025, DASH-001/003/005, CFG-001)의 릴리스 배정 | PROGRESS 추적표, R1-T06 범위 | R1-T06이 NAV/FS/MON/JOB 시연에 필요한 UI만 다룸 |
| U-10 | 시안 없는 R2 화면: 검색 결과 목록과 확장자 거르기 입력, 휴지통 목록, 전체 이력(버전 목록), 텍스트 미리보기·저장 충돌 선택, 이력 끔 표시, 트레이 감시 경로가 3개를 넘을 때 | R2-T09·T10·T11 | 해결: 시안 확정(사용자 승인, 2026-11-25) → docs/design/prototype/r2-screens.html, DESIGN.md "R2 화면" |
| U-11 | 머리줄 검색 칸: R1은 주소 입력·자동완성(NAV-004)으로 쓴다. 시안은 "이 폴더에서 검색"이다 | R2-T11, NAV-004 화면 | 결정: 시안대로 검색 칸, 주소는 Ctrl+L(사용자, 2026-11-25) |

### 기술 확인

| ID | 내용 | 닫는 방법 |
|---|---|---|
| E-1 | MOVE 시간창 50ms, 배치 16ms/256개, 전달 큐 8192, 이벤트 전달 P95 50ms 목표는 측정 전 가정 | R1-T04 G8 결과로 조정, DESIGN 이벤트 갱신 |
| E-2 | 실제 커널 IN_Q_OVERFLOW·IN_UNMOUNT는 root 없이 재현이 어렵다 | 합성 주입으로 계약 검증, 실제는 수동 시연 환경에서 관찰 기록 |
| E-3 | 재귀 등록 중 권한 없는 하위 디렉터리를 DEGRADED로 알릴지 | R1-T04 구현 중 UI 표시 필요성과 함께 Coordinator 결정 |
| E-4 | 작업 대기열 상한(현재 없음) | 사용 패턴 확인 후 JOB-010(P1)에서 결정 |
| E-5 | 텍스트 읽기 한도 4MiB의 근거 | FS-005 편집 화면 성능 확인 후 조정 |
| E-6 | R0-001(C)은 대체됨. R0-002(C++)의 독립 QA | R1 묶음 QA에서 처리 |

### 결정 기록 (2026-11-24, 사용자)

- U-1: R1에 메인 창의 이벤트 로그·세션 집계·헤더 지표(DASH-001/003/005)를 포함한다. 트레이·요약 창·창 닫아도 감시 유지·변경 내용 패널은 R2.
- U-2: 일시 정지(MON-022)는 트레이와 함께 R2.
- U-3: 기본값 승인(겹치는 감시 루트 거부, ADR-0003).
- U-4: 변동 열은 직전 이벤트 대비 증감.
- U-5: 권한 부족·WATCH_LIMIT·ERROR는 루트 DESIGN.md 반전 띠(진행 중 경고), 해결된 알림은 quiet 띠.
- U-6: 시안 없는 R1 화면은 새 시안 없이 루트 DESIGN.md 토큰·규칙으로 구현하고, 묶음 QA에서 화면을 확인한다.
- U-7: 기본값 승인(앱 내부 클립보드, 자체 bookmarks.ini).
- U-8: 기본값 승인(ENGINEERING 보안 표의 보호 경로).
- U-9: R1-T06은 U-1 범위의 DASH-001/003/005와 메인 창 시연에 필요한 UI P0(UI-001/005/007/011/012/015/016/018~022/025)를 다룬다. CFG-001은 설정 저장이 필요한 범위(즐겨찾기·창 상태)만.
- 계약 보완(R1-T01 질의, C판. C++ 판은 `core::make_event`로 대체, ADR-0008): `FsEvent *fs_event_new_internal(const FsEvent *source);` 내부 헤더 전용, 깊은 복사, refcount=1, source는 borrowed. 공개 API의 FsEvent는 opaque.
- 변경량 1분봉 (2026-11-24, 사용자, R1): PRODUCT.md·main-window.html 하단 패널 탭. 계약 반영: mon 루트 크기 색인과 이벤트 size_delta/root_total(DESIGN 이벤트 §8), 루트 총용량 조회(DESIGN 인터페이스 §4), dash 모듈(DESIGN 인터페이스 §6, ARCHITECTURE §7), ADR-0006. U-4 변동 열은 이벤트 size_delta를 쓴다.
- 독립 QA 단위 (2026-11-24, 사용자): 독립 QA는 작업마다 하지 않고 큰 작업 단위(R1 전체)로 묶어 한 번 한다. R0-001도 R1 묶음 QA에 포함한다(E-6).
- 작업 분담 (2026-11-24, 사용자): Codex가 코드와 문서 수정을 모두 구현하고, Claude 메인 세션은 배정·리뷰·병합만 한다. R1-T03·T04·T07은 Codex 사용량 한도로 일시 중지.
- 작업 분담 변경 (2026-11-24, 사용자): 문서 수정은 다시 Claude 메인 세션이 맡는다. Codex는 코드만 구현한다.

### 기술 확인 (1분봉 추가분)

| ID | 내용 | 닫는 방법 |
|---|---|---|
| E-7 | 하드 링크는 경로마다 총용량에 더해진다(중복 집계). 디스크 모듈 공통 계약의 "하드 링크 중복 집계 방지"와 다르다 | 결정(2026-11-24 Coordinator): R1 시연 범위에서 허용. R2 이력·디스크 작업에서 (dev, ino) 집계로 교체 |
| E-8 | 10만 파일 색인 16MiB 예산과 등록 시간은 측정 전 가정 | R1-T04 G8 기록: 10만 파일/1만 디렉터리 등록 0.247s, RSS +9.7MiB, 10초 1만 작업 gap 없음(WSL, 4cc1116) |
| E-10 | tsan에서 nav 테스트가 간헐적으로 GLib 스레드 풀 내부(g_queue_pop_tail) 경합을 보고. 비계측 libglib 오탐 추정 | 해결(7252b74): 억제 없이 재현 후 비계측 GLib 동기화 오탐으로 판정, tests/tsan.supp(called_from_lib:libglib) + nav GTask 동기화 표시. 병합 후 tsan 10회 0. 남은 위험: GLib 직접 호출 인터셉터의 실제 경합도 가려짐(묶음 QA 확인) |
| E-9 | R1-T01(진행 중)의 FsEvent에 size_delta/root_total 필드·getter, 루트 CMake에 dash 하위 디렉터리 추가가 필요하다 | 결정: 진행 중인 R1-T01에 보완 전달(2026-11-24) |

### 결정 기록 (2026-11-24, 사용자): 구현 언어 C++17 + gtkmm-3.0

- 결정: 수업 요구사항으로 구현 언어를 C++17로 바꾼다. GUI 툴킷은 GTK3를 유지하고 C++ 바인딩 gtkmm-3.0(glibmm, giomm, sigc++)을 쓴다. ADR-0007(승인), ADR-0001 상태 줄에 반영.
- 유지: 루트 DESIGN.md의 시각 디자인과 GTK3 구현 메모(gtkmm 클래스로 읽음), docs/DESIGN.md의 모든 수치와 동작(이벤트 필드, size_delta/root_total, MOVE 시간창 50ms, 배치 16ms/256개, 전달 큐 8192, 작업 상태, 오류 코드, 보호 경로, 탐색 동작, 1분봉 규칙), 작업별 수용 조건.
- C++ 관용 규칙(Architect, ADR-0008): 오류는 `core::Error` + `core::Result<T>`(예외는 모듈·스레드 경계를 넘지 않음), 메인 스레드 콜백은 sigc++·다른 스레드 함수는 `std::function`, 스레드→메인 전달은 `Glib::Dispatcher`, RAII(`new`/`delete` 금지), 경로는 `std::string` 원본 바이트·화면은 `Glib::ustring`, 배치는 `src/<m>/` 유지(`.hpp`/`.cpp`), 테스트는 GLib `g_test` 유지.
- 작업 재편: R0-001(C 하네스)은 R0-002로 대체. R1-T01/T02/T05는 C++ 포팅(수용 조건 동일). R1-T03/T04/T07의 C 시도(일시 중지 상태)는 중단하고 결과를 버린다. 새 C++ 계약으로 BACKLOG에서 다시 시작한다.
- 선행 조건(BLOCKED): R0-002는 사용자가 WSL Ubuntu-24.04에 `sudo apt install libgtkmm-3.0-dev`를 실행했다고 확인한 뒤에만 READY가 된다(에이전트는 sudo를 쓰지 않는다).
- 해소(2026-11-24): 사용자가 설치함. gtkmm-3.0 3.24.9, glibmm 2.66.7, sigc++ 2.12.1 확인. ADR-0008은 Coordinator 승인.

### 결정 기록 (2026-11-25, 사용자): R2 범위

- R2는 데모 핵심만 한다: HIS-001(SQLite 이력), HIS-005(변경 시 자동 버전), HIS-007/008/009(버전 비교, md를 포함한 텍스트 줄 Diff, 이미지 전후 비교), HIS-011(버전 복원), HIS-012(삭제 파일 복구), 메인 창 변경 내용 패널(UI-012 패널 접기), 트레이 아이콘·네이티브 메뉴·요약 창·일시 정지(MON-022)·메인 창을 닫아도 감시 유지(U-1·U-2에서 R2로 미룬 것), 휴지통 화면 TRASH-001/002/003/005/006, 검색 P0 SRC-001/003/004, 미리보기·편집 P0 PRE-001/003(R1 FS-005 편집기를 다시 쓰고 겹치는 구현을 만들지 않음).
- docx·odt 내부 텍스트 블록·첨부 이미지 비교는 R3(libarchive와 함께). R2 Diff는 텍스트(줄 단위, md 포함)와 이미지 전후 비교다. 바이너리는 "바이너리 변경, 크기 증감"만 보인다.
- 나머지 HIS·SRC·PRE·TRASH의 P1·P2는 R3. docs/PRD.md §3 반영.
- R1 QA Low N1(copy + OVERWRITE 디렉터리 대상 선삭제), N2(EXDEV 이동 뒤 최상위만 검사), N3(사전순 정렬)는 R2 시작 정리 작업 R2-T00으로 한다.
- 계약 반영(Coordinator, 제안): DESIGN 인터페이스 §3·§4·§7 R2 추가와 §8~§11, 이벤트 §10, 스레드·상태·메모리 R2 항목, DB 스키마, ARCHITECTURE R2 모듈(검색 모듈 디렉터리는 `src/search`, pre 모듈은 R3로 미룸), ADR-0009(제안), TESTING §8, ENGINEERING 보안 §6. 휴지통은 홈 휴지통을 규격대로 직접 읽는다(gvfsd-trash 의존 없음, E-13).

### 기술 확인 (R2)

| ID | 내용 | 닫는 방법 |
|---|---|---|
| E-11 | 보관 한도(경로별 20개, 파일 8MiB, 전체 512MiB, 이벤트 20만 행·30일)는 측정 전 가정 | R2-T04·T05 G8 기록과 실제 데모 저장소 크기로 조정, DESIGN DB §6 갱신 |
| E-12 | 기준 스냅샷 한도(파일 1MiB, 루트당 2만 개·128MiB)와 캡처 지연 300ms, 미기록 이벤트 상한 5만은 측정 전 가정 | R2-T05 G8(2만 파일 순회 시간, 캡처 처리량)과 편집기 저장 수동 검증 후 조정 |
| E-13 | 휴지통 목록은 홈 휴지통($XDG_DATA_HOME/Trash)만. 다른 마운트의 .Trash-$uid에 버린 항목은 보이지 않는다 | R3 범위 밖(2026-11-30 결정). R4 이후 마운트별 휴지통 또는 trash:/// 사용을 다시 결정 |
| E-14 | Xvfb·dbus-run-session에는 StatusNotifier 호스트가 없어 트레이 연결 동작을 자동으로 재현하기 어렵다 | R2-T10에서 테스트용 StatusNotifierWatcher로 재현 시도, 안 되면 NOT_RUN과 실제 Ubuntu 수동 검증 |
| E-15 | 편집기마다 저장 방식(직접 쓰기, 임시 파일 rename, 백업 파일)이 달라 자동 버전 시점이 다를 수 있다 | R2-T05 통합 테스트 두 방식 + gedit·vim·VS Code 수동 확인 |

### 결정 기록 (2026-11-30, 사용자): R3 범위

- 사용자가 권장안을 채택했다. R3는 새 시스템 패키지 없는 MVP다.
  - 검색 SRC-002, 005~009, 012 (`Glib::Regex`, `g_pattern_spec_match`)
  - 휴지통 TRASH-004, 007, 008, 011
  - 이력 HIS-002, 003, 006, 010, 015
  - 디스크 DISK-001(P0, R3 배정), 003, 004(Cairo treemap), 006, 007, 008, 010, 011, 014
  - 미리보기 PRE-004(`Gdk::Pixbuf`), 009(CSV), 010(HEX), 015(Quick Look)
  - 개발 도구 DEV-004, 005, 006, 008, 012, 013 (libgit2 대신 `git` CLI를 argv로)
- 미룸: libarchive(PRE-014, docx·odt 비교)와 GtkSourceView(PRE-002)는 R3-T12 선택 과제. VTE(DEV-001~003), Poppler(PRE-005), GStreamer, SRC-013~015, HIS-013/014, TRASH-009/010/012는 R3 밖. 자동화(AUTO)와 백업(BACK)은 R4로 옮긴다.
- 작업 분해: R3-T00(R2 QA N2), T01 빌드 기반, T02 search, T03 trash, T04 diff, T05 his(DB v2), T06 disk, T07 pre, T08 dev, T09~T11 ui(순서대로), T12 선택. 의존 규칙: pre는 core+GLib(GTK 없음), dev는 core+GIO, disk는 core+GLib+sigc++.
- 계약 반영(Coordinator): ADR-0010(승인), ARCHITECTURE §1~§3·§5·§6, DESIGN R3 추가·§12~§14·DB §9, TESTING §9, TASKS R3 절, PRD §3, ENGINEERING 의존성. R3 화면은 루트 DESIGN.md에 시안이 없어 사용자가 Impeccable로 추가·승인한 뒤 R3-T09를 READY로 올린다.

### 기술 확인 (R3)

| ID | 내용 | 닫는 방법 |
|---|---|---|
| E-16 | 신뢰하지 않는 저장소의 `.gitattributes` filter 드라이버는 `git status`가 실행할 수 있다(`core.fsmonitor`는 끄지만 filter는 이름을 몰라 끌 수 없음) | 자동 상태 조회는 현재 uid 소유 저장소만(ui §7 R3). 사용 중 문제가 보이면 자동 조회를 끄는 설정을 R4에서 검토 |
| E-17 | 할당 크기(st_blocks)는 btrfs 압축·reflink 공유 블록을 반영하지 못한다 | 실제 Ubuntu ext4·btrfs에서 `du`와 비교해 차이를 기록, 화면 문구 필요 여부 결정 |
| E-18 | R3 상한(검색 내용 4MiB, disk 노드 2만·깊이 256, CSV 1만 행, 이미지 32MiB·8192px, git 10초·16MiB, 타임라인 5000, renames 5만)은 측정 전 가정 | R3-T02·T05·T06 G8 기록과 실제 홈 폴더 수동 점검 뒤 조정, DESIGN 메모리 §4 갱신 |

### 결정 기록 (2026-12-01, 사용자): R4 범위

- 사용자가 마감(2026-12-08)까지 R3 뒤에 기능을 계속 더하기로 하고 결정을 추천안에 맡겼다. Coordinator가 아래 추천안을 채택했다(ADR-0011).
  - R4-A(새 패키지 없음, 바로 착수): 색인 SRC-013/014/015(별도 index.db, FTS5 trigram. FTS5는 시스템 SQLite 3.45.1에서 확인), 디렉터리 스냅샷·복원 HIS-013/014(DB v3), 휴지통 TRASH-009/010/012(자동 정리, 용량 제한, 보호 파일), 디스크 DISK-002(mountinfo + statvfs)/012(크기 → 앞 64KiB → 전체 SHA-256, 해시는 his와 같은 `Glib::Checksum`), 자동화 AUTO-004/008.
  - AUTO 선택 근거: 최대 두 개 중 기존 모듈을 그대로 쓰는 것만 골랐다. AUTO-004(확장자 조건)는 search·disk의 확장자 규칙과 같고, AUTO-008(이동)은 fs::move(충돌 정책·재검증·job 진행·취소)를 그대로 쓴다. 누를 때만 도는 한 번 실행이라 트리거(AUTO-002/003)·순환 방지(AUTO-017)·규칙 저장(AUTO-001)이 필요 없고, 공통 계약(기본 비활성, dry-run, 반복 제한, 작업별 승인, 자동 영구 삭제 금지)을 계획 미리보기와 이동만으로 지킨다. 모듈 이름은 `automation`(`auto`는 C++ 예약어).
  - R4-B(선택 의존성, 사용자 설치 뒤): libarchive(PRE-014, docx·odt 문단 비교, ARC-016 이름 검사), GtkSourceView 4(PRE-002), poppler-glib(PRE-005), VTE 2.91(DEV-001~003). 모두 CMake에서 선택(`pkg_check_modules QUIET` + `FILESCOPE_HAVE_<X>`), 없으면 빌드·게이트 통과하고 기능은 숨김. 설치 명령(Ubuntu 24.04): `sudo apt install libarchive-dev libgtksourceview-4-dev libpoppler-glib-dev libvte-2.91-dev`(후보 3.7.2, 4.8.4, 24.02, 0.76.0).
  - 미룸: BACK 전부, 나머지 AUTO, 압축 해제·생성, GStreamer, docx·odt 첨부 이미지 비교.
- R4 화면: 루트 DESIGN.md "R4 화면" 절을 Coordinator가 사용자 위임으로 추천안 채택(2026-12-01). 새 색 토큰 없음.
- 작업 분해: R4-T00 빌드 기반, T01 search 색인, T02 his 스냅샷(v3), T03 trash 정책, T04 disk 파티션·중복, T05 automation(모듈 작업 여섯은 파일이 겹치지 않아 병렬), T06·T07 ui(순서대로), R4-B는 T10 빌드 기반 → T11 arc → T12 ui 미리보기 → T13 ui 터미널. R3-T12는 R4-B로 대체.
- 계약 반영(Coordinator): ADR-0011(승인), ARCHITECTURE §1~§3·§5·§6·§7, DESIGN R4 추가·§15·§16·DB §10·§11, TESTING §10, TASKS R4 절, PRD §3, ENGINEERING 의존성.

### 기술 확인 (R4)

| ID | 내용 | 닫는 방법 |
|---|---|---|
| E-19 | R4 상한(색인 본문 파일 1MiB·합계 512MiB·50만 항목, 스냅샷 2만 항목·256MiB·루트당 20, 휴지통 용량 기본 5GiB, 중복 묶음 1000, 아카이브 2GiB·항목 4MiB, PDF 64MiB)과 trigram 색인 크기는 측정 전 가정 | R4-T01·T02·T04 G8 기록과 실제 홈 폴더 수동 점검 뒤 조정, DESIGN 메모리 §4 갱신 |
| E-20 | DEV-002 터미널 → 탐색기 연동은 셸이 OSC 7을 보내야 한다(Ubuntu bash는 `/etc/profile.d/vte-2.91.sh`, zsh·fish는 설정에 따라 다름) | R4-T13 실제 Ubuntu 수동 검증. 보내지 않는 셸이면 [여기로 이동]이 나타나지 않을 뿐 나머지는 동작 |
| E-21 | VTE·Poppler 내부 스레드와 할당이 TSan·LSan에 보고될 수 있다(R1 E-10과 같은 종류) | R4-T12·T13에서 억제 없이 재현해 라이브러리 내부인지 판정, 억제는 라이브러리 이름 단위로 Coordinator 승인 |
