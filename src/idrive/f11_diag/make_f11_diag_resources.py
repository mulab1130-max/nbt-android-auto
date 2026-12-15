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
  <pluginApp applicationType="VehicleInformation" applicationWeight="201" text="F11 DPF Diag &amp; Regen">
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
      <hmiState id="10" textModel="11" text="F11 DPF Diag &amp; Regen">
        <components>
          <label id="401" model="301" text="Connecting to nbt_diagd..."><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="402" model="302" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="403" model="303" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="404" model="304" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="405" model="305" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="406" model="306" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="407" model="307" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <button id="410" action="201" model="21" text="Request Forced DPF Regen"/>
        </components>
      </hmiState>
      <hmiState id="20" parentId="10" textModel="21" text="Request Forced DPF Regen">
        <components>
          <label id="420" model="22" text="Request DPF regeneration on DDE? (Coolant >= 75 C)"><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <button id="421" action="215" model="23" text="Yes - Request Regen"/>
          <button id="422" action="216" model="24" text="Cancel"/>
        </components>
      </hmiState>
    </hmiStates>
  </pluginApp>
</pluginApps>
"""


def make_dtc_xml() -> str:
    return """<?xml version="1.0" encoding="UTF-8"?>
<pluginApps>
  <pluginApp applicationType="VehicleInformation" applicationWeight="202" text="F11 Fault Codes (DTC)">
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
      <hmiState id="10" textModel="11" text="F11 Fault Codes (DTC)">
        <components>
          <button id="410" action="201" model="21" text="Scan 9 F11 ECUs"/>
          <button id="411" action="202" model="22" text="Clear All DTCs (Engine OFF)"/>
          <label id="401" model="301" text="Press Scan to read live fault codes."><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="402" model="302" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="403" model="303" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="404" model="304" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="405" model="305" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="406" model="306" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="407" model="307" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <label id="408" model="308" text=""><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
        </components>
      </hmiState>
      <hmiState id="20" parentId="10" textModel="22" text="Clear All DTCs (Engine OFF)">
        <components>
          <label id="420" model="23" text="Engine must be OFF (Ignition ON). Clear all DTCs?"><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <button id="421" action="215" model="24" text="Yes - Clear All DTCs"/>
          <button id="422" action="216" model="25" text="Cancel"/>
        </components>
      </hmiState>
    </hmiStates>
  </pluginApp>
</pluginApps>
"""


def make_drive_xml() -> str:
    return """<?xml version="1.0" encoding="UTF-8"?>
<pluginApps>
  <pluginApp applicationType="VehicleInformation" applicationWeight="203" text="F11 Vehicle Display">
    <entryButton id="1" action="2" model="3"/>
    <actions>
      <hmiAction id="2" target="10"/>
    </actions>
    <models>
      <textIdModel id="3" textId="1" preinst="false"/>
      <textIdModel id="11" textId="1" preinst="false"/>
      <imageIdModel id="301" imageId="1"/>
    </models>
    <hmiStates>
      <hmiState id="10" textModel="11" text="F11 Vehicle Display">
        <components>
          <image id="401" model="301">
            <properties>
              <property id="3" value="true"/>
              <property id="9" value="560"/>
              <property id="10" value="300"/>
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
            1: "F11 DPF Diag & Regen",
            2: "Request Forced DPF Regen",
            3: "Request DPF regeneration on DDE? (Coolant >= 75 C)",
            4: "Yes - Request Regen",
            5: "Cancel",
        },
        False,
    ),
    (
        "NbtF11Dtc",
        222,
        make_dtc_xml(),
        {
            1: "F11 Fault Codes (DTC)",
            2: "Scan 9 F11 ECUs",
            3: "Clear All DTCs (Engine OFF)",
            4: "Engine must be OFF (Ignition ON). Clear all DTCs?",
            5: "Yes - Clear All DTCs",
            6: "Cancel",
        },
        False,
    ),
    (
        "NbtF11Drive",
        223,
        make_drive_xml(),
        {
            1: "F11 Vehicle Display",
        },
        True,
    ),
]


def build_resources(out_root: Path):
    placeholder_png = make_placeholder_png(560, 300)
    for name, etch_id, xml_text, texts, has_image in SPECS:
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
                zf.writestr(f"{lang}.txt", body.encode("ascii", errors="replace"))

        with zipfile.ZipFile(pdir / f"{name}_ALL_Images.zip", "w", zipfile.ZIP_DEFLATED) as zf:
            if has_image:
                zf.writestr("1.png", placeholder_png)

        print(f"Generated resources for {name} in {pdir}")


if __name__ == "__main__":
    out_dir = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path("build/f11_plugins")
    build_resources(out_dir)
