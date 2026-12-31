"""После pio run сверить D1 mini с разметкой EEPROM UkWood 1.4."""
import os
import re
import subprocess
from pathlib import Path

root = Path(__file__).resolve().parents[1]
src = root / 'firmware/GyverTwink_v1.2'
main = (src / 'GyverTwink_v1.2.ino').read_text()
build = Path(os.environ.get('PLATFORMIO_BUILD_DIR', root / '.pio/build'))
elf = build / 'd1_mini/firmware.elf'
symbols = subprocess.check_output(['nm', '-S', '-C', elf], text=True)
sizes = {name: int(size, 16) for size, name in
         re.findall(r'^\w+ (\w+) [BbDd] (\w+)$', symbols, re.M)}
assert sizes['xy'] == 2000 and '#define XY_BASE 500' in (src / 'types.h').read_text()
sizes['xyLo'] = sizes['xyHi'] = 1000
# Начала блоков с учётом ключа предыдущего блока.
layout = [
    ('wifi', 'portalCfg', 0), ('cfg', 'cfg', 66), ('eff', 'effs', 77),
    ('mm', 'mm', 144), ('xy', 'xyLo', 151), ('pwr', 'pwr', 1152),
    ('fx', 'effsX', 1155), ('sched', 'sched', 1174), ('guard', 'guard', 1189),
    ('fire2', 'fire2', 1224), ('xyHi', 'xyHi', 1249), ('color', 'colorOrder', 2250),
    ('window', 'windowFx', 2252), ('styles', 'styles', 2280), ('evening', 'evening', 3383), ('custom', 'customFx', 3704), ('light', 'lighting', 3769)
]
addr, start = 0, '0'
for block, symbol, expected in layout:
    assert addr == expected, (block, addr, expected)
    key = {'mm': '(uint8_t)XY_BASE', 'xy': '(uint8_t)XY_BASE',
           'xyHi': '(uint8_t)(LED_MAX - XY_BASE)', 'window': "'W'", 'styles': "'P'", 'evening': "'E'", 'custom': "'C'", 'light': "'L'"}.get(block, "'a'")
    assert f'EE{block}.begin({start}, {key})' in main, block
    start = f'EE{block}.nextAddr()'
    addr += sizes[symbol] + 1
assert addr == 3782
assert addr <= int(re.search(r'#define EEPROM_SIZE (\d+)', main)[1]) <= 4096
assert 'strip->setDither(0);' in (src / 'startup.ino').read_text()
print('EEPROM 1.4 сохранена, окно 2252–2279, стили 2280–3382, вечерние 3383–3703, пользовательские 3704–3768, свет 3769–3781. Дизеринг отключён в startup.ino.')
