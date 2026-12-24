"""Turns StreetNames.txt (code, text key hash, name; from make_table.py) into src/streets.inc, the table built into
the plugin: {code, label, "name"} with the names as UTF-8. python table_to_inc.py StreetNames.txt src/streets.inc"""
import sys
rows = []
for line in open(sys.argv[1], encoding='utf-8'):
    if line.startswith('#'): continue
    p = line.rstrip('\n').split('\t')
    if len(p) != 3: continue
    pieces, run = [], ''
    for b in p[2].encode('utf-8'):
        if b >= 0x80 or b < 0x20:  # each escaped byte its own literal, so a following hex digit can't join it
            if run: pieces.append('"%s"' % run); run = ''
            pieces.append('"\\x%02x"' % b)
        else:
            run += ('\\' + chr(b)) if chr(b) in '"\\' else chr(b)
    if run or not pieces: pieces.append('"%s"' % run)
    rows.append('    {0x%s, 0x%s, %s},' % (p[0], p[1], ' '.join(pieces)))
with open(sys.argv[2], 'w', encoding='utf-8', newline='\n') as f:
    f.write('// Made by tools/table_to_inc.py from StreetNames.txt (tools/make_table.py): GTA VI 1.0.2.1\'s roads and waters,\n')
    f.write('// from locationnamelookups.meta and the game\'s English text. %d names.\n' % len(rows))
    f.write('\n'.join(rows) + '\n')
print(len(rows), 'names ->', sys.argv[2])
