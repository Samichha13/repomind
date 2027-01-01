import html
import json
import os
import sys
from collections import defaultdict

from accuracy import load, is_test

W, H, GAP_X, GAP_Y = 230, 26, 70, 10
MAX_PER_COL = 18
MAX_DIST = 4
COLORS = ["#f4a6a6", "#f9c784", "#f6e58d", "#a8dadc", "#c3d9ee", "#d9d9d9"]
LEGEND = ["Changed function", "Calls it directly (1 call away)", "2 calls away",
          "3 calls away", "4 calls away"]

PAGE = """<!DOCTYPE html>
<html><head><meta charset="utf-8"><title>RepoMind: __TITLE__</title>
<style>
body { font-family: system-ui, sans-serif; margin: 24px; color: #222; }
h1 { font-size: 20px; margin: 0 0 4px; }
p.sub { margin: 0 0 12px; color: #555; }
.legend { display: flex; flex-wrap: wrap; gap: 14px; margin-bottom: 12px; font-size: 13px; }
.legend span { display: inline-flex; align-items: center; gap: 6px; }
.legend i { width: 14px; height: 14px; border: 1px solid #555; border-radius: 3px; display: inline-block; }
.wrap { overflow-x: auto; border: 1px solid #ddd; border-radius: 8px; padding: 8px; }
svg { width: 100%; height: auto; min-width: 900px; }
.edge { fill: none; stroke: #999; stroke-width: 1; opacity: 0.4; marker-end: url(#arr); }
.edge.on { stroke: #d62728; stroke-width: 2; opacity: 1; marker-end: url(#arr-on); }
.node rect { stroke: #555; stroke-width: 0.7; cursor: pointer; }
.node.sel rect { stroke: #000; stroke-width: 2.5; }
.node text { font-size: 12px; font-family: ui-monospace, Menlo, monospace; pointer-events: none; fill: #222; }
.col { font-size: 13px; font-weight: 600; fill: #444; }
.more { font-size: 12px; fill: #777; font-style: italic; }
#info { margin-top: 14px; padding: 12px 16px; border: 1px solid #ddd; border-radius: 8px; font-size: 14px; }
#info h2 { font-size: 15px; margin: 0 0 6px; font-family: ui-monospace, Menlo, monospace; }
#info p { margin: 3px 0; }
</style></head><body>
<h1>__HEADING__</h1>
<p class="sub">__SUB__</p>
<div class="legend">__LEGEND__</div>
<div class="wrap">__SVG__</div>
<div id="info">Click a function to see its file, line range and connections.</div>
<script>
var DATA = __DATA__;
var edges = document.querySelectorAll(".edge");
var nodes = document.querySelectorAll(".node");
function line(label, value) {
  var p = document.createElement("p"), b = document.createElement("b");
  b.textContent = label + ": ";
  p.appendChild(b); p.appendChild(document.createTextNode(value));
  return p;
}
function show(name) {
  var d = DATA[name], info = document.getElementById("info");
  info.textContent = "";
  var h = document.createElement("h2"); h.textContent = name; info.appendChild(h);
  info.appendChild(line("Defined in", d.file ? d.file + ", lines " + d.start + " to " + d.end : "not in the scanned code"));
  info.appendChild(line("Distance from changed function", d.dist === 0 ? "0 (this is the changed function)" : d.dist + " call(s) away"));
  info.appendChild(line("Called by (in this graph)", d.callers.length ? d.callers.join(", ") : "none"));
  info.appendChild(line("Calls (in this graph)", d.calls.length ? d.calls.join(", ") : "none"));
}
nodes.forEach(function (n) {
  var name = n.getAttribute("data-name");
  n.addEventListener("mouseover", function () {
    edges.forEach(function (e) {
      if (e.getAttribute("data-a") === name || e.getAttribute("data-b") === name) e.classList.add("on");
    });
  });
  n.addEventListener("mouseout", function () {
    edges.forEach(function (e) { e.classList.remove("on"); });
  });
  n.addEventListener("click", function () {
    nodes.forEach(function (m) { m.classList.remove("sel"); });
    n.classList.add("sel");
    show(name);
  });
});
</script></body></html>
"""

def esc(s):
    return html.escape(s, quote=True)

def short(name, n=33):
    return name if len(name) <= n else name[: n - 3] + "..."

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

def build_svg(dist, callers):
    cols = defaultdict(list)
    for name, d in dist.items():
        cols[d].append(name)

    pos, extra, rows = {}, {}, 0
    for d in sorted(cols):
        names = sorted(cols[d])
        extra[d] = max(0, len(names) - MAX_PER_COL)
        for i, name in enumerate(names[:MAX_PER_COL]):
            pos[name] = (30 + d * (W + GAP_X), 60 + i * (H + GAP_Y))
        rows = max(rows, min(len(names), MAX_PER_COL) + (1 if extra[d] else 0))

    width = 60 + len(cols) * W + (len(cols) - 1) * GAP_X
    height = 80 + rows * (H + GAP_Y)
    out = ['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d">' % (width, height),
           '<defs>'
           '<marker id="arr" markerWidth="8" markerHeight="8" refX="7" refY="4" orient="auto">'
           '<path d="M0 0 L8 4 L0 8 z" fill="#999"/></marker>'
           '<marker id="arr-on" markerWidth="8" markerHeight="8" refX="7" refY="4" orient="auto">'
           '<path d="M0 0 L8 4 L0 8 z" fill="#d62728"/></marker></defs>']

    for d in sorted(cols):
        label = "changed function" if d == 0 else ("calls it directly" if d == 1 else "%d calls away" % d)
        out.append('<text class="col" x="%d" y="36">%s</text>' % (30 + d * (W + GAP_X), label))

    for f in pos:                      # arrow points from the caller to the function it calls
        for c in sorted(callers.get(f, ())):
            if c in pos and dist[c] == dist[f] + 1:
                x1, y1 = pos[c][0], pos[c][1] + H // 2
                x2, y2 = pos[f][0] + W + 2, pos[f][1] + H // 2
                out.append('<path class="edge" data-a="%s" data-b="%s" d="M%d %d C%d %d %d %d %d %d"/>'
                           % (esc(c), esc(f), x1, y1, x1 - 40, y1, x2 + 40, y2, x2, y2))

    for name, (x, y) in pos.items():
        color = COLORS[min(dist[name], len(COLORS) - 1)]
        out.append('<g class="node" data-name="%s"><title>%s</title>'
                   '<rect x="%d" y="%d" width="%d" height="%d" rx="5" fill="%s"/>'
                   '<text x="%d" y="%d">%s</text></g>'
                   % (esc(name), esc(name), x, y, W, H, color, x + 8, y + 17, esc(short(name))))

    for d, n in extra.items():
        if n:
            out.append('<text class="more" x="%d" y="%d">+ %d more not shown</text>'
                       % (30 + d * (W + GAP_X), 60 + MAX_PER_COL * (H + GAP_Y) + 14, n))
    out.append("</svg>")
    return "\n".join(out), pos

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
    svg, pos = build_svg(dist, callers)

    data = {}
    for name in pos:
        places = defs.get(name)
        data[name] = {
            "file": os.path.basename(places[0][0]) if places else "",
            "start": places[0][1] if places else 0,
            "end": places[0][2] if places else 0,
            "dist": dist[name],
            "callers": sorted(c for c in callers.get(name, ()) if c in dist),
            "calls": sorted(f for f in dist if name in callers.get(f, ())),
        }
    data_js = json.dumps(data).replace("</", "<\\/")

    seen = sorted(set(min(d, 4) for d in dist.values()))
    legend = "".join('<span><i style="background:%s"></i>%s</span>' % (COLORS[d], esc(LEGEND[d]))
                     for d in seen)
    sub = ("About %d functions are potentially affected, up to %d calls away. "
           "An arrow points from a caller to the function it calls, so arrows lead toward "
           "the changed function. A call is a dependency, not proof of breakage. "
           "%sHover to highlight, click for details."
           % (len(dist) - 1, MAX_DIST, "Test files are hidden. " if hide_tests else ""))

    page = (PAGE.replace("__TITLE__", esc(target))
                .replace("__HEADING__", "Potential impact of changing " + esc(target))
                .replace("__SUB__", esc(sub))
                .replace("__LEGEND__", legend)
                .replace("__SVG__", svg)
                .replace("__DATA__", data_js))

    os.makedirs(os.path.dirname(out_path) or ".", exist_ok=True)
    with open(out_path, "w") as f:
        f.write(page)
    print("wrote", out_path, "-", len(dist) - 1, "potentially affected functions")