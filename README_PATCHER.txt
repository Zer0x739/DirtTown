=====================================================================
 DIRT TOWN - AA (FXAA) TOGGLE  v1.0                    technical readme
=====================================================================

  HEADS-UP: Windows will probably warn you when you run the exe
  ("Windows protected your PC" / "Unknown publisher"). The file is new
  and NOT code-signed (certificates cost money; a small new tool has no
  "reputation" with SmartScreen yet). That is normal for free hobby
  tools and does not mean anything was detected. To run it: "More
  info" > "Run anyway" (or right-click the exe > Properties > tick
  "Unblock"). Not comfortable with an unsigned exe? The source is
  included, you can build it yourself, use the Python version, or edit
  the two bytes by hand - see sections 4, 5, 7 and 8.

A tiny patcher that turns the game's FXAA anti-aliasing off (and back
on). It changes TWO BYTES in dirttown.exe. This document explains
exactly which bytes, why, how you can verify every claim yourself, and
how to do the same edit by hand without running my program at all.

It contains no game files, does not touch data.pack, does not run in
the background, does not use the network and needs nothing installed.
The full source code is in the "source" folder.


---------------------------------------------------------------------
 1. WHAT IT DOES - AND WHAT IT DOESN'T
---------------------------------------------------------------------

  * Disables the FXAA post-process pass the renderer applies as the
    last step of the frame. Edges become sharp and jagged again.
  * FXAA is the only anti-aliasing I found: the exe has a "post.fxaa"
    setting and an "fxaa" shader, and no MSAA/TAA/DLSS-style settings
    or shader names. (The engine's graphics library supports MSAA in
    general, so I can't prove no render target uses it, but the game
    exposes nothing like it.) In my tests the image comes out
    un-smoothed.
  * It does NOT change graphics quality settings, the in-game "Render
    scale" option (which affects how smooth the image looks too),
    shaders, textures or any file other than dirttown.exe.
  * Do not expect a framerate gain. The FXAA pass still runs; it is
    just told to leave the image alone. FXAA is a cheap pass anyway.

The patch is reversible: the tool keeps a backup of your exe, and
"on" restores the original bytes exactly (byte-for-byte identical, I
checked the SHA-256).


---------------------------------------------------------------------
 2. HOW TO USE IT
---------------------------------------------------------------------

Requirements: Windows (64-bit) and the game. Nothing else.

  1. Close the game.
  2. Put DirtTown_AA_Toggle.exe into the game folder, next to
     dirttown.exe.
  3. Double-click it. A small window shows the current state; press
     1 to disable AA, 2 to enable it again, Enter to quit.

Command line (optional):

     DirtTown_AA_Toggle.exe status      show state, change nothing
     DirtTown_AA_Toggle.exe off         disable AA
     DirtTown_AA_Toggle.exe on          restore the original
     DirtTown_AA_Toggle.exe off --dry-run    show the change, write nothing
     DirtTown_AA_Toggle.exe off --exe "D:\Games\Dirt Town\dirttown.exe"

Every time it disables AA it first saves the untouched exe as
dirttown.exe.aa_backup (replacing an older backup, so the backup
always matches your current game version). It then overwrites only the
two bytes, re-reads the file and confirms that nothing else changed.

After a game update Steam puts the original exe back. Just run it
again. If the game was changed so much that the code is no longer
recognised, the tool says so and writes NOTHING.

To undo everything, any one of these works:
  - run it and choose "enable AA" (or: DirtTown_AA_Toggle.exe on)
  - copy dirttown.exe.aa_backup over dirttown.exe
  - Steam > Dirt Town > Properties > Installed Files > Verify integrity

"Windows protected your PC" / antivirus warnings: see section 7.

Prefer not to run an .exe from a stranger? Good instinct. Use the
Python script in source\dirttown_aa_patch.py (same logic, readable in
a minute, needs Python 3.8+), build the exe yourself (section 8), or
edit the two bytes by hand (section 5).


---------------------------------------------------------------------
 3. EXACTLY WHAT IS CHANGED
---------------------------------------------------------------------

Every frame the renderer fills a block of post-processing parameters
for the final shader (exposure, bloom threshold, bloom strength,
vignette, ...). Right after those it decides whether FXAA is on:

  - it checks a boolean setting, "post.fxaa" (a dial the developers
    have in their own look.toml; release builds do not expose it);
  - if it is false, the "FXAA enabled" value passed to the shader is
    0.0; otherwise it is 1.0 (subject to a second condition related
    to the "fxaa_detail" setting, which can only ever turn FXAA OFF).

In machine code (x86-64) that is this, from the build I analysed
(addresses are virtual addresses; image base 0x140000000):

  BEFORE (original)
  140c09c7c  80 BB C0 07 00 00 00   cmp  byte ptr [rbx+0x7C0], 0   ; post.fxaa == 0 ?
  140c09c83  0F 84 FF 0D 00 00      je   0x140c0aa88               ; yes -> "FXAA off" path
  140c09c89  C5 78 11 C8            vmovups xmm0, xmm9             ; no  -> value 1.0
  140c09c8d  3B 83 C4 07 00 00      cmp  eax, [rbx+0x7C4]          ; fxaa_detail condition
  140c09c93  0F 8C EF 0D 00 00      jl   0x140c0aa88               ;   fails -> "FXAA off" path

  AFTER (patched)
  140c09c7c  80 BB C0 07 00 00 00   cmp  byte ptr [rbx+0x7C0], 0
  140c09c83  90                     nop
  140c09c84  E9 FF 0D 00 00         jmp  0x140c0aa88               ; ALWAYS "FXAA off" path
  140c09c89  C5 78 11 C8            vmovups xmm0, xmm9
  ... (unchanged)

The change is 0F 84  ->  90 E9 at file offset 0xC09083 in the build I
tested. The 4-byte jump distance (FF 0D 00 00) is not touched: "je
rel32" and "nop; jmp rel32" both end at the same address (je is 6
bytes; nop is 1 byte plus jmp's 5), so they land on the same target.

Nothing else in the file differs. You can prove it, see section 4.

Mapping between file offset and address, for this build:
  file offset = virtual address - 0x140000C00
  (.text section: virtual address 0x1000, raw offset 0x400, image base
   0x140000000)


---------------------------------------------------------------------
 4. HOW TO VERIFY IT YOURSELF  (from easiest to most thorough)
---------------------------------------------------------------------

 a) Read the source. source\dirttown_aa_toggle.c is the program (about
    500 lines, of which the SHA-256 routine and Windows path handling
    are most of the bulk; the actual logic is "locate" and "run").
    There is no network code, no process creation, no registry access
    and no obfuscation. The Python version, source\dirttown_aa_patch.py,
    does the same in a more readable form.

 b) Look at what the exe is allowed to call. Its import table (use
    "dumpbin /imports", PE-bear, or any PE viewer) lists only:
      KERNEL32  - console code page, command line, UTF-8 path
                  conversion, module path, locks, memory basics
      msvcrt    - C runtime: file open/read/write/seek, printf,
                  malloc, string/memory functions
      SHELL32   - one function, CommandLineToArgvW (parse arguments)
    No ws2_32/wininet/winhttp (network), no CreateProcess/ShellExecute
    (running other programs), no advapi32 (registry).

 c) Dry run. "DirtTown_AA_Toggle.exe off --dry-run" prints the exact
    bytes it would replace and writes nothing.

 d) Diff the files. After patching, in a Command Prompt:

        fc /b dirttown.exe.aa_backup dirttown.exe

    The output must be exactly two lines for the build I tested:

        00C09083: 0F 90
        00C09084: 84 E9

    (Offsets can differ on another game build; the shape - exactly two
    adjacent bytes, 0F 84 -> 90 E9 - must not.)

 e) Check hashes. In PowerShell:

        Get-FileHash dirttown.exe -Algorithm SHA256

    Game build I tested (original, unpatched):
        size    32,428,544 bytes
        SHA-256 7de2c8575898322ab337147cba25dfff372b83295862123b93fe945a0c8ca140
    The same build after "off":
        SHA-256 86686aca3395254e0dd2b429f64df62039579bec017ab37a0c292f8be6a14974

    And the program itself, so you know your download is the one I
    published:
        DirtTown_AA_Toggle.exe  (50,176 bytes)
        SHA-256 d8d8221ae819d95e197f82eb662f435fef1e1b0563815be61d276b46d6a4bf94

 f) Disassemble the game. Open the original and the patched exe in
    Ghidra, x64dbg, IDA Free or any disassembler, go to 0x140C09C83 (or
    file offset 0xC09083) and compare with the listing in section 3.

 g) Scan it. Upload DirtTown_AA_Toggle.exe to https://www.virustotal.com
    (see the notes on false positives in section 7).

 h) Build it yourself from source and compare the hash (section 8).

 i) Don't trust me at all - do it by hand (section 5), or write your
    own tool from the description above.


---------------------------------------------------------------------
 5. MANUAL PATCH IN A HEX EDITOR (no program needed)
---------------------------------------------------------------------

Back up dirttown.exe first. Close the game. Use any hex editor (HxD is
free). Make sure it is in OVERWRITE mode, not insert mode.

 Game build with SHA-256 7de2c857...ca140 (see above):

   1. Go to file offset 0xC09083 (HxD: Search > Go to..., hex).
   2. You should see:   0F 84 FF 0D 00 00
   3. Overwrite the first two bytes:   0F 84   ->   90 E9
      Result:           90 E9 FF 0D 00 00
   4. Save.

 To restore: same place, 90 E9 -> 0F 84.

 Any other build - find the place by its surroundings. Search for this
 pattern (?? = any byte; most hex editors cannot do wildcards, so look
 for the fixed part  C5 78 11 C8 3B 83  and check the bytes before it):

   80 BB ?? ?? 00 00 00   0F 84 ?? ?? ?? ??   C5 78 11 C8 3B 83 ?? ?? 00 00   0F 8C ?? ?? ?? ??
   \___ cmp byte [rbx+x],0 __/ \__ je rel32 __/ \_ vmovups ; cmp eax,[rbx+y] _/ \___ jl rel32 ___/

 There must be exactly one match in the whole file. The two bytes to
 change are the "0F 84" right after "80 BB ?? ?? 00 00 00". Change
 them to "90 E9" and leave all four following bytes alone. If the
 surroundings don't look like this, STOP - the code has changed and
 this edit is not safe for that build.

Searching in HxD for the build I tested: Search > Find > Hex-values:
   80 BB C0 07 00 00 00 0F 84 FF 0D 00 00 C5 78 11 C8 3B 83 C4 07 00 00 0F 8C EF 0D 00 00


---------------------------------------------------------------------
 6. HOW THE TOOL FINDS THE CODE (and why it survives most updates)
---------------------------------------------------------------------

It does not use a fixed offset. It scans the file for the byte
signature in section 5, where struct offsets and jump distances are
wildcards. So it keeps working when the exe is rebuilt and everything
moves around, as long as the compiler produces the same shape of code
for this check.

Safety rules baked in:
  - it requires EXACTLY ONE match; zero or several -> it refuses and
    writes nothing;
  - it only ever rewrites those two bytes, in place, and verifies this
    by re-reading the whole file afterwards; if anything else differs,
    it tells you to restore the backup;
  - it recognises its own patched state (and the 5-byte variant of an
    earlier test version), so "on" always restores correctly;
  - a backup of the unpatched exe is written BEFORE anything is changed.


---------------------------------------------------------------------
 7. ANTIVIRUS, SMARTSCREEN AND OTHER HONEST CAVEATS
---------------------------------------------------------------------

 Windows SmartScreen ("Windows protected your PC") and some antivirus
 engines may warn about this exe. Why: it is new, unsigned (a code
 signing certificate costs money) and it edits another program's file.
 That is also what malware does, so heuristics are suspicious of it.
 It is not a good reason to blindly trust it either - which is why
 everything is checkable (section 4). To run it anyway after you have
 checked it: SmartScreen > "More info" > "Run anyway".

 Other caveats:

  * Tested by one person on one game build (hashes above), by looking
    at the result in game. I have not tested every scene and graphics
    setting. The exe was run by its author on Windows. The core logic is also covered by automated tests
    on several simulated exe layouts (shifted offsets, duplicate or
    missing signature, previously patched files, non-exe files).
  * Dirt Town has online features. I have not tested this in
    multiplayer. I found no integrity check of the exe, but a future
    game update could add one. Use at your own risk, and if you are
    unsure, don't use a modified exe online.
  * The tool changes a game file. Steam may restore it on updates and
    "Verify integrity". That is expected.
  * If the developers add an AA toggle to the game's settings, use
    that instead and drop this.
  * Not affiliated with or endorsed by the developers of Dirt Town.
    Dirt Town and its files belong to their owners; this package
    contains none of them.


---------------------------------------------------------------------
 8. BUILDING FROM SOURCE
---------------------------------------------------------------------

The exe is built from source\dirttown_aa_toggle.c with MinGW-w64 (GCC
13) like this (from the source folder):

   windres version.rc -O coff -o version.o
   gcc -std=c99 -O2 -s -static -D__USE_MINGW_ANSI_STDIO=1 -Wl,--no-insert-timestamp -o DirtTown_AA_Toggle.exe dirttown_aa_toggle.c version.o -lshell32

(On Linux, cross-compiling: use x86_64-w64-mingw32-windres and
x86_64-w64-mingw32-gcc instead. version.rc / version.o are optional;
without them you just don't get the version info and manifest.)

On Windows, MinGW-w64 comes with MSYS2 (https://www.msys2.org) or
w64devkit (https://github.com/skeeto/w64devkit). With the same
compiler version the build should be bit-identical to the published
exe (I strip the timestamp for this); a different compiler version
will produce a different but equivalent file, so compare behaviour
(section 4 c/d), not hashes, in that case.

To test the logic on any OS without a Windows build:

   gcc -std=c99 -Wall -Wextra -O2 -o aa_toggle dirttown_aa_toggle.c
   ./aa_toggle status --exe /path/to/dirttown.exe

Python alternative (needs Python 3.8+, no other dependencies):

   python source\dirttown_aa_patch.py status|off|on [--exe <path>] [--dry-run]

(The Python version has the same signature and the same result; the only
difference is that it writes the new file via a temporary file and a
rename instead of overwriting the two bytes in place.)


---------------------------------------------------------------------
 9. TROUBLESHOOTING
---------------------------------------------------------------------

 "Signature not found ... (0 matches)"
     The game was updated and the code looks different now. Nothing
     was changed. Report it (with the SHA-256 of your dirttown.exe,
     do NOT upload the exe) so the signature can be updated.

 "Signature is ambiguous"
     More than one match - refused for safety. Same as above.

 "permission denied"
     The game is still running, or it lives in a protected folder.
     Close the game (and Steam's game process); if the game is in
     Program Files, run the tool as administrator (right-click >
     Run as administrator).

 "File not found"
     The tool looks for dirttown.exe next to itself. Put it in the
     game folder, or use:  --exe "<full path to dirttown.exe>"

 The window closes before I can read it
     When double-clicked it waits for Enter. If you start it from a
     terminal with arguments (status/off/on) it prints and exits.

 Game won't start / crashes after patching
     Restore: DirtTown_AA_Toggle.exe on   (or copy the .aa_backup over
     dirttown.exe, or Steam > Verify integrity). Then please report
     the problem with your game build hash.


---------------------------------------------------------------------
 CREDITS
---------------------------------------------------------------------

Made by [YOUR NAME].

This mod was created with the help of AI (Claude, by Anthropic). The
AI did the heavy lifting of the reverse-engineering - finding the right
bytes in a 32 MB executable, which would otherwise have taken me a very
long time - and helped write the tool and these docs. I tested the
result in the game myself. All the source is included, so you don't
have to take my word - or the AI's - for any of it.


---------------------------------------------------------------------
 LICENSE
---------------------------------------------------------------------
MIT - see LICENSE. Provided as is, without warranty of any kind.
