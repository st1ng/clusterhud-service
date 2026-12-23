#!/usr/bin/env python3
"""The colour each cluster and HUD draws for a fill / line colour index (ImageSetFillColor 0x21B, ImageSetLineColor 0x218 of the
MOST HUD terminal 82/00 and 82/02), by day and at night, read from the units' firmware. See docs/HUD_COLOURS.md for where each table
is and how it was checked.

    python3 tools/hud_colours.py            # writes docs/hud-colours.svg
    python3 tools/hud_colours.py --text     # prints the tables

None = transparent (nothing drawn; clusterhud reports it as CHS_COLOUR_TRANSPARENT, real black '000000' stays 0). UNKNOWN = the index
exists but its colour was never measured (CHS_COLOUR_UNKNOWN); no table uses it yet. Indices 12 and up draw as index 10 (transparent), on the MINI digital cluster as white.
"""
import os
import sys

N = None
UNKNOWN = 'unknown'
# BMW 6WB (KOMBI-FPK_BO03, MIPS graphics unit, software 006_041_000): cluster display (82/00), table 0x803B7C50, palette 0x8033EA90.
# The table is chosen by navigation coding (block 3000 byte 0x20, "NaviColorTable": 1 -> table 1, 2 -> table 2, 0 / 3 -> table 0).
BMW_6WB = {
    0: {'day': [N, N, 'FC4400', '481400', 'FCFCFC', 'FC4400', 'FC4400', 'FCFCFC', '481400', '000000', N, 'FC4400'],
        'night': [N, N, 'C43800', '481400', 'FC4400', 'FC4400', 'C43800', 'FC4400', '481400', '000000', N, 'C43800']},
    1: {'day': [N, N, 'BCBCBC', '2C2C2C', 'FCFCFC', 'BCBCBC', '2C2C2C', 'FCFCFC', '2C2C2C', '000000', N, 'FC4400'],
        'night': [N, N, 'C43800', '481400', 'FC4400', 'C43800', '481400', 'FC4400', '481400', '000000', N, 'C43800']},
    2: {'day': [N, N, 'BCBCBC', '2C2C2C', 'FCFCFC', 'C43800', 'FCFCFC', '000000', 'FC4400', '000000', N, 'FC4400'],
        'night': [N, N, 'FC4400', '481400', 'FC4400', 'C43800', 'FCFCFC', '000000', 'FC4400', '000000', N, 'C43800']},
}
# BMW 6WB head-up display (82/02, the plugin's hud_car 6wb_hud copy): its own table 0x803B8B38, same coding byte, 32-colour palette.
BMW_6WB_HUD = {
    0: {'day': [N, N, 'FC5C00', '481400', 'FCFCFC', 'FC5C00', 'FC5C00', 'FCFCFC', '481400', '000000', N, 'FC5C00'],
        'night': [N, N, 'C43800', '481400', 'FC5C00', 'FC4400', 'C43800', 'FC5C00', '481400', '000000', N, 'FC5C00']},
    1: {'day': [N, N, 'FC5C00', '481400', 'FCFCFC', 'FC5C00', 'FC5C00', 'FCFCFC', '481400', '000000', N, 'FC5C00'],
        'night': [N, N, 'FC5C00', '481400', 'FC5C00', 'FC5C00', 'FCFCFC', 'FCFCFC', '481400', '000000', N, 'FC5C00']},
    2: {'day': [N, N, '9CA4AC', '505860', 'FCFCFC', 'D43C00', 'FCFCFC', '000000', 'FC5C00', '000000', N, 'FC5C00'],
        'night': [N, N, 'FC5C00', '781C00', 'FC5C00', 'D43C00', 'FCFCFC', '000000', 'FC5C00', '000000', N, 'FC5C00']},
}
# BMW F48 Continental 6WA (KOMBI-CT_M_01), SWFL 0000110C_002_109_197, HUD via 82/00.
# Static firmware read: index table 0x42376538, packed colour table 0x42371794.
# RRGGBBAA interpretation and even/odd day/night assignment inferred. Table 2 is the likely ID5 coding.
BMW_F48_6WA = {
    0: {'day': [N, N, 'FC3800', '381000', 'FCFCFC', 'FC3800', 'FC3800', 'FCFCFC', '381000', '000000', N, 'FC3800'],
        'night': [N, N, 'FC3800', '381000', 'FC3800', 'FC3800', '381000', 'FC3800', '381000', '000000', N, 'FC3800']},
    1: {'day': [N, N, 'ACB8C4', '282C30', 'FCFCFC', 'ACB8C4', '282C30', 'FCFCFC', '282C30', '000000', N, 'FC3800'],
        'night': [N, N, 'FC3800', '381000', 'FC3800', 'FC3800', '381000', 'FC3800', '381000', '000000', N, 'FC3800']},
    2: {'day': [N, N, 'ACB8C4', '282C30', 'FCFCFC', 'B02800', 'FCFCFC', '000000', 'FC3800', '000000', N, 'FC3800'],
        'night': [N, N, 'FC3800', '381000', 'FC3800', 'B02800', 'FCFCFC', '000000', 'FC3800', '000000', N, 'FC3800']},
}
# MINI F5x KOMBI-MINI_M (option 6WA, F54..F60), ARM unit 23c8 010_002_000 and 010_005_001: table 0x5319C0 (12 x 4), palette
# 0x53449C. The terminal draws into the HUD only. Design switch: FR coding byte 0x55 bits 1..0 = 1 -> classic, else "ID5".
MINI_F5X = {
    'classic': {'day': [N, N, '98FC00', '545C60', 'FCFCFC', '98FC00', 'FCFCFC', 'FCFCFC', '545C60', '000000', N, 'FC5C00'],
                'night': [N, N, 'FC5C00', '484C50', 'FCFCFC', 'FC5C00', 'FCFCFC', 'FCFCFC', '484C50', '000000', N, 'FC5C00']},
    'ID5': {'day': [N, N, '6BFF00', '464646', 'F0F0F0', '72FF76', 'F0F0F0', '999999', '64F014', '000000', N, 'FC5C00'],
            'night': [N, N, 'FF8B00', '464646', 'FF8B00', 'F67800', 'F0F0F0', '999999', 'FF6600', '000000', N, 'FC5C00']},
}
# MINI digital cluster (unit 6690, 008_000_000): one map for the instrument display and the HUD, day and night (all eight tables
# hold the same bytes). Index 0, 1 and 12 and up are white (the default colour), 10 is transparent.
MINI_DIGITAL = ['FCFCFC', 'FCFCFC', '64F000', '434343', 'FCFCFC', '64F000', 'FCFCFC', 'FCFCFC', 'FCFCFC', '000000', N, 'FC5C00']

# What the plugin sends (src/hud.h): 4 the route (kFill), 3 the context tone (g_fillDim), 5 / 3 / 9 the effect colour
# (menu HUD effects > Effect colour: Orange / Grey / Black; on a 6WB Orange is sent as 11, to its HUD as 6 at night).
USED = {3: 'tone, Grey', 4: 'route', 5: 'Orange', 6: '6WB HUD night', 9: 'Black', 11: '6WB Orange'}

ROWS = []   # (group, label, colours)
for t in (0, 1, 2):
    for m in ('day', 'night'):
        ROWS.append(('BMW 6WB cluster (82/00)', 'table %d%s, %s' % (t, ' (coding 0)' if t == 0 else '', m), BMW_6WB[t][m]))
for t in (0, 1, 2):
    for m in ('day', 'night'):
        ROWS.append(('BMW 6WB head-up display (82/02)', 'table %d, %s' % (t, m), BMW_6WB_HUD[t][m]))
for t in (0, 1, 2):
    for m in ('day', 'night'):
        ROWS.append(('BMW F48 6WA HUD (KOMBI-CT_M_01, 82/00)', 'table %d, %s*' % (t, m), BMW_F48_6WA[t][m]))
for d in ('classic', 'ID5'):
    for m in ('day', 'night'):
        ROWS.append(('MINI F5x 6WA head-up display', '%s, %s' % (d, m), MINI_F5X[d][m]))
ROWS.append(('MINI digital cluster and HUD', 'day and night', MINI_DIGITAL))


def svg():
    sw, sh, gap, left, top = 40, 26, 6, 250, 76
    rowh = sh + 8
    groups = []
    for g, _, _ in ROWS:
        if g not in groups:
            groups.append(g)
    height = top + len(ROWS) * rowh + len(groups) * 30 + 20
    width = left + 12 * (sw + gap) + 20
    o = ['<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %d %d" font-family="Helvetica, Arial, sans-serif">'
         % (width, height, width, height),
         '<defs><pattern id="tr" width="8" height="8" patternUnits="userSpaceOnUse"><rect width="8" height="8" fill="#000"/>'
         '<path d="M0 8 L8 0" stroke="#3a3a3a" stroke-width="1.5"/></pattern></defs>',
         '<rect width="100%" height="100%" fill="#000"/>',
         '<text x="16" y="24" fill="#eee" font-size="15" font-weight="bold">Fill / line colour index -&gt; colour drawn (on black, as on the display)</text>',
         '<text x="16" y="44" fill="#999" font-size="11">hatched = transparent (nothing drawn); 12 and up: as 10 (MINI digital: white); marked columns are the colours the plugin sends; * inferred mode</text>']
    for i in range(12):
        x = left + i * (sw + gap)
        o.append('<text x="%d" y="%d" fill="%s" font-size="12" text-anchor="middle" font-weight="%s">%d</text>'
                 % (x + sw / 2, top - 6, '#ffd27a' if i in USED else '#bbb', 'bold' if i in USED else 'normal', i))
    y = top
    last = None
    for g, label, cols in ROWS:
        if g != last:
            y += 22
            o.append('<text x="16" y="%d" fill="#eee" font-size="13" font-weight="bold">%s</text>' % (y - 6, g))
            last = g
        o.append('<text x="24" y="%d" fill="#bbb" font-size="12">%s</text>' % (y + sh * 0.7, label))
        for i, c in enumerate(cols):
            x = left + i * (sw + gap)
            if c is None:
                o.append('<rect x="%d" y="%d" width="%d" height="%d" fill="url(#tr)" stroke="#333"/>' % (x, y, sw, sh))
            else:
                o.append('<rect x="%d" y="%d" width="%d" height="%d" fill="#%s" stroke="#333"><title>%d: #%s</title></rect>'
                         % (x, y, sw, sh, c, i, c))
        y += rowh
    for i in USED:
        x = left + i * (sw + gap)
        o.append('<rect x="%d" y="%d" width="%d" height="%d" fill="none" stroke="#ffd27a" stroke-width="1" stroke-dasharray="3 3"/>'
                 % (x - 3, top - 20, sw + 6, y - top + 16))
    o.append('</svg>')
    return '\n'.join(o) + '\n'


def text():
    for g, label, cols in ROWS:
        print('%-32s %-22s %s' % (g, label, ' '.join('%2d:%s' % (i, c or 'none  ') for i, c in enumerate(cols))))


if __name__ == '__main__':
    if '--text' in sys.argv:
        text()
    else:
        out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'docs', 'hud-colours.svg')
        open(out, 'w').write(svg())
        print('wrote', os.path.normpath(out))
