# Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
# SPDX-License-Identifier: GPL-3.0-only
"""Draws the example pictures for the manual and writes them to main/manualpics.h, as PNG in base64.

Run it after changing how a page looks, or the version. It needs g++, Pillow, and ESP-IDF for cJSON ($IDF_PATH)."""
import base64
import glob
import io
import os
import subprocess
import tempfile

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
CORE = os.path.join(HERE, '..', 'main', 'core')
CJSON = os.path.join(os.environ['IDF_PATH'], 'components', 'json', 'cJSON')
MORE_COLORS = (2, 4, 14)  # pictures that need 32 colors instead of 16

with tempfile.TemporaryDirectory() as work:
    subprocess.run(['g++', '-std=gnu++20', '-O2', '-w', '-I' + CORE, '-I' + CJSON, '-o', 'shots',
                    os.path.join(HERE, 'manual_shots.cpp'), *map(os.path.abspath, glob.glob(CORE + '/*.cpp')),
                    '-x', 'c', CJSON + '/cJSON.c', '-lm'], cwd=work, check=True)
    subprocess.run(['./shots'], cwd=work, check=True)
    names = sorted(glob.glob(work + '/p*.ppm'))
    lines = []
    for i, name in enumerate(names):
        picture = Image.open(name).convert('RGB').quantize(32 if i in MORE_COLORS else 16, method=0, dither=0)
        png = io.BytesIO()
        picture.save(png, 'PNG', optimize=True)
        lines.append('"%s",\n' % base64.b64encode(png.getvalue()).decode())

with open(os.path.join(HERE, '..', 'main', 'manualpics.h'), 'w') as f:
    f.write('// made by genmanual.py: example pictures for the manual, as PNG in base64\n'
            'static const char *const MANUAL_PIC[] = {\n' + ''.join(lines) + '};\n')
print(len(lines), 'pictures,', sum(map(len, lines)), 'bytes')
