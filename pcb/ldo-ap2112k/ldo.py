"""AP2112K-3.3 LDO mini board — single-sided, toner transfer.
Coordinates: mm, BOTTOM VIEW (looking at the copper side), x right, y down.
The SOT-23-5 chip sits on the copper side, so its top-view pinout applies here."""
from shapely.geometry import LineString, Point, box
from shapely.ops import unary_union
import itertools, json

BW, BH = 20.0, 16.0
TW, TN = 0.8, 0.5          # trace widths: normal / near the chip

def tr(pts, w=TW):  return LineString(pts).buffer(w/2, cap_style=1, join_style=1)
def rpad(x, y, w, h): return box(x-w/2, y-h/2, x+w/2, y+h/2)
def tpad(x, y, d=1.8): return Point(x, y).buffer(d/2, resolution=24)

# SOT-23-5 pads (0.95 pitch, rows 2.6 apart)
P = {1:(10.05,7.3), 2:(11.0,7.3), 3:(11.95,7.3), 4:(11.95,4.7), 5:(10.05,4.7)}
sot = {k: rpad(x, y, 0.6, 1.2) for k,(x,y) in P.items()}

H = {"3V3":(6.46,13.5), "VIN":(9.0,13.5), "GND":(11.54,13.5)}   # header J1 (2.54 mm)
CIN  = {"VIN":(13.5,10.5), "GND":(16.04,10.5)}                  # 1 µF  (THT, 2.54)
COUT = {"GND":(4.2,3.0),  "3V3":(4.2,5.54)}                     # 10 µF (THT, 2.54)

nets = {
 "VIN": [sot[1], sot[3],
         tr([P[1], (10.05,8.7), (11.95,8.7), P[3]], TN),            # EN tied to VIN, loop under pin 2
         tr([(11.0,8.7), (11.0,9.3)], TN), tr([(11.0,9.3), (11.0,10.2), (9.0,12.2), H["VIN"]]),
         tr([(11.95,8.7), (12.8,8.7)], TN), tr([(12.8,8.7), (13.5,8.7), CIN["VIN"]]),
         tpad(*H["VIN"]), tpad(*CIN["VIN"], 1.7)],
 "GND": [sot[2],
         tr([P[2], (11.0,3.2)], TN),                                # out between pin 5 and pin 4
         tr([(11.0,3.2), (11.0,2.2)]),
         tr([(4.2,2.2), (17.5,2.2), (17.5,13.5), H["GND"]]),
         tr([(4.2,2.2), COUT["GND"]]),
         tr([(17.5,10.5), CIN["GND"]]),
         tpad(*H["GND"]), tpad(*CIN["GND"], 1.7), tpad(*COUT["GND"], 1.7)],
 "3V3": [sot[5],
         tr([P[5], (9.2,4.7)], TN), tr([(9.2,4.7), (6.0,4.7), COUT["3V3"]]),
         tr([COUT["3V3"], (4.2,11.0), H["3V3"]]),
         tpad(*H["3V3"]), tpad(*COUT["3V3"], 1.7)],
 "NC":  [sot[4]],
}
geo = {n: unary_union(g) for n, g in nets.items()}

drills = [(*H[k], 1.0) for k in H] + [(*CIN[k], 0.8) for k in CIN] + [(*COUT[k], 0.8) for k in COUT]

# ---- design rule check ----
outline = box(0, 0, BW, BH)
report = []
for a, b in itertools.combinations(geo, 2):
    d = geo[a].distance(geo[b]); report.append((a, b, round(d, 3)))
edge = min(outline.exterior.distance(g) for g in geo.values())
for g in geo.values(): assert outline.contains(g)
print("min clearances:", sorted(report, key=lambda r: r[2])[:4], "edge:", round(edge, 2))
from shapely.ops import nearest_points
for a,b,d in report:
    if d < 0.35: print(a,b,[ (round(p.x,2),round(p.y,2)) for p in nearest_points(geo[a],geo[b])])

# ---- SVG writers ----
def path_of(poly):
    polys = getattr(poly, "geoms", [poly])
    out = []
    for p in polys:
        for ring in [p.exterior, *p.interiors]:
            c = list(ring.coords)
            out.append("M" + " L".join(f"{x:.3f},{y:.3f}" for x, y in c) + "Z")
    return " ".join(out)

def copper_svg(mirror, margin=1.0, labels=True):
    W, Hh = BW + 2*margin, BH + 2*margin
    tf = f"translate({margin + (BW if mirror else 0)},{margin}) scale({-1 if mirror else 1},1)"
    body = "".join(f'<path d="{path_of(g)}" fill="#000" fill-rule="evenodd"/>' for g in geo.values())
    holes = "".join(f'<circle cx="{x}" cy="{y}" r="{d/2*0.6:.2f}" fill="#fff"/>' for x, y, d in drills)   # small centre marks for drilling
    txt = ""
    if labels:
        txt = "".join(f'<text x="{x}" y="15.55" font-size="1.15" font-family="DejaVu Sans" font-weight="bold" text-anchor="middle">{t}</text>'
                      for t, (x, _) in zip(["3V3", "IN", "G"], [H["3V3"], H["VIN"], H["GND"]]))
        txt += '<text x="15.5" y="5.6" font-size="1.0" font-family="DejaVu Sans" font-weight="bold" text-anchor="middle">LDO</text>'
    frame = f'<rect x="0" y="0" width="{BW}" height="{BH}" fill="none" stroke="#000" stroke-width="0.08"/>'
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}mm" height="{Hh}mm" viewBox="0 0 {W} {Hh}">'
            f'<g transform="{tf}">{frame}{body}{holes}{txt}</g></svg>')

json.dump({"drc": report, "edge": edge}, open("/home/claude/ldo/drc.json", "w"))
open("/home/claude/ldo/copper_print.svg", "w").write(copper_svg(mirror=True))
open("/home/claude/ldo/copper_view.svg", "w").write(copper_svg(mirror=False))

# ---- placement views (large scale, for the guide) ----
def place_svg(side):
    s = 24  # 24 px per mm for readability
    m = 2
    W, Hh = (BW + 2*m)*s, (BH + 2*m)*s
    mir = side == "top"            # top (component) view = mirror of the bottom view
    X = (lambda x: (m + (BW - x if mir else x))*s); Y = (lambda y: (m + y)*s)
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{Hh}" viewBox="0 0 {W} {Hh}" font-family="Noto Sans, DejaVu Sans">',
           f'<rect x="{m*s}" y="{m*s}" width="{BW*s}" height="{BH*s}" rx="12" fill="#0f3d2e" stroke="#9fd3b8" stroke-width="3"/>']
    tf = f"translate({(m+BW)*s},{m*s}) scale({-s},{s})" if mir else f"translate({m*s},{m*s}) scale({s},{s})"
    col = "#c98a3a" if side == "bottom" else "#c98a3a55"
    out.append(f'<g transform="{tf}">' + "".join(f'<path d="{path_of(g)}" fill="{col}" fill-rule="evenodd"/>' for g in geo.values()) + "</g>")
    for x, y, d in drills:
        out.append(f'<circle cx="{X(x)}" cy="{Y(y)}" r="{d/2*s}" fill="#111"/>')
    if side == "bottom":
        # chip body + pin-1 dot
        out.append(f'<rect x="{X(9.55)}" y="{Y(5.2)}" width="{2.9*s}" height="{1.6*s}" fill="#222" stroke="#888"/>')
        out.append(f'<circle cx="{X(9.95)}" cy="{Y(6.4)}" r="{0.22*s}" fill="#fff"/>')
        for k, (x, y) in P.items():
            out.append(f'<text x="{X(x)}" y="{Y(y + (1.9 if y > 6 else -1.2))}" font-size="26" fill="#fff" text-anchor="middle">{k}</text>')
        out.append(f'<text x="{X(13.3)}" y="{Y(5.2)}" font-size="26" fill="#fff">AP2112K</text>')
    else:
        # THT parts on the component side
        for (a, b), lab in [((CIN["VIN"], CIN["GND"]), "1µF"), ((COUT["GND"], COUT["3V3"]), "10µF")]:
            cx, cy = (X(a[0]) + X(b[0]))/2, (Y(a[1]) + Y(b[1]))/2
            out.append(f'<circle cx="{cx}" cy="{cy}" r="{2.5*s}" fill="#e9c46a55" stroke="#e9c46a" stroke-width="4"/>')
            out.append(f'<text x="{cx}" y="{cy + 10}" font-size="28" fill="#fff" text-anchor="middle">{lab}</text>')
        for t, (x, y) in zip(["3V3", "VIN", "GND"], [H["3V3"], H["VIN"], H["GND"]]):
            out.append(f'<rect x="{X(x) - 1.25*s}" y="{Y(y) - 1.25*s}" width="{2.5*s}" height="{2.5*s}" fill="none" stroke="#ddd" stroke-width="3"/>')
            out.append(f'<text x="{X(x)}" y="{Y(y) + 2.6*s}" font-size="28" fill="#fff" text-anchor="middle">{t}</text>')
    out.append("</svg>")
    return "".join(out)

open("/home/claude/ldo/place_bottom.svg", "w").write(place_svg("bottom"))
open("/home/claude/ldo/place_top.svg", "w").write(place_svg("top"))
print("ok")
