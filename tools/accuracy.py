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

if __name__ == "__main__":
    defs, callers = load(sys.argv[1])
    print("functions:", len(defs))
    print("definitions:", sum(len(v) for v in defs.values()))
    print("callee nodes:", len(callers))
    print("edges:", sum(len(v) for v in callers.values()))