"""Check the generated R5.2 plugin against the native button layout."""
import os
from pathlib import Path
import xml.etree.ElementTree as ET
import zipfile

root = Path(os.environ['F11_BUILD_ROOT'])
folder = root / 'f11_plugins' / 'NbtF11Xdrive'
xml = ET.parse(folder / 'NbtF11Xdrive.xml')
models = {e.get('id'): e.get('textId') for e in xml.findall('.//textIdModel')}
actions = {e.get('id') for e in xml.findall('.//raAction')}
buttons = xml.findall('.//hmiState[@id="10"]/components/button')
assert len(buttons) == 2 and actions == {'241', '242'}
assert xml.find('.//image[@model="301"]') is not None
with zipfile.ZipFile(folder / 'NbtF11Xdrive_ALL_Texts.zip') as z:
    assert z.namelist()
    for i, button in enumerate(buttons):
        assert button.get('action') == str(241 + i)
        props = {e.get('id'): int(e.get('value')) for e in button.findall('properties/property')
                 if e.get('id') in ('9', '10', '20', '21')}
        assert props == {'9': 163, '10': 52, '20': 8 + 171*i, '21': 282}
        label = ('ON', 'OFF')[i]
        key = models[button.get('model')]
        for language in z.namelist():
            assert f'{key}={label}' in z.read(language).decode('utf8').splitlines()
blob = (root / 'most2' / 'libNbtF11Xdrive.so').read_bytes()
for marker in (b'XDRIVE LOCKED', b'ON LOCKED', b'OFF LOCKED', b'f11-most-live'):
    assert marker in blob, marker
print('PASS xDrive native controls and lock labels')
