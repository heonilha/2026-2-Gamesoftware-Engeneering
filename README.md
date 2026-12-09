# 햇살마을

C++ / OpenGL(freeglut, GLEW)로 만든 **쿼터뷰 2.5D 싱글플레이 오픈월드 RPG**입니다. 2026-2 게임소프트웨어공학 과제입니다.
시골 마을 다섯 곳에 주민 100명이 하루 일과대로 살고, 플레이어가 한 일은 **목격자의 입을 타고 소문으로 퍼집니다.**

![햇살마을 광장](docs/images/hub.jpg)

| | |
|---|---|
| ![도로 전투](docs/images/road_combat.jpg) | ![밤](docs/images/night.jpg) |
| ![부탁](docs/images/quest.jpg) | ![정류장](docs/images/bus_stop.jpg) |

## 실행

1. `SimpleGame.sln`을 Visual Studio 2026(플랫폼 도구 집합 v145)으로 열고 **x64 / Release**(또는 Debug)로 빌드합니다.
   Visual Studio 2022에서는 솔루션을 연 뒤 "솔루션 대상 변경"으로 v143을 고르면 됩니다.
2. 실행 파일은 `x64/Release/SimpleGame.exe`이고, **작업 폴더는 `SimpleGame/`**입니다. Visual Studio에서 F5로 실행하면 자동으로 그렇게 됩니다.
3. freeglut·glew DLL은 저장소에 들어 있고 빌드할 때 exe 옆으로 복사됩니다. 따로 설치할 것은 없습니다.

| 키 | 동작 |
|---|---|
| WASD / 방향키 | 이동 |
| J / 클릭 | 공격 |
| SPACE | 대화, 보물상자, 정류장 |
| Q | 물약 |
| C | 캐릭터(스탯 분배) |
| L | 부탁 목록 |
| P | PK 모드 |
| ESC | 메뉴 |

## 무엇이 있나

- **다섯 마을과 오픈월드**: 288×288 타일 월드를 시드로 생성합니다. 마을, 도로, 다리, 숲, 보물상자 8개, 몬스터 100마리가 있습니다.
- **살아 있는 주민 100명**: 하루 12분 주기로 일하고, 수다 떨고, 잠자리에 듭니다. 마을마다 전용 외형과 초상화를 가진 특별 NPC가 있습니다.
- **소문 시스템**: 주민을 해치거나 부탁을 들어주면 본 사람이 이웃에게 말하고, 이야기가 조금씩 바뀌며 마을 사이로 퍼집니다.
  마을 분위기(안전·활기·평판)와 주민 반응이 이것에 따라 달라집니다 ([docs/rumor_gossip.md](docs/rumor_gossip.md)).
- **부탁 12개**: 사냥, 물건 가져오기, 편지 배달, 평판 퀘스트가 있습니다.
- **주민 사냥대**: 자경단·청년·나무꾼이 낮에 무리 지어 사냥을 나가 레벨업합니다. 오래 놀면 플레이어보다 강한 주민이 생기고, 그 소식이 소문으로 퍼집니다.
- **PK와 자경단**: 성향이 떨어지면 이름이 빨갛게 되고, 마을 자경단과 모험가 봇이 반응합니다.
- **낮과 밤**: 밤에는 가로등이 켜지고 주민 대부분이 집에 들어가며, 몬스터가 더 멀리서 알아챕니다.
- **정류장**: 광장의 버스 표지판에서 다른 학생이 만든 월드로 이동합니다. 통합 방법은 [docs/INTEGRATION.md](docs/INTEGRATION.md)에 있습니다.

## 구조 (서버 개발 관점)

- **렌더링과 분리된 고정 틱(60Hz) 시뮬레이션**: 주민의 판단은 10Hz로 나눠 돌리고, 모든 난수는 시드에서 나옵니다.
  그래서 월드 전체가 (데이터, 시드, 입력)의 순수 함수입니다.
- **결정론 검증**: 입력 테이프를 녹화하고 재생하면서 5초마다 상태 해시를 부분별로 비교합니다(actors / npcs / monsters / rumors / progress).
  어긋나면 처음 어긋난 틱과 부분을 알려 줍니다. Debug와 Release 빌드의 해시도 같습니다.
- **버전 있는 JSON 세이브**: 캐릭터는 공유하고 월드마다 네임스페이스 블록을 둡니다. 모르는 데이터는 보존하고,
  예전 형식은 자동으로 변환하며, 원자적으로 교체하고 `.bak`으로 복구합니다.
- **실시간 모니터링**: 게임이 상태와 이벤트를 로컬 서버로 보내고, 웹 대시보드에서 마을별 지표와 소문 확산을 봅니다(`Tools/monitor`).

## 테스트

```
python Tools/smoke_test.py              # 빌드 → 맵 연결 검사 → 세이브 변환 → 장면 스크린샷 16장 → 리플레이 테이프 7개
python Tools/replay_check.py --exe x64/Release/SimpleGame.exe    # 테이프만 (약 25초)
```
결과는 `tests/out/report.md`에 남습니다. 테이프 설명은 [tests/replays/README.md](tests/replays/README.md)에 있습니다.

## 문서

| 문서 | 내용 |
|---|---|
| [docs/INTEGRATION.md](docs/INTEGRATION.md) | 다른 월드와 연결하기: 네임스페이스 `heonilha`, 세이브 형식, `worlds.txt`, 명령줄 |
| [docs/world_design.md](docs/world_design.md) | 월드·주민·소문·저장 설계 |
| [docs/rumor_gossip.md](docs/rumor_gossip.md) | 소문 확산 곡선과 가십 프로토콜 비교 |
| [docs/HANDOFF.md](docs/HANDOFF.md) | 작업 인계서: 코드 지도, 현재 상태, 남은 일 |

브랜치: 개발은 `main`에서 하고, 제출본은 `Release`입니다(Release에서는 개발하지 않음). 라이선스: MIT.
