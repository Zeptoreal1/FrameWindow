# usage: strip_startpos.py <in.gdlvl> <out.gdlvl> <new name>
# Takes the start positions (object 31) out of an exported level, so that a macro of the whole level can be played. Nothing else changes.
import base64, gzip, re, sys
un = lambda s: gzip.decompress(base64.urlsafe_b64decode(s.strip() + '=' * (-len(s.strip()) % 4)))
pack = lambda b: base64.urlsafe_b64encode(gzip.compress(b, 9, mtime=0)).decode()
xml = open(sys.argv[1]).read(); xml = un(xml).decode('latin1') if xml.startswith('H4s') else xml
m = re.search(r'(<k>k4</k><s>)([^<]*)', xml); level = m[2] if m[2].startswith('kS') else un(m[2]).decode('latin1')
parts = level.split(';'); keep = [p for i, p in enumerate(parts) if i == 0 or not p.startswith('1,31,')]
xml = xml[:m.start(2)] + pack(';'.join(keep).encode('latin1')) + xml[m.end(2):]
xml = re.sub(r'(<k>k2</k><s>)[^<]*', lambda q: q[1] + sys.argv[3], xml); open(sys.argv[2], 'w').write(pack(xml.encode('latin1'))); print(len(parts) - len(keep), 'start positions removed,', len(keep) - 2, 'objects left')
