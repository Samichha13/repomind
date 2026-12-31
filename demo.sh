#!/bin/bash
# Usage: ./demo.sh [path-to-leveldb]
LDB=${1:-$HOME/projects/leveldb}
TOOL=./build/repomind
trap 'git -C "$LDB" restore db/db_impl.cc' EXIT   # always undo the demo edit

echo "== 1. Scan a real codebase (LevelDB) =="
time $TOOL "$LDB/db"

echo; echo "== 2. What breaks if I change this function? =="
$TOOL "$LDB/db" DBImpl::RecordBackgroundError | head -12

echo; echo "== 3. I edited a line. What does it affect? =="
sed -i '1130i // demo edit' "$LDB/db/db_impl.cc"
$TOOL "$LDB/db" --diff | head -15