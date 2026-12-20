#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Build the one-file TAKT web installer: web/takt/install.src.html + web/fm1pkg.js + web/fm1ota.js + the .fwsc."""
import base64, re, sys, os
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ver, fw, out = sys.argv[1], sys.argv[2], sys.argv[3]
src = open(os.path.join(R, 'web/takt/install.src.html'), encoding='utf-8').read()
mod = lambda p: re.sub(r'^export ', '', open(os.path.join(R, p), encoding='utf-8').read(), flags=re.M)
d = open(fw, 'rb').read()
prod = ''.join(chr((d[i * 0x30 + 0x2F] - i - 1) & 0xFF) for i in range(20) if d[i * 0x30 + 0x2F] != 0x7D)
for k, v in [('__FM1PKG__', mod('web/fm1pkg.js')), ('__FM1OTA__', mod('web/fm1ota.js')), ('__VERSION__', ver),
             ('__PRODUCT__', prod), ('__SIZE__', str(len(d) // 1024)), ('__FWSC_B64__', base64.b64encode(d).decode())]:
    src = src.replace(k, v)
try:                                                # the panel's typeface, inline (tools/make_takt_page.py)
    sys.path.insert(0, os.path.join(R, 'tools'))
    from make_takt_fonts import fonts_css
    src = src.replace('/*__FONTS__*/', fonts_css(R))
except ImportError:
    pass
open(out, 'w', encoding='utf-8').write(src)
print(out, len(src), 'bytes,', prod)
