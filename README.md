This projects helps a debugger or a developer access source codes in multiple files of a folder. Repomind gives an insight scanning the code as to which function calls or files breaks what when changed.

## Usage

```
cmake -S . -B build && cmake --build build
./build/repomind <folder>                  
./build/repomind <folder> <function>       # what breaks if I change <function>?
./build/repomind <folder> --diff           # what do my uncommitted changes affect?
## Demo

`./demo.sh` runs a three-part demo on LevelDB: scan, "what breaks if I change X?", and `--diff` on a live edit.

![Potential impact of changing DBImpl::RecordBackgroundError](docs/impact.png)

Generate your own: `./build/repomind <folder> --dump > dump.txt`, then
`python3 tools/graph.py dump.txt <Class::function> out.html`.
```

## Status

Work in progress. Currently working:

- Parses C++ with tree-sitter and scans a whole folder of `.cpp`/`.h` files
- Extracts function definitions (with file and line range) and function calls
- Builds a reverse call graph (callee -> callers)
- Impact analysis: BFS over callers to find every function affected by a change
- `--diff` mode: `./build/repomind <folder> --diff` maps uncommitted git changes to functions and shows what they affect
- Handles member calls (`obj.f()`), namespace calls (`ns::f()`) and template calls (`f<int>()`)

## First real-world test: fmt

| Measure | Result |
|---|---|
| Files scanned | 16 |
| Functions found | 1,435 |
| Call edges found | 1,868 |
| Scan time | about 1.2 s |

Example: changing `report_error` can affect 237 functions.

### How the results changed as the tool improved

| Version | Graph nodes are | `report_error` affects |
|---|---|---|
| Plain calls only | function names | 56 |
| + member, namespace and template calls | function names | 189 |
| + class-qualified functions | individual functions | 237 |

The last row is not a worse result than the second. Names that used to be merged into one node are now counted separately, so the total goes up while the answer becomes more precise.

## Known limitations

- tree-sitter reads syntax only, so it has no type information. Functions that share a name (for example `on_arg_id`, which has 6 definitions in fmt) can only be told apart by class, not by the type of the object being called.
- Calls through objects (`x->foo()`) are handled, but the tool cannot see the type of `x`, so it links the call to every method named `foo`. This is the source of all false alarms in the accuracy check below.
- Calls through function pointers and virtual dispatch are not resolved.
- Macros (`FMT_ASSERT`) and casts (`unsigned(x)`) can show up as function calls.

## Accuracy check (LevelDB)

**Method.** For a function F, the script renames F's declaration, compiles LevelDB with `-k` (keep going after errors), maps each compiler error to the function containing that line, and compares that set with the tool's direct callers of F. Then it restores the file.

**Sample.** 20 class methods, taken at even spacing from 75 testable functions in `db/`. Excluded: tests (not compiled), constructors, destructors, operators, and `virtual`/`override` functions (renaming an override breaks the whole class, so it cannot isolate the callers).

**Before and after type tracking.** The first version linked `x->Add()` to every method named `Add`. The second records how variables, parameters and class fields were declared (`MemTable* mem`), so `mem->Add()` links only to `MemTable::Add`. If the type cannot be determined (for example `auto`), it falls back to linking every match.

| Group | Predicted | Confirmed | False alarms | Missed | Precision |
|---|---|---|---|---|---|
| Unique names (12 functions), both versions | 26 | 26 | 0 | 0 | 100% |
| Shared names (8 functions), name-only | 53 | 21 | 32 | 0 | 40% |
| Shared names (8 functions), with type tracking | 38 | 21 | 17 | 0 | 55% |
| All 20, with type tracking | 64 | 47 | 17 | 0 | 73% |

Recall is 100% in every row. Raw output: `results/leveldb_batch20.txt` (name-only) and `results/leveldb_batch20_typed.txt` (with type tracking).

**What this shows.** No real caller was missed. Type tracking removed 15 of the 32 false alarms. The rest come from receivers whose type the tool cannot determine from a simple declaration.

**Limits.** One repository, 20 functions, evenly spaced rather than random. The type-tracking fix was designed after seeing the first results, so its gain on the same 20 functions is probably optimistic. Only direct callers can be checked this way. Compiled non-test code only.

## Known limitations

- tree-sitter reads syntax only, so there is no real type checker. Types are taken from simple declarations; `auto`, function return values and template types are not resolved.
- Calls through function pointers and virtual dispatch are not resolved.
- Macros (`FMT_ASSERT`) and casts (`unsigned(x)`) can show up as function calls.

## Planned

- Look at the remaining false alarms and resolve more receiver types
- Store the graph in SQLite so large repos don't need re-parsing