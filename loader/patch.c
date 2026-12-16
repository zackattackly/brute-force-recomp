/* Game-file patches (Milestone 97). The download carries no game data: the files this project edits (the key-binding menu,
 * the Razorback's name) come as patches (patches\*.bfp, made by tools\make_patches.py) that are applied to the player's own
 * files. kernel2.c open_file calls patch_check before the game opens a file under xbox_hdd\p5 for reading; if a patch exists
 * and the file is still the original (size and FNV-1a hash), the patched version is written in its place (the original is
 * kept as <file>.orig). A file that is neither the original nor the patched version is left alone. */
#include "util.h"

IMP DWORD WINAPI GetFileAttributesA(const char *);
IMP BOOL WINAPI WriteFile(HANDLE, const void *, DWORD, DWORD *, void *);
IMP DWORD WINAPI GetFileSize(HANDLE, DWORD *);
IMP BOOL WINAPI CopyFileA(const char *, const char *, BOOL);
IMP void *WINAPI HeapAlloc(HANDLE, DWORD, u32);
IMP BOOL WINAPI HeapFree(HANDLE, DWORD, void *);
IMP HANDLE WINAPI GetProcessHeap(void);

static u32 fnv(const u8 *p, u32 n) { u32 h = 2166136261u; while (n--) h = (h ^ *p++) * 16777619u; return h; }
static u8 *load(const char *path, u32 *size) {
    HANDLE f = CreateFileA(path, 0x80000000, 1, 0, 3, 0x80, 0); if (f == (HANDLE)-1) return 0;
    u32 n = GetFileSize(f, 0); u8 *b = HeapAlloc(GetProcessHeap(), 0, n + 1); DWORD r = 0;
    if (b && !ReadFile(f, b, n, &r, 0)) r = 0; CloseHandle(f);
    if (!b || r != n) { if (b) HeapFree(GetProcessHeap(), 0, b); return 0; }
    *size = n; return b;
}
/* Dec 15 (user: "i tried to put the l shot on tex but it didnt change"): a chapter brings only the weapons its mission uses. weapons\<chapter>.bfw (made on each PC from
   the player's own game by tools\add_weapons.py) adds the missing ones to the unpacked chapter. The game opens world-materials.xmb first (before the chapter's other files,
   after unpacking): all files are checked there (size and CRC-32), then all are written, or none. Unpacked again = original again = done again. noweapons.txt = off. */
static u32 crc(const u8 *p, u32 n) { static u32 t[256]; if (!t[1]) for (u32 i = 0; i < 256; i++) { u32 c = i; for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0); t[i] = c; } u32 c = ~0u; while (n--) c = c >> 8 ^ t[(c ^ *p++) & 255]; return ~c; }
int wpn_pack(void) { static int on = -1; if (on < 0) on = GetFileAttributesA("weapons\\made_v1.txt") != 0xFFFFFFFF && GetFileAttributesA("noweapons.txt") == 0xFFFFFFFF; return on; }
static void wpn_check(const char *w) {
    static const char tail[] = "\\world-materials.xmb"; u32 n = 0; while (w[n]) n++; u32 t = sizeof tail - 1; if (n < t + 8 || !wpn_pack()) return;
    for (u32 i = 0; i < t; i++) if (w[n - t + i] != tail[i]) return;
    u32 e = n - t, s = e; while (s && w[s - 1] != '\\') s--; if (s < 4 || w[s - 2] != '5' || w[s - 3] != 'p') return;   /* xbox_hdd\p5\<chapter> */
    char pp[80]; u32 q = 0; for (const char *a = "weapons\\"; *a; a++) pp[q++] = *a; for (u32 i = s; i < e && q < 60; i++) pp[q++] = w[i]; for (const char *a = ".bfw"; *a; a++) pp[q++] = *a; pp[q] = 0;
    u32 pn; u8 *p = load(pp, &pn); if (!p) return;
    HANDLE hp = GetProcessHeap(); u8 *nw[12]; u32 ns[12], cnt = pn > 8 && *(u32 *)p == 0x31574642 /* BFW1 */ ? *(u32 *)(p + 4) : 0, at = 8, i, k = 0, old = 0; static char path[12][320]; if (cnt > 12) cnt = 0;
    for (i = 0; i < cnt; i++) nw[i] = 0;
    for (i = 0; i < cnt; i++) {
        if (at + 68 > pn) break; const char *nm = (const char *)p + at; u32 *h = (u32 *)(p + at + 48), osz = h[0], oc = h[1], nsz = h[2], nc = h[3], ol = h[4]; const u8 *o = p + at + 68; at += 68 + ol; if (at > pn || at < ol) break;
        u32 b = 0; for (; b <= e && b < 250; b++) path[i][b] = w[b]; path[i][e] = '\\'; b = e + 1; for (u32 j = 0; j < 48 && nm[j]; j++) path[i][b++] = nm[j]; path[i][b] = 0;
        u32 fn; u8 *f = load(path[i], &fn); if (!f) break;
        if (fn == nsz && crc(f, fn) == nc) { HeapFree(hp, 0, f); k++; continue; }   /* has them already */
        if (fn != osz || crc(f, fn) != oc) { HeapFree(hp, 0, f); break; }
        u8 *d = HeapAlloc(hp, 0, nsz + 1); u32 dn = 0, j = 0; int ok = d != 0;
        while (ok && j < ol && o[j]) {
            if (o[j] == 1 && j + 9 <= ol) { u32 a = *(u32 *)(o + j + 1), l = *(u32 *)(o + j + 5); if (a + l > fn || dn + l > nsz) ok = 0; else { memcpy_(d + dn, f + a, l); dn += l; } j += 9; }
            else if (o[j] == 2 && j + 5 <= ol) { u32 l = *(u32 *)(o + j + 1); if (l > ol - j - 5 || dn + l > nsz) ok = 0; else { memcpy_(d + dn, o + j + 5, l); dn += l; } j += 5 + l; }
            else ok = 0; }
        HeapFree(hp, 0, f); if (!ok || dn != nsz || crc(d, dn) != nc) { if (d) HeapFree(hp, 0, d); break; }
        nw[i] = d; ns[i] = nsz; old++; k++; }
    if (cnt && k == cnt) { u32 bad = 0; for (i = 0; i < cnt; i++) if (nw[i]) { HANDLE h = CreateFileA(path[i], 0x40000000, 0, 0, 2, 0x80, 0); DWORD wr = 0; if (h != (HANDLE)-1) { WriteFile(h, nw[i], ns[i], &wr, 0); CloseHandle(h); } if (wr != ns[i]) bad++; }
        out("  [weapons] "); out(pp); out(bad ? ": WRITING FAILED\r\n" : old ? ": this chapter has all weapons now\r\n" : ": this chapter has all weapons\r\n"); }
    else { out("  [weapons] "); out(pp); out(": a file differs, left alone\r\n"); }
    for (i = 0; i < cnt; i++) if (nw[i]) HeapFree(hp, 0, nw[i]); HeapFree(hp, 0, p); }
void patch_check(const char *w) {
    wpn_check(w);
    const char *k = w, *rel = 0;
    for (; *k; k++) if ((k[0] == 'x' || k[0] == 'X') && k[1] == 'b' && k[2] == 'o' && k[3] == 'x' && k[4] == '_' && k[5] == 'h' && k[6] == 'd' && k[7] == 'd' && k[8] == '\\') rel = k + 9;
    if (!rel || rel[0] != 'p' || rel[1] != '5') return;
    char pp[300]; u32 q = 0; const char *pre = "patches\\"; while (*pre) pp[q++] = *pre++;
    for (const char *s = rel; *s && q < 280; s++) { char c = *s; if (c == '\\') c = '_'; else if (c >= 'A' && c <= 'Z') c = (char)(c + 32); pp[q++] = c; }
    pp[q++] = '.'; pp[q++] = 'b'; pp[q++] = 'f'; pp[q++] = 'p'; pp[q] = 0;
    if (GetFileAttributesA(pp) == 0xFFFFFFFF) return;
    u32 pn, fn; u8 *p = load(pp, &pn); if (!p) return;
    u8 *f = load(w, &fn);
    if (f && pn >= 21 && *(u32 *)p == 0x31504642 /* BFP1 */) {
        u32 osz = *(u32 *)(p + 4), oh = *(u32 *)(p + 8), nsz = *(u32 *)(p + 12), nh = *(u32 *)(p + 16);
        char bk[310]; { u32 b = 0; while (w[b] && b < 300) { bk[b] = w[b]; b++; } bk[b++] = '.'; bk[b++] = 'o'; bk[b++] = 'r'; bk[b++] = 'i'; bk[b++] = 'g'; bk[b] = 0; }
        /* Dec 1: a file patched by an EARLIER version of this patch matches neither hash; its kept original (<file>.orig) is
           patched instead, so updated patches reach players who already have the old one */
        if (!(fn == nsz && fnv(f, fn) == nh) && !(fn == osz && fnv(f, fn) == oh)) {
            u32 bn; u8 *bo = load(bk, &bn);
            if (bo && bn == osz && fnv(bo, bn) == oh) { HeapFree(GetProcessHeap(), 0, f); f = bo; fn = bn; out("  [patch] updating from the kept original\r\n"); }
            else if (bo) HeapFree(GetProcessHeap(), 0, bo); }
        if (fn == nsz && fnv(f, fn) == nh) { }   /* already patched */
        else if (fn == osz && fnv(f, fn) == oh) {
            u8 *o = HeapAlloc(GetProcessHeap(), 0, nsz + 1); u32 on = 0, i = 20, ok = o != 0;
            while (ok && i < pn && p[i]) {
                if (p[i] == 1 && i + 9 <= pn) { u32 off = *(u32 *)(p + i + 1), len = *(u32 *)(p + i + 5); if (off + len > fn || on + len > nsz) ok = 0; else { memcpy_(o + on, f + off, len); on += len; } i += 9; }
                else if (p[i] == 2 && i + 5 <= pn) { u32 len = *(u32 *)(p + i + 1); if (i + 5 + len > pn || on + len > nsz) ok = 0; else { memcpy_(o + on, p + i + 5, len); on += len; } i += 5 + len; }
                else ok = 0; }
            if (ok && on == nsz && fnv(o, on) == nh) {
                if (GetFileAttributesA(bk) == 0xFFFFFFFF) CopyFileA(w, bk, 1);
                HANDLE h = CreateFileA(w, 0x40000000, 0, 0, 2, 0x80, 0);
                if (h != (HANDLE)-1) { DWORD wr; WriteFile(h, o, on, &wr, 0); CloseHandle(h); out("  [patch] applied "); out(pp); out("\r\n"); }
            } else { out("  [patch] "); out(pp); out(" did not apply\r\n"); }
            if (o) HeapFree(GetProcessHeap(), 0, o);
        } else { out("  [patch] "); out(w); out(" is a version this patch does not know; left alone\r\n"); }
    }
    if (f) HeapFree(GetProcessHeap(), 0, f); HeapFree(GetProcessHeap(), 0, p);
}
