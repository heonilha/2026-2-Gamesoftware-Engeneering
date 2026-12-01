# 햇살마을 3D 에셋 (Blender 5.2)

기존 2D 아틀라스(`atlas.png`)의 인물·몬스터·집을 로우폴리 3D로 다시 만든 리소스입니다.
게임 코드는 아직 이 파일들을 쓰지 않습니다. 기존 `atlas.png` / `atlas.txt` 는 그대로 둡니다.

| 파일 | 내용 |
|---|---|
| `npc_modular.blend` | 공용 리그 `NPC_Rig` + 파츠 라이브러리 + 프리셋 NPC 8명 |
| `monsters.blend` | slime / king / mushroom / boar (각자 리그) |
| `house_kit.blend` | 집 조립 키트(구조/외부 소품/실내 소품) + 예시 집 7채 |
| `export/*.glb` | 게임에서 쓸 glTF (Y 위, 정면 +Z, 1 유닛 = 1 타일) |
| `previews/*.png` | 쿼터뷰 미리보기 렌더 |
| `scripts/*.py` | 위 결과물을 만드는 생성 스크립트 (`build_all.bat` 으로 전체 재생성) |

## 공통 규칙
- 1 BU = 1 타일(1m), Blender 에서 Z 위 / 정면 -Y. glTF 로는 Y 위 / 정면 +Z.
- 로우폴리 + 플랫 셰이딩, 텍스처 없이 단색 머티리얼(`scripts/common.py` 의 `PALETTE`). 창문 유리만 약한 발광.
- 색 변경은 머티리얼 교체로 한다 (예: `Cloth_Blue` → `Cloth_Green`).

## 애니메이션 (캐릭터·몬스터 공통 이름)
| 클립 | 길이(30fps) | 루프 | 비고 |
|---|---|---|---|
| `BasePose` | 2f | - | 기본 포즈. 모든 동작이 이 자세에서 시작해 이 자세로 끝난다 → 방향 전환·동작 전환 보간 기준 |
| `Idle` | 40~60f | O | 숨쉬기 |
| `Walk` | 24~32f | O | |
| `Run` | 14~20f | O | |
| `Turn_L90` / `Turn_R90` / `Turn_180` | 15~24f | - | 루트 본이 Z(위)축으로 +90/-90/180도 돌아간 채 끝남 |
| `Attack` | 25~46f | - | 사람: 검 내려베기 / 슬라임: 점프 덮치기 / 버섯: 박치기 / 멧돼지: 앞발 긁기 후 돌진 |
| `Jump` | 30~36f | - | 웅크림 → 체공 → 착지 |

- 모두 **제자리(in-place)** 동작입니다. 공격 돌진 거리(`rpg.txt` 의 `dash_speed`)나 이동은 게임 코드가 맡고, 애니메이션은 루트를 0.1~0.2 정도만 움직입니다.
- 회전 클립은 루트 yaw 로 끝나므로, 게임에서는 클립이 끝날 때 엔티티 방향을 그만큼 돌리고 `BasePose`/`Idle` 로 넘기면 됩니다.
- Blender 안에서는 리그마다 동작별 NLA 트랙이 있습니다. 하나만 보려면 나머지 트랙을 mute 하세요.

## 1. 모듈식 NPC (`npc_modular.blend`, `npc_parts_library.glb`)
모든 파츠가 같은 리그 `NPC_Rig`(18본)에 스킨되어 있어서, 카테고리마다 하나씩 골라 붙이면 새 NPC가 됩니다.

| 카테고리 | 파츠 |
|---|---|
| Head | `head_base` (머리·귀·목·코, `Skin_*` 로 피부색) |
| Face | `face_basic`(눈·눈썹·볼터치·입), `face_smile`(눈웃음), `face_happy`(활짝 웃음), `face_worried`(처진 눈썹·물결 입·식은땀) — 뒤의 둘은 대화 초상화 표정용 |
| Hair | `hair_short`, `hair_messy`, `hair_long`, `hair_bob`, `hair_perm`(뽀글이 파마), `hair_bald`(옆머리만) |
| Top | `top_tee`, `top_cardigan`, `top_jacket`, `top_vest_shirt`(조끼+넥타이), `top_apron`, `top_overalls`, `top_plaid_jacket`(체크 재킷), `top_vest_belly`(조끼+배), `top_durumagi`(두루마기) |
| Arms | `arms_long`(긴소매), `arms_short`(반소매) — 손 포함 |
| Legs | `legs_pants`, `legs_shorts`, `legs_skirt` |
| Shoes | `shoes_sneaker`, `shoes_boots`(장화), `shoes_gomusin`(고무신) |
| Accessory | `acc_straw_hat`(밀짚모자), `acc_cap`, `acc_glasses`, `acc_backpack`, `acc_crossbag`, `acc_hairpin`, `acc_beard`(턱수염), `acc_goatee`(흰 수염), `acc_gat`(갓), `acc_axe_belt`(허리띠+도끼), `weapon_sword` |

본: `root, hips, spine, chest, neck, head, upper_arm/forearm/hand.L/R, thigh/shin/foot.L/R`

프리셋 (`export/npc_*.glb`, 기존 2D 인물과 같은 차림):
`player`, `sunja`(할머니), `deokbae`(농부), `sohee`, `elder`(이장님), `kid`(0.82배), `man`, `woman`
특별 NPC(다른 마을): `daeho`(솔바람 벌목 반장), `malsun`(물안개 어부댁), `geumbok`(장터 상단 주인), `hunjang`(돌담 서당 훈장)

새 NPC 만들기 (Blender): `NPC_Rig` 를 복제(Alt+D) → 파츠 오브젝트를 복제해 새 리그의 자식으로 두고 Armature 모디파이어의 Object 를 새 리그로 지정 → 필요하면 머티리얼 교체.
스크립트로 만들려면 `scripts/build_npc.py` 의 `PRESETS` 에 한 줄 추가하고 다시 빌드하면 됩니다.

## 2. 몬스터 (`monsters.blend`, `export/monster_*.glb`)
`rpg.txt` 의 몬스터 id 와 같은 이름입니다.
- `slime` — 본 3개(root/body/top). 몸이 위아래 본 사이로 부드럽게 가중치가 나뉘어 있어 스쿼시·스트레치가 됩니다.
- `king` — 같은 리그 + 왕관/보석, 오브젝트 스케일 1.8.
- `mushroom` — root/body/cap/leg.L·R/arm.L·R. 갓 아래 기둥에 얼굴.
- `boar` — 14본 사족 리그(앞·뒷다리 2마디, 목, 머리, 꼬리), 엄니·갈기.

## 3. 집 조립 키트 (`house_kit.blend`, `house_kit.glb`)
- 기초 높이 0.2, 벽 높이 2.0 → 벽은 z=0.2, 박공·지붕은 z=2.2 에 놓습니다.
- 벽 조각은 X 방향 1m, 바깥면 -Y, 원점은 벽 중심선 바닥 가운데. 좌/우 벽은 Z축 -90/+90, 뒷벽은 180 회전.
- 지붕은 용마루가 X 방향. 폭 3/4/5/6 m 용 `roof_wN`(1m 조각), 양 끝에 `roof_end_wN`, 좌우에 `gable_wN`.

| 분류 | 조각 |
|---|---|
| 구조 | `foundation_1x1`, `floor_wood_1x1`, `wall_plain`, `wall_window`, `wall_window_wide2`(2m), `wall_door`, `wall_corner`, `door_wood`, `door_glass`, `chimney`, `steps_stone`, `gable_w3~6`, `roof_w3~6`, `roof_end_w3~6` |
| 외부 소품 | `shutters`, `window_box`(꽃 화단), `awning_1m`(줄무늬 차양), `sign_board`, `porch_lamp`, `mailbox`, `fence_1m`, `gate_1m`, `bench`, `barrel`, `crate`, `flower_pot`, `onggi_jar`(장독), `woodpile`, `potted_plant` |
| 실내 소품 | `table`, `chair`, `bed`, `wardrobe`, `bookshelf`, `rug`, `low_table`(밥상), `cushion`(방석), `kitchen_counter`, `fridge`, `floor_lamp`, `tv_old` |

예시 집 (`export/house_*.glb`, 기존 아틀라스 이름과 동일): `blue`, `orange`, `red`, `green`, `shop`, `village_hall`, `barn`
— 모두 위 조각을 링크 복제로 조립했고, 벽/지붕/덧문 색만 머티리얼 교체로 바꿨습니다.
새 집은 `scripts/build_house_kit.py` 의 `HOUSES` 에 (폭, 깊이, 색, 벽 구성, 소품) 을 추가하면 됩니다.
