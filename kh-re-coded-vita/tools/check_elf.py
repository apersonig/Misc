#!/usr/bin/env python3
"""Post-link checks on the Vita ELF. Fails the build on problems that only show on the console.

Self-calls. GCC recognises a loop that computes strlen/memset/memcpy and replaces it with a
call to that function. Compiled inside a function of the same name -- the decomp's MSL
strlen -- the result is a function that jumps to itself: an endless loop at the first use, and
since it replaces the Vita's own strlen, the port freezes before it can log anything. Any
function whose first instruction branches to its own start is reported.

Loose statics. The decomp defines the statics of a "khdays: shared-bss" group weakly in every
file that uses them; on the DS they sit in one block after a base symbol, and some functions
reach them off that base. A name that is still a weak object after the link has no place in the
block: code that uses the name and code that uses the base see two different variables (0.0.9:
OSi_CurrentThreadPtr stayed NULL while OS_InitThread set the block's copy). Such names go in
tools/gen_link_support.py SUBOBJECTS. C++ runtime objects (_Z...) are weak by design, and
data_<address> objects are the DS objects themselves.

Absolute addresses. vita-elf-create does not relocate references to absolute symbols, and the
eboot is loaded elsewhere than its link address: an absolute symbol whose value lies inside
the image is an address the code will get wrong at run time (ld makes --defsym name=sym+off
absolute; 0.0.10's OSi_CurrentThreadPtr). Define such names as labels or `.set` in assembly.

    check_elf.py build/khdays.elf
"""
import json
import os
import re
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BIN = Path(os.environ.get("VITASDK", Path.home() / "vitasdk")) / "bin"
# named after their DS address: the object itself, placed by its module's layout
DS_NAMED = re.compile(r"^data_(?:ov\d+_)?[0-9a-f]{8}$")

# Interior data views created by tools/link_native_sdk.py. If one lands outside its owner,
# the game reads zero-filled .bss instead of tables (the v0.9.0 Tag Mode black screen).
INTERIOR_OWNERS = {
    "gSinFx12Table": ("main", 0x2000),
    "gPanelStateCallbacks": ("ov013", 0x90),
    "gWirelessThemeData": ("ov015", 0xfc),
    "gWirelessSlotStyles": ("ov015", 0x13c),
    "gGroupEntries": ("ov001", 0xc24),
}
INTERIOR_VIEWS = {
    "gPanelEntryStateHandler": "gPanelStateCallbacks",
    "gWirelessThemes": "gWirelessThemeData",
    "data_ov015_0207a40f": "gWirelessSlotStyles",
    "data_ov001_020a0101": "gGroupEntries",
}
SINE_RANGE = (0x02053580, 0x02055580)
SINE_VIEW_COUNT = 11


def read_elf_symbols(elf):
    """name -> (value, size, section index)"""
    out = subprocess.run([str(BIN / "arm-vita-eabi-readelf"), "-sW", elf], capture_output=True,
                         text=True, check=True).stdout
    symbols = {}
    for line in out.splitlines():
        p = line.split()
        if len(p) == 8 and p[0].endswith(":") and p[0][:-1].isdigit():
            try:
                symbols[p[7]] = (int(p[1], 16), int(p[2], 0), p[6])
            except ValueError:
                pass
    return symbols


def read_sections(elf):
    out = subprocess.run([str(BIN / "arm-vita-eabi-readelf"), "-SW", elf], capture_output=True,
                         text=True, check=True).stdout
    sections = {}
    for line in out.splitlines():
        m = re.match(r"\s*\[\s*(\d+)\]\s+(\S+)\s+\S+\s+([0-9a-fA-F]+)\s+[0-9a-fA-F]+\s+([0-9a-fA-F]+)\s", line)
        if m:
            sections[m.group(1)] = (m.group(2), int(m.group(3), 16), int(m.group(4), 16))
    return sections


def check_interior_views(elf):
    """Final ELF: every interior data symbol must be inside its owner at the DS offset."""
    if Path(elf).resolve().parent != (ROOT / "build/native").resolve():
        return []  # diagnostic shell has no game data layout
    layout_path = ROOT / "build/native/gen/layout.json"
    if not layout_path.exists():
        return ["native layout.json is missing; cannot check interior data views"]
    layout = json.loads(layout_path.read_text())["modules"]
    symbols = read_elf_symbols(elf)
    sections = read_sections(elf)
    errors = []

    def inside_view(view, owner):
        if view not in symbols:
            return f"missing interior view symbol {view}"
        if owner not in symbols:
            return f"missing owner symbol {owner}"
        vaddr, _, vndx = symbols[view]
        oaddr, osize, ondx = symbols[owner]
        if vndx != ondx or not vndx.isdigit():
            return f"{view} and {owner} are in different sections"
        section = sections.get(vndx)
        if not section or not (section[1] <= vaddr < section[1] + section[2] and
                               section[1] <= oaddr < section[1] + section[2]):
            return f"{view} or {owner} is outside its allocated section"
        if owner in INTERIOR_OWNERS:
            expected_size = INTERIOR_OWNERS[owner][1]
            if osize != expected_size:
                return f"{owner} has size {osize:#x}, expected {expected_size:#x}"
            if not 0 <= vaddr - oaddr < expected_size:
                return f"{view} is outside {owner}'s {expected_size:#x} bytes"
        elif osize and not 0 <= vaddr - oaddr < osize:
            return f"{view} is outside {owner}'s {osize:#x} bytes"
        return None

    def check_delta(view, owner, delta):
        bad = inside_view(view, owner)
        if bad:
            errors.append(bad)
            return
        actual = symbols[view][0] - symbols[owner][0]
        if actual != delta:
            errors.append(f"{view} is {owner}{actual:+#x}, expected {owner}{delta:+#x}")

    for owner, (module, _) in INTERIOR_OWNERS.items():
        rows = {row["name"]: row["address"] for row in layout[module]["symbols"]}
        if owner not in rows:
            errors.append(f"{owner} is missing from layout module {module}")
    for view, owner in INTERIOR_VIEWS.items():
        module = INTERIOR_OWNERS[owner][0]
        rows = {row["name"]: row["address"] for row in layout[module]["symbols"]}
        if view in rows and owner in rows:
            check_delta(view, owner, rows[view] - rows[owner])
        elif view not in rows:
            errors.append(f"{view} is missing from layout module {module}")

    sine_file = ROOT / "build/decomp/eu/libs/nitro/data/SdkLinkerSymbols.s"
    sine_views = []
    if not sine_file.exists():
        errors.append(f"missing sine-table source {sine_file.relative_to(ROOT)}")
    else:
        sine_views = [(name, int(value, 16)) for name, value in
                      re.findall(r"\.equ (data_[0-9a-f]+), (0x[0-9a-f]+)", sine_file.read_text())
                      if SINE_RANGE[0] <= int(value, 16) < SINE_RANGE[1]]
        if len(sine_views) != SINE_VIEW_COUNT:
            errors.append(f"found {len(sine_views)} sine-table views, expected {SINE_VIEW_COUNT}")
    if "gSinFx12Table" not in symbols:
        errors.append("missing owner symbol gSinFx12Table")
    elif sine_views:
        own_ds = next((row["address"] for row in layout["main"]["symbols"]
                       if row["name"] == "gSinFx12Table"), None)
        if own_ds is None:
            errors.append("gSinFx12Table is missing from layout module main")
        else:
            for name, value in sine_views:
                check_delta(name, "gSinFx12Table", value - own_ds)
    check_delta("kh_recoded_sha1_zeros", "sSha1Padding", 1)
    return errors


def main():
    elf = sys.argv[1]
    out = subprocess.run([str(BIN / "arm-vita-eabi-objdump"), "-d", "--no-show-raw-insn", elf],
                         capture_output=True, text=True, check=True).stdout
    bad, cur, first = [], None, False
    for line in out.splitlines():
        m = re.match(r"^([0-9a-f]+) <([^>]+)>:$", line)
        if m:
            cur, first = m.groups(), True
            continue
        if cur and first and re.match(r"^\s*[0-9a-f]+:", line):
            first = False
            b = re.search(r"\tb(?:\.w|\.n)?\t([0-9a-f]+) <([^>+]+)>", line)
            if b and b.group(1) == cur[0]:
                bad.append(cur[1])
    rc = 0
    if bad:
        print("check_elf: functions that jump to themselves (a loop GCC turned into a call to "
              "the function being defined?):", ", ".join(bad), file=sys.stderr)
        rc = 1
    syms = subprocess.run([str(BIN / "arm-vita-eabi-nm"), elf], capture_output=True, text=True,
                          check=True).stdout
    # Days-specific ending-scene checks remain in reference/days/tools.
    loose = sorted(p[2] for p in (l.split() for l in syms.splitlines())
                   if len(p) == 3 and p[1] in "Vv" and not p[2].startswith("_Z")
                   and not DS_NAMED.match(p[2]))
    if loose:
        print("check_elf: weak objects with no place in a DS block (add them to "
              "gen_link_support.py SUBOBJECTS):", ", ".join(loose), file=sys.stderr)
        rc = 1
    heads = subprocess.run([str(BIN / "arm-vita-eabi-objdump"), "-h", elf], capture_output=True,
                           text=True, check=True).stdout.splitlines()
    ranges = []
    for i, line in enumerate(heads[:-1]):
        p = line.split()
        if len(p) >= 4 and p[0].isdigit() and "ALLOC" in heads[i + 1]:
            ranges.append((int(p[3], 16), int(p[3], 16) + int(p[2], 16)))
    lo, hi = min(a for a, _ in ranges), max(b for _, b in ranges)
    absolute = sorted({p[2] for p in (l.split() for l in syms.splitlines())
                       if len(p) == 3 and p[1] in "Aa" and lo <= int(p[0], 16) < hi})
    if absolute:
        print("check_elf: absolute symbols inside the image (not relocated on the Vita; define "
              "them in assembly):", ", ".join(absolute), file=sys.stderr)
        rc = 1
    interior = check_interior_views(elf)
    if interior:
        print("check_elf: interior data symbols are not placed inside their owners:",
              file=sys.stderr)
        for error in interior:
            print("  " + error, file=sys.stderr)
        rc = 1
    return rc


if __name__ == "__main__":
    sys.exit(main())
