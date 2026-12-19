# F11 6WA + HUD | 2026-12-19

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
    - **`slot 11` (`0x08672d80`)**: 내부에서 `updateCallTables`를 3곳(`0x8672dc1`, `0x8672e05`, `0x8672e2e`) 직접 호출.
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
