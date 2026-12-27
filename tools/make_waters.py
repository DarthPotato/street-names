"""Turns the game's own map layer of waters into src/waters.inc: the outline of each river, lake, bay and the ocean.

Inputs (from vicerpf, run on the player's game):
  all.zmt.xml       vicerpf convert <game>\\levels.rpf/levels/americas/gameshapes/americascommon.rpf/americascommon/map_regions_97_water/all.zmt
  StreetNames.txt   from make_table.py: a water without a name there is left out

A shape's _0x9FEAE987 is the joaat of its key in locationnamelookups.meta's <RiverNames>. Two shapes don't lead to their names
that way, but the places around them do: SAME_AS. The outlines are rough and reach onto land, so the plugin only asks once
the player is in or on the water. They go from small to large: a point in two of them belongs to the first.

  python make_waters.py all.zmt.xml StreetNames.txt src/waters.inc
"""
import sys
import xml.etree.ElementTree as ET

from make_table import joaat

SAME_AS = {
    joaat('CustomEntity19_3220'): joaat('CustomEntity19_435'),  # the bay around Catalan Key: REGION_CATALAN_BAY_NAME, which has no shape
    0: joaat('CustomEntity19_420'),  # the one beside Peregrine Pass, without a key: REGION_PEREGRINEBAY_NAME, which has no shape
}


def area(p):
    return abs(sum(p[i - 1][0] * p[i][1] - p[i][0] * p[i - 1][1] for i in range(len(p)))) / 2


def main(xml, table, out):
    names = {int(l.split('\t')[0], 16): l.rstrip('\n').split('\t')[2] for l in open(table, encoding='utf-8') if l[0] != '#'}
    waters, unnamed = [], []
    for shape in ET.parse(xml).getroot().find('_0x2FEEA5D2'):
        code = int(shape.find('_0x183B01C0')[0].find('_0x9FEAE987').text, 16)
        code = SAME_AS.get(code, code)
        points = [tuple(round(float(v)) for v in p.text.split(',')[:2]) for p in shape.find('_0xAB0B13D9').find('_0x6120CADE')]
        if code in names:
            waters.append((area(points), code, points))
        else:
            unnamed.append('%08X' % code)
    waters.sort()
    with open(out, 'w', encoding='utf-8', newline='\n') as f:
        f.write('// Made by tools/make_waters.py from GTA VI 1.0.2.1\'s map_regions_97_water. Metres.\nconst Shape kShapes[] = {\n')
        for _, code, points in waters:
            f.write('    {0x%08X, %d},  // %s\n' % (code, len(points), names[code]))
        f.write('};\nconst int16_t kPoints[][2] = {\n')
        for _, _, points in waters:
            f.write('    %s,\n' % ', '.join('{%d, %d}' % p for p in points))
        f.write('};\n')
    print(len(waters), 'outlines of', len({w[1] for w in waters}), 'waters,', sum(len(w[2]) for w in waters), 'points ->', out, '; without a name:', unnamed)


if __name__ == '__main__':
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:])
