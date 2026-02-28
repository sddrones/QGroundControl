#!/usr/bin/env python3
"""
Add explicit #include "moc_HeaderName.cpp" to .cc files that implement a Q_OBJECT header.
This moves MOC output out of mocs_compilation.cpp, avoiding MinGW COFF "too many sections" limit.
Run from repo root: python tools/add_explicit_moc_includes.py
"""
from pathlib import Path
import re


def has_q_object(path: Path) -> bool:
    try:
        return "Q_OBJECT" in path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return False


def already_has_moc_include(content: str, base: str) -> bool:
    # Already has this header's moc or any moc include
    if f'moc_{base}.cpp' in content or f'moc_{base}.h' in content:
        return True
    if re.search(r'#include\s*["\'].*moc_.*\.cpp["\']', content):
        # Could be another header's moc; we still add ours if ours isn't there
        return f'moc_{base}.cpp' in content
    return False


def add_moc_include(content: str, base: str) -> str:
    line = f'#include "moc_{base}.cpp"\n'
    if content.endswith("\n"):
        return content + line
    return content + "\n" + line


def main() -> None:
    repo = Path(__file__).resolve().parent.parent
    src_dirs = [repo / "src", repo / "test"]
    added = 0
    skipped = 0
    for src_dir in src_dirs:
        if not src_dir.is_dir():
            continue
        for h in src_dir.rglob("*.h"):
            if not has_q_object(h):
                continue
            base = h.stem
            cc = h.with_suffix(".cc")
            if not cc.is_file():
                skipped += 1
                continue
            text = cc.read_text(encoding="utf-8", errors="replace")
            if already_has_moc_include(text, base):
                skipped += 1
                continue
            new_text = add_moc_include(text, base)
            cc.write_text(new_text, encoding="utf-8")
            added += 1
            print(cc.relative_to(repo))
    print(f"Added moc include to {added} files, skipped {skipped}.")


if __name__ == "__main__":
    main()
