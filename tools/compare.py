import os
import sys

from accuracy import load, direct_callers
from compile_errors import break_and_compile

def owner(defs, file, line):
    # Which function contains this line? If functions nest, take the smallest.
    best = None
    for name, places in defs.items():
        for path, start, end in places:
            if os.path.basename(path) == file and start <= line <= end:
                size = end - start
                if best is None or size < best[0]:
                    best = (size, name)
    return best[1] if best else None

if __name__ == "__main__":
    dump, repo, header, full = sys.argv[1:5]
    bare = full.split("::")[-1]          # "DBImpl::Foo" -> "Foo"

    defs, callers = load(dump)
    predicted = set(direct_callers(defs, callers, full))

    errors = break_and_compile(repo, header, bare)
    actual = set()
    for file, line in errors:
        o = owner(defs, file, line)
        if o and o != full:              # ignore the renamed function itself
            actual.add(o)

    confirmed = predicted & actual
    false_alarms = predicted - actual
    missed = actual - predicted

    print(f"function:      {full}")
    print(f"predicted:     {len(predicted)}")
    print(f"confirmed:     {len(confirmed)}")
    print(f"false alarms:  {len(false_alarms)}  {sorted(false_alarms)}")
    print(f"missed:        {len(missed)}  {sorted(missed)}")