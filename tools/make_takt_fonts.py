#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The TAKT pages' typeface: Barlow Semi Condensed 500 / 600 (SIL OFL 1.1, assets/fonts), cut to printable ASCII and a
few signs, as inline WOFF2 @font-face rules."""
import base64, io, os
from fontTools import subset
from fontTools.ttLib import TTFont

def font_face(path, weight):
    f = TTFont(path)
    opt = subset.Options()
    opt.flavor = 'woff2'
    opt.layout_features = ['kern', 'liga']
    s = subset.Subsetter(opt)
    s.populate(unicodes=list(range(0x20, 0x7F)) + [0xB7, 0x2013, 0x2014, 0x2192, 0x2212, 0x2026, 0xD7])
    s.subset(f)
    b = io.BytesIO()
    f.flavor = 'woff2'
    f.save(b)
    data = base64.b64encode(b.getvalue()).decode()
    return (f'@font-face{{font-family:"Barlow Semi Condensed";font-weight:{weight};font-style:normal;font-display:block;'
            f'src:url(data:font/woff2;base64,{data}) format("woff2")}}')

def fonts_css(root='.'):
    return '\n'.join([font_face(os.path.join(root, 'assets/fonts/BarlowSemiCondensed-Medium.ttf'), 500),
                      font_face(os.path.join(root, 'assets/fonts/BarlowSemiCondensed-SemiBold.ttf'), 600)])
