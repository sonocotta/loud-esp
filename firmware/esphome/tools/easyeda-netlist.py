"""Build a netlist from an EasyEDA schematic JSON export.

EasyEDA stores no net assignments - connectivity is geometric:
  - nodes are pin dots, net-label anchors and junction markers,
    namespaced per sheet (sheets have independent coordinate spaces)
  - the vertices of each wire polyline are unioned together
  - an anchor lying ON a segment joins that wire (a T junction);
    an ordinary wire vertex touching another wire is a crossing,
    not a connection, so it is left alone
  - groups are named from the net labels they contain, and groups on
    different sheets sharing a label name are the same net
"""
import json, math, sys
from collections import defaultdict

EPS = 0.25


def K(sheet, x, y):
    return (sheet, round(float(x), 1), round(float(y), 1))


class UF:
    def __init__(self):
        self.p = {}

    def find(self, a):
        self.p.setdefault(a, a)
        while self.p[a] != a:
            self.p[a] = self.p[self.p[a]]
            a = self.p[a]
        return a

    def union(self, a, b):
        ra, rb = self.find(a), self.find(b)
        if ra != rb:
            self.p[ra] = rb


def on_segment(p, a, b):
    L = math.dist(a[1:], b[1:])
    if L < EPS:
        return False
    (_, px, py), (_, ax, ay), (_, bx, by) = p, a, b
    if abs((bx - ax) * (py - ay) - (by - ay) * (px - ax)) / L > EPS:
        return False
    along = ((px - ax) * (bx - ax) + (py - ay) * (by - ay)) / L
    return -EPS <= along <= L + EPS


doc = json.load(open(sys.argv[1]))
uf = UF()
labels, pins = defaultdict(set), defaultdict(list)
nodes, anchors, segments = set(), set(), []

for sheet in doc["schematics"]:
    title = sheet["title"]
    for s in sheet["dataStr"]["shape"]:
        kind = s.split("~", 1)[0]
        if kind == "W":
            v = s.split("~")[1].split()
            pts = [K(title, v[i], v[i + 1]) for i in range(0, len(v) - 1, 2)]
            for a, b in zip(pts, pts[1:]):
                uf.union(a, b)
                segments.append((a, b))
                nodes.update((a, b))
        elif kind == "F":
            part = s.split("^^")
            a = K(title, *part[1].split("~")[:2])
            labels[a].add(part[2].split("~")[0])
            nodes.add(a)
            anchors.add(a)
        elif kind == "J":
            f = s.split("~")
            a = K(title, f[1], f[2])
            nodes.add(a)
            anchors.add(a)
        elif kind == "LIB":
            designator = None
            for sub in s.split("#@$"):
                if sub.startswith("T~P~"):
                    designator = sub.split("~")[12]
            for sub in s.split("#@$"):
                if not sub.startswith("P~"):
                    continue
                seg = sub.split("^^")
                a = K(title, *seg[1].split("~")[:2])
                name = seg[3].split("~")[4] if len(seg) > 3 else "?"
                num = seg[4].split("~")[4] if len(seg) > 4 else "?"
                pins[a].append((title, designator or "?", num, name))
                nodes.add(a)
                anchors.add(a)

by_sheet = defaultdict(list)
for a, b in segments:
    by_sheet[a[0]].append((a, b))
for n in anchors:
    for a, b in by_sheet[n[0]]:
        if n not in (a, b) and on_segment(n, a, b):
            uf.union(n, a)

groups = defaultdict(set)
for n in nodes:
    groups[uf.find(n)].add(n)

# Same label name on different sheets = same net.
merge = UF()
for root, members in groups.items():
    for nm in {x for m in members for x in labels.get(m, ())}:
        merge.union(("net", nm), ("grp", root))

nets = defaultdict(lambda: {"names": set(), "pins": []})
for root, members in groups.items():
    bucket = merge.find(("grp", root))
    e = nets[bucket]
    for m in members:
        e["names"].update(labels.get(m, ()))
        e["pins"].extend(pins.get(m, ()))

rows = []
for e in nets.values():
    if not e["pins"]:
        continue
    rows.append(("/".join(sorted(e["names"])) or "(unnamed)", sorted(set(e["pins"]))))
rows.sort(key=lambda r: r[0])
for name, plist in rows:
    print(f"NET {name}")
    for sheet, des, num, pname in plist:
        print(f"    {des:<6} pin {num:<4} {pname:<18} [{sheet}]")
