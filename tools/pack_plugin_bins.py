#!/usr/bin/env python3
"""Embed compiled plugin binaries for /System/Bin from NAME=PATH arguments."""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def main(argv):
    if len(argv) < 3:
        sys.exit("usage: pack_plugin_bins.py OUT.c NAME=PATH [NAME=PATH ...]")
    out = Path(argv[1])
    entries = []
    for arg in argv[2:]:
        if "=" not in arg:
            sys.exit(f"expected NAME=PATH, got {arg}")
        name, spec = arg.split("=", 1)
        path = Path(spec)
        if not path.is_absolute():
            path = ROOT / path
        if not path.is_file():
            sys.exit(f"plugin binary not found: {path}")
        entries.append((name, path.resolve()))

    tmp = out.with_suffix(out.suffix + ".tmp")
    tmp.parent.mkdir(parents=True, exist_ok=True)
    with tmp.open("w", encoding="ascii") as f:
        f.write('#include "sysinfo.h"\n')
        for i, (name, path) in enumerate(entries):
            data = path.read_bytes()
            f.write(f"static const unsigned char shark_bin_{i}_data[] __attribute__((aligned(4))) =\n")
            for pos in range(0, len(data), 48):
                f.write('"' + "".join("\\x%02x" % b for b in data[pos:pos + 48]) + '"\n')
            f.write(";\n")
        f.write("const sysinfo_plugin_bin_t sysinfo_plugin_bins[] = {\n")
        for i, (name, path) in enumerate(entries):
            escaped = name.replace("\\", "\\\\").replace('"', '\\"')
            f.write(f'    {{"{escaped}", {path.stat().st_size}, shark_bin_{i}_data}},\n')
        if not entries:
            f.write("    {0, 0, 0},\n")
        f.write("};\n")
        f.write(f"const int sysinfo_plugin_bin_count = {len(entries)};\n")
    text = tmp.read_text(encoding="ascii")
    if not out.exists() or out.read_text(encoding="ascii") != text:
        tmp.replace(out)
    else:
        tmp.unlink()
    print(f"Embedded {len(entries)} plugin binary/binaries in {out}")


if __name__ == "__main__":
    main(sys.argv)
