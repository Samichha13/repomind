import html
import os
import sys
from collections import defaultdict

from accuracy import load, is_test

W, H, GAP_X, GAP_Y = 250, 26, 90, 10
MAX_PER_COL = 18
MAX_DIST = 4
COLORS = ["#e45756", "#f58518", "#eeca3b", "#72b7b2", "#9ecae9", "#bab0ac"]

PAGE = """<!DOCTYPE html>
<html><head><meta charset="utf-8"><title>RepoMind: __TITLE__</title>
<style>
body { font-family: system-ui, sans-serif; margin: 24px; color: #222; }
h1 { font-size: 20px; margin: 0 0 4px; }
p { margin: 0 0 16px; color: #555; }
.wrap { overflow-x: auto; border: 1px solid #ddd; border-radius: 8px; padding: 8px; }
.edge { fill: none; stroke: #999; stroke-width: 1; opacity: 0.35; }
.edge.on { stroke: #e45756; stroke-width: 2; opacity: 1; }
.node rect { stroke: #555; stroke-width: 0.7; }
.node text { font-size: 12px; font-family: ui-monospace, Menlo, monospace; pointer-events: none; }
.col { font-size: 13px; font-weight: 600; fill: #444; }
.more { font-size: 12px; fill: #777; font-style: italic; }
</style></head><body>
<h1>__HEADING__</h1>
<p>__SUB__</p>
<div class="wrap">__SVG__</div>
<script>
var edges = document.querySelectorAll(".edge");
document.querySelectorAll(".node").forEach(function (n) {
  n.addEventListener("mouseover", function () {
    var name = n.getAttribute("data-name");
    edges.forEach(function (e) {
      if (e.getAttribute("data-a") === name || e.getAttribute("data-b") === name) e.classList.add("on");
    });
  });
  n.addEventListener("mouseout", function () {
    edges.forEach(function (e) { e.classList.remove("on"); });
  });
});
</script></body></html>
"""

def esc(s):
    return html.escape(s, quote=True)

def short(name, n=34):
    return name if len(name) <= n else name[: n - 3] + "..."

def where(defs, name):
    places = defs.get(name)
    if not places:
        return "not defined in the scanned code"
    return os.path.basename(places[0][0]) + ":" + str(places[0][1])

def impact(defs, callers, start, hide_tests):
    dist = {start: 0}
    order = [start]
    i = 0
    while i < len(order):
        f = order[i]
        i += 1
        if dist[f] >= MAX_DIST:
            continue
        for c in callers.get(f, ()):
            if c in dist:
                continue
            if hide_tests and is_test(defs, c):
                continue
            dist[c] = dist[f] + 1
            order.append(c)
    return dist

def build_svg(defs, callers, dist):
    cols = defaultdict(list)
    for name, d in dist.items():
        cols[d].append(name)

    pos, extra, rows = {}, {}, 0
    for d in sorted(cols):
        names = sorted(cols[d])
        extra[d] = max(0, len(names) - MAX_PER_COL)
        for i, name in enumerate(names[:MAX_PER_COL]):
            pos[name] = (40 + d * (W + GAP_X), 60 + i * (H + GAP_Y))
        rows = max(rows, min(len(names), MAX_PER_COL) + (1 if extra[d] else 0))

    width = 80 + len(cols) * (W + GAP_X)
    height = 90 + rows * (H + GAP_Y)
    out = ['<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d">' % (width, height)]

    labels = ["changed function", "calls it directly"]
    for d in sorted(cols):
        label = labels[d] if d < len(labels) else "%d calls away" % d
        out.append('<text class="col" x="%d" y="36">%s</text>' % (40 + d * (W + GAP_X), label))

    for f in pos:                                   # edges first, so nodes draw on top
        for c in sorted(callers.get(f, ())):
            if c in pos and dist[c] == dist[f] + 1:
                x1, y1 = pos[c][0], pos[c][1] + H // 2
                x2, y2 = pos[f][0] + W, pos[f][1] + H // 2
                out.append('<path class="edge" data-a="%s" data-b="%s" d="M%d %d C%d %d %d %d %d %d"/>'
                           % (esc(c), esc(f), x1, y1, x1 - 45, y1, x2 + 45, y2, x2, y2))

    for name, (x, y) in pos.items():
        color = COLORS[min(dist[name], len(COLORS) - 1)]
        out.append('<g class="node" data-name="%s"><title>%s (%s)</title>'
                   '<rect x="%d" y="%d" width="%d" height="%d" rx="5" fill="%s"/>'
                   '<text x="%d" y="%d">%s</text></g>'
                   % (esc(name), esc(name), esc(where(defs, name)), x, y, W, H, color,
                      x + 8, y + 17, esc(short(name))))

    for d, n in extra.items():
        if n:
            out.append('<text class="more" x="%d" y="%d">+ %d more not shown</text>'
                       % (40 + d * (W + GAP_X), 60 + MAX_PER_COL * (H + GAP_Y) + 14, n))
    out.append("</svg>")
    return "\n".join(out)

if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit("usage: python3 tools/graph.py DUMP FUNCTION [OUT.html] [--with-tests]")
    dump, target = sys.argv[1], sys.argv[2]
    out_path = "impact.html"
    if len(sys.argv) > 3 and not sys.argv[3].startswith("--"):
        out_path = sys.argv[3]
    hide_tests = "--with-tests" not in sys.argv

    defs, callers = load(dump)
    if target not in defs:
        close = sorted(n for n in defs if n.endswith("::" + target))
        sys.exit("'%s' not found. Use the full name, for example %s"
                 % (target, close[0] if close else "Class::name"))

    dist = impact(defs, callers, target, hide_tests)
    sub = ("%d functions can be affected, up to %d calls away. %sHover over a function "
           "to highlight its connections." % (len(dist) - 1, MAX_DIST,
                                              "Test files are hidden. " if hide_tests else ""))
    page = (PAGE.replace("__TITLE__", esc(target))
                .replace("__HEADING__", "What breaks if " + esc(target) + " changes?")
                .replace("__SUB__", esc(sub))
                .replace("__SVG__", build_svg(defs, callers, dist)))

    os.makedirs(os.path.dirname(out_path) or ".", exist_ok=True)
    with open(out_path, "w") as f:
        f.write(page)
    print("wrote", out_path, "-", len(dist) - 1, "affected functions")