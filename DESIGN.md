---
name: FileScope
description: 외부 변경을 시세 틱으로 보여 주는 Linux 파일 탐색기 (GTK3, 다크 P0)
colors:
  bg: "#10151c"
  bg-2: "#141b24"
  raise: "#18202a"
  hover: "#1c2632"
  line: "#263241"
  line-soft: "#1b2430"
  line-float: "#33435a"
  vol-mid: "#5f6a7a"
  ink: "#e6e9ee"
  ink-2: "#b9c1cc"
  dim: "#8a94a3"
  up: "#f0525a"
  up-wash: "rgba(240,82,90,.11)"
  up-flash: "rgba(240,82,90,.42)"
  down: "#4d9bff"
  down-wash: "rgba(77,155,255,.11)"
  down-flash: "rgba(77,155,255,.40)"
  sel: "#f5c84b"
  sel-wash: "rgba(245,200,75,.10)"
  add: "#3fb950"
  add-wash: "rgba(63,185,80,.14)"
  add-ink: "#b6f0bf"
  del: "#f85149"
  del-wash: "rgba(248,81,73,.14)"
  del-ink: "#ffc2bd"
  media-well: "#0c1016"
  scroll-thumb: "#2f3d4f"
typography:
  body:
    fontFamily: "Ubuntu, Noto Sans KR, Noto Sans CJK KR, Cantarell, system-ui, sans-serif"
    fontSize: "13px"
    fontWeight: 400
    lineHeight: 1.45
  title:
    fontFamily: "Ubuntu, Noto Sans KR, Noto Sans CJK KR, Cantarell, system-ui, sans-serif"
    fontSize: "16px"
    fontWeight: 600
  row-name:
    fontFamily: "Ubuntu, Noto Sans KR, Noto Sans CJK KR, Cantarell, system-ui, sans-serif"
    fontSize: "14px"
    fontWeight: 500
  heading:
    fontFamily: "Ubuntu, Noto Sans KR, Noto Sans CJK KR, Cantarell, system-ui, sans-serif"
    fontSize: "13px"
    fontWeight: 600
  label:
    fontFamily: "Ubuntu, Noto Sans KR, Noto Sans CJK KR, Cantarell, system-ui, sans-serif"
    fontSize: "12px"
    fontWeight: 500
  group-label:
    fontFamily: "Ubuntu, Noto Sans KR, Noto Sans CJK KR, Cantarell, system-ui, sans-serif"
    fontSize: "11px"
    fontWeight: 600
  data:
    fontFamily: "Ubuntu Mono, Noto Sans Mono, DejaVu Sans Mono, ui-monospace, monospace"
    fontSize: "13px"
    fontFeature: "tnum"
  data-dense:
    fontFamily: "Ubuntu Mono, Noto Sans Mono, DejaVu Sans Mono, ui-monospace, monospace"
    fontSize: "12.5px"
    lineHeight: 1.6
    fontFeature: "tnum"
  event-code:
    fontFamily: "Ubuntu Mono, Noto Sans Mono, DejaVu Sans Mono, ui-monospace, monospace"
    fontSize: "12px"
    letterSpacing: "0.02em"
  axis:
    fontFamily: "Ubuntu Mono, Noto Sans Mono, DejaVu Sans Mono, ui-monospace, monospace"
    fontSize: "11px"
    fontFeature: "tnum"
  figure:
    fontFamily: "Ubuntu Mono, Noto Sans Mono, DejaVu Sans Mono, ui-monospace, monospace"
    fontSize: "17px"
    fontWeight: 600
    fontFeature: "tnum"
  figure-lg:
    fontFamily: "Ubuntu Mono, Noto Sans Mono, DejaVu Sans Mono, ui-monospace, monospace"
    fontSize: "19px"
    fontWeight: 600
    fontFeature: "tnum"
rounded:
  hair: "2px"
  xs: "3px"
  sm: "4px"
  md: "6px"
  pill: "12px"
spacing:
  2xs: "4px"
  xs: "6px"
  sm: "8px"
  md: "12px"
  lg: "16px"
  xl: "32px"
components:
  headerbar:
    backgroundColor: "{colors.raise}"
    textColor: "{colors.ink}"
    height: "48px"
    padding: "0 12px"
  button:
    textColor: "{colors.ink-2}"
    rounded: "{rounded.sm}"
    height: "30px"
    padding: "0 8px"
  button-hover:
    backgroundColor: "{colors.hover}"
    textColor: "{colors.ink}"
  button-pressed:
    backgroundColor: "{colors.hover}"
    textColor: "{colors.ink}"
  button-primary:
    textColor: "{colors.ink}"
    rounded: "{rounded.sm}"
    height: "30px"
  search-field:
    textColor: "{colors.ink}"
    rounded: "{rounded.sm}"
    height: "30px"
    width: "220px"
  tab-bar:
    backgroundColor: "{colors.bg}"
    height: "34px"
  tab:
    textColor: "{colors.dim}"
    padding: "0 10px 0 14px"
  tab-selected:
    textColor: "{colors.ink}"
  sidebar:
    width: "240px"
    textColor: "{colors.ink-2}"
  sidebar-node-selected:
    backgroundColor: "{colors.sel-wash}"
    textColor: "{colors.ink}"
  file-list-header:
    backgroundColor: "{colors.bg}"
    textColor: "{colors.dim}"
    typography: "{typography.label}"
    height: "32px"
  file-row:
    textColor: "{colors.ink}"
    height: "34px"
    padding: "0 12px"
  file-row-hover:
    backgroundColor: "{colors.hover}"
  file-row-selected:
    backgroundColor: "{colors.sel-wash}"
  file-row-tick-up:
    backgroundColor: "{colors.up-flash}"
  file-row-tick-down:
    backgroundColor: "{colors.down-flash}"
  file-row-recent-up:
    backgroundColor: "{colors.up-wash}"
  file-row-recent-down:
    backgroundColor: "{colors.down-wash}"
  file-row-gone:
    textColor: "{colors.dim}"
  band-alert:
    backgroundColor: "{colors.ink}"
    textColor: "{colors.bg}"
    padding: "8px 12px"
  band-quiet:
    backgroundColor: "{colors.raise}"
    textColor: "{colors.ink}"
    padding: "8px 12px"
  inspector:
    backgroundColor: "{colors.bg-2}"
    width: "440px"
  diff-block:
    typography: "{typography.data-dense}"
    rounded: "{rounded.sm}"
  diff-line-add:
    backgroundColor: "{colors.add-wash}"
    textColor: "{colors.add}"
  diff-line-del:
    backgroundColor: "{colors.del-wash}"
    textColor: "{colors.del}"
  diff-hunk:
    backgroundColor: "{colors.raise}"
    textColor: "{colors.dim}"
    padding: "2px 8px"
  prose-ins:
    backgroundColor: "{colors.add-wash}"
    textColor: "{colors.add-ink}"
  prose-del:
    backgroundColor: "{colors.del-wash}"
    textColor: "{colors.del-ink}"
  image-well:
    backgroundColor: "{colors.media-well}"
    rounded: "{rounded.sm}"
  segmented:
    textColor: "{colors.dim}"
    rounded: "{rounded.sm}"
    padding: "3px 10px"
  segmented-pressed:
    backgroundColor: "{colors.hover}"
    textColor: "{colors.ink}"
  event-log:
    backgroundColor: "{colors.bg-2}"
    height: "232px"
  panel-tab:
    textColor: "{colors.dim}"
    typography: "{typography.heading}"
    height: "38px"
    padding: "0 10px"
  panel-tab-selected:
    textColor: "{colors.ink}"
  chart-legend:
    textColor: "{colors.ink-2}"
    typography: "{typography.label}"
  chart-candle-up:
    backgroundColor: "{colors.up}"
    width: "12px"
  chart-candle-down:
    backgroundColor: "{colors.down}"
    width: "12px"
  chart-candle-flat:
    backgroundColor: "{colors.vol-mid}"
    width: "12px"
  chart-volume-create:
    backgroundColor: "{colors.up}"
  chart-volume-modify:
    backgroundColor: "{colors.vol-mid}"
  chart-volume-delete:
    backgroundColor: "{colors.down}"
  chart-axis-label:
    textColor: "{colors.dim}"
    typography: "{typography.axis}"
  chart-now-label:
    backgroundColor: "{colors.ink}"
    textColor: "{colors.bg}"
    rounded: "{rounded.hair}"
    height: "18px"
  chart-tooltip:
    backgroundColor: "{colors.raise}"
    textColor: "{colors.ink}"
    rounded: "{rounded.sm}"
    padding: "8px 10px"
  event-row:
    typography: "{typography.data-dense}"
    height: "24px"
    padding: "0 12px"
  chip:
    textColor: "{colors.dim}"
    rounded: "{rounded.pill}"
    height: "24px"
    padding: "0 10px"
  chip-pressed:
    textColor: "{colors.ink}"
  tally:
    typography: "{typography.figure-lg}"
    width: "260px"
  statusbar:
    backgroundColor: "{colors.raise}"
    textColor: "{colors.dim}"
    height: "28px"
  menu:
    backgroundColor: "{colors.raise}"
    textColor: "{colors.ink}"
    rounded: "{rounded.md}"
    padding: "4px"
  toast:
    backgroundColor: "{colors.raise}"
    textColor: "{colors.ink}"
    rounded: "{rounded.md}"
    padding: "8px 8px 8px 14px"
  tray-icon:
    size: "18px"
  summary-window:
    backgroundColor: "{colors.bg}"
    rounded: "{rounded.md}"
    width: "360px"
  summary-headerbar:
    backgroundColor: "{colors.raise}"
    textColor: "{colors.ink}"
    typography: "{typography.heading}"
    height: "40px"
    padding: "0 6px 0 14px"
  summary-status:
    textColor: "{colors.ink}"
    typography: "{typography.title}"
    padding: "16px 16px 12px"
  summary-path:
    textColor: "{colors.ink}"
    typography: "{typography.data}"
    padding: "7px 16px"
  summary-tally:
    typography: "{typography.figure}"
    padding: "12px 16px"
  summary-tally-zero:
    textColor: "{colors.dim}"
  summary-row:
    height: "44px"
    padding: "0 16px"
  summary-band:
    backgroundColor: "{colors.raise}"
    textColor: "{colors.ink-2}"
    rounded: "{rounded.sm}"
    padding: "10px 12px"
  summary-button:
    textColor: "{colors.ink-2}"
    rounded: "{rounded.sm}"
    height: "30px"
    padding: "0 12px"
---

# Design System: FileScope

이 문서는 승인된 시안 `docs/design/prototype/main-window.html`에서 실제로 구현된 값만 옮겨 적은 것이다. 시안과 이 문서가 GTK3 구현(Codex)의 승인 기준이다. 토큰 값은 위 frontmatter가 정본이며, 본문은 쓰임새와 규칙을 설명한다.

## Overview

**Creative North Star: "시세 전광판 (The Quote Board)"**

FileScope는 파일 변경을 증권 시세 틱처럼 다룬다. 남흑색 바탕 위에서 외부 프로그램이 파일을 바꾸면 그 행이 한 번 번쩍이고, 변동 열에 부호 붙은 증감이 남고, 같은 줄이 하단 체결 로그 맨 위에 쌓인다. 화면은 회색 사이드바에 목록을 얹은 일반 파일 관리자가 아니라, 숫자가 고정폭으로 줄 맞춰 흐르는 전광판이다.

밀도는 높고 장식은 없다. 위계는 상자가 아니라 글자 크기와 굵기의 대비로 만든다. 구획은 1px 괘선뿐이고 카드는 쓰지 않는다. 색은 의미가 정해진 몇 가지만 쓴다. 빨강은 생성·증가, 파랑은 삭제·감소, 회색은 보합, 노랑은 선택과 포커스다. 모든 이벤트에는 색과 별개로 읽히는 기호(▲ ▼ ● ✕ → ◦)가 붙는다. 이 기호는 아이콘이 아니라 표기법이다.

데모는 1366px 노트북과 프로젝터 양쪽에서 견뎌야 한다. 다크가 P0이고, 라이트 테마(P1)는 아직 정하지 않았다(아래 Colors의 미결 항목 참고).

**Key Characteristics:**
- 남흑색 단일 바탕, 표면 차이는 명도 몇 단계로만 낸다.
- 빨강=생성·증가, 파랑=삭제·감소, 회색=보합, 노랑=선택·포커스 전용.
- 모든 이벤트에 색 외 기호를 단다: ▲ 증가, ▼ 감소, ● 생성, ✕ 삭제, → 이동, ◦ 속성.
- 1px 괘선, 카드 없음, 크기·굵기 대비로 위계를 만든다.
- 데이터와 측정값에만 고정폭 숫자.
- 시그니처: 외부 이벤트 → 행 틱 플래시 → 변동 열 유지 → 로그 맨 위 추가.

## Colors

남흑색 바탕에 의미가 고정된 시세 색 두 개, 선택용 노랑 하나, Diff 화면 전용 git 색 두 개를 얹는다.

### Primary
- **시세 빨강 (Ticker Red)** (`up`): 생성(●)과 크기 증가(▲). 변동 열 숫자, 이벤트 열, 로그의 이벤트 칸, 집계의 생성·수정 숫자. 틱 플래시는 `up-flash`(42%)에서 시작해 `up-wash`(11%)로 내려앉는다.
- **시세 파랑 (Ticker Blue)** (`down`): 삭제(✕)와 크기 감소(▼). 빨강과 같은 자리에 쓰고, 플래시·잔상은 `down-flash`(40%) → `down-wash`(11%). 삭제되어 남아 있는 행의 취소선 색도 이 파랑이다.

### Secondary
- **선택 노랑 (Selection Amber)** (`sel`): 선택과 포커스에만 쓴다. 선택 행·선택 트리 노드의 위아래 1px 괘선, 포커스 링(2px), 선택 탭의 밑줄(2px), 검색 칸 포커스 테두리, 슬라이더 강조색, 텍스트 커서와 텍스트 선택. 선택 행 바탕은 `sel-wash`(10%).

### Tertiary
- **Diff 초록 (Git Added)** (`add`, `add-wash`, `add-ink`): 변경 내용 패널의 Diff와 버전 비교에서만 "추가"를 뜻한다. 줄 Diff의 + 기호, 추가 줄 바탕, 문서 단어 단위 삽입(`add-ink` 글자 + `add-wash` 바탕 + `add` 밑줄), 현재 버전 그림 테두리(50% 알파).
- **Diff 빨강 (Git Removed)** (`del`, `del-wash`, `del-ink`): 같은 화면에서 "삭제"를 뜻한다. − 기호, 삭제 줄 바탕, 단어 단위 삭제(`del-ink` 글자 + 취소선 `del`), 이전 버전 그림 테두리(50% 알파).

### Neutral
- **남흑 바탕 (Ink-Navy Ground)** (`bg`): 창, 목록, 탭 줄, 열 머리글.
- **패널 바탕** (`bg-2`): 변경 내용 패널과 하단 로그. 목록보다 한 단계 밝다.
- **떠 있는 면** (`raise`): 헤더바, 상태 표시줄, 조용한 띠, 컨텍스트 메뉴, Diff 덩어리 머리(hunk), 코드 조각 바탕, 스켈레톤.
- **호버** (`hover`): 행·버튼·노드 호버와 눌린 토글 바탕.
- **괘선** (`line`): 구역 경계, 버튼·입력 테두리, 열 머리글 밑줄. **옅은 괘선** (`line-soft`): 목록 행 사이, 탭 사이.
- **잉크** (`ink`): 본문 글자. 반전 띠에서는 바탕색이 된다. 감시 중 표시 점도 `ink`(흰 점)다. **보조 잉크** (`ink-2`): 버튼 글자, 패널 보조 문장. **흐린 잉크** (`dim`): 보합(—, ◦, →), 라벨, 시각, 권한 문자열.
- **떠 있는 면 테두리** (`line-float`): 메뉴, 토스트, 요약 창처럼 다른 내용 위에 뜨는 면의 1px 테두리. 시안 CSS에는 아직 리터럴 `#33435a`로 적혀 있다.
- **거래량 회색 (Volume Mid)** (`vol-mid`): 차트 전용 중간 회색. 보합 봉(시가 = 종가)과 거래량 스택의 "수정" 칸에 쓴다. 빨강·파랑과 정상 시각 ΔE ≥ 21이지만 적색약(protan) 시뮬레이션에서는 7.5로 하한 구간이다. 그래서 차트에서는 색만으로 구분하지 않고 범례 기호, 세그먼트 사이 2px 간격, 툴팁의 건수 표기를 반드시 함께 둔다.
- **그림 바닥** (`media-well`): 이미지 비교 칸 바탕. **스크롤바** (`scroll-thumb`).

### Named Rules

**The Fixed Meaning Rule.** 빨강은 생성·증가, 파랑은 삭제·감소만 뜻한다. 오류와 위험에는 절대 빨강을 쓰지 않는다. 오류·경고는 반전 띠와 경고 아이콘으로 알린다.

**The Yellow Is Attention Rule.** 노랑은 "지금 내가 보고 있는 것"(선택, 포커스)에만 쓴다. 상태, 경고, 강조 장식에 노랑을 쓰지 않는다.

**The Two Dialects Rule.** 메인 창의 변동은 시세 관례(빨강▲/파랑▼), 변경 내용 패널의 Diff는 git 관례(초록+/빨강−)를 따른다(결정 B). 두 방언은 각자 영역에서만 쓰고 섞지 않는다. 두 방언 모두 기호를 함께 단다. 시세 기호(▲ ▼ ● ✕)는 Diff 영역에 쓰지 않는다. 복합 문서 항목 태그도 Diff 체계(`+ 추가`, `± 교체`)를 따른다.

**받아들인 위험 (결정 B).** `up`(시세 빨강)과 `del`(Diff 빨강)은 눈으로 거의 구분되지 않는다. 뜻이 다른 두 빨강은 색이 아니라 영역(메인 창 변동 대 변경 내용 패널 Diff)과 기호(▲ 대 + / −)로 구분한다. 한 화면 한 영역에 두 빨강을 나란히 두지 않는다.

**The Glyph Always Rule.** 색이 붙는 모든 이벤트와 Diff 줄에는 기호가 함께 간다. 색을 빼도 뜻이 읽혀야 한다.

### 미결: 라이트 테마 (P1)

라이트 테마는 결정되지 않았다. 의도한 번역은 "신문 증권면": 흰 종이 바탕에 같은 빨강/파랑 역할, 검은 괘선이다. 토큰 세트는 아직 없으며, 라이트 값을 만들 때 이 문서를 다시 갱신한다.

## Typography

**Body Font:** Ubuntu (Noto Sans KR, Noto Sans CJK KR, Cantarell, system sans로 대체)
**Label/Mono Font:** Ubuntu Mono (Noto Sans Mono, DejaVu Sans Mono로 대체)

**Character:** Ubuntu 산세리프가 이름과 문장을, Ubuntu Mono가 숫자를 맡는다. 고정폭은 데이터와 측정값에만 써서 숫자 열이 자릿수대로 줄을 맞춘다.

### Hierarchy
- **Title** (600, 16px): 변경 내용 패널의 파일 이름, 빈 상태 제목.
- **Row Name** (500, 14px): 목록의 파일 이름. 폴더는 600. 현재 경로의 마지막 브레드크럼도 600/14px.
- **Heading** (600, 13px): 하단 패널 탭, "이번 세션" 같은 구역 제목.
- **Body** (400, 13px, 1.45): 기본 글자, 트리 노드, 버튼.
- **Label** (500, 12px): 열 머리글(흐린 잉크), 지표 라벨, 패널 메타, 칩, 상태 표시줄.
- **Group Label** (600, 11px, 흐린 잉크): 사이드바의 "즐겨찾기 / 폴더 / 시스템" 묶음 이름.
- **Data** (mono, 13px, tnum): 크기, 변동, 수정 시각, 권한. 변동 열에 색이 붙으면 600.
- **Data Dense** (mono, 12.5px, 1.6, tnum): 줄 Diff, 이벤트 로그 행.
- **Axis** (mono, 11px): 차트 축 라벨(MB, HH:MM). 현재가 라벨은 같은 크기 600.
- **Event Code** (mono, 12px, 자간 0.02em): 목록의 이벤트 열(`▲ MODIFY`).
- **Figure** (mono 600, 17px): 헤더바 실시간 지표 숫자. **Figure Large** (mono 600, 19px): 세션 집계 숫자. 기호는 13px로 숫자 앞에 붙는다.

### Named Rules

**The Mono Is For Numbers Rule.** 고정폭은 데이터와 측정값(크기, 시각, 권한, 해시, 경로, Diff 본문, 지표)에만 쓴다. 제목·버튼·안내 문장은 산세리프다.

**The Contrast Not Boxes Rule.** 위계는 16/14/13/12/11px와 400/500/600 굵기 대비로 만든다. 묶음을 강조하려고 상자나 바탕을 추가하지 않는다.

## Layout

창은 위에서 아래로 다섯 줄이다: 헤더바 48px, 탭 줄 34px, 작업 영역(남는 높이), 이벤트 로그 232px, 상태 표시줄 28px. 작업 영역은 세 칸이다: 사이드바 240px, 파일 목록(남는 폭), 변경 내용 패널 440px. 패널은 헤더바 토글로 접으며, 접으면 목록이 폭을 가져간다. 하단 패널은 탭 [이벤트 로그 | 변경량 · 1분봉]으로 바뀌는 왼쪽 칸(남는 폭)과 세션 집계 260px 두 칸이다. 최소 창 폭은 1024px.

목록 열 폭: 이름(남는 폭), 크기 92px, 변동 112px, 이벤트 96px, 수정 시각 122px, 권한 104px. 크기·변동은 오른쪽 정렬.

행 높이: 목록 34px, 열 머리글 32px, 로그 24px, 하단 패널 도구줄 38px. 컨트롤 높이: 버튼·검색 30px, 띠 안 버튼 26px, 칩 24px.

간격은 4/6/8/12/16px 리듬이다. 셀 좌우 12px, 패널 안쪽 16px, 트리 깊이당 들여쓰기 14px. 빈 상태 블록만 56px 32px 여백에 폭 520px 이하.

창 크기 대응:
- 폭 1439px 이하: 패널 380px.
- 폭 1279px 이하: 사이드바 200px, 패널 320px, 헤더 검색 160px, 반영 지연 지표 숨김, 목록의 이벤트·권한 열 숨김.
- 높이 800px 이하: 로그 196px.

## Elevation & Depth

평면이다. 깊이는 명도 단계(`media-well` < `bg` < `bg-2` < `raise` < `hover`)와 1px 괘선으로만 낸다. 그림자는 화면 위에 떠서 다른 내용을 가리는 두 요소에만 쓴다.

### Shadow Vocabulary
- **떠 있는 층** (`box-shadow: 0 8px 24px rgba(0,0,0,.45)`): 컨텍스트 메뉴, 토스트, 차트 툴팁. 테두리는 1px `line-float`.
- **떠 있는 창** (`box-shadow: 0 12px 32px rgba(0,0,0,.55)`): 트레이 요약 창. GTK에서는 창 관리자·CSD 장식이 그리는 그림자이므로 직접 그리지 않는다(시안은 근사치).
- 그 외에는 그림자를 쓰지 않는다.

### Named Rules

**The Flat Board Rule.** 고정된 면(헤더, 목록, 패널, 로그)에는 그림자가 없다. 구획은 1px 괘선이고, 표면 차이는 명도 한 단계다.

## Shapes

모서리는 작고 각지다. 버튼·입력·Diff 덩어리·그림 칸은 4px(`sm`), 메뉴·토스트·요약 창은 6px(`md`), 코드 조각은 3px(`xs`), 스켈레톤 막대는 2px(`hair`)다. 둥근 알약(12px `pill`)은 로그 거르기 칩에만 쓴다. 원형은 감시 표시 점(메인 창 7px, 요약 창 9px) 하나다. 행과 구역은 모서리 없이 괘선으로만 나뉜다. 선택은 테두리 상자가 아니라 위아래 두 줄의 1px 노랑 괘선이다.

## Components

### Headerbar
- **구성:** 이동 버튼 묶음(뒤로·앞으로·상위), 브레드크럼, 폴더 검색(220px), 오른쪽 실시간 지표(감시 경로, 최근 1분 이벤트, 반영 지연 P95), 패널 토글·메뉴.
- **지표:** 라벨은 Label/흐린 잉크, 숫자는 Figure/잉크. 숫자만 고정폭이다.
- **브레드크럼:** 상위 경로는 흐린 잉크, 현재 위치는 잉크 600/14px. 구분 셰브런 12px.

### Buttons
- **Shape:** 4px 모서리, 1px `line` 테두리, 투명 바탕, 높이 30px, 아이콘만 있으면 최소 폭 30px.
- **기본:** `ink-2` 글자. **Hover:** `hover` 바탕 + `ink` 글자. **비활성:** 불투명도 40%.
- **눌린 토글:** `hover` 바탕, 테두리 `#3a4a5e`(일회성 값).
- **Primary:** 바탕 없이 테두리만 `ink-2`로 밝히고 글자는 `ink`. 확정 버튼(되돌리기, 복원)에 쓴다.
- **포커스:** 2px `sel` 링, 안쪽으로 2px 들여 그린다(outline-offset −2px).

### Tabs
- 탭 줄은 `bg` 바탕, 탭 사이 `line-soft` 괘선. 기본 `dim` 글자, 선택 탭은 `ink` 글자와 아래 2px `sel` 밑줄. 닫기 버튼 12px.

### Sidebar
- 묶음 이름은 Group Label. 노드는 Body/`ink-2`, 호버 시 `hover` 바탕.
- **선택 노드:** `sel-wash` 바탕 + 위아래 1px `sel` 괘선. 옆 줄무늬는 없다.
- **트리 변동:** 폴더 오른쪽에 하위 변동을 고정폭 12px로(`▲ 7`, `→ 1`), 시세 색을 따른다.
- **감시 표시:** 7px 점. 감시 중은 `ink` 채운 점(흰 점), 감시 안 함은 `dim` 1px 테두리 빈 점. 빨강은 쓰지 않는다(빨강은 생성·증가 전용).

### File List (시그니처 화면)
- **열 머리글:** `bg` 바탕, Label/흐린 잉크, 아래 1px `line`. 정렬 중인 열은 `ink`와 10px 셰브런.
- **행:** 34px, 행 사이 1px `line-soft`. 이름 칸은 16px 종류 아이콘(흐린 잉크) + Row Name.
- **크기:** 파일은 `48.2 KB`처럼, 폴더는 흐린 `42개`.
- **변동:** 증가 `▲ +1.2 KB`(빨강 600), 감소 `▼ −41.0 KB`(파랑 600), 생성 `● 신규`(빨강), 삭제 `✕ 삭제`(파랑), 이동 `→ 1`과 보합 `—`(흐린 잉크). 음수 부호는 하이픈이 아니라 U+2212(−)다.
- **이벤트:** Event Code로 `▲ MODIFY`, `● CREATE`, `✕ DELETE`, `→ MOVE`, `◦ ATTRIB`. 색은 변동과 같은 규칙(MOVE·ATTRIB은 흐림).
- **수정 시각:** 오늘은 `HH:MM:SS`, 어제는 `어제 HH:MM`, 그 이전은 `MM-DD HH:MM`.
- **Hover:** `hover` 바탕. **선택:** `sel-wash` 바탕 + 위아래 1px `sel` 괘선. 옆 줄무늬 없음.
- **삭제되어 남은 행:** 글자 `dim`, 이름과 크기에 `down` 색 취소선. 약 30초 뒤 600ms 동안 사라지며 목록에서 빠진다(모션 감소 시 즉시). 선택된 행은 빼지 않는다.
- **오래된 목록(stale):** 감시 폴더가 사라지면(DELETE_SELF) 모든 행이 `dim`이 되고 잔상 바탕과 시세 색이 빠진다.

### Tick (시그니처 상호작용)
1. 외부 이벤트가 도착하면 그 행 전체 바탕이 `up-flash`/`down-flash`에서 `up-wash`/`down-wash`로 약 600ms 동안 내려앉는다. 곡선은 강한 ease-out(`cubic-bezier(.16,1,.3,1)`).
2. 변동 열은 부호 붙은 증감을 계속 보여 준다.
3. 같은 내용의 줄이 이벤트 로그 맨 위에 추가되고, 그 로그 줄도 `#243041`에서 투명으로 1.2s 동안 빠진다.
4. 잔상 바탕(wash)은 약 12초 뒤 걷히며, 걷힐 때 1.6s 동안 서서히 사라진다.
5. 보합 이벤트(MOVE, ATTRIB)는 플래시와 잔상이 없다.
6. 모션 감소 설정에서는 플래시와 로그 깜빡임 없이 잔상 바탕만 바로 칠해지고, 12초 뒤 바로 걷힌다.

### Bands (알림 띠)
- **반전 띠 (활성 오류·경고):** `ink` 바탕, `bg` 글자 500, 굵은 선(2px) 경고 아이콘, 오른쪽 끝에 `bg` 테두리 26px 버튼. 권한 오류("읽을 권한이 없습니다")와 감시 폴더 삭제(DELETE_SELF)에 쓴다. 목록 바로 위에 붙는다.
- **조용한 띠 (해결된 알림·안내):** `raise` 바탕, `ink` 글자, 아래 1px `line`. 다시 검사로 해결된 overflow 알림, 감시하지 않는 폴더 안내, 외부 삭제된 파일 설명에 쓴다. overflow 띠는 로그 위에 4px 8px 4px 12px, 12px 글자로 붙고 "확인"으로 닫는다.
- 두 띠 모두 빨강을 쓰지 않는다.

### Change-Detail Panel (변경 내용 패널)
- **머리:** 파일 이름(Title), 경로(mono 12px 흐림), 메타 줄(이벤트 기호·이름, `v6 → v7`, 직전 버전 시각), 동작 버튼(되돌리기, 전체 이력).
- **요약 줄:** 12px `ink-2`, 숫자는 mono 600(`+4 줄 추가`, `−2 줄 삭제`).
- **텍스트 파일:** 통합 줄 Diff. 열은 이전 줄 번호 34px, 현재 줄 번호 34px, 기호 16px, 본문. 추가 줄은 `add-wash` 바탕 + `add` 색 +, 삭제 줄은 `del-wash` 바탕 + `del` 색 −. 덩어리 머리(`@@ … @@`)는 `raise` 바탕 흐린 글자. 1px `line` 테두리, 4px 모서리.
- **이미지:** "나란히 / 겹쳐 밀기" 분할 버튼. 나란히는 두 칸 그리드(간격 8px), 이전 칸 테두리 `del` 50%, 현재 칸 `add` 50%, 아래 캡션(버전, 용량). 겹쳐 밀기는 현재 버전 위에 이전 버전을 슬라이더 위치에서 잘라 겹치고, 경계에 2px `ink` 손잡이선을 긋는다. 슬라이더 강조색은 `sel`. 바뀐 영역은 이미지 위에 어두운 잉크(#1d2733) 4px/3px 점선 상자로 표시한다. 노랑이 아니다(노랑은 선택·포커스 전용). 요약 줄에 크기·용량·바뀐 영역 수.
- **복합 문서(md, docx):** 텍스트 블록과 첨부 이미지별로 접을 수 있는 항목. 텍스트 블록은 단어 단위 삽입·삭제(`prose-ins`/`prose-del`, 앞에 + / − 기호), 표는 줄 Diff, 첨부 이미지는 교체면 나란히 비교, 추가면 한 칸에 "새 첨부". 항목 머리의 태그는 Diff 체계를 따른다: `+ 추가`는 `add` 초록, `± 교체`와 `수정`은 `ink-2`. 1366px 이하에서는 텍스트 블록을 접은 채로 시작한다.
- **바이너리:** 내용 비교 없이 종류, 마지막 크기, SHA-256, 보관 버전을 이름/값 두 열(값은 mono)로 보여 준다.
- **새 파일:** 이전 버전이 없다고 알리고 첫 버전 전체를 추가 줄로 보여 준다.
- **폴더:** 이 세션의 하위 변경을 로그와 같은 행 형식으로.
- **되돌리기 확인:** 패널 안에 1px `ink-2` 테두리 상자로 열리고, 지금 버전도 이력에 남는다고 알린다. 취소 버튼에 포커스가 먼저 간다.

### Bottom Panel Tabs (하단 패널 탭)
- 도구줄(38px) 왼쪽에 탭 두 개: [이벤트 로그 | 변경량 · 1분봉]. Heading(13px 600), 좌우 10px, 기본 `dim`, 호버 `ink`, 선택 탭은 `ink` 글자와 아래 2px `sel` 밑줄(창 탭과 같은 처리).
- ←/→로 탭을 바꾸고 포커스가 따라간다. 탭에 따라 도구줄 오른쪽이 바뀐다: 로그 탭은 칩과 거르기 검색, 차트 탭은 범례와 "새 창으로" 버튼(26px).
- 세션 집계 칸은 두 탭에서 그대로 남는다.

### Event Log
- 도구줄: 칩(전체 / 생성·삭제 / 수정 / 이동 / 속성), 경로 거르기 검색(200px, 26px).
- **칩:** 24px 알약, 1px `line` 테두리, `dim` 글자. 눌린 칩은 `ink` 글자와 `ink-2` 테두리.
- **행:** Data Dense, 24px. 시각 `HH:MM:SS.mmm`(흐림, 118px), 이벤트(600, 시세 색, 110px), 경로, 값(오른쪽 정렬, 150px). 행을 누르면 목록에서 해당 파일을 선택한다. 최대 500줄.
- **세션 집계:** 생성·수정·삭제·이동·속성 건수를 Figure Large로, 기호를 앞에 붙인다. 생성·수정은 `up`, 삭제는 `down`, 이동·속성은 `dim`.
- **범위(2026-11-26 사용자 결정):** 이벤트 로그와 세션 집계는 현재 탭에서 열린 폴더와 그 하위 경로의 이벤트만 보인다. 폴더를 옮기면 그 폴더 기준으로 다시 그린다(세션 시작 이후 이벤트, 메모리 기록에서 다시 계산). 이동 이벤트는 원래 경로나 새 경로 중 하나가 범위 안이면 포함한다. 이력 저장 폴더(`$XDG_DATA_HOME/filescope`) 아래 이벤트는 어디에도(로그, 집계, 1분봉, 헤더 지표) 나타나지 않는다. 1분봉과 헤더 지표는 감시 전체 기준 그대로다.

### Change Volume Chart (변경량 · 1분봉)
감시 폴더 총용량을 시세처럼 1분 캔들로 본다. 시가 = 그 분의 시작 용량, 고가/저가 = 분 안 극값, 종가 = 분 끝 용량. 거래량 = 그 분의 이벤트 수(생성·수정·삭제). 최근 30분을 보여 준다.
- **범례:** 12px `ink-2`, 10px 견본(2px 모서리). "상승(용량 증가)" `up`, "하락(용량 감소)" `down`, 1px `line` 구분선, "거래량:" `up` ● 생성, `vol-mid` ▲▼ 수정, `down` ✕ 삭제.
- **영역:** 여백 왼쪽 12px, 오른쪽 92px(축), 위 12px, 아래 22px. 위 70%가 가격 영역, 8px 띄우고 나머지가 거래량 영역.
- **격자:** 가격 영역에 가로선 4개(1px `line-soft`), 거래량 바닥선 1개. 세로 격자는 없다.
- **봉:** 상승(종가 > 시가) `up`, 하락 `down`, 보합(종가 = 시가) `vol-mid`. 몸통 폭은 칸 폭의 56%, 3~12px, 모서리 1px, 최소 높이 1.5px. 심지 1.5px, 몸통과 같은 색. 이벤트가 없는 분은 봉도 거래량도 그리지 않는다(빈 칸으로 둔다).
- **거래량 스택:** 몸통과 같은 폭, 아래부터 생성(`up`) → 수정(`vol-mid`) → 삭제(`down`), 불투명도 0.85, 세그먼트 사이 2px 간격(각 칸 높이에서 2px를 뺀다, 최소 1px). 높이는 30분 중 최대 건수 기준.
- **축:** 오른쪽 y축에 MB 소수 셋째 자리(`182.402 MB`), 아래 x축은 5분마다와 마지막 칸에 `HH:MM`. 모두 Axis(mono 11px `dim`).
- **현재가:** 마지막 종가에 1px `ink-2` 3/3 점선을 가로로 긋고, 오른쪽 축에 반전 라벨(`ink` 바탕, `bg` 글자, mono 600 11px, 18px 높이, 2px 모서리)을 단다. 차트 안의 유일한 반전 요소이며 오류 표시가 아니다.
- **십자선과 툴팁:** 마우스를 올리거나 키보드로 고른 분에 1px `ink-2` 3/3 점선 세로선(가격 위부터 거래량 바닥까지). 마우스 호버 시 그 봉 몸통에 1px `ink` 테두리. 툴팁은 `raise` 바탕, 1px `line-float` 테두리, 4px 모서리, 떠 있는 층 그림자, 12px/1.55 글자, 숫자는 mono 600. 세 줄: `HH:MM · 종 N MB ▲ +N KB`(증감은 시세 색과 기호), `시 / 고 / 저`, `● 생성 N · ▲▼ 수정 N · ✕ 삭제 N`. 커서 오른쪽 12px, 차트 위 10px에 두고 축과 겹치지 않게 막는다.
- **키보드:** 차트는 포커스를 받는다(포커스 링 2px `sel`). ←/→로 봉을 옮기고(처음 누르면 마지막 봉), Esc나 포커스 이탈로 십자선과 툴팁을 닫는다.
- **실시간:** 외부 이벤트가 오면 마지막 봉(새 분이면 새 봉)의 종가·고저·거래량이 바로 갱신되고 30개를 넘으면 가장 오래된 봉이 빠진다. 접근성 이름은 "감시 폴더 총용량 1분봉 차트".

### Statusbar
- `raise` 바탕, 위 1px `line`, Label/흐린 잉크. 항목 수, 선택, 오른쪽에 이력 보관 용량, 디스크 여유, inotify watch 사용량(mono).

### Menu & Toast
- **컨텍스트 메뉴:** `raise` 바탕, 1px `line-float` 테두리, 6px 모서리, 떠 있는 층 그림자, 최소 220px. 항목 오른쪽에 단축키(mono 11px 흐림). 키보드 ↑↓, Esc로 닫고 행으로 포커스를 돌린다.
- **파일 목록 메뉴 항목(2026-11-26 사용자 결정):** 행 위 우클릭은 기본 앱으로 열기, 텍스트 편집, 이름 변경 F2, 복사 Ctrl+C, 잘라내기 Ctrl+X, 붙여넣기 Ctrl+V, 휴지통으로 이동 Delete, 구분선, 새 파일 Ctrl+N, 새 폴더 Ctrl+Shift+N. 빈 곳 우클릭은 행을 고르지 않고 새 파일, 새 폴더, 붙여넣기(클립보드가 비면 비활성)만 보인다. 감시하지 않는 폴더면 "이 폴더 감시 시작"을 덧붙인다. Shift+F10·메뉴 키도 같다.
- **새로 만들기 버튼:** 헤더바 주소창 오른쪽에 26px 아이콘 버튼(`list-add-symbolic`, 접근성 이름 "새로 만들기"). 누르면 새 파일 / 새 폴더 두 항목 메뉴가 열린다.
- **토스트:** 로그 위 44px에 가운데 정렬, 조용한 스타일(`raise` 바탕, `ink` 글자, 1px `line-float` 테두리, 떠 있는 층 그림자), "실행 취소" 버튼(26px), 5초 뒤 사라진다. 반전 스타일은 진행 중인 오류·경고 전용이라 토스트에 쓰지 않는다. 200ms ease-out으로 8px 올라오며 나타난다.

### Tray Icon (트레이 아이콘)
- 단색 symbolic 아이콘(18px, 1.5px 선). 상태는 색이 아니라 모양으로 구분한다.
  - 감시 중: 폴더 + 오른쪽 위 채운 점.
  - 일시 정지: 폴더 + 정지 막대 두 줄.
  - 대기열 넘침·오류: 폴더 + 느낌표. 사용자가 요약 창을 열어 확인하면 감시 중 아이콘으로 돌아간다(안내 띠는 창에 남는다).
- accessible name에 상태를 넣는다("FileScope: 감시 중").

### Tray Menu (네이티브 메뉴)
- AppIndicator가 띄우는 GtkMenu이며 시스템 Yaru 테마가 그린다. FileScope는 스타일하지 않고 항목 구성과 순서만 정한다. 시안의 메뉴 모양(`--sys-*` 값)은 근사치이며 토큰이 아니다.
- 순서(구분선으로 묶음):
  1. 상태 한 줄(`감시 중 · 경로 3개`, `일시 정지됨 · 경로 3개`, `대기열 넘침 · 다시 검사함`)과 감시 경로 3줄. 모두 비활성 항목이다.
  2. 최근 변경 3건: 기호 + 파일 이름 + 이벤트 라벨, 오른쪽에 시각. 색은 없다. 변경이 없으면 "아직 바뀐 파일이 없습니다".
  3. 요약 열기, 메인 창 열기.
  4. 감시 일시 정지 / 감시 재개(상태에 따라 바뀜), 감시 폴더 변경….
  5. FileScope 종료.

### Summary Window (트레이 요약 창)
메인 창을 닫은 채 감시 상황을 한눈에 보는 작은 창이다. 메인 창과 같은 토큰과 규칙을 그대로 쓴다.
- **창:** 폭 360px, `bg` 바탕, 1px `line-float` 테두리, 6px 모서리, 떠 있는 창 그림자. 시안은 X11 기준으로 화면 오른쪽 위(상단 표시줄 아래 16px, 오른쪽 24px)에 둔다.
- **헤더바:** 40px, `raise` 바탕, 아래 1px `line`. 제목 "FileScope 요약"(Heading), 오른쪽 28px 닫기 버튼(`dim`, 호버 시 `hover` 바탕). Esc로도 닫는다.
- **상태 줄:** "감시 중" / "일시 정지됨"을 Title(16px 600)로. 앞에 9px `ink` 흰 점(감시 중) 또는 18px 정지 아이콘(일시 정지). 오른쪽에 "최근 1분 N건"(라벨 12px `dim`, 숫자 mono 14px 600 `ink`). 일시 정지 중이면 0.
- **감시 경로:** 행마다 폴더 아이콘(`dim`), 경로(Data, mono 13px `ink`), 오른쪽 범위("하위 폴더 포함"/"이 폴더만", 12px `dim`).  범위 오른쪽에 × 버튼(22px, 접근성 이름 "감시 중지: <경로>")으로 바로 해제한다(2026-11-26 사용자 결정). 위아래와 행 사이 1px `line-soft`.  하위 폴더에서 띠 버튼이나 우클릭 메뉴로 감시 중지를 누르면 그 폴더를 품은 감시 루트가 해제되므로, 현재 폴더와 루트가 다를 때는 확인 창("<루트 경로> 감시를 중지할까요? 하위 폴더 전체의 감시가 꺼집니다", 기본 포커스 [취소])을 거친다. 현재 폴더가 루트이면 바로 해제한다. 해제 토스트에는 경로를 넣는다("감시를 중지했습니다: <경로>")(2026-11-30 추천안 채택).
- **세션 집계:** 4칸 그리드(생성, 수정, 삭제, 이동). 라벨 11px `dim`, 숫자 Figure(mono 17px 600)에 12px 기호를 앞에 붙인다. 색은 메인 창 집계와 같고 0건은 `dim`. 아래 1px `line`.
- **최근 변경:** 구역 제목 12px 600 `ink-2`, 오른쪽에 "눌러서 변경 내용 보기"(`dim`). 최대 5행, 행 높이 44px, 행 사이 1px `line-soft`. 칸은 64px | 남는 폭 | 자동 | 64px:
  - 기호 + 한국어 라벨(`▲ 수정`, `● 생성`, `✕ 삭제`, `→ 이동`), mono 12px 600, 시세 색.
  - 파일 이름 14px 500, 아래 경로 mono 11px `dim`.
  - 증감(mono 12px 600, 시세 색, 음수는 U+2212).
  - 시각 `HH:MM:SS`(mono 12px `dim`).
  - 틱 플래시와 12초 잔상은 메인 창과 같다(600ms, 걷힐 때 1.6s, 모션 감소 시 플래시 없음). 삭제 행은 이름에 `down` 취소선과 `dim` 글자.
  - 행을 누르면 메인 창을 열고 그 파일을 선택해 변경 내용 패널을 보여 준다.
  - 변경이 없으면 "아직 바뀐 파일이 없습니다"(14px `ink`)와 안내 문장(`ink-2`).
- **상태 띠:** 집계 아래에 들여 붙는 조용한 띠(`raise` 바탕, 1px `line` 테두리, 4px 모서리, 12px `ink-2` 글자, 아이콘은 `ink`). 일시 정지 안내(정지 아이콘), 대기열 넘침 후 재검사(경고 아이콘 + mono 시각). 둘 다 해결됐거나 사용자가 의도한 상태라 반전 띠를 쓰지 않는다.
- **일시 정지 상태:** 최근 변경과 집계를 불투명도 55%로 흐린다.
- **하단 버튼:** 32px 높이, 좌우 12px. [폴더 변경] [일시 정지 / 감시 재개] 왼쪽, [메인 창]은 primary(`ink-2` 테두리, `ink` 글자)로 오른쪽 끝.
- **토스트:** 창 오른쪽 아래, 조용한 스타일(`raise`, 1px `line-float`), 버튼 없이 3.2초.

### R2 화면 (검색·휴지통·이력·미리보기)
시안: `docs/design/prototype/r2-screens.html`(U-10, 2026-11-25 사용자 승인). 새 토큰·컴포넌트 없이 위의 목록 행, 칩, 띠, 확인 상자, 패널 머리를 다시 쓴다.
- **주소 입력(U-11):** 머리줄 오른쪽 칸은 "이 폴더에서 검색" 전용. 주소는 Ctrl+L 또는 경로 표시줄 클릭으로 경로 표시줄 자리가 mono 입력칸(`sel` 테두리)으로 바뀌고, 아래에 자동 완성 목록(메뉴 스타일), Enter 이동·Esc 취소.
- **검색 결과:** 입력하면 가운데 목록이 결과 목록으로 바뀌고 탭 이름은 `검색: <질의>`. 열은 이름(일치 부분은 700 + `ink-2` 밑줄, 노랑 아님), 위치(mono 12px `dim`, 감시 루트 기준 상대 경로), 크기, 수정 시각. 목록 위 조용한 띠: 진행 중은 스피너 + "찾는 중…" + 찾은 수(mono) + [취소 Esc], 완료는 검색 아이콘 + "N개 찾음" + 살펴본 폴더·접근 불가 수(mono, 접근 불가가 100개를 넘으면 "100+") + [폴더로 돌아가기 Esc]. 폴더·접근 불가 수는 search 계약상 완료 Summary에만 있다(2026-11-26 Coordinator 결정). 띠 아래 종류 칩 줄: 결과에 나온 확장자별 칩(`.md 4`, 개수는 mono `dim`), 여러 개 켤 수 있고 켜진 칩이 있으면 "거르기 해제". 결과 Enter → 그 폴더로 이동해 항목 선택. 결과 없음은 빈 상태(이름만 찾고 내용은 찾지 않는다는 설명, 건너뛴 폴더 수, 상위 폴더에서 다시 찾기).
- **휴지통:** 사이드바 "휴지통 N"을 누르면 가운데 목록이 휴지통으로 바뀐다(경로 표시줄 "휴지통"). 도구줄: 제목, 개수·용량·선택 수, 오른쪽 [복원] [영구 삭제…](선택 없으면 비활성) [휴지통 비우기…]. 열은 선택 체크, 이름, 원래 위치(mono `dim`), 삭제 시각(기본 내림차순), 크기. 오른쪽 패널은 원래 위치, 보관 버전 수, [원래 위치로 복원](primary). 복원 충돌은 반전 띠 + [원래 폴더 열기], 덮어쓰지 않는다. 빈 휴지통은 빈 상태 문구, 비우기 비활성.
- **영구 삭제·비우기 확인:** 이 화면만 모달(alertdialog, 배경 어둡게). 경고 아이콘 + 질문 제목, 개수·용량과 되돌릴 수 없다는 설명, 첫 이름 상자(mono, "외 N개"), [취소](기본 포커스, Esc) [N개 영구 삭제](반전: `ink` 바탕 `bg` 글자).
- **전체 이력:** 변경 내용 패널 본문이 버전 목록으로 바뀐다. 위에 "← 변경 내용으로", 제목 "전체 이력 · 보관 N개 · 용량". 표 열은 버전(mono 600, 최신에 "현재"), 시각·이벤트 기호, 크기, 변동(시세 색, 오른쪽 정렬). 행 선택은 노랑 선택선, Enter → 그 버전과 현재 비교. 아래에 보관 한도 안내(`dim`).
- **삭제된 파일:** 패널 머리 `✕ 삭제`·시각·마지막 버전, 동작 [vN 복원](primary) [전체 이력], 본문은 이름/값 표(종류, 마지막 크기, SHA-256, 보관 버전). 버전이 없으면 빈 상태 "복구할 버전이 없습니다"와 이유.
- **이력 끔:** 목록 위 조용한 띠(경고 아이콘, 나머지 기능은 된다는 문장, [자세히]), 상태 표시줄의 "이력 보관" 자리에 경고 아이콘 + "이력 꺼짐"(`ink`). 패널은 빈 상태로 이유(이력 폴더 경로 mono)와 회복 방법.
- **미리보기·편집:** 패널 머리 동작에 [변경 내용] [미리보기] 전환. 미리보기는 모드 줄(자물쇠 "읽기 전용", 인코딩·줄 수·크기, [편집 F4]) 아래 mono 코드 상자(줄 번호 38px). 편집 중은 상자 테두리 `sel`, 현재 줄 `hover` 바탕, 머리에 "● 저장 안 됨"(mono 600)과 편집 기준 버전, [저장 Ctrl+S](primary) [편집 취소]. 4 MiB 초과·비 UTF-8/NUL은 빈 상태로 이유와 크기, [기본 프로그램으로 열기].
- **저장 충돌(E07):** 패널 안 확인 상자(되돌리기 확인과 같은 형식, 모달 아님). 제목 "편집하는 동안 다른 프로그램이 이 파일을 바꿨습니다", 편집 기준과 디스크 지금의 버전·시각·크기를 이름/값 두 줄로, [취소](기본 포커스) [다시 읽기] [덮어쓰기…]. 덮어쓰기는 같은 상자 아래에 2단계 확인(이전 버전도 이력에 남는다는 설명, [돌아가기](포커스) [vN 위에 덮어쓰기](반전)). 충돌 중 편집 상자는 55% 흐림.
- **트레이 감시 경로 4개 이상:** 요약 창은 3개만 보이고 마지막 줄 "› 외 N개 경로 더 보기"(누르면 펼침, "접기"), 펼치면 최대 7행 뒤 이 목록만 스크롤. 네이티브 메뉴는 펼칠 수 없으므로 3개 뒤 비활성 줄 "외 N개 경로 (요약에서 보기)".

### R3 화면 공통
HTML 시안 없이 이 문서 본문이 R3 화면의 기준이다(2026-11-30 Coordinator가 사용자 위임으로 추천안 채택). 새 색 토큰은 없다. 위의 목록 행, 칩, 띠, 분할 버튼, 패널 머리, 확인 상자, 코드 상자, 스켈레톤을 다시 쓴다. 동작 계약은 `docs/DESIGN.md` 인터페이스 §7 "R3 추가"이고, 이 절은 모양·문구·키보드·상태를 정한다.
- **색 규칙(2026-11-30 추천안 채택):** 새 화면 요소(Git 상태 열, treemap, 사용량 막대, 브랜치 표시)에는 시세 색과 git 색을 쓰지 않고 명도 단계(`bg-2` < `raise` < `hover`)와 `ink-2`·`dim` 글자, 기호로만 구분한다. 시세 색은 지금처럼 변동·이벤트 표기(타임라인의 이벤트·버전 변동 포함)에만, git 색은 변경 내용 패널의 비교(바이너리 HEX 포함)에만 쓴다.
- **상태 공통(2026-11-30 추천안 채택):** 불러오는 중은 스켈레톤(States와 같은 막대), 진행 중인 긴 작업은 스피너가 든 조용한 띠 + [취소 Esc], 실패는 반전 띠(경고 아이콘, 메시지 첫 줄, 다시 시도 버튼), 결과 없음은 빈 상태 블록(Title + `ink-2` 설명 + 다음 행동 버튼)이다. 숫자(개수, 크기, 시각, 오프셋, 해시)는 모두 mono다.
- **접근성 공통(2026-11-30 추천안 채택):** 아이콘만 있는 버튼은 아래에 적은 접근성 이름을 단다. 입력칸은 보이는 라벨과 `mnemonic-widget`으로 묶는다. 오류는 색이 아니라 경고 아이콘 + 문장으로 알리고, 띠가 나타나면 ATK 알림(`AtkObject` 이름 변경)으로 읽힌다. Tab 순서는 화면 위에서 아래, 왼쪽에서 오른쪽이다.

### R3 검색 조건 (SRC-002/005~009/012)
R2 검색 결과 화면에 조건 줄을 더한다. 헤더바 검색 칸(220px)은 그대로다.
- **실시간 검색(2026-11-30 추천안 채택):** 검색 칸과 조건 칸 어느 것이든 바뀌면 300ms 뒤 다시 찾는다. 대기 중에는 검색 칸 안 오른쪽에 `dim` "…"를 두고, 찾기 시작하면 R2 진행 띠("찾는 중…")로 바뀐다. 검색 칸을 비우면 결과를 비우고 폴더 목록으로 돌아간다. 이름 칸이 비어 있으면 다른 조건만으로는 찾지 않는다(조건 줄에 "이름을 입력해야 찾습니다. 이름을 모르면 glob `*`" 안내, `dim`).
- **조건 버튼:** 검색 칸 바로 오른쪽 30px 아이콘 버튼(거르기 아이콘 `view-filter-symbolic`, 테마에 없으면 `preferences-system-symbolic`, 접근성 이름 "검색 조건"). 조건이 하나라도 켜져 있으면 버튼 옆에 mono 12px `ink` 숫자(`2`)를 붙이고 눌린 토글 모양을 유지한다. Ctrl+Shift+F로도 연다. 검색 결과 화면이 아니면 누를 때 검색 칸에 포커스를 먼저 준다.
- **조건 줄:** 검색 결과의 조용한 띠 아래, 종류 칩 줄 위에 `GtkRevealer`로 열리는 두 줄(각 38px, `bg` 바탕, 아래 1px `line`, 좌우 12px). 라벨은 Label(12px `dim`), 입력은 26px 높이·1px `line` 테두리·4px 모서리, 포커스는 `sel` 테두리.
  - 1줄: "이름 방식" 분할 버튼 [부분 일치 | glob | 정규식](segmented, 접근성 이름 "이름 방식: 부분 일치" 등), 간격 16px, "내용"(입력 200px, placeholder "파일 안의 글자", 접근성 이름 "내용 포함 문자열").
  - 2줄: "크기"(최소 입력 72px mono 오른쪽 정렬 + 단위 콤보 [B | KB | MB | GB] 56px, "~", 최대 입력 + 단위, 접근성 이름 "최소 크기"·"최대 크기"), 간격 16px, "수정 날짜"(시작·끝 입력 각 96px mono `YYYY-MM-DD`, 오른쪽 22px 달력 버튼은 `GtkCalendar` 팝오버, 접근성 이름 "수정 날짜 시작"·"수정 날짜 끝"·"달력 열기"), 오른쪽 끝 [조건 지우기](26px, 켜진 조건이 없으면 비활성).
  - 끝 날짜는 그날 하루를 포함한다(화면 값 + 1일 00:00을 modified_before로). 크기 단위는 1024 배수다.
  - 1279px 이하 폭에서는 2줄의 크기와 날짜를 각각 한 줄로 내려 세 줄이 된다.
- **입력 오류(2026-11-30 추천안 채택):** 정규식 컴파일 실패, glob·정규식인데 이름이 빔, 최소 > 최대, 시작 ≥ 끝, 날짜 형식 오류는 그 칸 테두리를 `ink`로 바꾸고 칸 안 오른쪽에 `dialog-warning-symbolic`(접근성 설명에 이유)을 단다. 결과 목록 위 진행 띠 자리는 반전 띠 "조건을 확인하세요: <start Error 메시지>"가 되고 이전 결과는 지운다(목록 자리는 비워 두고 빈 상태를 띄우지 않는다). 빨강은 쓰지 않는다.
- **완료 줄:** R2 완료 띠에 내용 조건이 있을 때만 "· 내용 건너뜀 N"(mono)을 더한다. 건너뜀이 1 이상이면 [자세히]의 팝오버에 이유("4 MiB 초과, 텍스트가 아님(UTF-8 아님·NUL), 읽기 실패 파일은 내용을 보지 않았습니다")를 적는다.
- **결과 행:** R2와 같다. 정규식·glob이면 이름 강조를 하지 않는다(일치 범위를 계산하지 않음). 내용으로 찾은 행에는 위치 칸 뒤에 `dim` "내용 일치"를 덧붙이지 않는다(줄 위치는 범위 밖).
- **결과 없음:** R2 빈 상태 문구를 조건에 맞게 바꾼다. "조건에 맞는 파일이 없습니다", 켜진 조건 요약(mono, 예 `glob *.md · ≥ 1 MB · 내용 "TODO"`), [조건 지우기] [상위 폴더에서 다시 찾기].
- **키보드:** Ctrl+F 검색 칸 → Tab 조건 버튼 → (열려 있으면) 이름 방식 → 내용 → 최소 크기 → 단위 → 최대 크기 → 단위 → 시작 날짜 → 달력 → 끝 날짜 → 달력 → 조건 지우기 → 결과 목록. 이름 방식 분할 버튼은 ←/→로 바꾼다. Esc는 조건 칸 안에서는 조건 줄을 닫고 검색 칸으로, 결과 목록에서는 R2처럼 진행 중이면 취소, 끝났으면 폴더로 돌아간다.

### R3 휴지통 (TRASH-004/007/008/011)
R2 휴지통 화면에 거르기와 복원 위치 선택을 더한다.
- **삭제 시각 정렬(2026-11-30 추천안 채택):** "삭제 시각" 열 머리글을 누르거나 머리글에 포커스를 두고 Enter/Space로 내림차순 ↔ 오름차순을 바꾼다(정렬 중 열은 `ink`와 10px 셰브런). 시각은 목록 수정 시각과 같은 표기. 삭제 시각이 없는 항목은 `dim` "—"이고 방향과 관계없이 맨 뒤에 둔다. 다른 열(이름, 원래 위치, 크기)도 같은 방식으로 정렬할 수 있다.
- **거르기(2026-11-30 추천안 채택):** 도구줄 제목 오른쪽에 거르기 칸(200px, 26px, placeholder "이름·원래 위치 거르기", 접근성 이름 "휴지통 거르기")과 [삭제 날짜 ▾] 버튼(26px, 접근성 이름 "삭제 날짜 범위"). 버튼은 팝오버를 연다: 분할 버튼 [전체 | 오늘 | 7일 | 30일 | 직접 지정], "직접 지정"이면 시작·끝 날짜 입력(검색 조건과 같은 형식). 범위가 켜지면 버튼 글자가 범위(`11-01 ~ 11-30`, mono)로 바뀐다. 입력은 바로(대기 없이) 메모리에서 거른다. 개수 표시는 "N개 중 M개 · 용량"으로 바뀐다. 거르기는 선택을 지우지 않지만, 숨겨진 선택 항목은 선택 수에서 빼고 복원·삭제 대상에도 넣지 않는다.
- **거르기 결과 없음:** 빈 상태 "거르기에 맞는 항목이 없습니다" + [거르기 해제]. 휴지통 자체가 빈 상태(R2)와 구분한다.
- **복원 버튼:** 도구줄 [복원]을 분할 버튼으로 바꾼다: [원래 위치로 복원] + [▾](접근성 이름 "복원 방법") 메뉴의 "다른 위치로 복원…". 오른쪽 패널에도 [원래 위치로 복원](primary) 아래 [다른 위치로 복원…]을 둔다. 원래 정보가 깨진 항목(info_missing)은 원래 위치 복원을 비활성으로 두고 패널에 "원래 위치 정보가 없어 다른 위치로만 복원할 수 있습니다"(`ink-2`).
- **다른 위치로 복원:** `Gtk::FileChooserDialog`(폴더 선택), 제목 "복원할 폴더 선택", 확정 버튼 "여기에 복원", 시작 폴더는 현재 탭 폴더. 끝나면 토스트 "N개를 <폴더 경로>에 복원했습니다"와 [폴더 열기].
- **복원 충돌(2026-11-30 추천안 채택):** 제출 전에 충돌을 찾고, 있으면 R1 붙여넣기 충돌 대화상자를 그대로 쓴다. 제목만 "복원할 위치에 같은 이름이 있습니다", 버튼은 [건너뛰기] [둘 다 유지] [덮어쓰기…] [취소](기본 포커스). "둘 다 유지"는 `이름 (1).확장자` 규칙을 설명 줄에 적는다. 덮어쓰기는 같은 대화상자 아래 2단계 확인(R2 저장 충돌과 같은 형식): "기존 항목은 영구 삭제하지 않고 휴지통으로 옮긴 뒤 복원합니다", [돌아가기](기본 포커스, Enter는 돌아가기) [덮어쓰기](반전). R2의 "복원 충돌 반전 띠"는 이 대화상자로 바뀐다. 일부 항목만 실패하면 반전 띠 "N개를 복원하지 못했습니다" + [자세히](항목별 이유 목록).
- **키보드:** 도구줄 거르기 칸 → 삭제 날짜 → 원래 위치로 복원 → 복원 방법 ▾ → 영구 삭제… → 휴지통 비우기… → 목록. 목록에서 Space는 선택 체크, Enter는 원래 위치로 복원, Shift+Enter는 다른 위치로 복원, Ctrl+F는 거르기 칸. 거르기 칸 Esc는 칸을 비운다.

### R3 이력 (HIS-002/003/006/010/015)
R2 "전체 이력"(변경 내용 패널)을 시간순 타임라인으로 바꾸고, 폴더 이력·체크포인트·바이너리 비교를 더한다.
- **파일 타임라인(2026-11-30 추천안 채택):** 머리는 "← 변경 내용으로", 제목 "전체 이력 · 보관 N개 · 용량", 이름이 바뀐 적 있으면 둘째 줄 "이전 이름: notes.md ← draft.md"(mono 12px `dim`, 최신 먼저). 오른쪽 분할 버튼 [모두 | 버전만](접근성 이름 "타임라인 보기"). 행(24px, Data Dense)은 시각 `MM-DD HH:MM:SS`(mono `dim`, 118px) | 종류 칸 | 내용 | 값(오른쪽 정렬):
  - 버전: `v7`(mono 600, 최신에 "현재"), 크기, 변동(R2 전체 이력과 같이 시세 색과 기호). Enter → 그 버전과 현재 비교.
  - 이벤트: 이벤트 로그와 같은 기호·이름·색(`▲ MODIFY`), 크기 증감.
  - 이름 변경: `→ 이름 변경` + "draft.md → notes.md"(mono). 행 아래 1px `line` 괘선으로 이전 이름 구간을 나눈다. 이전 이름 구간의 버전 행은 내용 칸 뒤에 `dim` "(notes.md)"처럼 그때 이름을 붙인다.
  - 감시 공백: `┄ 감시 공백` + "HH:MM ~ HH:MM"(진행 중이면 "~ 지금"), 전체 `dim`. "이 사이 변경은 기록되지 않았습니다" 설명은 행 툴팁과 접근성 설명.
  - 체크포인트: `⚑ 체크포인트` + 이름(Body `ink`). 누르면 아래 체크포인트 비교로 간다.
  - truncated이면 맨 아래 [더 보기](26px, 접근성 이름 "이전 기록 더 보기"), 불러오는 동안 스피너 + "불러오는 중…".
- **이전 이름 버전 되돌리기(HIS-015):** 이전 이름 구간의 버전을 고르고 [되돌리기]를 누르면 R2 되돌리기 확인 상자와 같다. 문장만 "notes.md 시절 v3 내용으로 지금 doc.md를 되돌립니다"로 이름 둘을 함께 적는다.
- **폴더 이력(HIS-003):** 목록에서 폴더를 고르면 패널 동작에 [폴더 이력]이 생긴다. 제목 "폴더 이력 · <폴더 이름>", 같은 타임라인 행에 내용 칸이 감시 루트 기준 상대 경로(mono)다. 이름 변경은 "a/ → b/". Enter → 그 파일의 버전과 현재 비교(파일이 지금 없으면 삭제된 파일 패널).
- **체크포인트(HIS-006, 2026-11-30 추천안 채택):** 폴더 이력 머리에 분할 버튼 [타임라인 | 체크포인트]와 [체크포인트 만들기](primary 아님, 26px). 메인 메뉴와 폴더 우클릭 메뉴에도 "체크포인트 만들기…". 감시 루트 밖이면 비활성이고 툴팁 "감시 중인 폴더에서만 만들 수 있습니다".
  - 만들기: 패널 안 확인 상자(되돌리기 확인 형식, 모달 아님). 제목 "체크포인트 만들기", 라벨 "메모"(입력, placeholder "예: 발표 리허설 전", 접근성 이름 "체크포인트 메모"), 오른쪽 아래 mono 11px `dim` "12 / 200 바이트", 설명 "지금 시각을 표시합니다. 버전을 따로 고정하지 않아 보관 한도에 따라 이전 버전이 정리될 수 있습니다"(`ink-2` 12px). [취소](기본 포커스) [만들기](primary). 메모가 비었거나 200바이트를 넘으면 [만들기] 비활성, 200바이트를 넘는 순간 바이트 표시를 `ink` 600과 경고 아이콘으로 바꾼다. 성공하면 토스트 "체크포인트를 만들었습니다: <메모>".
  - 목록: 행 44px, `⚑` + 메모(14px 500), 아래 시각(mono 11px `dim`), 오른쪽 "이후 변경 N개"(mono). 루트당 최대 100개라는 안내를 목록 아래 `dim`으로. Delete 또는 행의 × 버튼(22px, 접근성 이름 "체크포인트 삭제: <메모>")으로 지우고 토스트 "체크포인트를 지웠습니다(버전은 그대로입니다)". 비어 있으면 빈 상태 "체크포인트가 없습니다" + [체크포인트 만들기].
  - 비교: 체크포인트를 고르면 "← 체크포인트 목록", 제목 "⚑ <메모> 이후 바뀐 파일 · N개", 파일 행(상대 경로 mono, 마지막 이벤트 기호, 이후 버전 수). 파일 Enter → 변경 내용 본문이 "체크포인트 시점 vN ↔ 현재 vM" 비교(텍스트·이미지·바이너리는 기존 보기). 체크포인트 이전 버전이 없으면 빈 상태 "체크포인트 시점 버전 없음" + 이유("보관 한도 정리로 지워졌거나 그 뒤에 생긴 파일입니다").
- **바이너리 비교(HIS-010, 2026-11-30 추천안 채택):** R2 바이너리 이름/값 표 위에 요약 줄(12px `ink-2`, 숫자 mono 600): "크기 +1.2 KB(48.0 → 49.2 KB) · 바뀐 바이트 312 · 구간 5 · 첫 차이 0x00001a40". 같으면 "내용이 같습니다". 그 아래 한계 문장(`dim`): "같은 위치의 바이트끼리 비교합니다. 앞에 바이트가 끼어들면 그 뒤가 모두 바뀐 것으로 보입니다."
  - 구간 표: 열은 #(mono `dim` 32px), 오프셋(mono, `0x` 8자리), 길이(mono, 바이트), 최대 256행(잘리면 "전체 N개 중 256개"). 첫 구간을 처음부터 고른다.
  - HEX 비교: 고른 구간의 앞 16바이트부터 최대 256바이트를 코드 상자 두 개로 위아래에 놓는다(패널 440px에 두 열이 들어가지 않아 위 이전, 아래 현재). 상자 머리 "− 이전 v6" / "+ 현재 v7"(mono 12px, 기호는 `del`/`add`). 한 줄 8바이트(`format_hex` bytes_per_line 8), mono 12px. 바뀐 바이트는 이전 쪽 `del-wash` 바탕, 현재 쪽 `add-wash` 바탕에 밑줄을 함께 그어 색 없이도 보이게 한다. 한쪽이 짧아 범위 밖이면 그 자리에 `dim` "(파일 끝)".
  - 키보드: 구간 표 ↑/↓로 구간을 바꾸면 HEX가 따라 바뀐다. 접근성 이름 "바뀐 구간 목록", HEX 상자는 "이전 버전 HEX"·"현재 버전 HEX".
- **상태:** 타임라인 불러오는 중은 스켈레톤 6줄, 실패는 패널 안 반전 띠 + [다시 시도], 항목 없음은 "아직 기록이 없습니다"(감시 시작 뒤부터 쌓인다는 설명). 이력 꺼짐은 R2 그대로.

### R3 디스크 화면 (DISK-001/003/004/006/007/008/010/011/014)
가운데 목록 자리를 바꾸는 화면이다(휴지통과 같은 방식). 들어가는 곳은 사이드바 "시스템" 묶음의 "디스크 사용량", 상태 표시줄의 디스크 여유 글자(누를 수 있음), 메인 메뉴 "디스크 사용량". 탭 이름은 `디스크: <폴더 이름>`, 대상은 들어온 순간의 현재 폴더다(2026-11-30 추천안 채택).
- **사용량 줄(DISK-001):** 맨 위 56px, `bg` 바탕, 아래 1px `line`, 좌우 12px. 왼쪽 위 Heading "디스크 사용량"과 대상 경로(mono 12px `dim`), 오른쪽 위 "사용 182.4 GB / 전체 256.0 GB · 사용 가능 61.2 GB"(라벨 `dim`, 숫자 mono `ink`). 그 아래 사용량 막대: 높이 8px, 전체 폭, 2px 모서리, 바탕 `raise` + 1px `line` 테두리. 왼쪽부터 사용 `ink-2`, root 예약분(free − available) `line-float`, 나머지 비움. 색이 아니라 순서와 툴팁 글자로 읽는다. 파일 시스템이 읽기 전용이면 오른쪽에 태그 "읽기 전용"(12px `dim`, 1px `line` 테두리, 4px 모서리). inode 수를 알면 툴팁에 "inode 사용 가능 N". 사용 가능이 전체의 5% 미만이면 숫자 앞에 경고 아이콘과 "여유 부족"(`ink` 600)을 붙인다(빨강·노랑 없음). 접근성 이름 "디스크 사용량: 전체 256.0 GB 중 182.4 GB 사용, 61.2 GB 사용 가능". 읽기 실패는 막대 대신 경고 아이콘 + "사용량을 읽지 못했습니다: <이유>".
- **도구줄:** 38px, 아래 1px `line`. 왼쪽 결과 탭(하단 패널 탭과 같은 처리) [용량 | 지도 | 확장자 | 큰 항목 | 정리 대상]. 오른쪽 기준 분할 버튼 [할당 크기 | 논리 크기](접근성 이름 "정렬 기준", 바꾸면 다시 분석), 숨김 포함 체크(기본 켬, "숨김 항목 포함"), [분석](primary, 분석 중이면 [취소 Esc]로 바뀜).
- **분석 전:** 빈 상태 "이 폴더를 분석하면 무엇이 공간을 차지하는지 보입니다", 설명(하위 폴더를 모두 읽는다, 다른 마운트는 들어가지 않는다), [분석 시작](primary).
- **분석 중(2026-11-30 추천안 채택):** 도구줄 아래 조용한 띠: 스피너 + "분석 중…" + "파일 12,345 · 폴더 1,203 · 3.2 GB"(mono, 10Hz 갱신) + 현재 폴더(mono 12px `dim`, 가운데 생략) + [취소 Esc]. 결과 자리는 스켈레톤 9줄. 다른 폴더로 가거나 탭을 닫아도 앱은 응답하고, 탭을 닫으면 분석을 취소한다. 취소되면 띠가 "분석을 취소했습니다" + [다시 분석]으로 바뀐다. 시작 오류는 반전 띠 "분석할 수 없습니다: <이유>" + [상위 폴더].
- **결과 머리:** 도구줄 아래 두 줄(12px). 1줄 `ink-2`: "파일 12,345 · 폴더 1,203 · 할당 3.2 GB · 논리 3.0 GB · 14:03:22 분석"(숫자 mono). 2줄 `dim`: "접근 불가 3 · 들어가지 않은 마운트 1 · 하드 링크 12개는 한 번만 셈 · 기타 오류 0", 0인 항목은 빼고 모두 0이면 줄을 숨긴다. 접근 불가·마운트가 있으면 [자세히]로 경로 목록 팝오버(mono, 최대 100, 넘으면 "외 더 있음"). 분석 뒤 폴더가 바뀌어도 자동으로 다시 분석하지 않고 "분석 이후 변경은 반영되지 않습니다"를 2줄 끝에 둔다.
- **용량 탭(DISK-003):** `Gtk::TreeView` 트리(파일 목록과 같은 행 34px, 괘선, 선택 규칙). 열: 이름(폴더 아이콘 + Row Name), 비율 막대(80px: 6px 높이 `raise` 바탕 위 `ink-2` 채움, 기준 크기 대비 부모 비율, 옆에 mono 12px `dim` `31%`), 할당 크기(92px), 논리 크기(92px), 파일 수(80px), 모두 mono 오른쪽 정렬. 기준 열 머리글은 `ink`. →/← 펼침·접기, Enter → 메인 목록에서 그 폴더로 이동(탭은 그 폴더로 바뀌고 디스크 화면은 닫힌다). 깊이 4 밖은 펼칠 수 없다(펼침 화살표 없음).
- **지도 탭(DISK-004, 2026-11-30 추천안 채택):** `Gtk::DrawingArea` + Cairo.
  - 위 30px 경로 줄: 브레드크럼(mono 12px, 상위 `dim`, 현재 `ink`), 오른쪽 [위로 Backspace](26px, 접근성 이름 "상위 폴더 지도"), 루트에서는 비활성.
  - 칸: 기준 노드의 자식을 깊이 2까지 그린다. 깊이 1 칸 바탕 `raise`, 그 안 깊이 2 칸 바탕 `hover`. 칸 사이는 1px `bg` 간격(괘선 역할). 부모 칸에서 자식이 차지하지 않은 자리(직접 담긴 파일·깊이 밖)는 `bg-2`로 남긴다. 깊이 1 칸은 위 18px에 이름 띠를 두고 그 아래에 자식을 배치한다.
  - 글자: 칸이 64×32px 이상일 때만 이름(12px `ink`, 넘치면 말줄임)과 크기(mono 11px `dim`)를 왼쪽 위 6px 안쪽에 쓴다. 작은 칸은 글자 없이 두고 툴팁과 접근성 설명으로 알린다.
  - 호버: 칸에 1px `ink-2` 테두리와 툴팁("src/ui · 할당 12.4 MB · 논리 11.9 MB · 파일 213 · 부모의 31%", 차트 툴팁 스타일). 포커스 칸: 2px `sel` 링(노랑은 포커스만).
  - 키보드: 지도는 포커스를 받는다(접근성 이름 "디스크 용량 지도"). 처음 포커스는 가장 큰 칸. ←/→/↑/↓는 그 방향으로 가장 가까운 깊이 1 칸, Tab은 지도 밖으로, Enter·두 번 누르기는 그 칸으로 내려가기, Backspace·Alt+↑는 위로, Home은 분석 루트로. 포커스 칸의 "이름, 할당 크기, 부모의 비율"을 접근성 설명으로 내보낸다.
  - 빈 경우: 자식이 없거나 모두 크기 0이면 빈 상태 "나눌 하위 폴더가 없습니다". 칸이 너무 작아 빠진 수가 있으면 경로 줄 오른쪽에 `dim` "작은 칸 N개 생략".
  - 그 외 색(확장자별 색, 시세 색)은 쓰지 않는다. 나중에 색 구분이 필요하면 토큰을 새로 정의한다.
- **확장자 탭(DISK-006):** 표 열은 확장자(mono, `.md`, 확장자 없음은 `dim` "확장자 없음"), 파일 수, 비율 막대, 할당, 논리. Enter 동작 없음(위치가 없다).
- **큰 항목 탭(DISK-007/008):** 위에 분할 버튼 [파일 | 폴더](접근성 이름 "큰 항목 종류"). 열은 이름(아이콘 + Row Name), 위치(분석 루트 기준 상대 경로, mono 12px `dim`), 할당, 논리, 파일은 수정 시각·폴더는 파일 수. 상위 50개(분석 Options top_n), 아래 `dim` "상위 50개". Enter → 메인 목록에서 그 위치로 가서 그 항목 선택.
- **정리 대상 탭(DISK-010/011/014):** 분할 버튼 [빈 파일 N | 빈 폴더 N | 끊어진 링크 N](숫자 mono). 열은 이름, 위치(mono `dim`), 끊어진 링크는 대상 경로를 툴팁으로. 잘렸으면 표 아래 `dim` "처음 1,000개만 보입니다(전체 N개)". 비면 "빈 파일이 없습니다" 같은 짧은 빈 상태(버튼 없음). 삭제 같은 쓰기 동작은 이 화면에 두지 않고 Enter로 위치를 열어 기존 목록에서 한다.
- **키보드:** 사용량 줄(포커스 없음, 접근성 이름으로 읽힘) → 결과 탭(←/→) → 정렬 기준 → 숨김 포함 → 분석/취소 → 결과 본문. Esc는 분석 중이면 취소, 아니면 이전 폴더 목록으로 돌아간다. Ctrl+R(또는 F5)은 다시 분석.

### R3 미리보기 (PRE-004/009/010)
R2 패널 [미리보기]의 보기를 파일 종류로 고른다. 모드 줄(R2)의 왼쪽에 보기 이름("이미지", "CSV 표", "텍스트", "HEX")을 Label `ink-2`로 붙인다(2026-11-30 추천안 채택).
- **이미지(PRE-004):** `image-well` 칸(4px 모서리, `media-well` 바탕)에 패널 폭에 맞춰 축소, 확대하지 않음. 아래 캡션 "1920 × 1080 · PNG · 482 KB"(mono 12px `dim`). 두 번 누르면 기본 프로그램으로 연다. 한도 초과(파일 32 MiB 또는 가로·세로 8192px 초과)는 빈 상태 "이미지가 커서 미리 보지 않습니다" + 실제 값(mono) + [기본 프로그램으로 열기]. 깨진 파일은 빈 상태 "이미지를 읽을 수 없습니다" + 이유 첫 줄. 접근성 이름 "이미지 미리보기: <파일 이름>, 1920×1080".
- **CSV 표(PRE-009):** `Gtk::TreeView`, 행 24px, 행 번호 열(mono 12px `dim` 44px), 칸은 Body 13px, 필드 폭은 내용 맞춤에 최대 240px(넘치면 말줄임, 툴팁 전체). 첫 행을 머리로 보는 체크 "첫 행은 머리글"(모드 줄, 기본 켬, 머리글은 Label `dim` + 아래 1px `line`). 구분자는 모드 줄에 "쉼표 구분"·"탭 구분"(`dim`). 잘림·형식 오류는 표 위 조용한 띠(12px): "처음 10,000행·256열만 보입니다" / "42번째 레코드에서 형식이 깨졌습니다. 그 앞까지 보입니다". 행이 0이면 빈 상태 "빈 CSV입니다". UTF-8이 아니면 HEX 보기로 바꾸고 모드 줄에 "텍스트가 아니어서 HEX로 보입니다"(`dim`). 접근성 이름 "CSV 표: <파일 이름>, N행 M열".
- **HEX(PRE-010, 2026-11-30 추천안 채택):** R2 코드 상자와 같은 mono 상자(12px, 줄 번호 열 없음, `format_hex` 기본 16바이트·2바이트 묶음 그대로). 패널 폭이 모자라면 가로 스크롤한다. 상자 위 이동 줄(30px): [이전](26px, 접근성 이름 "이전 64 KiB"), [다음](접근성 이름 "다음 64 KiB"), "페이지 3 / 12 · 0x00020000–0x0002ffff"(mono `dim`), 오른쪽 "오프셋" 입력(96px mono, `0x` hex 또는 10진, Enter로 이동, 접근성 이름 "오프셋으로 이동"). 범위 밖·형식 오류는 입력 테두리 `ink` + 경고 아이콘, 이동하지 않는다. 빈 파일은 "빈 파일입니다". 키보드: 상자 안 PageUp/PageDown은 페이지, Ctrl+G는 오프셋 입력.
- **공통 상태:** 읽는 중은 상자 자리에 스켈레톤 6줄. 선택이 바뀌면 이전 계산을 버리고 새 스켈레톤. 읽기 실패(권한 등)는 빈 상태 + 이유 + [기본 프로그램으로 열기]. 폴더는 "폴더는 미리 보지 않습니다 · 항목 N개".

### R3 Quick Look (PRE-015)
- **창(2026-11-30 추천안 채택):** 메인 창의 전이 창(`Gtk::Window`, 모달 아님), 기본 720×540px, 최소 480×360px, 처음에는 메인 창 가운데. `bg` 바탕, 요약 창과 같은 40px 헤더바: 파일 이름(Heading), 옆에 "3 / 42"(mono 12px `dim`, 목록 안 위치), 오른쪽 [기본 프로그램으로 열기](26px) [닫기](28px, 접근성 이름 "Quick Look 닫기"). 본문은 위 미리보기 보기와 같다(이미지는 창 크기에 맞춰 축소, CSV·HEX·텍스트는 같은 상자). 창 제목 "Quick Look — <파일 이름>".
- **키보드:** 목록에서 Space로 연다(포커스 행 하나, 여러 개 선택이면 포커스 행). 열 때 포커스는 목록에 남긴다(focus-on-map 끔). 목록 ↑/↓로 선택을 바꾸면 내용이 바뀐다(빠르게 바꾸면 마지막 파일만 그림). Space·Esc로 닫고 포커스는 목록 행에 그대로. 사용자가 Quick Look 창을 눌러 포커스가 옮겨 가도 ↑/↓·Space·Esc는 같은 동작을 하고, 닫으면 메인 창을 present해 목록으로 포커스를 돌린다. 목록 타이핑 검색 입력칸이 열려 있을 때 Space는 그 입력의 글자다.
- **상태:** 미리보기와 같다. 대상 파일이 사라지면 "파일이 없어졌습니다"(빈 상태), 선택이 없으면 창을 닫는다.

### R3 Git·개발 도구 (DEV-004/005/006/008/012/013)
- **브랜치 표시(DEV-004/006, 2026-11-30 추천안 채택):** 헤더바 브레드크럼 바로 오른쪽, 26px 버튼(1px `line` 테두리, 4px 모서리): `⎇ main`(mono 12px `ink-2`) + ahead/behind `↑2 ↓1`(mono 12px `dim`, 0이면 그 쪽 생략, upstream 없으면 둘 다 생략). detached면 `⎇ 분리됨 a1b2c3d4`. 저장소 밖이면 숨긴다. 조회 중은 `⎇ …`. git이 없으면 비활성 버튼 `⎇ Git 없음`(툴팁 "git 실행 파일을 찾지 못했습니다", 기능을 숨기지 않음). 접근성 이름 "Git 브랜치 main, 앞섬 2, 뒤처짐 1". 누르면 메뉴: Git 상태 새로 고침 / Git 로그 보기 / 구분선 / 편집기로 열기 ▸ / 구분선 / 저장소 루트(비활성 줄, mono 경로). 1279px 이하에서는 ahead/behind를 숨기고 툴팁으로 옮긴다.
- **프로젝트 칩(DEV-013):** 브랜치 버튼 오른쪽에 태그(22px, 12px `dim`, 1px `line` 테두리, 4px 모서리, 알약 아님) "CMake", "Node" 등. 누를 수 없고 포커스 없음. 브랜치 버튼 접근성 설명에 "프로젝트: CMake, Node"를 넣는다. 저장소가 아니어도 감지되면 보인다. 1279px 이하에서는 숨기고 브랜치 메뉴 맨 아래 비활성 줄로 옮긴다.
- **상태 열(DEV-005):** 파일 목록 이름 열 바로 오른쪽 40px "Git" 열(저장소 안에서만 보임). 글자 하나, mono 12px 600: `M` 수정(형식 변경 포함), `A` 추가(복사 포함), `D` 삭제, `R` 이름 변경, `?` 추적 안 함(`dim`, 400), `U` 충돌(`ink`, 앞에 경고 아이콘 12px). 나머지는 `ink-2`, 변경 없음은 빈칸. 우선순위는 충돌 > 작업 트리 > 인덱스. 시세 색·git 색을 쓰지 않는다(Two Dialects Rule: 목록은 시세 영역). 툴팁과 접근성 이름에 전체 뜻("인덱스 수정, 작업 트리 수정", 이름 변경이면 원래 경로). 폴더는 하위에 변경이 있으면 `dim` "·". 열 머리글 툴팁 "Git 상태". 1279px 이하에서도 남긴다.
- **조회 상태:** 자동 조회(현재 uid 소유 저장소) 중에는 표시 없이 바꾼다. 자동 조회가 꺼진 저장소는 상태 표시줄에 "Git 상태: 수동"(`dim`)과 열 머리글 툴팁 "다른 사용자의 저장소라 자동으로 읽지 않습니다. 브랜치 메뉴에서 새로 고침", 열은 비워 둔다. 상태 표시줄 오른쪽 요약 "Git M 3 · A 1 · ? 2"(mono). 실패(시간 초과, 종료 코드)는 상태 표시줄에 경고 아이콘 + "Git 상태를 읽지 못했습니다: <첫 줄>", 열을 비운다. 반전 띠는 쓰지 않는다(탐색은 정상이므로).
- **Git 로그(DEV-008):** 저장소 안이면 하단 패널 탭에 [Git 로그]를 더한다([이벤트 로그 | 변경량 · 1분봉 | Git 로그]). 행은 이벤트 로그와 같은 Data Dense 24px: 해시 앞 8자(mono `dim`, 80px) | 제목 | 작성자(140px, 말줄임) | 시각(`MM-DD HH:MM`, mono `dim`, 96px). 최대 200개, 아래 `dim` "최근 200개". 파일 로그는 변경 내용 패널 동작과 파일 우클릭 메뉴의 "Git 로그"로 열고, 도구줄에 칩 "파일: <이름> ×"(누르면 저장소 전체로)를 단다. Ctrl+C는 고른 행의 전체 해시 복사(토스트 "해시를 복사했습니다"). 조회 중은 스켈레톤, 실패는 탭 안 반전 띠 + [다시 시도], 빈 저장소는 "아직 커밋이 없습니다", git 없음은 탭을 비활성으로 두고 "git이 설치되어 있지 않습니다"(NOT_SUPPORTED). 접근성 이름 "Git 로그".
- **편집기로 열기(DEV-012):** 브랜치 메뉴와 파일·폴더·빈 곳 우클릭 메뉴의 "편집기로 열기 ▸" 하위 메뉴에 찾은 편집기 이름(표 순서). 없으면 비활성 항목 "찾은 편집기 없음". 실행 실패는 반전 띠 대신 토스트 "편집기를 열지 못했습니다: <이유>"(일회성 실패라 진행 중 오류가 아님).
- **키보드:** 브랜치 버튼은 헤더바 Tab 순서에서 브레드크럼 다음, 검색 칸 앞. Enter·Space로 메뉴, ↑/↓, Esc. Git 로그 탭은 하단 패널 ←/→ 탭 이동에 들어간다.

### R4 화면 공통
HTML 시안 없이 이 문서 본문이 R4 화면의 기준이다(2026-12-01 Coordinator가 사용자 위임으로 추천안 채택). 새 색 토큰은 없다. R3 화면 공통의 색 규칙·상태 공통·접근성 공통을 그대로 따르고, 위의 목록 행, 칩, 띠, 분할 버튼, 패널 머리, 확인 상자, 코드 상자, 스켈레톤, 결과 탭을 다시 쓴다. 동작 계약은 `docs/DESIGN.md` 인터페이스 §7 "R4 추가"다.
- **영구 삭제·덮어쓰기 표현(2026-12-01 추천안 채택):** 되돌릴 수 없는 동작(휴지통 자동 정리 켜기, 스냅샷 복원)은 R2 영구 삭제 확인과 같은 반전 버튼을 쓰고 기본 포커스는 취소다. 휴지통으로 보내는 동작(중복 정리, 스냅샷 추가 항목)은 일반 버튼이고 확인 문장에 "휴지통에서 되살릴 수 있습니다"를 적는다.
- **선택 기능 숨김(2026-12-01 추천안 채택):** R4-B 기능(압축 목록, 코드 강조, PDF, 터미널)은 빌드에 없으면 메뉴·탭·보기 선택지를 아예 만들지 않는다. "설치하면 쓸 수 있음" 같은 안내도 두지 않는다(정보 창 "기능" 목록에만 켜짐·꺼짐을 적는다).

### R4 색인 검색 (SRC-013/014/015)
R3 검색 화면을 그대로 쓰고 색인 상태만 더한다.
- **색인 켜기(2026-12-01 추천안 채택):** 사이드바 감시 루트 행 우클릭 메뉴에 "이 폴더 색인하기"(켜져 있으면 "색인 끄기"). 감시하지 않는 폴더는 비활성, 툴팁 "감시 중인 폴더만 색인할 수 있습니다". 끄기는 확인 없이 하고 토스트 "색인을 지웠습니다(파일은 그대로입니다)".
- **루트 줄 상태:** 색인된 감시 루트 행 이름 오른쪽에 mono 11px `dim` 보조 글자: 색인 중 "색인 12,345"(10Hz 아님, 2Hz 갱신), 준비됨은 표시 없음, 오래됨 "색인 오래됨", 한도 "색인 일부". 툴팁에 항목 수·마지막 색인 시각·반영 대기 수. 접근성 설명에 같은 문장.
- **결과 띠:** 색인으로 찾았으면 R2 완료 띠 앞에 태그 "색인"(R3 프로젝트 칩과 같은 태그 모양, 22px, 12px `dim`, 1px `line`). 반영 대기가 있으면 띠 끝에 `dim` "· 반영 대기 N개", 루트가 오래됨이면 띠가 조용한 띠 "색인이 오래됐을 수 있습니다 · 감시를 다시 시작하면 맞춥니다" + [순회 검색으로 다시](R3 순회 검색으로 같은 조건). 색인 검색은 진행 띠 없이 바로 결과가 나온다(스피너는 300ms 넘을 때만).
- **색인을 못 쓰는 조건:** 정규식·glob, 내용 1~2글자, 색인 밖 폴더는 태그 없이 R3 화면 그대로. 사용자에게 따로 알리지 않는다.
- **키보드:** 새 키 없음. 사이드바 메뉴는 행에서 Shift+F10·메뉴 키.

### R4 디렉터리 스냅샷 (HIS-013/014)
R3 폴더 이력에 세 번째 보기를 더한다.
- **들어가기(2026-12-01 추천안 채택):** 폴더 이력 머리 분할 버튼을 [타임라인 | 체크포인트 | 스냅샷]으로 늘린다. 폴더 우클릭 메뉴와 메인 메뉴에 "스냅샷 만들기…". 감시 루트 밖 폴더에서도 만들 수 있다(체크포인트와 다름).
- **만들기:** R3 체크포인트 만들기 상자와 같은 형식. 제목 "스냅샷 만들기", 메모 입력과 바이트 표시, 설명 "이 폴더 아래 파일 내용을 지금 상태로 보관합니다. 큰 파일(8 MiB 초과)·민감 파일·.git 같은 폴더는 내용 없이 목록만 남습니다"(`ink-2` 12px). [취소](기본 포커스) [만들기](primary). 만드는 동안 상자 자리가 스피너 + "스냅샷 만드는 중… 파일 1,203"(mono). 한도 초과는 반전 띠 "폴더가 커서 스냅샷을 만들 수 없습니다(파일 2만 개 또는 256 MB 넘음)". 성공 토스트 "스냅샷을 만들었습니다: <메모> · 파일 N · 크기".
- **목록:** 체크포인트 목록과 같은 행(44px). `◫`(mono) + 메모, 아래 시각·"파일 N · 크기 · 내용 없음 M"(mono 11px `dim`, M이 0이면 생략). × 버튼(접근성 이름 "스냅샷 삭제: <메모>")은 확인 없이 지우고 토스트. 루트당 20개 안내는 목록 아래 `dim`.
- **복원 미리보기(2026-12-01 추천안 채택):** 스냅샷을 고르면 "← 스냅샷 목록", 제목 "◫ <메모>로 되돌리기". 위에 체크 "스냅샷에 없는 새 파일은 휴지통으로"(기본 끔, 바꾸면 다시 계산). 요약 줄(12px `ink-2`, 숫자 mono 600): "되돌릴 파일 3 · 만들 폴더 1 · 휴지통으로 2 · 되돌릴 수 없음 1 · 같음 240". 그 아래 표(행 24px): 동작 칸(기호 + 글자: `↺ 되돌림`, `+ 폴더`, `→ 휴지통`, `– 불가` `dim`), 상대 경로(mono), 크기. 시세 색·git 색 없음. 불가 행은 툴팁에 이유. 5000개를 넘으면 "처음 5,000개만 보입니다". 계산 중 스켈레톤 6줄, 바뀔 것이 없으면 빈 상태 "지금 폴더가 스냅샷과 같습니다".
- **복원 확인:** [복원…](primary, 바뀔 것이 없으면 비활성) → 패널 안 2단계 확인(R2 저장 충돌 형식): 1단계 "N개 파일을 스냅샷 내용으로 되돌립니다. 지금 내용은 이력에 버전으로 남습니다"(+ 휴지통 항목이 있으면 "M개는 휴지통으로 옮깁니다"), [돌아가기](기본 포커스, Enter는 돌아가기) [되돌리기](반전). 진행 중은 스피너 + "되돌리는 중… 12 / 40". 끝나면 토스트 "되돌렸습니다: 파일 N · 폴더 M · 휴지통 K", 실패가 있으면 반전 띠 "N개를 되돌리지 못했습니다" + [자세히](경로와 이유 목록).
- **키보드:** 목록 ↑/↓·Enter(미리보기)·Delete(삭제), 미리보기에서 Tab 순서는 체크 → 표 → 복원.

### R4 휴지통 정리·보호 (TRASH-009/010/012)
R3 휴지통 화면 도구줄에 설정 버튼과 보호 표시를 더한다.
- **정리 설정(2026-12-01 추천안 채택):** 도구줄 오른쪽 끝 [정리 설정…](26px, `emblem-system-symbolic`, 접근성 이름 "휴지통 정리 설정") → 팝오버(폭 320px). 두 줄: 스위치 "오래된 항목 자동 삭제" + "N일 지난 항목"(숫자 입력 56px mono, 1~3650), 스위치 "휴지통 크기 제한" + 숫자 입력 72px + 단위 [MB | GB]. 아래 설명 `dim` 12px "켜 두면 FileScope가 실행 중일 때 6시간마다 확인해 영구 삭제합니다. 보호한 항목은 지우지 않습니다." 스위치를 켜는 순간 팝오버 안에 확인 줄: "자동으로 영구 삭제됩니다. 되돌릴 수 없습니다", [취소](기본 포커스) [켜기](반전). 저장은 바로 한다(적용 버튼 없음). 설정 파일을 읽다 문제가 있으면 팝오버 위에 경고 아이콘 + "설정 일부를 기본값으로 되돌렸습니다".
- **켜져 있음 표시:** 정책이 하나라도 켜져 있으면 도구줄 개수 표시 뒤에 `dim` "· 자동 정리 30일" / "· 최대 5 GB"(둘 다면 둘 다). 자동 정리가 지우면 토스트 "휴지통 자동 정리: N개 영구 삭제 · 크기"(0개면 없음).
- **보호(TRASH-012):** 우클릭 메뉴·오른쪽 패널에 "보호" / "보호 해제". 보호 항목은 이름 앞 12px 자물쇠 아이콘(`changes-prevent-symbolic`, 접근성 설명 "보호됨"), 패널에 "보호됨 · 자동 정리와 비우기에서 빠집니다"(`ink-2`). 비우기 확인 모달 설명에 "보호 항목 N개는 남습니다"를 더한다. 보호 항목을 골라 [영구 삭제…]하면 확인 모달 첫 줄에 "보호한 항목이 들어 있습니다"(경고 아이콘)를 더한다.
- **키보드:** 목록에서 Ctrl+P는 보호 토글(토스트 "보호했습니다"/"보호를 풀었습니다").

### R4 디스크: 파티션·중복 (DISK-002/012)
R3 디스크 화면에 파티션 표와 [중복] 탭을 더한다.
- **파티션(2026-12-01 추천안 채택):** 사용량 줄 오른쪽 위 숫자 옆에 [모든 파티션 ▾](26px, 접근성 이름 "모든 파티션 보기"). 누르면 사용량 줄 아래 `GtkRevealer`로 표가 열린다(최대 8행 높이 뒤 스크롤). 열: 마운트 지점(mono), 장치(mono 12px `dim`), 형식(12px `dim`), 사용 막대(80px, R3 사용량 막대와 같은 규칙), 사용 / 전체(mono 오른쪽), 사용 가능(mono). 읽기 전용은 R3 태그 "읽기 전용". 원격은 막대 대신 `dim` "원격 · 읽지 않음" + [크기 읽기](22px). 사용 가능이 5% 미만이면 R3처럼 경고 아이콘 + "여유 부족". 행 Enter·두 번 누르기 → 그 마운트 지점으로 이동하고 디스크 화면 대상도 바뀐다. 접근성 이름 "파티션 목록". 가상 파일 시스템 보기 체크 "시스템 파일 시스템 포함"(기본 끔)을 표 위 오른쪽에.
- **중복 탭(2026-12-01 추천안 채택):** 결과 탭을 [용량 | 지도 | 확장자 | 큰 항목 | 정리 대상 | 중복]으로 늘린다. 중복은 [분석]과 별개로 탭 안 도구줄(30px)에 "최소 크기"(입력 72px mono + 단위 [B | KB | MB], 기본 1 B) [중복 찾기](primary). 찾기 전은 빈 상태 "같은 내용의 파일을 찾습니다. 크기 → 앞부분 → 전체 내용 순서로 비교하므로 오래 걸릴 수 있습니다" + [중복 찾기].
  - 진행: R3 분석 띠와 같은 조용한 띠, 스피너 + 단계 글자("1/3 크기 모으는 중" · "2/3 앞부분 비교" · "3/3 전체 비교") + "파일 12,345 · 3.2 GB"(mono) + [취소 Esc].
  - 결과 머리: "중복 묶음 N · 낭비 4.1 GB"(숫자 mono 600), 둘째 줄 `dim` "하드 링크 12개는 같은 파일이라 뺐습니다 · 도중에 바뀐 파일 1개 뺌 · 접근 불가 3"(0인 항목 생략).
  - 표: `Gtk::TreeView` 트리. 묶음 행(34px): 펼침 화살표, "파일 3개 · 각 1.4 MB"(mono), 낭비(mono 오른쪽, 기준 열 `ink`). 파일 행: 체크(접근성 이름 "<이름> 고르기"), 이름 + 위치(mono 12px `dim`), 수정 시각. 처음에는 묶음을 모두 접는다. 1000묶음을 넘으면 "낭비가 큰 1,000묶음만 보입니다".
  - 휴지통 보내기: 표 위 오른쪽 "N개 고름 · 1.2 GB"(mono) [휴지통으로…](고른 것이 없으면 비활성). 한 묶음의 파일을 모두 고르면 그 묶음 행 끝에 경고 아이콘 + "하나는 남겨야 합니다"(`ink`), [휴지통으로…] 비활성. 확인은 패널 안 확인 상자(모달 아님): "N개를 휴지통으로 옮깁니다. 휴지통에서 되살릴 수 있습니다", [취소](기본 포커스) [휴지통으로](일반 버튼). 끝나면 그 행이 사라지고, 파일이 하나만 남은 묶음은 사라진다. 토스트 "N개를 휴지통으로 옮겼습니다" + [휴지통 열기].
  - 행 Enter → 메인 목록에서 그 위치로 가서 선택(R3 큰 항목과 같음). Space는 체크 토글.
- **키보드:** 중복 탭 안 Tab 순서는 최소 크기 → 단위 → 중복 찾기 → 표 → 휴지통으로. Esc는 찾는 중이면 취소.

### R4 정리 규칙 (AUTO-004/008)
- **대화상자(2026-12-01 추천안 채택):** 메인 메뉴와 빈 곳 우클릭 "정리 규칙 실행…" → `Gtk::Dialog`(모달, 640×520px, 헤더바 제목 "정리 규칙 · <폴더 이름>"). 위에서 아래로:
  - 규칙 표(행 30px, 편집 가능): 이름(입력 120px), 확장자(입력, 쉼표 구분, mono 12px, placeholder "png, jpg"), 대상 폴더(mono 12px, 상대면 "Images/"처럼, 오른쪽 22px 폴더 선택 버튼, 접근성 이름 "대상 폴더 고르기"), 행 끝 × (접근성 이름 "규칙 지우기"). 표 아래 [규칙 더하기](26px) [기본값으로](26px). 기본 규칙 4개(이미지, 문서, 압축, 미디어). 규칙은 저장하지 않는다는 문장을 표 아래 `dim` 12px로 "이 규칙은 이번 실행에만 씁니다".
  - 옵션 줄: 체크 "하위 폴더 포함"(기본 끔), 체크 "숨김 파일 포함"(기본 끔), "같은 이름이 있으면" 분할 버튼 [건너뛰기 | 둘 다 유지](기본 건너뛰기). 덮어쓰기는 없다.
  - 미리보기 영역: [미리보기](primary)를 누르기 전에는 빈 상태 "미리보기로 어떤 파일이 어디로 옮겨질지 먼저 확인합니다". 누른 뒤 요약 줄 "옮길 파일 42 · 새 폴더 2 · 같은 이름 3 · 맞는 규칙 없음 17"(숫자 mono 600), 표(행 24px): 파일 이름, 원래 위치(하위 폴더 포함일 때만, mono `dim`), → 대상(mono), 같은 이름 표시(경고 아이콘 + 툴팁 "건너뜀" 또는 "이름 (1)로"). 5000개에서 잘리면 "처음 5,000개만 옮깁니다".
  - 버튼 줄: [취소](기본 포커스) [42개 옮기기](primary, 미리보기 전·규칙이나 옵션을 바꾼 뒤 다시 미리보기 전에는 비활성). 누르면 대화상자를 닫고 기존 작업 진행 띠로 진행·취소를 보인다.
  - 입력 오류(확장자 형식, 대상 폴더 없음 부모)는 그 칸 테두리 `ink` + 경고 아이콘(R3 검색 조건 입력 오류와 같음), [미리보기] 비활성.
- **키보드:** 표 안 Tab으로 칸 이동, Enter로 편집, Delete로 규칙 지우기. Ctrl+Enter는 [미리보기], 미리보기 뒤 Ctrl+Enter는 옮기기.

### R4 선택 기능: 압축·문서 비교·코드 강조·PDF (PRE-014/002/005, ARC-016)
빌드에 그 패키지가 있을 때만 보인다(R4 화면 공통).
- **압축 목록(PRE-014, 2026-12-01 추천안 채택):** 미리보기 모드 줄 보기 이름 "압축 목록", 옆에 형식(`dim`, "ZIP"). R3 CSV 표와 같은 `Gtk::TreeView`(행 24px): 이름(아카이브 안 경로, 디렉터리는 폴더 아이콘), 크기(mono), 수정 시각(mono `dim`), 표시 칸(22px). 위험 항목은 표시 칸에 경고 아이콘(접근성 설명 "위험한 경로: 상위 경로(..)" 등), 이름 `dim`, 행은 고를 수 있지만 Enter는 아무것도 하지 않고 모드 줄에 "이 항목은 열지 않습니다: <이유>". 암호화 항목은 자물쇠 아이콘. 안전한 항목 Enter → 같은 패널에서 그 항목 미리보기로 바뀌고 머리에 "← 압축 목록"과 경로(mono). 1만 개에서 잘리면 표 위 조용한 띠 "처음 10,000개 항목만 보입니다". 풀기 버튼은 없다. 접근성 이름 "압축 파일 목록: <파일 이름>, N개".
- **문서 비교(docx·odt):** 변경 내용 패널에서 두 버전이 docx·odt면 R2 줄 Diff 화면을 그대로 쓰고 모드 줄에 "문단 비교"(`ink-2`)와 설명 툴팁 "글자만 비교합니다. 서식·그림은 비교하지 않습니다". 추출에 실패하면 R3 바이너리 비교 위에 한 줄 `dim` "문서 내용을 읽지 못해 바이트로 비교합니다: <이유>".
- **코드 강조(PRE-002, 2026-12-01 추천안 채택):** R2 코드 상자를 `GtkSourceView`로 바꾸되 상자 모양(mono 13px, 줄 번호 38px, 현재 줄 `hover`, 편집 중 `sel` 테두리)은 그대로다. 색 구성표는 GtkSourceView 기본 구성표 중 `oblivion`(다크)을 쓴다. 구성표가 없으면 `classic`. 구성표의 바탕색은 쓰지 않고 상자 바탕 `bg-2`를 유지한다(CSS로 덮음). 모드 줄에 언어 이름(`dim`, "C++"). 시세 색·git 색과 겹치는 빨강·초록이 구성표에 있어도 목록 영역이 아니므로 허용한다(Two Dialects Rule의 예외로 미리보기 상자 안에만).
- **PDF(PRE-005, 2026-12-01 추천안 채택):** 보기 이름 "PDF". R3 이미지 칸(`image-well`)에 페이지 하나를 패널 폭에 맞춰 그린다. 칸 아래 이동 줄(30px): [이전](26px, 접근성 이름 "이전 페이지") "3 / 12"(mono, 누르면 번호 입력 56px) [다음](접근성 이름 "다음 페이지"), 오른쪽 `dim` "A4 · 1.2 MB". 그리는 중은 칸 안 스피너. 키보드: 칸에 포커스가 있을 때 PageUp/PageDown·←/→로 페이지, Home/End. 암호 문서는 빈 상태 "암호로 보호된 PDF입니다" + [기본 프로그램으로 열기]. 64 MiB 초과는 R3 이미지 한도 문구 형식. 접근성 이름 "PDF 미리보기: <파일 이름>, 3쪽 중 1쪽". Quick Look에서도 같은 보기.

### R4 선택 기능: 터미널 (DEV-001/002/003)
- **하단 패널 탭(2026-12-01 추천안 채택):** 하단 패널 탭을 [이벤트 로그 | 변경량 · 1분봉 | Git 로그 | 터미널]로 늘린다(Git 로그는 저장소 안에서만). 터미널 탭 안 위쪽 28px 탭 줄: 터미널 탭(이름 = 작업 폴더 이름, mono 12px, 최대 140px 말줄임, 닫기 × 16px, 접근성 이름 "터미널 닫기: <이름>"), 끝에 [+](22px, 접근성 이름 "새 터미널", 8개면 비활성 + 툴팁 "터미널은 8개까지"). 그 아래 VTE 위젯: 글꼴은 루트 문서 mono(13px), 바탕 `bg-2`, 글자 `ink`, 커서 `sel`, 선택 바탕 `sel-wash`. ANSI 16색 팔레트는 GTK 테마가 아니라 VTE 기본값을 쓴다(셸 프로그램 색은 우리 색 규칙 밖).
- **탭 머리 경로(DEV-002):** 셸이 OSC 7로 알린 현재 폴더를 탭 줄 오른쪽에 mono 12px `dim`으로(가운데 생략). 목록 폴더와 다르면 옆에 [여기로 이동](22px). 체크 "탐색기 따라가기"(12px, 탭마다, 기본 끔)를 켜면 버튼 없이 따라간다. OSC 7을 받은 적 없는 탭은 경로를 보이지 않는다.
- **열기:** 폴더 우클릭 "이 폴더에서 터미널 열기"와 Ctrl+Shift+T는 하단 패널을 열고(접혀 있으면 펼침) 새 탭을 만든다. 이미 열린 탭의 위치를 바꾸지 않는다.
- **셸 종료:** 탭 안 위쪽 조용한 띠 "셸이 종료됐습니다 (코드 3)" + [다시 시작] + [탭 닫기]. 셸을 못 찾으면 탭을 만들지 않고 토스트 "셸을 찾지 못했습니다: <이유>".
- **키보드:** 터미널에 포커스가 있으면 모든 키가 셸로 간다(앱 단축키 가로채지 않음). 예외는 Ctrl+Shift+T(새 탭), Ctrl+Shift+W(탭 닫기), Ctrl+PageUp/PageDown(탭 이동), Ctrl+Shift+C/V(복사·붙여넣기), F6(포커스를 파일 목록으로). 접근성 이름 "터미널: <작업 폴더>".

### States
- **빈 폴더:** 목록 자리에 Title "이 폴더는 비어 있습니다", 감시 중이라 바로 나타난다는 안내와 예시 명령(`touch notes.md`, mono 코드 조각), 새 파일·새 폴더 버튼.
- **불러오는 중:** 스켈레톤 행 9줄. 10px 높이 2px 모서리 막대가 `raise` → `#212c39` → `raise`로 1.4s마다 흐른다(모션 감소 시 정지). 상태 표시줄에 "불러오는 중… 3,412개".
- **권한 오류:** 반전 띠 + 목록 자리 설명(root 없이 실행하므로 읽을 수 없음) + 상위 폴더 버튼. 로그와 집계는 비우고 지표는 0.
- **감시하지 않는 폴더:** 조용한 띠 + 경고 아이콘 + "감시 시작" 버튼. 목록은 정상 표시.
- **감시 폴더 삭제(DELETE_SELF):** 반전 띠 + "상위 폴더로 이동". 목록은 마지막 상태로 남되 stale(흐림) 처리, 트리 변동 숫자와 overflow 띠는 숨긴다.
- **Overflow:** 조용한 띠로 "대기열이 넘쳐 다시 검사해 맞췄다"는 해결 알림을 시각과 함께 남긴다.

## Do's and Don'ts

### Do:
- **Do** 빨강(`up`)은 생성·증가, 파랑(`down`)은 삭제·감소에만 쓰고, 항상 ▲ ▼ ● ✕ 기호를 함께 단다.
- **Do** 보합(이동, 속성, 변화 없음)은 `dim`과 → ◦ — 기호로 표시한다.
- **Do** 선택은 `sel-wash` 바탕과 위아래 1px `sel` 괘선으로, 포커스는 2px `sel` 링으로 표시한다.
- **Do** 활성 오류·경고는 반전 띠(`ink` 바탕, `bg` 글자) + 경고 아이콘으로, 해결된 알림은 조용한 띠(`raise`)로 알린다.
- **Do** Diff와 버전 비교에서는 git 관례(초록 +, 빨강 −)를 따르고 기호를 글자로 넣는다.
- **Do** 크기, 시각, 권한, 해시, 지표 숫자는 Ubuntu Mono 고정폭으로 쓴다.
- **Do** 음수에는 U+2212(−)를 쓴다.
- **Do** 차트에서 `vol-mid`를 쓸 때는 범례 기호, 세그먼트 2px 간격, 툴팁 건수를 함께 둔다. 색만으로 수정과 보합을 읽게 하지 않는다.
- **Do** 모션 감소 설정에서는 플래시를 빼고 잔상 바탕만 남긴다.

### Don't:
- **Don't** 오류, 경고, 위험 작업(영구 삭제 등)에 빨강을 쓰지 않는다.
- **Don't** 반전 스타일(`ink` 바탕)을 토스트, 일시 정지 안내, 해결된 알림에 쓰지 않는다. 진행 중인 오류·경고 전용이다.
- **Don't** 감시 상태 표시에 시세 색을 쓰지 않는다. 감시 중은 `ink` 흰 점, 트레이 아이콘은 단색 모양으로 구분한다.
- **Don't** 노랑을 선택·포커스 밖에서 쓰지 않는다.
- **Don't** 선택 행에 옆 줄무늬(side stripe)를 넣지 않는다.
- **Don't** 카드나 상자로 묶지 않는다. 구획은 1px 괘선, 위계는 글자 크기·굵기다.
- **Don't** 고정 면(헤더, 목록, 패널, 로그)에 그림자를 넣지 않는다.
- **Don't** 이벤트 기호(▲ ▼ ● ✕ → ◦)를 아이콘처럼 키우거나 장식으로 쓰지 않는다. 글자와 같은 크기의 표기법이다.
- **Don't** 메인 창 변동에 git 초록을, Diff에 시세 파랑을 섞지 않는다.
- **Don't** 문장과 라벨을 고정폭으로 쓰지 않는다.

## GTK3 구현 메모

시안은 HTML/CSS지만 구현은 GTK3/C17이다. 아래는 리뷰에서 나온 필수 사항이다.

### 색 토큰 → GTK CSS

전역 스타일시트(`GtkCssProvider`, `GTK_STYLE_PROVIDER_PRIORITY_APPLICATION`)에서 frontmatter 토큰을 `@define-color`로 그대로 옮긴다. 이름은 `fs_` 접두사 + 토큰 이름(하이픈은 밑줄).

```css
@define-color fs_bg #10151c;        @define-color fs_bg_2 #141b24;
@define-color fs_raise #18202a;     @define-color fs_hover #1c2632;
@define-color fs_line #263241;      @define-color fs_line_soft #1b2430; @define-color fs_line_float #33435a; @define-color fs_vol_mid #5f6a7a;
@define-color fs_ink #e6e9ee;       @define-color fs_ink_2 #b9c1cc;   @define-color fs_dim #8a94a3;
@define-color fs_up #f0525a;        @define-color fs_up_wash alpha(@fs_up, 0.11);     @define-color fs_up_flash alpha(@fs_up, 0.42);
@define-color fs_down #4d9bff;      @define-color fs_down_wash alpha(@fs_down, 0.11); @define-color fs_down_flash alpha(@fs_down, 0.40);
@define-color fs_sel #f5c84b;       @define-color fs_sel_wash alpha(@fs_sel, 0.10);
@define-color fs_add #3fb950;       @define-color fs_add_wash alpha(@fs_add, 0.14);   @define-color fs_add_ink #b6f0bf;
@define-color fs_del #f85149;       @define-color fs_del_wash alpha(@fs_del, 0.14);   @define-color fs_del_ink #ffc2bd;
@define-color fs_media_well #0c1016; @define-color fs_scroll_thumb #2f3d4f;

*:focus { outline: 2px solid @fs_sel; outline-offset: -2px; }
treeview.view:selected { background-color: @fs_sel_wash; color: @fs_ink; }
```

C 코드(셀 데이터 함수, cairo, Pango)에서 쓰는 색은 같은 값을 `GdkRGBA` 상수로 한 곳(`fs_colors.h` 등)에 두고, CSS와 값이 어긋나지 않게 한다.

### 위젯 대응

| 구성 요소 | GTK3 위젯 |
|---|---|
| 헤더바 | `GtkHeaderBar`(커스텀 타이틀바), 버튼은 `GtkButton`, 검색은 `GtkSearchEntry` |
| 탭 | `GtkNotebook`(탭 머리만 테마), 선택 탭 밑줄은 `notebook > header tab:checked { box-shadow: inset 0 -2px @fs_sel; }` |
| 사이드바 즐겨찾기 / 폴더 트리 | `GtkListBox` / `GtkTreeView`(`GtkTreeStore`) |
| 파일 목록 | `GtkTreeView` + `GtkListStore`(아래 1번) |
| 알림 띠 | `GtkRevealer` 안의 `GtkBox`에 `.fs-band`, `.fs-band.quiet` 스타일 클래스(`GtkInfoBar`는 자체 테마가 강해 쓰지 않는다) |
| 변경 내용 패널 | `GtkScrolledWindow` + `GtkBox`, 복합 문서 항목은 `GtkExpander`, 이미지 비교 방식은 `.linked` `GtkBox` 안 `GtkToggleButton` 두 개, 겹쳐 밀기 슬라이더는 `GtkScale` |
| 하단 패널 탭 / 변경량 차트 | `GtkStack` + `GtkStackSwitcher` / `GtkDrawingArea`(cairo), 툴팁은 `GtkPopover` 또는 직접 그리기 |
| 이벤트 로그 | `GtkTreeView`(최대 500행), 칩은 `GtkToggleButton.fs-chip`(한 번에 하나만 눌림) |
| 세션 집계 | `GtkGrid` + `GtkLabel` |
| 상태 표시줄 | `GtkBox` + `GtkLabel` |
| 컨텍스트 메뉴 / 토스트 | `GtkMenu`(또는 `GtkPopover`) / `GtkOverlay` 위 `GtkRevealer` |
| 트레이 아이콘·메뉴 | `AppIndicator`(libayatana-appindicator3) + `GtkMenu`(시스템 테마) |
| 트레이 요약 창 | `GtkWindow` + `GtkHeaderBar`, 최근 변경은 `GtkListBox`, 집계는 `GtkGrid` |
| 되돌리기 확인 | 패널 안 인라인 `GtkBox`(모달 대화상자가 아님) |

### 1. 파일 목록과 틱

- 1만 파일 목록 NFR 때문에 파일 목록은 반드시 `GtkTreeView`다. `GtkListBox`는 행마다 위젯을 만들어 이 규모를 감당하지 못한다.
- 틱은 CSS 애니메이션이 아니다. 모델에 행별 "잔상 방향"(없음/증가/감소)과 "틱 시작 시각"(`g_get_monotonic_time()`) 열을 두고, 셀 데이터 함수가 경과 시간으로 `cell-background-rgba`를 `*_flash`에서 `*_wash`로 보간한다. 약 600ms 동안 `gtk_widget_add_tick_callback()`(프레임 클럭) 또는 `g_timeout_add()`로 다시 그리게 하고, 끝나면 콜백을 제거한다. 곡선은 ease-out(예: `1 - pow(2, -10t)`)으로 시안의 `cubic-bezier(.16,1,.3,1)`에 맞춘다.
- 잔상은 모델 열이다. 약 12초 뒤 `g_timeout_add_seconds()`로 그 열을 지운다. 시안처럼 걷힐 때 1.6s 페이드를 주려면 같은 보간 경로로 알파를 0까지 내린다.
- 모션 감소(`gtk-enable-animations`가 FALSE)이면 보간 없이 바로 `*_wash`를 칠하고, 12초 뒤 바로 지운다.
- 선택은 `GtkTreeView` 자체 선택(`GtkTreeSelection`)을 쓰고 `treeview.view:selected`로 노랑 바탕을 입힌다. 행마다 inset box-shadow를 줄 수 없으므로 위아래 1px 노랑 괘선은 `draw` 시그널에 `g_signal_connect_after`로 붙여 `gtk_tree_view_get_background_area()` 위치에 cairo로 긋는다. 선택된 행에서는 셀 데이터 함수가 `cell-background-set`을 끄고 테마 선택색이 보이게 한다.
- 삭제되어 남은 행의 취소선은 `GtkCellRendererText`의 `markup`에 `<span strikethrough="true" strikethrough_color="#4d9bff">`로 넣는다(렌더러 속성에는 취소선 색이 없다). 빠질 때의 600ms 페이드는 `foreground-rgba` 알파 보간으로 대신한다.
- stale 상태는 목록에 `.fs-stale` 클래스를 붙이고, 셀 데이터 함수가 잔상과 시세 색을 무시하고 `fs_dim`으로 그린다.

### 2. 변경 내용 패널

- 이미지 겹쳐 밀기는 `GtkDrawingArea`에서 두 버전을 `GdkPixbuf`로 그리고, 이전 버전은 슬라이더 위치에서 `cairo_rectangle` + `cairo_clip`으로 잘라 그린다. GTK3 CSS에는 `clip-path`가 없다. 손잡이선(2px `fs_ink`)과 바뀐 영역 점선 상자(`cairo_set_dash`)도 같은 `draw` 함수에서 긋는다.
- 문서의 단어 단위 Diff는 `GtkLabel`(또는 `GtkTextView`)에 Pango 마크업으로 넣는다. 삽입은 `background`(add-wash를 불투명하게 합성한 값 또는 `bgalpha`), `foreground="#b6f0bf"`, `underline="single" underline_color="#3fb950"`, 삭제는 `foreground="#ffc2bd"`, `strikethrough="true" strikethrough_color="#f85149"`. CSS `::before`가 없으므로 + / − 기호는 마크업 안에 글자로 직접 넣는다.
- 줄 Diff는 `GtkTextView`(편집 불가, monospace)와 `GtkTextTag`(`paragraph-background-rgba`로 줄 바탕)로 그린다. 줄 번호와 + / − 기호도 줄 텍스트 앞에 글자로 넣는다.

### 3. 트레이 (AppIndicator)와 요약 창

- 트레이는 libayatana-appindicator3로 만든다. `app_indicator_set_menu()`로 GtkMenu를 붙이고, 상태가 바뀌면 `app_indicator_set_icon_full()`로 상태별 symbolic 아이콘(감시 중 / 일시 정지 / 넘침·오류)을 바꾸며 두 번째 인자에 상태 설명을 넣는다.
- GNOME(Ubuntu AppIndicator 확장)은 아이콘 클릭 좌표를 앱에 주지 않고 메뉴만 띄운다. 그래서 클릭하면 바로 열리는 팝오버를 만들 수 없고, 요약 창은 메뉴의 "요약 열기" 항목으로 연다.
- 메뉴는 일반 `GtkMenu` + `GtkMenuItem`(정보 줄은 `gtk_widget_set_sensitive(FALSE)`, 묶음은 `GtkSeparatorMenuItem`)이며 CSS를 입히지 않는다. 최근 변경 3건은 라벨 텍스트만 바꿔 갱신한다.
- 요약 창은 일반 `GtkWindow` + `GtkHeaderBar`(제목 "FileScope 요약", 닫기 버튼)다. 창 제목에 앱 이름을 유지해 작업 전환기에서 구분되게 한다.
- 배치: X11에서는 `gtk_window_move()`로 화면(작업 영역) 오른쪽 위로 옮긴다. Wayland에서는 `gtk_window_move()`가 무시되므로 컴포지터 배치를 그대로 허용한다. layer-shell 같은 우회는 가정하지 않는다. 시안의 위치는 X11 기준이다.
- 요약 창의 최근 변경 5행은 `GtkListBox`로 충분하다(행 수가 고정). 틱은 파일 목록과 같은 보간 함수를 쓰고, 행마다 CSS를 바꾸는 대신 행 위젯의 `draw` 핸들러에서 보간한 색으로 cairo 배경을 칠한다.

### 4. 변경량 차트

- 차트는 `GtkDrawingArea` 하나에 cairo로 그린다(격자, 봉, 거래량, 축 라벨, 현재가 점선과 반전 라벨, 십자선). 축 글자는 `pango_cairo_show_layout`, 점선은 `cairo_set_dash`(3, 3). 0.5px 보정으로 1px 선을 픽셀에 맞춘다.
- 데이터는 1분 버킷 30개의 링 버퍼(시·고·저·종, 생성·수정·삭제 건수)다. 이벤트가 들어오면 버킷만 갱신하고 `gtk_widget_queue_draw()`를 부른다. 차트 탭이 보이지 않으면 그리지 않는다.
- 툴팁은 `GtkPopover`(`gtk_popover_set_pointing_to`로 봉 위치 지정)로 띄우거나 같은 `draw` 안에서 직접 그린다. 직접 그리면 `line-float` 테두리와 그림자를 cairo로 근사한다.
- 키보드: `gtk_widget_set_can_focus(TRUE)`, `key-press-event`에서 ←/→/Esc 처리, `focus-out-event`에서 십자선을 지운다. 포커스 링은 `gtk_render_focus()`로 테마의 `outline`(2px `fs_sel`)을 따른다. 고른 봉의 툴팁 내용은 ATK 이름/설명(`atk_object_set_description`)으로도 내보내 화면 읽기 프로그램이 읽게 한다.
- 하단 패널 탭은 `GtkStack` + `GtkStackSwitcher`(또는 탭 머리만 테마한 `GtkNotebook`)로 만들고, 선택 탭 밑줄은 `box-shadow: inset 0 -2px @fs_sel`로 입힌다.

### 5. 글꼴

- Ubuntu에서는 시스템 글꼴 스택을 쓴다: 본문 Ubuntu → Noto Sans CJK KR, 숫자 Ubuntu Mono. GTK CSS `font-family`로 지정하되 사용자 글꼴 크기 설정(글꼴 확대)을 깨지 않게 한다.
- 시안 스크린샷(`.impeccable/review/*.png`)은 Windows 대체 글꼴로 렌더링된 것이다. 글자 폭, 열 폭(특히 변동 112px, 수정 시각 122px), 기호 ▲ ▼ ● ✕ → ◦의 글꼴 지원과 높이는 실제 Ubuntu에서 다시 확인해야 한다.
- 12.5px 같은 소수 크기는 Pango에서 그대로 쓸 수 있지만 HiDPI 배율에서 다시 확인한다.
