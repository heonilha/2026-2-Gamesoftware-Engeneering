# 통합 안내 — 햇살마을을 다른 월드와 연결하기

여러 학생의 게임을 하나의 월드로 묶을 때 필요한 정보만 모았습니다.

| 항목 | 값 |
|---|---|
| 네임스페이스 (작성자 ID) | `heonilha` |
| 월드 ID | `heonilha:haetsal` (햇살마을) |
| 실행 파일 | `x64/Release/SimpleGame.exe` (빌드: `SimpleGame.sln`, x64) |
| 작업 폴더 | `SimpleGame/` (리소스 `Assets/`, `Shaders/`를 여기서 찾음) |
| 세이브 | `SimpleGame/save/save.json` |
| 외부 의존성 | 없음. freeglut·glew DLL은 저장소에 포함, 빌드 시 exe 옆으로 복사 |

## 1. 이 월드로 들어오기

```
SimpleGame.exe --from <출발 월드 ID>
```
작업 폴더는 `SimpleGame/`이어야 합니다. 들어오면 타이틀 화면이 나오고, 이어하기/새 게임 후
"○○에서 버스를 타고 햇살마을에 도착했습니다" 알림이 뜹니다.
`--save <경로>`도 받지만 무시합니다. 햇살마을은 항상 자기 `save/save.json`을 씁니다.

## 2. 이 월드에서 나가기 — 정류장

새 게임 시작 지점(마을회관 앞) 옆의 **버스 표지판**에서 SPACE를 누르면 월드 목록이 열립니다.
목록은 `SimpleGame/Assets/data/worlds.txt`입니다.

```
# id | 이름 | 만든 사람 | 실행 파일 | 설명 | 작업 폴더(선택)
heonilha:haetsal | 햇살마을 | heonilha | | 다섯 마을, 주민 100명, 소문이 퍼지는 시골 마을
kim:lake | 호숫가 낚시터 | kim | ../../kim/x64/Release/Lake.exe | 낚시와 캠핑 | ../../kim/Lake
```
- 경로는 모두 `SimpleGame/` 폴더 기준입니다.
- 실행 파일이 없으면 "연결 전"으로 표시되고 고를 수 없습니다.
- 고르면: 저장 → 그 exe를 `--from heonilha:haetsal --save "<save.json 절대 경로>"`로 실행 → 이 게임 종료.
- 작업 폴더를 비우면 exe가 있는 폴더에서 실행합니다.

다른 월드 쪽에서는 `--from`으로 어디서 왔는지 알 수 있고, 같은 방식으로 햇살마을 exe를 실행하면 돌아옵니다.

## 3. 공유 세이브 형식 (`save.json`, 형식 3)

```json
{
  "format": "haetsal-save",
  "version": 3,
  "player": { "level": 7, "exp": 12, "points": 0, "gold": 230, "attr": [5, 8, 5, 6], "hp": 96, "karma": 3,
              "items": [{ "id": "heonilha:potion", "count": 3 }] },
  "worlds": {
    "heonilha:haetsal": { "...": "햇살마을 상태" },
    "kim:lake": { "...": "햇살마을은 읽지 않지만 지우지도 않음" }
  }
}
```
- **캐릭터(`player`)는 모든 월드가 공유**하고, 월드마다 `worlds` 아래에 자기 블록 하나를 가집니다.
- 모든 ID는 `작성자:이름` 형식입니다. 햇살마을은 다른 네임스페이스의 아이템, 월드 블록, 모르는 `player` 필드를
  **읽지 못해도 그대로 보존**해서 다시 씁니다.
- 더 새 `version`이 쓴 파일은 읽지도 덮어쓰지도 않습니다. 예전 형식(1: 텍스트, 2: 네임스페이스 `core`)은 읽을 때 자동 변환합니다.
- 쓰기는 임시 파일 → 교체 방식이고, 직전 저장은 `save.json.bak`으로 남습니다.

다른 월드가 이 파일을 함께 쓰려면: `player`의 공통 필드(`level`, `gold`, `hp`, `items`)를 존중하고,
자기 데이터는 자기 네임스페이스 키 아래에만 쓰면 됩니다.

## 4. 명령줄 옵션

| 옵션 | 뜻 |
|---|---|
| `--from <id>` | 다른 월드에서 들어옴 (도착 알림) |
| `--scene N` / `--shot out.png` | 디버그 장면에서 시작 / 그 장면을 PNG로 저장하고 종료 (17: 정류장, 18: 월드 목록) |
| `--mapcheck N` | 월드 N개를 생성해 모든 길이 이어지는지 검사 (종료 코드 0 = 통과) |
| `--savecheck` | 형식 2 세이브 변환 검사 (임시 폴더 사용, 실제 저장은 그대로) |
| `--record t.rep` / `--replay t.rep [--fast]` | 입력 녹화 / 재생과 상태 해시 비교 |
| `--monitor off` | 실시간 상태 전송 끄기 (기본은 127.0.0.1:7770) |

## 5. 확인 방법

```
python Tools/smoke_test.py --config Release
```
빌드 → 맵 검사 → 세이브 변환 → 디버그 장면 스크린샷 → 리플레이 테이프를 한 번에 돌리고
`tests/out/report.md`에 결과를 남깁니다. 종료 코드 0이면 전부 통과입니다.
