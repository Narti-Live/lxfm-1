#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Builds a TAKT web page: the source HTML with the simulator's WebAssembly (__WASM__) and the panel's typeface
(__FONTS__, tools/make_takt_fonts.py) put inline, so the page needs nothing from the network.
  make_takt_page.py <src.html> <out.html> [<sim.wasm>]"""
import base64, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from make_takt_fonts import fonts_css
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
src, out = sys.argv[1], sys.argv[2]
html = open(src).read().replace('/*__FONTS__*/', fonts_css(R))
if len(sys.argv) > 3:
    html = html.replace('__WASM__', base64.b64encode(open(sys.argv[3], 'rb').read()).decode())
open(out, 'w').write(html)
print(out, len(html), 'bytes')
