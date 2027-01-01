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


def make_toolbar_icon_png(kind: int, size: int = 48) -> bytes:
    """Pure-Python 48x48 RGBA BMW OEM-style white silhouette icon with subtle drop shadow."""
    import math

    def chunk(tag: bytes, data: bytes) -> bytes:
        return struct.pack("!I", len(data)) + tag + data + struct.pack("!I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    ss = 2
    sw = size * ss
    mask = [[0.0] * sw for _ in range(sw)]

    def dot(px: float, py: float, r: float) -> None:
        r2 = r * r
        x0 = max(0, int(px - r - 1))
        x1 = min(sw - 1, int(px + r + 1))
        y0 = max(0, int(py - r - 1))
        y1 = min(sw - 1, int(py + r + 1))
        for y in range(y0, y1 + 1):
            dy = y - py
            for x in range(x0, x1 + 1):
                dx = x - px
                if dx * dx + dy * dy <= r2:
                    mask[y][x] = 1.0

    def line(x0: float, y0: float, x1: float, y1: float, w: float) -> None:
        steps = max(1, int(math.hypot(x1 - x0, y1 - y0) * 2))
        for i in range(steps + 1):
            t = i / steps
            dot(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, w * 0.5)

    def rect(x: float, y: float, w: float, h: float, fill: bool = False, stroke: float = 4.0) -> None:
        if fill:
            for yy in range(max(0, int(y)), min(sw, int(y + h) + 1)):
                for xx in range(max(0, int(x)), min(sw, int(x + w) + 1)):
                    mask[yy][xx] = 1.0
        else:
            line(x, y, x + w, y, stroke)
            line(x, y + h, x + w, y + h, stroke)
            line(x, y, x, y + h, stroke)
            line(x + w, y, x + w, y + h, stroke)

    def ring(cx: float, cy: float, r: float, stroke: float, a0_deg: float = 0.0, a1_deg: float = 360.0) -> None:
        steps = max(36, int((a1_deg - a0_deg) * 1.5))
        for i in range(steps + 1):
            ang = math.radians(a0_deg + (a1_deg - a0_deg) * (i / steps))
            dot(cx + math.cos(ang) * r, cy + math.sin(ang) * r, stroke * 0.5)

    s = float(sw)
    if kind == 0:  # Drivetrain: tachometer dial + needle
        ring(s * 0.5, s * 0.54, s * 0.34, 6.0, 140, 400)
        line(s * 0.5, s * 0.54, s * 0.70, s * 0.33, 5.5)
        dot(s * 0.5, s * 0.54, 6.0)
        line(s * 0.28, s * 0.78, s * 0.72, s * 0.78, 5.0)
    elif kind == 1:  # xDrive: 4 wheels + axles + VTG center box
        rect(s * 0.16, s * 0.14, s * 0.14, s * 0.24, fill=True)
        rect(s * 0.70, s * 0.14, s * 0.14, s * 0.24, fill=True)
        rect(s * 0.16, s * 0.62, s * 0.14, s * 0.24, fill=True)
        rect(s * 0.70, s * 0.62, s * 0.14, s * 0.24, fill=True)
        line(s * 0.26, s * 0.26, s * 0.74, s * 0.26, 6.0)
        line(s * 0.26, s * 0.74, s * 0.74, s * 0.74, 6.0)
        line(s * 0.50, s * 0.26, s * 0.50, s * 0.74, 6.5)
        rect(s * 0.40, s * 0.40, s * 0.20, s * 0.20, fill=True)
    elif kind == 2:  # DPF: exhaust canister + particulate dots
        rect(s * 0.24, s * 0.30, s * 0.52, s * 0.40, fill=False, stroke=6.0)
        line(s * 0.08, s * 0.50, s * 0.24, s * 0.50, 6.0)
        line(s * 0.76, s * 0.50, s * 0.92, s * 0.50, 6.0)
        for dx, dy in ((0.37, 0.43), (0.50, 0.43), (0.63, 0.43), (0.43, 0.57), (0.57, 0.57)):
            dot(s * dx, s * dy, 4.2)
    elif kind == 3:  # Injector / Turbo: turbo snail housing + intake pipe
        ring(s * 0.46, s * 0.54, s * 0.26, 6.5, 0, 360)
        dot(s * 0.46, s * 0.54, 7.5)
        line(s * 0.46, s * 0.28, s * 0.88, s * 0.28, 6.5)
        line(s * 0.70, s * 0.54, s * 0.88, s * 0.54, 5.0)
    elif kind == 4:  # 8HP Transmission: gear wheel / cog
        ring(s * 0.50, s * 0.50, s * 0.24, 6.5, 0, 360)
        dot(s * 0.50, s * 0.50, 5.5)
        for i in range(8):
            ang = math.radians(i * 45)
            line(s * 0.50 + math.cos(ang) * s * 0.25, s * 0.50 + math.sin(ang) * s * 0.25,
                 s * 0.50 + math.cos(ang) * s * 0.38, s * 0.50 + math.sin(ang) * s * 0.38, 7.5)
    elif kind == 5:  # Battery IBS: battery + terminals + +/-
        rect(s * 0.14, s * 0.32, s * 0.72, s * 0.48, fill=False, stroke=6.0)
        rect(s * 0.24, s * 0.20, s * 0.14, s * 0.12, fill=True)
        rect(s * 0.62, s * 0.20, s * 0.14, s * 0.12, fill=True)
        line(s * 0.26, s * 0.56, s * 0.40, s * 0.56, 5.0)
        line(s * 0.33, s * 0.49, s * 0.33, s * 0.63, 5.0)
        line(s * 0.60, s * 0.56, s * 0.74, s * 0.56, 5.0)
    else:  # Fault Codes: warning triangle + exclamation
        line(s * 0.50, s * 0.16, s * 0.14, s * 0.82, 6.5)
        line(s * 0.50, s * 0.16, s * 0.86, s * 0.82, 6.5)
        line(s * 0.14, s * 0.82, s * 0.86, s * 0.82, 6.5)
        line(s * 0.50, s * 0.38, s * 0.50, s * 0.61, 6.5)
        dot(s * 0.50, s * 0.71, 4.2)

    alpha = [[0.0] * size for _ in range(size)]
    for y in range(size):
        for x in range(size):
            v = (mask[y * 2][x * 2] + mask[y * 2][x * 2 + 1] +
                 mask[y * 2 + 1][x * 2] + mask[y * 2 + 1][x * 2 + 1]) * 0.25
            alpha[y][x] = v

    rows = bytearray()
    for y in range(size):
        rows.append(0)
        for x in range(size):
            fg = alpha[y][x]
            sh = alpha[y - 2][x - 2] * 0.6 if (y >= 2 and x >= 2) else 0.0
            oa = fg + sh * (1.0 - fg)
            if oa <= 0.001:
                rows.extend((0, 0, 0, 0))
            else:
                rgb = int(min(255, max(0, (240.0 * fg) / oa)))
                rows.extend((rgb, rgb, rgb, int(min(255, max(0, oa * 255.0)))))
    ihdr = struct.pack("!IIBBBBB", size, size, 8, 6, 0, 0, 0)
    idat = zlib.compress(bytes(rows), 6)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", idat) + chunk(b"IEND", b"")


def favourite_entry(xml: str, target: int) -> str:
    # HmiMain3D accepts dynamically triggered combinedAction, not a bare hmiAction.
    action = (
        f'      <combinedAction id="791">\n'
        f'        <actions>\n'
        f'          <raAction id="792"/>\n'
        f'          <hmiAction id="793" target="{target}"/>\n'
        f'        </actions>\n'
        f'      </combinedAction>\n'
    )
    marker = "    </actions>"
    idx = xml.rfind(marker)
    if idx < 0:
        raise ValueError("favourite_entry: closing </actions> not found")
    xml = xml[:idx] + action + xml[idx:]
    if "    </events>" in xml:
        return xml.replace("    </events>", '      <actionEvent id="790" action="791"/>\n    </events>', 1)
    events = (
        "    </models>\n"
        "    <events>\n"
        '      <actionEvent id="790" action="791"/>\n'
        "    </events>"
    )
    return xml.replace("    </models>", events, 1)


def make_dtc_xml() -> str:
    return """<?xml version="1.0" encoding="UTF-8"?>
<pluginApps>
  <pluginApp applicationType="VehicleInformation" applicationWeight="499" text="Trip Summary QR">
    <entryButton id="1" action="2" model="26"/>
    <actions>
      <hmiAction id="2" target="30"/>
      <raAction id="208"/>
      <hmiAction id="209" target="31"/>
      <combinedAction id="210">
        <actions>
          <raAction id="211"/>
          <hmiAction id="212" target="30"/>
        </actions>
      </combinedAction>
      <hmiAction id="213" target="30"/>
    </actions>
    <models>
      <textIdModel id="26" textId="7" preinst="false"/>
      <textIdModel id="27" textId="8" preinst="false"/>
      <textIdModel id="32" textId="9" preinst="false"/>
      <textIdModel id="33" textId="10" preinst="false"/>
      <textIdModel id="34" textId="11" preinst="false"/>
      <textIdModel id="35" textId="12" preinst="false"/>
      <raImageModel id="315"/>
    </models>
    <hmiStates>
      <hmiState id="30" textModel="26" text="Trip Summary QR">
        <components>
          <button id="441" action="208" model="27" text="Pause / Next Page"/>
          <image id="440" model="315">
            <properties>
              <property id="3" value="true"/>
              <property id="9" value="668"/>
              <property id="10" value="280"/>
              <property id="20" value="0"/>
              <property id="21" value="60"/>
            </properties>
          </image>
        </components>
        <optionComponents>
          <button id="450" action="209" model="32" text="Clear Completed Trips"/>
        </optionComponents>
      </hmiState>
      <hmiState id="31" parentId="30" textModel="32" text="Clear Completed Trips">
        <components>
          <label id="451" model="33" text="Clear completed pending trips? Active trip is kept."><properties><property id="1" value="false"/><property id="2" value="false"/></properties></label>
          <button id="452" action="210" model="34" text="Yes - Clear Completed"/>
          <button id="453" action="213" model="35" text="Cancel"/>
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
    20: "",
}

MONITOR_ASCII = {
    1: "Drive Monitor", 2: "Drivetrain", 3: "xDrive", 4: "DPF", 5: "Injector / Turbo",
    6: "Transmission 8HP", 7: "Battery IBS", 8: "Fault Codes", 9: "Request Forced DPF Regen",
    10: "Request DPF regeneration (2E 5FB4)?", 11: "Yes - Request Regen", 12: "Cancel",
    13: "Scan 9 ECUs", 14: "Clear DTCs (Engine OFF)", 15: "Engine must be OFF. Clear all DTCs?",
    16: "Yes - Clear All DTCs", 17: "Refresh", 18: "Stats", 19: "DPF Monitor",
    20: "",
}


def make_drive_xml() -> str:
    # OEM-style BMW ID4 toolbarHmiState: compact left icon rail (7 items) + live 668x300 preview on right;
    # right-jog or click opens full-screen 668x340 child state. Pure ASCII XML text attributes.
    actions = ['      <hmiAction id="2" target="10"/>']
    models = ['      <textIdModel id="3" textId="1" preinst="false"/>']
    models += [
        f'      <textIdModel id="{100 + n}" textId="{n}" preinst="false"/>'
        for n in sorted(MONITOR_ASCII)
        if n != 1
    ]
    models += [f'      <imageIdModel id="{201 + n}" imageId="{101 + n}"/>' for n in range(7)]
    models += ['      <raImageModel id="300"/>']
    models += [f'      <raDataModel id="{320 + n}"/>' for n in range(12)]
    events = []
    states = []

    def button(idx: int, action: int, text: int) -> str:
        return (
            f'          <button id="{idx}" action="{action}" model="{100 + text}"'
            f' text="{MONITOR_ASCII[text]}"/>'
        )

    def state(idx: int, title_model: int, title_text: str, comp_lines: list[str], parent: int | None = 10) -> None:
        link = f' parentId="{parent}"' if parent is not None else ""
        comps = "\n".join(comp_lines)
        states.append(
            f'      <hmiState id="{idx}"{link} textModel="{title_model}" text="{title_text}">\n'
            f'        <components>\n{comps}\n        </components>\n'
            f'      </hmiState>'
        )

    tb_lines = [
        f'          <button id="{500 + n}" action="{230 + n}" selectAction="{290 + n}"'
        f' tooltipModel="{102 + n}" imageModel="{201 + n}"/>'
        for n in range(7)
    ]
    hub_comps = [
        '          <image id="400" model="300">',
        '            <properties>',
        '              <property id="3" value="true"/>',
        '              <property id="9" value="668"/>',
        '              <property id="10" value="340"/>',
        '              <property id="20" value="0"/>',
        '              <property id="21" value="0"/>',
        '            </properties>',
        '          </image>',
        '          <label id="509" model="120" text="">',
        '            <properties>',
        '              <property id="1" value="true"/>',
        '              <property id="2" value="true"/>',
        '              <property id="3" value="true"/>',
        '              <property id="9" value="1"/>',
        '              <property id="10" value="1"/>',
        '              <property id="20" value="667"/>',
        '              <property id="21" value="339"/>',
        '            </properties>',
        '          </label>',
    ]
    states.append(
        '      <toolbarHmiState id="10" textModel="3" text="Drive Monitor">\n'
        '        <toolbarComponents>\n' + "\n".join(tb_lines) + "\n        </toolbarComponents>\n"
        '        <components>\n' + "\n".join(hub_comps) + "\n        </components>\n"
        '      </toolbarHmiState>'
    )

    for tab in range(8):
        target = 18 if tab == 0 else 10 + tab
        actions.append(f'      <hmiAction id="{230 + tab}" target="{target}"/>')
        comp_lines: list[str] = []
        if tab == 2:
            comp_lines.append(button(510, 240, 9))
            comp_lines.append(button(511, 237, 18))
            comp_lines.append(button(512, 250, 17))
        if tab == 6:
            comp_lines.append(button(514, 251, 13))
            comp_lines.append(button(515, 241, 14))
            comp_lines.extend(
                f'          <label id="{600 + n}" model="{320 + n}" text="">'
                '<properties><property id="1" value="true"/><property id="2" value="true"/>'
                "</properties></label>"
                for n in range(12)
            )
        else:
            models.append(f'      <raImageModel id="{301 + tab}"/>')
            height = 240 if tab == 2 else 340
            comp_lines.extend([
                f'          <image id="{401 + tab}" model="{301 + tab}">',
                "            <properties>",
                '              <property id="3" value="true"/>',
                '              <property id="9" value="668"/>',
                f'              <property id="10" value="{height}"/>',
                '              <property id="20" value="0"/>',
                f'              <property id="21" value="{340 - height}"/>',
                "            </properties>",
                "          </image>",
            ])
        title_id = 18 if tab == 7 else tab + 2
        parent = 12 if tab == 7 else 10
        state(target, 100 + title_id, MONITOR_ASCII[title_id], comp_lines, parent)

    actions.append('      <raAction id="250"/>')
    actions.append('      <raAction id="251"/>')
    for n in range(7):
        actions.append(f'      <raAction id="{290 + n}"/>')
    for n in range(7):
        target = 18 if n == 0 else 10 + n
        actions.append(
            f'      <combinedAction id="{760 + n}">\n'
            "        <actions>\n"
            f'          <raAction id="{770 + n}"/>\n'
            f'          <hmiAction id="{750 + n}" target="{target}"/>\n'
            "        </actions>\n"
            "      </combinedAction>"
        )
        events.append(f'      <actionEvent id="{780 + n}" action="{760 + n}"/>')
    for n, parent in enumerate((12, 16)):
        actions.append(f'      <hmiAction id="{240 + n}" target="{20 + n}"/>')
        actions.append(
            f'      <combinedAction id="{260 + n}">\n'
            "        <actions>\n"
            f'          <raAction id="{270 + n}"/>\n'
            f'          <hmiAction id="{280 + n}" target="{parent}"/>\n'
            "        </actions>\n"
            "      </combinedAction>"
        )
        prompt = 15 if n else 10
        comp_lines = [
            f'          <label id="{620 + n}" model="{100 + prompt}" text="{MONITOR_ASCII[prompt]}">'
            '<properties><property id="1" value="false"/><property id="2" value="false"/>'
            "</properties></label>",
            button(630 + n, 260 + n, 16 if n else 11),
            button(640 + n, 220 + parent, 12),
        ]
        title_id = 14 if n else 9
        state(20 + n, 100 + title_id, MONITOR_ASCII[title_id], comp_lines, parent)

    actions_xml = "\n".join(actions)
    models_xml = "\n".join(models)
    events_xml = "\n".join(events)
    states_xml = "\n".join(states)
    return (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        "<pluginApps>\n"
        '  <pluginApp applicationType="VehicleInformation" applicationWeight="500" text="Drive Monitor">\n'
        '    <entryButton id="1" action="2" model="3"/>\n'
        "    <actions>\n"
        f"{actions_xml}\n"
        "    </actions>\n"
        "    <models>\n"
        f"{models_xml}\n"
        "    </models>\n"
        "    <events>\n"
        f"{events_xml}\n"
        "    </events>\n"
        "    <hmiStates>\n"
        f"{states_xml}\n"
        "    </hmiStates>\n"
        "  </pluginApp>\n"
        "</pluginApps>\n"
    )

def make_xdrive_xml() -> str:
    buttons = "".join(f"""
          <button id="{410+i}" action="{241+i}" model="{21+i}" text="{label}">
            <properties>
              <property id="3" value="true"/>
              <property id="9" value="163"/>
              <property id="10" value="52"/>
              <property id="20" value="{8+i*171}"/>
              <property id="21" value="282"/>
            </properties>
          </button>""" for i, label in enumerate(("ON", "OFF")))
    return f"""<?xml version="1.0" encoding="UTF-8"?>
<pluginApps>
  <pluginApp applicationType="VehicleInformation" applicationWeight="204" text="F11 xDrive Torque">
    <entryButton id="1" action="2" model="3"/>
    <actions>
      <hmiAction id="2" target="10"/>
      <raAction id="241"/>
      <raAction id="242"/>
    </actions>
    <models>
      <textIdModel id="21" textId="2" preinst="false"/>
      <textIdModel id="22" textId="3" preinst="false"/>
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
          </image>{buttons}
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
            9: "완료된 주행기록 비우기",
            10: "완료된 QR 대기 주행기록을 모두 비울까요? (현재 주행 유지)",
            11: "예 (완료 기록 비우기)",
            12: "취소",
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
            2: "ON",
            3: "OFF",
        },
        True,
    ),
]


def validate_unique_ids(plugin_name: str, xml_text: str):
    if not all(ord(c) < 128 for c in xml_text):
        raise ValueError(f"{plugin_name}: XML contains non-ASCII characters")
    for lineno, line in enumerate(xml_text.splitlines(), 1):
        if len(line.encode("utf-8")) > 512:
            raise ValueError(f"{plugin_name}: line {lineno} exceeds 512 bytes ({len(line)})")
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
    app = root.find("pluginApp")
    if app is None:
        raise ValueError(f"{plugin_name}: missing <pluginApp>")
    actions = app.find("actions")
    if actions is None or len(actions) == 0:
        raise ValueError(f"{plugin_name}: missing <actions>")
    first_action = actions[0]
    if first_action.tag != "hmiAction" or first_action.attrib.get("id") != "2":
        raise ValueError(
            f"{plugin_name}: first child of <actions> must be <hmiAction id=\"2\">, "
            f"got <{first_action.tag} id={first_action.attrib.get('id')!r}>"
        )
    target = first_action.attrib.get("target")
    states_el = app.find("hmiStates")
    states = list(states_el) if states_el is not None else []
    if not states:
        raise ValueError(f"{plugin_name}: missing <hmiState> entries")
    state_ids = {s.attrib.get("id") for s in states}
    roots = [s for s in states if "parentId" not in s.attrib]
    if len(roots) != 1:
        raise ValueError(
            f"{plugin_name}: expected exactly 1 root <hmiState>, got {[s.attrib.get('id') for s in roots]}"
        )
    if states[0] is not roots[0]:
        raise ValueError(
            f"{plugin_name}: root <hmiState id={roots[0].attrib.get('id')!r}> must be first"
        )
    if roots[0].attrib.get("id") != target:
        raise ValueError(
            f"{plugin_name}: root <hmiState id={roots[0].attrib.get('id')!r}> "
            f"!= hmiAction id=\"2\" target={target!r}"
        )
    for s in states:
        pid = s.attrib.get("parentId")
        if pid is not None and pid not in state_ids:
            raise ValueError(f"{plugin_name}: hmiState {s.attrib.get('id')} references missing parentId={pid!r}")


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
            if name == "NbtF11Drive":
                for kind in range(7):
                    zf.writestr(f"{101 + kind}.png", make_toolbar_icon_png(kind))

        print(f"Generated resources for {name} in {pdir}")


if __name__ == "__main__":
    out_dir = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path("build/f11_plugins")
    build_resources(out_dir)
