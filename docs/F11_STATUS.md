## 2026-12-21 · MOST2-LIVE 통합 후보판

RC3-MOST2-LIVE는 DPF 전용 버전을 대체한다. 현재 차량 `slot-b`에 `RC3-MOST2-LIVE` 설치 및
`most2.on` 활성(`most.off` 제거) 상태이며, AA 오버레이 정상 송출과 `/fs/sda1/` 여유 공간(10% 사용,
여유 447 MB, `freeze-*` 0개)을 확인했다. 3시간 48분 완전 절전 후 ENET 미연결 냉간 시동에서
DPF·구동계(`drive_mask=511`)·xDrive(`xdrv_ok=1`) 수신을 확인했다. 변속 시 `MOST2 reader exited rc=5`
끊김과 냉간 시동 중 깜빡임 보완분을 반영했다. 변속·주행 지속성은 재빌드·설치 후 확인한다.
most2.on이 있고 most.off가 없는 부팅에서만 통합 MOST를 선택한다. 설치와 설정 변경은 별도 협의한다.
한 리더가 DPF, 구동계, xDrive를 순차 수집한다. 세 iDrive 플러그인과 AA 정보창이 같은 RAM 파일을 읽는다.
AA는 MOST2 파일이 없을 때 기존 HSFZ 파일을 사용한다. MOST2의 DPF 20초, 구동계 12초, VTG 8초 만료를
각각 적용한다(DPF 재생 집계 만료도 20초로 통일). 일시 `rc=5` 오류 시 기존 표본을 유지하며 6단계 백오프를
수행하고, `boot.sh`는 `/fs/ram3/f11-most-live.log` 보존 및 `most2.on` 활성 동안 `10/15/30초` 지속 재기동(수동·화면 재진입 시 `/fs/ram3/f11-most-retry`로 즉시 기상, `rc=11` 1초 재시작)한다. `DPF 진단 및 재생` 상단에 `강제 새로고침 (재연결)` 버튼(`668x240` 이미지, `구동계정보`는 기존 `668x340` 유지)을 추가했고, `Restart service`도 `most_dde`/`nbt_diagd_x86`를 정리해 MOST2를 다시 시작한다. `most_live.hpp`는 단발 `ECU_NRC`(2회)·VTG 무효(4회) 시 직전 값을 유지해 `--` 깜빡임을 줄인다. 일부 데이터가 빠지면 --, 모두 만료되면 BMW WAIT를 표시한다. 차량 조회를 추가하지 않는다.
AA 정보창은 상단 기어를 확대하고 왼쪽에 OIL·CLT·ATF, 오른쪽에 RPM·BST·BAT를 정렬한다.
AA의 전후륜 추정 배분 바는 전륜(F) 흰색, 후륜(R) 고정 사선이며 경계만 비율에 맞춰 이동한다.
P/N 또는 VTG 표본이 유효하지 않으면 단색으로 표시한다. iDrive의 xDrive 화면은 기존 디자인을 유지한다.
유효한 재생 활성 신호를 처음 받은 시점부터 REGEN 경과시간과 그을음 변화량을 표시한다.
활성 신호가 꺼지면 END와 마지막 결과를 30초간 표시한다. END는 재생 성공 여부를 판정하지 않는다.
재생 중에 AA가 시작되면 관측된 구간만 집계한다. 진단 중단, 데이터 만료 또는 소스 전환 시 집계를 초기화한다.
HSFZ에서는 dpf_valid를 제공하는 동봉 데몬과 함께 사용한다. 재생을 요청하는 기능은 추가하지 않았다.
상단 기어는 CDS driving.gear를 사용한다. 로컬 주행 로그에서 관측한 5~12를 D1~D8로 대응시켰다.
1=N, 2=R, 3/15=P, 4=D, 미상은 --다. 실제 계기판과 단수 대조는 아직 남았다.
기어 포함 표시 갱신 간격은 500ms이며, 후진 카메라와 PDC의 기존 AA 숨김 동작을 유지한다.
빌드는 기존 전체 QNX 빌드의 FFmpeg 헤더와 정적 라이브러리가 필요하다.
xDrive는 MOST와 HSFZ 모두 기존 구동계 그림, 엔진 토크 원형 게이지, FRONT/REAR 추정 토크와 배분 바를 사용한다.
VTG 목표 토크는 수집만 한다. 변속·주행 지속성과 `/fs/ram3/f11-most-live.log` 확인이 다음 검증 항목이다.

## 2026-12-21 · RC3-MOST2 로컬 주행 후보판

실차는 RC3-MOST1 slot-a 및 most.off 유지. 아래 과거 설치 기록과 별개로 MOST2 설치·냉간·주행 검증은 미실시.
기본 HSFZ에서 F303 응답 검사를 강화했다. 별도 합의가 필요한 MOST2 모드는 DPF 전용으로
HSFZ와 동시에 실행하지 않는다. 진단 저장소 PROJECT_HANDOFF.md에 빌드 및 제약을 기록했다.

- 기존 속도별 500~900m에 직선 접근용 200m를 더한다. 횡거리 상한은 기본 24m, 추가 구간 18m,
  방향 미상 14m다. 등록 방향 오차는 기본 35도, 추가 구간 15도다. 가까운 평행도로 오탐과 곡선 누락 가능성이 있다.
- 회전 80m 이내에는 도로명을 유지한다. 이후 카메라부터 3초 표시하고 300m 밖에서 도로명과 교대한다.
  과속 중에는 교대하지 않는다. HIT와 6WA CAM HUD send의 mono_ms는 HU 매칭과 전송 호출 시각이다.
  실제 HUD 노출이나 AA 내비 최초 안내는 별도 관측이 필요하다.
- 12/21 3개 주행의 live STAT 122개를 반올림된 위치·방향으로 비교했다. 고정형 등 기존 매칭 9개 중
  횡거리 약 26m 한 건을 제외했다. 새 조기 매칭은 없었다. 실차 정답이나 연속 궤적은 아니다.
- RC3 정차 화면 유지 수정은 그대로다. 정차 재발 여부와 TJA 실제 횡제어는 미확인이다.

# F11 6WA + HUD | 2026-12-20

## 2026-12-20 야간 · RC3-MOST1 설치 및 주차 시험 완료

차량 부팅 로그에서 **F11-CID-7ff4b517-RC3-MOST1 (slot-a)** 확인. 초록색 표시까지 완료했다.
로컬 설치본은 `dist/F11-CID-7ff4b517-RC3-MOST1.zip`이다. 재설치할 필요 없다.
NBT의 `/var/opt/hmi/data/rw/NbtAndroidAutoRT/most.off`를 생성해 부팅 시 MOST 기록을 껐다.
이 표식은 제거 전까지 유지된다. HSFZ 데몬은 정상 복귀했다. NBT에서 `/sbin/shutdown` 실행 금지.

- **다음 출근길**에는 시동과 AA 기동 후 정차 상태에서 이웃 저장소 `F11_TJA_Focus.cmd`를 실행한다.
  ENET 연결과 5개 후보 READY를 확인한다. 시동 전에는 KOMBI 3개만 응답했고 시동 후 11초간 184행을 수집했다.
  운전 중 조작하지 않는다. 도착 후 주차 상태에서 종료하고 데몬 복귀를 확인한다. TJA ACTIVE 판정은 미확정이다.
- **AA 실차 확인**은 정차 중 지도 화면이 다시 사라지는지, 과속 경고 뒤 상세정보 유지와 구간 이탈 정리가
  정상인지에 집중한다. RC3에 이 변경이 포함됐다. 옆길 오탐과 경고 지연은 아직 남아 있다.
- **MOST**는 같은 부팅에서 ENET 분리 후 미션오일 34°C를 5회 수신했다. DPF 개별 9개는 NRC 31이었다.
  임시 리더로 기존 HSFZ 정의 F303의 12바이트 이력 추정값과 8바이트 구동계 응답을 확인했다.
  MOST 자체 정의와 처음부터 ENET 없는 부팅은 미검증이다. 실시간 플러그인은 계속 HSFZ를 사용한다.

[진단 시험 근거와 절차](https://github.com/mulab1130-max/nbt-f11-diag/blob/main/docs/PROJECT_HANDOFF.md) ·
[새 대화용 인계 프롬프트](https://github.com/mulab1130-max/nbt-f11-diag/blob/main/docs/NEXT_SESSION.md)

## 다음 AA 작업 · 카메라 오탐과 HUD 표시 지연

카메라 추가 제보는 미해결이다. 옆길 오탐과 AA 내비 대비 100~200m 늦은 안내가 있다.
`src/android_auto/knob/f11_speedcam.hpp`의 query 기준은 등록 방향 차이 60도 이내
(방향 미상은 생략), 정면 방위차 45도 이내, 횡거리 60m 이내, 15m 이상이다.
예고 반경은 현재 시속 숫자 × 10m를 500~900m로 제한한다. AA 길안내 중 도로명 교대나
회전까지 80m 이내의 우선 표시도 최초 노출 시점을 바꿀 수 있다. 이번 시험판은 이 값을 유지했다.
다음 작업은 분기·평행도로에서 최초 GPS 매칭과 실제 HUD 표시 시각을 대조한 뒤
횡거리·방위차와 예고 거리 보정을 따로 검증하는 것이다. 무조건 반경만 늘리면 오탐이 늘 수 있다.

## 2026-12-20 오후 빌드 기록 (`7ff4b51` / `nbt-f11-diag 663f71c`)

로컬 설치본 `F11-CID-7ff4b517-RC3`은 F11 통화 팝업 옵션을 포함한다. QNX 빌드와 설치 ZIP 매니페스트 27개 항목 검증을 마쳤다. 차량 설치 및 주행 검증은 아직 하지 않았다.

- 정상 AA 세션에서는 기본적으로 정지 화면을 시간 제한 없이 유지한다. 별도 `decoder.stale` 설정은 우선 적용한다. 세션 종료, 후방카메라, 주차 보조 전환은 별도로 처리한다.
- 과속 경고 다음에 제한속도·종류·거리를 보여 준다. 구간 이탈은 GPS 이동거리 대비 종점 접근량이 55% 미만인 이동을 누적해 250m 이상, 5회 이상일 때 판단한다. 정상 진행은 누적치를 줄인다. 도로 형상이 없는 추정이므로 평행도로와 긴 굽은 길은 실차 확인이 필요하다.
- 영상 테스트 13개와 카메라 66,143건 DB 회귀 테스트를 통과했다. Windows에서는 임시 DB 경로와 fsync 호출을 호스트에 맞춰 중간 분기 모의 주행도 확인했다.

- **AA 정지 화면 유지 및 과속카메라 HUD 보완 (`83c0d1c`, `207b1ac`)**:
  - `src/android_auto/decoder/nbt_picture_stale.h` · `nbt_decoder.c`: 세션 하트비트가 정상인 상태에서 정지 영상(static video) 프레임이 이어질 때 불필요하게 화면을 숨기거나 끊지 않고 유지하도록 보완(`test_picture_stale_host.c` 통과).
  - `src/android_auto/knob/f11_speedcam.hpp` · `nbt_cluster.cpp`: 경고 사이 구간에서도 AA 카메라 세부 정보를 유지하고, 이탈(분기)한 구간단속은 정리하도록 개선(`test_f11_speedcam_host.cpp` 통과).
- **MOST UDS 터널 실차 주차 확인 (`nbt-f11-diag 663f71c`, `docs/MOST_DDE.md`)**:
  - ENET 분리 직후 같은 부팅 세션에서 MOST 터널(`0x06F0` / `0x050` / `31 01 0F 0B`)로 **DDE(`0x12`) Mode 01(MAP 1060 mbar, 대기압 1020 mbar, 부스트 +0.04 bar, 흡기 14.0℃)**과 분리 약 20초 뒤 **VTG(`0x19`) 실제·목표 토크(각 1 Nm)** 수신 성공.
  - DDE·EGS·VTG·DSC 4개 ECU 모두 `22 F197`에서 `ECU NRC=31`을 반환해 터널 도달 자체는 확인됐으며, **냉간 시동(처음부터 ENET 미연결) 및 연속 조회 검증**이 다음 단계다.

## 2026-12-19 오후 실차 검증 및 5대 항목 진행 현황

실차 `slot-a`에 **F11 CID RC1 (`461c605`)**을 설치하고 주행 검증을 진행했다(`slot-b`는 RVC3 `78ffc7f` 유지). 5가지 주요 항목의 현재 상태는 다음과 같다.

1. **TJA (5AR) 수집·분석 (대조군 확보, `ACTIVE` 미확정)** — 16:53~17:01 구간 ACC/TJA 버튼 ON/OFF 집중 수집 완료(실제 조향 개입은 미발생, 음성 대조군으로 활용). `KAFAS2 4003`(4분 카운터)과 `KOMBI 4045`(고정값)는 후보에서 배제했다. 미검증 신호로 HUD `ACTIVE`를 표시하지 않는 원칙을 유지한다. 세부 분석은 `nbt-f11-diag` 문서 참조.
2. **전화 화면 제어 (수신·발신 0프레임 차단 반영 완료, `385456c`)** — 실차 `slot-a`(RC1)에서 **수신 전화 0프레임 차단 및 후진/PDC 크래시 없음**을 확인했다. 이후 정차 발신 2회 로그(`640.284`, `659.596`, `664.302`)에서 발신 전화도 기존 `Active` 경로(`kind=2`, `pc=0x086728f7`)로 `kCall`(`up`)보다 318~350ms 먼저 들어옴을 확정했다. `src/idrive/call_popup.hpp`에 `(kind == Active && !id && !up)` 조건을 추가해 신규 발신도 0프레임 차단하도록 보완하고(PDC/후진/이탈 직후 중도 `Active`, 수동 `TEL`, NAD, 다중 통화는 기존처럼 순정 위임), `test_call_popup_host.cpp` C++98 유닛 테스트를 통과했다.
3. **진단 데몬(`nbt_diagd`) 냉간 시동 ZGW 게이트 확정 → MOST 터널 전환 검증 중** — 오후(25회 실패)와 저녁(4회 실패) 2연속으로, 냉간 시동 직후에는 `ZGW unavailable`가 반복되다가 **OBD에 ENET 케이블을 꽂는 순간** 데몬 재시작 없이 즉시 회복됨을 확인했다. 일반 CAN OBD 스캐너(Vgate iCar Pro 2S)는 Pin 8 미지원으로 ZGW 이더넷을 깨우지 못하며, 이에 `nbt-f11-diag`에서 MOST UDS 터널(`most_dde`) 실차 검증을 진행 중이다.
4. **AA 화면 순간 멈춤(iDrive AA 창 노출)** — `83c0d1c`/`207b1ac`에서 정상 하트비트 중 정지 영상 프레임 유지 로직을 선반영했으며, 실차 주행으로 재현 여부를 확인한다.
5. **6WA HUD 도로명 주소란 페이징 개선 (`4586cc2` 반영·호스트 검증 완료)** — 7글자 강제 분할과 `[공란]` 깜빡임 문제를 해소하기 위해 아래 수정분을 반영하고 C++98 환경에서 기존 문제 케이스 5건 + 신규 실도로명 12건 테스트를 통과했다.
   - `src/android_auto/knob/cluster_text.hpp`: `ctext::roadPage` 폭 `14 → 16`컬럼 확대, 쉼표(`,`) 우선 구절 분리, 도로명·교차로 접미사(`로/길/교/터널/차도/고가/거리/IC/JC/TG`) 뒤 의미 분리(숫자/`방면`·`방향`·`쪽`은 결합 유지), `·`/`/` 짧은 구절 유지, 단독 `방면`/`방향`/`쪽` 잔여 페이지 제거.
   - `src/android_auto/knob/nbt_cluster.cpp`: F11 6WA HUD(`0x0C`/`0x02`) UTF-16BE 전송 시 빈 ISO 사전 초기화(`text(inst, "")`) 생략으로 `[공란]` 제거, 페이지 교대 주기 `1500ms → 1000ms`(250ms 루프 4틱 배수) 단축.
   - `src/android_auto/knob/test_cluster_text_host.cpp`: 신규 페이징 규칙 유닛 테스트 추가.

## F11 CID RC1 수신 화면 제어 후보판

[RC1 소스 커밋 461c605](https://github.com/mulab1130-max/nbt-android-auto/commit/461c605eb5473e906b6dc370d0a85f1b3d3fc4ac) · [설치와 정차 시험 및 복구 안내](F11_CID_RC1.md)

QNX 전체 빌드와 로컬 HmiMain3D 기반 x86 호출 시험이 통과했다. 호스트의 4스레드 모형에서 요청 40만 건을 처리한 결과 오류는 0건이었다. 후진/PDC 검사 14개와 설치기 슬롯 보호 시험도 통과했다. Windows 설치 파일은 내장 파일 27개의 SHA-256을 검증하고 오프라인으로 실행했다.

- **실차 검증 요약 (2026-12-19 오후, `slot-a` 설치)** — 수신 전화 0프레임 차단 성공, 후진/PDC 크래시 없음. 발신 전화는 순정 화면 전환이 발생해 주행 로그 확인 후 후속 보완 예정. FAST의 대기 시간 변경은 원복했고 RVC3의 기존 복귀 동작을 유지한다.

- **적용 범위** — F11 전용 빌드에서만 활성화한다. 기존 6WA 설정, 정상 OE 서비스와 주차 화면 감시, 일치하는 HMI 코드 및 테이블, AA 실행·포커스·표시, 유효한 기어와 PDC 해제를 요구한다. F6처럼 OE 통합이 꺼져 있으면 순정을 유지한다.
- **연결 방식** — 전화 제어부의 자동 요청 두 곳만 식별한다. LegacyFW가 인자를 정리한 뒤 호출하는 CHmiPopupService 인스턴스에서 요청을 구분한다. 원본 테이블과 실행 코드는 수정하지 않는다. 복사한 테이블을 원자적으로 연결하고 종료 시 해당 테이블을 여전히 소유할 때만 복원한다. 다른 앱과 수동 요청은 기존 함수로 전달한다. 이 경로는 공통 팝업 서비스에 닿으므로 다른 팝업도 회귀 시험한다.
- **우선권** — 내장 전화(NAD), 여러 통화, 일치하지 않는 통화 ID, 오래된 AA 상태, kLeave, 숨김, 후진, PDC 활성 및 해제 후 1초, 잠금 경합에서는 순정으로 넘긴다. 플러그인은 HFP 오디오, MFL, 계기판을 조작하지 않는다. 순정 팝업 준비 작업이 이미 일어난 뒤라서 포커스가 먼저 바뀌는지와 종료 시 후속 효과를 별도로 확인해야 한다.
- **진단** — 플러그인 로그에 `CID F11 popup adapter ready`가 있어야 연결된 것이다. `CID automatic phone popup skipped`의 1은 수신, 2는 같은 통화의 응답 경로다. `passed`는 순정 위임이다. 표시가 실제 유지됐다는 뜻은 아니다. 새 로그에는 전화번호, 통화 ID, 위치를 남기지 않는다.
- **중지와 복구** — `/var/opt/hmi/data/rw/NbtAndroidAutoRT/cid-popup.off`가 있으면 다음 요청부터 순정으로 넘긴다. 이전 슬롯으로 돌아가려면 iDrive의 슬롯 선택에서 이전 정상 버전을 지정하고 기존 NBT 재시작 절차를 따른다. HU에서 `/sbin/shutdown`은 금지한다.

### 빌드와 검증

1. 전용 빌드는 환경 변수 `NBT_F11_CID=1`을 설정한 프로세스에서 `python scripts/build_all.py`로 만든다. 일반 빌드는 이 기능을 포함하지 않는다. F11 CID 설치기는 실행 슬롯이 불명확하거나 대상과 같으면 쓰기 전에 중지한다. 기존 6WA 설정이 필요하다. 로컬 결과물과 `local/HmiMain3D`를 GitHub에 올리지 않는다.
2. `src/idrive/test_call_popup_host.cpp`, `test_call_popup_threads_host.cpp`, `test_call_focus_host.cpp`, `test_pdc_state_host.cpp`와 `python installer/test_installer_guard.py`를 실행한다. 스레드 시험은 호스트 모델에서 실행한다.
3. 로컬에 unicorn 2.1.4와 pyelftools 0.32가 있는 환경에서 `python scripts/test_call_popup_abi.py <빌드된 libNbtAndroidAutoMain.so 경로>`로 QNX x86 호출을 검증한다. 실제 HMI 파일과 QNX 플러그인을 읽고 서비스 객체와 외부 의존성은 모의로 제공한다. 이 시험은 QNX 스케줄러와 실제 차량의 화면을 재현하지 않는다.
4. 정차 시험에서 수신 직전부터 응답·종료까지 순정 전화 화면 0프레임, AA 포커스 손실 0회, 전화 복귀 MENU/785 0회를 함께 확인한다. 수신 거절·부재중·발신·대기 통화, 양방향 음성, MFL 수신·종료, 6WA, 수동 TEL/MENU, AA 연결 해제, 볼륨 등 다른 팝업과 순정 후진/PDC 우선권도 확인한다. 문제가 있으면 시험을 중단하고 RVC3로 복구한다.

## 차량과 배포 상태

- **현재 실차 설치:** **RVC3 (`78ffc7f`, `slot-b`)**
  - **수신 전화 복귀:** 1차 `246.105 → 247.902` (**1.80초**, 이전 3.80초), 2차 `250.738 → 252.481` (**1.74초**, 이전 3.73초 / 6.87초). 두 차례 모두 1차 `MENU → 450ms → 785`로 즉시 성공(`MENU→785` 0.505초, `785→hold focus 1` 0~45ms).
  - **진단 데몬:** 정상(`diagd launch pid=1073234`, `nbt-f11-diag-overlay` 211 bytes 갱신).
  - **조그셔틀 분할화면:** `DPAD_UP`으로 상단 플로팅 버튼(`🔍`, `⚙️`, `안전운전`) 진입 확인(해결).
  - **과속카메라 / 후진·PDC 장기 확인:** 추가 주행 시 확인 예정.
- **RVC4 (`keep video`) 로컬 실험 수정:** 미설치. RVC3에서 울리자마자 **즉시** 순정 통화 화면으로 전환됨을 확인해(`Checker`의 +0.58초 `touch(kHidden)` 이전) 폐기/원복 대상.
- [진단 및 TJA 인수인계](https://github.com/mulab1130-max/nbt-f11-diag/blob/main/docs/PROJECT_HANDOFF.md)

## 최우선 과제 — AA 수신 전화 0초 차단 (교차검증용 정리)

### 1. 실차 블루투스 매트릭스 (2026-12-19 확정)
- 전화 ON / 미디어 ON: 납치됨 (RVC3에서 1.74~1.80초 복귀)
- 전화 ON / 미디어 OFF: 납치됨 (**A2DP 무관, 순정 HFP `093`/`090` 단독 원인 확정**)
- 전화 OFF / 미디어 ON, 블루투스 미연결: 납치 안 되나 차 통화음·마이크 사용 불가
→ **전화 ON(미디어 ON/OFF 무관)** 유지가 필수다.

### 2. RVC3 기준 실차 관찰
- RVC3에서는 `Checker`가 +0.58초에 `touch(kHidden)`을 호출하기 전인 **벨 울림 직후(0초)**에 이미 순정 통화 화면으로 전환된다.
- 따라서 영상 레이어를 숨기지 않는 방식(`keep video`)만으로는 초기 전환을 막을 수 없다.

### 3. `HmiMain3D` 로컬 분석 결과 (바이너리는 `local/HmiMain3D`, GitHub 미업로드)
- 대상: `/fs/sda0/opt/hmi/bin/zipped/HmiMain3D` (압축 해제 25,707,140 bytes, ELF32 x86 LE, `PT_LOAD 0x08048000` / `0x09856428`).
- **코딩(`va_*`) 여부:** 전화 수신 팝업이나 통화중 화면을 끄는 `va_*` 플래그 없음 (`va_*POPUP*`은 HVAC/볼륨/내비/FDS/알림/LED용뿐).
- **CID(메인 화면) 전화 팝업 제어부:** `CPhoneCallController` (`../../../../../hmi2012/app/hmiphone/legacycode/CPhoneCallController.cpp`)
  - `CPhoneCallController::updateCallTables`: **`va = 0x08672372`** (file `0x62a372`)
  - `PCC::updateCallTables: OpenACTAllowed=%s, #calls=%d`: string `va = 0x0957c310`, ref **`va = 0x08672589`**
  - `PCC::updateCallTables: NewRinging: open incoming call popup = %s`: string `va = 0x0957c3d1`, ref **`va = 0x086727fd`**
  - `20CPhoneCallController` RTTI: `typeinfo va = 0x0957c778`, vtable 5개(`0x0957c688`, `0x0957c6d0`, `0x0957c6e8`, `0x0957c700`, `0x0957c734`).
  - 메인 vtable(`0x0957c688`, `offset_to_top=0`):
    - **`slot 11` (`0x08672d80`)**은 두 번째 인자를 0으로 놓고 `0x08672d8e`에서 `updateCallTables`로 점프한다. 세 직접 호출(`0x8672dc1`, `0x8672e05`, `0x8672e2e`)은 각각 별도 함수에 속한다.
    - `0x08672812`에서 수신 팝업 허용 여부를 분기한다. `0x08672831`과 `0x086728f2`가 서로 다른 객체로 `LegacyFW::openPopup`을 호출한다.
    - 보조 슬롯: `slot 4` (`0x08671024`), `slot 15` (`0x08673112`).
  - `CIC*` 계열(`CICIncomingCallController`, `CICActiveCallController` 등)은 6WA 계기판용으로 CID와 별개.
  - 추가 관련 클래스: `CPhoneActivitySelection` (`typeinfo va = 0x0958367c`), `CPhoneActivity_CID_CT_Phone_IncomingCall`, `CPhoneActivity_CID_CT_Phone_ActiveCalls`, `CHmiPhoneApplication`.

### 4. 교차검증 요청 사항
1. `slot 11` 전체를 건너뛰면 MFL 통화/종료 버튼, 통화 상태 갱신, 6WA 표시까지 영향을 줄 위험이 크다. `updateCallTables`(`0x08672372`) 내 `OpenACTAllowed` / `open incoming call popup` 조건 분기에서 어떤 플래그/객체 호출이 CID 팝업만 여는지 확인 후 최소 침습 후킹 지점을 결정할지 검토 필요.
2. `CPhoneActivitySelection` 또는 `CHmiPhoneApplication` 계층에서 메인 화면 전환만 안전하게 억제할 더 나은 경로가 있는지 비교 필요.
3. 어떤 방식이든 순정 HFP 통화음·마이크, 운전자 이탈(`kLeave`), 후진/PDC 우선권은 반드시 유지한다.

## RVC1~RVC2 반영 유지 항목

- 첫 시동 후 후진/PDC 복귀 시 화면 크래시·HU 재부팅 방지: 후진 또는 PDC 1/3 활성 중 및 모두 해제 후 1초간 AA 출력 억제 (장기 확인 진행).
- 시동 시 진단 데몬 복구: `service.lock` 대기 루프, RPM/부스트 15초 누락 재연결, 2/4/8/15초 백오프, 직전 로그 RAM 보존 (실차 정상 확인).
- 6WA 도로명 7글자 초과 시 1.5초 페이지 교대, 미디어 롤러 `표시정보 없음` 완화, 오래된 진단 데이터 표시 개선.
- 과속카메라: GPS 기반 정상 작동, 거리 속도×10(500~900m), 단독 모드 과속 교대(`!!경고!!` ↔ `[속도] 종류`) 및 거리 중복 수정. AA 내비 모드 과속 문구는 별도 검토.
