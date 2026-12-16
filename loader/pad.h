/* pad.h - part of bfgl.c (Dec 15): the controller. Xbox controllers (and emulated ones) come through XInput, all four places. A PlayStation
   controller (DualShock 4, DualSense) is found in Windows' raw input list by Sony's vendor id; with an XInput copy of it there (DS4Windows, Steam)
   that copy is used and only the button names change, without one its own reports are read. Either way the loader gets an Xbox gamepad
   (RING pad[30] connected, pad[31..33]) and the kind in ui[220] (0 none, 1 Xbox, 2 PlayStation); pad[34] = rumble back. noxinput.txt = off. */
IMP u32 WINAPI GetRawInputDeviceList(void *, u32 *, u32);
IMP u32 WINAPI GetRawInputDeviceInfoA(void *, u32, void *, u32 *);
IMP BOOL WINAPI GetOverlappedResult(HANDLE, void *, DWORD *, BOOL);
IMP BOOL WINAPI CancelIo(HANDLE);
IMP BOOL WINAPI ResetEvent(HANDLE); IMP HANDLE WINAPI CreateEventA(void *, BOOL, BOOL, const char *); IMP DWORD WINAPI WaitForSingleObject(HANDLE, DWORD); IMP void WINAPI Sleep(DWORD); IMP DWORD WINAPI GetLastError(void);
static char g_ps_path[300]; static u32 g_ps_pid;
static int ps_find(void) {   /* a Sony gamepad is connected: its device path and product id */
    static u32 l[256]; u32 n = 128; u32 k = GetRawInputDeviceList(l, &n, 8); if (k == 0xFFFFFFFF) return 0;   /* pairs: handle, type (2 = other HID) */
    for (u32 i = 0; i < k; i++) { if (l[i * 2 + 1] != 2) continue; u32 d[8] = {32}, sz = 32; if (GetRawInputDeviceInfoA((void *)l[i * 2], 0x2000000B /* DEVICEINFO */, d, &sz) == 0xFFFFFFFF) continue;
        u32 pid = d[3]; if (d[2] != 0x054C || d[5] != 0x00050001 /* usage page 1, usage 5: gamepad */) continue;
        if (pid != 0x05C4 && pid != 0x09CC && pid != 0x0BA0 && pid != 0x0CE6 && pid != 0x0DF2) continue;
        sz = sizeof g_ps_path - 1; u32 r = GetRawInputDeviceInfoA((void *)l[i * 2], 0x20000007 /* DEVICENAME */, g_ps_path, &sz); if (r == 0xFFFFFFFF || !r) continue;
        g_ps_path[sizeof g_ps_path - 1] = 0; g_ps_pid = pid; return 1; }
    return 0; }
static s16 ps_axis(u8 v, int up) { s32 x = ((s32)v - 128) * 258; if (up) x = -x; if (x > 32767) x = 32767; if (x < -32768) x = -32768; if (v >= 126 && v <= 130) x = 0; return (s16)x; }
static int ps_decode(const u8 *r, u32 n, u32 *w) {   /* one report -> the 12-byte Xbox gamepad */
    int sense = g_ps_pid == 0x0CE6 || g_ps_pid == 0x0DF2; const u8 *p; int full;
    if (r[0] == 0x01 && n < 10) return 0;
    if (r[0] == 0x01) { p = r + 1; full = sense && n == 64; }                  /* USB; over Bluetooth the short report, both kinds alike */
    else if (r[0] == 0x11 && !sense && n > 12) { p = r + 3; full = 0; }        /* DualShock 4, Bluetooth, full */
    else if (r[0] == 0x31 && sense && n > 13) { p = r + 2; full = 1; }         /* DualSense, Bluetooth, full */
    else return 0;
    u8 a = full ? p[7] : p[4], b = full ? p[8] : p[5], lt = full ? p[4] : p[7], rt = full ? p[5] : p[8];
    static const u8 hat[8] = {1, 1 | 8, 8, 8 | 2, 2, 2 | 4, 4, 4 | 1}; u32 x = (a & 15) < 8 ? hat[a & 15] : 0;
    if (a & 0x20) x |= 0x1000; if (a & 0x40) x |= 0x2000; if (a & 0x10) x |= 0x4000; if (a & 0x80) x |= 0x8000;   /* Cross A, Circle B, Square X, Triangle Y */
    if (b & 1) x |= 0x100; if (b & 2) x |= 0x200; if (b & 0x10) x |= 0x20; if (b & 0x20) x |= 0x10; if (b & 0x40) x |= 0x40; if (b & 0x80) x |= 0x80;   /* L1 R1, Share, Options, L3 R3 */
    w[0] = x | (u32)lt << 16 | (u32)rt << 24;
    w[1] = (u16)ps_axis(p[0], 0) | (u32)(u16)ps_axis(p[1], 1) << 16; w[2] = (u16)ps_axis(p[2], 0) | (u32)(u16)ps_axis(p[3], 1) << 16; return 1; }
static u32 ps_crc(const u8 *p, u32 n) { u32 c = 0xFFFFFFFF; u8 s = 0xA2; for (u32 i = 0; i <= n; i++) { c ^= i ? p[i - 1] : s; for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0); } return ~c; }
static void ps_rumble(HANDLE h, int usb, u32 v) {   /* v: strong | weak << 16, 0..65535 each */
    static u8 b[547]; static u8 seq; int sense = g_ps_pid == 0x0CE6 || g_ps_pid == 0x0DF2; u8 strong = (u8)(v >> 8), weak = (u8)(v >> 24); u32 n, w; for (int i = 0; i < 547; i++) b[i] = 0;
    if (sense && usb) { n = g_ps_pid == 0x0DF2 ? 64 : 48; b[0] = 2; b[1] = 3; b[3] = weak; b[4] = strong; }
    else if (usb) { n = 32; b[0] = 5; b[1] = 1; b[4] = weak; b[5] = strong; }
    else { n = 547; if (sense) { b[0] = 0x31; b[1] = (u8)(seq++ << 4); b[2] = 0x10; b[3] = 3; b[5] = weak; b[6] = strong; } else { b[0] = 0x11; b[1] = 0xC0; b[3] = 1; b[6] = weak; b[7] = strong; }
        u32 c = ps_crc(b, 74); b[74] = (u8)c; b[75] = (u8)(c >> 8); b[76] = (u8)(c >> 16); b[77] = (u8)(c >> 24); }
    static HANDLE ev; if (!ev) ev = CreateEventA(0, 1, 0, 0); static u32 o[5]; for (int i = 0; i < 4; i++) o[i] = 0; o[4] = (u32)ev; ResetEvent(ev);
    if (!WriteFile(h, b, n, &w, o)) { if (WaitForSingleObject(ev, 60)) { CancelIo(h); GetOverlappedResult(h, o, &w, 1); } } }
static void pad_give(const u32 *w, int kind) { if (w) { g_r->pad[31] = w[0]; g_r->pad[32] = w[1]; g_r->pad[33] = w[2]; } g_r->ui[220] = (u32)kind; g_r->pad[30] = w != 0; }
static DWORD WINAPI pad_thread(void *p) {
    if (GetFileAttributesA("noxinput.txt") != 0xFFFFFFFF) return 0;
    void *x = LoadLibraryA("xinput1_4.dll"); if (!x) x = LoadLibraryA("xinput9_1_0.dll");
    u32 (WINAPI *get)(u32, void *) = x ? (u32 (WINAPI *)(u32, void *))GetProcAddress(x, "XInputGetState") : 0;
    u32 (WINAPI *set)(u32, void *) = x ? (u32 (WINAPI *)(u32, void *))GetProcAddress(x, "XInputSetState") : 0;
    u32 lastvib = 0, on = 0, act = 0, look = 0, psn = 0, pk[4] = {0, 0, 0, 0}; HANDLE h = 0, hr = 0, ev = CreateEventA(0, 1, 0, 0); int pend = 0, usb = 0; static u8 rep[1024]; static u32 ov[5]; u32 psw[3] = {0, 0, 0}, pst = 0;
    while (!g_r) Sleep(10);
    for (;;) { u32 now = GetTickCount(); int scan = !look || now - look >= 2000; if (scan) { look = now | 1; psn = (u32)ps_find(); }   /* empty places and new devices: every 2 s (asking about an empty place is slow) */
        u32 st[4][4]; if (get) for (u32 i = 0; i < 4; i++) if (scan || (on >> i & 1)) { for (int k = 0; k < 4; k++) st[i][k] = 0;
            if (get(i, st[i]) == 0) { if (!(on >> i & 1)) { on |= 1u << i; pk[i] = st[i][0]; if (!(on & ~(1u << i))) act = i; } else if (st[i][0] != pk[i]) { pk[i] = st[i][0]; act = i; } } else on &= ~(1u << i); }   /* the one that moved last plays */
        if (on && !(on >> act & 1)) for (u32 i = 0; i < 4; i++) if (on >> i & 1) { act = i; break; }
        if (on) {
            if (h) { CancelIo(h); DWORD g = 0; if (pend) GetOverlappedResult(h, ov, &g, 1); CloseHandle(h); if (hr) CloseHandle(hr); h = hr = 0; pend = 0; }
            pad_give(st[act] + 1, psn ? 2 : 1);
            if (set && g_r->pad[34] != lastvib) { lastvib = g_r->pad[34]; u16 v[2] = {(u16)lastvib, (u16)(lastvib >> 16)}; set(act, v); }
            Sleep(4); continue; }
        if (!h && psn && scan) { h = CreateFileA(g_ps_path, 0x80000000, 3, 0, 3, 0x40000000 /* OVERLAPPED */, 0); if (h == (HANDLE)-1) h = 0; else { hr = CreateFileA(g_ps_path, 0xC0000000, 3, 0, 3, 0x40000000, 0); if (hr == (HANDLE)-1) hr = 0; pst = now; for (int k = 0; k < 3; k++) psw[k] = 0; } }
        if (!h) { pad_give(0, 0); Sleep(250); continue; }
        DWORD g = 0; int bad = 0;
        if (!pend) { for (int i = 0; i < 4; i++) ov[i] = 0; ov[4] = (u32)ev; ResetEvent(ev); pend = 1; if (!ReadFile(h, rep, sizeof rep, &g, ov) && GetLastError() != 997 /* IO_PENDING */) { bad = 1; pend = 0; } }
        if (pend && WaitForSingleObject(ev, 20) == 0) { pend = 0; if (GetOverlappedResult(h, ov, &g, 0)) { usb = g == 64; if (ps_decode(rep, g, psw)) pst = now; } else bad = 1; }
        if (bad || (!psn && now - pst > 3000)) { CancelIo(h); if (pend) GetOverlappedResult(h, ov, &g, 1); CloseHandle(h); if (hr) CloseHandle(hr); h = hr = 0; pend = 0; pad_give(0, 0); Sleep(100); continue; }
        pad_give(psw, 2);
        if (hr && g_r->pad[34] != lastvib) { lastvib = g_r->pad[34]; ps_rumble(hr, usb, lastvib); } }
}
/* ---- the button icons (the prompts of the game and of our own screens) ---- */
/* g_playout (as padmap.h: action -> button), g_pctl (the controller plays), g_pps (PlayStation): set in kb_poll */
static const char *pad_name(u32 b) {   /* for our own prompts */
    static const char *const xb[16] = {"A", "B", "X", "Y", "LB", "RB", "LT", "RT", "L3", "R3", "D-pad up", "D-pad down", "D-pad left", "D-pad right", "Menu", "View"};
    static const char *const ps[16] = {"Cross", "Circle", "Square", "Triangle", "L1", "R1", "L2", "R2", "L3", "R3", "D-pad up", "D-pad down", "D-pad left", "D-pad right", "Options", "Share"};
    return (g_pps ? ps : xb)[b & 15]; }
static u32 pad_of_kb(u32 kb) {   /* the button of a sheet cell (index into g_kbv) */
    static const u8 act[14] = {0, 1, 2, 3, 4, 5, 6, 7, 14, 15, 10, 11, 12, 13}; u32 a = kb >= 5 && kb <= 18 ? act[kb - 5] : 0; return g_playout[a]; }
static f32 pd_abs(f32 v) { return v < 0 ? -v : v; }
static void padcap(u32 *dst, u32 pitch, u32 w, u32 h, u32 b) {
    static const char *const xl[16] = {"A", "B", "X", "Y", "LB", "RB", "LT", "RT", "L3", "R3", "\x16", "\x17", "\x18", "\x19", "Menu", "View"};
    static const char *const pl[16] = {"", "", "", "", "L1", "R1", "L2", "R2", "L3", "R3", "\x16", "\x17", "\x18", "\x19", "Opt", "Shr"};
    if (b > 3) { keycap(dst, pitch, w, h, (g_pps ? pl : xl)[b & 15]); return; }
    static const u32 xc[4] = {0x3C9A2E, 0xC43A30, 0x2F66C8, 0xD9A21B}, pc[4] = {0x86B6F2, 0xF2716B, 0xE493CF, 0x5FD3A6};
    f32 R = (w < h ? w : h) * 0.5f, cx = w * 0.5f, cy = h * 0.5f, rim = R * 0.12f; if (rim < 1.5f) rim = 1.5f; f32 s = R * 0.46f, th = R * 0.085f; if (th < 1) th = 1; u32 fill = g_pps ? 0x1A1D24 : xc[b];
    for (u32 y = 0; y < h; y++) for (u32 x = 0; x < w; x++) { f32 ca = 0, ck = 0, cs = 0;   /* coverage of the disc, its face, the symbol: 4x4 samples */
        for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) { f32 px = x + (i + 0.5f) * 0.25f - cx, py = y + (j + 0.5f) * 0.25f - cy, d = ms_sqrt(px * px + py * py); if (d > R) continue; ca += 1; if (d > R - rim) continue; ck += 1; if (!g_pps) continue;
            f32 ax = pd_abs(px), ay = pd_abs(py), q = 1e9f;
            if (b == 0) { f32 u = pd_abs(px - py) * 0.7071f, v = pd_abs(px + py) * 0.7071f; q = (u < v ? u : v); if ((u > v ? u : v) > s * 1.25f) q = 1e9f; }
            else if (b == 1) q = pd_abs(d - s * 1.05f);
            else if (b == 2) { f32 m = ax > ay ? ax : ay; q = pd_abs(m - s * 0.92f); }
            else { f32 y2 = py + s * 0.12f, e1 = y2 - s * 0.72f, e2 = ax * 0.866f - y2 * 0.5f - s * 0.60f; q = pd_abs(e1 > e2 ? e1 : e2); }
            if (q <= th) cs += 1; }
        if (ca <= 0) { dst[y * pitch + x] = 0; continue; }
        f32 k = ck / ca, m = ck > 0 ? cs / ck : 0; u32 o = (u32)(ca * 255.0f / 16.0f) << 24;
        for (int c = 0; c < 3; c++) { f32 fc = (f32)(fill >> (c * 8) & 255), sc = (f32)(pc[b] >> (c * 8) & 255), v = fc + (sc - fc) * m; v = v * k + 230.0f * (1 - k); o |= (u32)v << (c * 8); }
        dst[y * pitch + x] = o; }
    if (!g_pps) cap_label(dst, pitch, w, h, xl[b], 0.62f); }
