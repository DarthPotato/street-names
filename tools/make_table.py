"""Builds StreetNames.txt, the plugin's table of streets, from the player's own game files.

Inputs (from vicerpf, run on the player's game):
  locationnamelookups.meta   vicerpf cat <game>\\common.rpf/data/levels/americas/locationnamelookups.meta
  <language>.po              vicerpf lang export <game> <language> -o <language>.po

How the game names streets: PATHFIND::GET_STREET_NAME_AT_COORD gives joaat(<road key>), for example
joaat("CustomEntity19_2030"). The road lookup's <RoadNames> gives that road's text key (STREET_SHOREDRIVE_NAME),
and the text tables give the text of joaat(<text key>).

Output, one road a line: <code>\\t<text key hash>\\t<name>, codes and hashes as 8 hex digits.

  python make_table.py locationnamelookups.meta american.po StreetNames.txt
"""
import re
import sys


def joaat(s):
    h = 0
    for c in s.lower().encode('utf-8'):
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


def po_texts(path):
    """label hash -> text, from every table (the first table that has a label wins; street names are in global)."""
    po = open(path, encoding='utf-8').read()
    out = {}
    pat = r'msgctxt "([^"/]*)/0x([0-9A-Fa-f]+)"\s*\nmsgid "((?:[^"\\]|\\.)*)"'
    for table, h, t in re.findall(pat, po):
        t = t.replace('\\"', '"').replace('\\n', ' ').replace('\\\\', '\\')
        key = int(h, 16)
        if table == 'global.zldbmt' or key not in out:
            out[key] = t
    return out


def main(meta_path, po_path, out_path):
    meta = open(meta_path, encoding='utf-8').read()
    if '<RoadNames>' not in meta:
        sys.exit('no <RoadNames> in ' + meta_path)
    roads = meta[meta.index('<RoadNames>'):]
    roads = roads[:roads.index('</RoadNames>')]
    items = re.findall(r'<Item key="([^"]+)">\s*<Name>([^<]+)</Name>', roads)
    texts = po_texts(po_path)
    lines, missing = [], 0
    for key, name in items:
        label = joaat(name)
        text = texts.get(label)
        if text is None:
            missing += 1
            continue
        lines.append('%08X\t%08X\t%s' % (joaat(key), label, text.replace('\t', ' ').strip()))
    with open(out_path, 'w', encoding='utf-8', newline='\n') as f:
        f.write('# Street Names: road code, text key hash, name. Built from your game files by make_table.py.\n')
        f.write('\n'.join(sorted(lines)) + '\n')
    print('%d streets written to %s (%d without a text)' % (len(lines), out_path, missing))


if __name__ == '__main__':
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:])
