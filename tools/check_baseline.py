#!/usr/bin/env python3
"""Read-only structural checks; does not configure or compile ESP-IDF."""
import hashlib
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

def require(condition, message):
    if not condition:
        raise SystemExit(message)

provenance = json.loads((ROOT / 'docs/source-provenance.json').read_text())
checked = 0
for component in provenance['components']:
    directory = ROOT / 'components' / component['name'].replace('/', '__')
    require((directory / 'CMakeLists.txt').is_file(), f'Missing component: {directory}')
    checksums = json.loads((directory / 'CHECKSUMS.json').read_text())
    for item in checksums['files']:
        path = directory / item['path']
        require(path.is_file(), f'Missing vendor file: {path}')
        require(hashlib.sha256(path.read_bytes()).hexdigest() == item['hash'], f'Vendor changed: {path}')
        checked += 1

main = ROOT / 'main'
cmake = (main / 'CMakeLists.txt').read_text()
listed = set(re.findall(r'"([^"\n]+\.cpp)"', cmake))
actual = {str(p.relative_to(main)) for p in main.rglob('*.cpp')}
require(listed == actual, f'CMake source mismatch: {listed ^ actual}')
headers = {p.name for p in (ROOT / 'components').rglob('*.h')}
for path in main.rglob('*'):
    if path.suffix not in {'.cpp', '.hpp'}:
        continue
    text = path.read_text()
    require(not re.search(r'brookesia|desk_buddy|SoundEffect|ShakeDetector|services/', text), f'Business residue: {path}')
    for include in re.findall(r'#include "([^"\n]+)"', text):
        if include.endswith('.hpp'):
            require((path.parent / include).is_file() or (main / include).is_file(), f'Missing include: {include}')
        elif not include.startswith(('driver/', 'freertos/')) and not include.startswith('esp_'):
            require(Path(include).name in headers, f'Missing vendor header: {include}')
    require(not any(line.rstrip() != line for line in text.splitlines()), f'Trailing whitespace: {path}')

require(not any('brookesia' in p.name or 'desk_buddy_core' in p.name for p in (ROOT / 'components').iterdir()), 'Excluded component copied')
require(not (ROOT / 'build').exists(), 'Unexpected build output')
require(not (ROOT / 'sdkconfig').exists(), 'Unexpected generated sdkconfig')
print(f'PASS: {len(provenance["components"])} components, {checked} vendor checksums, {len(actual)} project sources; paths and business boundary checked.')
print('No dependency resolution, compilation or hardware validation performed.')
