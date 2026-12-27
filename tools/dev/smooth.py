# usage: smooth.py fill|draw <objects or level.txt> <level.lv of it> <run.txt> <out.txt> [body.json: the two bodies in thin slices, for run_video.mjs]
# One body of ground below the route and one body of ceiling above it, instead of loose blocks.
#   fill: everything below (above) the route goes on down to the ground (up out of view), so nothing hangs in the air; the old lines and hidden parts go
#   draw: one line along the edge of the two bodies, no line between blocks
import sys, bisect, collections
mode, fobj, flv, frun, fout = sys.argv[1:6]; TOP = 760
num = lambda v: ('%.3f' % v).rstrip('0').rstrip('.') if '.' in '%.3f' % v else '%.3f' % v
raw = open(fobj).read().split(';'); head = raw.pop(0) if raw[0].startswith('kS') else ''; raw = [o for o in raw if o.startswith('1,')]
run = {0: [], 1: []}
for l in open(frun): t, q, x, y, h, *_ = l.split(); run[int(q)].append((float(x), float(y), float(h)))
xs = {q: [p[0] for p in run[q]] for q in run}
def player(q, a, b):
    i, j = bisect.bisect_left(xs[q], a - 15), bisect.bisect_right(xs[q], b + 15); r = [p for p in run[q][i:j] if p[0] + p[2] > a and p[0] - p[2] < b]
    return (min(p[1] - p[2] for p in r), max(p[1] + p[2] for p in r), sum(p[1] for p in r) / len(r)) if r else None
solid, hazard, other = [], [], []
for l in open(flv):
    f = l.split()
    if f[0] != 'O': continue
    o = dict(id=int(f[1]), kind=f[2], sub=int(f[3]), x=float(f[5]), y=float(f[6]), hw=float(f[7]), hh=float(f[8]))
    (solid if o['kind'] in ('Solid', 'Slope') else hazard if o['kind'] == 'Hazard' else other).append(o)
def side(o): # -1 below the route, 1 above, 0 between two players
    a, b = o['x'] - o['hw'], o['x'] + o['hw']; s = []
    for q in (0, 1):
        p = player(q, a, b)
        if p: s.append(-1 if o['y'] + o['hh'] <= p[0] + 1 else 1 if o['y'] - o['hh'] >= p[1] - 1 else (-1 if o['y'] < p[2] else 1))
    return 1 if not s and o['y'] > 250 else -1 if not s else s[0] if len(set(s)) == 1 else 0
body = {-1: [], 0: [], 1: []}
for o in solid: o['side'] = side(o); body[o['side']].append(o)
def edge(o, x, up): # the height of its face towards the route at x
    if o['kind'] == 'Slope' and (o['sub'] >= 2) == (up > 0):
        k = min(1, max(0, (x - o['x'] + o['hw']) / (2 * o['hw']))); k = k if o['sub'] in (0, 3) else 1 - k; return o['y'] - o['hh'] + 2 * o['hh'] * k if up < 0 else o['y'] + o['hh'] - 2 * o['hh'] * k
    return o['y'] + o['hh'] if up < 0 else o['y'] - o['hh']
def field(up): # pieces (x0, x1, y0, y1) of the face, left to right
    L = sorted(body[up], key=lambda o: o['x'] - o['hw']); cut = sorted({round(v, 3) for o in L for v in (o['x'] - o['hw'], o['x'] + o['hw'])}); out = []; act = []; k = 0; none = 90 if up < 0 else TOP
    for a, b in zip(cut, cut[1:]):
        if b - a < .002: continue
        while k < len(L) and L[k]['x'] - L[k]['hw'] < b - .001: act.append(L[k]); k += 1
        act = [o for o in act if o['x'] + o['hw'] > a + .001]; pick = max if up < 0 else min
        def at(x): return pick([edge(o, x, up) for o in act] + [none])
        ya, yb, ym = at(a + 1e-4), at(b - 1e-4), at((a + b) / 2)
        if abs((ya + yb) / 2 - ym) > .05: # two faces cross in here
            p = [a + (b - a) * i / 24 for i in range(25)]; out += [[u, v, at(u + 1e-4), at(v - 1e-4)] for u, v in zip(p, p[1:])]
        else: out.append([a, b, ya, yb])
    for i in range(1, len(out) - 1): # slots too narrow to get into
        a, b, ya, yb = out[i]; l, r = out[i - 1][3], out[i + 1][2]; t = min(l, r) if up < 0 else max(l, r)
        if b - a < 14 and (t - max(ya, yb) > .02 if up < 0 else min(ya, yb) - t > .02): 
            p = [player(q, a, b) for q in (0, 1)]
            if all(not q or (q[0] > t - .05 if up < 0 else q[1] < t + .05) for q in p): out[i][2:] = [t, t]
    m = []
    for p in out:
        if m and abs(m[-1][1] - p[0]) < .003 and abs(m[-1][3] - p[2]) < .03 and abs((m[-1][3] - m[-1][2]) / (m[-1][1] - m[-1][0]) - (p[3] - p[2]) / (p[1] - p[0])) < .004: m[-1][1], m[-1][3] = p[1], p[3]
        else: m.append(p[:])
    return m
low, high = field(-1), field(1)
def inside(x, y):
    for F, up in ((low, -1), (high, 1)):
        i = bisect.bisect_right([p[0] for p in F] if up < 0 else hx, x) - 1
        if 0 <= i and F[i][0] <= x <= F[i][1]:
            p = F[i]; f = p[2] + (p[3] - p[2]) * (x - p[0]) / (p[1] - p[0])
            if (y < f - 1 if up < 0 else y > f + 1): return True
    return False
hx = [p[0] for p in high]; HIDE = {'64': '1', '67': '1', '135': '1'}
show = lambda d: '1,' + d['1'] + ',2,' + d['2'] + ',3,' + d['3'] + ''.join(f',{k},{v}' for k, v in d.items() if k not in '123') + ';'
geo = {o['id']: o for o in solid}; hz = {o['id']: o for o in hazard}; out = ['' if not head else head + ';']; count = collections.Counter()
for i, o in enumerate(raw, 1):
    f = o.split(','); d = dict(zip(f[::2], f[1::2]))
    if d['1'] == '917' and mode == 'fill': count['old lines out'] += 1; continue
    if d['1'] == '31': continue
    if mode == 'fill' and i in geo and geo[i]['side'] == 0: count['between two players out'] += 1; continue
    if i in geo: d.update(HIDE)
    def bad(q): # its picture reaches into a wall, or its foot does not stand flat
        k0 = float(d.get('32', 1)); w, h, b = (k0 * v for v in ((13, 28, 15) if q['hh'] > 5 * k0 else (8.5, 17, 9.5) if q['hh'] > 3 * k0 else (13, 11, 6.75))); top = d.get('5') == '1'; s = -1 if top else 1; foot = q['y'] - s * b
        return any(inside(q['x'] + j * w * .8, foot + s * 2.2) for j in (-1, 1)) or inside(q['x'], q['y']) or any(inside(q['x'] + k * w * j, foot + s * (2 + h * (1 - k))) for k in (1, .5) for j in (-1, 1)) or not all(inside(q['x'] + j * w, foot - s * 2.5) for j in (-1, 1)) and abs(foot - 90) > 2
    if mode == 'fill' and i in hz and not d.get('6') and bad(hz[i]): count['spikes out'] += 1; continue
    out.append(show(d))
if mode == 'fill':
    for F, up in ((low, -1), (high, 1)):
        for a, b, ya, yb in F:
            f = min(ya, yb) - .5 if up < 0 else max(ya, yb) + .5; lo, hi = (90, f) if up < 0 else (f, TOP); nx = max(1, round((b - a) / 90)); ny = max(1, round((hi - lo) / 90))
            if hi - lo < 1 or b - a < .1: continue
            for i in range(nx):
                for j in range(ny): w, h = (b - a) / nx, (hi - lo) / ny; out.append(show({'1': '467', '2': num(a + w * (i + .5)), '3': num(lo + h * (j + .5) - 90), '128': num(w / 30), '129': num(h / 30), **HIDE})); count['fill blocks'] += 1
else:
    def line(x0, y0, x1, y1):
        import math
        L = math.hypot(x1 - x0, y1 - y0)
        if L < .3: return
        n = max(1, math.ceil(L / 200)); r = -math.degrees(math.atan2(y1 - y0, x1 - x0))
        for i in range(n): k = (i + .5) / n; out.append(show({'1': '917', '2': num(x0 + (x1 - x0) * k), '3': num(y0 + (y1 - y0) * k - 90), **({'6': num(r)} if abs(r) > .01 else {}), '21': '1004', '24': '1', '25': '4', '64': '1', '67': '1', '121': '1', '128': num((L / n + 1.2) / 7.44), '129': '0.2'})); count['lines'] += 1
    for F, up in ((low, -1), (high, 1)):
        none = 90 if up < 0 else TOP; lx, ly = F[0][0], none
        for a, b, ya, yb in F:
            if a - lx > .01: line(lx, ly, lx, none); ly = none
            line(a, ly, a, ya)
            if not (abs(ya - none) < .1 and abs(yb - none) < .1): line(a, ya, b, yb)
            lx, ly = b, yb
        line(lx, ly, lx, none)
    for o in body[0]: # between two players
        a, b, lo, hi = o['x'] - o['hw'], o['x'] + o['hw'], o['y'] - o['hh'], o['y'] + o['hh']
        if o['kind'] == 'Slope': line(a, *( (lo, b, hi) if o['sub'] in (0, 2) else (hi, b, lo)))
open(fout, 'w').write(''.join(out)); print(dict(count), 'solid below %d, above %d, between two players %d' % tuple(len(body[k]) for k in (-1, 1, 0)))
if body[0]: print('between:', collections.Counter(int(o['x'] // 300 * 300) for o in body[0]).most_common(40))
if len(sys.argv) > 6:
    import json, math; cut = []
    for F, up in ((low, -1), (high, 1)):
        for a, b, ya, yb in F:
            n = max(1, math.ceil((b - a) / 3)) if abs(ya - yb) > .1 else 1
            for i in range(n):
                y0, y1 = ya + (yb - ya) * i / n, ya + (yb - ya) * (i + 1) / n; f = min(y0, y1) if up < 0 else max(y0, y1); x0, x1 = a + (b - a) * i / n, a + (b - a) * (i + 1) / n
                if abs(f - (90 if up < 0 else TOP)) > .5: cut.append([round(v, 2) for v in ((x0, x1, 90, f) if up < 0 else (x0, x1, f, 1500))])
    json.dump(sorted(cut), open(sys.argv[6], 'w'))
