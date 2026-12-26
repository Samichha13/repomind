# repomind
This project helps a debugger or a developer access source codes in multiple files of a folder. Repomind gives an insight scanning the code as to which function calls or files breaks what when changed.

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

Example: changing `report_error` can affect 56 functions, up to 6 call-hops away.

### How the results changed as the tool improved

| Version | Graph nodes are | `report_error` affects |
|---|---|---|
| Plain calls only | function names | 56 |
| + member, namespace and template calls | function names | 189 |
| + class-qualified functions | individual functions | 237 |

The last row is not a worse result than the second. Names that used to be
merged into one node are now counted separately, so the total goes up while
the answer becomes more precise.

## Known limitations

- tree-sitter reads syntax only, so functions that share a name (for example
  `on_arg_id`, which has 6 definitions in fmt) are merged into one graph node.
  Impact results are an over-approximation for those names.
- Macros (`FMT_ASSERT`) and casts (`unsigned(x)`) can show up as function calls.
- Calls through objects (`x.foo()`) and namespaces (`ns::f()`) are not handled yet.

## Planned

- `--diff` mode: map `git diff` changes to functions and show what they affect
- Store the graph in SQLite
- Measure accuracy against compiler ground truth

## Accuracy check (LevelDB)

Method: rename a function, compile with `-k`, and compare the compiler's
errors with the tool's `distance 1` callers. Only files that were actually
compiled are counted; tests were not built, so test callers are excluded.

| Function | Predicted | Confirmed | False alarms | Missed |
|---|---|---|---|---|
| `RecordBackgroundError` | 5 | 5 | 0 | 0 |
| `MemTable::Get` | 3 | 1 | 2 | 0 |

Finding: no real caller was missed, but names shared by several classes
(`Get`) produce false alarms, because the tool cannot see object types.
Two tests is a small sample.