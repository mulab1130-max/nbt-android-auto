#!/usr/bin/env python3
"""
Generate BMW NBT iDrive PluginApp resources (XML, .manifest, *_ALL_Texts.zip, *_ALL_Images.zip)
for the 3 direct entries under iDrive VehicleInformation:
  1. NbtF11Dpf   -> "F11 DPF Diag & Regen"
  2. NbtF11Dtc   -> "F11 Fault Codes (DTC)"
  3. NbtF11Drive -> "F11 Vehicle Display" (live 560x300 visual gauge cluster via bmw::Image)
"""

from pathlib import Path
import struct
import sys
import xml.etree.ElementTree as ET
import zipfile
import zlib

LANGUAGES = [
    "de", "en-UK", "en-US", "es-US", "es-ES", "fr-FR", "fr-CA",
    "it", "pt", "ru", "ko", "ko-KR", "ja", "zh-CN",
]


def make_placeholder_png(width: int = 560, height: int = 300) -> bytes:
    """Create a valid dark-amber placeholder PNG (560x300) for NbtF11Drive_ALL_Images.zip."""
    def chunk(tag: bytes, data: bytes) -> bytes:
        return struct.pack("!I", len(data)) + tag + data + struct.pack("!I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    ihdr = struct.pack("!IIBBBBB", width, height, 8, 2, 0, 0, 0)  # 8-bit RGB
    rows = bytearray()
    bg_row = b"\x09\x0c\x11" * width
    hdr_row = b"\x12\x18\x22" * width
    amb_row = b"\xff\x8c\x00" * width
    for y in range(height):
        rows.append(0)
        if y < 28:
            rows.extend(hdr_row)
        elif y < 30:
            rows.extend(amb_row)
        else:
            rows.extend(bg_row)
    idat = zlib.compress(bytes(rows), 6)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", idat) + chunk(b"IEND", b"")


def make_manifest(name: str, etch_id: int) -> str:
    return f"""<?xml version="1.0" encoding="UTF-8"?>
<plugin>
  <name>{name}</name>
  <type>App</type>
  <file>{{pluginDir}}/lib{name}.so</file>
  <config>
    <autoStart>yes</autoStart>
    <dependencies>
      <pluginAppConnector>
        <type>Etch</type>
        <id>{etch_id}</id>
        <asyncCallbacks>yes</asyncCallbacks>
      </pluginAppConnector>
    </dependencies>
    <parameters>
      <DescFile>{{pluginDir}}/{name}.xml</DescFile>
      <TextDBFile>{{pluginDir}}/{name}_ALL_Texts.zip</TextDBFile>
      <ImageDBFile>{{pluginDir}}/{name}_ALL_Images.zip</ImageDBFile>
    </parameters>
  </config>
</plugin>
"""


def make_dpf_xml() -> str:
    return """<?xml version="1.0" encoding="UTF-8"?>
<pluginApps>
  <pluginApp applicationType="VehicleInformation" applicationWeight="201" text="DPF Diag &amp; Regen">
    <entryButton id="1" action="2" model="3"/>
    <actions>
      <hmiAction id="2" target="10"/>
      <hmiAction id="201" target="20"/>
      <raAction id="202"/>
      <combinedAction id="215">
        <actions>
          <raAction id="211"/>
          <hmiAction id="213" target="10"/>
        </actions>
      </combinedAction>
      <combinedAction id="216">
        <actions>
          <raAction id="212"/>
          <hmiAction id="214" target="10"/>
        </actions>
      </combinedAction>
    </actions>
    <models>
      <textIdModel id="3" textId="1" preinst="false"/>
      <textIdModel id="11" textId="1" preinst="false"/>
      <textIdModel id="21" textId="2" preinst="false"/>
      <textIdModel id="22" textId="3" preinst="false"/>
      <textIdModel id="25" textId="6" preinst="false"/>
      <textIdModel id="26" textId="7" preinst="false"/>
      <textIdModel id="23" textId="4" preinst="false"/>
      <textIdModel id="24" textId="5" preinst="false"/>
      <raImageModel id="301"/>
    </models>
    <hmiStates>
      <hmiState id="10" textModel="11" text="DPF Diag &amp; Regen">
        <components>
          <button id="410" action="201" model="21" text="Request Forced DPF Regen"/>
          <button id="411" action="202" model="26" text="Force Refresh"/>
          <image id="401" model="301">
            <properties>
              <property id="3" value="true"/>
              <property id="9" value="668"/>
              <property id="10" value="240"/>
              <property id="20" value="0"/>
              <property id="21" value="100"/>
            </properties>
          </image>
        </components>
      </hmiState>
      <hmiState id="20" parentId="10" textModel="21" text="Request Forced DPF Regen">
        <components>
          <label id="420" model="22" text="Request DPF regeneration (2E 5FB4)?"><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="423" model="25" text="Req: CLT 75C+, no lock, 60km/h+"><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <button id="421" action="215" model="23" text="Yes - Request Regen"/>
          <button id="422" action="216" model="24" text="Cancel"/>
        </components>
      </hmiState>
    </hmiStates>
  </pluginApp>
</pluginApps>
"""


def favourite_entry(xml: str, target: int) -> str:
    # HmiMain3D accepts dynamically triggered combinedAction, not a bare hmiAction.
    action = (f'<combinedAction id="791"><actions><raAction id="792"/>'
              f'<hmiAction id="793" target="{target}"/></actions></combinedAction>')
    xml = xml.replace("<actions>", "<actions>" + action, 1)
    return xml.replace("</models>", '</models><events><actionEvent id="790" action="791"/></events>', 1)


def make_dtc_xml() -> str:
    models_xml = "\n".join(f'      <raDataModel id="{301 + i}"/>' for i in range(12))
    labels_xml = "\n".join(
        f'          <label id="{401 + i}" model="{301 + i}" text="{"Press Scan to read live fault codes." if i == 0 else ""}"><properties><property id="1" value="true"/><property id="2" value="true"/></properties></label>'
        for i in range(12)
    )
    return f"""<?xml version="1.0" encoding="UTF-8"?>
<pluginApps>
  <pluginApp applicationType="VehicleInformation" applicationWeight="202" text="Trip Summary QR">
    <entryButton id="1" action="2" model="26"/>
    <actions>
      <hmiAction id="2" target="30"/>
      <raAction id="201"/>
      <hmiAction id="202" target="20"/>
      <combinedAction id="204">
        <actions>
          <raAction id="206"/>
          <hmiAction id="207" target="30"/>
        </actions>
      </combinedAction>
      <raAction id="208"/>
      <combinedAction id="215">
        <actions>
          <raAction id="211"/>
          <hmiAction id="213" target="10"/>
        </actions>
      </combinedAction>
      <combinedAction id="216">
        <actions>
          <raAction id="212"/>
          <hmiAction id="214" target="10"/>
        </actions>
      </combinedAction>
    </actions>
    <models>
      <textIdModel id="3" textId="1" preinst="false"/>
      <textIdModel id="11" textId="1" preinst="false"/>
      <textIdModel id="21" textId="2" preinst="false"/>
      <textIdModel id="22" textId="3" preinst="false"/>
      <textIdModel id="23" textId="4" preinst="false"/>
      <textIdModel id="24" textId="5" preinst="false"/>
      <textIdModel id="25" textId="6" preinst="false"/>
      <textIdModel id="26" textId="7" preinst="false"/>
      <textIdModel id="27" textId="8" preinst="false"/>
{models_xml}
      <raImageModel id="315"/>
    </models>
    <hmiStates>
      <hmiState id="10" textModel="11" text="Fault Codes (DTC)">
        <components>
          <button id="430" action="201" model="21" text="Scan Vehicle ECUs"/>
          <button id="431" action="202" model="22" text="Clear All DTCs (Engine OFF)"/>
          <button id="432" action="204" model="26" text="Trip Summary QR"/>
{labels_xml}
        </components>
      </hmiState>
      <hmiState id="20" parentId="10" textModel="22" text="Clear All DTCs (Engine OFF)">
        <components>
          <label id="420" model="23" text="Engine must be OFF (Ignition ON). Clear all DTCs?"><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <button id="421" action="215" model="24" text="Yes - Clear All DTCs"/>
          <button id="422" action="216" model="25" text="Cancel"/>
        </components>
      </hmiState>
      <hmiState id="30" textModel="26" text="Trip Summary QR">
        <components>
          <button id="441" action="208" model="27" text="Pause / Next Page"/>
          <image id="440" model="315">
            <properties>
              <property id="3" value="true"/>
              <property id="9" value="668"/>
              <property id="10" value="340"/>
              <property id="20" value="0"/>
              <property id="21" value="0"/>
            </properties>
          </image>
        </components>
      </hmiState>
    </hmiStates>
  </pluginApp>
</pluginApps>
"""


MONITOR_TEXT = {
    1: "주행모니터", 2: "구동계", 3: "xDrive", 4: "DPF", 5: "인젝터 / 터보",
    6: "미션 8HP", 7: "배터리 IBS", 8: "고장코드", 9: "DPF 강제 재생 요청",
    10: "DPF 강제 재생을 요청할까요? (2E 5FB4)", 11: "예 (강제 재생 요청)", 12: "취소",
    13: "9개 ECU 스캔", 14: "고장코드 삭제 (시동 OFF)", 15: "시동 OFF 상태에서 일괄 삭제할까요?",
    16: "예 (일괄 삭제)", 17: "다시 읽기", 18: "통계", 19: "DPF 모니터",
}


def make_drive_xml() -> str:
    # Separate confirmation states prevent tab selection from issuing a command.
    actions = ['<hmiAction id="2" target="10"/>']
    models = ['<textIdModel id="3" textId="1" preinst="false"/>']
    models += [f'<textIdModel id="{100+n}" textId="{n}" preinst="false"/>' for n in MONITOR_TEXT]
    models += [f'<raDataModel id="{320+n}"/>' for n in range(12)]
    states = []
    def button(idx, action, text):
        return f'<button id="{idx}" action="{action}" model="{100+text}" text="{MONITOR_TEXT[text]}"/>'
    def state(idx, title, contents, parent=10):
        link = f' parentId="{parent}"' if idx != 10 else ''
        states.append(f'<hmiState id="{idx}"{link} textModel="{100+title}" text="{MONITOR_TEXT[title]}"><components>{contents}</components></hmiState>')
    for tab in range(8):
        target = 10 + tab
        actions.append(f'<hmiAction id="{230+tab}" target="{target}"/>')
        body = ''
        if tab == 0:
            body = ''.join(button(500+n,230+n,n+2) for n in range(1,7))
        if tab == 2:
            body += button(510,240,9) + button(511,237,18) + button(512,250,17)
        if tab == 7:
            body += button(513,232,19)
        if tab == 6:
            body += button(514,251,13) + button(515,241,14)
            body += ''.join(f'<label id="{600+n}" model="{320+n}" text=""><properties><property id="1" value="true"/><property id="2" value="true"/></properties></label>' for n in range(12))
        else:
            models.append(f'<raImageModel id="{301+tab}"/>')
            height = 240 if tab==2 else 340
            body += f'<image id="{401+tab}" model="{301+tab}"><properties><property id="3" value="true"/><property id="9" value="668"/><property id="10" value="{height}"/><property id="20" value="0"/><property id="21" value="{340-height}"/></properties></image>'
        state(target, 18 if tab==7 else tab+2, body)
    actions += ['<raAction id="250"/>','<raAction id="251"/>']
    for n, parent in enumerate((12,16)):
        actions.append(f'<hmiAction id="{240+n}" target="{20+n}"/>')
        actions.append(f'<combinedAction id="{260+n}"><actions><raAction id="{270+n}"/><hmiAction id="{280+n}" target="{parent}"/></actions></combinedAction>')
        prompt = 15 if n else 10
        body = f'<label id="{620+n}" model="{100+prompt}" text="{MONITOR_TEXT[prompt]}"><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>'
        state(20+n,14 if n else 9,body+button(630+n,260+n,16 if n else 11)+button(640+n,220+parent,12),parent)
    return ('<?xml version="1.0" encoding="UTF-8"?>\n<pluginApps>'
            '<pluginApp applicationType="VehicleInformation" applicationWeight="201" text="Drive Monitor">'
            '<entryButton id="1" action="2" model="3"/><actions>'+''.join(actions)+'</actions>'
            '<models>'+''.join(models)+'</models><hmiStates>'+''.join(states)+'</hmiStates></pluginApp></pluginApps>')

def make_xdrive_xml() -> str:
    return """<?xml version="1.0" encoding="UTF-8"?>
<pluginApps>
  <pluginApp applicationType="VehicleInformation" applicationWeight="204" text="F11 xDrive Torque">
    <entryButton id="1" action="2" model="3"/>
    <actions>
      <hmiAction id="2" target="10"/>
    </actions>
    <models>
      <textIdModel id="3" textId="1" preinst="false"/>
      <textIdModel id="11" textId="1" preinst="false"/>
      <raImageModel id="301"/>
    </models>
    <hmiStates>
      <hmiState id="10" textModel="11" text="F11 xDrive Torque">
        <components>
          <image id="401" model="301">
            <properties>
              <property id="3" value="true"/>
              <property id="9" value="668"/>
              <property id="10" value="340"/>
              <property id="20" value="0"/>
              <property id="21" value="0"/>
            </properties>
          </image>
        </components>
      </hmiState>
    </hmiStates>
  </pluginApp>
</pluginApps>
"""


SPECS = [
    (
        "NbtF11Dpf",
        221,
        make_dpf_xml(),
        {
            1: "DPF 진단 및 재생",
            2: "DPF 강제 재생 요청",
            3: "DPF 강제 재생을 요청할까요? (2E 5FB4)",
            4: "예 (강제 재생 요청)",
            5: "취소",
            6: "조건: 냉각수 75C+, 잠금 없음, 60km/h+ 주행 (10분 쿨다운)",
            7: "강제 새로고침 (재연결)",
        },
        True,
    ),
    (
        "NbtF11Dtc",
        222,
        favourite_entry(make_dtc_xml(), 30),
        {
            1: "고장코드 확인",
            2: "9개 ECU 고장코드 스캔",
            3: "고장코드 일괄 삭제 (시동 OFF)",
            4: "시동 OFF(이그니션 ON) 상태에서만 삭제됩니다. 진행할까요?",
            5: "예 (일괄 삭제)",
            6: "취소",
            7: "주행요약 QR 회수",
            8: "QR 일시정지 / 다음 페이지",
        },
        True,
    ),
    (
        "NbtF11Drive",
        223,
        favourite_entry(make_drive_xml(), 10),
        MONITOR_TEXT,
        True,
    ),
    (
        "NbtF11Xdrive",
        224,
        make_xdrive_xml(),
        {
            1: "xDrive 구동력",
        },
        True,
    ),
]


def validate_unique_ids(plugin_name: str, xml_text: str):
    root = ET.fromstring(xml_text)
    seen = {}
    for elem in root.iter():
        if elem.tag == "property":
            continue
        eid = elem.attrib.get("id")
        if eid is None:
            continue
        if eid in seen:
            raise ValueError(f"{plugin_name}: duplicate XML id={eid!r} ({seen[eid]} vs {elem.tag})")
        seen[eid] = elem.tag


def build_resources(out_root: Path):
    placeholder_png = make_placeholder_png(668, 340)
    for name, etch_id, xml_text, texts, has_image in SPECS:
        validate_unique_ids(name, xml_text)
        manifest_text = make_manifest(name, etch_id)
        if name in ("NbtF11Dpf", "NbtF11Xdrive"):
            manifest_text = manifest_text.replace("<autoStart>yes", "<autoStart>no")
        ET.fromstring(manifest_text)

        pdir = out_root / name
        pdir.mkdir(parents=True, exist_ok=True)
        (pdir / f"{name}.xml").write_text(xml_text, encoding="utf-8")
        (pdir / f"{name}.manifest").write_text(manifest_text, encoding="utf-8")

        with zipfile.ZipFile(pdir / f"{name}_ALL_Texts.zip", "w", zipfile.ZIP_DEFLATED) as zf:
            for lang in LANGUAGES:
                body = f"100000={lang}\n" + "".join(f"{k}={v}\n" for k, v in sorted(texts.items()))
                zf.writestr(f"{lang}.txt", body.encode("utf-8"))

        with zipfile.ZipFile(pdir / f"{name}_ALL_Images.zip", "w", zipfile.ZIP_DEFLATED) as zf:
            if has_image:
                zf.writestr("1.png", placeholder_png)

        print(f"Generated resources for {name} in {pdir}")


if __name__ == "__main__":
    out_dir = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path("build/f11_plugins")
    build_resources(out_dir)
