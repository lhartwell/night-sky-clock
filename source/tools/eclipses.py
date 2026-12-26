# Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
# SPDX-License-Identifier: GPL-3.0-only
# Makes ../main/core/eclipse_data.h: every solar eclipse on Earth (Besselian elements, so the clock can
# work out what any place sees) and every umbral lunar eclipse, 2027-2050.
import os; os.chdir(os.path.dirname(os.path.abspath(__file__)))  # so the paths below work from anywhere
import ephem, math, numpy as np
DT = 69.2  # seconds between uniform time and clock time; it has barely changed for years
START, END = ephem.Date('2026/12/20'), ephem.Date('2051/1/1')
RE = 6378.137; AU = 149597870.7; RS = 696000.0
ux = lambda d: (float(d) - 25567.5) * 86400
def pos(tt):                       # apparent geocentric Sun and Moon at uniform time tt (ephem day number)
    d = ephem.Date(tt - ephem.delta_t(tt) / 86400); s, m = ephem.Sun(d), ephem.Moon(d)
    return (float(s.g_ra), float(s.g_dec), s.earth_distance * AU / RE), (float(m.g_ra), float(m.g_dec), m.earth_distance * AU / RE)
def vec(p): return np.array([math.cos(p[1]) * math.cos(p[0]), math.cos(p[1]) * math.sin(p[0]), math.sin(p[1])]) * p[2]
def gst(ut):
    o = ephem.Observer(); o.lon = '0'; o.lat = '0'; o.date = ut; return float(o.sidereal_time())
def bess(tt):
    s, m = vec(pos(tt)[0]), vec(pos(tt)[1]); g = s - m; G = np.linalg.norm(g); k = g / G
    a, d = math.atan2(k[1], k[0]), math.asin(k[2]); i = np.array([-math.sin(a), math.cos(a), 0]); j = np.cross(k, i)
    x, y, z = m @ i, m @ j, m @ k; rs = RS / RE; k1, k2 = .2725076, .272281
    f1, f2 = math.asin((rs + k1) / G), math.asin((rs - k2) / G)
    return x, y, d, (gst(tt - DT / 86400) - a), (z + k1 / math.sin(f1)) * math.tan(f1), (z - k2 / math.sin(f2)) * math.tan(f2), math.tan(f1), math.tan(f2)
S = []; x = START
while True:
    x = ephem.next_new_moon(x)
    if x > END: break
    c = min((math.hypot(*bess(float(x) + q / 1440)[:2]), float(x) + q / 1440) for q in range(-240, 241, 4))
    if c[0] < 1.0 + bess(c[1])[4] + .003:
        t0 = round(c[1] * 24) / 24; h = np.linspace(-3.5, 3.5, 29); B = [bess(t0 + q / 24) for q in h]; mu = np.unwrap([b[3] for b in B])
        P = lambda v, n: list(np.polyfit(h, v, n)[::-1]); px, py, pd = P([b[0] for b in B], 3), P([b[1] for b in B], 3), P([b[2] for b in B], 2)
        pm, p1, p2 = P(mu, 1), P([b[4] for b in B], 2), P([b[5] for b in B], 2); pm[0] %= 2 * math.pi
        err = max(abs(np.polyval(px[::-1], h) - [b[0] for b in B]).max(), abs(np.polyval(py[::-1], h) - [b[1] for b in B]).max())
        assert err < 2e-4, err
        S.append((ux(t0) - DT, px, py, pd, pm, p1, p2, B[14][6], B[14][7], c))
    x = ephem.Date(x + 2)
L = []; x = START
def lun(tt):
    s, m = pos(tt); dot = -(vec(s) @ vec(m)) / (s[2] * m[2]); sep = math.acos(min(1, dot)); pm = math.asin(1 / m[2]); ps = math.asin(1 / s[2])
    rs, rm = math.asin(RS / RE / s[2]), math.asin(.272281 / m[2]); u = 1.01 * pm - rs + ps      # Danjon's shadow, as NASA uses
    return sep, u, rm
while True:
    x = ephem.next_full_moon(x)
    if x > END: break
    T = [float(x) + q / 1440 for q in range(-300, 301)]; V = [lun(t) for t in T]; i = min(range(601), key=lambda i: V[i][0]); sep, u, rm = V[i]; mag = (u + rm - sep) / (2 * rm)
    if mag > 0: L.append((ux(T[i]) - DT, mag, sum(v[0] < v[1] + v[2] for v in V) / 2, sum(v[0] < v[1] - v[2] for v in V) / 2))
    x = ephem.Date(x + 2)
f = lambda v: ','.join('%.9ff' % q if abs(q) < 1e-3 else '%.7ff' % q for q in v)
with open('../main/core/eclipse_data.h', 'w') as o:
    o.write('// Made by eclipses.py. Times are unix seconds. Solar: Besselian elements as polynomials in hours from t.\n// Lunar: greatest eclipse, umbral magnitude, half-lengths of the partial and total phases in minutes.\nstruct SolE{uint32_t t;float x[4],y[4],d[3],mu[2],l1[3],l2[3],tf1,tf2;};struct LunE{uint32_t t;float mag,part,tot;};\nstatic const SolE SOLAR[]={\n')
    for e in S: o.write('{%du,{%s},{%s},{%s},{%s},{%s},{%s},%.7ff,%.7ff},\n' % (round(e[0]), *map(f, e[1:7]), e[7], e[8]))
    o.write('};\nstatic const LunE LUNAR[]={\n'); [o.write('{%du,%.4ff,%.1ff,%.1ff},\n' % (round(e[0]), *e[1:])) for e in L]; o.write('};\n')
print(len(S), 'solar', len(L), 'lunar')
for e in S[:12]: print('S', ephem.Date(e[9][1]), 'TD gamma %.4f' % e[9][0])
for e in L[:6]: print('L', ephem.Date(e[0] / 86400 + 25567.5 + DT / 86400), 'TD mag %.3f partial %d min total %d min' % (e[1], e[2] * 2, e[3] * 2))
