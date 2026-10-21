# 모니터링 시스템

월드(게임 프로세스)가 자기 상태를 JSON 메시지로 보내면, 로컬 모니터 서버가 받아서
HTML 대시보드로 보여 줍니다.

```
SimpleGame.exe ──TCP 7770, 줄 단위 JSON──▶ monitor_server.py ──HTTP 8080 (SSE)──▶ 브라우저 monitor.html
fake_world.py  ──────────────┘                     ▲
다른 월드 프로젝트 ──HTTP POST /api/ingest──────────┘
```

## 실행

1. `run_monitor.bat` 더블클릭 (또는 `python monitor_server.py`) → 브라우저에서 http://127.0.0.1:8080
2. 게임 실행. 게임은 기본으로 `127.0.0.1:7770`에 접속을 시도하고, 서버가 없으면 2초마다 조용히 재시도합니다
   (게임 진행에는 영향 없음).
3. 게임 없이 확인: `python fake_world.py` (산골마을 2개 마을 + 사냥터),
   `python fake_world.py --world harbor --villages 1 --fields 2` 처럼 여러 개를 띄우면 다중 월드 화면이 됩니다.

게임 실행 옵션: `--monitor 127.0.0.1:7770` (주소 변경), `--monitor off` (끄기), `--world haetsal` (월드 id).
`--shot` 캡처 모드에서는 모니터 송신을 하지 않습니다. 서버 옵션: `--ingest-port`, `--http-port`, `--host`.

## 대시보드에서 보이는 것

- 상단 합계: 온라인 월드 수, 마을 수, NPC 수, 몬스터 생존/전체, 교전 중인 몬스터
- 월드별: 연결 상태(온라인 / 응답 지연 / 오프라인), 현재 씬, 플레이어 레벨·HP·EXP, 수신 메시지·유실·오류
- 마을별: NPC 수(주민/배회), 대화 중·이동 중, 인사 진행, 평균 호감도, 퀘스트 단계, 미니맵,
  NPC별 상태·위치·플레이어와의 거리·호감도·말투·기억
- 사냥터별: 몬스터 생존/전체, 종류별 개체 수, 상태 분포(배회·추적·공격·리스폰 대기…), 엘리트, 처치 수, 보물상자, 미니맵, 개체별 HP
- 이벤트 로그: 접속/종료, 씬 전환, 몬스터 처치, 레벨 업, 호감도 변화, 퀘스트 진행, 잘못된 메시지

게임은 한 번에 한 구역(마을 또는 사냥터)만 시뮬레이션합니다. 플레이어가 떠난 구역은 서버가
**마지막으로 받은 상태**를 보관해 "마지막 상태 · n초 전"으로 흐리게 표시합니다.

## 메시지 형식 (protocol 1)

전송: TCP 연결 하나에 UTF-8 JSON 객체를 한 줄에 하나씩 보내고 `\n`으로 끝냅니다 (최대 1 MiB).
HTTP를 쓰려면 같은 메시지를 `POST /api/ingest`로 보냅니다 (객체 하나, 배열, 또는 줄 단위 JSON).

모든 메시지의 공통 필드:

| 필드 | 타입 | 설명 |
|---|---|---|
| `type` | string | `hello` / `snapshot` / `event` / `bye` |
| `world` | string | 월드 id. 서버는 이 값으로 월드를 구분합니다 (예: `haetsal`) |
| `seq` | int | 연결 동안 1씩 증가. 서버가 빈 번호를 "유실"로 셉니다 |
| `t` | number | 월드 가동 시간(초) |

### hello — 접속 직후 한 번
```json
{"type":"hello","world":"haetsal","seq":1,"t":3.2,"protocol":1,"world_name":"햇살마을","pid":1234,"build":"debug"}
```

### snapshot — 1초마다, 현재 시뮬레이션 중인 구역의 전체 상태
```json
{"type":"snapshot","world":"haetsal","seq":7,"t":9.0,"scene":"village",
 "player":{"level":1,"exp":0,"exp_next":18,"points":0,"gold":0,"hp":100,"max_hp":100,"attack":12},
 "zones":[ <zone>, ... ]}
```

zone 공통: `id`(전 월드에서 유일하게: `village.haetsal`, `field.backhill`), `name`, `kind`(`village`/`field`),
`summary`(`npcs`, `mobs`는 합계에 쓰이므로 꼭 넣기), `player`(`x`,`y`).

마을 zone:
```json
{"id":"village.haetsal","name":"햇살마을","kind":"village",
 "summary":{"npcs":7,"residents":4,"walkers":3,"talking":1,"walking":2,"idle":4,"greeted":1,"greet_targets":3,
            "avg_affinity":2.5,"quest_stage":1,"quest":"이웃 세 사람에게 인사하기","mode":"dialogue","mobs":0},
 "player":{"x":60.1,"y":57.0},
 "npcs":[{"id":"sohee","name":"한소희","role":"neighbour","state":"talking","x":72.3,"y":50.6,"facing":"down",
          "player_dist":1.4,"affinity":5,"tone":"friendly","greeted":true,"quest_target":true,"memories":["..."]}]}
```
NPC `role`: `elder` / `neighbour` / `walker`, `state`: `idle` / `walking` / `resting` / `talking`.

사냥터 zone:
```json
{"id":"field.backhill","name":"뒷산 사냥터","kind":"field","seed":123456,
 "summary":{"npcs":0,"mobs":35,"mobs_alive":31,"mobs_dead":4,"mobs_engaged":2,"elites_alive":1,"kills":9,
            "chests":4,"chests_opened":1,"drops_on_ground":3,"play_time":95.2,"goal_level":5,"cleared":false},
 "player":{"x":40.2,"y":61.0,"dead":false},
 "mob_types":[{"id":"slime","name":"슬라임","level":1,"elite":false,"total":18,"alive":16,"engaged":1,"kills":5}],
 "mobs":[{"type":"slime","state":"chase","hp":12,"max_hp":22,"x":41.0,"y":60.2}]}
```
몬스터 `state`: `idle` `wander` `chase` `windup` `attack` `recover` `stunned` `return` `dying` `dead`
(`dead`일 때 `respawn_in` 초 추가).

### event — 일이 생겼을 때 즉시
```json
{"type":"event","world":"haetsal","seq":12,"t":40.1,"name":"monster.killed","zone":"field.backhill","monster":"slime","monster_name":"슬라임","elite":false,"player_level":2}
```
`name`은 이벤트 이름이므로 추가 필드에 `name`을 쓰지 않습니다.

| name | 추가 필드 |
|---|---|
| `scene.enter` | `scene` |
| `npc.talk` | `zone`, `npc`, `node`(대화 노드 id) |
| `npc.affinity` | `zone`, `npc`, `delta`, `affinity`, `tone` |
| `quest.stage` | `zone`, `stage`, `label` |
| `monster.killed` | `zone`, `monster`, `monster_name`, `elite`, `player_level` |
| `player.level_up` | `zone`, `level` |
| `player.died` | `zone`, `level` |
| `chest.opened` | `zone`, `opened`, `total` |
| `npc.died` / `npc.newcomer` | `zone`, `npc`, `npc_name` (+ `by_player`, `by_monster`) |
| `pk.kill` | `zone`, `killer`, `victim`, `victim_flagged`, `killer_karma`, `gold_dropped` |
| `rumor.born` | `zone`, `rumor`, `rumor_type`, `subject`, `victim`, `place`, `witnesses` (+ `found_body`) |
| `rumor.arrived` | `zone`(도착 마을), `rumor`, `rumor_type`, `subject`, `origin`, `delay`(초) |
| `village.visited` | `zone`, `visited` |

> 추가 필드에 `type`, `name`은 쓰지 않습니다(메시지 공통 필드와 겹침). 그래서 `rumor_type`, `npc_name`.

### 오픈월드 zone (2026-10-21~)
게임은 이제 한 장의 월드를 통째로 시뮬레이션하므로 모든 zone이 매 스냅샷 `active`입니다.
- 마을 zone(`village.<id>`, 5개): `summary`에 `npcs`(생존)/`residents`/`dead`/`guards`/`chatting`/`fleeing`/`carriers_away`,
  분위기 `mood`(라벨)·`mood_key`(calm/lively/uneasy/fear)·`safety`·`cheer`·`trust`·`buzz`, `rumors_known`, `gossip`, `distort`.
  `bounds`(`x`,`y`,`r`: 마을 중심과 반경, NPC 좌표는 월드 타일), `npcs[]`(`role`, `special`, `state`, `knows`, `talks_about`), `rumors[]`(`type`, `subject`, `awareness`, `belief`, `heat`).
- `world.wilds`(kind `field`): 몬스터 100마리, `adventurers[]`, 플레이어 성향·PK 모드.
- `world.rumors`(kind `rumors`): `villages[]`(마을 이름 순서), `rumors[]`마다 `awareness[]`(마을별 아는 주민 비율), `versions`, `max_exaggeration`, `misattributed`.
대시보드는 마을 zone으로 "마을별 분위기" 표와 추이 그래프(페이지가 1초마다 기록, 최근 5분)를, `rumors` zone으로 소문×마을 확산표를 그립니다.
게임 없이 확인: `python fake_world.py --open-world`.

### bye — 정상 종료 직전
연결이 `bye` 없이 끊기면 서버는 `world.disconnected`로 기록하고 월드를 오프라인으로 표시합니다.

## 월드 통합 대비

- 월드마다 고유한 `world` id와 전역에서 겹치지 않는 zone id를 쓰면, 여러 월드가 같은 모니터에 동시에 붙습니다.
- 서버는 zone 종류를 몰라도 `summary`를 표로 보여 주므로, 새로운 zone 종류(던전 등)를 추가해도 깨지지 않습니다.
- 다른 언어/엔진으로 만든 월드는 TCP 대신 `POST /api/ingest`만 구현해도 됩니다.
