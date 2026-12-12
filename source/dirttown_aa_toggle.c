/*
 * Dirt Town - AA (FXAA) toggle           (C version, builds to a standalone .exe)
 * ===========================================================================
 *
 * Turns the game's FXAA post-process anti-aliasing off (or back on) by changing
 * 2 bytes in dirttown.exe.
 *
 *   DirtTown_AA_Toggle.exe              interactive menu (what a double-click does)
 *   DirtTown_AA_Toggle.exe status       show current state, change nothing
 *   DirtTown_AA_Toggle.exe off          disable AA
 *   DirtTown_AA_Toggle.exe on           restore the original behaviour
 *   DirtTown_AA_Toggle.exe off --dry-run   show what would change, write nothing
 *   Optional: --exe "D:\Games\Dirt Town\dirttown.exe"
 *             (default: dirttown.exe next to this program, else in the current folder)
 *
 * What it does, in one paragraph
 * ------------------------------
 * The renderer checks a boolean ("post.fxaa") every frame and, depending on it,
 * tells the FXAA shader to be on or off. In the exe that check is one conditional
 * jump:   cmp byte [rbx+0x7C0],0 ; je <fxaa-off path>
 * This tool turns that `je` into `nop ; jmp` to the same target, so the "off" path
 * is always taken:    0F 84 <rel32>  ->  90 E9 <rel32>     (2 bytes changed)
 *
 * The code is located by a byte SIGNATURE (see below), not by a fixed offset. If the
 * signature is not found exactly once, nothing is written. Only the network-free,
 * standard C library and (on Windows) a few kernel32/shell32 calls for UTF-8 paths
 * are used. This file is the reference for the .exe; dirttown_aa_patch.py does the
 * same thing in Python.
 *
 * Build (Linux, mingw-w64):
 *   x86_64-w64-mingw32-windres version.rc -O coff -o version.o
 *   x86_64-w64-mingw32-gcc -std=c99 -O2 -s -static -D__USE_MINGW_ANSI_STDIO=1 \
 *       -o DirtTown_AA_Toggle.exe dirttown_aa_toggle.c version.o -lshell32
 * Build (any OS, for testing):  gcc -std=c99 -O2 -o aa_toggle dirttown_aa_toggle.c
 *
 * License: MIT (see LICENSE).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

#define VERSION "1.0"
#define BACKUP_SUFFIX ".aa_backup"

/* ------------------------------------------------------------------------- *
 * The signature
 *
 *   80 BB ?? ?? 00 00 00      cmp  byte ptr [rbx+disp32], 0     "is post.fxaa on?"
 *   0F 84 ?? ?? ?? ??         je   rel32                        <- THE BRANCH WE CHANGE
 *   C5 78 11 C8               vmovups xmm0, xmm9
 *   3B 83 ?? ?? 00 00         cmp  eax, [rbx+disp32]            fxaa_detail check
 *   0F 8C ?? ?? ?? ??         jl   rel32
 *
 * ?? = any byte. Struct offsets and jump distances are wildcards so the signature
 * survives rebuilds where things shift around. Everything else must match.
 *
 * Variants of the middle 6 bytes ("the branch"):
 *   original   0F 84 rel32          je  rel32
 *   patched    90 E9 rel32          nop ; jmp rel32     (this tool)
 *   old patch  E9 rel32 90          jmp rel32 ; nop     (earlier 5-byte test version)
 * ------------------------------------------------------------------------- */
enum { K_NONE = 0, K_ORIG, K_V2, K_V1 };
#define SIG_LEN 29 /* 7 (head) + 6 (branch) + 16 (tail) */

static int head_ok(const uint8_t *p)
{
    return p[0] == 0x80 && p[1] == 0xBB && p[4] == 0 && p[5] == 0 && p[6] == 0;
}

static int tail_ok(const uint8_t *p)
{
    static const uint8_t t[6] = { 0xC5, 0x78, 0x11, 0xC8, 0x3B, 0x83 };
    return memcmp(p, t, 6) == 0 && p[8] == 0 && p[9] == 0 && p[10] == 0x0F && p[11] == 0x8C;
}

/* Returns -1 if not an MZ file; otherwise 0 and fills count/kind/off. */
static int locate(const uint8_t *d, size_t n, int *count, int *kind, size_t *off)
{
    size_t i;
    *count = 0;
    *kind = K_NONE;
    *off = 0;
    if (n < 2 || d[0] != 'M' || d[1] != 'Z')
        return -1;
    for (i = 0; i + SIG_LEN <= n; i++) {
        const uint8_t *m;
        int k = K_NONE;
        if (d[i] != 0x80 || !head_ok(d + i))
            continue;
        m = d + i + 7;
        if (!tail_ok(m + 6))
            continue;
        if (m[0] == 0x0F && m[1] == 0x84)
            k = K_ORIG;
        else if (m[0] == 0x90 && m[1] == 0xE9)
            k = K_V2;
        else if (m[0] == 0xE9 && m[5] == 0x90)
            k = K_V1;
        if (k != K_NONE) {
            (*count)++;
            *kind = k;
            *off = i + 7;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------------- *
 * SHA-256 (so you can compare hashes with Get-FileHash / sha256sum)
 * ------------------------------------------------------------------------- */
static const uint32_t SHA_K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void sha_block(uint32_t h[8], const uint8_t *p)
{
    uint32_t w[64], a, b, c, d, e, f, g, hh, t1, t2;
    int i;
    for (i = 0; i < 16; i++)
        w[i] = ((uint32_t)p[4 * i] << 24) | ((uint32_t)p[4 * i + 1] << 16) |
               ((uint32_t)p[4 * i + 2] << 8) | (uint32_t)p[4 * i + 3];
    for (i = 16; i < 64; i++) {
        uint32_t s0 = ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = h[0]; b = h[1]; c = h[2]; d = h[3]; e = h[4]; f = h[5]; g = h[6]; hh = h[7];
    for (i = 0; i < 64; i++) {
        t1 = hh + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + SHA_K[i] + w[i];
        t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
}

static void sha256_hex(const uint8_t *data, size_t n, char out[65])
{
    uint32_t h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                      0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    uint8_t tail[128];
    size_t full = n / 64, rem = n % 64, i, tl;
    uint64_t bits = (uint64_t)n * 8;
    for (i = 0; i < full; i++)
        sha_block(h, data + i * 64);
    memset(tail, 0, sizeof tail);
    memcpy(tail, data + full * 64, rem);
    tail[rem] = 0x80;
    tl = (rem < 56) ? 64 : 128;
    for (i = 0; i < 8; i++)
        tail[tl - 1 - i] = (uint8_t)(bits >> (8 * i));
    sha_block(h, tail);
    if (tl == 128)
        sha_block(h, tail + 64);
    for (i = 0; i < 8; i++)
        sprintf(out + i * 8, "%08x", h[i]);
    out[64] = 0;
}

/* ------------------------------------------------------------------------- *
 * Platform glue: UTF-8 paths on Windows (so folders like "D:\Hry\Zlatý důl" work)
 * ------------------------------------------------------------------------- */
#ifdef _WIN32
static wchar_t *u8_to_w(const char *s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = (wchar_t *)malloc((size_t)(n > 0 ? n : 1) * sizeof(wchar_t));
    if (!w) return NULL;
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n); else w[0] = 0;
    return w;
}

static char *w_to_u8(const wchar_t *w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    char *s = (char *)malloc((size_t)(n > 0 ? n : 1));
    if (!s) return NULL;
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL); else s[0] = 0;
    return s;
}

static FILE *fopen_u8(const char *path, const char *mode)
{
    wchar_t *wp = u8_to_w(path), *wm = u8_to_w(mode);
    FILE *f = NULL;
    if (wp && wm) f = _wfopen(wp, wm);
    free(wp);
    free(wm);
    return f;
}

static char **get_args(int *argc)
{
    int n, i;
    wchar_t **wargv = CommandLineToArgvW(GetCommandLineW(), &n);
    char **argv;
    if (!wargv) return NULL;
    argv = (char **)calloc((size_t)n + 1, sizeof(char *));
    for (i = 0; i < n; i++)
        argv[i] = w_to_u8(wargv[i]);
    LocalFree(wargv);
    *argc = n;
    return argv;
}

static char *own_dir(void)
{
    static wchar_t buf[32768];
    DWORD n = GetModuleFileNameW(NULL, buf, 32768);
    char *u8, *slash;
    if (n == 0 || n >= 32768) return NULL;
    u8 = w_to_u8(buf);
    if (!u8) return NULL;
    slash = strrchr(u8, '\\');
    if (slash) *slash = 0;
    return u8;
}

#define PATH_SEP "\\"
#else
#define fopen_u8 fopen
static char *own_dir(void) { return NULL; }
#define PATH_SEP "/"
#endif

/* ------------------------------------------------------------------------- *
 * File helpers
 * ------------------------------------------------------------------------- */
static uint8_t *read_file(const char *path, size_t *n)
{
    FILE *f = fopen_u8(path, "rb");
    long sz;
    uint8_t *buf;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0 || (sz = ftell(f)) < 0 || sz > 1024L * 1024 * 1024) { fclose(f); return NULL; }
    rewind(f);
    buf = (uint8_t *)malloc((size_t)sz + 1);
    if (!buf || fread(buf, 1, (size_t)sz, f) != (size_t)sz) { free(buf); fclose(f); return NULL; }
    fclose(f);
    *n = (size_t)sz;
    return buf;
}

static int file_exists(const char *path)
{
    FILE *f = fopen_u8(path, "rb");
    if (f) { fclose(f); return 1; }
    return 0;
}

static int write_all(const char *path, const uint8_t *d, size_t n)
{
    FILE *f = fopen_u8(path, "wb");
    int ok;
    if (!f) return 0;
    ok = fwrite(d, 1, n, f) == n;
    return (fclose(f) == 0) && ok;
}

/* Overwrite `len` bytes at `off` inside an existing file, in place. */
static int patch_in_place(const char *path, size_t off, const uint8_t *bytes, size_t len)
{
    FILE *f = fopen_u8(path, "r+b");
    int ok;
    if (!f) return 0;
    ok = fseek(f, (long)off, SEEK_SET) == 0 && fwrite(bytes, 1, len, f) == len && fflush(f) == 0;
    return (fclose(f) == 0) && ok;
}

static void print_hex(const uint8_t *p, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++)
        printf("%s%02X", i ? " " : "", p[i]);
}

static int32_t rd_i32(const uint8_t *p)
{
    return (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

static void wr_i32(uint8_t *p, int32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

/* ------------------------------------------------------------------------- *
 * The actual work
 * ------------------------------------------------------------------------- */
/* mode: 0 status, 1 off, 2 on. Returns process exit code. */
static int run(int mode, const char *path, int dry)
{
    size_t n = 0, off = 0, k;
    uint8_t *data, *check, nb[6];
    int count, kind, state_on, want_on, nlen;
    char hash[65];
    char *backup;

    data = read_file(path, &n);
    if (!data) {
        printf("File not found or not readable: %s\n", path);
        printf("Put this program next to dirttown.exe or pass --exe \"<path>\".\n");
        return 1;
    }
    if (locate(data, n, &count, &kind, &off) < 0) {
        printf("ERROR: This does not look like a Windows executable.\n");
        free(data);
        return 2;
    }
    if (count != 1) {
        printf("ERROR: Signature %s (%d matches, expected exactly 1). The game has probably been\n"
               "updated in a way this tool does not know about. Nothing was changed.\n",
               count == 0 ? "not found" : "is ambiguous", count);
        free(data);
        return 2;
    }
    state_on = (kind == K_ORIG);
    sha256_hex(data, n, hash);
    printf("File      : %s\n", path);
    printf("SHA-256   : %s\n", hash);
    printf("Signature : found once, branch instruction at file offset 0x%llX\n", (unsigned long long)off);
    printf("State     : AA is %s\n", state_on ? "ENABLED (original)" : "DISABLED (patched)");
    if (mode == 0) { free(data); return 0; }

    want_on = (mode == 2);
    if (want_on == state_on) {
        printf("Nothing to do - already %s.\n", want_on ? "enabled" : "disabled");
        free(data);
        return 0;
    }

    /* Work out the 6 replacement bytes for the branch. */
    if (!want_on) {                       /* je rel32  ->  nop ; jmp rel32 (same rel32) */
        nb[0] = 0x90; nb[1] = 0xE9; memcpy(nb + 2, data + off + 2, 4); nlen = 2;
    } else if (kind == K_V2) {            /* nop ; jmp rel32 -> je rel32 */
        nb[0] = 0x0F; nb[1] = 0x84; nlen = 2;
    } else {                              /* old 5-byte variant: jmp rel32 ; nop -> je rel32 */
        int32_t rel = rd_i32(data + off + 1);
        nb[0] = 0x0F; nb[1] = 0x84; wr_i32(nb + 2, rel - 1); nlen = 6;
    }
    printf("Change    : ");
    print_hex(data + off, 6);
    printf("  ->  ");
    if (nlen == 2) { uint8_t t[6]; memcpy(t, data + off, 6); t[0] = nb[0]; t[1] = nb[1]; print_hex(t, 6); }
    else print_hex(nb, 6);
    printf("\n");
    if (dry) { printf("Dry run: nothing written.\n"); free(data); return 0; }

    /* The file we are looking at is, by definition, the unpatched original when we
       disable AA, so (re)create the backup from it. That keeps the backup matching
       the current game version even after updates. */
    backup = (char *)malloc(strlen(path) + sizeof(BACKUP_SUFFIX));
    strcpy(backup, path);
    strcat(backup, BACKUP_SUFFIX);
    if (!want_on) {
        if (!write_all(backup, data, n)) {
            printf("ERROR: could not create backup (%s). Nothing was changed.\n", strerror(errno));
            free(backup); free(data);
            return 3;
        }
        printf("Backup    : %s\n", backup);
    }

    if (!patch_in_place(path, off, nb, (size_t)nlen)) {
        if (errno == EACCES || errno == EPERM)
            printf("ERROR: permission denied. Close the game (and Steam's launcher for it) and try again;\n"
                   "       if the game is in Program Files, run this as administrator.\n");
        else
            printf("ERROR: could not write the file (%s). Nothing was changed.\n", strerror(errno));
        free(backup); free(data);
        return 3;
    }

    /* Re-read and verify that only the branch bytes changed and the state is right. */
    check = read_file(path, &k);
    {
        int c2 = 0, k2 = K_NONE, bad = 1;
        size_t o2 = 0;
        if (check && k == n && locate(check, k, &c2, &k2, &o2) == 0 && c2 == 1 && o2 == off &&
            ((k2 == K_ORIG) == want_on) &&
            memcmp(check, data, off) == 0 && memcmp(check + off + 6, data + off + 6, n - off - 6) == 0)
            bad = 0;
        if (bad) {
            printf("ERROR: verification failed. Restore from the backup: %s\n", backup);
            free(check); free(backup); free(data);
            return 4;
        }
    }
    sha256_hex(check, k, hash);
    printf("New SHA-256: %s\n", hash);
    printf("Done. AA is now %s.\n", want_on ? "ENABLED (original restored)" : "DISABLED");
    free(check); free(backup); free(data);
    return 0;
}

static void usage(void)
{
    printf("Dirt Town AA (FXAA) toggle %s\n\n"
           "  status | off | on     what to do (no argument: interactive menu)\n"
           "  --exe <path>         path to dirttown.exe (default: next to this program)\n"
           "  --dry-run            show the change, write nothing\n"
           "  --help               this text\n", VERSION);
}

static char *dup_str(const char *s)
{
    char *p = (char *)malloc(strlen(s) + 1);
    if (p) strcpy(p, s);
    return p;
}

static char *default_exe(void)
{
    char *dir = own_dir();
    size_t len;
    char *p;
    if (!dir) dir = dup_str(".");
    len = strlen(dir) + 16;
    p = (char *)malloc(len);
    snprintf(p, len, "%s%sdirttown.exe", dir, PATH_SEP);
    if (!file_exists(p)) {
        /* fall back to the current folder */
        if (file_exists("dirttown.exe")) { free(p); p = dup_str("dirttown.exe"); }
    }
    free(dir);
    return p;
}

static int menu(const char *path)
{
    char line[64];
    int code = run(0, path, 0);
    if (code != 0) return code;
    printf("\n  [1] Disable AA     [2] Enable AA (restore)     [Enter] Quit\n> ");
    fflush(stdout);
    if (!fgets(line, sizeof line, stdin)) return 0;
    printf("\n");
    if (line[0] == '1') return run(1, path, 0);
    if (line[0] == '2') return run(2, path, 0);
    return 0;
}

int main(int argc, char **argv)
{
    int mode = -1, dry = 0, i, code;
    const char *exe = NULL;
    char *exe_default = NULL;

#ifdef _WIN32
    {
        char **wargv;
        SetConsoleOutputCP(CP_UTF8);
        wargv = get_args(&i);
        if (wargv) { argv = wargv; argc = i; }
    }
#endif

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "status")) mode = 0;
        else if (!strcmp(argv[i], "off")) mode = 1;
        else if (!strcmp(argv[i], "on")) mode = 2;
        else if (!strcmp(argv[i], "--dry-run")) dry = 1;
        else if (!strcmp(argv[i], "--exe") && i + 1 < argc) exe = argv[++i];
        else { usage(); return strcmp(argv[i], "--help") == 0 ? 0 : 1; }
    }
    if (!exe) { exe_default = default_exe(); exe = exe_default; }

    if (mode < 0) {
        code = menu(exe);
#ifdef _WIN32
        printf("\nPress Enter to close...");
        fflush(stdout);
        { char tmp[8]; (void)fgets(tmp, sizeof tmp, stdin); }
#endif
    } else {
        code = run(mode, exe, dry);
    }
    free(exe_default);
    return code;
}
