# usage: pack_level.py <objects from make_demo> <out.gdlvl> [out.gmd | -] [name] [bg r,g,b] [ground r,g,b] [speed: 0 normal, 1 half, 2 double, 3 triple, 4 quadruple]
# An object string that begins with its own level settings (kS38...) keeps those.
# .gdlvl is the game's own export (2.209 and later): this XML, gzipped, in URL-safe base64. .gmd is the same XML left plain.
import base64, gzip, sys
pack = lambda b: base64.urlsafe_b64encode(gzip.compress(b, 9, mtime=0)).decode()
colour = lambda i, r, g, b, more='': f'1_{r}_2_{g}_3_{b}_11_255_12_255_13_255_4_-1_6_{i}{more}_7_1_15_1_18_0_8_1|'
rgb = lambda i, d: tuple(int(v) for v in sys.argv[i].split(',')) if len(sys.argv) > i else d
name = sys.argv[4] if len(sys.argv) > 4 else 'Hairline Demo'; bg = rgb(5, (60, 20, 130)); gr = rgb(6, (40, 10, 90)); li = (190, 150, 255) if len(sys.argv) < 6 else (255, 255, 255)
head = 'kS38,' + colour(1000, *bg) + colour(1001, *gr) + colour(1009, *gr) + colour(1002, 255, 255, 255, '_5_1') + colour(1013, *bg) + colour(1014, *bg) + colour(1004, *li)
on = dict.fromkeys('kA27 kA40 kA57 kA58 kA48 kA41 kA42 kA31 kA32 kA45 kA33 kA34 kA37 kA38 kA39'.split(), 1)
keys = 'kA13 kA15 kA16 kA14 kA6 kA7 kA25 kA17 kA18 kS39 kA2 kA3 kA8 kA4 kA9 kA10 kA22 kA23 kA24 kA27 kA40 kA57 kA58 kA48 kA41 kA42 kA63 kA29 kA31 kA32 kA36 kA43 kA44 kA45 kA46 kA47 kA33 kA34 kA35 kA37 kA38 kA39 kA19 kA26 kA20 kA21 kA49 kA50 kA51 kA52 kA54 kA11'.split()
start = {'kA2': 4, 'kA14': '', 'kA4': int(sys.argv[7]) if len(sys.argv) > 7 else 0}  # starts as a wave at normal speed
body = open(sys.argv[1]).read(); level = body if body.startswith('kS') else head + ''.join(f',{k},{start.get(k, on.get(k, 0))}' for k in keys) + ';' + body
tabs = ''.join(f'<k>{i}</k><s>0</s>' for i in range(14))
xml = ('<?xml version="1.0"?><plist version="1.0" gjver="2.0"><dict><k>kCEK</k><i>4</i><k>k2</k><s>' + name + '</s><k>k4</k><s>' + pack(level.encode()) +
       '</s><k>k13</k><t /><k>k21</k><i>2</i><k>k50</k><i>51</i><k>kI1</k><r>0</r><k>kI2</k><r>36</r><k>kI3</k><r>1</r><k>kI6</k><d>' + tabs + '</d></dict></plist>')
open(sys.argv[2], 'w').write(pack(xml.encode()))
if len(sys.argv) > 3 and sys.argv[3] != '-': open(sys.argv[3], 'w').write(xml)
