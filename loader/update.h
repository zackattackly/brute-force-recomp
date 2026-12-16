/* update.h - part of bflist.exe (Dec 15, user: "an update checker in the main menus"): bflist.exe update <loader pid> <this version>.
   Asks GitHub for the newest release (only its version number is read; nothing about the player or the PC is sent) when the game starts and once an
   hour, and tells the viewer through the RING: ui[232] 1 = this is the newest, 2 = a newer one is there, 3 = could not ask; ui[234..235] its
   number. Nothing is downloaded here: that is update.ps1, after the player pressed UPDATE NOW (input.c upd_poll). */
#include "bfgl.h"
K32 HANDLE WINAPI OpenFileMappingA(DWORD, BOOL, const char *);
K32 void *WINAPI MapViewOfFile(HANDLE, DWORD, DWORD, DWORD, u32);
static u32 up_ver(const char *c) { u32 a = num(&c), b = 0; if (*c == '.') { c++; b = num(&c); } return a << 16 | (b & 0xFFFF); }
static void update_main(u32 pid, const char *own) {
    HANDLE parent = pid ? OpenProcess(0x00100000, 0, pid) : 0, m = OpenFileMappingA(0x6, 0, "BruteForcePCLoader_Ring"); if (!parent || !m) ExitProcess(1);
    RING *r = MapViewOfFile(m, 0x6, 0, 0, sizeof(RING)); if (!r) ExitProcess(1);
    const char *h = "api.github.com"; u32 k = 0; for (; h[k]; k++) g_host[k] = h[k]; g_host[k] = 0; g_path[0] = 0; static char o[400000];
    for (;;) { u32 wait = 600;
        int n = get("/repos/zackattackly/brute-force-recomp/releases/latest", o, sizeof o); const char *t = "\"tag_name\""; u32 st = 3;
        for (int i = 0; i + 30 < n; i++) { int j = 0; while (t[j] && o[i + j] == t[j]) j++; if (t[j]) continue;
            const char *p = o + i + j; while (*p == ' ' || *p == ':' || *p == '"') p++; if (*p == 'v') p++; if (!dig(*p)) break;
            char v[8]; for (int q = 0; q < 8; q++) v[q] = 0; for (int q = 0; q < 7 && (dig(p[q]) || p[q] == '.'); q++) v[q] = p[q];
            r->ui[234] = *(u32 *)v; r->ui[235] = *(u32 *)(v + 4); st = up_ver(v) > up_ver(own) ? 2 : 1; wait = 3600; break; }
        r->ui[232] = st;
        for (u32 s = 0; s < wait; s++) if (WaitForSingleObject(parent, 1000) == 0) ExitProcess(0); } }
