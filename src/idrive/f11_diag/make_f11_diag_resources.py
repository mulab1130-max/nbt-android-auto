#!/usr/bin/env python3
"""
Generate BMW NBT iDrive PluginApp resources (XML, .manifest, *_ALL_Texts.zip, *_ALL_Images.zip)
for the 3 direct entries under iDrive VehicleInformation (차량 정보):
  1. NbtF11Dpf   -> "DPF 진단 및 재생"
  2. NbtF11Dtc   -> "고장코드 확인"
  3. NbtF11Drive -> "구동계정보"
"""

from pathlib import Path
import sys
import xml.etree.ElementTree as ET
import zipfile

LANGUAGES = ["ko", "ko-KR", "en-US", "en-UK", "de", "ja", "zh-CN"]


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
  <pluginApp applicationType="VehicleInformation" applicationWeight="201" text="DPF 진단 및 재생">
    <entryButton id="1" action="2" model="3"/>
    <actions>
      <hmiAction id="2" target="10"/>
      <hmiAction id="201" target="20"/>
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
      <raDataModel id="301"/>
      <raDataModel id="302"/>
      <raDataModel id="303"/>
      <raDataModel id="304"/>
      <raDataModel id="305"/>
      <raDataModel id="306"/>
      <raDataModel id="307"/>
    </models>
    <hmiStates>
      <hmiState id="10" textModel="11" text="DPF 진단 및 재생">
        <components>
          <label id="401" model="301" text="연결 대기 중..."><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="402" model="302" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="403" model="303" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="404" model="304" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="405" model="305" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="406" model="306" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="407" model="307" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <button id="410" action="201" model="21" text="DPF 강제 재생 요청"/>
        </components>
      </hmiState>
      <hmiState id="20" parentId="10" textModel="21" text="DPF 강제 재생 요청">
        <components>
          <label id="420" model="22" text="DPF 강제 재생을 요청할까요? (냉각수 75C 이상)"><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <button id="421" action="215" model="23" text="예 (강제 재생 요청)"/>
          <button id="422" action="216" model="24" text="취소"/>
        </components>
      </hmiState>
    </hmiStates>
  </pluginApp>
</pluginApps>
"""


def make_dtc_xml() -> str:
    return """<?xml version="1.0" encoding="UTF-8"?>
<pluginApps>
  <pluginApp applicationType="VehicleInformation" applicationWeight="202" text="고장코드 확인">
    <entryButton id="1" action="2" model="3"/>
    <actions>
      <hmiAction id="2" target="10"/>
      <raAction id="201"/>
      <hmiAction id="202" target="20"/>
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
      <raDataModel id="301"/>
      <raDataModel id="302"/>
      <raDataModel id="303"/>
      <raDataModel id="304"/>
      <raDataModel id="305"/>
      <raDataModel id="306"/>
      <raDataModel id="307"/>
      <raDataModel id="308"/>
    </models>
    <hmiStates>
      <hmiState id="10" textModel="11" text="고장코드 확인">
        <components>
          <button id="410" action="201" model="21" text="9개 ECU 고장코드 스캔"/>
          <button id="411" action="202" model="22" text="고장코드 일괄 삭제 (시동 OFF)"/>
          <label id="401" model="301" text="스캔 버튼을 눌러주세요."><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="402" model="302" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="403" model="303" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="404" model="304" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="405" model="305" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="406" model="306" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="407" model="307" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="408" model="308" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
        </components>
      </hmiState>
      <hmiState id="20" parentId="10" textModel="22" text="고장코드 일괄 삭제">
        <components>
          <label id="420" model="23" text="시동 OFF(이그니션 ON) 상태에서만 삭제됩니다. 진행할까요?"><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <button id="421" action="215" model="24" text="예 (일괄 삭제)"/>
          <button id="422" action="216" model="25" text="취소"/>
        </components>
      </hmiState>
    </hmiStates>
  </pluginApp>
</pluginApps>
"""


def make_drive_xml() -> str:
    return """<?xml version="1.0" encoding="UTF-8"?>
<pluginApps>
  <pluginApp applicationType="VehicleInformation" applicationWeight="203" text="구동계정보">
    <entryButton id="1" action="2" model="3"/>
    <actions>
      <hmiAction id="2" target="10"/>
    </actions>
    <models>
      <textIdModel id="3" textId="1" preinst="false"/>
      <textIdModel id="11" textId="1" preinst="false"/>
      <raDataModel id="301"/>
      <raDataModel id="302"/>
      <raDataModel id="303"/>
      <raDataModel id="304"/>
      <raDataModel id="305"/>
      <raDataModel id="306"/>
    </models>
    <hmiStates>
      <hmiState id="10" textModel="11" text="구동계정보">
        <components>
          <label id="401" model="301" text="실시간 구동계 데이터 연결 중..."><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="402" model="302" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="403" model="303" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="404" model="304" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="405" model="305" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="406" model="306" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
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
            3: "DPF 강제 재생을 요청할까요? (냉각수 75C 이상)",
            4: "예 (강제 재생 요청)",
            5: "취소",
        },
    ),
    (
        "NbtF11Dtc",
        222,
        make_dtc_xml(),
        {
            1: "고장코드 확인",
            2: "9개 ECU 고장코드 스캔",
            3: "고장코드 일괄 삭제 (시동 OFF)",
            4: "시동 OFF(이그니션 ON) 상태에서만 삭제됩니다. 진행할까요?",
            5: "예 (일괄 삭제)",
            6: "취소",
        },
    ),
    (
        "NbtF11Drive",
        223,
        make_drive_xml(),
        {
            1: "구동계정보",
        },
    ),
]


def build_resources(out_root: Path):
    for name, etch_id, xml_text, texts in SPECS:
        ET.fromstring(xml_text)
        manifest_text = make_manifest(name, etch_id)
        ET.fromstring(manifest_text)

        pdir = out_root / name
        pdir.mkdir(parents=True, exist_ok=True)
        (pdir / f"{name}.xml").write_text(xml_text, encoding="utf-8")
        (pdir / f"{name}.manifest").write_text(manifest_text, encoding="utf-8")

        with zipfile.ZipFile(pdir / f"{name}_ALL_Texts.zip", "w", zipfile.ZIP_DEFLATED) as zf:
            for lang in LANGUAGES:
                body = f"100000={lang}\n" + "".join(f"{k}={v}\n" for k, v in sorted(texts.items()))
                zf.writestr(f"{lang}.txt", body.encode("utf-8"))

        with zipfile.ZipFile(pdir / f"{name}_ALL_Images.zip", "w"):
            pass

        print(f"Generated resources for {name} in {pdir}")


if __name__ == "__main__":
    out_dir = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path("build/f11_plugins")
    build_resources(out_dir)
