This projects helps a debugger or a developer access source codes in multiple files of a folder. Repomind gives an insight scanning the code as to which function calls or files breaks what when changed.

## Usage

```
cmake -S . -B build && cmake --build build
./build/parse_demo <folder>                  # scan and print a summary
./build/parse_demo <folder> <function>       # what breaks if I change <function>?
./build/parse_demo <folder> --diff           # what do my uncommitted changes affect?
```

## Status

Work in progress. Currently working:

- Parses C++ with tree-sitter and scans a whole folder of `.cpp`/`.h` files
- Extracts function definitions (with file and line range) and function calls
- Builds a reverse call graph (callee -> callers)
- Impact analysis: BFS over callers to find every function affected by a change
- `--diff` mode: `./build/parse_demo <folder> --diff` maps uncommitted git changes to functions and shows what they affect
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

| Group | Functions | Predicted | Confirmed | False alarms | Missed |
|---|---|---|---|---|---|
| Name used by one class | 12 | 26 | 26 | 0 | 0 |
| Name shared by several classes | 8 | 53 | 21 | 32 | 0 |
| All | 20 | 79 | 47 | 32 | 0 |

Precision 59% overall (100% / 40% for unique / shared names). Recall 100%. Raw output: `results/leveldb_batch20.txt`.

**What this shows.** No real caller was missed. All false alarms came from method names shared by several classes (`Add`, `NewIterator`, `DebugString`): for `x->Add()` the tool cannot see the type of `x`, so it links the call to every `Add`. It errs on the side of warning too much, not too little.

**Two cases in detail.** `RecordBackgroundError` (unique name): the tool predicted 5 direct callers and the compiler confirmed all 5. `MemTable::Get` (shared name): the tool predicted 3, only 1 was real (`DBImpl::Get`), and the other two were false alarms because the tool cannot see the type of `x` in `x->Get()`.

**Limits.** One repository, 20 functions, evenly spaced rather than random. Only direct callers can be checked this way. Compiled non-test code only.

## Planned

- Reduce false alarms for shared method names by tracking variable types
- Store the graph in SQLite so large repos don't need re-parsing