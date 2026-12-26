import sys
from collections import defaultdict

def load(path):
    defs = defaultdict(list)      # function name -> list of (file, start, end)
    callers = defaultdict(set)    # callee -> set of callers
    with open(path) as f:
        for line in f:
            parts = line.rstrip("\n").split("\t")
            if parts[0] == "D" and len(parts) == 5:
                defs[parts[1]].append((parts[2], int(parts[3]), int(parts[4])))
            elif parts[0] == "E" and len(parts) == 3:
                callers[parts[1]].add(parts[2])
    return defs, callers

def is_test(defs, name):
    # True if every definition of this function is in a *_test file.
    places = defs.get(name, [])
    return bool(places) and all("_test" in p[0] for p in places)

def direct_callers(defs, callers, name, skip_tests=True):
    result = sorted(callers.get(name, set()))
    if skip_tests:
        result = [c for c in result if not is_test(defs, c)]
    return result

if __name__ == "__main__":
    defs, callers = load(sys.argv[1])
    if len(sys.argv) == 2:
        print("functions:", len(defs))
        print("definitions:", sum(len(v) for v in defs.values()))
        print("callee nodes:", len(callers))
        print("edges:", sum(len(v) for v in callers.values()))
    else:
        for c in direct_callers(defs, callers, sys.argv[2]):
            print(c)