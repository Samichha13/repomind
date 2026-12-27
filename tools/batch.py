import os
import re
import sys
from collections import defaultdict

from accuracy import load, direct_callers
from compile_errors import break_and_compile
from compare import owner

def candidates(defs, callers, repo):
    # Functions we can test fairly: a class method, defined once, in a
    # non-test .cc file whose matching .h declares it exactly once.
    bare_count = defaultdict(int)
    for name in defs:
        bare_count[name.split("::")[-1]] += 1

    out = []
    for name in sorted(defs):
        places = defs[name]
        if "::" not in name or len(places) != 1:
            continue
        path = places[0][0]
        if "_test" in path or not path.endswith(".cc"):
            continue
        header = path[:-3] + ".h"
        if not os.path.exists(header):
            continue

        bare = name.split("::")[-1]
        cls = name.rsplit("::", 1)[0].split("::")[-1]
        if bare == cls or bare.startswith(("~", "operator")):
            continue                       # skip constructors, destructors, operators

        with open(header) as f:
            text = f.read()
        pattern = re.compile(r"(?<![\w.>:])" + re.escape(bare) + r"\(")
        if len(pattern.findall(text)) != 1:
            continue                       # ambiguous rename, skip
        m = pattern.search(text)
        line_start = text.rfind("\n", 0, m.start()) + 1
        stmt_end = text.find(";", m.start())
        if stmt_end == -1:
            continue
        stmt = text[line_start:stmt_end]
        if "override" in stmt or "virtual" in stmt:
            continue                       # a rename can't judge virtual calls
        if not direct_callers(defs, callers, name):
            continue                       # nothing to score
        out.append((name, bare, os.path.relpath(header, repo), bare_count[bare] > 1))
    return out

if __name__ == "__main__":
    dump, repo, n = sys.argv[1], os.path.abspath(sys.argv[2]), int(sys.argv[3])
    defs, callers = load(dump)

    cands = candidates(defs, callers, repo)
    step = max(1, len(cands) // n)
    sample = cands[::step][:n]
    print(f"{len(cands)} usable functions, testing {len(sample)}\n")

    # shared-name? -> [predicted, confirmed, false alarms, missed]
    totals = {True: [0, 0, 0, 0], False: [0, 0, 0, 0]}

    for full, bare, header, shared in sample:
        predicted = set(direct_callers(defs, callers, full))
        try:
            errors = break_and_compile(repo, header, bare)
        except SystemExit as e:
            print(f"SKIP {full}: {e}")
            continue
        if not errors:
            print(f"SKIP {full}: compiler reported no errors")
            continue

        actual = set()
        for file, line in errors:
            o = owner(defs, file, line)
            if o and o != full:
                actual.add(o)

        c = len(predicted & actual)
        f = len(predicted - actual)
        m = len(actual - predicted)
        t = totals[shared]
        t[0] += len(predicted); t[1] += c; t[2] += f; t[3] += m
        tag = "shared" if shared else "unique"
        print(f"{full:45} [{tag}] predicted {len(predicted)}, "
              f"confirmed {c}, false alarms {f}, missed {m}")

    print()
    for shared, label in ((False, "unique names"), (True, "shared names")):
        p, c, f, m = totals[shared]
        if p + m == 0:
            continue
        precision = f"{100 * c / p:.0f}%" if p else "n/a"
        recall = f"{100 * c / (c + m):.0f}%" if c + m else "n/a"
        print(f"{label}: predicted {p}, confirmed {c}, false alarms {f}, missed {m}"
              f"  (precision {precision}, recall {recall})")