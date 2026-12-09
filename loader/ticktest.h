/* Dec 9 (user: "make it so I can test"): uptimetest.txt makes this program's GetTickCount run as if Windows had been up for a long time.
   A friend's PC (up over 24.8 days; Fast Startup's "Shut down" does not reset it) had no input at all on v0.123: a timer that starts at 0 was
   compared signed against GetTickCount. The file holds the number of days to add (default 25, past 2^31 ms; 50 is past the 49.7-day wrap).
   It redirects the module's import of GetTickCount, so every caller in it sees the moved clock. Used by bfcore.dll (loader) and bfview.exe. */
__declspec(dllimport) unsigned __stdcall GetTickCount(void);
__declspec(dllimport) unsigned __stdcall GetFileAttributesA(const char *);
__declspec(dllimport) void *__stdcall GetModuleHandleA(const char *);
__declspec(dllimport) void *__stdcall GetProcAddress(void *, const char *);
__declspec(dllimport) int __stdcall VirtualProtect(void *, unsigned, unsigned, unsigned *);
__declspec(dllimport) void *__stdcall CreateFileA(const char *, unsigned, unsigned, void *, unsigned, unsigned, void *);
__declspec(dllimport) int __stdcall ReadFile(void *, void *, unsigned, unsigned *, void *);
__declspec(dllimport) int __stdcall CloseHandle(void *);
static unsigned (__stdcall *tt_real)(void); static unsigned tt_off;
static unsigned __stdcall tt_ticks(void) { return tt_real() + tt_off; }
static unsigned tick_test(void *module) {   /* returns the days added (0 = off) */
    if (GetFileAttributesA("uptimetest.txt") == 0xFFFFFFFFu) return 0;
    unsigned days = 25; void *f = CreateFileA("uptimetest.txt", 0x80000000u, 1, 0, 3, 0x80, 0);
    if (f != (void *)-1) { char s[16]; unsigned n = 0; ReadFile(f, s, 15, &n, 0); CloseHandle(f); unsigned d = 0, any = 0;
        for (unsigned i = 0; i < n && s[i] >= '0' && s[i] <= '9'; i++) { d = d * 10 + (unsigned)(s[i] - '0'); any = 1; } if (any && d < 400) days = d; }
    if (!days) return 0;
    tt_real = (unsigned (__stdcall *)(void))GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetTickCount"); if (!tt_real) return 0;
    tt_off = days * 86400000u;
    unsigned char *b = (unsigned char *)module, *nt = b + *(unsigned *)(b + 0x3C); unsigned imp = *(unsigned *)(nt + 0x80), hit = 0;
    if (!imp) return 0;
    for (unsigned char *d = b + imp; *(unsigned *)(d + 12); d += 20) {   /* each DLL's descriptor: its IAT (FirstThunk, +16) */
        for (unsigned *e = (unsigned *)(b + *(unsigned *)(d + 16)); *e; e++) if (*e == (unsigned)tt_real) {
            unsigned op; VirtualProtect(e, 4, 0x04, &op); *e = (unsigned)tt_ticks; VirtualProtect(e, 4, op, &op); hit++; } }
    return hit ? days : 0; }
