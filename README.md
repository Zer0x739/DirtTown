# Dirt Town – AA (FXAA) Toggle

A tiny, open-source patcher that turns **Dirt Town's FXAA anti-aliasing off** (and back on).
It changes **two bytes** in `dirttown.exe`, keeps a backup, and refuses to touch anything it
doesn't recognise. **Nothing to install** – just a small `.exe` you double-click.

> **Not affiliated with the developers of Dirt Town.** This repository contains no game files.
> Use at your own risk – see [Caveats](#caveats).

> **Heads-up: Windows will probably show a warning when you run the exe** ("Windows protected your PC" /
> "Unknown publisher"). That is because the file is new and **not code-signed** (certificates cost money, and a
> small new tool has no "reputation" yet) – not because anything was detected. It is normal for free hobby
> tools. Click **More info → Run anyway**, or (if the zip was downloaded) right-click the exe →
> *Properties* → tick **Unblock**. If you'd rather not run an unsigned exe: the full source is included, you can
> build it yourself, use the Python version, or edit the two bytes by hand – and every claim here can be
> [verified](#verify-it-yourself) first.

## Why

Dirt Town smooths edges with FXAA, a post-process blur that also softens fine detail and text.
The game has no option to turn it off. This tool adds one.

| | |
|---|---|
| **Before** | *(screenshot – FXAA on)* |
| **After** | *(screenshot – FXAA off)* |

## Quick start

Requirements: Windows (64-bit) and the game. That's it.

1. Close the game.
2. Put `DirtTown_AA_Toggle.exe` next to `dirttown.exe`.
3. Double-click it. Press **1** to disable AA, **2** to enable it again, **Enter** to quit.

Or from a terminal:

```
DirtTown_AA_Toggle.exe status            # show current state, change nothing
DirtTown_AA_Toggle.exe off               # disable AA
DirtTown_AA_Toggle.exe on                # restore the original
DirtTown_AA_Toggle.exe off --dry-run     # show the exact change, write nothing
DirtTown_AA_Toggle.exe off --exe "D:\Games\Dirt Town\dirttown.exe"
```

Each time it disables AA it first saves the untouched exe as `dirttown.exe.aa_backup`.
After a game update Steam restores the original exe – just run it again.
To undo: choose *enable AA*, or copy the backup over the exe, or Steam → *Verify integrity of game files*.

### Windows SmartScreen / antivirus warnings

The exe is new and unsigned (certificates cost money) and it edits another program's file, which is exactly
what heuristics flag. That's a reason to check it, not to trust it blindly – everything here is verifiable
(see [Verify it yourself](#verify-it-yourself)). If you'd rather not run an exe at all, use the Python
version or edit the two bytes by hand; both are described below.

## What it does

Every frame the renderer decides whether the final shader should apply FXAA. In the exe that is one
conditional jump:

```text
140c09c7c  80 BB C0 07 00 00 00   cmp byte ptr [rbx+0x7C0], 0   ; post.fxaa == 0 ?
140c09c83  0F 84 FF 0D 00 00      je  0x140c0aa88               ; -> "FXAA off" path
140c09c89  C5 78 11 C8            vmovups xmm0, xmm9            ; otherwise value 1.0
140c09c8d  3B 83 C4 07 00 00      cmp eax, [rbx+0x7C4]          ; fxaa_detail condition
140c09c93  0F 8C EF 0D 00 00      jl  0x140c0aa88               ; -> "FXAA off" path
```

The patch makes the first branch unconditional:

```text
0F 84 FF 0D 00 00   je  rel32          →   90 E9 FF 0D 00 00   nop ; jmp rel32
```

`je rel32` is 6 bytes. `nop` (1) + `jmp rel32` (5) is also 6 bytes and ends at the same address, so with the
same 4-byte distance it lands on the same target. **Only `0F 84` → `90 E9` changes**; the distance bytes
stay as they are. The FXAA pass still runs, but is told "off" and passes the image through.

Full technical details, hashes, how to verify, and a **manual hex-editor guide** are in
[`README_PATCHER.txt`](README_PATCHER.txt).

## Does it survive game updates?

It finds the code by a **byte signature**, not a fixed offset. Struct offsets and jump distances are
wildcards, so rebuilds that merely shift things around are fine:

```text
80 BB ?? ?? 00 00 00   0F 84 ?? ?? ?? ??   C5 78 11 C8 3B 83 ?? ?? 00 00   0F 8C ?? ?? ?? ??
```

Safety rules:

- exactly **one** match required – zero or several → it refuses and writes nothing;
- a backup of the unpatched exe is written first;
- only those two bytes are rewritten, in place, and the whole file is re-read to verify that;
- it recognises its own patched state, so `on` always restores correctly.

If a future update rewrites that code, the tool says *"Signature not found"* and does nothing.
Please open an issue with the SHA-256 of your `dirttown.exe` (**do not upload the exe**).

## Verify it yourself

1. **Read the source** – [`source/dirttown_aa_toggle.c`](source/dirttown_aa_toggle.c). No network code,
   no process creation, no registry access, no obfuscation. The import table of the exe lists only
   `KERNEL32`, `msvcrt` and one `SHELL32` function (`CommandLineToArgvW`).
2. `off --dry-run` prints the exact bytes it would change.
3. After patching: `fc /b dirttown.exe.aa_backup dirttown.exe` must print exactly two lines:
   ```text
   00C09083: 0F 90
   00C09084: 84 E9
   ```
4. Compare hashes (`Get-FileHash <file> -Algorithm SHA256`):

   | File | SHA-256 |
   |---|---|
   | `dirttown.exe`, tested build, original | `7de2c8575898322ab337147cba25dfff372b83295862123b93fe945a0c8ca140` |
   | same, after `off` | `86686aca3395254e0dd2b429f64df62039579bec017ab37a0c292f8be6a14974` |
   | `DirtTown_AA_Toggle.exe` v1.0 (50,176 bytes) | `d8d8221ae819d95e197f82eb662f435fef1e1b0563815be61d276b46d6a4bf94` |

5. Open the game exe in Ghidra / x64dbg / IDA at `0x140C09C83` and compare with the listing above.
6. Build it yourself (below) and compare.
7. Or skip the program and make the edit by hand – instructions in `README_PATCHER.txt`.

## Building

`source/dirttown_aa_toggle.c` is a single C file with no dependencies. With MinGW-w64
(MSYS2 / w64devkit on Windows, or the cross-compiler on Linux), from the `source` folder:

```
windres version.rc -O coff -o version.o
gcc -std=c99 -O2 -s -static -D__USE_MINGW_ANSI_STDIO=1 -Wl,--no-insert-timestamp -o DirtTown_AA_Toggle.exe dirttown_aa_toggle.c version.o -lshell32
```

(Cross-compiling on Linux: `x86_64-w64-mingw32-windres` / `x86_64-w64-mingw32-gcc`. `version.rc` is optional –
it only adds version info and an `asInvoker` manifest.) With the same compiler version the output is
bit-identical to the published exe; the published one was built with MinGW-w64 GCC 13.

The same logic in Python, for the cautious (3.8+, standard library only):
[`source/dirttown_aa_patch.py`](source/dirttown_aa_patch.py) – `python dirttown_aa_patch.py off`.

To try the logic on any OS: `gcc -std=c99 -O2 -o aa_toggle dirttown_aa_toggle.c && ./aa_toggle status --exe dirttown.exe`.

## Caveats

- Tested by one person on **one build** (hashes above) by looking at the result in-game.
- Dirt Town has online features. **Not tested in multiplayer.** I found no integrity check in the exe,
  but a future update could add one. If you're unsure, don't use a modified exe online.
- It modifies a game file; Steam may restore it on update/verify. That's expected.
- Doesn't improve FPS (the pass still runs, it is just told to pass the image through).
- If the developers add a real AA option, use that instead.

## AI assistance

This mod was created with the help of AI (Claude, by Anthropic). The AI did the heavy lifting of the
reverse-engineering – finding the right bytes in a 32 MB executable, which would otherwise have taken a
very long time – and helped write the tool and the docs. The result was tested in-game by the author.
All the source is here, so you don't have to take anyone's word for any of it.

## License

MIT – see [LICENSE](LICENSE).
