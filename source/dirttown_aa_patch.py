#!/usr/bin/env python3
"""
Dirt Town - AA (FXAA) toggle
============================

Turns the game's FXAA post-process anti-aliasing off (or back on) by changing
2 bytes in dirttown.exe.

    python dirttown_aa_patch.py            interactive menu (also what a double-click does)
    python dirttown_aa_patch.py status     show current state, change nothing
    python dirttown_aa_patch.py off        disable AA
    python dirttown_aa_patch.py on         restore the original behaviour
    python dirttown_aa_patch.py off --dry-run     show what would change, write nothing

    Optional:  --exe "D:\\Games\\Dirt Town\\dirttown.exe"   (default: dirttown.exe next to
               this script, or in the current directory)

What it does, in one paragraph
------------------------------
The renderer checks a boolean ("post.fxaa") every frame and, depending on it,
tells the FXAA shader to be on or off. In the exe that check is one conditional
jump:   cmp byte [rbx+0x7C0],0 ; je <fxaa-off path>
This tool turns that `je` into `nop ; jmp` to the same target, so the "off" path
is always taken:      0F 84 <rel32>   ->   90 E9 <rel32>      (2 bytes changed)
Nothing else is touched.

The code is located by a byte *signature*, not by a fixed file offset, so it keeps
working after game updates as long as that piece of code is not rewritten. If the
signature is not found (or is found more than once) the tool refuses to write
anything. See README_PATCHER.txt for the full technical description and for how
to do the same edit by hand in a hex editor.

No network access, no dependencies (standard library only). Read the source:
it is one screen of logic.
"""

import argparse
import hashlib
import os
import re
import shutil
import sys
import tempfile

# --------------------------------------------------------------------------- #
# The signature
#
#   80 BB ?? ?? 00 00 00      cmp  byte ptr [rbx+disp32], 0      <- "is post.fxaa on?"
#   0F 84 ?? ?? ?? ??         je   rel32                         <- THE BRANCH WE CHANGE
#   C5 78 11 C8               vmovups xmm0, xmm9
#   3B 83 ?? ?? 00 00         cmp  eax, [rbx+disp32]             <- fxaa_detail check
#   0F 8C ?? ?? ?? ??         jl   rel32
#
# `.` = "any byte". The two displacements and the two jump distances are
# wildcards so the signature survives builds where struct offsets / code
# layout shift. Everything else must match exactly.
# --------------------------------------------------------------------------- #
_HEAD = rb"(\x80\xBB..\x00\x00\x00)"
_TAIL = rb"(\xC5\x78\x11\xC8\x3B\x83..\x00\x00\x0F\x8C....)"

ORIGINAL = re.compile(_HEAD + rb"(\x0F\x84....)" + _TAIL, re.DOTALL)    # je  rel32
PATCHED = re.compile(_HEAD + rb"(\x90\xE9....)" + _TAIL, re.DOTALL)     # nop ; jmp rel32   (this tool)
PATCHED_V1 = re.compile(_HEAD + rb"(\xE9....\x90)" + _TAIL, re.DOTALL)  # jmp rel32 ; nop   (earlier 5-byte variant)

BACKUP_SUFFIX = ".aa_backup"


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def find_exe(cli_path):
    if cli_path:
        return cli_path
    here = os.path.dirname(os.path.abspath(__file__))
    for cand in (os.path.join(here, "dirttown.exe"), os.path.join(os.getcwd(), "dirttown.exe")):
        if os.path.isfile(cand):
            return cand
    return os.path.join(here, "dirttown.exe")


def locate(data):
    """Return (state, offset_of_the_branch_instruction, kind) or raise ValueError.
    state: 'on' (original) | 'off' (patched); kind: 'orig' | 'v2' | 'v1'."""
    if data[:2] != b"MZ":
        raise ValueError("This does not look like a Windows executable.")
    hits = []
    for kind, rx in (("orig", ORIGINAL), ("v2", PATCHED), ("v1", PATCHED_V1)):
        hits += [(kind, m.start(2)) for m in rx.finditer(data)]
    if len(hits) != 1:
        raise ValueError(
            "Signature %s (%d matches, expected exactly 1). The game has probably been updated "
            "in a way this tool does not know about. Nothing was changed."
            % ("not found" if not hits else "is ambiguous", len(hits))
        )
    kind, off = hits[0]
    return ("on" if kind == "orig" else "off"), off, kind


def i32(b):
    return int.from_bytes(b, "little", signed=True)


def to_i32(v):
    if not -2**31 <= v < 2**31:
        raise ValueError("Jump distance out of range; refusing to patch.")
    return v.to_bytes(4, "little", signed=True)


def make_patched(data, off):
    # je rel32 = 0F 84 <rel32>   (6 bytes, ends at off+6)
    # nop;jmp  = 90 E9 <rel32>   (jmp starts at off+1, is 5 bytes, so it also ends at off+6)
    # Same end address + same rel32 => same jump target. Only the first two bytes change.
    return b"\x90\xE9" + data[off + 2:off + 6]


def make_original(data, off, kind):
    if kind == "v2":
        return b"\x0F\x84" + data[off + 2:off + 6]
    rel = i32(data[off + 1:off + 5])          # v1: E9 <rel32> 90, jmp ends 1 byte earlier
    return b"\x0F\x84" + to_i32(rel - 1)


def atomic_write(path, data):
    """Write to a temp file in the same folder, then replace (no half-written exe)."""
    folder = os.path.dirname(os.path.abspath(path))
    fd, tmp = tempfile.mkstemp(prefix=".aa_tmp_", dir=folder)
    try:
        with os.fdopen(fd, "wb") as f:
            f.write(data)
        try:
            shutil.copymode(path, tmp)
        except OSError:
            pass
        os.replace(tmp, path)
    finally:
        if os.path.exists(tmp):
            try:
                os.remove(tmp)
            except OSError:
                pass


def hexdump(b):
    return " ".join("%02X" % x for x in b)


def run(mode, path, dry_run):
    if not os.path.isfile(path):
        print("File not found: %s" % path)
        print("Put this script next to dirttown.exe or pass --exe \"<path>\".")
        return 1
    with open(path, "rb") as f:
        data = f.read()
    try:
        state, off, kind = locate(data)
    except ValueError as e:
        print("ERROR: %s" % e)
        return 2

    print("File      : %s" % path)
    print("SHA-256   : %s" % sha256(data))
    print("Signature : found once, branch instruction at file offset 0x%X" % off)
    print("State     : AA is %s" % ("ENABLED (original)" if state == "on" else "DISABLED (patched)"))

    if mode == "status":
        return 0

    want = "off" if mode == "off" else "on"
    if (want == "off") == (state == "off"):
        print("Nothing to do - already %s." % ("disabled" if want == "off" else "enabled"))
        return 0

    old = data[off:off + 6]
    new = make_patched(data, off) if want == "off" else make_original(data, off, kind)
    print("Change    : %s  ->  %s" % (hexdump(old), hexdump(new)))
    if dry_run:
        print("Dry run: nothing written.")
        return 0

    # The file we are looking at is, by definition, the unpatched original when we
    # disable AA, so (re)create the backup from it. This keeps the backup matching the
    # current game version even after updates.
    backup = path + BACKUP_SUFFIX
    if want == "off":
        try:
            with open(backup, "wb") as f:
                f.write(data)
            print("Backup    : %s" % backup)
        except OSError as e:
            print("ERROR: could not create backup (%s). Nothing was changed." % e)
            return 3

    new_data = bytearray(data)
    new_data[off:off + 6] = new
    new_data = bytes(new_data)
    try:
        atomic_write(path, new_data)
    except PermissionError:
        print("ERROR: permission denied. Close the game (and Steam's launcher for it) and try again;")
        print("       if the game is in Program Files, run this from an administrator prompt.")
        return 3
    except OSError as e:
        print("ERROR: could not write the file (%s). Nothing was changed." % e)
        return 3

    # Re-read and verify.
    with open(path, "rb") as f:
        check = f.read()
    try:
        state2, _, _ = locate(check)
    except ValueError:
        state2 = None
    only_branch_changed = (
        len(check) == len(data) and check[:off] == data[:off] and check[off + 6:] == data[off + 6:]
    )
    if state2 != want or not only_branch_changed:
        print("ERROR: verification failed. Restore from the backup: %s" % backup)
        return 4
    print("New SHA-256: %s" % sha256(check))
    print("Done. AA is now %s." % ("DISABLED" if want == "off" else "ENABLED (original restored)"))
    return 0


def menu(path):
    code = run("status", path, False)
    if code != 0:
        return code
    print()
    print("  [1] Disable AA     [2] Enable AA (restore)     [Enter] Quit")
    try:
        choice = input("> ").strip()
    except EOFError:
        return 0
    print()
    if choice == "1":
        return run("off", path, False)
    if choice == "2":
        return run("on", path, False)
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description="Dirt Town AA (FXAA) toggle")
    ap.add_argument("mode", nargs="?", choices=("status", "off", "on"))
    ap.add_argument("--exe", help="path to dirttown.exe")
    ap.add_argument("--dry-run", action="store_true", help="show the change, write nothing")
    args = ap.parse_args(argv)
    path = find_exe(args.exe)

    interactive = args.mode is None
    code = menu(path) if interactive else run(args.mode, path, args.dry_run)
    if interactive and os.name == "nt":
        try:
            input("\nPress Enter to close...")
        except EOFError:
            pass
    return code


if __name__ == "__main__":
    sys.exit(main())
