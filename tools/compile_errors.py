import re
import subprocess
import sys

def run(cmd, cwd):
    return subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)

def break_and_compile(repo, header, old):
    # Refuse to run if the repo has unsaved changes, so we never mix them up.
    status = run(["git", "status", "--porcelain"], repo).stdout.strip()
    if status:
        sys.exit("repo has uncommitted changes, stopping:\n" + status)

    path = f"{repo}/{header}"
    with open(path) as f:
        text = f.read()

    # Rename the first place where `old(` appears as a declaration.
    pattern = re.compile(r"(?<![\w.>:])" + re.escape(old) + r"\(")
    new_text, n = pattern.subn(old + "X(", text, count=1)
    if n == 0:
        sys.exit(f"could not find {old}( in {header}")

    try:
        with open(path, "w") as f:
            f.write(new_text)
        result = run(["cmake", "--build", "build", "-j4", "--", "-k"], repo)
    finally:
        run(["git", "restore", header], repo)   # always undo the rename

    errors = set()
    for line in (result.stdout + result.stderr).splitlines():
        m = re.search(r"([^\s/]+):(\d+):\d+: error:", line)
        if m:
            errors.add((m.group(1), int(m.group(2))))
    return sorted(errors)

if __name__ == "__main__":
    repo, header, name = sys.argv[1], sys.argv[2], sys.argv[3]
    errs = break_and_compile(repo, header, name)
    print(len(errs), "errors")
    for file, line in errs:
        print(f"{file}:{line}")