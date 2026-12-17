/* Controller input (Milestone 77): the game's XInput functions (XAPI, on top of the Xbox USB stack) are replaced
 * with jumps to these, which read the PC's controller through xinput1_4.dll, with the keyboard as a fallback.
 * XGetDevices / XGetDeviceChanges stay the game's own: they only read the gamepad type's connected bitmasks at
 * 0x37ECD0 (current, changed, previous), which XInitDevices below sets to "port 1 connected".
 *
 * Keyboard (read by bfview.exe, only while its window is in front):
 *   arrows = d-pad, Enter = START, Backspace = BACK, Space = A, Esc = B, F = X, R = Y,
 *   W/A/S/D = left stick, I/J/K/L = right stick, Q / E = left / right trigger, Z = white, C = black,
 *   1 / 3 = left / right stick click.
 * Mouse (Milestone 87; click in the window to capture it, F10 or leaving the window releases it):
 *   movement turns the character directly, left button = fire, middle button = grenade, right button held = aim mode
 *   (the game's zoom, slower mouse). */
#include "util.h"

#define NTAPI __stdcall
#define GAMEPAD_TYPE 0x37ECD0
IMP void *WINAPI LoadLibraryA(const char *);
IMP void *WINAPI GetProcAddress(void *, const char *);
void *gpu_window(void);
IMP DWORD WINAPI GetFileAttributesA(const char *);
/* switch files (loader\*.txt) looked up at most once a second each: dozens of per-frame GetFileAttributesA calls on the OneDrive folder
   cost frames. Keyed by the name literal's address. */
static DWORD fattr_cached(const char *nm) {
    static const char *k[96]; static DWORD v[96]; static u32 t[96]; static int n; u32 now = GetTickCount();
    for (int i = 0; i < n; i++) if (k[i] == nm) { if (now - t[i] > 1000) { t[i] = now; v[i] = GetFileAttributesA(nm); } return v[i]; }
    DWORD r = GetFileAttributesA(nm); if (n < 96) { k[n] = nm; v[n] = r; t[n] = now; n++; } return r; }

typedef struct { u32 packet; u16 buttons; u8 lt, rt; short lx, ly, rx, ry; } PCSTATE;
typedef struct { u16 l, r; } PCVIB;
static u32 (WINAPI *pXInputGetState)(u32, PCSTATE *);
static u32 (WINAPI *pXInputSetState)(u32, PCVIB *);
static u32 g_packet, g_last_sig, g_logged;
u32 g_last_pad[3];   /* the last state given to the game: buttons, analog A B X Y, analog black white LT RT (for the reboot log) */
/* PC XInputGetState can take milliseconds (and longer with no controller), so a thread of its own polls it
   every 4 ms (every 2 s while nothing is connected) and the game reads the copy */
/* Milestone 86: the PC controller is polled by bfview.exe and handed over in the ring (pad[30] connected, pad[31..33]
   the XINPUT_GAMEPAD, pad[34] rumble back). Polled here, a check with no controller connected loaded helper DLLs, and
   every other thread of this process stayed suspended for ~1.5 s each time (every 2 s): the sound and picture stutter. */
u32 *gpu_pad(void);
u32 *gpu_ui(void);   /* Dec 7: menu UI words (bfgl.h RING ui) */
extern void *g_player_char;
extern u32 g_online, g_mouse_on;   /* the mouse is aiming (set each XInputGetState; read by the aim-assist hooks below) */
static PCSTATE g_pc; static volatile int g_pc_ok;
static void pc_read(void) { u32 *pd = gpu_pad(); if (!pd || !pd[30]) { g_pc_ok = 0; return; } u32 w[3] = {pd[31], pd[32], pd[33]}; memcpy_(&g_pc.buttons, w, 12); g_pc_ok = 1; }

#pragma pack(push, 1)
typedef struct { u32 packet; u16 buttons; u8 analog[8]; short lx, ly, rx, ry; } XSTATE;   /* Xbox XINPUT_STATE */
#pragma pack(pop)

static void NTAPI XInitDevices_(u32 n, void *types) {
    u32 *t = (u32 *)GAMEPAD_TYPE; t[0] = 1; t[1] = 1; t[2] = 0;   /* port 1: connected, changed */
    out("  XInitDevices: gamepad on port 1"); out(" (PC controller via XInput in bfview.exe, keyboard fallback)\r\n");
}
static u32 NTAPI XInputOpen_(void *type, u32 port, u32 slot, void *params) { out("  XInputOpen port "); dec(port); out("\r\n"); return port == 0 ? 0x4A500000 + port : 0; }
static void NTAPI XInputClose_(u32 h) { }

int view_key(int vk);   /* gpu.c: the keyboard as bfview.exe sees it, while its window is in front */
static int key(int vk) { return view_key(vk); }
static short axis(int neg, int pos) { return (short)(pos ? 32767 : neg ? -32768 : 0); }
static int readable(const void *p, u32 n);
/* Milestone 96 probe (menuprobe.txt): where the menu system keeps the open menus. The menu system is [[0x469b58]+8]->vfunc 0x78
   (TriggerMenu_Open sends it message 0x15 = open menu by name). Every 2 s: each pointer field of it (and one level deeper)
   whose object holds a known menu name hash within its first 0x80 bytes is logged with the offsets. */
static const u32 g_menu_hashes[] = {0xf745f94a, 0xf6551df5, 0xf228042f, 0xfdbbd519, 0xf9728897, 0x1854a812, 0xec00d7fa, 0xe61ae053, 0x14761942, 0x16ddaa42, 0xf7b53d0d, 0xff959b89, 0xe13a3df2, 0xe3366b5d, 0x0130d4e8, 0x1ca7cb7b, 0xeff8bf10, 0xfa2e32b7, 0xebad668d, 0xe3cb03c9, 0xedfe1721, 0x03046cea, 0x105c24bb, 0xe37b5c35, 0x1a6884c5, 0xe5a73e1d, 0xfdcd29b4, 0xf3b06f04, 0x135e17fc, 0x15d8de40, 0xecf59471, 0x0d441c5c, 0x1f05fbd7, 0xe8e14fcf, 0x0ec41ef2, 0x0cfeaf6f, 0x14539172, 0xe7c4ccb0, 0x16043841, 0xf4059fd2, 0x07ba31d5, 0xe2a3c814, 0xf5750fe9, 0x1d6f7c4e, 0x12ba26a5, 0x01ccac63, 0xfdcf2801, 0xebb7c7d6, 0xf4fe7eb7, 0xe3976152, 0x0ae93fa4, 0xf2b3b861, 0x17b116b5, 0xfe55e38f, 0xe83f2e8a, 0xf0ea44dc, 0xebe31566, 0xe2e425f0, 0x0680b053, 0x0f8780c5, 0x148ed17f, 0x1d89e1e9, 0x0736fc78, 0x0e31ccee};
static int is_menu_hash(u32 v) { for (u32 i = 0; i < sizeof g_menu_hashes / 4; i++) if (g_menu_hashes[i] == v) return 1; return 0; }
u8 *menu_system(void) {
    u32 a = *(u32 *)0x469b58; if (!a || !readable((void *)(a + 8), 4)) return 0; u8 *ui = *(u8 **)(a + 8); if (!ui || !readable(ui, 4)) return 0;
    u32 *vt = *(u32 **)ui; if (!readable(vt + 0x78 / 4, 4)) return 0;
    return ((u8 *(__thiscall *)(void *))vt[0x78 / 4])(ui); }
/* Milestone 103 probe (menusel.txt): the top menu object (the list's last node +8) every 150 ms: its small whole numbers (< 64)
   that changed since the last look, and the same one level down (pointer fields to readable memory) -> the log */
static u8 *menu_top(void);
void menu_sel_probe(void) {
    {   /* Milestone 103: the open menu's busy flag (+0x88: 1 while it animates a move, 0 when it takes the next press) for the
           viewer's mouse stepping: RING pad[57] = 1 + flag (0 = no menu) */
        u32 *pd = gpu_pad(); if (pd) { u32 st = 0; u8 *m = menu_system();
            (void)m; u8 *mo = menu_top(); if (mo && readable(mo + 0x88, 4)) st = 1 + (*(u32 *)(mo + 0x88) ? 1 : 0);
            pd[57] = st; } }
    static u32 on = 2, tl; if (on == 2) on = fattr_cached("menusel.txt") != 0xFFFFFFFF; if (!on) return;
    u32 now = GetTickCount(); if (now - tl < 150) return; tl = now;
    u8 *m = menu_system(); if (!m || !readable(m + 8, 4)) return; u8 *sen = *(u8 **)(m + 8); if (!sen || !readable(sen + 4, 4)) return;
    u8 *node = *(u8 **)(sen + 4); if (!node || node == sen || !readable(node + 8, 4)) return; u8 *menu = *(u8 **)(node + 8); if (!menu || !readable(menu, 0x400)) return;
    static u8 *lastm; static u32 snap[0x100], sub[0x40][0x40]; static u32 subp[0x40]; static u32 nl;
    if (menu != lastm) { lastm = menu; out("  [menusel] menu "); hex((u32)menu); out(" name "); hex(*(u32 *)(menu + 0x24)); out("\r\n"); for (int i = 0; i < 0x100; i++) snap[i] = ((u32 *)menu)[i]; for (int i = 0; i < 0x40; i++) subp[i] = 0; return; }
    if (nl > 600) return;
    /* small numbers (< 64) and pointers (0x8xxxxxxx) that changed; floats (animations) are left out */
    #define PTRV(a) (((a) >= 0x00100000u && (a) < 0x04000000u) || ((a) >= 0x80000000u && (a) < 0x84000000u))   /* menu objects live at 0x06xxxxxx-style low addresses too */
    #define INTERESTING(a, b) (((a) < 64 && (b) < 64) || (PTRV(a) && PTRV(b)) || ((a) >= 0x04000000u && (a) < 0x08000000u && (b) >= 0x04000000u && (b) < 0x08000000u))
    for (int i = 0; i < 0x100; i++) { u32 v = ((u32 *)menu)[i]; if (v != snap[i] && INTERESTING(v, snap[i]) && i != 0x88 / 4) { nl++; out("  [menusel] +"); hex(i * 4); out(" "); hex(snap[i]); out(" -> "); hex(v); out("\r\n"); } snap[i] = v; }
    for (int i = 0; i < 0x40; i++) { u32 p = ((u32 *)menu)[i]; if (p < 0x00100000u || (p >= 0x08000000u && p < 0x80000000u) || p >= 0x84000000u || !readable((void *)p, 0x100)) continue;
        if (subp[i] != p) { subp[i] = p; for (int k = 0; k < 0x40; k++) sub[i][k] = ((u32 *)p)[k]; continue; }
        for (int k = 0; k < 0x40; k++) { u32 v = ((u32 *)p)[k]; if (v != sub[i][k] && INTERESTING(v, sub[i][k])) { nl++; out("  [menusel] +"); hex(i * 4); out("->+"); hex(k * 4); out(" "); hex(sub[i][k]); out(" -> "); hex(v); out("\r\n"); } sub[i][k] = v; } }
    #undef INTERESTING
    #undef PTRV
    }
static void menu_probe(void) {
    static u32 on = 2, tl, n; u32 nw = GetTickCount(); if (on == 2) on = fattr_cached("menuprobe.txt") != 0xFFFFFFFF; if (!on || nw - tl < 1000) return; tl = nw; n++;
    u8 *m = menu_system(); if (!m || !readable(m, 0x200)) { out("  [menuprobe] no menu system\r\n"); return; }
    {   /* the open menus: a list at system +4 (sentinel node [system+8]; nodes: +0 next, +4 prev, +8 menu object), pushed at the back by vfunc 0 */
        u8 *sen = *(u8 **)(m + 8); out("  [menulist]"); int k = 0;
        if (readable(sen, 12)) for (u8 *nd = *(u8 **)sen; nd && nd != sen && k < 8 && readable(nd, 12); nd = *(u8 **)nd, k++) { u8 *mo = *(u8 **)(nd + 8); out(" menu "); hex((u32)mo);
            if (readable(mo, 0x200)) for (u32 q = 0; q < 0x200; q += 4) if (is_menu_hash(*(u32 *)(mo + q))) { out(" +"); hex(q); out("="); hex(*(u32 *)(mo + q)); } }
        out("\r\n"); }
    out("  [menuprobe] system "); hex((u32)m); { u32 *vt = *(u32 **)m; out(" vtable "); hex((u32)vt); if (readable(vt, 0x40)) for (int k = 0; k < 16; k++) { out(" "); hex(vt[k]); } } out(":");
    for (u32 o = 4; o < 0x400; o += 4) { if (is_menu_hash(*(u32 *)(m + o))) { out(" +"); hex(o); out("="); hex(*(u32 *)(m + o)); }
        u8 *p = *(u8 **)(m + o); if ((u32)p < 0x01000000 || (u32)p > 0x7FFE0000u || !readable(p, 0x200)) continue;   /* heap only (not code / vtables) */
        for (u32 q = 0; q < 0x200; q += 4) if (is_menu_hash(*(u32 *)(p + q))) { out(" +"); hex(o); out("->+"); hex(q); out("="); hex(*(u32 *)(p + q)); }
        for (u32 q = 0; q < 0x100; q += 4) { u8 *p2 = *(u8 **)(p + q); if ((u32)p2 < 0x01000000 || (u32)p2 > 0x7FFE0000u || !readable(p2, 0x200)) continue;
            for (u32 r = 0; r < 0x200; r += 4) if (is_menu_hash(*(u32 *)(p2 + r))) { out(" +"); hex(o); out("->+"); hex(q); out("->+"); hex(r); out("="); hex(*(u32 *)(p2 + r)); } } }
    out("\r\n"); }
/* ---- Milestone 96: key bindings, and the KEY BINDINGS screen in the pause menu ----
   g_kb[] holds one key (Windows virtual-key code, mouse buttons included) per action; loader\keybinds.txt keeps them (one
   "code" per line, in action order). Enter is always START too, so the menus can be reached whatever is bound.
   The screen (menu KB_MENU, added to the menus file by tools\kbmenu_patch.py) is a copy of the Controls help panel: while it
   is the top menu, this code owns the keyboard (the game gets no input): Up/Down (or W/S) choose a line, Enter/Space waits for
   the new key (Esc cancels), Esc/Backspace leaves (the game gets an A press, which closes the panel). The list is drawn into the
   panel's message control (named KB_MSG) with the game's UIText_SetText (0x10A7D0: esi = control, edi = UTF-16 text). */
#define KB_MENU 0x4b42a002u
#define KB_MSG 0x4b42a005u
enum { KB_FWD, KB_BACKW, KB_LEFT, KB_RIGHT, KB_SPRINT, KB_A, KB_B, KB_X, KB_Y, KB_WHITE, KB_BLACK, KB_LT, KB_RT, KB_START, KB_BACKBTN,
       KB_DUP, KB_DDOWN, KB_DLEFT, KB_DRIGHT, KB_L3, KB_R3, KB_INTERACT, KB_N };
static int g_x_src;   /* what pressed X from the keyboard: 1 Reload, 2 Interact (0: nothing / the controller) */
static int interact_target(void);
static const char *const g_kb_label[KB_N] = {"Move forward", "Move back", "Move left", "Move right", "Sprint", "Jump / accept (A)",
    "Inventory / back (B)", "Reload (X)", "Switch weapon (Y)", "Special skill (White)", "Medkit (Black)", "Use item (left trigger)",
    "Fire (right trigger)", "Pause (START)", "Objectives (BACK)", "Squad: up (D-pad)", "Squad: down (D-pad)", "Squad: left (D-pad)",
    "Squad: right (D-pad)", "Crouch (on / off)", "Zoom", "Interact / pick up"};
static const u8 g_kb_default[KB_N] = {'W', 'S', 'A', 'D', 0xA0, 0x20, 'V', 'F', 'R', 'Z', 'C', 'Q', 0x01, 0x1B, 0x08, 0x26, 0x28, 0x25, 0x27, '1', 0, 'E'};   /* Zoom has no key any more (user, Dec 15): aiming a scoped gun zooms */
#define KB_HID(row) ((row) == KB_START + 1 || (row) == KB_R3 + 1)   /* not in the list */
static u8 g_kb[KB_N]; static int g_kb_loaded;
static void kb_load(void) {
    if (g_kb_loaded) return; g_kb_loaded = 1; for (int i = 0; i < KB_N; i++) g_kb[i] = g_kb_default[i];
    IMP HANDLE WINAPI CreateFileA(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE); IMP BOOL WINAPI ReadFile(HANDLE, void *, DWORD, DWORD *, void *); IMP BOOL WINAPI CloseHandle(HANDLE);
    HANDLE f = CreateFileA("keybinds.txt", 0x80000000, 1, 0, 3, 0x80, 0); if (f == (HANDLE)-1) return;
    char t[512]; DWORD n = 0; ReadFile(f, t, 511, &n, 0); CloseHandle(f); int k = 0, v = 0, any = 0;
    for (DWORD i = 0; i <= n && k < KB_N; i++) { char c = i < n ? t[i] : 10; if (c >= 0x30 && c <= 0x39) { v = v * 10 + c - 0x30; any = 1; } else if (c == 10) { if (any && v > 0 && v < 256) g_kb[k] = (u8)v; if (any || c == 10) k++; v = 0; any = 0; } }
    if (k < KB_N && g_kb[KB_RT] == 'E') g_kb[KB_RT] = 0x01;   /* a file from before Interact (E): its old default Fire on E moves to the left button */
    g_kb[KB_R3] = 0; g_kb[KB_START] = 0x1B;   /* Milestone 97: Pause (START) is always Esc (user); it is not in the list (Enter is START too) */
    out("  [keybinds] loaded keybinds.txt\r\n"); }
static void kb_save(void) {
    IMP HANDLE WINAPI CreateFileA(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE); IMP BOOL WINAPI WriteFile(HANDLE, const void *, DWORD, DWORD *, void *); IMP BOOL WINAPI CloseHandle(HANDLE);
    char t[1400]; u32 q = 0;
    for (int i = 0; i < KB_N; i++) { u32 v = g_kb[i]; char d[4]; int z = 0; do d[z++] = (char)(0x30 + v % 10); while (v /= 10); while (z) t[q++] = d[--z];
        t[q++] = 0x20; t[q++] = 0x23; t[q++] = 0x20; for (const char *l = g_kb_label[i]; *l; l++) t[q++] = *l; t[q++] = 13; t[q++] = 10; }
    HANDLE f = CreateFileA("keybinds.txt", 0x40000000, 0, 0, 2, 0x80, 0); if (f == (HANDLE)-1) return; DWORD w; WriteFile(f, t, q, &w, 0); CloseHandle(f); }
static int g_inmode_pad(void); static int kb_key(int a) { kb_load(); return g_kb[a] && !(g_kb[a] <= 6 && g_inmode_pad()) && key(g_kb[a]); }   /* (the mouse buttons do nothing while CONTROLLER is chosen) */
static const char *kb_name(u32 vk, char *buf) {   /* a short readable name for a virtual-key code */
    static const struct { u8 vk; const char *n; } t[] = {{0x01, "Left mouse"}, {0x02, "Right mouse"}, {0x04, "Middle mouse"}, {0x05, "Mouse 4"}, {0x06, "Mouse 5"},
        {0x0E, "Wheel up"}, {0x0F, "Wheel down"},   /* from bfview.exe: a wheel notch is a short press of these */
        {0x08, "Backspace"}, {0x09, "Tab"}, {0x0D, "Enter"}, {0x10, "Shift"}, {0x11, "Ctrl"}, {0x12, "Alt"}, {0x14, "Caps Lock"}, {0x1B, "Esc"}, {0x20, "Space"},
        {0x21, "Page Up"}, {0x22, "Page Down"}, {0x23, "End"}, {0x24, "Home"}, {0x25, "Left"}, {0x26, "Up"}, {0x27, "Right"}, {0x28, "Down"}, {0x2D, "Insert"}, {0x2E, "Delete"},
        {0xA0, "Left Shift"}, {0xA1, "Right Shift"}, {0xA2, "Left Ctrl"}, {0xA3, "Right Ctrl"}, {0xA4, "Left Alt"}, {0xA5, "Right Alt"},
        {0xBA, ";"}, {0xBB, "="}, {0xBC, ","}, {0xBD, "-"}, {0xBE, "."}, {0xBF, "/"}, {0xC0, "`"}, {0xDB, "["}, {0xDC, "\\"}, {0xDD, "]"}, {0xDE, "'"}};
    for (u32 i = 0; i < sizeof t / sizeof t[0]; i++) if (t[i].vk == vk) return t[i].n;
    if ((vk >= 0x30 && vk <= 0x39) || (vk >= 0x41 && vk <= 0x5A)) { buf[0] = (char)vk; buf[1] = 0; return buf; }
    if (vk >= 0x60 && vk <= 0x69) { buf[0] = 'N'; buf[1] = 'u'; buf[2] = 'm'; buf[3] = ' '; buf[4] = (char)(0x30 + vk - 0x60); buf[5] = 0; return buf; }
    if (vk >= 0x70 && vk <= 0x7B) { u32 f = vk - 0x6F; buf[0] = 'F'; if (f >= 10) { buf[1] = '1'; buf[2] = (char)(0x30 + f - 10); buf[3] = 0; } else { buf[1] = (char)(0x30 + f); buf[2] = 0; } return buf; }
    if (!vk) return "(none)";
    buf[0] = 'K'; buf[1] = 'e'; buf[2] = 'y'; buf[3] = ' '; { u32 v = vk; buf[4] = (char)(0x30 + v / 100); buf[5] = (char)(0x30 + v / 10 % 10); buf[6] = (char)(0x30 + v % 10); buf[7] = 0; } return buf; }
u8 *menu_system(void);
/* Dec 4 (eighth match: "when he pauses it shouldn't affect other players"). Online every PC has every player's menus: the game opens the pause menu for
   whoever pressed START, and one of a player on another PC (menu +0x28 bit 0x20, passed on to the menus opened from it at 0xFC2C0) is kept 2048 px off the
   screen and makes no sound. The loader took those for this PC's own: the friend's pause stopped this player's mouse, his KEY BINDINGS screen took the
   keyboard and its keys could be changed from here. Only this PC's own menus count. */
static int menu_mine(u8 *mo) {   /* mo: readable to +0x68 */
    if (!g_online) return 1;
    int other = (mo[0x28] & 0x20) != 0; u32 dv = *(u32 *)(mo + 0x60) - 8;   /* the menu's device: player + 8. That player's controller: [[[0x469948] + 0x22C + n * 4] + 0xC4] + 0xBC, 4 = on another PC (the game's test, 0x8B880) */
    if (!other && dv >= 1 && dv <= 8) { u8 *w = *(u8 **)0x469948; if (w && readable(w + 0x22C + dv * 4, 4)) { u8 *q = *(u8 **)(w + 0x22C + dv * 4); if (q && readable(q + 0xC4, 4)) { u8 *c = *(u8 **)(q + 0xC4); if (c && readable(c + 0xBC, 4) && *(u32 *)(c + 0xBC) == 4) other = 1; } } }
    if (other) { static u32 last, nl; u32 nm = *(u32 *)(mo + 0x24); if (nm != last && nl < 40) { last = nm; nl++; out("  [pause] menu "); hex(nm); out(" belongs to a player on another PC: left alone\r\n"); } }
    return !other; }
static u8 *menu_top(void) {   /* this PC's top (most recently opened) menu object, or 0; its name hash is at +0x24 */
    u8 *m = menu_system(); if (!m || !readable(m + 8, 4)) return 0; u8 *sen = *(u8 **)(m + 8); if (!sen || !readable(sen, 12)) return 0;
    int k = 0; for (u8 *nd = *(u8 **)(sen + 4); nd && nd != sen && k < 32 && readable(nd, 12); nd = *(u8 **)(nd + 4), k++) { u8 *mo = *(u8 **)(nd + 8); if (!mo || !readable(mo, 0x68)) return 0; if (menu_mine(mo)) return mo; }
    return 0; }
static int menu_is_open(u32 name) {   /* a menu of this name is open on this PC, on top or under others */
    u8 *m = menu_system(); if (!m || !readable(m + 8, 4)) return 0; u8 *sen = *(u8 **)(m + 8); if (!sen || !readable(sen, 12)) return 0;
    int k = 0; for (u8 *nd = *(u8 **)sen; nd && nd != sen && k < 32 && readable(nd, 12); nd = *(u8 **)nd, k++) { u8 *mo = *(u8 **)(nd + 8); if (mo && readable(mo, 0x68) && *(u32 *)(mo + 0x24) == name && menu_mine(mo)) return 1; }
    return 0; }
static int kb_text_ok(u8 *p) {   /* the control's text (string at +0x60) still reads "Load" (the panel's starting text): inline or through a pointer */
    if (!readable(p + 0x60, 0x10)) return 0;
    for (u32 o = 0x60; o < 0x70; o += 2) { u16 *w = (u16 *)(p + o); if (w[0] == 'L' && w[1] == 'o' && w[2] == 'a' && w[3] == 'd') return 1; }
    for (u32 o = 0x60; o < 0x70; o += 4) { u16 *w = *(u16 **)(p + o); if ((u32)w > 0x10000 && (u32)w < 0x7FFE0000u && readable(w, 8) && w[0] == 'L' && w[1] == 'o' && w[2] == 'a' && w[3] == 'd') return 1; }
    return 0; }
static void kb_dump(u8 *p) {   /* probe: where a control keeps its text - inline UTF-16 "Load" or a pointer to it, within 0x200 bytes; and its vtable */
    out("  [keybinds] control "); hex((u32)p); out(" vtable "); hex(*(u32 *)p); out(" text:");
    for (u32 o = 0; o < 0x200; o += 2) { if (!readable(p + o, 8)) break; u16 *w = (u16 *)(p + o); if (w[0] == 'L' && w[1] == 'o' && w[2] == 'a' && w[3] == 'd') { out(" inline +"); hex(o); } }
    for (u32 o = 0; o < 0x200; o += 4) { if (!readable(p + o, 4)) break; u16 *w = *(u16 **)(p + o); if ((u32)w > 0x10000 && (u32)w < 0x7FFE0000u && readable(w, 8) && w[0] == 'L' && w[1] == 'o' && w[2] == 'a' && w[3] == 'd') { out(" ptr at +"); hex(o); }
        u8 *q = *(u8 **)(p + o); if ((u32)q > 0x01000000 && (u32)q < 0x7FFE0000u && readable(q, 0x40)) for (u32 r = 0; r < 0x40; r += 4) { u16 *w2 = *(u16 **)(q + r); if ((u32)w2 > 0x10000 && (u32)w2 < 0x7FFE0000u && readable(w2, 8) && w2[0] == 'L' && w2[1] == 'o' && w2[2] == 'a' && w2[3] == 'd') { out(" ptr at +"); hex(o); out("->+"); hex(r); } } }
    out("\r\n"); }
static u8 *kb_find_msg(u8 *mo) {   /* the message control of the open screen: an object reachable from the menu that holds KB_MSG */
    for (u32 o = 0; o < 0x400; o += 4) { if (!readable(mo + o, 4)) break; u8 *p = *(u8 **)(mo + o); if ((u32)p < 0x01000000 || (u32)p > 0x7FFE0000u || !readable(p, 0x100)) continue;
        for (u32 q = 0; q < 0x100; q += 4) if (*(u32 *)(p + q) == KB_MSG) { int ok = kb_text_ok(p); out("  [keybinds] message control at menu+"); hex(o); out(" (name at +"); hex(q); out(ok ? ") text found\r\n" : ") text NOT found\r\n"); if (ok) return p; }
        for (u32 q = 0; q < 0x100; q += 4) { u8 *p2 = *(u8 **)(p + q); if ((u32)p2 < 0x01000000 || (u32)p2 > 0x7FFE0000u || !readable(p2, 0x100)) continue;
            for (u32 r = 0; r < 0x100; r += 4) if (*(u32 *)(p2 + r) == KB_MSG) { int ok = kb_text_ok(p2); kb_dump(p2); out("  [keybinds] message control at menu+"); hex(o); out("->+"); hex(q); out(" (name at +"); hex(r); out(ok ? ") text found\r\n" : ") text NOT found\r\n"); if (ok) return p2; } } }
    return 0; }
static void ui_set_text(u8 *ctl, const u16 *text) {
    u32 fn = 0x10A7D0;
    __asm__ volatile("pushl %%ebp\n\t pushl %%ebx\n\t call *%%eax\n\t popl %%ebx\n\t popl %%ebp" : "+S"(ctl), "+D"(text), "+a"(fn) : : "ecx", "edx", "memory", "cc"); }
/* the screen's text lives in the loaded string table (the control holds no copy; it is looked up when drawn): every UTF-16
   copy of the starting text "Loading key bindings..." (1223 characters, padded with spaces by kbmenu_patch.py) is found once by
   scanning the game's memory and then overwritten in place, padded with spaces to the same length */
#define KB_BODY_LEN 1223
#define KB_NCOPY 48
static u16 *g_kb_str[KB_NCOPY]; static int g_kb_nstr = -1; static u32 g_kb_cap[KB_NCOPY];
static u16 g_kb_w[1600];   /* the text we build (its own copy must not be mistaken for the game's) */
typedef struct { u32 base, abase, aprot; u32 size, state, prot, type; } MBI_;
IMP u32 WINAPI VirtualQuery(const void *, void *, u32);
static int kb_match16(const u8 *p, const char *pat) { for (int k = 0; pat[k]; k++) if (p[2 * k] != (u8)pat[k] || p[2 * k + 1]) return 0; return 1; }
/* Dec 15: three texts: 0 the hints and "Play with", 1 KEY BINDINGS (left), 2 BUTTON LAYOUT (right). What each starts with: as loaded, then as we write it */
static const char *const g_kb_orig[3] = {"Loading the controls...", "Loading key bindings...", "Loading button layout..."}; static u8 g_kb_sl[KB_NCOPY];
static int kb_slot(const u8 *p) { return kb_match16(p, g_kb_orig[0]) || kb_match16(p, "Arrows: choose") || kb_match16(p, "Press the new ") ? 0 : kb_match16(p, g_kb_orig[1]) || kb_match16(p, "KEY BINDINGS") ? 1 : kb_match16(p, g_kb_orig[2]) || kb_match16(p, "BUTTON LAYOUT") ? 2 : -1; }
static void kb_find_strings(void) {   /* every committed readable region of the process; UTF-16 copies are used, narrow ones only logged.
       The text starts with the panel's original words, or with one of our own list headers once it has been written. */
    g_kb_nstr = 0;
    for (u32 a = 0x10000; a < 0xF0000000u; ) {
        MBI_ m; if (!VirtualQuery((void *)a, &m, sizeof m)) break; u32 next = m.base + m.size; if (next <= a) break;
        if (m.state == 0x1000 && (m.prot & 0xEE) && !(m.prot & 0x101)) {   /* committed; readable; not guard / no-access */
            u8 *p = (u8 *)m.base; u32 n = m.size;
            for (u32 i = 0; i + 48 < n; i++) if (p[i + 1] == 0 && p[i + 3] == 0 && ((p[i] == 'L' && p[i + 2] == 'o') || (p[i] == 'A' && p[i + 2] == 'r') || (p[i] == 'P' && p[i + 2] == 'r') || (p[i] == 'K' && p[i + 2] == 'E') || (p[i] == 'B' && p[i + 2] == 'U'))) {   /* UTF-16 only */
                { int slot = kb_slot(p + i), ok = slot >= 0;
                    /* Milestone 97: only the full padded buffer (the string table's): inside the Xbox's memory, a 0 right after
                       character 1223 is not required (unknown layout), but spaces just before it are. A shorter copy the game makes to draw the text was also matched;
                       writing 1223 characters into it overran it (crash) and showed both texts at once (double overlay). */
                    /* each copy is written only up to its own end (its 0): the copy the menu draws from is made when it opens and
                       can be shorter than the string table's padded one */
                    u16 *d = (u16 *)(p + i); u32 da = (u32)d, cap = 0;
                    if (ok && (da < 0x10000 || da >= 0x84000000u || (i & 1))) ok = 0;
                    if (ok && da >= (u32)g_kb_w && da < (u32)(g_kb_w + 1600)) ok = 0;   /* our own text buffer */
                    if (ok) { while (cap < KB_BODY_LEN && i + cap * 2 + 2 <= n && d[cap]) cap++; if (cap < 40) ok = 0; }
                    if (ok && g_kb_nstr < KB_NCOPY) { g_kb_sl[g_kb_nstr] = (u8)slot; g_kb_cap[g_kb_nstr] = cap; g_kb_str[g_kb_nstr++] = d; out("  [keybinds] screen text (UTF-16) at "); hex(da); out(", "); dec(cap); out(" characters\r\n"); } }
            } }
        a = next; }
    if (!g_kb_nstr) out("  [keybinds] screen text not found in memory\r\n"); }
static int kb_write_text(int slot, const u16 *t) {   /* writes every copy that still starts with one of our texts; returns how many */
    int done = 0;
    for (int s = 0; s < g_kb_nstr; s++) { u16 *d = g_kb_str[s]; u32 cap = g_kb_cap[s]; if (!readable(d, cap * 2)) continue;
        if (g_kb_sl[s] != slot || kb_slot((u8 *)d) != slot) continue;
        u32 i = 0; for (; t[i] && i < cap; i++) d[i] = t[i]; int pad = kb_match16((const u8 *)t, "Loading "); for (; i < cap; i++) d[i] = pad ? ' ' : 0; done++; }   /* closed: the spaces that keep the room; open: ended at once (each space was drawn like a letter: 8000 draws, 27 fps) */
          /* never past the copy's own length */
    return done; }
#include "padmap.h"
static int g_inmode_pad(void) { return g_inmode == 2 && g_ctl; }
static int g_kb_first[2] = {1, 1};   /* the first row shown in each column */
static int g_kb_open;   /* our screen is the top menu: the game gets no keyboard input */
static void kb_screen(u16 *pb, u8 *an, XSTATE *s) {
    static u8 *ctl, *last_mo; static int cur, waiting, dirty, closing, page; static u8 prev[256], need_release; static u32 close_until, pprev, last_look;   /* page = the column: 0 KEY BINDINGS, 1 BUTTON LAYOUT; cur 0 = the "Play with" line, then 1 + the action */
    u8 *mo = menu_top(); u32 top = mo ? *(u32 *)(mo + 0x24) : 0; u32 now = GetTickCount();
    if (now < close_until) { an[0] = 255; *pb = 0; return; }   /* the A press that closes the panel */
    if (top != KB_MENU) {
        /* Milestone 97: on closing, the original one-line text goes back into the string table. The menu splits its text into one
           buffer per line when it opens: with our list (several lines) in the table, the next opening had a buffer per line and
           only the first could be found, so the screen did not change any more. With one line, every opening is like the first. */
        if (g_kb_open && g_kb_nstr > 0) {
            int m = 0; for (int s = 0; s < g_kb_nstr; s++) if (g_kb_cap[s] == KB_BODY_LEN) { g_kb_sl[m] = g_kb_sl[s]; g_kb_str[m] = g_kb_str[s]; g_kb_cap[m] = g_kb_cap[s]; m++; } g_kb_nstr = m;   /* full-length copies only: the menu's per-line pieces are freed when it closes */
            for (int z = 0; z < 3; z++) { u16 t[32]; int k = 0; for (; g_kb_orig[z][k]; k++) t[k] = (u8)g_kb_orig[z][k]; t[k] = 0; kb_write_text(z, t); } out("  [keybinds] screen closed: text reset\r\n"); }
        g_kb_open = 0; last_mo = 0; ctl = 0; waiting = 0; return; }
    kb_load();
    if (mo != last_mo) { last_mo = mo; ctl = 0; kb_find_strings(); cur = 0; waiting = closing = 0; page = g_ctl != 0; dirty = 1; g_kb_first[0] = g_kb_first[1] = 1; need_release = 1; (void)kb_find_msg; }   /* found again at every opening: the menu's own copies are made anew */
    g_kb_open = 1;
    u8 down[256]; int any = g_padm != 0; for (int k = 1; k < 256; k++) { down[k] = (u8)key(k); if (down[k]) any = 1; }
    u32 pm = g_padm; if (s->ly > 16000) pm |= 1u << PB_UP; if (s->ly < -16000) pm |= 1u << PB_DOWN; if (s->lx < -16000) pm |= 1u << PB_LEFT; if (s->lx > 16000) pm |= 1u << PB_RIGHT;
    if (g_kb_nstr >= 0 && !g_padm && (down['W'] || down['A'] || down['S'] || down['D'])) pm = 0;   /* (the keys moved the stick values, not the controller) */
    if (need_release) { if (!any) need_release = 0; for (int k = 0; k < 256; k++) prev[k] = down[k]; pprev = pm; *pb = 0; for (int i = 0; i < 8; i++) an[i] = 0; s->lx = s->ly = s->rx = s->ry = 0; return; }
    #define PRESSED(k) (down[k] && !prev[k])
    #define PADP(b) ((pm & ~pprev) >> (b) & 1)
    if (closing) { if (!any) { closing = 0; close_until = now + 150; } }   /* once the key is up: held, it would go on into the pause menu */
    else if (waiting) {
        if (PRESSED(0x1B) || (page == 0 && PADP(PB_B))) { waiting = 0; dirty = 1; }
        else if (page == 0) { for (int k = 1; k < 256; k++) if (PRESSED(k) && k != 0x10 && k != 0x11 && k != 0x12) {   /* the plain Shift/Ctrl/Alt codes come with the left/right ones */
            g_kb[cur - 1] = (u8)k; waiting = 0; dirty = 1; kb_save(); out("  [keybinds] "); out(g_kb_label[cur - 1]); out(" -> "); { char nb[16]; out(kb_name(k, nb)); } out("\r\n"); break; } }
        else { for (int k = 0; k < PB_N; k++) if ((g_padm & ~pprev) >> k & 1) {   /* a button has one job: the action that had it gets this one's old button */
            u8 old = g_pl[cur - 1]; for (int j = 0; j < PB_N; j++) if (g_pl[j] == k) g_pl[j] = old; g_pl[cur - 1] = (u8)k; waiting = 0; dirty = 1; pl_save(); out("  [pad] "); out(g_pa_label[cur - 1]); out(" -> "); out(pb_name((u32)k)); out("\r\n"); break; } }
    } else {
        int n = page ? PB_N + 1 : KB_N + 1;
        if (PRESSED(0x26) || PRESSED('W') || PADP(PB_UP)) { cur = cur > 0 ? cur - 1 : n - 1; if (!page && KB_HID(cur)) cur--; dirty = 1; }   /* Pause (START) is skipped: always Esc */
        if (PRESSED(0x28) || PRESSED('S') || PADP(PB_DOWN)) { cur = cur < n - 1 ? cur + 1 : 0; if (!page && KB_HID(cur)) cur++; dirty = 1; }
        if (PRESSED(0x25) || PRESSED(0x27) || PRESSED('A') || PRESSED('D') || PADP(PB_LEFT) || PADP(PB_RIGHT)) { int r = cur - g_kb_first[page]; page ^= 1; n = page ? PB_N + 1 : KB_N + 1; if (cur) { cur = g_kb_first[page] + r; if (!page && cur >= KB_START + 1) cur++; if (cur > n - 1) cur = n - 1; if (cur < 1) cur = 1; if (!page && KB_HID(cur)) cur++; } dirty = 1; }   /* across, to the row beside it */
        if ((PRESSED(0x0D) || PRESSED(0x20) || PADP(PB_A)) && g_kb_nstr > 0) {   /* never rebind blind: only while the list can be shown */
            if (cur) waiting = 1; else { g_inmode = (g_inmode + 1) % 3; pl_save(); out("  [pad] play with: "); out(g_inmode == 0 ? "auto\r\n" : g_inmode == 1 ? "keyboard and mouse\r\n" : "controller\r\n"); } dirty = 1; }
        if (PRESSED(0x1B) || PRESSED(0x08) || PADP(PB_B)) closing = 1;
        if (!page && PRESSED('R') && (down[0xA2] || down[0xA3])) { for (int i = 0; i < KB_N; i++) g_kb[i] = g_kb_default[i]; kb_save(); dirty = 1; }   /* Left Ctrl + R: defaults */
        if (page && ((PRESSED('R') && (down[0xA2] || down[0xA3])) || PADP(PB_Y))) { for (int i = 0; i < PB_N; i++) g_pl[i] = g_pl_default[i]; pl_save(); dirty = 1; }
    }
    pprev = pm; { u32 *ui = gpu_ui(); u32 look = g_ctl | (ui ? ui[220] << 1 : 0); if (look != last_look) { last_look = look; dirty = 1; } }   /* another controller, or the keyboard again: the prompts follow */
    for (int k = 0; k < 256; k++) prev[k] = down[k];
    *pb = 0; for (int i = 0; i < 8; i++) an[i] = 0; s->lx = s->ly = s->rx = s->ry = 0;
    if (dirty && g_kb_nstr > 0) { dirty = 0; int wrote = 0;   /* the hints, then the two lists: a heading and 10 rows each */
        u16 *w = g_kb_w; u32 q; char nb[16]; u32 *ui = gpu_ui(); u32 kind = ui ? ui[220] : 0;
        #define PUTS(str) { for (const char *c_ = (str); *c_ && q < 1200; c_++) w[q++] = (u8)*c_; }
        #define PUTC(str) { for (const char *c_ = (str); *c_ && q < 1200 && !(c_[0] == ' ' && c_[1] == '('); c_++) w[q++] = (u8)*c_; }   /* without what is in brackets: the columns are narrow */
        for (int z = 0; z < 3; z++) { q = 0;
            if (!z) {
                if (waiting) { PUTS(page ? "Press the new button for: " : "Press the new key for: ") PUTC(page ? g_pa_label[cur - 1] : g_kb_label[cur - 1]) PUTS(page ? "\n(Esc cancels)\n" : g_ctl ? "\n(Esc or B cancels)\n" : "\n(Esc cancels)\n") }
                else { PUTS("Arrows: choose   ") if (g_ctl) { PUTS(pb_name(PB_A)) PUTS(": change   ") PUTS(pb_name(PB_B)) PUTS(": back") if (page) { PUTS("   ") PUTS(pb_name(PB_Y)) PUTS(": defaults") } } else PUTS("Enter: change   Esc: back   Ctrl + R: defaults")
                    PUTS(kind == 2 ? "\nController: PLAYSTATION\n" : kind == 1 ? "\nController: XBOX\n" : "\nController: none connected\n") }
                PUTS(cur ? "   Play with:  " : "> Play with:  ") PUTS(g_inmode == 0 ? "AUTO (the one used last)" : g_inmode == 1 ? "KEYBOARD AND MOUSE" : "CONTROLLER") PUTS("\n") }
            else { int pg = z - 1, vis[40], nv = 0, vc = -1, n = pg ? PB_N + 1 : KB_N + 1; for (int i = 1; i < n; i++) if (pg || !KB_HID(i)) { if (i == cur && pg == page) vc = nv; vis[nv++] = i; }   /* the rows: all but Pause (START) */
                int first = vc < 0 ? g_kb_first[pg] - 1 : vc - 5; if (first > nv - 10) first = nv - 10; if (first < 0) first = 0; g_kb_first[pg] = first + 1;
                PUTS(pg ? "BUTTON LAYOUT\n" : "KEY BINDINGS\n")
                for (int r = first; r < first + 10 && r < nv; r++) { int i = vis[r], on = i == cur && pg == page; PUTS(on ? "> " : "   ")
                    PUTC(pg ? g_pa_label[i - 1] : g_kb_label[i - 1]) PUTS(":  ") if (on && waiting) PUTS("...") else if (pg) PUTC(pb_name(g_pl[i - 1])) else PUTS(kb_name(g_kb[i - 1], nb)) PUTS("\n") } }
            w[q] = 0; int ok = kb_write_text(z, w); if (!ok) { kb_find_strings(); ok = kb_write_text(z, w); } wrote += ok != 0; }
        if (wrote < 3) { g_kb_nstr = 0; waiting = 0; out("  [keybinds] no copy of the screen text left to write\r\n"); }
        (void)ui_set_text; (void)ctl; }
}
/* ---- mouse sensitivity (Dec 2, user): LOOK, AIM (right button held) and SCOPE (zoomed in), each 1..100, the MOUSE SENSITIVITY screen
   of the pause menu ----
   One scale for all three: 50 = 0.003 radians per pixel. mouse_speed.txt keeps them (one number per line); without it they come from the
   old files: mouse_sens.txt (look and aim, default 50) and scopesens.txt (the scope's percent of it, default 30).
   The screen (MS_MENU, tools\kbmenu_patch.py) holds the labels; the viewer draws the sliders (bfgl.c ms_draw) from RING
   pad[121] = tick | 1 while open, pad[122] = the chosen row, pad[123..125] = the values, and sends the mouse in pad[120]:
   count << 16 | row << 8 | value (value 0: only choose the row; row 255: close). */
#define MS_MENU 0x4b42a012u
s32 g_sens[3] = {50, 50, 15}; static int g_sens_loaded;
static int file_nums(const char *name, s32 *v, int max) {   /* the first number of each line; returns how many lines had one */
    IMP HANDLE WINAPI CreateFileA(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE); IMP BOOL WINAPI ReadFile(HANDLE, void *, DWORD, DWORD *, void *); IMP BOOL WINAPI CloseHandle(HANDLE);
    HANDLE f = CreateFileA(name, 0x80000000, 1, 0, 3, 0x80, 0); if (f == (HANDLE)-1) return 0;
    char t[128]; DWORD n = 0; ReadFile(f, t, 127, &n, 0); CloseHandle(f); int k = 0, st = 0; s32 x = 0;   /* st: 0 before the number, 1 in it, 2 after it */
    for (DWORD i = 0; i <= n && k < max; i++) { char c = i < n ? t[i] : 10;
        if (c >= '0' && c <= '9' && st < 2) { if (x < 100000) x = x * 10 + c - '0'; st = 1; }
        else if (c == 10) { if (st) v[k++] = x; st = 0; x = 0; } else if (st == 1) st = 2; }
    return k; }
static void sens_load(void) {
    if (g_sens_loaded) return; g_sens_loaded = 1; s32 v[3];
    if (file_nums("mouse_speed.txt", v, 3) == 3) for (int i = 0; i < 3; i++) g_sens[i] = v[i];
    else { if (file_nums("mouse_sens.txt", v, 1) && v[0] > 0) g_sens[0] = g_sens[1] = v[0];
        s32 pct = 30; if (file_nums("scopesens.txt", v, 1) && v[0] > 0) pct = v[0]; g_sens[2] = g_sens[0] * pct / 100; }
    for (int i = 0; i < 3; i++) { if (g_sens[i] < 1) g_sens[i] = 1; if (g_sens[i] > 1000) g_sens[i] = 1000; }   /* (a larger number written by hand works; the slider ends at 100) */
    out("  mouse sensitivity: look "); dec(g_sens[0]); out(" aim "); dec(g_sens[1]); out(" scope "); dec(g_sens[2]); out("\r\n"); }
static void sens_save(void) {
    IMP HANDLE WINAPI CreateFileA(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE); IMP BOOL WINAPI WriteFile(HANDLE, const void *, DWORD, DWORD *, void *); IMP BOOL WINAPI CloseHandle(HANDLE);
    static const char *const nm[3] = {" # look", " # aim (right mouse button)", " # scope"}; char t[128]; u32 q = 0;
    for (int i = 0; i < 3; i++) { u32 v = (u32)g_sens[i]; char d[12]; int z = 0; do d[z++] = (char)(0x30 + v % 10); while (v /= 10); while (z) t[q++] = d[--z]; for (const char *l = nm[i]; *l; l++) t[q++] = *l; t[q++] = 13; t[q++] = 10; }
    HANDLE f = CreateFileA("mouse_speed.txt", 0x40000000, 0, 0, 2, 0x80, 0); if (f == (HANDLE)-1) return; DWORD w; WriteFile(f, t, q, &w, 0); CloseHandle(f);
    out("  [sens] saved: look "); dec(g_sens[0]); out(" aim "); dec(g_sens[1]); out(" scope "); dec(g_sens[2]); out("\r\n"); }
/* Dec 3 (user: "it skips over the quit option"): in a mission without chapters the game hides RESTART CHAPTER and moves AIMING and QUIT up
   one place (0xF7420); it does not know our two entries, so QUIT stood above KEY BINDINGS while the keys still reach it last. The three are put
   below AIMING in the order of the keys. A menu's items: pointers at +0x74..+0x78; an item: name +0x24, x +0xC, y +0x10, SetPosition(x, y) 0x8BC00. */
static void pause_order(void) {
    u8 *mo = menu_top(); if (!mo || *(u32 *)(mo + 0x24) != 0xfdcd29b4u || !readable(mo + 0x74, 8)) return;
    static const u32 nm[4] = {0x0e610311 /* AIMING */, 0x4b42a001 /* KEY BINDINGS */, 0x4b42a011 /* MOUSE SENSITIVITY */, 0x13d713e1 /* QUIT */};
    u8 *it[4] = {0, 0, 0, 0}, **p = *(u8 ***)(mo + 0x74), **e = *(u8 ***)(mo + 0x78); if (e < p || e - p > 64 || !readable(p, (u32)(e - p) * 4)) return;
    for (; p < e; p++) if (*p && readable(*p, 0x28)) for (int k = 0; k < 4; k++) if (*(u32 *)(*p + 0x24) == nm[k]) it[k] = *p;
    if (!it[0] || !it[1] || !it[2] || !it[3]) return;
    #define IY(q) (*(float *)((q) + 0x10))
    if (IY(it[3]) > IY(it[2])) return;   /* already last */
    float y = IY(it[0]); for (int k = 1; k < 4; k++) { float ny = y + 25.0f * k; ((void (__thiscall *)(void *, u32, float))0x8BC00)(it[k], *(u32 *)(it[k] + 0xC), ny); }
    static u32 nl; if (nl++ < 5) { out("  [pause] no RESTART CHAPTER here: QUIT moved below MOUSE SENSITIVITY, y "); dec((u32)IY(it[3])); out("\r\n"); }
    #undef IY
}
/* ---- Dec 6: GAMER TAG (main menu; user: "add an option to change gamer tag in main menu") ----
   gamertag.txt keeps the name (up to 15 characters). The game names a player in the lobby from the record it sends when he joins
   or hosts (0x1ED1F0, eax = record: +0xC the profile's name id, +0x18 its name, UTF-16; 16 characters are sent): the Default and
   Inverted profiles (ids 0x0A6DE845 / 0x15A3164E) send no name and show as "PLAYER n". gt_fill puts the tag into the record at the
   two places it is sent (0x7CE1C, 0x7D0AE), and the two places that name the players (0x1EE44C, 0x1EF666) use a record's name
   whenever it has one, and this PC's own session players are given the tag (gt_local_dest / gt_local_slot). Only the name changes,
   never the id, so the profile's settings are untouched; offline the profile names stay (they tell the saves apart).
   The screen (GT_MENU, tools\kbmenu_patch.py) holds the texts; the viewer draws the name box (bfgl.c gt_draw) from RING ui[0] =
   tick | 1 while open, ui[1] = length, ui[2..5] = the characters (4 a word). (Dec 7: was pad[84..89], which the performance panel uses.) */
#define GT_MENU 0x4b42a042u
static char g_gt[16]; static int g_gt_len = -1;
static void gt_load(void) {
    if (g_gt_len >= 0) return; g_gt_len = 0;
    IMP HANDLE WINAPI CreateFileA(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE); IMP BOOL WINAPI ReadFile(HANDLE, void *, DWORD, DWORD *, void *); IMP BOOL WINAPI CloseHandle(HANDLE);
    HANDLE f = CreateFileA("gamertag.txt", 0x80000000, 1, 0, 3, 0x80, 0); if (f == (HANDLE)-1) return;
    char t[64]; DWORD n = 0; ReadFile(f, t, 63, &n, 0); CloseHandle(f);
    for (DWORD i = 0; i < n && g_gt_len < 15; i++) { char c = t[i]; if (c == 13 || c == 10) break; if (c >= 0x20 && c < 0x7F) g_gt[g_gt_len++] = c; }
    while (g_gt_len && g_gt[g_gt_len - 1] == ' ') g_gt_len--; g_gt[g_gt_len] = 0;
    if (g_gt_len) { out("  [gamertag] "); out(g_gt); out("\r\n"); } }
static void gt_save(void) {
    IMP HANDLE WINAPI CreateFileA(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE); IMP BOOL WINAPI WriteFile(HANDLE, const void *, DWORD, DWORD *, void *); IMP BOOL WINAPI CloseHandle(HANDLE);
    HANDLE f = CreateFileA("gamertag.txt", 0x40000000, 0, 0, 2, 0x80, 0); if (f == (HANDLE)-1) return;
    char t[20]; int q = 0; for (int i = 0; i < g_gt_len; i++) t[q++] = g_gt[i]; t[q++] = 13; t[q++] = 10; DWORD w; WriteFile(f, t, (DWORD)q, &w, 0); CloseHandle(f);
    out("  [gamertag] saved: "); out(g_gt_len ? g_gt : "(none: the profile's name)"); out("\r\n"); }
__attribute__((used)) void __cdecl gt_fill(u8 *rec) {   /* the record about to be sent: our tag as its name */
    gt_load(); if (!g_gt_len || !readable(rec, 0x40)) return;
    u16 *w = (u16 *)(rec + 0x18); int i = 0; for (; i < g_gt_len; i++) w[i] = (u8)g_gt[i]; for (; i < 16; i++) w[i] = 0;
    static u32 nl; if (nl++ < 8) { out("  [gamertag] sent as "); out(g_gt); out("\r\n"); } }
__attribute__((naked)) static void gt_send_stub(void) { __asm__ volatile(
    "pushal\n\t pushl %eax\n\t call _gt_fill\n\t addl $4, %esp\n\t popal\n\t pushl $0x1ED1F0\n\t ret"); }
/* this PC's own players in an online session show the tag too (user: "only show online"; the profile names stay everywhere else, they
   tell the saves apart). A session player n is on this PC unless the game marks his controller as remote:
   [[[0x469948] + 0x22C + n * 4] + 0xC4] + 0xBC == 4 (as in menu_mine). Session player n: slot sess + (n - 1) * 0x598, name at +0x670 (64 UTF-16). */
static int gt_player_local(u32 n) {
    if (n < 1 || n > 8) return 0; u8 *w = *(u8 **)0x469948; if (!w || !readable(w + 0x22C + n * 4, 4)) return 0;
    u8 *q = *(u8 **)(w + 0x22C + n * 4); if (!q || !readable(q + 0xC4, 4)) return 0; u8 *c = *(u8 **)(q + 0xC4); if (!c || !readable(c + 0xBC, 4)) return 0;
    return *(u32 *)(c + 0xBC) != 4; }
static void gt_put(u16 *dst, u32 n) { int i = 0; for (; i < g_gt_len; i++) dst[i] = (u8)g_gt[i]; for (; i < 64; i++) dst[i] = 0;
    static u32 nl; if (nl++ < 8) { out("  [gamertag] session player "); dec(n); out(" (this PC) shown as "); out(g_gt); out("\r\n"); } }
__attribute__((used)) u32 g_gt_ret;
static u8 *g_gt_sess;   /* the session (its player slots), seen by the two hooks below */
__attribute__((used)) u32 __cdecl gt_local_dest(u32 n, u8 *dest) {   /* 0x1EE44C: dest = player n's name */
    if (n >= 1 && n <= 8 && dest) g_gt_sess = dest - 0x670 - (n - 1) * 0x598;
    gt_load(); if (!g_gt_len || !gt_player_local(n) || !readable(dest, 0x80)) return 0; gt_put((u16 *)dest, n); return 1; }
__attribute__((used)) u32 __cdecl gt_local_slot(u32 n, u8 *sess) {   /* 0x1EF666: returns player n's slot once its name is the tag */
    if (sess) g_gt_sess = sess;
    gt_load(); if (!g_gt_len || !gt_player_local(n) || !sess) return 0; u8 *sl = sess + (n - 1) * 0x598; if (!readable(sl + 0x670, 0x80)) return 0;
    gt_put((u16 *)(sl + 0x670), n); return (u32)sl; }
__attribute__((naked)) static void gt_name_stub1(void) { __asm__ volatile(   /* 0x1EE44C: edi = player ebp's record, ebx = where his name goes; the name -> 0x1EE45D, "PLAYER n" -> 0x1EE46E, done -> 0x1EE494 */
    "pushal\n\t pushl %ebx\n\t pushl %ebp\n\t call _gt_local_dest\n\t addl $8, %esp\n\t movl %eax, _g_gt_ret\n\t popal\n\t"
    "cmpl $0, _g_gt_ret\n\t je 3f\n\t pushl $0x1EE494\n\t ret\n\t"
    "3: movl 0xC(%edi), %eax\n\t cmpw $0, 0x18(%edi)\n\t jne 1f\n\t"
    "cmpl $0x0A6DE845, %eax\n\t je 2f\n\t cmpl $0x15A3164E, %eax\n\t je 2f\n\t"
    "1: pushl $0x1EE45D\n\t ret\n\t 2: pushl $0x1EE46E\n\t ret"); }
__attribute__((naked)) static void gt_name_stub2(void) { __asm__ volatile(   /* 0x1EF666: a record arrived (ebx + 0x1C; player at ebx + 0x18, name at ebx + 0x34), ecx = its id, ebp = the session */
    "pushal\n\t pushl %ebp\n\t pushl 0x18(%ebx)\n\t call _gt_local_slot\n\t addl $8, %esp\n\t movl %eax, _g_gt_ret\n\t popal\n\t"
    "cmpl $0, _g_gt_ret\n\t je 3f\n\t movl _g_gt_ret, %esi\n\t pushl $0x1EF6C6\n\t ret\n\t"
    "3: cmpw $0, 0x34(%ebx)\n\t jne 1f\n\t"
    "cmpl $0x0A6DE845, %ecx\n\t je 2f\n\t cmpl $0x15A3164E, %ecx\n\t je 2f\n\t"
    "1: pushl $0x1EF676\n\t ret\n\t 2: pushl $0x1EF696\n\t ret"); }
/* Dec 7 (user's screenshot: the host's WAITING FOR PEERS list shows "Xbox 1 (Host) / Your Xbox Console"): the consoles in that list are
   named by gamer tag. Labels set at 0xF3270 (the host's own), 0xF32BA (the host, on a client) and 0xF34A7 ("Xbox %d", with "Your Xbox
   Console" under this PC's own) go through gt_text: "Xbox N" becomes this PC's tag on its own console, and on another the name of a
   session player on another PC (their tag when they have this version), in session order; a label stays as it is when no name is known. */
static u16 g_gt_lbl[300];
static int g_gt_own = 0;   /* this PC's console number, once seen */
static int gt_match(const u16 *t, const char *p) { for (int i = 0; p[i]; i++) if (t[i] != (u8)p[i]) return 0; return 1; }
__attribute__((used)) u16 *__cdecl gt_text(const u16 *t) {
    gt_load(); if (!t || !readable((void *)t, 16) || !gt_match(t, "Xbox ") || t[5] < '1' || t[5] > '9') return 0;
    int N = 0, i = 5; while (t[i] >= '0' && t[i] <= '9' && i < 8) N = N * 10 + t[i++] - '0';
    const u16 *rest = t + i; int own = 0; for (int k = 0; rest[k] && k < 200; k++) if (gt_match(rest + k, "Your Xbox")) { own = 1; break; }
    u16 nm[64]; int L = 0;
    if (own) { g_gt_own = N; if (!g_gt_len) return 0; for (; L < g_gt_len; L++) nm[L] = (u8)g_gt[L]; }
    else {   /* the other PCs' players, in session order; the k-th other console gets the k-th */
        u8 *ss = g_gt_sess; if (!ss) return 0; const u16 *R[8]; int nr = 0;
        for (u32 n = 1; n <= 8; n++) { u16 *w = (u16 *)(ss + (n - 1) * 0x598 + 0x670); if (!readable(w, 0x80) || !w[0] || gt_player_local(n)) continue; R[nr++] = w; }
        if (!nr) return 0; int k = nr == 1 ? 0 : (N - 1) - (g_gt_own && g_gt_own < N ? 1 : 0); if (k < 0 || k >= nr) return 0;
        for (; L < 63 && R[k][L]; L++) nm[L] = R[k][L]; }
    int q = 0; for (int j = 0; j < L; j++) g_gt_lbl[q++] = nm[j]; for (int k = 0; rest[k] && q < 298; k++) g_gt_lbl[q++] = rest[k]; g_gt_lbl[q] = 0;
    static u32 nl; if (nl++ < 12) { out("  [gamertag] console "); dec((u32)N); out(own ? " (this PC)" : " (other PC)"); out(" labelled with its player's name\r\n"); }
    return g_gt_lbl; }
__attribute__((naked)) static void gt_label_stub(void) { __asm__ volatile(   /* in place of a call to UIText_SetText (0x10A7D0: esi = control, edi = text) */
    "pushal\n\t pushl %edi\n\t call _gt_text\n\t addl $4, %esp\n\t movl %eax, _g_gt_ret\n\t popal\n\t"
    "cmpl $0, _g_gt_ret\n\t je 1f\n\t pushl %edi\n\t movl _g_gt_ret, %edi\n\t movl $0x10A7D0, %eax\n\t call *%eax\n\t popl %edi\n\t ret\n\t"
    "1: pushl $0x10A7D0\n\t ret"); }
static void gt_hooks(void) {
    int n = 0; static const u32 cs[2] = {0x7CE1C, 0x7D0AE};
    for (int i = 0; i < 2; i++) { u8 *p = (u8 *)cs[i]; if (p[0] == 0xE8 && (u32)(p + 5) + *(s32 *)(p + 1) == 0x1ED1F0) { *(s32 *)(p + 1) = (s32)((u32)gt_send_stub - (cs[i] + 5)); n++; } }
    { u8 *p = (u8 *)0x1EE44C; static const u8 e[17] = {0x8B,0x47,0x0C,0x3D,0x45,0xE8,0x6D,0x0A,0x74,0x18,0x3D,0x4E,0x16,0xA3,0x15,0x74,0x11}; int ok = 1; for (int k = 0; k < 17; k++) if (p[k] != e[k]) ok = 0;
        if (ok) { p[0] = 0xE9; *(u32 *)(p + 1) = (u32)gt_name_stub1 - (0x1EE44C + 5); for (int k = 5; k < 17; k++) p[k] = 0x90; n += 10; } }
    { u8 *p = (u8 *)0x1EF666; static const u8 e[16] = {0x81,0xF9,0x45,0xE8,0x6D,0x0A,0x74,0x28,0x81,0xF9,0x4E,0x16,0xA3,0x15,0x74,0x20}; int ok = 1; for (int k = 0; k < 16; k++) if (p[k] != e[k]) ok = 0;
        if (ok) { p[0] = 0xE9; *(u32 *)(p + 1) = (u32)gt_name_stub2 - (0x1EF666 + 5); for (int k = 5; k < 16; k++) p[k] = 0x90; n += 100; } }
    { static const u32 ls[3] = {0xF3270, 0xF32BA, 0xF34A7};   /* the console labels */
        for (int i = 0; i < 3; i++) { u8 *p = (u8 *)ls[i]; if (p[0] == 0xE8 && (u32)(p + 5) + *(s32 *)(p + 1) == 0x10A7D0) { *(s32 *)(p + 1) = (s32)((u32)gt_label_stub - (ls[i] + 5)); n += 1000; } } }
    out("Gamer tag hooks: "); dec((u32)n); out(" (3112 = all)\r\n"); gt_load(); }
/* ---- Dec 7: the lobby roster (user: "a player roster on the right side ... add a ready up option") ----
   While this PC's WAITING FOR PEERS screen (0xE3366B5D, the co-op lobby) is open, each session player's record (the game's own, the same on
   every PC: [[0x469B58] + 8] vfunc 0x130 (n), n = 1..8) goes to RING ui[16..] for the viewer (bfgl.c roster_draw). Record: +0 flags (1 joined,
   0x20 ready = accepted his profile and character: the host's launch waits for every joined player to be ready, 0xF2C60), +8 console (0 = the
   host's), +0x10 character (name hash), +0x18 name, +0x98 team (4 none; Dec 14: taken for the hero before). Code: lobby.h. This PC's own players show the gamer tag. */
#define LOBBY_MENU 0xE3366B5Du
static u8 *lobby_rec(u32 n) {
    u8 *top = *(u8 **)0x469B58; if (!top || !readable(top + 8, 4)) return 0; u8 *o = *(u8 **)(top + 8); if (!o || !readable(o, 4)) return 0;
    u32 *vt = *(u32 **)o; if (!vt || !readable(vt + 0x130 / 4, 4)) return 0; u32 fn = vt[0x130 / 4]; if (fn < 0x10000 || fn > 0x400000) return 0;
    u8 *r = ((u8 *(__thiscall *)(void *, u32))fn)(o, n); return r && readable(r, 0xA8) ? r : 0; }
/* the 27 player weapons (mk_aslt, lshot_75, kman_auto, pu_cutter, therm_sweeper: names of ours, the game only has their hashes) (names and their hashes, as in the object types) */
static const u32 g_wpn_hash[27] = {0xe671e0f8, 0x0a6efa4f, 0xf9d9c089, 0xfc8af8aa, 0xe93533d1, 0xeae7f2e3, 0x08ae4782, 0x1545a4e4, 0xea241276, 0xe9be70f0, 0x197bfb0e, 0x1c8e42e0, 0x054f7143, 0xfa1e9bc8, 0xffee5e70, 0xfa9e169d, 0x0c3db625, 0xf14691fc, 0x096d03f6, 0xe5721941, 0xed3f6b0c, 0x16c52387, 0x1b0310e6, 0x13961ba4, 0x0629d0df, 0x160ad066, 0x0781db47};
static const char *const g_wpn_name[27] = {"bio_pistol", "laser_pistol", "particle_pistol", "sonic_pistol", "standard_pistol", "kman_auto", "bio_rifle", "cutter_rifle", "energy_rifle", "grenade_rifle", "laser_rifle", "particle_rifle", "rail_rifle", "sonic_rifle", "standard_rifle", "standard_shotgun", "mk_aslt", "lshot_75", "bio_cannon", "laser_cannon", "missile_cannon", "particle_cannon", "rail_cannon", "sonic_cannon", "standard_cannon", "pu_cutter", "therm_sweeper"};
/* Dec 7-8 (lobby stage 3): EDIT CLASS - each hero's two starting weapons, chosen from the weapon types the hero may carry (the game's own
   limit-weapon rules: Tex rifle/cannon + rifle/cannon, Brutus rifle + rifle/cannon, Hawk pistol + rifle, Flint rifle + pistol).
   Where: when a mission sets up the squad, 0x884B0 copies the hero type's weapons (type +0x2D4 / +0x2D8, name hashes) into the squad
   record (+0x10 / +0x14); the hook at 0x8857D (lo_stub) puts the chosen ones there instead, if the level has them (0x160DA0 = the
   object-type lookup by hash). Later chapters keep what the squad carried, as before. The hero is told by its default pair.
   Choices: loader\loadout.txt (one line per hero: Tex, Brutus, Hawk, Flint; two weapon names, "-" = the usual one).
   Panel: in the co-op lobby, H = CHOOSE HERO (A / D: the hero, Space: take it - set_hero, the game's own way; Esc: keep yours), C = EDIT CLASS for
   this PC's hero (Up/Down slot, Left/Right weapon, C / Enter / Esc done); the viewer
   draws it (bfgl.c class_draw, RING ui[20..24]). Online the choices are not sent to the other PCs yet, so online the usual weapons stay. */
#define WP_P 0x3Fu
#define WP_R 0x3FFC0u
#define WP_C 0x7FC0000u
static const u32 g_lo_allow[4][2] = {{WP_R | WP_C, WP_R | WP_C}, {WP_R, WP_R | WP_C}, {WP_P, WP_R}, {WP_R, WP_P}};
static const int g_lo_def[4][2] = {{10, 24}, {7, 15}, {4, 10}, {14, 1}};
static int g_lo[4][2] = {{-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}}; static int g_lo_loaded;
static int lo_index(const char *n, int L) { for (int k = 0; k < 27; k++) { const char *w = g_wpn_name[k]; int i = 0; while (i < L && w[i] && w[i] == n[i]) i++; if (i == L && !w[i]) return k; } return -1; }
static void lo_load(void) {
    if (g_lo_loaded) return; g_lo_loaded = 1;
    HANDLE f = CreateFileA("loadout.txt", 0x80000000, 1, 0, 3, 0x80, 0); if (f == (HANDLE)-1) return;
    char b[600]; DWORD n = 0; ReadFile(f, b, sizeof b - 1, &n, 0); CloseHandle(f); b[n] = 0;
    int h = 0, sl = 0; u32 i = 0;
    while (i < n && h < 4) { while (i < n && (b[i] == ' ' || b[i] == '\t')) i++;
        if (b[i] == '\r' || b[i] == '\n') { if (sl) { h++; sl = 0; } i++; continue; }
        u32 s0 = i; while (i < n && b[i] != ' ' && b[i] != '\t' && b[i] != '\r' && b[i] != '\n') i++;
        if (sl < 2) { int k = lo_index(b + s0, (int)(i - s0)); g_lo[h][sl] = (k >= 0 && (g_lo_allow[h][sl] >> k & 1)) ? k : -1; sl++; } }
    out("  [loadout] loaded loadout.txt\r\n"); }
static void lo_save(void) {
    static const char *const hero[4] = {"Tex", "Brutus", "Hawk", "Flint"};
    HANDLE f = CreateFileA("loadout.txt", 0x40000000, 0, 0, 2, 0x80, 0); if (f == (HANDLE)-1) return; DWORD w;
    for (int h = 0; h < 4; h++) { for (int sl = 0; sl < 2; sl++) { const char *n = g_lo[h][sl] >= 0 ? g_wpn_name[g_lo[h][sl]] : "-"; u32 L = 0; while (n[L]) L++; WriteFile(f, n, L, &w, 0); WriteFile(f, " ", 1, &w, 0); }
        WriteFile(f, "   (", 4, &w, 0); u32 L = 0; while (hero[h][L]) L++; WriteFile(f, hero[h], L, &w, 0); WriteFile(f, ")\r\n", 3, &w, 0); }
    CloseHandle(f); out("  [loadout] saved loadout.txt\r\n"); }
static u32 lo_type(u32 h) {   /* the object type with this name hash in the loaded level, or 0 */
    u32 mgr = *(u32 *)0x469980; if (!mgr || !readable((void *)mgr, 0x10)) return 0; u32 hv = h, r, c = mgr, d = (u32)&hv;
    __asm__ volatile("pushl $1\n\tpushl $-1\n\tcall *%%edi" : "=a"(r), "+c"(c), "+d"(d) : "D"(0x160DA0u) : "memory", "cc"); return r; }
void __cdecl lo_pick(u8 *type, u8 *rec) {
    u32 a = *(u32 *)(type + 0x2D4), b = *(u32 *)(type + 0x2D8); int hero = -1;
    for (int h = 0; h < 4; h++) if (a == g_wpn_hash[g_lo_def[h][0]] && b == g_wpn_hash[g_lo_def[h][1]]) hero = h;
    u32 o[2] = {a, b};
    if (hero >= 0 && !g_online) { lo_load();
        for (int sl = 0; sl < 2; sl++) { int k = g_lo[hero][sl]; if (k < 0 || k == g_lo_def[hero][sl]) continue;
            if (lo_type(g_wpn_hash[k])) o[sl] = g_wpn_hash[k]; else { out("  [loadout] "); out(g_wpn_name[k]); out(" is not in this level: the usual weapon\r\n"); } } }
    *(u32 *)(rec + 0x10) = o[0]; *(u32 *)(rec + 0x14) = o[1];
    if (hero >= 0) { static const char *const hn[4] = {"Tex", "Brutus", "Hawk", "Flint"}; out("  [loadout] "); out(hn[hero]); out(" starts with ");
        for (int sl = 0; sl < 2; sl++) { int k = -1; for (int j = 0; j < 27; j++) if (g_wpn_hash[j] == o[sl]) k = j; out(k >= 0 ? g_wpn_name[k] : "?"); out(sl ? "" : " + "); }
        out(g_online ? " (online: the usual weapons)\r\n" : "\r\n"); } }
__attribute__((naked)) static void lo_stub(void) { __asm__ volatile("pushal\n\tpushl %esi\n\tpushl %eax\n\tcall _lo_pick\n\taddl $8, %esp\n\tpopal\n\tret"); }
static void lo_hooks(void) {
    static const u8 want[18] = {0x8B, 0x88, 0xD4, 2, 0, 0, 0x89, 0x4E, 0x10, 0x8B, 0x90, 0xD8, 2, 0, 0, 0x89, 0x56, 0x14};
    u8 *p = (u8 *)0x8857D; for (int i = 0; i < 18; i++) if (p[i] != want[i]) { out("Edit class: bytes differ\r\n"); return; }
    p[0] = 0xE8; *(s32 *)(p + 1) = (s32)((u32)lo_stub - 0x88582); for (int i = 5; i < 18; i++) p[i] = 0x90; out("Edit class: starting weapons from loadout.txt\r\n"); }
static u8 *cur_gun(u8 *c); static void fo(float v);
/* the panel (co-op lobby, this PC's character) */
#define PROFILES_MENU 0x14761942u   /* the PROFILES screen (its X = the game's delete) */
static int profiles_menu(void) { u8 *mo = menu_top(); return mo && readable(mo + 0x24, 4) && *(u32 *)(mo + 0x24) == PROFILES_MENU; }
#include "bfhash.h"
/* Dec 8 (user: "add a rename, bind it to R", the profile's name): RENAME PROFILE. The game opens a profile's save by its NAME (XCreateSaveGame
   0x2F3CBE: the folder is made from the name), names new ones itself (PLAYER001...; 0x6E310) and lists them with XFindFirst/NextSaveGame
   (0x2F3FF1 / 0x2F40F8, name = wide text at find data +0x244). So a save keeps its real name on disk and loader\profile_names.txt
   ("real|shown" lines) gives the name shown: the game's 10 calls of these four functions (and XDeleteSaveGame 0x2F3F21) go through
   pn_* below, which swap shown -> real on the way in and real -> shown on the way out. A name shown earlier in this run (alias) still
   leads to its save, for a game that still holds it. A new save whose name is the hidden real name of a renamed one gets another
   real name. */
#define PN_MAX 32
typedef struct { char real[32], disp[32], alias[4][32]; } PName;
static PName g_pn[PN_MAX]; static int g_pn_n = -1;
static int pn_weq(const u16 *w, const char *a) { if (!w || !*a) return 0; int i = 0; for (; a[i]; i++) if (w[i] != (u8)a[i]) return 0; return w[i] == 0; }
static int pn_seq(const char *x, const char *y) { while (*x && *x == *y) { x++; y++; } return *x == *y; }
static void pn_cpy(char *d, const char *s0, int n) { int i = 0; for (; s0[i] && i < n - 1; i++) d[i] = s0[i]; d[i] = 0; }
static void pn_load(void) {
    if (g_pn_n >= 0) return; g_pn_n = 0;
    HANDLE f = CreateFileA("profile_names.txt", 0x80000000, 1, 0, 3, 0x80, 0); if (f == (HANDLE)-1) return;
    static char t[4096]; DWORD n = 0; ReadFile(f, t, sizeof t - 1, &n, 0); CloseHandle(f); t[n] = 0;
    for (char *l = t; *l && g_pn_n < PN_MAX; ) { char *e = l; while (*e && *e != 13 && *e != 10) e++; char c = *e; *e = 0;
        char *bar = l; while (*bar && *bar != '|') bar++;
        if (*bar) { *bar = 0; PName *q = &g_pn[g_pn_n]; for (int i = 0; i < 4; i++) q->alias[i][0] = 0; pn_cpy(q->real, l, 32); pn_cpy(q->disp, bar + 1, 32); if (q->real[0] && q->disp[0]) g_pn_n++; }
        l = c ? e + 1 : e; while (*l == 13 || *l == 10) l++; }
    out("  [profiles] "); dec((u32)g_pn_n); out(" renamed profiles in profile_names.txt\r\n"); }
static void pn_save(void) {
    HANDLE f = CreateFileA("profile_names.txt", 0x40000000, 0, 0, 2, 0x80, 0); if (f == (HANDLE)-1) { out("  [profiles] could not write profile_names.txt\r\n"); return; }
    static char t[4096]; int q = 0;
    for (int i = 0; i < g_pn_n; i++) { for (const char *c = g_pn[i].real; *c; c++) t[q++] = *c; t[q++] = '|'; for (const char *c = g_pn[i].disp; *c; c++) t[q++] = *c; t[q++] = 13; t[q++] = 10; }
    DWORD w; WriteFile(f, t, (DWORD)q, &w, 0); CloseHandle(f); }
static u16 g_pn_w[32];
static const u16 *pn_wide(const char *a) { int i = 0; for (; a[i] && i < 31; i++) g_pn_w[i] = (u8)a[i]; g_pn_w[i] = 0; return g_pn_w; }
static PName *pn_by_shown(const u16 *w) {   /* the entry whose shown name (or an earlier one this run) is w */
    for (int i = 0; i < g_pn_n; i++) { if (pn_weq(w, g_pn[i].disp)) return &g_pn[i]; for (int k = 0; k < 4; k++) if (pn_weq(w, g_pn[i].alias[k])) return &g_pn[i]; } return 0; }
typedef u32 (__stdcall *PnCreate)(const char *, const u16 *, u32, u32, char *, u32);
typedef u32 (__stdcall *Pn2)(const void *, void *);
__attribute__((used)) static u32 __stdcall pn_create(const char *root, const u16 *name, u32 how, u32 flags, char *path, u32 size) {
    pn_load(); PnCreate real = (PnCreate)0x2F3CBE; PName *e = pn_by_shown(name);
    { static u32 nl; if (nl++ < 40 && readable(name, 2)) { out("  [profiles] open save '"); for (int i = 0; i < 31 && name[i]; i++) { char c[2] = {(char)name[i], 0}; out(c); } out("' how "); dec(how); out(e ? " -> real " : " (as is)"); if (e) out(e->real); out("\r\n"); } }
    if (e) { u32 r = real(root, pn_wide(e->real), how, flags, path, size); out("  [profiles] result "); hex(r); out("\r\n"); return r; }
    int hidden = 0; for (int i = 0; i < g_pn_n; i++) if (pn_weq(name, g_pn[i].real)) hidden = 1;
    if (hidden && how == 1 && g_pn_n < PN_MAX) {   /* a NEW save named like a renamed one's real name: it gets a real name of its own */
        char nm[32]; int L = 0; while (L < 24 && name[L] && !(name[L] >= '0' && name[L] <= '9')) { nm[L] = (char)name[L]; L++; }
        for (int n = 1; n < 1000; n++) { nm[L] = (char)('0' + n / 100); nm[L + 1] = (char)('0' + n / 10 % 10); nm[L + 2] = (char)('0' + n % 10); nm[L + 3] = 0;
            int used = 0; for (int i = 0; i < g_pn_n; i++) if (pn_seq(nm, g_pn[i].real) || pn_seq(nm, g_pn[i].disp)) used = 1; if (used) continue;
            u32 r = real(root, pn_wide(nm), how, flags, path, size); if (r == 0xB7) continue;
            if (r == 0) { PName *q = &g_pn[g_pn_n++]; pn_cpy(q->real, nm, 32); for (int k = 0; k < 31 && name[k]; k++) q->disp[k] = (char)name[k], q->disp[k + 1] = 0; for (int k = 0; k < 4; k++) q->alias[k][0] = 0;
                pn_save(); out("  [profiles] new save "); out(q->disp); out(" kept on disk as "); out(nm); out("\r\n"); }
            return r; } }
    { u32 r = real(root, name, how, flags, path, size); out("  [profiles] result "); hex(r); out("\r\n"); return r; } }
__attribute__((used)) static u32 __stdcall pn_delete(const char *root, const u16 *name) {
    pn_load(); PName *e = pn_by_shown(name); u32 r = ((Pn2)0x2F3F21)(root, e ? (void *)pn_wide(e->real) : (void *)name);
    if (r == 0 && e) { out("  [profiles] deleted "); out(e->disp); out("\r\n"); *e = g_pn[--g_pn_n]; pn_save(); }
    return r; }
static void pn_shown(u8 *fd) {   /* find data: real name -> the name shown */
    if (!fd || !readable(fd + 0x244, 64)) return; u16 *w = (u16 *)(fd + 0x244);
    for (int i = 0; i < g_pn_n; i++) if (pn_weq(w, g_pn[i].real)) { int k = 0; for (; g_pn[i].disp[k] && k < 127; k++) w[k] = (u8)g_pn[i].disp[k]; w[k] = 0; return; } }
__attribute__((used)) static u32 __stdcall pn_first(const char *root, u8 *fd) { pn_load(); u32 h = ((Pn2)0x2F3FF1)(root, fd); if (h != 0xFFFFFFFFu) pn_shown(fd); return h; }
__attribute__((used)) static u32 __stdcall pn_next(u32 h, u8 *fd) { u32 r = ((Pn2)0x2F40F8)((void *)h, fd); if (r) pn_shown(fd); return r; }
static void pn_hooks(void) {
    static const struct { u32 at, to; void *fn; } c[10] = {
        {0x7D508, 0x2F3CBE, pn_create}, {0x7D638, 0x2F3CBE, pn_create}, {0x7D778, 0x2F3CBE, pn_create}, {0x7DC3D, 0x2F3CBE, pn_create}, {0x7DFA1, 0x2F3CBE, pn_create},
        {0x7F59B, 0x2F3CBE, pn_create}, {0x7E0CC, 0x2F3F21, pn_delete}, {0x7E1BD, 0x2F3F21, pn_delete}, {0x7AA1A, 0x2F3FF1, pn_first}, {0x7AA95, 0x2F40F8, pn_next}};
    for (int i = 0; i < 10; i++) { u8 *p = (u8 *)c[i].at; if (p[0] != 0xE8 || (u32)(c[i].at + 5 + *(s32 *)(p + 1)) != c[i].to) { out("Profile names: call bytes differ, off\r\n"); return; } }
    for (int i = 0; i < 10; i++) { u8 *p = (u8 *)c[i].at; *(s32 *)(p + 1) = (s32)((u32)c[i].fn - (c[i].at + 5)); }
    out("Profile names: save calls go through profile_names.txt\r\n"); }
/* the profiles on disk (folders of u:\ with a profile.xmb), real names from SaveMeta.xbx ("Name=..." in UTF-16) */
typedef struct { DWORD attr; DWORD t[6]; DWORD hi, lo, r0, r1; char name[260]; char alt[14]; } PnFind;
static char g_pn_dir[16][16];   /* pn_list: each profile's folder */
static int pn_list(char real[][32], int max) {
    IMP HANDLE WINAPI FindFirstFileA(const char *, void *); IMP BOOL WINAPI FindNextFileA(HANDLE, void *); IMP BOOL WINAPI FindClose(HANDLE);
    static const char base[] = "xbox_hdd\\p1\\UDATA\\4d53001e\\"; PnFind fd; char p[300]; int n = 0, L = 0; while (base[L]) { p[L] = base[L]; L++; } p[L] = '*'; p[L + 1] = 0;
    HANDLE h = FindFirstFileA(p, &fd); if (h == (HANDLE)-1) return 0;
    do { if (!(fd.attr & 0x10) || fd.name[0] == '.') continue; int q = L; for (int i = 0; fd.name[i] && q < 250; i++) p[q++] = fd.name[i]; p[q++] = '\\';
        const char *pm = "profile.xmb"; int q2 = q; for (int i = 0; pm[i]; i++) p[q2++] = pm[i]; p[q2] = 0; if (GetFileAttributesA(p) == 0xFFFFFFFF) continue;
        const char *sm = "SaveMeta.xbx"; q2 = q; for (int i = 0; sm[i]; i++) p[q2++] = sm[i]; p[q2] = 0;
        HANDLE f = CreateFileA(p, 0x80000000, 1, 0, 3, 0x80, 0); if (f == (HANDLE)-1) continue; u16 w[64]; DWORD rd = 0; ReadFile(f, w, sizeof w - 2, &rd, 0); CloseHandle(f); w[rd / 2] = 0;
        int k = 0; while (w[k] && !(w[k] == '=' && k >= 4)) k++; if (!w[k]) continue; k++;
        int j = 0; while (w[k] && w[k] != 13 && w[k] != 10 && j < 31) real[n][j++] = (char)w[k++]; real[n][j] = 0;
        if (j && n < max) { int d = 0; for (; fd.name[d] && d < 15; d++) g_pn_dir[n][d] = fd.name[d]; g_pn_dir[n][d] = 0; n++; } } while (n < max && FindNextFileA(h, &fd));
    FindClose(h); return n; }
static const char *pn_disp(const char *real) { for (int i = 0; i < g_pn_n; i++) if (pn_seq(real, g_pn[i].real)) return g_pn[i].disp; return real; }
static int pn_rename(const char *real, const char *nw) {   /* 0 = done, 1 = name taken */
    char cur[16][32]; int n = pn_list(cur, 16);
    for (int i = 0; i < n; i++) if (!pn_seq(cur[i], real) && (pn_seq(nw, pn_disp(cur[i])) || pn_seq(nw, cur[i]))) return 1;
    PName *e = 0; for (int i = 0; i < g_pn_n; i++) if (pn_seq(real, g_pn[i].real)) e = &g_pn[i];
    if (!e) { if (g_pn_n >= PN_MAX) return 1; e = &g_pn[g_pn_n++]; pn_cpy(e->real, real, 32); pn_cpy(e->disp, real, 32); for (int k = 0; k < 4; k++) e->alias[k][0] = 0; }
    if (!pn_seq(e->disp, e->real)) { for (int k = 3; k > 0; k--) pn_cpy(e->alias[k], e->alias[k - 1], 32); pn_cpy(e->alias[0], e->disp, 32); }   /* the old shown name still leads here this run */
    {   /* profile.xmb holds the profile's name as a length byte + UTF-16 (the first value); only those bytes change (no size or checksum) */
        int di = -1; for (int i = 0; i < n; i++) if (pn_seq(cur[i], real)) di = i;
        if (di >= 0) { char fp[96]; int q = 0; const char *b0 = "xbox_hdd\\p1\\UDATA\\4d53001e\\"; while (*b0) fp[q++] = *b0++; for (const char *c = g_pn_dir[di]; *c; c++) fp[q++] = *c;
            const char *pm = "\\profile.xmb"; while (*pm) fp[q++] = *pm++; fp[q] = 0;
            static u8 x[8192], y[8192]; DWORD rd = 0; HANDLE f = CreateFileA(fp, 0x80000000, 1, 0, 3, 0x80, 0);
            if (f != (HANDLE)-1) { ReadFile(f, x, sizeof x, &rd, 0); CloseHandle(f);
                const char *olds[3] = {e->disp, e->real, e->alias[0]}; int at = -1, ol = 0;
                for (int o = 0; o < 3 && at < 0; o++) { const char *on = olds[o]; int L = 0; while (on[L]) L++; if (!L) continue;
                    for (DWORD i = 0; i + 1 + 2 * L <= rd && at < 0; i++) { if (x[i] != 2 * L) continue; int ok = 1; for (int c = 0; c < L && ok; c++) ok = x[i + 1 + 2 * c] == (u8)on[c] && x[i + 2 + 2 * c] == 0; if (ok) { at = (int)i; ol = L; } } }
                int L = 0; while (nw[L]) L++;
                if (at >= 0 && rd >= 0x10 && x[0] == 'B' && x[1] == 'X') { DWORD m = 0; for (int i = 0; i < at; i++) y[m++] = x[i]; y[m++] = (u8)(2 * L); for (int c = 0; c < L; c++) { y[m++] = (u8)nw[c]; y[m++] = 0; }
                    for (DWORD i = (DWORD)at + 1 + 2 * ol; i < rd; i++) y[m++] = x[i];
                    if (*(u32 *)(y + 0xC)) { *(u32 *)(y + 0xC) = 0; *(u32 *)(y + 0xC) = bfh_hash(y, m); }   /* the file's checksum (game hash over the file, this field 0) */
                    HANDLE g = CreateFileA(fp, 0x40000000, 0, 0, 2, 0x80, 0); if (g != (HANDLE)-1) { DWORD w; WriteFile(g, y, m, &w, 0); CloseHandle(g); out("  [profiles] profile.xmb name changed\r\n"); } }
                else out("  [profiles] profile.xmb: name not found, left alone\r\n"); } } }
    pn_cpy(e->disp, nw, 32);
    out("  [profiles] "); out(real); out(" now shown as "); out(nw); out("\r\n");
    if (pn_seq(e->disp, e->real)) { int z = 0; for (int k = 0; k < 4; k++) if (e->alias[k][0]) z = 1; if (!z) *e = g_pn[--g_pn_n]; }
    pn_save(); return 0; }
static void rn_screen(u16 *pb, u8 *an, XSTATE *s) {   /* R on the PROFILES screen: which profile (Left / Right), the new name (typed), Enter saves, Esc cancels */
    static int open, need_release, cur, n, len, err; static char real[16][32], nm[16]; static u8 prev[256]; static u32 close_until;
    u32 *ui = gpu_ui(); if (!ui) return; u32 now = GetTickCount();
    if (close_until && (s32)(close_until - now) > 0) { *pb = 0;   /* Dec 9: close_until starts at 0: unchecked, a PC up over 24.8 days lost ALL input (friend, v0.123) */ for (int i = 0; i < 8; i++) an[i] = 0; s->lx = s->ly = s->rx = s->ry = 0; return; }
    if (!profiles_menu()) { if (open) { open = 0; ui[28] = 0; } ui[39] = 0; return; }
    ui[39] = open ? 0 : now | 1;   /* the viewer's "R  Rename" hint */
    u8 down[256]; for (int k = 1; k < 256; k++) down[k] = (u8)key(k);
    if (open) { if (g_padm & (1u << PB_A | 1u << PB_START)) down[0x0D] = 1; if (g_padm >> PB_B & 1) down[0x1B] = 1; if (g_padm >> PB_LEFT & 1) down[0x25] = 1; if (g_padm >> PB_RIGHT & 1) down[0x27] = 1; }
    #define RN_PRESSED(k) (down[k] && !prev[k])
    pn_load();
    if (!open) { if (RN_PRESSED('R')) { n = pn_list(real, 16); if (n) { open = 1; need_release = 1; cur = 0; err = 0; len = 0; const char *d = pn_disp(real[0]); while (d[len] && len < 15) { nm[len] = d[len]; len++; } nm[len] = 0; out("  [profiles] rename opened\r\n"); }
            else out("  [profiles] rename: no profiles found on disk\r\n"); } }
    else {
        int any = 0; for (int k = 1; k < 256; k++) if (down[k] && k != 0x10 && k != 0xA0 && k != 0xA1) any = 1;
        if (need_release) { if (!any) need_release = 0; }
        else { int shift = down[0x10] || down[0xA0] || down[0xA1], pick = -1;
            for (int k = 1; k < 256; k++) if (RN_PRESSED(k)) { char c = 0;
                if (k >= 'A' && k <= 'Z') c = (char)(shift ? k : k + 32); else if (k >= '0' && k <= '9') c = (char)k; else if (k >= 0x60 && k <= 0x69) c = (char)('0' + k - 0x60);
                else if (k == 0x20) c = ' '; else if (k == 0xBD || k == 0x6D) c = shift && k == 0xBD ? '_' : '-'; else if (k == 0xBE || k == 0x6E) c = '.';
                if (c) { if (len < 15 && !(c == ' ' && !len)) { nm[len++] = c; nm[len] = 0; err = 0; } }
                else if (k == 0x08) { if (len) nm[--len] = 0; err = 0; }
                else if (k == 0x25) pick = (cur + n - 1) % n; else if (k == 0x27) pick = (cur + 1) % n;
                else if (k == 0x0D) { while (len && nm[len - 1] == ' ') nm[--len] = 0;
                    if (!len) err = 2; else if (pn_seq(nm, pn_disp(real[cur]))) { open = 0; close_until = now + 200; }
                    else if (pn_rename(real[cur], nm)) err = 1; else { open = 0; close_until = now + 200; err = 3; } }
                else if (k == 0x1B) { open = 0; close_until = now + 200; out("  [profiles] rename cancelled\r\n"); } }
            if (pick >= 0) { cur = pick; err = 0; len = 0; const char *d = pn_disp(real[cur]); while (d[len] && len < 15) { nm[len] = d[len]; len++; } nm[len] = 0; } }
        *pb = 0; for (int i = 0; i < 8; i++) an[i] = 0; s->lx = s->ly = s->rx = s->ry = 0; }
    #undef RN_PRESSED
    for (int k = 0; k < 256; k++) prev[k] = down[k];
    if (open) { u8 t[32]; for (int i = 0; i < 32; i++) t[i] = 0; const char *d = pn_disp(real[cur]); for (int i = 0; i < 15 && d[i]; i++) t[i] = (u8)d[i]; for (int i = 0; i < len; i++) t[16 + i] = (u8)nm[i];
        for (int i = 0; i < 8; i++) ui[30 + i] = (u32)t[i * 4] | (u32)t[i * 4 + 1] << 8 | (u32)t[i * 4 + 2] << 16 | (u32)t[i * 4 + 3] << 24;
        ui[29] = (u32)cur | (u32)n << 8 | (u32)err << 16; ui[28] = now | 1; }
    else ui[28] = 0; }
#define SELCHAR_MENU 0xEBAD668Du
#include "lobby.h"
static void gt_screen(u16 *pb, u8 *an, XSTATE *s) {
    static int open, need_release; static u8 prev[256]; static u32 close_until; static char keep[16]; static int keep_len;
    u32 now = GetTickCount(); u32 *pd = gpu_ui(); if (!pd) return;
    if (now < close_until) { *pb = 0; for (int i = 0; i < 8; i++) an[i] = 0; s->lx = s->ly = s->rx = s->ry = 0; an[0] = 255; return; }   /* the A press that closes the panel */
    u8 *mo = menu_top(); if (!mo || *(u32 *)(mo + 0x24) != GT_MENU) { if (open) { open = 0; pd[0] = 0; } return; }
    gt_load();
    if (!open) { open = 1; need_release = 1; keep_len = g_gt_len; for (int i = 0; i < 16; i++) keep[i] = g_gt[i]; out("  [gamertag] screen opened\r\n"); }
    u8 down[256]; int any = 0; for (int k = 1; k < 256; k++) { down[k] = (u8)key(k); if (down[k] && k != 0x10 && k != 0xA0 && k != 0xA1 && k != 0x14) any = 1; }
    if (g_padm & (1u << PB_A | 1u << PB_START)) down[0x0D] = 1; if (g_padm >> PB_B & 1) down[0x1B] = 1; if (g_padm) any = 1;   /* the controller: save, back (a name needs the keyboard) */
    if (need_release) { if (!any) need_release = 0; }
    else {
        #define GT_PRESSED(k) (down[k] && !prev[k])
        int shift = down[0x10] || down[0xA0] || down[0xA1];
        for (int k = 1; k < 256; k++) if (GT_PRESSED(k)) {
            char c = 0;
            if (k >= 'A' && k <= 'Z') c = (char)(shift ? k : k + 32);
            else if (k >= '0' && k <= '9') c = (char)k; else if (k >= 0x60 && k <= 0x69) c = (char)('0' + k - 0x60);
            else if (k == 0x20) c = ' '; else if (k == 0xBD || k == 0x6D) c = shift && k == 0xBD ? '_' : '-'; else if (k == 0xBE || k == 0x6E) c = '.';
            if (c) { if (g_gt_len < 15 && !(c == ' ' && !g_gt_len)) { g_gt[g_gt_len++] = c; g_gt[g_gt_len] = 0; } }
            else if (k == 0x08) { if (g_gt_len) g_gt[--g_gt_len] = 0; }
            else if (k == 0x0D) { while (g_gt_len && g_gt[g_gt_len - 1] == ' ') g_gt[--g_gt_len] = 0; gt_save(); close_until = now + 150; }
            else if (k == 0x1B) { g_gt_len = keep_len; for (int i = 0; i < 16; i++) g_gt[i] = keep[i]; close_until = now + 150; out("  [gamertag] closed without saving\r\n"); } }
        #undef GT_PRESSED
    }
    for (int k = 0; k < 256; k++) prev[k] = down[k];
    pd[1] = (u32)g_gt_len; for (int i = 0; i < 4; i++) { u32 v = 0; for (int b = 0; b < 4; b++) v |= (u32)(u8)g_gt[i * 4 + b] << (b * 8); pd[2 + i] = v; }
    pd[0] = now | 1;
    *pb = 0; for (int i = 0; i < 8; i++) an[i] = 0; s->lx = s->ly = s->rx = s->ry = 0; }
/* Dec 15 (user: "different sliders for controllers, same but separate"): rows 3..5 of the screen, pad_speed.txt. 50 = the game's own stick speed. LOOK; AIM: the
   aim button held; SCOPE: zoomed in. Applied to the right stick in padmap.h pad_look. */
static s32 g_psens[3] = {50, 50, 50}; static int g_psens_loaded;
#define SV(i) ((i) < 3 ? &g_sens[i] : &g_psens[(i) - 3])
static void psens_load(void) { if (g_psens_loaded) return; g_psens_loaded = 1; s32 v[3]; if (file_nums("pad_speed.txt", v, 3) == 3) for (int i = 0; i < 3; i++) g_psens[i] = v[i] < 1 ? 1 : v[i] > 100 ? 100 : v[i];
    out("  controller sensitivity: look "); dec(g_psens[0]); out(" aim "); dec(g_psens[1]); out(" scope "); dec(g_psens[2]); out("\r\n"); }
static void psens_save(void) {
    IMP HANDLE WINAPI CreateFileA(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE); IMP BOOL WINAPI WriteFile(HANDLE, const void *, DWORD, DWORD *, void *); IMP BOOL WINAPI CloseHandle(HANDLE);
    static const char *const nm[3] = {" # controller: look", " # controller: aim", " # controller: scope"}; char t[160]; u32 q = 0;
    for (int i = 0; i < 3; i++) { u32 v = (u32)g_psens[i]; char d[12]; int z = 0; do d[z++] = (char)(0x30 + v % 10); while (v /= 10); while (z) t[q++] = d[--z]; for (const char *l = nm[i]; *l; l++) t[q++] = *l; t[q++] = 13; t[q++] = 10; }
    HANDLE f = CreateFileA("pad_speed.txt", 0x40000000, 0, 0, 2, 0x80, 0); if (f == (HANDLE)-1) return; DWORD w; WriteFile(f, t, q, &w, 0); CloseHandle(f); }
u32 pk_milli(int row) {   /* the turn factor x 1000 (50 = 1000, 100 = 3000) */
    psens_load(); s32 v = g_psens[row]; return (u32)(v <= 50 ? v * 20 : 1000 + (v - 50) * 40); }
static void ms_screen(u16 *pb, u8 *an, XSTATE *s) {
    static int cur, open, dirty, closing, held_dir; static u32 close_until, t_press, t_rep, seq, t_dirty; static int need_release;
    u32 now = GetTickCount(); u32 *pd = gpu_pad(); if (!pd) return;
    psens_load(); pause_order();
    pd[126] = menu_is_open(0xfdcd29b4u) ? now | 1 : 0;   /* the pause menu (or a screen over it): the viewer keeps the mouse arrow hidden (user), except on the sensitivity screen */
    int dir = (*pb & 1) || s->ly > 16000 ? 1 : (*pb & 2) || s->ly < -16000 ? 2 : (*pb & 4) || s->lx < -16000 ? 3 : (*pb & 8) || s->lx > 16000 ? 4 : 0;
    int go = an[0] > 64 || an[1] > 64 || (*pb & 0x30);   /* A, B (Esc), START (Enter), BACK */
    #define MS_CLEAR { *pb = 0; for (int i_ = 0; i_ < 8; i_++) an[i_] = 0; s->lx = s->ly = s->rx = s->ry = 0; }
    if (now < close_until) { MS_CLEAR an[0] = 255; return; }   /* the A press that closes the panel */
    u8 *mo = menu_top(); if (!mo || *(u32 *)(mo + 0x24) != MS_MENU) {
        if (open) { open = 0; closing = 0; pd[121] = 0; if (dirty) { dirty = 0; sens_save(); psens_save(); } }
        return; }
    if (!open) { open = 1; cur = g_ctl ? 3 : 0; closing = 0; dirty = 0; need_release = 1; held_dir = 0; seq = pd[120] >> 16; out("  [sens] screen opened\r\n"); }
    if (need_release) { if (!go && !dir) need_release = 0; go = dir = 0; }
    u32 rq = pd[120]; if (rq >> 16 != seq) { seq = rq >> 16; u32 row = rq >> 8 & 255, val = rq & 255;   /* the mouse */
        if (row == 255) closing = 1; else if (row < 6) { cur = (int)row; if (val && val <= 100 && *SV(cur) != (s32)val) { *SV(cur) = (s32)val; dirty = 1; t_dirty = now; } } }
    if (go) closing = 1;
    if (closing && !go) { closing = 0; close_until = now + 150; }   /* once the key is up: held, it would go on into the pause menu */
    int step = 0; if (dir != held_dir) { held_dir = dir; t_press = t_rep = now; step = dir != 0; } else if (dir > 2 && now - t_press > 350 && now - t_rep >= 35) { t_rep = now; step = 1; }   /* left / right repeat while held */
    if (step && dir == 1) cur = cur ? cur - 1 : 5; if (step && dir == 2) cur = cur < 5 ? cur + 1 : 0;
    if (step && dir > 2) { s32 v = *SV(cur); if (v > 100) v = 100; v += dir == 4 ? 1 : -1; if (v < 1) v = 1; if (v > 100) v = 100; if (v != *SV(cur)) { *SV(cur) = v; dirty = 1; t_dirty = now; } }
    if (dirty && now - t_dirty > 700) { dirty = 0; sens_save(); psens_save(); }
    pd[122] = (u32)cur; for (int i = 0; i < 3; i++) { pd[123 + i] = (u32)g_sens[i]; gpu_ui()[228 + i] = (u32)g_psens[i]; } pd[121] = now | 1;
    MS_CLEAR
    #undef MS_CLEAR
}
/* ---- the update button (Dec 15): shown by the viewer (bfgl.c upd_draw) on every menu before a mission: ui[237] = tick | 1. Pressed (ui[236], a click; or the controller's
   View / Share held for 0.8 s) with a newer version there (ui[232] = 2): update_request.txt, and the game closes; play.bat then runs update.ps1, which downloads and
   installs it and starts the game again. Only in an installed copy (play.bat and update.ps1 beside the loader). ---- */
static void upd_poll(int play) {
    u32 *ui = gpu_ui(); if (!ui) return; u32 now = GetTickCount(); static u32 seq, held, done, last; static int init; if (!init) { init = 1; seq = ui[236]; }
    if (ui[232] != last) { last = ui[232]; out("  [update] "); if (last == 2) { char v[9]; for (int i = 0; i < 8; i++) v[i] = (char)(ui[234 + i / 4] >> (i % 4 * 8)); v[8] = 0; out("a newer version: "); out(v); out("\r\n"); } else out(last == 1 ? "this is the newest version\r\n" : "could not ask for the newest version\r\n"); }
    int show = !play && menu_top() && !menu_is_open(0xfdcd29b4u) && !menu_is_open(LOBBY_MENU) && !menu_is_open(GT_MENU) && !menu_is_open(KB_MENU) && !menu_is_open(MS_MENU);
    ui[237] = show ? now | 1 : 0; if (!show) { held = 0; seq = ui[236]; return; }
    int go = ui[236] != seq; seq = ui[236]; if (g_padm == 1u << PB_BACK) { if (!held) held = now | 1; else if (now - held > 800) go = 1; } else held = 0;
    if (!go || ui[232] != 2 || done) return; done = 1;
    if (GetFileAttributesA("play.bat") == 0xFFFFFFFF || GetFileAttributesA("update.ps1") == 0xFFFFFFFF) { out("  [update] UPDATE NOW pressed, but this is not an installed copy: nothing done\r\n"); ui[238] = 2; return; }
    IMP HANDLE WINAPI CreateFileA(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE); IMP BOOL WINAPI CloseHandle(HANDLE);
    out("  [update] UPDATE NOW: the game closes, update.ps1 goes on\r\n"); ui[238] = 1;
    HANDLE f = CreateFileA("update_request.txt", 0x40000000, 0, 0, 2, 0x80, 0); if (f != (HANDLE)-1) CloseHandle(f);
    f = CreateFileA("stop_loader.txt", 0x40000000, 0, 0, 2, 0x80, 0); if (f != (HANDLE)-1) CloseHandle(f); }
void sync_poll(void);
static u32 NTAPI XInputGetState_(u32 h, XSTATE *s) { sync_poll();
    menu_probe();
    pc_read(); PCSTATE p = g_pc; int have = g_pc_ok;   /* from the viewer */
    u16 b = 0; u8 an[8] = {0};
    int play = 0; { u32 *pd = gpu_pad(); if (pd && pd[55]) play = (s32)(GetTickCount() - pd[55]) < 300; }   /* in play = the camera heartbeat pad[55] seen in the last 0.3 s */
    if (play && g_online && menu_is_open(0xfdcd29b4u)) play = 0;   /* online the match goes on behind the player's own pause menu */
    pm_poll(&p, have); if (have && play && g_inmode == 1) { have = 0; u8 *z = (u8 *)&p; for (u32 i = 0; i < sizeof p; i++) z[i] = 0; }   /* KEYBOARD AND MOUSE chosen: the controller only works the menus */
    short pad_ly = have ? p.ly : 0;
    if (have) pm_apply(&p, play, &b, an);
    if (0) {
        b = p.buttons & 0xFF;   /* d-pad, START, BACK, stick clicks: the same bits */
        an[0] = (p.buttons & 0x1000) ? 255 : 0; an[1] = (p.buttons & 0x2000) ? 255 : 0;
        an[2] = (p.buttons & 0x4000) ? 255 : 0; an[3] = (p.buttons & 0x8000) ? 255 : 0;
        an[4] = (p.buttons & 0x0200) ? 255 : 0;   /* black = right shoulder */
        an[5] = (p.buttons & 0x0100) ? 255 : 0;   /* white = left shoulder */
        an[6] = p.lt; an[7] = p.rt;
    }
    pad_look(&p, play);
    s->lx = p.lx; s->ly = p.ly; s->rx = p.rx; s->ry = p.ry; if (g_ctl && play) s->rx = s->ry = 0;   /* (the right stick is the mouse now) */
    { void menu_sel_probe(void); menu_sel_probe(); }   /* Milestone 103 probe (menusel.txt) */
    {   /* the keyboard, through the key bindings (Milestone 96); Enter is always START as well */
        if (kb_key(KB_DUP)) b |= 1; if (kb_key(KB_DDOWN)) b |= 2; if (kb_key(KB_DLEFT)) b |= 4; if (kb_key(KB_DRIGHT)) b |= 8;
        /* Esc: START (pause) in gameplay, B (Back) in the menus (user). Gameplay = the camera heartbeat pad[55] seen in the last 0.3 s */
        static u32 esc_mode; int esc = key(0x1B);
        if (!esc) esc_mode = 0; else if (!esc_mode) esc_mode = play ? 1 : 2;   /* decided when pressed, kept while held */
        if (esc_mode == 1 || key(0x0D)) b |= 0x10; if (kb_key(KB_BACKBTN)) b |= 0x20; if (kb_key(KB_L3)) b |= 0x40; if (kb_key(KB_R3)) b |= 0x80;
        if (kb_key(KB_A)) an[0] = 255; if (kb_key(KB_B) || esc_mode == 2) an[1] = 255;
        /* Milestone 103: menu clicks (bfgl.c menu_tick): the viewer presses private key codes 0x88 up, 0x89 down, 0x8A A, 0x8B B */
        if (key(0x88)) b |= 1; if (key(0x89)) b |= 2; if (key(0x8A)) an[0] = 255; if (key(0x8B)) an[1] = 255; if (kb_key(KB_Y)) an[3] = 255;
        {   /* X does both reload and pick up / use (the game picks up when the reticle's object can be). Reload presses X with that
               object hidden from the game, so it always reloads; Interact (E by default) presses X with it kept, and only when there is one */
            int r = kb_key(KB_X) && (play || !profiles_menu()), e = kb_key(KB_INTERACT) && (!play || interact_target());   /* Dec 8 (user): in the menus E is X, as their hints show (Edit profile) */ if (r || e) an[2] = 255; g_x_src = r ? 1 : e ? 2 : 0;
            static int px; if (!(g_ctl && play && an[2] > 30)) px = 0; else if (!r && !e) { if (!px) px = interact_target() ? 2 : 1; g_x_src = px; } }   /* the controller's X: picks up when something is there, else reloads */
        if (kb_key(KB_BLACK)) an[4] = 255; if (kb_key(KB_WHITE)) an[5] = 255; if (kb_key(KB_LT)) an[6] = 255; if (kb_key(KB_RT)) an[7] = 255;
        if (kb_key(KB_LEFT) || kb_key(KB_RIGHT)) s->lx = axis(kb_key(KB_LEFT), kb_key(KB_RIGHT)); if (kb_key(KB_FWD) || kb_key(KB_BACKW)) s->ly = axis(kb_key(KB_BACKW), kb_key(KB_FWD));
        if (key('J') || key('L')) s->rx = axis(key('J'), key('L')); if (key('I') || key('K')) s->ry = axis(key('K'), key('I'));
    }
    {   /* the mouse (Milestone 87): its speed is the right stick (aim), left button = right trigger (fire), right button =
           left trigger (grenade). Speed is measured over at least 15 ms so the game's several reads per frame agree; a
           moving mouse starts past the game's dead zone so slow movements still turn. */
        int view_mouse(s32 *, s32 *); s32 mx, my;
        sens_load(); s32 sens = g_sens[0];   /* Dec 2: mouse_speed.txt, the sliders in the pause menu */
        static s32 lx, ly, init; static s64 lt; static short srx, sry;
        g_mouse_on = view_mouse(&mx, &my);
        if (g_mouse_on) {
            s64 now; QueryPerformanceCounter(&now); static s64 qf; if (!qf) QueryPerformanceFrequency(&qf);
            if (!init) { init = 1; lx = mx; ly = my; lt = now; }
            s64 us = (now - lt) * 1000000 / qf;
            if (us >= 15000) { s32 vx = (s32)((s64)(mx - lx) * 1000000 / us), vy = (s32)((s64)(my - ly) * 1000000 / us);   /* pixels per second */
                lx = mx; ly = my; lt = now;
                #define STICK(v) (short)((v) == 0 ? 0 : (v) > 0 ? ((v) * sens + 7000 > 32767 ? 32767 : (v) * sens + 7000) : ((v) * sens - 7000 < -32767 ? -32767 : (v) * sens - 7000))
                srx = STICK(vx); sry = STICK(-vy); }
            (void)srx; (void)sry; /* aiming is direct now (mouse_apply), not through the stick */
            if (key(0x01)) an[7] = 255;   /* left button: fire */
            if (key(0x04)) an[6] = 255;   /* middle button: grenade (right button = aim mode, in mouse_apply) */
        } else { init = 0; srx = sry = 0; }
        {   /* aim-rate probe (Milestone 87 diagnosis): every 0.5 s while the mouse moves: pixels moved, how far the player
               turned (milliradians, from the facing matrix), and whether a grenade (left trigger) was thrown */
            static float pfx, pfz, yaw; static s32 px0, have, nlog, lt; static u32 t0;
            u8 *c = (u8 *)g_player_char; if (an[6]) lt = 1;
            if (c && g_mouse_on) { float fx = *(float *)(c + 0x5BC + 24), fz = *(float *)(c + 0x5BC + 32);
                if (have) yaw += pfx * fz - pfz * fx; pfx = fx; pfz = fz;
                u32 t = GetTickCount(); if (!have) { have = 1; t0 = t; px0 = mx; yaw = 0; }
                if (t - t0 >= 500) { s32 dpx = mx - px0;
                    if ((dpx > 40 || dpx < -40) && nlog < 400) { nlog++; s32 my_ = (s32)(yaw * 1000); out("  [aimrate] px "); dec((u32)(dpx < 0 ? -dpx : dpx)); out(" turned mrad "); dec((u32)(my_ < 0 ? -my_ : my_));
                        out(" per 100px "); dec((u32)((my_ < 0 ? -my_ : my_) * 100 / (dpx < 0 ? -dpx : dpx))); out(lt ? " GRENADE\r\n" : "\r\n"); }
                    t0 = t; px0 = mx; yaw = 0; lt = 0; } }
            else have = 0; }
    }
    {   /* mousetest.txt (Milestone 87 calibration): with a player, 4 phases of 4 s: stick right, simulated mouse right, stick
           up, simulated mouse up; the log shows the signed turn (facing) and pitch change of each phase */
        static u32 on = 2, t0; static float pfx, pfz, yaw, p0; static s32 ph = -1; extern u32 g_mt_active;
        if (on == 2) on = fattr_cached("mousetest.txt") != 0xFFFFFFFF;
        u8 *c = (u8 *)g_player_char; extern volatile s32 g_fake_dx, g_fake_dy;
        if (on && c) { u32 t = GetTickCount(); float fx = *(float *)(c + 0x5BC + 24), fz = *(float *)(c + 0x5BC + 32);
            if (ph < 0) { ph = 0; t0 = t; yaw = 0; p0 = *(float *)(c + 0x5F4); }
            else yaw += pfx * fz - pfz * fx;
            pfx = fx; pfz = fz;
            g_mt_active = ph < 4;
            if (ph < 4) {
                if (ph == 0) s->rx = 20000; if (ph == 1) { g_mouse_on = 1; g_fake_dx += 40; } if (ph == 2) s->ry = 20000; if (ph == 3) { g_mouse_on = 1; g_fake_dy -= 3; }
                if (t - t0 > (ph == 1 ? 12000u : 4000u)) { s32 y = (s32)(yaw * 1000), pd = (s32)((*(float *)(c + 0x5F4) - p0) * 1000);
                    out("  [mousetest] phase "); dec(ph); out(ph == 0 ? " stick right" : ph == 1 ? " mouse right" : ph == 2 ? " stick up" : " mouse up");
                    out(": turn mrad "); out(y < 0 ? "-" : "+"); dec((u32)(y < 0 ? -y : y)); out(" pitch mrad "); out(pd < 0 ? "-" : "+"); dec((u32)(pd < 0 ? -pd : pd)); out("\r\n");
                    ph++; t0 = t; yaw = 0; p0 = *(float *)(c + 0x5F4); } } } }
    {   /* speedtest.txt (Milestone 87, sprint): with a player, 6 s of full forward stick; every 0.5 s the measured ground
           speed and the character's float fields between 2 and 12 */
        static u32 on = 2, t0, tl, n; static float px, pz; extern u32 g_mt_active;
        if (on == 2) on = fattr_cached("speedtest.txt") != 0xFFFFFFFF;
        u8 *c = (u8 *)g_player_char;
        (void)t0;
        if (on && c && n < 60) { u32 t = GetTickCount(); if (!tl) tl = t;   /* passive: logs while the player moves */
            float *p = ((float *(__thiscall *)(void *))(*(u32 **)c)[0x40 / 4])(c) + 9;
            if (t - tl >= 500) { float dx = p[0] - px, dz = p[2] - pz; s32 sp = (s32)(dx * dx + dz * dz > 0 ? 1 : 0); (void)sp;
                float d2 = dx * dx + dz * dz, sq = d2; for (int it = 0; it < 12; it++) sq = sq > 0 ? 0.5f * (sq + d2 / sq) : 0; if (d2 == 0) sq = 0;
                s32 v = (s32)(sq / ((float)(t - tl) / 1000.0f) * 100); if (v > 50 && v < 3000) { out("  [speed] ground x100 "); dec((u32)v); out(" motion "); hex(*(u32 *)(c + 0x1FC)); out(" fields:");
                for (u32 o = 0x100; o < 0x860; o += 4) { float f = *(float *)(c + o); if (f > 0.3f && f < 12.0f) { s32 w = (s32)(f * 100); out(" "); hex(o); out("="); dec((u32)w); } }
                out("\r\n"); n++; } tl = t; px = p[0]; pz = p[2]; } } }
    { extern u32 g_seq_on; void seq_add(u32); if (g_seq_on) seq_add(2); }
    auto_zoom(&b, play);
    crouch_toggle(&b, an, play);   /* Dec 15 (user): crouch is on / off, for the keys and the controller */
    if (!g_mouse_on) { extern u32 g_aiming; extern float g_pose_t; g_aiming = 0; g_pose_t = 0; }   /* both are only kept up by the mouse's code */
    {   extern u32 g_sprinting, g_aiming; int moving = s->ly > 8000;   /* Milestone 95: sprint only forward (diagonals forward too), not back or sideways */
        {   /* Milestone 93: shooting (left button) also stops the sprint, and keeps it off for 0.5 s after the last shot */
            int view_key(int); static u32 tshot; if ((g_mouse_on && view_key(0x01)) || an[7] > 30) tshot = GetTickCount();
            int shooting = tshot && GetTickCount() - tshot < 500;
            { int lock_mode_ext(void), scoped_ext(void); int want = kb_key(KB_SPRINT) != 0; if (want && moving) { if (g_crouch) b &= ~0x40; g_crouch = 0; }
              if (g_ctl && play && pad_ly > 20000 && !g_crouch && !scoped_ext()) want = 1;   /* Dec 15 (user): the controller always sprints: the stick pushed well forward */
              g_sprinting = want && moving && !(g_mouse_on && g_aiming) && !shooting && !g_zooming && !lock_mode_ext(); } } }   /* no sprint during a special (it shook the lock-on view) */
    upd_poll(play);   /* Dec 15: UPDATE NOW */
    ms_screen(&b, an, s);   /* Dec 2: the MOUSE SENSITIVITY screen */
    gt_screen(&b, an, s);   /* Dec 6: the GAMER TAG screen */
    lobby_feed();   /* Dec 7: the lobby roster */
    class_screen(&b, an, s);   /* Dec 8: EDIT CLASS in the lobby */
    rn_screen(&b, an, s);   /* Dec 8: RENAME PROFILE (R on the PROFILES screen) */
    kb_screen(&b, an, s);   /* Milestone 96: the KEY BINDINGS screen owns the keyboard while it is open */
    {   /* testing aid: while loader\auto_press.txt exists, START + A are tapped for 0.2 s every 4 s */
        static u32 t_chk, on; u32 t = GetTickCount();
        if (t - t_chk > 1000) { t_chk = t; on = fattr_cached("auto_press.txt") != 0xFFFFFFFF; }
        extern u32 g_mt_active; if (on && t % 4000 < 200 && !g_mt_active) { b |= 0x10; an[0] = 255; }
    }
    s->buttons = b; for (u32 i = 0; i < 8; i++) s->analog[i] = an[i];
    {   extern float g_pose_t; if (g_pose_t > 0.1f) an[7] = 0; }
    {   extern u32 g_switch_tick; if (an[3]) g_switch_tick = GetTickCount(); }   /* Y / R = weapon switch: the sprint pose pauses for its reach animation */   /* Milestone 93: no shot until the sprint pose has eased out (both hands back on the gun) */
    { extern u32 g_last_pad[3]; g_last_pad[0] = b; g_last_pad[1] = an[0] | an[1] << 8 | an[2] << 16 | (u32)an[3] << 24; g_last_pad[2] = an[4] | an[5] << 8 | an[6] << 16 | (u32)an[7] << 24; }
    u32 sig = b ^ (an[0] | an[1] << 8 | an[2] << 16 | (u32)an[3] << 24) ^ (an[4] + an[5] * 3 + an[6] * 7 + an[7] * 11) ^ ((u16)s->lx | (u32)(u16)s->ly << 16) ^ ((u16)s->rx * 5 + (u32)(u16)s->ry * 9);
    if (sig != g_last_sig) { g_last_sig = sig; g_packet++; if (g_logged < 40 && (b || an[0] || an[1])) { g_logged++; out("  input: buttons "); hex(b); out(" A "); dec(an[0]); out(" B "); dec(an[1]); out("\r\n"); } }
    s->packet = g_packet;
    return 0;
}
static u32 NTAPI XInputSetState_(u32 h, u8 *fb) {
    /* XINPUT_FEEDBACK: header { status, event, 58 reserved } then the rumble speeds (left, right) */
    u16 l = *(u16 *)(fb + 0x42), r = *(u16 *)(fb + 0x44);
    { u32 *pd = gpu_pad(); if (pd) pd[34] = l | (u32)r << 16; }   /* the viewer applies it */
    *(u32 *)fb = 0;
    HANDLE ev = *(HANDLE *)(fb + 4); if (ev) SetEvent(ev);
    return 0;
}

static int jmp_to(u32 at, void *fn, u8 first) {
    u8 *p = (u8 *)at;
    if (p[0] != first) { out("  input patch skipped (bytes differ) at "); hex(at); out("\r\n"); return 0; }
    p[0] = 0xE9; *(u32 *)(p + 1) = (u32)fn - (at + 5); return 1;
}
/* the game's clock (Milestone 85): XAPI's QueryPerformanceCounter is a bare rdtsc and QueryPerformanceFrequency
   says 733,333,333 Hz (the Xbox CPU). The PC's time-stamp counter runs several times faster, so movies, sound and
   the splash screen ran ~5x too fast. Both rdtsc entry points now return the PC's timer scaled to 733 MHz. */
IMP BOOL WINAPI QueryPerformanceCounter(s64 *);
IMP BOOL WINAPI QueryPerformanceFrequency(s64 *);
u64 bf_xbox_tsc(void) {
    static s64 f; s64 c; if (!f) QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c);
    return (u64)(c / f) * 733333333ull + (u64)(c % f) * 733333333ull / (u64)f;
}
static BOOL NTAPI QueryPerformanceCounter_(s64 *p) { *p = (s64)bf_xbox_tsc(); return 1; }
/* a bare "rdtsc; ret": callers may count on ecx being kept, as rdtsc keeps it */
__attribute__((naked)) static void rdtsc_(void) { __asm__ volatile("pushl %ecx\n\tcall _bf_xbox_tsc\n\tpopl %ecx\n\tret"); }

/* gamma ramp (Milestone 87): D3D_WriteGammaRamp (0x37834E, ramp in edx: red[256], green[256], blue[256]) feeds the
   video DAC byte by byte; here the ramp is kept and handed to the viewer, which applies it when it presents */
u8 g_gamma[768]; volatile u32 g_gamma_seq;
void gamma_set(const u8 *r) {
    for (u32 k = 0; k < 768; k++) g_gamma[k] = r[k]; g_gamma_seq++;
    static u32 nl; if (nl++ < 6) { out("  gamma ramp: R"); for (u32 k = 0; k < 256; k += 32) { out(" "); dec(r[k]); } out(" "); dec(r[255]); out(" G"); for (u32 k = 0; k < 256; k += 64) { out(" "); dec(r[256 + k]); } out(" B"); for (u32 k = 0; k < 256; k += 64) { out(" "); dec(r[512 + k]); } out("\r\n"); }
}
__attribute__((naked)) static void gamma_stub(void) { __asm__ volatile("pushl %edx\n\tcall _gamma_set\n\taddl $4, %esp\n\tret"); }
/* aim assist off while the mouse aims (Milestone 87). A character's lock-on target is the weak reference at +0x634/+0x638:
   while it is set, stick turning is ignored (0x11E5F4) and Character_Update turns toward the target (0x11D572), which
   made mouse aiming slow and sticky. 0xC4E70 / 0xC4EC0 link it (character in ebx, target in edi, 0 = clear); the
   reticule's tracking ring calls them with the enemy (0x158240). For the player, while the mouse is captured, they
   now run with target 0. The player is the character 0x11E570 is called for from CharacterType_HandlePlayerInput.
   loader\aimassist.txt keeps the game's own behaviour. */
u32 g_mouse_back;   /* the mouse was off (the controller played) */
void *g_player_char; u32 g_mouse_on, g_lock_hits, g_lock_calls;
/* direct mouse look (Milestone 87): through the stick the game caps turning at the character's turn rate (1.57 rad/s),
   so fast mouse movements were cut short. Instead, every frame (from the player hook below) the pixels moved since the
   last frame become the turn input (+0x5F8 = angle / (turn speed +0x7EC x frame time); Character_UpdateTurning applies
   turn speed x input x dt) and the pitch (+0x5F4, clamped to +-60 degrees like Character_SetAimPitch). The mouse no
   longer drives the right stick. g_yaw_sign / g_pitch_sign: directions (from the mousetest.txt calibration). */
s32 g_yaw_sign = -1, g_pitch_sign = 1;   /* calibrated: stick right turned -2690 mrad, mouse right (sign 1) +1237 */ u32 g_mt_active;
volatile s32 g_fake_dx, g_fake_dy;   /* mousetest.txt: simulated movement */
/* weapon pose while sprinting (Milestone 93): the game has its own sprint motion, MT_DASH (8), next to MT_RUN (34). While the
   player sprints (Left Shift), a running player is switched to DASH, and back to RUN when the sprint ends, through
   CharacterType_RequestMotion (0x12EAB0: eax = motion id, ecx = character type [character +0xC], esi = character, one
   stack argument 0; returns al = 1 if the type has that motion). Current motion record at +0x1FC (its id at +0). */
static int req_motion(u8 *c, u32 id) { u32 r, f = 0x12EAB0;
    __asm__ volatile("pushl $0\n\t call *%4" : "=a"(r) : "a"(id), "c"(*(u32 *)(c + 0xC)), "S"(c), "D"(f) : "edx", "memory", "cc"); return r & 0xFF; }
static void pose_update(u8 *c) {
    extern u32 g_sprinting; static u32 off = 2; if (off == 2) off = fattr_cached("nodash.txt") != 0xFFFFFFFF; if (off) return;
    u8 *cur = *(u8 **)(c + 0x1FC), *rq = *(u8 **)(c + 0x200); u32 id = (u32)cur > 0x10000 ? *(u32 *)cur : 0xFFFFFFFF, rid = (u32)rq > 0x10000 ? *(u32 *)rq : 0xFFFFFFFF;
    static u32 n, ours; int r = -1;   /* ours: we switched RUN -> DASH (only then switch back) */
    if (g_sprinting && id == 34 && rid != 8) { r = req_motion(c, 8); if (r) ours = 1; }
    else if (!g_sprinting && ours && id == 8 && rid != 34) { r = req_motion(c, 34); ours = 0; }
    if (r >= 0 && n < 10) { n++; out("  [pose] motion "); dec(id); out(g_sprinting ? " -> DASH " : " -> RUN "); out(r ? "ok\r\n" : "refused\r\n"); } }
u32 g_switch_tick;   /* last weapon-switch press */ u32 g_sprint_pct = 50; float g_gunarm_t = 1.0f;   /* the gun arm's share of the sprint pose (0 during a weapon switch) */
u32 g_ctl_tick;   /* last time the player's input was applied (no pose during cutscenes) */
static int readable(const void *p, u32 n); static void fo(float v);
u32 g_input_tid; IMP DWORD WINAPI GetCurrentThreadId(void);
static int lock_char(void);   /* a special's lock-on is holding a target (defined below) */
static int special_steady(void);
static float g_projB[2][16]; static volatile u32 g_proj_t, g_proj_i; extern float g_hip_p11;
static int scoped(void) { u8 *pc = (u8 *)g_player_char; int z = pc && readable(pc + 0x7A8, 4) && *(u32 *)(pc + 0x7A8);   /* zoom level at player +0x7A8 */
    if (z && g_proj_t && fattr_cached("zoomflagonly.txt") == 0xFFFFFFFF) { float p11 = g_projB[g_proj_i & 1][5]; if (p11 < 0) p11 = -p11;   /* and the view really zoomed: the flag stayed set
        after a special / weapon change (the camera sat inside Flint) */
        if (p11 > 0.5f && p11 < g_hip_p11 * 1.4f) z = 0; }
    u32 *pd = gpu_pad(); if (pd) { pd[52] = 320; pd[53] = z ? 240 : 190; } return z; }   /* the viewer reads the depth under this pixel for the re-aim */
static float sqrt_(float x); static int special_on(void); static int special_steady(void); static int special_hold(void); static int lock_mode(void);
/* scope zoom-in without the pop: the scope camera's eye relative to the character (right, up, forward), learnt once it settles; on zoom-in the
   aim goes straight at the reticle's point from there, and for 0.5 s (the game's own zoom-in slide) cam_build shows that final view */
static float g_projB[2][16]; static volatile u32 g_proj_t, g_proj_i;   /* (defined with vp_watch) */
static int inv4(const float *m, float *o);
u8 *g_cover_block_tg; u32 g_cover_block_until; float g_cover_frac;   /* the lock's cover test: a target more than 45% covered is let go for 1 s */
int g_aim_part;   /* which part of a locked target the shot aims at (0 chest, 1 head, 2 hips, 3 left, 4 right) */
float g_zT[3], g_zM0[3]; u32 g_zT_t; float *g_zsd;
/* Nov 28: the target of the last locked shot. aim_fix runs once per burst; the burst's later shots only pass through the hit ray (bray_wrap /
   bray2_wrap), which steered them at the point captured for the first shot - a moving enemy had left it (follow-ups hit the scenery 20-58 m
   away). Now each steered ray re-aims at this character's body centre as it is now, for up to 1 s, while it lives. stalelock.txt = old way. */
u8 *g_zT_char; u32 g_zT_char_t;
static int char_is(u8 *q); u8 *box_target(void); int box_point(float *T); static float *char_xf(u8 *q); static u8 *shot_target(void); static int alive_(u8 *q);
static int zt_refresh(void) {   /* returns 1 if a locked burst is live (g_zT updated to the target's current body centre) */
    extern float g_zT[3]; extern u32 g_zT_t; u32 now = GetTickCount();
    { u8 *box_target(void); u8 *bt = box_target(); if (bt) { g_zT_char = bt; g_zT_char_t = now; } }   /* Dec 6: as long as the box is on someone (the 1 s from the trigger pull ended a held burst's steering) */
    if (!g_zT_char || !g_zT_char_t || now - g_zT_char_t > 1000 || fattr_cached("stalelock.txt") != 0xFFFFFFFF) return 0;
    if (!lock_mode()) { g_zT_char = 0; return 0; }   /* only during Flint's special (not after switching to another character) */
    if (!alive_(g_zT_char) && lock_mode() && fattr_cached("oldenemies.txt") == 0xFFFFFFFF) g_zT_char = shot_target();   /* Dec 2: it died: the burst goes on at the next enemy */
    u8 *t = g_zT_char; if (!char_is(t) || !readable(t + 0x54, 4) || !(*(float *)(t + 0x54) > 0.0f)) { g_zT_char = 0; return 0; }
    float B[3]; if (fattr_cached("bodyaim.txt") != 0xFFFFFFFF) { int body_center(u8 *, float *); if (!body_center(t, B)) return 0; }
    else if (t == box_target() && box_point(B)) { }   /* the boxed enemy: the part chosen (box_point) */
    else { float *x = char_xf(t); B[0] = x[9]; B[1] = x[10] + 0.3f; B[2] = x[11];   /* Dec 6: its position now, chest high (the parts lag a moving one), led by 50 ms of its speed */
        if (readable(t + 0x710, 12)) { float *vv = (float *)(t + 0x710); if (vv[0] == vv[0] && vv[0] * vv[0] + vv[2] * vv[2] < 225.0f) { B[0] += vv[0] * 0.05f; B[2] += vv[2] * 0.05f; } } }
    for (int k = 0; k < 3; k++) g_zT[k] = B[k]; g_zT_t = now | 1; return 1; }   /* + the gun's position and the weapon's stored-direction slot (the trail) */   /* zoomed shot: the point the trail ends at (the hit ray is steered there, bray_wrap) */
float g_lockcam_yaw, g_lockcam_pitch; int g_lockcam_on; int g_hand_on; u32 g_hand_t;   /* g_hand_on: the lock ended, the camera keeps its direction (g_lockcam_yaw + the mouse) until Flint has turned to it */
   /* the lock camera's direction (cam_build), which Flint follows (mouse_apply) */
static float g_turn_sgn = 1.0f; static float g_cam_yaw, g_yaw_off; static int g_yaw_act, g_yaw_own;   /* g_yaw_own: zoomed - the camera's yaw is g_cam_yaw (Flint twitched during the game's zoom animation) */   /* g_yaw_off: zoom - the camera's yaw relative to Flint's (eased; Flint is not turned) */   /* zoom: our camera's own yaw while it eases (cam_build) */
static float g_sc_off[3] = {0.0f, 0.444f, -0.485f}, g_sc_E[3], g_sc_D[3], g_sc_dp, g_sc_yaw, g_hip_E[3], g_hip_F[3]; static float g_game_F[3], g_zmouse, g_zyaw0;   /* zoom: the mouse's turn while zoomed in (turn-queue units), Flint's yaw at zoom-in */ static int g_sc_have, g_sc_phase; static u32 g_zoom_t, g_sc_t0, g_sc_t1;
/* g_sc_phase: 1 = gliding from the shoulder view to the final scope view (0.15 s) and holding it until the game's scope camera matches it,
   2 = blending into the game's scope camera (0.15 s), 0 = the game's scope camera */
static void char_basis(u8 *c, float *pos, float *R, float *F) {   /* position (+0x24) and the horizontal right / forward axes of the aim matrix */
    float *x = ((float *(__thiscall *)(void *))(*(u32 **)c)[0x40 / 4])(c) + 9; float *A = (float *)(c + 0x5BC);
    for (int k = 0; k < 3; k++) pos[k] = x[k]; float fx = -A[2], fz = -A[8], l = sqrt_(fx * fx + fz * fz); if (l < 1e-4f) l = 1; F[0] = fx / l; F[1] = 0; F[2] = fz / l;
    float rx = A[0], rz = A[6], m = sqrt_(rx * rx + rz * rz); if (m < 1e-4f) m = 1; R[0] = rx / m; R[1] = 0; R[2] = rz / m; }
/* the special's target switching (not zoomed): characters the game considered for the lock (aim_is_character) are remembered; a mouse
   swipe left or right moves the lock to the nearest one on that side of the screen (g_forced), held until it is gone, another swipe
   or the special's end. noswipe.txt = off */
extern u32 g_rt; static u8 *g_cand[16]; static u32 g_cand_t[16]; u8 *g_forced;
static int char_is(u8 *q) { if (!q || q == (u8 *)g_player_char || (u32)q < 0x80000000u || ((u32)q & 3) || !readable(q, 0x10)) return 0;   /* game objects live at 0x80000000 and up (a low look-alike crashed in its vfunc) */
    { u32 vt = *(u32 *)q; if (vt < 0x10000 || vt > 0x500000 || !readable((void *)vt, 0x44) || ((u32 *)vt)[0x40 / 4] < 0x10000 || ((u32 *)vt)[0x40 / 4] > 0x400000) return 0; } u8 *k = *(u8 **)(q + 0xC); if (!(k && readable(k, 8) && *(u32 *)(k + 4) == 3 && readable(*(void **)q, 0x44))) return 0;
    return readable(q + 0x54, 4) && *(s32 *)(q + 0x54) != 0; }   /* alive: health (+0x54, 0 when dead - README Milestone 7). The lock held on to dead enemies */
u32 g_cand_seen;
void cand_add(u8 *q) { if (!char_is(q)) return; g_cand_seen++; u32 now = GetTickCount(), old = 0; int slot = -1;
    for (int i = 0; i < 16; i++) { if (g_cand[i] == q) { g_cand_t[i] = now; return; } if (slot < 0 || g_cand_t[i] < old) { slot = i; old = g_cand_t[i]; } }
    g_cand[slot] = q; g_cand_t[slot] = now; }
static float *char_xf(u8 *q) { return ((float *(__thiscall *)(void *))(*(u32 **)q)[0x40 / 4])(q); }
static void target_swipe(int dir, u8 *cur) {   /* dir +1 = right on screen */
    extern float g_eye_ours[3], g_cr[3], g_cb[3]; u32 now = GetTickCount(); float s0 = 0; int have0 = 0;
    if (char_is(cur)) { float *x = char_xf(cur); float v[3] = {x[9] - g_eye_ours[0], x[10] - g_eye_ours[1], x[11] - g_eye_ours[2]}; float f = -(v[0] * g_cb[0] + v[1] * g_cb[1] + v[2] * g_cb[2]); if (f > 0.5f) { s0 = (v[0] * g_cr[0] + v[1] * g_cr[1] + v[2] * g_cr[2]) / f; have0 = 1; } }
    u8 *best = 0; float bd = 1e9f;
    for (int i = 0; i < 16; i++) { u8 *q = g_cand[i]; if (!q || q == cur || now - g_cand_t[i] > 4000 || !char_is(q)) continue;
        float *x = char_xf(q); float v[3] = {x[9] - g_eye_ours[0], x[10] - g_eye_ours[1], x[11] - g_eye_ours[2]}; float f = -(v[0] * g_cb[0] + v[1] * g_cb[1] + v[2] * g_cb[2]); if (f < 1.0f) continue;
        float sd = (v[0] * g_cr[0] + v[1] * g_cr[1] + v[2] * g_cr[2]) / f, d = (sd - (have0 ? s0 : 0.0f)) * (float)dir; if (d > 0.01f && d < bd) { bd = d; best = q; } }
    { static u32 nl; if (nl++ < 40) { out("  [swipe] "); out(dir > 0 ? "right" : "left"); out(" from "); hex((u32)cur); out(" to "); hex((u32)best); out("\r\n"); } }
    if (best) g_forced = best; }
/* frame cap state (Nov 23): shared by mouse_apply and the backup in cam_after. The game ran 86-150 frames/s in some sessions (shots missed:
   the aim's depth came from an older shown frame) - mouse_apply, where the cap lived, apparently does not run in every state. */
static u32 g_cap_lastvb, g_cap_ma_t, g_cap_ma_n, g_cap_cam_n, g_cap_bk_n;
/* Nov 23: a time limit, not a wait for the next refresh. Waiting for the next vblank made any frame longer than one refresh wait for the
   one after (heavy scenes fell toward 30 - "frames went back to shit"). Now: at most one game frame per 16.67 ms on average; a late
   frame never waits, and the schedule catches up instead of halving. vblankcap.txt = the old wait for the next refresh. */
static u32 g_nettest_(void);
static void frame_limit(void) {
    IMP void WINAPI Sleep(DWORD); static s64 next, qf; s64 now; if (!qf) QueryPerformanceFrequency(&qf); QueryPerformanceCounter(&now);
    if (fattr_cached("vblankcap.txt") != 0xFFFFFFFF) { extern u32 g_vblanks; static u32 lv; u32 t0 = GetTickCount(); while (*(volatile u32 *)&g_vblanks == lv && GetTickCount() - t0 < 20) Sleep(0); lv = *(volatile u32 *)&g_vblanks; return; }
    s64 T = qf * 1000 / 60000;   /* 16.67 ms */
    if (next && now < next) { while (now < next) { Sleep(0); QueryPerformanceCounter(&now); } }   /* Sleep(0) only: Sleep(1) slept a whole 15.6 ms tick here (game held at ~42) */
    next = (next && now - next < T) ? next + T : now + T; }
/* Dec 16: in the heaviest views the viewer is a little slower than 60; the game then filled the whole 32 MB queue and everything was shown ~5 frames
   (80 ms) late. Now the game waits (at most 25 ms a frame) while more than 2 finished pictures are waiting. The same speed, much less delay.
   nolagcap.txt = off. Log: [lagcap] every 10 s when it waited. */
static void lag_limit(void) {
    IMP void WINAPI Sleep(DWORD); int render_gl_behind(void); static u32 nw, ms, tl; u32 t0 = GetTickCount(); if (!tl) tl = t0;
    if (render_gl_behind() > 2 && fattr_cached("nolagcap.txt") == 0xFFFFFFFF) { while (render_gl_behind() > 2 && GetTickCount() - t0 < 25) Sleep(0); nw++; ms += GetTickCount() - t0; }
    if (t0 - tl >= 10000) { if (nw) { out("  [lagcap] waits "); dec(nw); out(" ms "); dec(ms); out(" in 10 s\r\n"); } nw = ms = 0; tl = t0; } }
void mouse_apply(u8 *c) {
    {   /* frame cap (Nov 21): after the speed fixes the game ran ~170 frames/s against a 60 Hz screen; each shown frame was the newest
           of ~3 unevenly spaced ones (choppy aiming) and the viewer fell behind. As on the Xbox: one game frame per screen refresh (the
           vblank counter follows the monitor), at most 20 ms of waiting. nofpscap.txt = uncapped */
        /* (the cap itself is in cam_after now: it runs once per frame in every state; with both hooks some frames waited twice) */
        g_cap_ma_t = GetTickCount() | 1; g_cap_ma_n++; }
    g_input_tid = GetCurrentThreadId(); (void)scoped();   /* every frame: the viewer samples depth under the right crosshair */
    if (readable(c + 0x490, 4) && *(float *)(c + 0x490) < 60.0f && fattr_cached("infinitespecial.txt") != 0xFFFFFFFF) *(float *)(c + 0x490) = 100.0f;   /* TEST (Nov 28, user): infinite special energy, refilled below 60 */
    g_ctl_tick = GetTickCount(); (void)pose_update;   /* Milestone 93: the RUN/DASH switch is off (DASH is already the run of these characters; switching fought the game's own requests and froze the animation) */
    int view_mouse(s32 *, s32 *); s32 mx, my; view_mouse(&mx, &my); mx += g_fake_dx; my += g_fake_dy;
    static s32 lx, ly, init; static s64 lt, qf; s64 now; if (!qf) QueryPerformanceFrequency(&qf); QueryPerformanceCounter(&now);
    extern u32 g_mouse_back; static u32 vagain; if (g_mouse_back) { g_mouse_back = 0; init = 0; vagain = 1; }   /* Dec 15: back from the controller: from where the game looks now */
    if (!init || c != g_player_char) { init = 1; lx = mx; ly = my; lt = now; return; }
    float dt = (float)(now - lt) / (float)qf; s32 dx = mx - lx, dy = my - ly; lx = mx; ly = my; lt = now;
    if (dt <= 0.0005f || dt > 0.25f) return;
    {   static u32 tl0, off0; u32 n0 = GetTickCount(); if (n0 - tl0 > 1000) { tl0 = n0; off0 = fattr_cached("nolocksteer.txt") != 0xFFFFFFFF; }
        if (!lock_mode()) g_forced = 0; else if (g_forced && !char_is(g_forced)) g_forced = 0;
        if (lock_char() && !scoped() && fattr_cached("noswipe.txt") == 0xFFFFFFFF) {   /* a swipe: 60 px of mouse within 0.25 s */
            static s32 acc; static u32 acc_t, cool; u32 nw = GetTickCount(); if (nw - acc_t > 250) { acc = 0; acc_t = nw; } acc += dx;
            s32 far_ = g_ctl ? 900 : 60; if ((acc > far_ || acc < -far_) && nw - cool > 400) { u8 *r = (u8 *)g_rt; u8 *cur = g_forced ? g_forced : (r && readable(r + 0x5D0, 4) ? *(u8 **)(r + 0x5D0) : 0); target_swipe(acc > 0 ? 1 : -1, cur); acc = 0; acc_t = nw; cool = nw; } }
        { s32 adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy; if (adx + ady > 3) { extern u32 g_mouse_move_t; g_mouse_move_t = GetTickCount(); } }   /* mouse input stops the lock */
        u8 *lock_target(void); if (!off0 && lock_target()) { g_yaw_own = 0; g_yaw_off = 0;
            dx = 0; dy = 0; } }   /* locked: the mouse only swipes; the camera turns to the target (cam_build) and Flint follows it (below) */   /* locked: the game's own lock turns Flint (ours on top of it was choppy); the camera follows her */   /* opt-in (locksteer.txt): taking the mouse made aiming choppy */   /* locked: the mouse only swipes; Flint and the camera are steered at the target below */   /* a chosen target: Flint is steered at it below (the mouse only swipes) */   /* (zoomed: the camera follows the lock's aim, not its own zoom yaw) */   /* locked on: the game steers the aim; our pitch and turn fought it (screen shake). nolocksteer.txt = off */
    int view_key(int); int srow = scoped() ? 2 : aim_held() ? 1 : 0;   /* Dec 2: look, aim (right button) and scope have their own speeds (the pause menu's sliders) */
    float k = g_ctl ? 0.0004f /* VS_RAD */ : (float)g_sens[srow] * 0.00006f;   /* radians per pixel: 0.003 at 50 */
    {   /* Milestone 93: slower turning while sprinting (sprintsens.txt: percent, default 50) */
        extern u32 g_sprinting; static u32 pct = 50, tl; u32 nw = GetTickCount(); if (nw - tl > 1000) { tl = nw; pct = 50; HANDLE f = CreateFileA("sprintsens.txt", 0x80000000, 1, 0, 3, 0x80, 0);
            if (f != (HANDLE)-1) { char s[8] = {0}; DWORD n = 0; ReadFile(f, s, 7, &n, 0); CloseHandle(f); u32 v = 0; for (DWORD i = 0; i < n && s[i] >= 0x30 && s[i] <= 0x39; i++) v = v * 10 + (s[i] - 0x30); if (v) pct = v; } }
        { extern u32 g_sprint_pct; g_sprint_pct = g_ctl ? 100 : pct; if (g_sprinting) k *= (float)g_sprint_pct * 0.01f; }   /* (the controller always sprints: full speed) */
        { static u32 tl2; u32 n2 = GetTickCount(); if (g_sprinting && n2 - tl2 > 3000) { tl2 = n2; out("  [sens] sprinting: mouse x"); dec(pct); out("%\r\n"); } } }
    /* aim mode (Milestone 87): right button held = the game's zoom (Character_DoAction 16 = zoom in one level, 19 = zoom
       out; zoom level at +0x7A8; weapons without a scope have none) and a slower mouse */
    { int view_key(int); extern u32 g_aiming; static u32 fa, tfa; u32 nf = GetTickCount(); if (nf - tfa > 1000) { tfa = nf; fa = fattr_cached("forceaim.txt") != 0xFFFFFFFF; } g_aiming = aim_held() || fa; }   /* forceaim.txt: test */   /* right button: our aim state (camera, see view_adjust) */
    /* turning: 1:1 with the mouse, but at most 7 rad/s; faster swipes are spread over the next frames (backlog <= 1.5 rad)
       so the body and the camera keep up */
    static float pend; pend += (float)(dx * g_yaw_sign) * k; if (g_zoom_t) g_zmouse += (float)(dx * g_yaw_sign) * k; if (pend > 3.0f) pend = 3.0f; if (pend < -3.0f) pend = -3.0f;
    if (pend != 0.0f && !*(u32 *)(c + 0x604) && !*(u32 *)(c + 0x638)) { float step = pend, lim = 60.0f * dt;   /* Milestone 95: 15 rad/s queued fast flicks (up to 3 rad behind the mouse) */ { extern u32 g_sprinting; extern u32 g_sprint_pct; if (g_sprinting) lim *= (float)g_sprint_pct * 0.01f; }   /* the turn-rate cap is slowed too while sprinting */   /* up to 15 rad/s (the camera is built from the character, so it keeps up) */ if (step > lim) step = lim; if (step < -lim) step = -lim; pend -= step;
        float ts = *(float *)(c + 0x7EC); if (ts < 0.001f) ts = 1.0f; *(float *)(c + 0x5F8) = step / (ts * dt);
        {   /* Milestone 95 probe: the mouse backlog (rad x1000), the game's turn speed, the input set, and how far the aim really turned since last time */
            static u32 tlp, np; static float lay; u32 nw = GetTickCount(); float *A = (float *)(c + 0x5BC); extern float atan2_ext(float, float); float ay = atan2_ext(A[6], A[0]);
            if (np < 20 && nw - tlp > 250 && (pend > 0.05f || pend < -0.05f)) { tlp = nw; np++; float da = ay - lay; while (da > 3.14159f) da -= 6.28318f; while (da < -3.14159f) da += 6.28318f;
                out("  [turnprobe] backlog "); fo(pend); out("step "); fo(step); out("turnspeed "); fo(ts); out("input "); fo(*(float *)(c + 0x5F8)); out("dt us "); dec((u32)(dt * 1e6f)); out(" aim moved "); fo(da); out("\r\n"); }
            lay = ay; }
        /* the game's follow camera turns by the stick input in +0x600 (it reads and clears it, 0x709A4); feed it the same
           turn, as "set turn input" would (turn = type rate +0x2D0 x input), so it keeps up with the character (Milestone 87) */
        { u8 *ty = *(u8 **)(c + 0xC); float tr = (u32)ty > 0x10000 ? *(float *)(ty + 0x2D0) : 1.57f; if (tr < 0.01f) tr = 1.57f; *(float *)(c + 0x600) = step / (tr * dt); } }
    else if (*(u32 *)(c + 0x604) || *(u32 *)(c + 0x638)) pend = 0;
    {   /* Milestone 93: the view pitch is ours (g_view_pitch, the mouse); the character's aim pitch follows it, except while
           sprinting, when it eases up to ~55 degrees so the aim IK raises the gun. The camera is built from the view pitch. */
        extern float g_view_pitch, g_sprint_t, g_pose_t; extern u32 g_sprinting; static u32 vinit; static u8 *vc;
        if (!vinit || vc != c || vagain) { vagain = 0; vinit = 1; vc = c; g_view_pitch = *(float *)(c + 0x5F4); }
        g_view_pitch += (float)(-dy * g_pitch_sign) * k;
        {   /* zoom on our camera: zoomed in, our camera's eye eases from the shoulder to the scope's eye (cam_build), its direction stays ours.
               On zoom-in the view eases onto the world point that was under the reticle (pitch: g_view_pitch; yaw: the camera's own yaw,
               g_cam_yaw, with Flint turning after it); zooming out eases back to where the reticle was. noscopepoint.txt = the plain lift only */
            extern float g_hip_p11; int reticle_world(float *T); extern float atan2_ext(float, float);
            static int wz; static float lift_t, lift_a, RT[3], ygoal, zm, base_y, yoff_t; static u32 rt_t, ya_t; const float ysign = 1.0f;
            u32 nw = GetTickCount(); int z; { static u32 zon_t; if (scoped()) { z = 1; zon_t = nw; } else z = wz && nw - zon_t < 150; }   /* a zoom-out counts after 0.15 s off: a flickering zoom flag
                (or the special check) re-ran zoom-in / zoom-out every few frames - the pitch sawtooth (shake) while zoomed in a special */
            float P_[3], R_[3], F_[3]; char_basis(c, P_, R_, F_); float cy = atan2_ext(F_[0], F_[2]);
            float ease = dt * 10.0f; if (ease > 1.0f) ease = 1.0f;
            float mraw = (float)(dx * g_yaw_sign) * k;
            {   /* which way the turn queue turns Flint's yaw (this yaw convention): learnt from mouse turns outside the zoom */
                static float pcy, pm, corr; static int have; if (have && !z) { float d = cy - pcy; while (d > 3.14159f) d -= 6.28318f; while (d < -3.14159f) d += 6.28318f; if (pm > 0.003f || pm < -0.003f) corr += pm * d; if (corr > 1.0f) corr = 1.0f; if (corr < -1.0f) corr = -1.0f; }
                pcy = cy; pm = mraw; have = 1; g_turn_sgn = corr < 0 ? -1.0f : 1.0f; }
            float mang = mraw * g_turn_sgn * ysign;   /* the mouse's turn this frame (radians of yaw) */
            if (!z) { float T[3]; if (reticle_world(T)) { RT[0] = T[0]; RT[1] = T[1]; RT[2] = T[2]; rt_t = nw | 1; } }
            if (z && !wz) {   /* zoom in */
                base_y = cy; zm = 0; ygoal = cy;
                float t = (50.0f / 240.0f) / g_hip_p11; float W = (g_view_pitch - lift_a) + (t - t * t * t / 3.0f);
                if (rt_t && nw - rt_t < 1000 && fattr_cached("noscopepoint.txt") == 0xFFFFFFFF) {
                    float E[3], D[3]; for (int q = 0; q < 3; q++) E[q] = P_[q] + R_[q] * g_sc_off[0] + (q == 1 ? g_sc_off[1] : 0.0f) + F_[q] * g_sc_off[2];
                    for (int q = 0; q < 3; q++) D[q] = RT[q] - E[q]; float h = sqrt_(D[0] * D[0] + D[2] * D[2]);
                    if (h > 1.0f) { W = atan2_ext(D[1], h); float yg = atan2_ext(D[0], D[2]), d = yg - cy; while (d > 3.14159f) d -= 6.28318f; while (d < -3.14159f) d += 6.28318f; if (d < 0.3f && d > -0.3f) ygoal = cy + d; } }
                lift_t = W - (g_view_pitch - lift_a); if (lift_t > 0.4f) lift_t = 0.4f; if (lift_t < -0.4f) lift_t = -0.4f;
                yoff_t = ygoal - cy; g_cam_yaw = cy; g_yaw_own = 1;
                static u32 nl; if (nl++ < 20) { out("  [zoom] in: pitch lift mrad "); fo(lift_t); out("yaw mrad "); fo(ygoal - cy); out("\r\n"); } }
            if (!z && wz) {   /* zoom out: back to the shoulder view, turned back so the reticle lands where it was */
                g_yaw_off = g_cam_yaw + g_yaw_off - cy; while (g_yaw_off > 3.14159f) g_yaw_off -= 6.28318f; while (g_yaw_off < -3.14159f) g_yaw_off += 6.28318f;
                g_yaw_own = 0; lift_t = 0; yoff_t = 0; }   /* back on Flint's yaw from where the camera is, eased */
            if (z) { zm += mang; g_cam_yaw += mang; }
            {   float dl = (lift_t - lift_a) * ease; lift_a += dl; g_view_pitch += dl; }   /* the pitch eases (both ways) */
            if (lock_mode()) { yoff_t = 0; g_yaw_off = 0; g_yaw_own = 0; }   /* in a special the lock steers: no zoom yaw offset (it came back in the frames the lock dropped: shake) */
            g_yaw_off += (yoff_t - g_yaw_off) * ease; if (yoff_t == 0.0f && g_yaw_off < 0.0005f && g_yaw_off > -0.0005f) g_yaw_off = 0.0f;   /* eased both ways; the mouse turns Flint and the camera together */
            if (g_yaw_own && !*(u32 *)(c + 0x604) && !*(u32 *)(c + 0x638) && fattr_cached("noflintfollow.txt") == 0xFFFFFFFF) {   /* zoomed: Flint turns after the camera,
                    a third of the gap per frame (no overshoot), so the game's own aim, its red reticle and its hit ray follow the crosshair */
                float er = g_cam_yaw + g_yaw_off - cy; while (er > 3.14159f) er -= 6.28318f; while (er < -3.14159f) er += 6.28318f; if (er < 0.5f && er > -0.5f) pend = er * g_turn_sgn * 0.35f; }
            wz = z; }
        u8 *lock_target(void); u8 *lt_ = lock_target();
        { extern float g_lockcam_yaw, g_lockcam_pitch; extern int g_lockcam_on;
          if (lt_ && g_lockcam_on && fattr_cached("locksteer.txt") == 0xFFFFFFFF) {   /* Flint follows the lock camera: a third of the gap per frame */
            extern float atan2_ext(float, float); float P_[3], R_[3], F_[3]; char_basis(c, P_, R_, F_); float er = g_lockcam_yaw - atan2_ext(F_[0], F_[2]);
            while (er > 3.14159f) er -= 6.28318f; while (er < -3.14159f) er += 6.28318f; if (!*(u32 *)(c + 0x604) && !*(u32 *)(c + 0x638) && er < 1.0f && er > -1.0f) pend = er * g_turn_sgn * 0.6f;
            g_view_pitch += (g_lockcam_pitch - g_view_pitch) * 0.6f; }
          else if (g_hand_on) {   /* the lock ended: the mouse turns the camera's kept direction, Flint turns to it */
            extern float atan2_ext(float, float); g_lockcam_yaw += (float)(dx * g_yaw_sign) * k * g_turn_sgn; float P_[3], R_[3], F_[3]; char_basis(c, P_, R_, F_); float er = g_lockcam_yaw - atan2_ext(F_[0], F_[2]);
            while (er > 3.14159f) er -= 6.28318f; while (er < -3.14159f) er += 6.28318f; if (!*(u32 *)(c + 0x604) && !*(u32 *)(c + 0x638)) pend = er * g_turn_sgn * 0.6f; } }
        {   /* probe: the camera more than 0.1 rad off Flint while locked - what holds her? */
            static u32 tl, nl; u32 nw = GetTickCount(); if ((g_lockcam_on || g_hand_on) && nl < 200 && nw - tl > 250) { extern float atan2_ext(float, float); float P_[3], R_[3], F_[3]; char_basis(c, P_, R_, F_);
                float er = g_lockcam_yaw - atan2_ext(F_[0], F_[2]); while (er > 3.14159f) er -= 6.28318f; while (er < -3.14159f) er += 6.28318f;
                if (er > 0.1f || er < -0.1f) { tl = nw; nl++; out("  [lockgap] "); out(g_hand_on ? "after" : "locked"); out(" gap mrad "); fo(er); out("+604 "); hex(*(u32 *)(c + 0x604)); out(" +638 "); hex(*(u32 *)(c + 0x638)); out(" queue "); fo(pend); out("\r\n"); } } }
        if (lt_ && char_is(lt_) && fattr_cached("locksteer.txt") != 0xFFFFFFFF) {   /* locked: Flint (and the camera with her) turned at the target, so it stays
                in front and centred: yaw through the turn queue (a third of the gap per frame), pitch eased */
            extern float atan2_ext(float, float); float P_[3], R_[3], F_[3]; char_basis(c, P_, R_, F_); float *x = char_xf(lt_);
            float v[3] = {x[9] - P_[0], x[10] + 0.35f - (P_[1] + 0.7f), x[11] - P_[2]}, h = sqrt_(v[0] * v[0] + v[2] * v[2]);
            if (h > 0.5f) { float er = atan2_ext(v[0], v[2]) - atan2_ext(F_[0], F_[2]); while (er > 3.14159f) er -= 6.28318f; while (er < -3.14159f) er += 6.28318f;
                static u8 *gt_; static u32 gt0; u32 gn = GetTickCount(); if (gt_ != lt_) { gt_ = lt_; gt0 = gn; } float ramp = (gn - gt0) / 300.0f; if (ramp > 1.0f) ramp = 1.0f;   /* a new lock: the turn eases in (the game swings too: together they overshot) */
                /* moving targets: the target's own yaw rate (its bearing's change since last frame) is added, so Flint keeps pace instead of trailing */
                static float pby; static u8 *pbt; float by = atan2_ext(v[0], v[2]), ff = 0; if (pbt == lt_) { ff = by - pby; while (ff > 3.14159f) ff -= 6.28318f; while (ff < -3.14159f) ff += 6.28318f; if (ff > 0.2f || ff < -0.2f) ff = 0; } pby = by; pbt = lt_;
                if (!*(u32 *)(c + 0x604) && !*(u32 *)(c + 0x638)) pend = (er * (0.12f + 0.43f * ramp) + ff) * g_turn_sgn;   /* stronger (user): up to 0.55 of the gap per frame */
                float wp = atan2_ext(v[1], h); static float wps; static u8 *wpt; if (wpt != lt_) { wpt = lt_; wps = g_view_pitch; }
                { static float pwp; static u8 *pwt; float fp = (pwt == lt_) ? wp - pwp : 0; if (fp > 0.1f || fp < -0.1f) fp = 0; pwp = wp; pwt = lt_; wps += (wp - wps) * 0.15f + fp; }
                g_view_pitch += (wps - g_view_pitch) * 0.45f; } }   /* the target pitch filtered (~0.2 s): Flint's and the target's bobbing made it twitch (zoomed shake) */
        if (g_view_pitch > 1.047f) g_view_pitch = 1.047f; if (g_view_pitch < -1.047f) g_view_pitch = -1.047f;
        float st = dt * 6.0f; if (st > 1) st = 1; static u32 nogunup = 2; if (nogunup == 2) nogunup = fattr_cached("gunup.txt") == 0xFFFFFFFF;   /* opt-in: the run animation ignores the aim pitch, so this did not raise the gun */
        g_sprint_t += ((g_sprinting && !nogunup ? 1.0f : 0.0f) - g_sprint_t) * st;
        { extern float g_pose_t, g_held_base; int heavy = g_held_base > 0.68f;   /* measured: minigun 0.78-0.81 m, Regen 0.39-0.59 m (picked mid-switch) */   /* Milestone 97: a heavy gun carried low (the RVG-50 minigun) keeps the game's own run animation (user) */
          int sp_ = 0; {   /* Nov 28: special active = the energy (player +0x490) is below its highest value of the last 4 s. Tex's special drains in steps
                              with a little refill between them, so the drop-based special_steady flickered off between steps and the pose eased back in
                              (his right hand kept trying to rise). Sampled every frame here. */
              static float es[64]; static u32 et[64], ei, elast; u8 *pc = (u8 *)g_player_char; u32 nw = GetTickCount();
              if (pc && readable(pc + 0x490, 4)) { float e = *(float *)(pc + 0x490); if (nw - elast >= 62) { elast = nw; es[ei & 63] = e; et[ei & 63] = nw; ei++; }   /* 64 x 62 ms = 4 s */
                  float mx = e; for (int k = 0; k < 64; k++) if (et[k] && nw - et[k] < 4000 && es[k] > mx) mx = es[k]; sp_ = e < mx - 0.3f; } }
          int sp = g_sprinting && !heavy && ((!sp_ && !special_steady()) || fattr_cached("sprintposespecial.txt") != 0xFFFFFFFF);   /* Nov 28 (user): no sprint pose during a special - it fought Tex's own gun-raising special animation; sprint speed unchanged */
          float pt = dt * (sp ? 8.0f : 25.0f); if (pt > 1) pt = 1; g_pose_t += ((sp ? 1.0f : 0.0f) - g_pose_t) * pt; if (!sp && g_pose_t < 0.02f) g_pose_t = 0; }   /* eases in over ~0.3 s, out over ~0.1 s */
        float p = g_view_pitch * (1.0f - g_sprint_t) + 0.96f * g_sprint_t;   /* through Character_SetAimPitch (stdcall: character, pitch; clamps, updates the aim matrix) */
        if (p != *(float *)(c + 0x5F4)) { ((float (__stdcall *)(void *, float))0x11E7C0)(c, p); __asm__ volatile("fstp %%st(0)" ::: "memory"); } }
    {   /* Milestone 95: the body turns with the camera. The character transform (vfunc +0x40: 3x3 rotation, position +0x24) is
           what the model is drawn from; the game turns it toward the movement direction / aim at its own rate (up to ~45 degrees
           behind the aim). Its yaw is set to the aim's (+0x5BC) every frame. bodylag.txt = the game's own turning. */
        /* Writing the transform made him spin; the body's heading is +0x434 (radians 0..2pi, body yaw = pi - heading), its target +0x4A0.
           Walking, the game sets the target from the aim; standing, it leaves both until the gap is large. Both are set from the aim. */
        /* that froze him (standing turns are turn-in-place motions driven from these); kept opt-in only: bodyhead.txt */
        static u32 off = 2, tl; u32 nw = GetTickCount(); if (nw - tl > 1000) { tl = nw; off = fattr_cached("bodyhead.txt") == 0xFFFFFFFF; }
        if (!off && !*(u32 *)(c + 0x604) && !*(u32 *)(c + 0x638)) { float *A = (float *)(c + 0x5BC); extern float atan2_ext(float, float);
            float h = 3.14159265f - atan2_ext(A[6], A[0]); while (h < 0) h += 6.2831853f; while (h >= 6.2831853f) h -= 6.2831853f;
            *(float *)(c + 0x434) = h; *(float *)(c + 0x4A0) = h; } }
}
void input_report(void) { u8 *c = (u8 *)g_player_char; out("  [aim] player "); hex((u32)c); out(" mouse "); dec(g_mouse_on); out(" lock calls "); dec(g_lock_calls); out(" neutralized "); dec(g_lock_hits);
    if (c && (!readable(c, 0x800) || !readable(*(u8 **)(c + 0xC), 0x2D4))) c = 0;   /* Dec 3: after a match the character is gone and its type pointer was 0xFFFFFFFF: crash in the menu */
    if (c) { out(" +638 "); hex(*(u32 *)(c + 0x638)); out(" +604 "); hex(*(u32 *)(c + 0x604));
        float ts = *(float *)(c + 0x7EC), tr = 0, fr = *(float *)(c + 0x7DC); u8 *ty = *(u8 **)(c + 0xC); if ((u32)ty > 0x10000) tr = *(float *)(ty + 0x2D0);
        out(" turnspeed x1000 "); dec((u32)(s32)(ts * 1000)); out(" type turn x1000 "); dec((u32)(s32)(tr * 1000)); out(" friction x1000 "); dec((u32)(s32)(fr * 1000));
        out(" motion "); hex(*(u32 *)(c + 0x1FC)); out(" req "); hex(*(u32 *)(c + 0x200)); }
    { extern u32 g_last_pad[3]; out(" LT/RT "); dec((g_last_pad[2] >> 16) & 255); out("/"); dec(g_last_pad[2] >> 24); }
    out("\r\n"); }
/* Dec 3 (first online match): CharacterType_HandlePlayerInput runs for every player of the match on every PC, the remote ones too; the last one handled
   became "the player" and the first one got the mouse, so the friend could not turn. The player's number (1-8) is at +0x18 of the player object (the
   caller's [esp+0x14]); number -> input device ([0x469948]+0x22C+4n) -> +0xC4 -> +0xBC = the controller on this PC, 4 or no pointer = not on this PC
   (the game's own test, 0x8B880). The keyboard and mouse are controller 0, so on a split screen they belong to player 1. Nothing is filtered unless
   a better player was handled in the last 0.5 s. */
int move_mine(u8 *pl, u8 *c) {
    static u32 local_t, pad0_t, seen[9]; static u8 *seenc[9]; u32 now = GetTickCount() | 1;
    if ((u32)pl < 0x10000 || !readable(pl, 0x1C)) return 1; u32 n = *(u32 *)(pl + 0x18); if (n < 1 || n > 8) return 1;
    u8 *m = *(u8 **)0x469948, *dev = m && readable(m + 0x230, 32) ? *(u8 **)(m + 0x22C + 4 * n) : 0, *b = dev && readable(dev + 0xC4, 4) ? *(u8 **)(dev + 0xC4) : 0;
    u32 pad = b && readable(b + 0xBC, 4) ? *(u32 *)(b + 0xBC) : 4; if (pad > 4) pad = 4;
    if (pad < 4) local_t = now; if (pad == 0) pad0_t = now;
    int mine = pad == 0 || (pad == 4 ? !(local_t && now - local_t < 500) : !(pad0_t && now - pad0_t < 500));
    u32 k = (pad << 1 | (u32)mine) + 1; if (seen[n] != k || seenc[n] != c) { static u32 nl; seen[n] = k; seenc[n] = c;
        if (nl++ < 200) { out("  [players] player "); dec(n); out(" character "); hex((u32)c); if (pad < 4) { out(" controller "); dec(pad); } else out(" not on this PC"); out(mine ? " = mouse\r\n" : "\r\n"); } }
    return mine; }
/* online (netsync part below): every player's mouse data comes from the shared input record, on every PC alike */
void net_apply(u8 *pl, u8 *c); extern u32 g_online;
void move_hook(u8 *pl, u8 *c) {
    int rep_nolocal(void); int mine = move_mine(pl, c); if (mine) g_player_char = rep_nolocal() ? 0 : c;
    if (g_online) { net_apply(pl, c); return; }
    if (mine) { extern u32 g_mouse_back; if (g_mouse_on) mouse_apply(c); else g_mouse_back = 1; } }
__attribute__((naked)) static void move_stub(void) { __asm__ volatile(
    "movl (%esp), %edx\n\t cmpl $0x1332A0, %edx\n\t jb 1f\n\t cmpl $0x1351C0, %edx\n\t jae 1f\n\t"
    "pushl %eax\n\t pushl %ecx\n\t pushl %ecx\n\t pushl 0x24(%esp)\n\t call _move_hook\n\t addl $8, %esp\n\t popl %ecx\n\t popl %eax\n"
    "1:\n\t subl $8, %esp\n\t movl 8(%eax), %edx\n\t pushl $0x11E576\n\t ret"); }
/* Milestone 105: the reticle's object (+0x5E4) is not the enemy: it is one targeting object (type 16, the follow camera's
   vtable) that drives the lock-on and also picks what holding X picks up. Blanking it always (Milestone 87) made weapons on
   the ground impossible to pick up; keeping it brought the lock-on back. So it is blanked except while X is held (the
   pick-up / reload button): then the game sees it as usual and the weapon under the player is picked up. */
extern u32 g_last_pad[3];
static int x_held(void) { return ((g_last_pad[1] >> 16) & 255) > 30; }
/* special abilities (Flint's auto-lock): the lock-on and reticle targets are let through for 90 s after the special (White) is pressed
   (where the game keeps 'special active' is not known yet). nospeciallock.txt = blank them as before. */
/* special-state probe (always on until found): snapshots of the player character's first 0x1800 bytes; on each press of the
   special (White) the snapshot from just before is compared with the state 1.5 s later, and every 32-bit field that changed to a
   small integer value (flags, states) is logged; pressing again shows which flip back. -> [special] lines in bfloader.log */
static void special_probe(void) {
    static u8 snap[0x1800], before[0x1800]; static u32 tsnap, tpress, was, n; u8 *c = (u8 *)g_player_char; u32 now = GetTickCount();
    if (!c || !readable(c, 0x1800) || n >= 24) return;
    u32 w = ((g_last_pad[2] >> 8) & 255) > 30;
    if (w && !was) { for (u32 i = 0; i < 0x1800; i++) before[i] = snap[i]; tpress = now | 1; }
    was = w;
    if (tpress && now - tpress > 1500) { tpress = 0; n++; out("  [special] press "); dec(n); out(" changed small fields:");
        u32 k = 0; for (u32 o = 0; o < 0x1800 && k < 40; o += 4) { u32 a = *(u32 *)(before + o), b = *(u32 *)(c + o); if (a != b && a < 0x10000 && b < 0x10000) { out(" +"); hex(o); out(" "); dec(a); out(">"); dec(b); k++; } }
        out("\r\n  [special] press "); dec(n); out(" floats that went down (x1000):"); k = 0;   /* an energy amount draining while the special is on */
        for (u32 o = 0; o < 0x1800 && k < 40; o += 4) { float a = *(float *)(before + o), b = *(float *)(c + o); if (a > 0.001f && a < 100000.0f && b < a && b > -1.0f && a - b < a * 0.9f && a - b > a * 0.0005f) { out(" +"); hex(o); out(" "); dec((u32)(a * 1000)); out(">"); dec((u32)(b * 1000)); k++; } }
        out("\r\n"); }
    if (now - tsnap > 200) { tsnap = now; for (u32 i = 0; i < 0x1800; i++) snap[i] = c[i]; } }
static u32 g_special_drain_ms;
u32 g_energy_rise_ms;
static int special_on(void) {   /* the special is on while its energy (player character +0x490, a float, 100 = full) is draining (found by probe) */
    static u32 tl, off, drain_ms; static float last = -1; static void *lastc; u32 now = GetTickCount();
    if (now - tl > 1000) { tl = now; off = fattr_cached("nospeciallock.txt") != 0xFFFFFFFF; }
    u8 *c = (u8 *)g_player_char; if (off || !c || !readable(c + 0x490, 4)) return 0;
    float e = *(float *)(c + 0x490); if ((void *)c != lastc) { lastc = c; last = e; drain_ms = 0; }
    if (e < last - 0.0001f) { static u32 ng; if (drain_ms && now - drain_ms > 150 && now - drain_ms < 5000 && ng < 200) { ng++; out("  [drainpause] ms "); dec(now - drain_ms); out("\r\n"); } drain_ms = now | 1; } if (e > last + 0.0001f && e < last + 5.0f) g_energy_rise_ms = now | 1; last = e;   /* (rising slowly: refilling, the special is over; not infinitespecial.txt's jump to 100) */
    { static u32 tlog, nlog; if (now - tlog > 500 && nlog < 400) { tlog = now; nlog++; out("  [energy] char "); hex((u32)c); out(" x1000 "); dec((u32)(e * 1000 + 0.5f)); out(drain_ms && now - drain_ms < 1500 ? " ON" : ""); out(" white "); dec(((g_last_pad[2] >> 8) & 255) > 30); out("\r\n"); } }
    g_special_drain_ms = drain_ms; return drain_ms && now - drain_ms < 1500; }   /* (the energy drops in steps, not every frame) */
static int special_steady(void) { special_on(); return g_special_drain_ms && GetTickCount() - g_special_drain_ms < 3000; }
static int special_hold(void) {   /* for the lock-on: the special counts as on through energy-step gaps (2.2 s) and from the moment White is pressed
    (the energy only starts dropping a moment later); the flickering check cleared the target the game was locking onto */
    static u32 tw; u32 now = GetTickCount(); if (((g_last_pad[2] >> 8) & 255) > 30) tw = now | 1;
    special_on(); return (g_special_drain_ms && now - g_special_drain_ms < 2200) || (tw && now - tw < 1500); }
u32 g_t16;   /* when the game last had its targeting object (type 16) as the reticle object: only lock-on specials (Flint's) make it */
extern u32 g_cand_seen; static u32 g_arch_lock[8], g_arch_no[8];   /* character types whose special locks onto characters (Flint) / does not (Tex's Berserker: aim assist yanked the aim) */
static void arch_add(u32 *l, u32 a) { for (int i = 0; i < 8; i++) { if (l[i] == a) return; if (!l[i]) { l[i] = a; return; } } }
static int arch_in(const u32 *l, u32 a) { for (int i = 0; i < 8; i++) if (l[i] == a) return 1; return 0; }
static int lock_mode(void) { u32 now = GetTickCount(); if (fattr_cached("noflintlock.txt") != 0xFFFFFFFF) return 0;   /* (user, Nov 21) the Flint lock-on fix is off for now: flintlock.txt = on */
    if (!special_hold()) return 0;
    {   /* Dec 2: whose special this is comes from the game: character type (+0xC) +0x324 = combat skill (0x12E590 makes the skill object from it): 2 = CSKILL_FLINT,
           1 Brutus, 3 Tex, 4 Hawk, up to 21. The learning below took other characters' specials for hers (the "locked character" it looked at is a gun's target). oldskill.txt = old */
        u8 *p1 = (u8 *)g_player_char; u8 *ty1 = p1 && readable(p1 + 0xC, 4) ? *(u8 **)(p1 + 0xC) : 0;
        if (ty1 && readable(ty1 + 0x324, 4) && fattr_cached("oldskill.txt") == 0xFFFFFFFF) { u32 sk = *(u32 *)(ty1 + 0x324);
            static u32 ls = 99, nl; if (sk != ls && nl++ < 40) { ls = sk; out("  [special] combat skill "); dec(sk); out(sk == 2 ? " = Flint: lock-on\r\n" : ": no lock-on\r\n"); }
            return sk == 2; } }
    if (!(g_t16 && now - g_t16 < 1500)) return 0;
    u8 *pc = (u8 *)g_player_char; u32 a = pc && readable(pc + 0xC, 4) ? *(u32 *)(pc + 0xC) : 0; if (!a) return 0;
    if (arch_in(g_arch_lock, a)) return 1; if (arch_in(g_arch_no, a)) return 0;
    if (fattr_cached("oldlocklearn.txt") == 0xFFFFFFFF) {   /* Nov 28: an unknown special counts as a lock-on one only once the game really locks a character (the
        targeting object's +0x5D0). Counting it as one for its first 3 s (and while no enemies were offered) took Tex's special for a lock: no sprint,
        the lock's arm and camera handling. oldlocklearn.txt = that old way. */
        u8 *r = (u8 *)g_rt; if (r && readable(r + 0x5D0, 4)) { u8 *q = *(u8 **)(r + 0x5D0); if (q && q != pc && readable(q, 0x10)) { u8 *k = *(u8 **)(q + 0xC);
            if (k && readable(k, 8) && *(u32 *)(k + 4) == 3) { arch_add(g_arch_lock, a); out("  [special] this character's special locks on (game lock seen)\r\n"); return 1; } } }
        return 0; }
    static u32 ua, ut, uc; if (ua != a || now - ut > 6000) { ua = a; ut = now; uc = g_cand_seen; }   /* unknown: a lock-on special for its first 3 s; no lock by then = not one */
    if (now - ut > 3000 && g_cand_seen - uc < 30) { ut = now - 2000; uc = g_cand_seen; }   /* no enemies offered yet: keep waiting */
    if (now - ut > 3000) { arch_add(g_arch_no, a); out("  [special] this character's special does not lock on: no lock-on handling\r\n"); return 0; } return 1; }   /* a lock-on special: other characters' specials
    (Tex's, ...) got the lock's mouse lock-out, steering, smoothing and sprint ban */
int lock_mode_ext(void) { return lock_mode(); }
int scoped_ext(void) { return scoped(); }
int special_steady_ext(void) { return special_steady(); }   /* for the camera: a short gap between energy steps moved it back and forth (screen shake) */
static u32 g_lock_ms;   /* when the game last had a lock-on target (during a special) */
static int locked_now(void) { return g_lock_ms && GetTickCount() - g_lock_ms < 300; }
static u32 g_lock_t;   /* the lock-on target the game offered during a special */
static int mouse_turning(void) { extern u32 g_mouse_move_t; return GetTickCount() - g_mouse_move_t < 500; }   /* as online (net_turning, 30 steps): while the mouse turns, the special's lock lets go */
u32 aim_is_character(u32 t) { int sp = lock_mode() && !mouse_turning(); if (t) cand_add((u8 *)t); if (t && sp) { g_lock_ms = GetTickCount() | 1; g_lock_t = t; } return !x_held() && !sp; }   /* lock-on: cleared (1) unless X is held or a special is on */
u32 g_rt;   /* the reticle's object as the game had it (before it is hidden) */
static int lock_char_now(void) { extern u8 *g_forced; if (!lock_mode()) return 0; u8 *r = (u8 *)g_rt; if (!r || !readable(r + 0x5D0, 4)) return 0;   /* the targeting object's +0x5D0: the locked character */
    /* (a swiped-to target is used through lock_target; nothing is written into the game's lock any more - that froze it) */
    u8 *q = *(u8 **)(r + 0x5D0); if (!q || q == (u8 *)g_player_char || !readable(q, 0x10)) return 0; u8 *k = *(u8 **)(q + 0xC); int ok = k && readable(k, 8) && *(u32 *)(k + 4) == 3;
    if (ok) { u8 *pc = (u8 *)g_player_char; if (pc && readable(pc + 0xC, 4)) { u32 a = *(u32 *)(pc + 0xC); if (!arch_in(g_arch_lock, a)) { arch_add(g_arch_lock, a); out("  [special] this character's special locks on\r\n"); } } } return ok; }
/* Dec 6 (user: "I want Flint to aim at whatever the lock-on box is locked on to"): the character the game's targeting object (the reticle's object, type 16) has locked,
   +0x5D0 - the one the game draws the box on. In her special every bullet goes at it while it lives (aim_fix -> g_zT_char, bray_wrap) */
static int alive_(u8 *q);
int flint_gamecam(void) { u8 *c = (u8 *)g_player_char; u8 *ty = c && readable(c + 0xC, 4) ? *(u8 **)(c + 0xC) : 0; return ty && readable(ty + 0x324, 4) && *(u32 *)(ty + 0x324) == 2 && fattr_cached("flintgamecam.txt") != 0xFFFFFFFF; }   /* Dec 6 test (opt-in, flintgamecam.txt): Flint offline gets the game's camera and aiming, like online */
u8 *lock_target(void); u8 *box_target(void) { if (!lock_mode()) return 0; u8 *r = (u8 *)g_rt; u8 *q = r && readable(r + 0x5D0, 4) ? *(u8 **)(r + 0x5D0) : 0;
    if ((!q || q == (u8 *)g_player_char || !char_is(q) || !alive_(q)) && fattr_cached("nospecialgamecam.txt") != 0xFFFFFFFF) q = lock_target();   /* (Dec 6, user: the game's own lock range, as online: our 45 m lock only with our camera in the special) */   /* Dec 6: with flintturn.txt the reticle object had no box target (0 [boxshot], shots over heads); the game's lock is the box */
    if (!q || q == (u8 *)g_player_char || !char_is(q) || !alive_(q)) q = 0;
    { static u8 *keep; static u32 kt; u32 nw = GetTickCount(); if (q) { keep = q; kt = nw; } else if (keep && nw - kt < 1500 && char_is(keep) && alive_(keep) && keep != (u8 *)g_player_char) q = keep; }   /* Dec 6: the game drops its lock for a moment (mouse moving, flintturn.txt): keep the last boxed enemy 1.5 s */
    return q; }
int g_box_part; static u8 *g_box_last;   /* which part of the boxed enemy: 0 chest, 1 head, 2 hips. After a bullet hit something in the way the next one tries the next part (user) */
int g_box_fb;   /* Dec 6: set by shot_fix: with no lock on our shoulder camera (the game seldom locks there), the visible enemy nearest the crosshair */
int box_point(float *T) { u8 *t = box_target(); if (!t && g_box_fb && lock_mode() && fattr_cached("noboxnearest.txt") == 0xFFFFFFFF && fattr_cached("nospecialgamecam.txt") != 0xFFFFFFFF) t = shot_target();   /* (only with our camera in the special: the game's lock decides, as online) */ if (!t) return 0; if (t != g_box_last) { g_box_last = t; g_box_part = 0; } float *x = char_xf(t); T[0] = x[9]; T[1] = x[10] + 0.3f; T[2] = x[11];   /* its position now, chest high, led by 50 ms of its speed */
    if (g_box_part == 2) T[1] = x[10] + 0.05f;
    else if (g_box_part == 1) { T[1] = x[10] + 0.7f; u8 *hp = readable(t + 0x3E8, 4) ? *(u8 **)(t + 0x3E8) : 0; if ((u32)hp > 0x80000000u && readable(hp + 0x38, 12)) { float *H = (float *)(hp + 0x38), dy = H[1] - x[10], dx = H[0] - x[9], dz = H[2] - x[11];
        if (dy > 0.3f && dy < 2.5f && dx * dx + dz * dz < 1.0f) T[1] = H[1] - 0.05f; } }   /* the head part where it is, else 0.7 m up (a fixed height went over shorter enemies) */
    if (readable(t + 0x710, 12)) { float *vv = (float *)(t + 0x710); if (vv[0] == vv[0] && vv[0] * vv[0] + vv[2] * vv[2] < 225.0f) { T[0] += vv[0] * 0.05f; T[2] += vv[2] * 0.05f; } } return 1; }
static int lock_char(void) {   /* held through gaps under 0.5 s: the lock flickered (energy steps, the target dropping out for a frame) and each flip
                                  handed the aim between the game's steering and the mouse - the jitter while walking. A special's end still ends it */
    static u32 last; u32 now = GetTickCount(); if (!lock_mode()) { last = 0; return 0; }   /* from the White press: the energy only starts dropping later (the start of a lock fought the mouse) */   /* 2.2 s: past the energy-step gaps, short of the 3 s camera window */
    if (lock_char_now()) last = now | 1; return last && now - last < 500; }
static int interact_target(void) { u32 t = g_rt; if (!t || !readable((void *)t, 0x10)) return 0;   /* something under the reticle that is not a character */
    u32 c = *(u32 *)(t + 0xC); if (c && readable((void *)c, 8) && *(u32 *)(c + 4) == 3) return 0; return 1; }
/* the target the camera and the shots use: the game's lock (+0x5D0) held through its flips between nearby characters (it switched every
   few frames: the camera swung, shots split). Changes only when the game has wanted another for 0.8 s, or by a swipe. Nothing is written to
   the game (writing the held one back froze it once). nostickylock.txt = the game's choice each frame */
int body_center(u8 *q, float *o) {   /* the middle of a character's body: the mean of its body parts' positions (part objects 0x80 apart; the
    one at +0x3F8 is part 56, as for the player's skeleton), only parts within 3 m of the character. Tall, floating or fallen characters were shot over */
    if (!char_is(q) || !readable(q + 0x3F8, 4)) return 0; u32 lh = *(u32 *)(q + 0x3F8); if (lh < 0x80000000u + 56 * 0x80) return 0;
    u8 *base = (u8 *)(lh - 56 * 0x80); float *x = char_xf(q), s3[3] = {0, 0, 0}; int n = 0;
    for (int i = 0; i < 90; i++) { u8 *p = base + i * 0x80; if (!readable(p + 0x38, 12)) break; float *P = (float *)(p + 0x38);
        float dx = P[0] - x[9], dy = P[1] - x[10], dz = P[2] - x[11]; if (dx * dx + dy * dy + dz * dz > 9.0f || P[0] != P[0]) continue; s3[0] += P[0]; s3[1] += P[1]; s3[2] += P[2]; n++; }
    if (n < 5) return 0; for (int k = 0; k < 3; k++) o[k] = s3[k] / n; return 1; }
static int lock_in_range(u8 *q) { u8 *pc = (u8 *)g_player_char; if (!pc || !q) return 0; float *a = char_xf(q), *b = char_xf(pc); float dx = a[9] - b[9], dy = a[10] - b[10], dz = a[11] - b[11];
    return dx * dx + dy * dy + dz * dz < 45.0f * 45.0f; }   /* the hard lock's range */
u32 g_mouse_move_t;   /* when the mouse last moved (mouse_apply): mouse input stops the lock (user) */
static int lock_valid(u8 *q) { extern float g_eye_ours[3], g_cb[3]; if (!char_is(q) || !lock_in_range(q)) return 0; float *x = char_xf(q);
    float v[3] = {x[9] - g_eye_ours[0], x[10] - g_eye_ours[1], x[11] - g_eye_ours[2]}, l = sqrt_(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l < 0.5f) return 1;
    return -(v[0] * g_cb[0] + v[1] * g_cb[1] + v[2] * g_cb[2]) / l > 0.35f; }   /* alive, within 45 m, in front of the camera (~70 degrees) */
/* Dec 2: the real enemy list. The lock only knew characters a game hook offered (none, in the user's session: 94 of 94 special shots had no target) and
   "+0x5D0 of the targeting object", which is really the second pistol's own target (+0x360), cleared between trigger pulls. The game's turret code
   (0x229AE0) shows the proper way: the world's two character lists (world +0x68 / +0x74, nodes: next, ..., object at +0xC), dead = +0x70 bit 0,
   alignment = vfunc 0x9C of the part at +0x1B4, enemy = table 0x3FFD80[theirs * 10 + ours], and who sees whom from the visibility table (world +0x1F8:
   records of 0x1C bytes from +4 to +8, the pair at +8 / +0x10, flag bit 0 at +0x14 = clear line of sight). Only reads; no ray is cast.
   oldenemies.txt = the old candidates. */
static u8 *g_en[48]; static u32 g_en_n, g_en_seen[48], g_en_pairs;   /* g_en_seen: when it was last in clear sight */
static int align_of(u8 *q) { if (!readable(q + 0x1B4, 4)) return -1; u32 *vt = *(u32 **)(q + 0x1B4); if ((u32)vt < 0x10000 || (u32)vt > 0x500000 || !readable(vt, 0xA0)) return -1;
    u32 f = vt[0x9C / 4]; if (f < 0x12000 || f > 0x312000) return -1; return ((int (__thiscall *)(void *))f)(q + 0x1B4); }
static int alive_(u8 *q) { return char_is(q) && readable(q + 0x70, 4) && !(q[0x70] & 1) && *(float *)(q + 0x54) > 0.0f; }
static void en_scan(void) {
    static u32 t; static u8 *lpc; u32 now = GetTickCount(); u8 *pc = (u8 *)g_player_char; if (!pc || !readable(pc + 8, 4)) { g_en_n = 0; return; }
    if (pc == lpc && now - t < 50) return; t = now; if (pc != lpc) { lpc = pc; g_en_n = 0; }
    u8 *w = *(u8 **)(pc + 8); if ((u32)w < 0x10000 || !readable(w + 0x68, 0x10) || !readable(w + 0x1F8, 4)) { g_en_n = 0; return; }
    int pa = align_of(pc); if (pa < 0 || pa > 9) { g_en_n = 0; return; }
    u8 *ne[48]; u32 ns[48], n = 0, all = 0;
    for (int l = 0; l < 2; l++) { u8 *hd = *(u8 **)(w + (l ? 0x74 : 0x68)); if ((u32)hd < 0x10000 || !readable(hd, 0x10)) continue; u8 *nd = *(u8 **)hd;
        for (int g = 0; g < 512 && nd != hd && (u32)nd > 0x10000 && readable(nd, 0x10); g++, nd = *(u8 **)nd) {
            u8 *q = *(u8 **)(nd + 0xC); if (!alive_(q)) continue; all++; int a = align_of(q); if (a < 0 || a > 9 || !((u8 *)0x3FFD80)[a * 10 + pa] || n >= 48) continue;
            u32 sn = 0; int dup = 0; for (u32 i = 0; i < n; i++) if (ne[i] == q) dup = 1; if (dup) continue;
            for (u32 i = 0; i < g_en_n; i++) if (g_en[i] == q) sn = g_en_seen[i]; ne[n] = q; ns[n++] = sn; } }
    g_en_pairs = 0; u8 *v = *(u8 **)(w + 0x1F8);
    if ((u32)v > 0x10000 && readable(v, 0x10)) { u8 *e = *(u8 **)(v + 4), *end = *(u8 **)(v + 8);
        for (int g = 0; g < 4096 && (u32)e > 0x10000 && e < end && readable(e, 0x1C); g++, e += 0x1C) { u8 *a = *(u8 **)(e + 8), *b = *(u8 **)(e + 0x10); u8 *o = a == pc ? b : b == pc ? a : 0; if (!o) continue;
            for (u32 i = 0; i < n; i++) if (ne[i] == o) { g_en_pairs++; if (e[0x14] & 1) ns[i] = now | 1; } } }
    for (u32 i = 0; i < n; i++) { g_en[i] = ne[i]; g_en_seen[i] = ns[i]; } g_en_n = n;
    { static u32 tl, nl; if (lock_mode() && now - tl > 1000 && nl < 600) { tl = now; nl++; u32 vis = 0; for (u32 i = 0; i < n; i++) if (ns[i] && now - ns[i] < 400) vis++;
        out("  [enemies] characters "); dec(all); out(" our side "); dec((u32)pa); out(" enemies "); dec(n); out(" with a sight record "); dec(g_en_pairs); out(" in sight "); dec(vis); out("\r\n"); } } }
static int en_visible(u8 *q, u32 ms) { u32 now = GetTickCount(); if (!g_en_pairs) return 1;   /* no sight records for the player at all: cannot tell */
    for (u32 i = 0; i < g_en_n; i++) if (g_en[i] == q) return g_en_seen[i] && now - g_en_seen[i] < ms; return 0; }
/* the target of a special shot, chosen when it is fired whatever the mouse does: the camera's lock, else the visible enemy nearest the crosshair
   (within ~70 degrees, 60 m). The last one shot at keeps a 10 degree head start, so a wounded enemy is finished before the next. */
static u8 *shot_target(void) {
    extern float g_eye_ours[3], g_cb[3]; u8 *lock_target(void); static u8 *last; static u32 last_t; u32 now = GetTickCount(); if (fattr_cached("oldenemies.txt") != 0xFFFFFFFF) return lock_target();
    en_scan(); u8 *lt = lock_target(); if (lt && alive_(lt) && en_visible(lt, 700)) { last = lt; last_t = now; return lt; }
    u8 *best = 0; float bs = -1e9f;
    for (u32 i = 0; i < g_en_n; i++) { u8 *q = g_en[i]; if (!alive_(q) || !en_visible(q, q == last ? 1000 : 500)) continue; float T[3]; if (!body_center(q, T)) { float *x = char_xf(q); T[0] = x[9]; T[1] = x[10] + 0.25f; T[2] = x[11]; }
        float v[3] = {T[0] - g_eye_ours[0], T[1] - g_eye_ours[1], T[2] - g_eye_ours[2]}, l = sqrt_(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l < 0.3f || l > 60.0f) continue;
        float c = -(v[0] * g_cb[0] + v[1] * g_cb[1] + v[2] * g_cb[2]) / l; if (c < 0.35f) continue;
        extern float atan2_ext(float, float); float an = atan2_ext(sqrt_(c < 1.0f ? 1.0f - c * c : 0.0f), c);   /* the angle off the crosshair */
        float sc = -an - l * 0.002f; if (q == last && now - last_t < 1500) sc += 0.17f; if (sc > bs) { bs = sc; best = q; } }
    if (best) { last = best; last_t = now; } return best; }
static u8 *lock_target_old(void);
static u8 *lock_pick(int *why);
static u8 *lock_target_(void) {   /* Dec 2: the lock dropped for single frames and came back (the camera snapped to Flint and swung out again: the shake).
    A drop counts after 0.3 s, unless the mouse moved or the target died. nolockhold.txt = off */
    static u8 *held; static u32 ht; u32 now = GetTickCount(); int why = 0; u8 *t = lock_pick(&why);
    if (t) { held = t; ht = now; return t; }
    if (!held) return 0;
    if (now - g_mouse_move_t >= 400 && now - ht < 300 && alive_(held) && fattr_cached("nolockhold.txt") == 0xFFFFFFFF) {
        static u32 nl, lt; if (nl < 200 && ht != lt) { lt = ht; nl++; out("  [lockdrop] bridged, reason "); dec((u32)why); out(" (1 special off, 2 mouse, 3 no target)\r\n"); } return held; }
    held = 0; return 0; }
static u8 *lock_pick(int *why) {   /* (user, Nov 21) the lock: the nearest valid character while the mouse is still; any mouse movement stops it.
    Kept until it dies, leaves range or view, or the mouse moves. oldlock.txt = the hard lock with swipes */
    if (fattr_cached("oldlock.txt") != 0xFFFFFFFF) return lock_target_old();
    static u8 *cur; u32 now = GetTickCount();
    if (!lock_mode() || now - g_mouse_move_t < 400) { *why = now - g_mouse_move_t < 400 ? 2 : 1; cur = 0; return 0; }
    *why = 3;
    if (fattr_cached("oldenemies.txt") == 0xFFFFFFFF) {   /* Dec 2: from the game's enemy list, in sight (kept through 1 s behind cover) */
        en_scan(); if (cur && alive_(cur) && lock_valid(cur) && en_visible(cur, 1000)) return cur;
        u8 *b2 = 0; float d2 = 1e9f, *p2 = g_player_char ? char_xf((u8 *)g_player_char) : 0; if (!p2) return 0;
        for (u32 i = 0; i < g_en_n; i++) { u8 *q = g_en[i]; if (!alive_(q) || !lock_valid(q) || !en_visible(q, 400)) continue; float *x = char_xf(q);
            float d = (x[9] - p2[9]) * (x[9] - p2[9]) + (x[10] - p2[10]) * (x[10] - p2[10]) + (x[11] - p2[11]) * (x[11] - p2[11]); if (d < d2) { d2 = d; b2 = q; } }
        cur = b2; return cur; }
    if (cur && lock_valid(cur)) return cur;
    u8 *best = 0; float bd = 1e9f, *pp = g_player_char ? char_xf((u8 *)g_player_char) : 0; if (!pp) return 0;
    u8 *r = (u8 *)g_rt; u8 *qg = (r && readable(r + 0x5D0, 4)) ? *(u8 **)(r + 0x5D0) : 0;
    for (int i = -1; i < 16; i++) { u8 *q = i < 0 ? qg : g_cand[i]; if (!q || (i >= 0 && now - g_cand_t[i] > 2000) || !lock_valid(q)) continue;
        float *x = char_xf(q), d = (x[9] - pp[9]) * (x[9] - pp[9]) + (x[10] - pp[10]) * (x[10] - pp[10]) + (x[11] - pp[11]) * (x[11] - pp[11]); if (d < bd) { bd = d; best = q; } }
    cur = best; return cur; }
static u8 *lock_target_old(void) { extern u8 *g_forced; static u8 *last_t; static u32 last_ok; u32 n0 = GetTickCount();
    if (!lock_char()) { if (lock_mode() && last_t && n0 - last_ok < 1000 && char_is(last_t)) return last_t; return 0; }   /* rides through lock dropouts (the camera sawtoothed) */
    if (g_forced && char_is(g_forced)) {   /* a swiped-to target: kept until the game has wanted another for 3 s (dead / out of reach) */
        static u32 fd_t; u8 *r0 = (u8 *)g_rt; u8 *qg0 = (r0 && readable(r0 + 0x5D0, 4)) ? *(u8 **)(r0 + 0x5D0) : 0;
        (void)qg0; (void)fd_t; if (!lock_in_range(g_forced)) g_forced = 0;   /* hard lock: kept until it dies, leaves range or the next swipe */
        if (g_forced) { last_t = g_forced; last_ok = n0; return g_forced; } }
    u8 *r = (u8 *)g_rt; u8 *qg = (r && readable(r + 0x5D0, 4)) ? *(u8 **)(r + 0x5D0) : 0; if (!char_is(qg)) qg = 0;
    static u8 *held; static u32 diff_t; u32 nw = GetTickCount();
    if (fattr_cached("nostickylock.txt") != 0xFFFFFFFF) return qg;
    if (held && char_is(held) && lock_in_range(held)) { last_t = held; last_ok = nw; (void)diff_t; return held; }   /* hard lock (user): only death, out of range (45 m) or a swipe ends it */
    held = qg; diff_t = 0; if (held) { last_t = held; last_ok = nw; } return held; }
u8 *lock_target(void) { u8 *t = lock_target_(); extern u8 *g_cover_block_tg; extern u32 g_cover_block_until; extern u8 *g_forced;
    if (t && t == g_cover_block_tg && (s32)(g_cover_block_until - GetTickCount()) > 0 && fattr_cached("coverunlock.txt") != 0xFFFFFFFF) { if (g_forced == t) g_forced = 0; return 0; }
    return t; }
u32 aim_reticle_keep(u32 t) { g_rt = t; if (t > 0x10000 && readable((void *)(t + 0xC), 4)) { u32 k = *(u32 *)(t + 0xC); if (k > 0x10000 && readable((void *)(k + 4), 4) && *(u32 *)(k + 4) == 16) g_t16 = GetTickCount() | 1; }
    return (x_held() && g_x_src != 1) || (lock_mode() && !mouse_turning()) ? t : 0; }
__attribute__((naked)) static void lock_stub1(void) { __asm__ volatile(
    "cmpl $0, _g_online\n\t je 3f\n\t testl %edi, %edi\n\t jz 2f\n\t pushal\n\t pushl %ebx\n\t call _net_blank\n\t addl $4, %esp\n\t testl %eax, %eax\n\t popal\n\t jz 2f\n\t"
    "pushl %edi\n\t xorl %edi, %edi\n\t call 2f\n\t popl %edi\n\t ret\n"
    "3:\n\t incl _g_lock_calls\n\t cmpl _g_player_char, %ebx\n\t jne 2f\n\t cmpl $0, _g_mouse_on\n\t je 2f\n\t testl %edi, %edi\n\t jz 2f\n\t"
    "pushal\n\t pushl %edi\n\t call _aim_is_character\n\t addl $4, %esp\n\t testl %eax, %eax\n\t popal\n\t jz 2f\n\t"   /* (popal leaves the flags alone) */
    "incl _g_lock_hits\n\t pushl %edi\n\t xorl %edi, %edi\n\t call 2f\n\t popl %edi\n\t ret\n"
    "2:\n\t movl 0x638(%ebx), %eax\n\t pushl $0xC4E76\n\t ret"); }
__attribute__((naked)) static void lock_stub2(void) { __asm__ volatile(
    "cmpl $0, _g_online\n\t je 3f\n\t testl %edi, %edi\n\t jz 2f\n\t pushal\n\t pushl %ebx\n\t call _net_blank\n\t addl $4, %esp\n\t testl %eax, %eax\n\t popal\n\t jz 2f\n\t"
    "pushl %edi\n\t xorl %edi, %edi\n\t call 2f\n\t popl %edi\n\t ret\n"
    "3:\n\t incl _g_lock_calls\n\t cmpl _g_player_char, %ebx\n\t jne 2f\n\t cmpl $0, _g_mouse_on\n\t je 2f\n\t testl %edi, %edi\n\t jz 2f\n\t"
    "pushal\n\t pushl %edi\n\t call _aim_is_character\n\t addl $4, %esp\n\t testl %eax, %eax\n\t popal\n\t jz 2f\n\t"
    "incl _g_lock_hits\n\t pushl %edi\n\t xorl %edi, %edi\n\t call 2f\n\t popl %edi\n\t ret\n"
    "2:\n\t movl 0x638(%ebx), %eax\n\t pushl $0xC4EC6\n\t ret"); }
/* aim friction and magnetism (CharacterType_HandlePlayerInput): at 0x13389D, while character +0x7DC > 0 the stick is
   scaled by 0.75 (0x3C0550); from 0x1338CC the target under the reticle (+0x5E4) pulls the aim toward it. While the
   mouse aims: skip both (no friction, no reticle target) and continue at 0x1338D2. */
__attribute__((naked)) static void friction_stub(void) { __asm__ volatile(   /* (Milestone 105: the reticle's object is kept unless it is a character) */
    "cmpl $0, _g_online\n\t je 3f\n\t pushl %eax\n\t pushl %ecx\n\t pushl %edx\n\t pushl %ebp\n\t call _net_fric\n\t addl $4, %esp\n\t movl %eax, %ebx\n\t popl %edx\n\t popl %ecx\n\t popl %eax\n\t cmpl $1, %ebx\n\t je 1f\n\t pushl $0x1338D2\n\t ret\n"
    "3:\n\t cmpl $0, _g_mouse_on\n\t je 1f\n\t cmpl _g_player_char, %ebp\n\t jne 1f\n\t pushl %eax\n\t pushl %ecx\n\t pushl %edx\n\t pushl 0x5e4(%ebp)\n\t call _aim_reticle_keep\n\t addl $4, %esp\n\t movl %eax, %ebx\n\t popl %edx\n\t popl %ecx\n\t popl %eax\n\t pushl $0x1338D2\n\t ret\n"
    "1:\n\t flds 0x7dc(%ebp)\n\t pushl $0x1338A3\n\t ret"); }
static int hook6(u32 at, void *fn, const u8 *expect) { u8 *p = (u8 *)at; for (int k = 0; k < 6; k++) if (p[k] != expect[k]) return 0; p[0] = 0xE9; *(u32 *)(p + 1) = (u32)fn - (at + 5); p[5] = 0x90; return 1; }
/* follow camera (Milestone 87, over-the-shoulder aim): vtable 0x3A2640 +0x6C is FollowCamera_Update (0x702A0, thiscall,
   1 stack argument, returns al). The wrapper calls it, then (camdump.txt) logs the camera and player for field discovery. */
u32 g_cam_orig = 0x702A0;
extern u32 g_aiming; float *render_consts(void); float g_eye_ours[3];
/* eye position (Milestone 87): the game's shaders get the camera position (constant c31, used for fog and lighting) from
   its follow camera, which lags far behind on fast turns: nearby ground counted as far away and was drawn in full fog
   colour ("textures disappearing"). render.c swaps any constant equal to the follow camera's eye for ours. */
float g_eye_follow[3], g_eye_follow_prev[3]; u32 g_eye_swap;
static int GetFileAttributesA_cached_camoffset(void) { static int v = 2; if (v == 2) v = fattr_cached("gamecamera.txt") == 0xFFFFFFFF; return v; }   /* our camera by default; gamecamera.txt = the game's own */
/* Division-style camera (Milestone 87): right after FollowCamera_Update, the camera node (camera +0x48, vfunc +0x14:
   3x4 view, rows = camera right, up, back; translation = view space) is rebuilt from the player:
   - rotation = the character's aim matrix (+0x5BC) transposed: one shared yaw (and pitch) for camera and character,
     no follow lag, at any frame rate;
   - position = pivot + back x distance, pivot = character position (vfunc +0x40, +0x24) + height + right x shoulder.
   Only the position is eased between states (normal / aim). Every user of the camera (view, effects, muzzle flash,
   bullets) reads this node, so they all agree. Active while the mouse is captured (camtest.txt forces it). */
static int readable(const void *p, u32 n); static void fo(float v);
static float g_cam_state[3] = {3.6f, 1.0f, 0.5f};   /* distance, height, shoulder (eased) */
float g_cr[3], g_cu[3], g_cb[3]; u32 g_ourcam = 1; float g_view_pitch, g_sprint_t, g_pose_t;   /* our camera axes (right, up, back), set in cam_build */
/* Dec 6 (user): in Flint's special the game's own camera (on ours the game seldom locks and shots missed; on its camera every shot hit),
   slid over 0.35 s from our shoulder camera into it and back out. nospecialgamecam.txt = our camera in the special */
static u32 g_sc_end;   /* when the camera went back to ours */
static int spec_gamecam(void) { extern u32 g_t16; static u32 st, on; u32 now = GetTickCount();   /* ends as soon as the game's targeting object (the lock box) goes, not 2.2 s later with lock_mode */
    int m = lock_mode() && fattr_cached("nospecialgamecam.txt") == 0xFFFFFFFF; static u32 lastm; if (m) lastm = now;
    if (!m) { special_on(); if (on == 1 && (s32)(g_special_drain_ms - st) >= 0 && ((s32)(now - lastm) < 300 || (s32)(now - g_special_drain_ms) < 300)) { static u32 nf; if (nf < 40) { nf++; out("  [specialcam] lock_mode flickered off: kept\r\n"); } return 1; } on = 0; return 0; }   /* Dec 6: lock_mode dropped for a frame mid-special: the camera slid out and back in (the jerk) */ if (!on) { on = 1; st = now; }
    { static u32 pw; int w = ((g_last_pad[2] >> 8) & 255) > 30; special_on(); if (on == 2 && ((w && !pw) || (g_special_drain_ms && (s32)(g_special_drain_ms - g_sc_end) > 0))) { on = 1; st = now; } pw = w; }   /* a new special (White, or draining again) within 2.2 s of the last: lock_mode never went off, so the switch re-arms here */
    if (on == 2) return 0;   /* once back on ours it stays there until the special ends (it flipped back and forth: the camera jerked) */
    { static u32 lt16, gmax, nlg; if (g_t16 != lt16) { if (lt16 && g_t16 - lt16 > gmax) gmax = g_t16 - lt16; lt16 = g_t16; } if (now - st > 1500 && nlg < 30 && gmax > 100) { nlg++; out("  [specialcam] largest lock box gap ms "); dec(gmax); out("\r\n"); gmax = 0; } }
    special_on(); { static u32 ld, gm, nl2; u32 d = g_special_drain_ms; if (d != ld) { if (ld && (s32)(ld - st) >= 0 && d - ld > gm) gm = d - ld; ld = d; }
      if (!d || (s32)(d - st) < 0) return 0;   /* Dec 6: not before her energy starts draining (White with too little energy changed the camera for a second) */
      if ((s32)(now - d) < 200) return 1;   /* Dec 6: 0.2 s after the drain stops (steps every 16-32 ms, never a pause over 150 ms in a special); the lock box lingered ~3 s after it, so it no longer counts */   /* (signed: d = now | 1 can be 1 ms ahead of now; unsigned that read as 49 days ago and ended the switch at once: the cameras fought) */   /* until her energy stops draining for 1 s AND the lock box is gone 0.5 s (the drain pauses mid-special: 0.4 s alone made the cameras fight) (it creeps up between drain steps, so a rise is no sign), not 2.2 s later */
      if (nl2 < 30) { nl2++; out("  [specialcam] drain stopped, largest drain step gap ms "); dec(gm); out("\r\n"); } gm = 0; } static u32 nl; if (nl < 20 && on == 1) { nl++; out("  [specialcam] energy refilling: back to our camera\r\n"); } on = 2; g_sc_end = now; return 0; }
static float g_sl_from[12]; static u32 g_sl_t;   /* the view slid from (axes r, u, b, eye) and when the slide began */
static void cam_slide(float *r, float *u, float *b, float *eye) {   /* blend this frame's view from g_sl_from over 0.35 s */
    u32 dt = GetTickCount() - g_sl_t; if (!g_sl_t || dt >= 350) return; float s = dt / 350.0f; s = s * s * (3 - 2 * s); float q = 1 - s;
    for (int k = 0; k < 3; k++) { r[k] = g_sl_from[k] * q + r[k] * s; u[k] = g_sl_from[3 + k] * q + u[k] * s; b[k] = g_sl_from[6 + k] * q + b[k] * s; eye[k] = g_sl_from[9 + k] * q + eye[k] * s; }
    float l = sqrt_(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]); if (l < 1e-4f) return; for (int k = 0; k < 3; k++) b[k] /= l;
    float d = u[0] * b[0] + u[1] * b[1] + u[2] * b[2]; for (int k = 0; k < 3; k++) u[k] -= d * b[k]; l = sqrt_(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]); if (l < 1e-4f) return; for (int k = 0; k < 3; k++) u[k] /= l;
    float d1 = r[0] * b[0] + r[1] * b[1] + r[2] * b[2], d2 = r[0] * u[0] + r[1] * u[1] + r[2] * u[2]; for (int k = 0; k < 3; k++) r[k] -= d1 * b[k] + d2 * u[k]; l = sqrt_(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]); if (l < 1e-4f) return; for (int k = 0; k < 3; k++) r[k] /= l; }
static void cam_slide_save(const float *r, const float *u, const float *b, const float *eye) { for (int k = 0; k < 3; k++) { g_sl_from[k] = r[k]; g_sl_from[3 + k] = u[k]; g_sl_from[6 + k] = b[k]; g_sl_from[9 + k] = eye[k]; } }
static int g_sl_game;   /* the last frame was the game's camera (her special) */
void cam_build(u8 *cam) {
    u8 *c = (u8 *)g_player_char; if (!c || *(u8 **)(cam + 0x148) != c) return;
    static u32 camtest = 2; if (camtest == 2) camtest = fattr_cached("camtest.txt") != 0xFFFFFFFF;
    if (!g_mouse_on && !camtest) return;
    {   int blk_has_rot(u8 *); u8 *cam_block(u8 *); extern u32 g_ourcam; g_ourcam = blk_has_rot(cam_block(cam));
        if (!g_ourcam) return; }   /* Milestone 91: a squad member taken over after a death keeps the game's camera (its layout differs) */
    if (scoped() && !special_steady() && fattr_cached("gamescope.txt") != 0xFFFFFFFF) {   /* (opt-in, gamescope.txt) zoomed in: the game's own scope camera (our shoulder camera sat
           4.4 m behind the gun; the game's scoped shot flies parallel to the view from the muzzle and landed low-left, magnified by the zoom) */
        {   static u32 lastsc; u32 n0 = GetTickCount(); if (n0 - lastsc > 200) for (int k = 0; k < 3; k++) { g_hip_E[k] = g_eye_ours[k]; g_hip_F[k] = -g_cb[k]; } lastsc = n0; }   /* the shoulder view, on the first scoped frame */
        float *nd = ((float *(__thiscall *)(void *))(*(u32 **)(cam + 0x48))[0x14 / 4])(cam + 0x48);
        for (int k = 0; k < 3; k++) { g_cr[k] = nd[k]; g_cu[k] = nd[3 + k]; g_cb[k] = nd[6 + k]; g_eye_ours[k] = -(nd[k] * nd[9] + nd[3 + k] * nd[10] + nd[6 + k] * nd[11]); }
        static u32 ns; if (ns++ < 3) out("  [cam] scoped: the game's scope camera\r\n");
        {   u32 nw = GetTickCount(); float P[3], R[3], F[3]; char_basis(c, P, R, F);
            if (g_zoom_t && nw - g_zoom_t > 900 && !g_sc_phase) {   /* settled: learn the eye's place */
                float d[3] = {g_eye_ours[0] - P[0], g_eye_ours[1] - P[1], g_eye_ours[2] - P[2]};
                g_sc_off[0] = d[0] * R[0] + d[2] * R[2]; g_sc_off[1] = d[1]; g_sc_off[2] = d[0] * F[0] + d[2] * F[2];
                if (!g_sc_have) { out("  [scope] learnt the scope eye (right, up, forward mm) "); fo(g_sc_off[0]); fo(g_sc_off[1]); fo(g_sc_off[2]); out("\r\n"); } g_sc_have = 1; }
            if (!g_sc_phase && !g_zoom_t && g_sc_have && fattr_cached("noscopesnap.txt") == 0xFFFFFFFF) {   /* the zoom's first frame (the glide starts
                   on the next): the shoulder view stays, not the game's raw scope camera for one frame (it flashed ~8 degrees low) */
                float *Eh = g_hip_E, *Fh = g_hip_F, fx = Fh[0], fz = Fh[2], hl = sqrt_(fx * fx + fz * fz); if (hl > 1e-4f) { fx /= hl; fz /= hl;
                    float U[3] = {-fx * Fh[1], hl, -fz * Fh[1]}, Rv[3] = {Fh[1] * U[2] - Fh[2] * U[1], Fh[2] * U[0] - Fh[0] * U[2], Fh[0] * U[1] - Fh[1] * U[0]};
                    if (Rv[0] * nd[0] + Rv[1] * nd[1] + Rv[2] * nd[2] < 0) { Rv[0] = -Rv[0]; Rv[1] = -Rv[1]; Rv[2] = -Rv[2]; }
                    for (int k = 0; k < 3; k++) { nd[k] = Rv[k]; nd[3 + k] = U[k]; nd[6 + k] = -Fh[k]; g_cr[k] = Rv[k]; g_cu[k] = U[k]; g_cb[k] = -Fh[k]; g_eye_ours[k] = Eh[k]; }
                    nd[9] = -(Rv[0] * Eh[0] + Rv[1] * Eh[1] + Rv[2] * Eh[2]); nd[10] = -(U[0] * Eh[0] + U[1] * Eh[1] + U[2] * Eh[2]); nd[11] = (Fh[0] * Eh[0] + Fh[1] * Eh[1] + Fh[2] * Eh[2]); } }
            if (g_sc_phase) {   /* one continuous move: glide to the final view, hold it, blend into the game's camera */
                extern float atan2_ext(float, float); g_game_F[0] = -nd[6]; g_game_F[1] = -nd[7]; g_game_F[2] = -nd[8]; float gF[3] = {-nd[6], -nd[7], -nd[8]}, gE[3] = {g_eye_ours[0], g_eye_ours[1], g_eye_ours[2]}, Ff[3], E[3], Fd[3]; int write = 1;
                {   float fx = g_sc_D[0], fz = g_sc_D[2], hl = sqrt_(fx * fx + fz * fz); if (hl < 1e-4f) hl = 1e-4f; fx /= hl; fz /= hl;
                    float pv = atan2_ext(g_sc_D[1], hl) + g_sc_dp, cp, sp; __asm__("fcos" : "=t"(cp) : "0"(pv)); __asm__("fsin" : "=t"(sp) : "0"(pv)); Ff[0] = fx * cp; Ff[1] = sp; Ff[2] = fz * cp; }
                u32 t = nw - g_sc_t0;
                if (g_sc_phase == 1) {
                    if (t < 150) { float a = t / 150.0f; a = a * a * (3.0f - 2.0f * a); for (int k = 0; k < 3; k++) { E[k] = g_hip_E[k] + (g_sc_E[k] - g_hip_E[k]) * a; Fd[k] = g_hip_F[k] + (Ff[k] - g_hip_F[k]) * a; } }
                    else { for (int k = 0; k < 3; k++) { E[k] = g_sc_E[k]; Fd[k] = Ff[k]; }
                        float dv = gF[0] * Ff[0] + gF[1] * Ff[1] + gF[2] * Ff[2], de = sqrt_((gE[0] - g_sc_E[0]) * (gE[0] - g_sc_E[0]) + (gE[1] - g_sc_E[1]) * (gE[1] - g_sc_E[1]) + (gE[2] - g_sc_E[2]) * (gE[2] - g_sc_E[2]));
                        if ((t > 350 && dv > 0.99998f && de < 0.1f) || t > 1500) { g_sc_phase = 2; g_sc_t1 = nw;
                            static u32 nl; if (nl++ < 20) { out("  [scope] hold ms "); dec(t); out(t > 1500 ? " (timed out)" : " (matched)"); out(" angle mrad "); fo(sqrt_(2.0f * (1.0f - (dv < 1.0f ? dv : 1.0f)))); out("eye mm "); fo(de); out("\r\n"); } } } }
                if (g_sc_phase == 2) { float b = (nw - g_sc_t1) / 150.0f; if (b >= 1.0f) { g_sc_phase = 0; write = 0; }
                    else { b = b * b * (3.0f - 2.0f * b); for (int k = 0; k < 3; k++) { E[k] = g_sc_E[k] + (gE[k] - g_sc_E[k]) * b; Fd[k] = Ff[k] + (gF[k] - Ff[k]) * b; } } }
                if (write) { float fl = sqrt_(Fd[0] * Fd[0] + Fd[1] * Fd[1] + Fd[2] * Fd[2]); for (int k = 0; k < 3; k++) Fd[k] /= fl;
                    float fx = Fd[0], fz = Fd[2], hl = sqrt_(fx * fx + fz * fz); if (hl > 1e-4f) { fx /= hl; fz /= hl;
                        float Fv[3] = {Fd[0], Fd[1], Fd[2]}, U[3] = {-fx * Fd[1], hl, -fz * Fd[1]}, Rv[3] = {Fv[1] * U[2] - Fv[2] * U[1], Fv[2] * U[0] - Fv[0] * U[2], Fv[0] * U[1] - Fv[1] * U[0]};
                        if (Rv[0] * nd[0] + Rv[1] * nd[1] + Rv[2] * nd[2] < 0) { Rv[0] = -Rv[0]; Rv[1] = -Rv[1]; Rv[2] = -Rv[2]; }
                        for (int k = 0; k < 3; k++) { nd[k] = Rv[k]; nd[3 + k] = U[k]; nd[6 + k] = -Fv[k]; g_cr[k] = Rv[k]; g_cu[k] = U[k]; g_cb[k] = -Fv[k]; g_eye_ours[k] = E[k]; }
                        nd[9] = -(Rv[0] * E[0] + Rv[1] * E[1] + Rv[2] * E[2]); nd[10] = -(U[0] * E[0] + U[1] * E[1] + U[2] * E[2]); nd[11] = (Fv[0] * E[0] + Fv[1] * E[1] + Fv[2] * E[2]); } } } }
        {   /* probe: does the scope camera follow the aim pitch? 2 s after each zoom-in, every 100 ms: its forward pitch, the aim pitch, ours */
            static u32 t0, tl, lastf, nz; u32 nw = GetTickCount(); extern float g_view_pitch; if (nw - lastf > 300) { t0 = nw; tl = 0; nz++; } lastf = nw;
            if (nz <= 12 && nw - t0 < 2000 && nw - tl >= 100) { tl = nw; float fy = -nd[7]; extern float atan2_ext(float, float); float sp = atan2_ext(fy, sqrt_(1.0f - fy * fy));
                out("  [scopecam] ms "); dec(nw - t0); out(" cam pitch mrad "); fo(sp); out("aim +5F4 "); fo(*(float *)(c + 0x5F4)); out("ours "); fo(g_view_pitch);
                out("eye "); fo(g_eye_ours[0]); fo(g_eye_ours[1]); fo(g_eye_ours[2]); out("\r\n"); } }
        return; }
    float *pos = ((float *(__thiscall *)(void *))(*(u32 **)c)[0x40 / 4])(c) + 9;   /* +0x24 */
    float *A = (float *)(c + 0x5BC);   /* columns: right, up, back */
    float r[3] = {A[0], A[3], A[6]}, u[3] = {A[1], A[4], A[7]}, b[3] = {A[2], A[5], A[8]};
    {   /* Milestone 93: rebuild the axes from the character's yaw and our view pitch (the character's own pitch may be raised for the sprint pose) */
        extern float g_view_pitch; float fx = -b[0], fz = -b[2], fl = fx * fx + fz * fz;
        if (fl > 1e-6f) { float sq; __asm__("fsqrt" : "=t"(sq) : "0"(fl)); fx /= sq; fz /= sq; float pv = g_view_pitch, cp, sp;
            {   /* the lock camera (Flint's special, not zoomed): turns smoothly toward the locked character (the game's lock does not turn
                   Flint; turning her directly was choppy), eased in from the previous view. nolockcam.txt = off */
                extern float atan2_ext(float, float); extern float g_lockcam_yaw, g_lockcam_pitch; extern int g_lockcam_on; static float lsy, lsp; static int lon; static s64 llt, lqf;
                s64 lnw; if (!lqf) QueryPerformanceFrequency(&lqf); QueryPerformanceCounter(&lnw); float ldt = llt ? (float)(lnw - llt) / (float)lqf : 0.0f; llt = lnw; if (ldt > 0.1f) ldt = 0.1f;
                u8 *lock_target(void); u8 *tq = g_online ? 0 : lock_target();   /* online the game turns the character */
                if (tq && char_is(tq) && !scoped() && fattr_cached("nolockcam.txt") == 0xFFFFFFFF && fattr_cached("nospecialgamecam.txt") != 0xFFFFFFFF) { float *x = char_xf(tq);   /* Dec 6: off while her special uses the game camera: after it slid back (lock_mode still on 2.2 s) it swung from a stale direction */
                    /* both positions smoothed (~0.12 s): the walk animations' bob made the camera shake when either moved */
                    static float tf[3], pf[3]; static u8 *tfq; float kf = ldt * 8.0f; if (kf > 1.0f) kf = 1.0f; if (tfq != tq || !lon) { tfq = tq; for (int q = 0; q < 3; q++) { tf[q] = x[9 + q]; pf[q] = pos[q]; } }
                    for (int q = 0; q < 3; q++) { tf[q] += (x[9 + q] - tf[q]) * kf; pf[q] += (pos[q] - pf[q]) * kf; }
                    float v[3] = {tf[0] - pf[0], tf[1] + 0.35f - (pf[1] + 1.0f), tf[2] - pf[2]}, h = sqrt_(v[0] * v[0] + v[2] * v[2]);
                    if (h > 1.0f) { float yt = atan2_ext(v[0], v[2]), pt = atan2_ext(v[1], h);
                        if (!lon) { lon = 1; float hb = sqrt_(g_cb[0] * g_cb[0] + g_cb[2] * g_cb[2]); lsy = atan2_ext(-g_cb[0], -g_cb[2]); lsp = atan2_ext(-g_cb[1], hb); }
                        float d = yt - lsy; while (d > 3.14159f) d -= 6.28318f; while (d < -3.14159f) d += 6.28318f;
                        /* Dec 2: a critically damped spring: starts and stops smoothly (the plain ease jumped up to 0.14 rad in its first frame) */
                        static float vy, vp_; const float w0 = 15.0f; float h_ = ldt > 0.04f ? 0.04f : ldt; if (!g_lockcam_on) { vy = 0; vp_ = 0; }
                        vy += (w0 * w0 * d - 2.0f * w0 * vy) * h_; lsy += vy * h_; vp_ += (w0 * w0 * (pt - lsp) - 2.0f * w0 * vp_) * h_; lsp += vp_ * h_;
                        while (lsy > 3.14159f) lsy -= 6.28318f; while (lsy < -3.14159f) lsy += 6.28318f;
                        float s1, c1; __asm__("fsin" : "=t"(s1) : "0"(lsy)); __asm__("fcos" : "=t"(c1) : "0"(lsy)); fx = s1; fz = c1; pv = lsp;
                        g_lockcam_yaw = lsy; g_lockcam_pitch = lsp; g_lockcam_on = 1; g_hand_on = 0; } }
                else { extern int g_hand_on; extern u32 g_hand_t; lon = 0;
                    if (g_lockcam_on && !scoped() && fattr_cached("nohandover.txt") == 0xFFFFFFFF) { g_hand_on = 1; g_hand_t = GetTickCount(); g_view_pitch = g_lockcam_pitch; pv = g_view_pitch; }
                    g_lockcam_on = 0; if (scoped()) g_hand_on = 0;
                    if (g_hand_on) {   /* the lock just ended: no snap back to Flint's direction; she turns to the camera's (mouse_apply) */
                        float fy = atan2_ext(fx, fz), d = g_lockcam_yaw - fy; while (d > 3.14159f) d -= 6.28318f; while (d < -3.14159f) d += 6.28318f;
                        if (GetTickCount() - g_hand_t > 1200) { float e1 = ldt * 6.0f; if (e1 > 1.0f) e1 = 1.0f; d -= d * e1; g_lockcam_yaw = fy + d; }   /* she cannot turn: ease back */
                        if (d < 0.004f && d > -0.004f) g_hand_on = 0;
                        else { float s1, c1, y1 = fy + d; __asm__("fsin" : "=t"(s1) : "0"(y1)); __asm__("fcos" : "=t"(c1) : "0"(y1)); fx = s1; fz = c1; } } } }
            if (g_yaw_own || g_yaw_off != 0.0f) { extern float atan2_ext(float, float); float yw0 = (g_yaw_own ? g_cam_yaw : atan2_ext(fx, fz)) + g_yaw_off, s1, c1; __asm__("fsin" : "=t"(s1) : "0"(yw0)); __asm__("fcos" : "=t"(c1) : "0"(yw0)); fx = s1; fz = c1; }   /* zoom: the camera's yaw offset from Flint's */
            {   /* a special's lock-on: the game steers the aim toward the target and, while walking, wobbles about it; the camera follows a
                   smoothed direction (time constant ~0.12 s) instead of every wobble. The aim itself (shots) is unchanged. nolocksmooth.txt = off */
                extern float atan2_ext(float, float); static float sy, sp_; static int on; static s64 lt2, qf2; s64 nw2; if (!qf2) QueryPerformanceFrequency(&qf2); QueryPerformanceCounter(&nw2);
                float dt2 = lt2 ? (float)(nw2 - lt2) / (float)qf2 : 0.0f; lt2 = nw2; if (dt2 > 0.1f) dt2 = 0.1f;
                float yw = atan2_ext(fx, fz);
                { static int wl; static u32 lt0; int lk = lock_char() && fattr_cached("locksmooth.txt") != 0xFFFFFFFF;   /* opt-in; only with a locked character (Tex's Berserker also makes the targeting object, has no target: the smoothing flicked on and off - shake) */ u32 nl0 = GetTickCount(); if (lk && !wl) lt0 = nl0; wl = lk; on = on && lk; if (!lk) lt0 = 0;   /* the whole special: the lock flickered every few frames and each flip snapped the camera (shake) */
                if (lk && fattr_cached("nolocksmooth.txt") == 0xFFFFFFFF) {   /* locked: always smoothed (the game's lock aim shakes about the target) */   /* the lock catching (0.4 s, eased in from the previous view) and zoomed: smoothed */   /* zoomed: the game's tracking wobble is magnified - smoothed */   /* opt-in: the walking jitter was the sprint; smoothing only lagged behind a moving target */
                    if (!on) { on = 1; extern float g_cb[3]; float hb = g_cb[0] * g_cb[0] + g_cb[2] * g_cb[2]; float sq2; __asm__("fsqrt" : "=t"(sq2) : "0"(hb)); sy = atan2_ext(-g_cb[0], -g_cb[2]); sp_ = atan2_ext(-g_cb[1], sq2); }   /* from the view shown last frame: no snap */
                    float k = dt2 * (nl0 - lt0 < 250 || scoped() ? 12.0f : 22.0f);   /* faster (user) */ if (k > 1) k = 1; float d = yw - sy; while (d > 3.14159f) d -= 6.28318f; while (d < -3.14159f) d += 6.28318f;
                    sy += d * k; sp_ += (pv - sp_) * k; pv = sp_; float s1, c1; __asm__("fsin" : "=t"(s1) : "0"(sy)); __asm__("fcos" : "=t"(c1) : "0"(sy)); fx = s1; fz = c1; }
                else on = 0; } }
            __asm__("fcos" : "=t"(cp) : "0"(pv)); __asm__("fsin" : "=t"(sp) : "0"(pv));
            float F[3] = {fx * cp, sp, fz * cp}, U[3] = {-fx * sp, cp, -fz * sp};
            float R[3] = {F[1] * U[2] - F[2] * U[1], F[2] * U[0] - F[0] * U[2], F[0] * U[1] - F[1] * U[0]};   /* right = forward x up */
            if (R[0] * r[0] + R[1] * r[1] + R[2] * r[2] < 0) { R[0] = -R[0]; R[1] = -R[1]; R[2] = -R[2]; }   /* keep the game's handedness */
            for (int k = 0; k < 3; k++) { r[k] = R[k]; u[k] = U[k]; b[k] = -F[k]; } } }
    {   static u32 yt = 2; if (yt == 2) yt = fattr_cached("camyaw.txt") != 0xFFFFFFFF;   /* test: turn the drawn camera 30 degrees about the world up axis */
        if (yt) { float cs = 0.8660254f, sn = 0.5f; float R[3], B[3], U[3];
            R[0] = r[0] * cs + r[2] * sn; R[1] = r[1]; R[2] = -r[0] * sn + r[2] * cs; B[0] = b[0] * cs + b[2] * sn; B[1] = b[1]; B[2] = -b[0] * sn + b[2] * cs; U[0] = u[0] * cs + u[2] * sn; U[1] = u[1]; U[2] = -u[0] * sn + u[2] * cs;
            for (int k = 0; k < 3; k++) { r[k] = R[k]; b[k] = B[k]; u[k] = U[k]; } } }
    {   /* test (camorbit.txt, degrees, read every second): turn our camera around the character to look at the pose */
        static float orb; static u32 to; u32 nt = GetTickCount(); if (nt - to > 1000) { to = nt; orb = 0; HANDLE f = CreateFileA("camorbit.txt", 0x80000000, 1, 0, 3, 0x80, 0);
            if (f != (HANDLE)-1) { char s[16] = {0}; DWORD n = 0; ReadFile(f, s, 15, &n, 0); CloseHandle(f); float x = 0; int ng = 0; for (DWORD i = 0; i < n; i++) { if (s[i] == 0x2D) ng = 1; else if (s[i] >= 0x30 && s[i] <= 0x39) x = x * 10 + (s[i] - 0x30); } orb = (ng ? -x : x) * 0.0174533f; } }
        if (orb != 0) { float cs, sn; __asm__("fcos" : "=t"(cs) : "0"(orb)); __asm__("fsin" : "=t"(sn) : "0"(orb)); float R2[3], B2[3], U2[3];
            R2[0] = r[0] * cs + r[2] * sn; R2[1] = r[1]; R2[2] = -r[0] * sn + r[2] * cs; B2[0] = b[0] * cs + b[2] * sn; B2[1] = b[1]; B2[2] = -b[0] * sn + b[2] * cs; U2[0] = u[0] * cs + u[2] * sn; U2[1] = u[1]; U2[2] = -u[0] * sn + u[2] * cs;
            for (int k = 0; k < 3; k++) { r[k] = R2[k]; b[k] = B2[k]; u[k] = U2[k]; } } }
    static s64 lt, qf; s64 now; if (!qf) QueryPerformanceFrequency(&qf); QueryPerformanceCounter(&now);
    float dt = lt ? (float)(now - lt) / (float)qf : 0.0f; lt = now; if (dt > 0.1f) dt = 0.1f;
    extern u32 g_sprinting; float goal[3];
    if (g_aiming && fattr_cached("forceaim.txt") != 0xFFFFFFFF) { goal[0] = 3.2f; goal[1] = 1.0f; goal[2] = 0.5f; }   /* test: wider view of the aim pose */
    else if (g_aiming) { goal[0] = 1.6f; goal[1] = 1.15f; goal[2] = 0.65f; } else if (g_sprinting) { goal[0] = 4.2f; goal[1] = 1.15f; goal[2] = 0.45f; } else { goal[0] = 3.6f; goal[1] = 1.0f; goal[2] = 0.5f; }
    if (special_steady() && fattr_cached("specialcenter.txt") != 0xFFFFFFFF) goal[2] = 0.0f;
    if (scoped()) { goal[0] = -g_sc_off[2]; goal[1] = g_sc_off[1]; goal[2] = g_sc_off[0]; }   /* zoomed in: the eye eases to the scope's (behind, up, right of Flint's position) */   /* opt-in: centring during the special made the screen shake */   /* a special (Flint's auto-lock): the camera centred behind the
       character like the game's own, so the game's target box (placed from its camera) lines up; nospecialcenter.txt = stay on the shoulder */
    float ease = dt * 8.0f; if (ease > 1.0f) ease = 1.0f;   /* position only */
    { extern float g_aim_t; float at = dt * 10.0f; if (at > 1.0f) at = 1.0f; g_aim_t += ((g_aiming ? 1.0f : 0.0f) - g_aim_t) * at;
      u32 *pd = gpu_pad(); if (pd) { pd[54] = (u32)((0.8f + 0.45f * (1.0f - g_aim_t)) * 1000.0f); pd[55] = GetTickCount() | 1; }   /* (Dec 6: pad[58], our ring in her special, removed at the user's request) */ }   /* pad[55]: gameplay heartbeat (the viewer moves the HUD into the corners only in gameplay, not in menus) */   /* hip 1.25, aiming 0.8 */   /* reticle scale for the viewer (Milestone 90) */
    for (int k = 0; k < 3; k++) g_cam_state[k] += (goal[k] - g_cam_state[k]) * ease;
    static float py_s; static u8 *py_c; { float k6 = dt * 12.0f; if (k6 > 1.0f) k6 = 1.0f; float d6 = pos[1] - py_s;   /* the pivot height smoothed (~0.1 s): in specials
        the character's base position bobbed and the camera bounced with it (18 reversals, up to 6 cm a frame). Big moves (jumps, falls) are followed at once */
        if (py_c != c || d6 > 0.6f || d6 < -0.6f || fattr_cached("nocamheightsmooth.txt") != 0xFFFFFFFF) py_s = pos[1]; else { py_s += d6 * k6; if (pos[1] - py_s > 0.08f) py_s = pos[1] - 0.08f; else if (pos[1] - py_s < -0.08f) py_s = pos[1] + 0.08f; } py_c = c; }   /* Dec 14 (user: "weird lag when jumping off high ramps"): a fall trailed up to 0.6 m and then snapped, again and again; now at most 8 cm behind */
    float pv3[3] = {pos[0], py_s, pos[2]};
    float eye[3]; for (int k = 0; k < 3; k++) eye[k] = pv3[k] + (k == 1 ? g_cam_state[1] : 0.0f) + r[k] * g_cam_state[2] + b[k] * g_cam_state[0];
    float eye_want[3] = {eye[0], eye[1], eye[2]}, st_pivot[3] = {pos[0], py_s + g_cam_state[1], pos[2]};
    {   /* Milestone 102: camera collision through the viewer (the game's world raycast 0xDDD10 never saw the walls, Milestone 94):
           the viewer draws the solid surfaces into a small depth view from the pivot toward the camera and sends back the
           nearest distance (RING pad[80]); the camera stops in front of it at once and eases back out. nocamcollide.txt = off */
        void cam_collide(const float *st, float *eye, float dt); if (!scoped()) cam_collide(st_pivot, eye, dt); }
    for (int k = 0; k < 3; k++) { g_eye_ours[k] = eye[k]; g_cr[k] = r[k]; g_cu[k] = u[k]; g_cb[k] = b[k]; }
    {   /* the lock's cover test: 9 depth samples over the locked character (head / chest / hips x left / middle / right, bfgl.c reads them);
           a sample with something more than 0.6 m nearer than the character is covered. More than 45% covered for 0.25 s = the lock lets it go */
        u32 *pd = gpu_pad(); u8 *lock_target_(void); u8 *tg = lock_target_();
        if (pd && tg && g_proj_t) { float *x = char_xf(tg), *P = g_projB[g_proj_i & 1], V[16], VP[16], IV[16];
            const float *ax[3] = {r, u, b}; for (int q = 0; q < 3; q++) { for (int k = 0; k < 3; k++) V[q * 4 + k] = ax[q][k]; V[q * 4 + 3] = -(ax[q][0] * eye[0] + ax[q][1] * eye[1] + ax[q][2] * eye[2]); } V[12] = V[13] = V[14] = 0; V[15] = 1;
            for (int q = 0; q < 4; q++) for (int k = 0; k < 4; k++) { float a2 = 0; for (int m = 0; m < 4; m++) a2 += P[q * 4 + m] * V[m * 4 + k]; VP[q * 4 + k] = a2; }
            float C[3] = {x[9], x[10] + 0.35f, x[11]}, cl[4], cr[4], cu2[4];
            for (int q = 0; q < 4; q++) { cl[q] = VP[q * 4 + 3]; cr[q] = VP[q * 4 + 3]; cu2[q] = VP[q * 4 + 3]; for (int k = 0; k < 3; k++) { cl[q] += VP[q * 4 + k] * C[k]; cr[q] += VP[q * 4 + k] * (C[k] + r[k] * 0.25f); cu2[q] += VP[q * 4 + k] * (C[k] + (k == 1 ? 0.4f : 0.0f)); } }
            if (cl[3] > 0.5f && cr[3] > 0.5f && cu2[3] > 0.5f) { float scx = 320 + 320 * cl[0] / cl[3], scy = 240 - 240 * cl[1] / cl[3], sxp = 320 + 320 * cr[0] / cr[3] - scx, syp = scy - (240 - 240 * cu2[1] / cu2[3]);
                if (sxp < 0) sxp = -sxp; if (syp < 0) syp = -syp; if (sxp < 1) sxp = 1; if (syp < 1) syp = 1;
                s32 icx = (s32)scx, icy = (s32)scy; if (icx >= 0 && icx < 640 && icy >= 0 && icy < 480) {
                    pd[96] = (u32)icx << 16 | (u32)icy; pd[97] = (u32)sxp << 16 | (u32)syp;
                    static u32 lastc; if (pd[107] != lastc && inv4(VP, IV)) { lastc = pd[107]; int cov = 0;
                        float dt = -((C[0] - eye[0]) * b[0] + (C[1] - eye[1]) * b[1] + (C[2] - eye[2]) * b[2]);
                        for (int i = 0; i < 9; i++) { u32 db = pd[98 + i]; float d = *(float *)&db; if (!(d > 0.0f && d < 0.99999f)) continue;
                            s32 px = icx + (i % 3 - 1) * (s32)sxp, py = icy + (i / 3 - 1) * (s32)syp; float sc[4] = {(px - 320.0f) / 320.0f, (240.0f - py) / 240.0f, d, 1.0f}, X[4];
                            for (int q = 0; q < 4; q++) { X[q] = 0; for (int k = 0; k < 4; k++) X[q] += IV[q * 4 + k] * sc[k]; } if (X[3] == 0) continue;
                            float ds = -((X[0] / X[3] - eye[0]) * b[0] + (X[1] / X[3] - eye[1]) * b[1] + (X[2] / X[3] - eye[2]) * b[2]); if (ds < dt - 0.6f) cov++; }
                        g_cover_frac = cov / 9.0f; static u32 bad_t; u32 nw = GetTickCount();
                        if (g_cover_frac > 0.45f) { if (!bad_t) bad_t = nw | 1; if (nw - bad_t > 250) { g_cover_block_tg = tg; g_cover_block_until = nw + 1000; bad_t = 0;
                            static u32 nl; if (nl++ < 30) { out("  [cover] target "); hex((u32)tg); out(" covered "); dec(cov); out("/9: let go\r\n"); } } } else bad_t = 0; } }
                else pd[96] = 0; } else pd[96] = 0; }
        else if (pd) pd[96] = 0; }
    { void tags_send(const float *, const float *, const float *, const float *, const float *); if (g_proj_t) tags_send(eye, r, u, b, g_projB[g_proj_i & 1]); }   /* Dec 14: name tags over the other players */
    {   /* probe (the target box): during a lock-on special, every 300 ms: each field of the targeting object (g_rt, type 16) holding a
           character, with that character's screen position (x, y of 640x480), and the target shots go to - which field is the box? */
        static u32 tb, nb; u32 nw = GetTickCount(); u8 *rt0 = (u8 *)g_rt;
        if (lock_mode() && rt0 && nb < 120 && nw - tb > 300 && readable(rt0, 0x800)) { tb = nw; nb++; out("  [box]");
            for (u32 o = 0; o < 0x800; o += 4) { u8 *q = *(u8 **)(rt0 + o); if (!char_is(q)) continue; float *x = char_xf(q);
                float v[3] = {x[9] - eye[0], x[10] + 0.35f - eye[1], x[11] - eye[2]}, f = -(v[0] * b[0] + v[1] * b[1] + v[2] * b[2]);
                out(" +"); hex(o); out("="); hex((u32)q); if (f > 0.5f) { s32 sx = (s32)(320 + 320 * (v[0] * r[0] + v[1] * r[1] + v[2] * r[2]) / f / 0.75f), sy = (s32)(240 - 240 * (v[0] * u[0] + v[1] * u[1] + v[2] * u[2]) / f / 0.57f);
                    out(" @"); if (sx < 0) { out("-"); sx = -sx; } dec((u32)sx); out(","); if (sy < 0) { out("-"); sy = -sy; } dec((u32)sy); } }
            out("\r\n"); } }
    {   /* probe (zoom jumps): for 1 s after each zoom in or out, every frame: ms, eye relative to Flint (right, up, back mm), camera yaw and
           pitch, Flint's yaw (mrad), zoom level, the yaw override and the projection's P11 (field of view) */
        extern float atan2_ext(float, float); static int lz = -1; static u32 t0, nl; int zz = scoped(); u32 nw = GetTickCount();
        if (zz != lz) { t0 = nw; lz = zz; } if (nw - t0 < 1000 && nl < 1500) { nl++; float *A = (float *)(c + 0x5BC);
            float d[3] = {eye[0] - pos[0], eye[1] - pos[1], eye[2] - pos[2]};
            out("  [zoomf] "); out(zz ? "in " : "out "); dec(nw - t0); out(" eye r/u/b "); fo(d[0] * r[0] + d[2] * r[2]); fo(d[1]); fo(d[0] * b[0] + d[2] * b[2]);
            out("cam yaw "); fo(atan2_ext(-b[0], -b[2])); out("pitch "); fo(atan2_ext(-b[1], sqrt_(b[0] * b[0] + b[2] * b[2]))); out("flint yaw "); fo(atan2_ext(-A[2], -A[8]));
            out("act "); dec((u32)g_yaw_act); { float *pj = g_projB[g_proj_i & 1]; out(" P11 "); fo(pj[5] < 0 ? -pj[5] : pj[5]); } out("\r\n"); } }
    {   /* probe (special + zoom shake): every frame while a special is on and zoomed (up to 900 lines): ms, lock, camera yaw / pitch,
           Flint's yaw and aim pitch (+0x5F4), our view pitch, eye relative to Flint (right, up, back mm) */
        extern float atan2_ext(float, float); extern float g_view_pitch; static u32 n9, t9; u32 nw = GetTickCount();
        static int wl9; static u32 nlk; int lk9 = special_hold(); if (lk9 && !wl9) { t9 = nw; nlk++; } wl9 = lk9;   /* from each special's start: 1.5 s, 10 times */
        if (lk9 && nlk <= 10 && nw - t9 < 1500 && n9 < 1500) { n9++; float *A = (float *)(c + 0x5BC); float d[3] = {eye[0] - pos[0], eye[1] - pos[1], eye[2] - pos[2]};
            out("  [lockf] "); out(scoped() ? "zoom " : ""); { u8 *r_ = (u8 *)g_rt; out("tgt "); hex(r_ && readable(r_ + 0x5D0, 4) ? *(u32 *)(r_ + 0x5D0) : 0); out(" "); } dec(nw - t9); out(" lock "); dec((u32)lock_char()); out(" cam yaw "); fo(atan2_ext(-b[0], -b[2])); out("pitch "); fo(atan2_ext(-b[1], sqrt_(b[0] * b[0] + b[2] * b[2])));
            out("flint yaw "); fo(atan2_ext(-A[2], -A[8])); out("aim pitch "); fo(*(float *)(c + 0x5F4)); out("view pitch "); fo(g_view_pitch);
            out("eye "); fo(d[0] * r[0] + d[2] * r[2]); fo(d[1]); fo(d[0] * b[0] + d[2] * b[2]); out("\r\n"); } }
    {   /* probe (lock jitter): during a special, per 250 ms: the largest frame-to-frame change and the direction reversals of the camera's
           yaw, pitch, eye (sideways / up) and of the character's position, and the raw aim yaw (+0x5BC) */
        extern float atan2_ext(float, float); static float ly, lp, lay, le[3], lc[3], dly, dlp, dlay, dle, dlc; static float mx[5]; static u32 rv[5], tl, n, have;
        if (special_steady()) { u32 nw = GetTickCount(); float *A = (float *)(c + 0x5BC);
            float yw = atan2_ext(-b[0], -b[2]), pt = atan2_ext(-b[1], sqrt_(b[0] * b[0] + b[2] * b[2])), ay = atan2_ext(-A[2], -A[8]);
            if (have) { float d[5]; d[0] = yw - ly; d[1] = pt - lp; d[2] = ay - lay; for (int k = 0; k < 3; k++) if (d[k] > 3.14159f) d[k] -= 6.28318f; else if (d[k] < -3.14159f) d[k] += 6.28318f;
                d[3] = (eye[0] - le[0]) * r[0] + (eye[2] - le[2]) * r[2]; d[4] = (pos[0] - lc[0]) * r[0] + (pos[2] - lc[2]) * r[2];
                float prev[5] = {dly, dlp, dlay, dle, dlc};
                for (int k = 0; k < 5; k++) { float a = d[k] < 0 ? -d[k] : d[k]; if (a > mx[k]) mx[k] = a; if (d[k] * prev[k] < 0 && a > 0.0005f) rv[k]++; }
                dly = d[0]; dlp = d[1]; dlay = d[2]; dle = d[3]; dlc = d[4]; }
            ly = yw; lp = pt; lay = ay; for (int k = 0; k < 3; k++) { le[k] = eye[k]; lc[k] = pos[k]; } have = 1;
            if (nw - tl > 250 && n < 300) { tl = nw; n++; out("  [lockjit] lock "); dec((u32)lock_char()); out(" max/frame: cam yaw mrad "); fo(mx[0]); out("pitch "); fo(mx[1]); out("aim yaw "); fo(mx[2]);
                out("eye side mm "); fo(mx[3]); out("char side mm "); fo(mx[4]); out(" reversals "); for (int k = 0; k < 5; k++) { dec(rv[k]); out(" "); } out("\r\n"); for (int k = 0; k < 5; k++) { mx[k] = 0; rv[k] = 0; } } }
        else have = 0; }
    { void cam_probe_send(const float *st, const float *eye_want); cam_probe_send(st_pivot, eye_want); }   /* the probe for the next frames, with this frame's final camera */
    {   /* Milestone 93 test (partmove.txt): lift both hand parts (+0x3F8, +0x3FC) by 0.6 m - does the drawn mesh follow? */
        static u32 on = 2; if (on == 2) on = fattr_cached("partmove.txt") != 0xFFFFFFFF;
        if (on) for (int h = 0; h < 2; h++) { u8 *p = *(u8 **)(c + 0x3F8 + h * 4); int part_like(u8 *, float *); if (part_like(p, pos)) ((float *)(p + 0x38))[1] += 0.6f; } }
    {   /* Milestone 93 probe (partprobe.txt): the character's bone parts - objects with a rotation at +0x14 and a position
           (+0x38) near the character - found directly or in pointer vectors (begin, end) inside the character */
        static u32 on = 2, done, t0; if (on == 2) on = fattr_cached("partprobe.txt") != 0xFFFFFFFF;
        if (on && done < 2) { if (!t0) t0 = GetTickCount(); if (GetTickCount() - t0 > 20000 + done * 3000) { done++;
            int part_like(u8 *, float *); out("  [parts] char "); hex((u32)c); out(" pos "); fo(pos[0]); fo(pos[1]); fo(pos[2]); out("\r\n");
            for (u32 o = 0; o < 0x1000; o += 4) { u8 *p = *(u8 **)(c + o); if (part_like(p, pos)) { out("   direct +"); hex(o); out(" "); hex((u32)p); float *q = (float *)(p + 0x38); out(" rel "); fo(q[0] - pos[0]); fo(q[1] - pos[1]); fo(q[2] - pos[2]); out("\r\n"); }
                u32 bgn = *(u32 *)(c + o), end = *(u32 *)(c + o + 4);
                if (end > bgn && end - bgn <= 0x400 && !((end - bgn) & 3) && bgn > 0x10000 && end < 0x7FFE0000u && readable((void *)bgn, end - bgn)) {
                    u32 n = (end - bgn) / 4, cnt = 0; for (u32 k = 0; k < n; k++) if (part_like(*(u8 **)(bgn + k * 4), pos)) cnt++;
                    if (cnt >= 8) { out("   vector +"); hex(o); out(" n "); dec(n); out(" parts "); dec(cnt); out("\r\n");
                        for (u32 k = 0; k < n; k++) { u8 *p = *(u8 **)(bgn + k * 4); if (!part_like(p, pos)) continue; float *q = (float *)(p + 0x38); out("     ["); dec(k); out("] "); hex((u32)p); out(" rel "); fo(q[0] - pos[0]); fo(q[1] - pos[1]); fo(q[2] - pos[2]); out("\r\n"); } } } } } } }
    /* the game's follow camera is a look-at camera whose eye position ([character +0x6B8] + 0x238) springs after the
       character and trailed far behind on fast turns; everything it drives (streaming, the eye constants) lagged with it.
       It now starts every update from our eye (Milestone 87). */
    if (g_sl_game) { g_sl_game = 0; g_sl_t = GetTickCount() | 1; } cam_slide(r, u, b, eye); { float rr[3] = {r[0], r[1], r[2]}, uu[3] = {u[0], u[1], u[2]}, bb[3] = {b[0], b[1], b[2]}, ee[3] = {eye[0], eye[1], eye[2]}; if (!g_sl_t || GetTickCount() - g_sl_t >= 350) cam_slide_save(rr, uu, bb, ee); }   /* Dec 6: slid back from the game camera after her special; else remembered for the next slide in */
    { static u32 ab = 2; if (ab == 2) ab = fattr_cached("camrotgame.txt") != 0xFFFFFFFF || fattr_cached("camposgame.txt") != 0xFFFFFFFF;
      u8 *cam_block(u8 *); u8 *blk = cam_block(cam);   /* Milestone 91: through the camera object, for any character */
      int blk_has_rot(u8 *); int isrot = 0; if (!blk_has_rot(blk)) { static u32 n; if (n++ < 5) { out("  [cam] block "); hex((u32)blk); out(" of "); hex((u32)c); out(" holds no rotation: not written\r\n"); } }
      else if (0) {   /* Milestone 91: only a block that already holds a rotation matrix. After the
            player dies the game hands control to another squad member whose +0x6B8 block is not a camera block yet;
            writing floats over its pointers crashed the game (0x2C2720) or hid the world */
          float *W = (float *)(blk + 0x214); isrot = 1;
          for (int k = 0; k < 3 && isrot; k++) { float l = W[k * 3] * W[k * 3] + W[k * 3 + 1] * W[k * 3 + 1] + W[k * 3 + 2] * W[k * 3 + 2]; if (!(l > 0.9f && l < 1.1f)) isrot = 0; }
          if (isrot) { float d01 = W[0] * W[3] + W[1] * W[4] + W[2] * W[5], d02 = W[0] * W[6] + W[1] * W[7] + W[2] * W[8]; if (d01 > 0.1f || d01 < -0.1f || d02 > 0.1f || d02 < -0.1f) isrot = 0; }
          if (!isrot) { static u32 n; if (n++ < 5) { out("  [cam] block "); hex((u32)blk); out(" of "); hex((u32)c); out(" holds no rotation: not written\r\n"); } } }
      isrot = blk_has_rot(blk);
      {   static u32 nb, tl; u32 now = GetTickCount(); if (now - tl > 1000) { tl = now; nb = fattr_cached("noblockwrite.txt") != 0xFFFFFFFF; } if (nb) isrot = 0; }   /* A/B (Milestone 92): leave the game camera's world transform alone */
      {   /* Milestone 91 probe: which pointer (in the camera object, or one level down) leads to blk+0x214, the block that worked */
          static u32 done = 2; if (isrot && done < 2) { done++; u32 tgt = (u32)blk + 0x214; out("  [camblk] target "); hex(tgt); out(" cam "); hex((u32)cam);
              for (u32 o = 0; o < 0x400; o += 4) { u32 p = *(u32 *)(cam + o); if (p <= tgt && tgt - p < 0x800) { out(" cam+"); hex(o); out("->+"); hex(tgt - p); }
                  if (p > 0x10000 && p < 0x7FFE0000u && (p & 3) == 0 && readable((void *)p, 0x200)) for (u32 q = 0; q < 0x200; q += 4) { u32 p2 = *(u32 *)(p + q); if (p2 <= tgt && tgt - p2 < 0x400) { out(" cam+"); hex(o); out("+"); hex(q); out("->+"); hex(tgt - p2); } } }
              for (u32 o = 0; o < 0xC00; o += 4) { u32 p = *(u32 *)(c + o); if (p <= tgt && tgt - p < 0x800 && o != 0x6B8) { out(" char+"); hex(o); out("->+"); hex(tgt - p); } }
              out("\r\n"); } }
      if (!ab && isrot) {
          /* the game camera's world transform ([character +0x6B8] + 0x214: rotation = view rotation transposed, eye at
             +0x238): the game prepares what is visible from it, so it must match our camera exactly */
          float *W = (float *)(blk + 0x214); for (int k = 0; k < 3; k++) { W[k * 3 + 0] = r[k]; W[k * 3 + 1] = u[k]; W[k * 3 + 2] = b[k]; }
          float *st = (float *)(blk + 0x238); st[0] = eye[0]; st[1] = eye[1]; st[2] = eye[2]; } }
    float *node = ((float *(__thiscall *)(void *))(*(u32 **)(cam + 0x48))[0x14 / 4])(cam + 0x48);
    {   /* A/B tests (Milestone 87): camrotgame.txt keeps the game camera's rotation (our position); camposgame.txt keeps the
           game camera's position (our rotation) */
        static u32 rg = 2, pg = 2; if (rg == 2) { rg = fattr_cached("camrotgame.txt") != 0xFFFFFFFF; pg = fattr_cached("camposgame.txt") != 0xFFFFFFFF; }
        if (pg) for (int k = 0; k < 3; k++) eye[k] = -(node[k] * node[9] + node[3 + k] * node[10] + node[6 + k] * node[11]);
        if (rg) for (int k = 0; k < 3; k++) { r[k] = node[k]; u[k] = node[3 + k]; b[k] = node[6 + k]; } }
    for (int k = 0; k < 3; k++) { node[k] = r[k]; node[3 + k] = u[k]; node[6 + k] = b[k]; }
    node[9] = -(r[0] * eye[0] + r[1] * eye[1] + r[2] * eye[2]); node[10] = -(u[0] * eye[0] + u[1] * eye[1] + u[2] * eye[2]); node[11] = -(b[0] * eye[0] + b[1] * eye[1] + b[2] * eye[2]);
}
/* node-getter callers (cullfind.txt): wraps the camera transform's vfunc +0x14 and logs each new return address */
u32 g_node_get_orig; static u32 g_ng_seen[64], g_ng_n;
u32 g_seq[200], g_seq_n, g_seq_on;   /* event sequence: 1 = camera rebuilt (cam_after), 2 = player turned, else = node read (return address) */
void seq_add(u32 e) { if (g_seq_on && g_seq_n && g_seq[g_seq_n - 1] == e) return; if (g_seq_on && g_seq_n < 200) g_seq[g_seq_n++] = e; if (g_seq_on && g_seq_n == 200) { g_seq_on = 0; out("  [seq]"); for (u32 k = 0; k < 200; k++) { out(" "); if (g_seq[k] == 1) out("CAM"); else if (g_seq[k] == 2) out("TURN"); else hex(g_seq[k]); } out("\r\n"); g_seq_n = 201; } }
void node_get_log(u32 ret) { seq_add(ret); for (u32 k = 0; k < g_ng_n; k++) if (g_ng_seen[k] == ret) return; if (g_ng_n < 64) { g_ng_seen[g_ng_n++] = ret; } }
__attribute__((naked)) static void node_get_stub(void) { __asm__ volatile(
    "pushal\n\t pushl 32(%esp)\n\t call _node_get_log\n\t addl $4, %esp\n\t popal\n\t jmp *_g_node_get_orig"); }
int cam_skip(u8 *cam);
u8 *g_cam_obj;   /* the player's camera object (for the field-of-view probe) */
/* Dec 6 (user): "press <zoom key> to zoom" when the player becomes Flint holding a scoped gun, or switches to one (her pistol -> sniper).
   The held weapon: inventory [character +0x2E8] +0x164, an item of type 0x14; its data [+0x228] +0x16C = zoom levels (0x124840, the game's zoom-in test).
   RING pad[112] = when the hint started (| 1), pad[113] = the key (KB_R3, the right stick click = VB_AIM_SNIPE). nozoomhint.txt = off */
static u8 *cur_gun(u8 *c) { if (!c || !readable(c + 0x2E8, 4)) return 0; u8 *inv = *(u8 **)(c + 0x2E8); if ((u32)inv < 0x10000 || !readable(inv + 0x164, 4)) return 0;
    u8 *w = *(u8 **)(inv + 0x164); if ((u32)w < 0x10000 || !readable(w + 0xC, 4)) return 0; u8 *ty = *(u8 **)(w + 0xC); if ((u32)ty < 0x10000 || !readable(ty + 4, 4) || *(u32 *)(ty + 4) != 0x14) return 0; return w; }
static int gun_zooms(u8 *w) { if (!w || !readable(w + 0x228, 4)) return 0; u8 *wd = *(u8 **)(w + 0x228); return (u32)wd > 0x10000 && readable(wd + 0x16C, 4) && *(s32 *)(wd + 0x16C) > 0; }
__attribute__((unused)) static void zoom_hint(void) {   /* not called any more (Dec 15): aiming zooms by itself */
    static u8 *lc, *lw; u8 *c = (u8 *)g_player_char; u8 *ty = c && readable(c + 0xC, 4) ? *(u8 **)(c + 0xC) : 0;
    int flint = ty && readable(ty + 0x324, 4) && *(u32 *)(ty + 0x324) == 2; u8 *w = flint ? cur_gun(c) : 0;
    if (flint && w && (c != lc || w != lw) && gun_zooms(w) && fattr_cached("nozoomhint.txt") == 0xFFFFFFFF) { u32 *pd = gpu_pad(); kb_load();
        if (pd && g_kb[KB_R3]) { pd[113] = g_kb[KB_R3]; pd[112] = GetTickCount() | 1; static u32 nl; if (nl++ < 20) { out("  [zoomhint] Flint with a scoped gun "); hex((u32)w); out(": press key "); dec(g_kb[KB_R3]); out(" to zoom\r\n"); } } }
    if (c != lc || w != lw) { static u32 nl; if (flint && nl++ < 40) { out("  [zoomhint] Flint holds "); hex((u32)w); out(gun_zooms(w) ? " (scope)\r\n" : " (no scope)\r\n"); } }
    lc = c; lw = w; }
void cam_after(u8 *cam) {
    if (g_player_char && *(u8 **)(cam + 0x148) == (u8 *)g_player_char) { g_cam_obj = cam; 
        /* frame cap (Nov 23): the player camera's update runs once per game frame in every state (mouse_apply, the old place, sometimes
           not at all - the game then ran 86-150 frames/s and shots missed). frame_limit: at most one frame per 16.67 ms, never halving.
           nofpscap.txt / nocapbackup.txt = off. [cap] log line every 5 s: calls/s of each hook. */
        u32 now = GetTickCount(); g_cap_cam_n++;
        if (fattr_cached("nofpscap.txt") == 0xFFFFFFFF && fattr_cached("nocapbackup.txt") == 0xFFFFFFFF) {
            if (!g_online || g_nettest_()) frame_limit(); lag_limit(); g_cap_bk_n++; }   /* (online: the steps set the pace, a wait here only delays them) */
        { static u32 tl; if (!tl) tl = now; if (now - tl >= 5000) { u32 s = (now - tl) / 1000; out("  [cap] mouse_apply/s "); dec(g_cap_ma_n / s); out(" player camera/s "); dec(g_cap_cam_n / s); out(" backup waits/s "); dec(g_cap_bk_n / s); out("\r\n"); g_cap_ma_n = g_cap_cam_n = g_cap_bk_n = 0; tl = now; } } }
    if (!g_online && !flint_gamecam() && spec_gamecam() && g_player_char && *(u8 **)(cam + 0x148) == (u8 *)g_player_char) {   /* Dec 6: her special, the game's camera, slid in */
        if (!g_sl_game) { g_sl_game = 1; g_sl_t = GetTickCount() | 1; }
        float *nd = ((float *(__thiscall *)(void *))(*(u32 **)(cam + 0x48))[0x14 / 4])(cam + 0x48);
        if ((u32)nd > 0x10000 && readable(nd, 48)) { float r[3], u[3], b[3], e[3]; for (int k = 0; k < 3; k++) { r[k] = nd[k]; u[k] = nd[3 + k]; b[k] = nd[6 + k]; e[k] = -(nd[k] * nd[9] + nd[3 + k] * nd[10] + nd[6 + k] * nd[11]); }
            int sliding = GetTickCount() - g_sl_t < 350; float gr[3] = {r[0], r[1], r[2]}, gu[3] = {u[0], u[1], u[2]}, gb[3] = {b[0], b[1], b[2]}, ge[3] = {e[0], e[1], e[2]};
            if (sliding) { float sv[12]; for (int k = 0; k < 12; k++) sv[k] = g_sl_from[k]; cam_slide(r, u, b, e); for (int k = 0; k < 3; k++) { nd[k] = r[k]; nd[3 + k] = u[k]; nd[6 + k] = b[k]; }
                nd[9] = -(r[0] * e[0] + r[1] * e[1] + r[2] * e[2]); nd[10] = -(u[0] * e[0] + u[1] * e[1] + u[2] * e[2]); nd[11] = -(b[0] * e[0] + b[1] * e[1] + b[2] * e[2]); (void)sv; }
            else cam_slide_save(gr, gu, gb, ge); }   /* the game's view, for the slide back out */
        {   /* probe (jerk): the drawn eye relative to her, frame to frame; a jump over 0.12 m or 3 degrees is logged */
            static float le[3], lb[3]; static u32 lt, nl; u8 *c = (u8 *)g_player_char; float *x = char_xf(c); u32 nw = GetTickCount();
            if ((u32)nd > 0x10000 && readable(nd, 48)) { float e[3], bb[3]; for (int k = 0; k < 3; k++) { e[k] = -(nd[k] * nd[9] + nd[3 + k] * nd[10] + nd[6 + k] * nd[11]) - x[9 + k]; bb[k] = nd[6 + k]; }
                if (nw - lt < 100) { float d = 0, cb = 0; for (int k = 0; k < 3; k++) { d += (e[k] - le[k]) * (e[k] - le[k]); cb += bb[k] * lb[k]; }
                    if ((d > 0.0144f || cb < 0.9986f) && nl < 300) { nl++; out("  [jerk] game cam: eye moved mm "); dec((u32)(sqrt_(d) * 1000)); out(" turned mrad "); dec((u32)(sqrt_(2 * (1 - (cb > 1 ? 1 : cb))) * 1000)); out(" ms "); dec(nw - lt); out(" sliding "); dec(nw - g_sl_t < 350); out(" back mm "); fo(-(e[0] * bb[0] + e[1] * bb[1] + e[2] * bb[2])); out("\r\n"); } }
                for (int k = 0; k < 3; k++) { le[k] = e[k]; lb[k] = bb[k]; } lt = nw; } }
        { u32 *pd = gpu_pad(); if (pd) pd[55] = GetTickCount() | 1; } { extern u32 g_pic_t; if (GetTickCount() - g_pic_t > 200) g_eye_swap = 0; } g_ourcam = 0; return; }
    if (g_online || flint_gamecam()) {   /* online (and Flint offline for a test, Dec 6): the game's own camera (it picks each player's target, +0x5E4, so it is part of what every PC must agree on), its own aiming */
        if (g_player_char && *(u8 **)(cam + 0x148) == (u8 *)g_player_char) { u32 *pd = gpu_pad(); if (pd) pd[55] = GetTickCount() | 1; }
        { int rep_view(void); if (rep_view()) { float *node = ((float *(__thiscall *)(void *))(*(u32 **)(cam + 0x48))[0x14 / 4])(cam + 0x48); for (int k = 0; k < 3; k++) { node[k] = -node[k]; node[6 + k] = -node[6 + k]; } } }   /* replay test: backwards */
        { extern u32 g_pic_t; if (GetTickCount() - g_pic_t > 200) g_eye_swap = 0; } g_ourcam = 0; return; }
    {   static u32 done; if (!done && fattr_cached("cullfind.txt") != 0xFFFFFFFF) { done = 1; u32 *vt = *(u32 **)(cam + 0x48); DWORD op;
            IMP BOOL WINAPI VirtualProtect(void *, u32, DWORD, DWORD *); VirtualProtect(&vt[5], 4, 0x40, &op); g_node_get_orig = vt[5]; vt[5] = (u32)node_get_stub; out("  [nodeget] wrapped vtable "); hex((u32)vt); out("\r\n"); } }
    {   /* follow-camera lag probe (camlag.txt): angle between the game's camera (node, before we rebuild it) and the
           character's facing, largest per 0.5 s; camstiff.txt sets the follow camera's springs (+0x128, +0x130) to 400 */
        static u32 on = 2, stiff = 2; static float stiffv = 120.0f; if (on == 2) { on = fattr_cached("camlag.txt") != 0xFFFFFFFF; stiff = fattr_cached("camstiff.txt") != 0xFFFFFFFF;
            if (stiff) { IMP HANDLE WINAPI CreateFileA(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE); IMP BOOL WINAPI ReadFile(HANDLE, void *, DWORD, DWORD *, void *); IMP BOOL WINAPI CloseHandle(HANDLE);
                HANDLE f = CreateFileA("camstiff.txt", 0x80000000, 1, 0, 3, 0x80, 0); if (f != (HANDLE)-1) { char t[16]; DWORD n = 0; ReadFile(f, t, 15, &n, 0); CloseHandle(f); s32 v = 0; for (DWORD k = 0; k < n; k++) if (t[k] >= 0x30 && t[k] <= 0x39) v = v * 10 + t[k] - 0x30; if (v > 0) stiffv = (float)v; } } }
        u8 *c = (u8 *)g_player_char;
        if (stiff && c && *(u8 **)(cam + 0x148) == c) { *(float *)(cam + 0x128) = stiffv; *(float *)(cam + 0x130) = stiffv; }
        if (on && c && *(u8 **)(cam + 0x148) == c) { float *node = ((float *(__thiscall *)(void *))(*(u32 **)(cam + 0x48))[0x14 / 4])(cam + 0x48);
            float *A = (float *)(c + 0x5BC); float d = node[0] * A[0] + node[1] * A[3] + node[2] * A[6];   /* cos of the yaw difference (right axes) */
            static float worst = 1.0f; static u32 t0; if (d < worst) worst = d; u32 t = GetTickCount();
            if (t - t0 > 500) { extern u32 g_mt_active; if (g_mt_active) { s32 v = (s32)(worst * 1000); out("  [camlag] min cos x1000 "); if (v < 0) { out("-"); v = -v; } dec((u32)v); out("\r\n"); } worst = 1.0f; t0 = t; } } }
    if (g_player_char && *(u8 **)(cam + 0x148) == (u8 *)g_player_char) { u32 *pd = gpu_pad(); if (pd) pd[55] = GetTickCount() | 1; }   /* gameplay heartbeat for the HUD layout, mouse or controller (Milestone 97) */
    {   static u32 t0; if (g_player_char && *(u8 **)(cam + 0x148) == (u8 *)g_player_char) { if (!t0) t0 = GetTickCount(); if (!g_seq_n && GetTickCount() - t0 > 20000) g_seq_on = 1; seq_add(1); } }
    {   /* eye probe (eyeprobe.txt): which shader constants hold a camera position: ours (built last frame) or the follow
           camera's (its node before we rebuild it) */
        static u32 on = 2; if (on == 2) on = fattr_cached("eyeprobe.txt") != 0xFFFFFFFF;
        u8 *c = (u8 *)g_player_char;
        if (on && c && *(u8 **)(cam + 0x148) == c) { extern float g_eye_ours[3]; static float fe[3]; static u32 t0, n;
            float *nd = ((float *(__thiscall *)(void *))(*(u32 **)(cam + 0x48))[0x14 / 4])(cam + 0x48);
            float *C = render_consts(); u32 t = GetTickCount();
            if (t - t0 > 1500 && n < 12) { t0 = t; n++; out("  [eye] ours "); for (int k = 0; k < 3; k++) { s32 v = (s32)(g_eye_ours[k] * 100); out(" "); if (v < 0) { out("-"); v = -v; } dec((u32)v); }
                out(" follow"); for (int k = 0; k < 3; k++) { s32 v = (s32)(fe[k] * 100); out(" "); if (v < 0) { out("-"); v = -v; } dec((u32)v); } out(" | consts:");
                for (int q = 0; q < 192; q++) { float *v4 = C + q * 4; float d1 = 0, d2 = 0; for (int k = 0; k < 3; k++) { d1 += (v4[k] - g_eye_ours[k]) * (v4[k] - g_eye_ours[k]); d2 += (v4[k] - fe[k]) * (v4[k] - fe[k]); }
                    if (d1 < 0.25f) { out(" c"); dec(q); out("=ours"); } else if (d2 < 0.25f) { out(" c"); dec(q); out("=follow"); } }
                out("\r\n"); }
            for (int k = 0; k < 3; k++) fe[k] = -(nd[k] * nd[9] + nd[3 + k] * nd[10] + nd[6 + k] * nd[11]); } }
    {   u8 *c = (u8 *)g_player_char; static u32 ct = 2; if (ct == 2) ct = fattr_cached("camtest.txt") != 0xFFFFFFFF;
        if (c && *(u8 **)(cam + 0x148) == c) { float *nd = ((float *(__thiscall *)(void *))(*(u32 **)(cam + 0x48))[0x14 / 4])(cam + 0x48);
            for (int k = 0; k < 3; k++) { g_eye_follow_prev[k] = g_eye_follow[k]; g_eye_follow[k] = -(nd[k] * nd[9] + nd[3 + k] * nd[10] + nd[6 + k] * nd[11]); }
            g_eye_swap = GetFileAttributesA_cached_camoffset() && (g_mouse_on || ct); } }
    {   /* statefind.txt: during the fast-turn test, search Xbox memory for the follow camera's right/back vectors */
        static u32 on = 2, n, t0; if (on == 2) on = fattr_cached("statefind.txt") != 0xFFFFFFFF; extern u32 g_mt_active; extern volatile s32 g_fake_dx;
        u8 *c = (u8 *)g_player_char;
        if (on && c && *(u8 **)(cam + 0x148) == c && g_mt_active && g_fake_dx > 200 && n < 3 && GetTickCount() - t0 > 2000) { t0 = GetTickCount(); n++;
            float *nd = ((float *(__thiscall *)(void *))(*(u32 **)(cam + 0x48))[0x14 / 4])(cam + 0x48);
            {   float e[3]; for (int k = 0; k < 3; k++) e[k] = -(nd[k] * nd[9] + nd[3 + k] * nd[10] + nd[6 + k] * nd[11]);
                out("  [state] eye "); for (int k = 0; k < 3; k++) { s32 v = (s32)(e[k] * 100); out(" "); if (v < 0) { out("-"); v = -v; } dec((u32)v); } out(" found at:"); u32 hits = 0;
                IMP u32 WINAPI VirtualQuery(const void *, void *, u32); u32 mbi[7];
                for (u32 a = 0x10000; a < 0x7FFE0000u && hits < 24; ) { if (!VirtualQuery((void *)a, mbi, sizeof mbi)) break; u32 base = mbi[0], size = mbi[3], state = mbi[4], prot = mbi[5];
                    if (state == 0x1000 && (prot & 0xEE) && !(prot & 0x101)) { for (float *p = (float *)base; p + 3 <= (float *)(base + size) && hits < 24; p++) { float d0 = p[0] - e[0]; if (d0 < 0.01f && d0 > -0.01f) { float d1 = p[1] - e[1], d2 = p[2] - e[2]; if (d1 < 0.01f && d1 > -0.01f && d2 < 0.01f && d2 > -0.01f) { out(" "); hex((u32)p); hits++; } } } }
                    a = base + size; }
                out("\r\n");
                /* who points at the hit (0x068DAF38 last run): pointers within 0x800 below it in the camera, character and the objects they point to */
                { u32 tgt = 0; for (u32 a2 = 0x06000000u; a2 < 0x08000000u && !tgt; a2 += 4) { (void)a2; break; }
                  u8 *objs[2] = {cam, c}; const char *nm[2] = {"cam", "char"};
                  for (int oi = 0; oi < 2; oi++) for (u32 o = 0; o < 0x860; o += 4) { u32 p = *(u32 *)(objs[oi] + o); if (p > 0x10000 && p < 0x7FFE0000u) { 
                      for (u32 so = 0; so < 0x400; so += 4) { float *q = (float *)(p + so); IMP u32 WINAPI VirtualQuery(const void *, void *, u32); u32 mb[7]; if (so == 0 && (!VirtualQuery((void *)p, mb, sizeof mb) || mb[4] != 0x1000 || (mb[5] & 0x101) || mb[0] + mb[3] < p + 0x400)) break;
                          float d0 = q[0] - e[0], d1 = q[1] - e[1], d2 = q[2] - e[2]; if (d0 < 0.01f && d0 > -0.01f && d1 < 0.01f && d1 > -0.01f && d2 < 0.01f && d2 > -0.01f) { out("  [state] "); out(nm[oi]); out("+"); hex(o); out(" -> "); hex(p); out(" +"); hex(so); out("\r\n"); } } } } } }
            for (int which = 0; which < 0; which++) { u32 *key = (u32 *)(nd + (which ? 6 : 0)); out(which ? "  [state] back " : "  [state] right "); out("node "); hex((u32)nd); out(" found at:"); u32 hits = 0;
                IMP u32 WINAPI VirtualQuery(const void *, void *, u32); u32 mbi[7];
                for (u32 a = 0x10000; a < 0x7FFE0000u && hits < 24; ) { if (!VirtualQuery((void *)a, mbi, sizeof mbi)) break; u32 base = mbi[0], size = mbi[3], state = mbi[4], prot = mbi[5];
                    if (state == 0x1000 && (prot & 0xEE) && !(prot & 0x101)) { for (u32 *p = (u32 *)base; p + 3 <= (u32 *)(base + size) && hits < 24; p++) if (p[0] == key[0] && p[1] == key[1] && p[2] == key[2] && (float *)p != nd + (which ? 6 : 0)) { out(" "); hex((u32)p); hits++; } }
                    a = base + size; }
                out("\r\n"); } } }
    {   /* blockdiff.txt: during the fast-turn test, the floats of [character +0x6B8] (0x300 bytes) that changed since the last frame */
        static u32 on = 2, n; static float prev[0xC0]; static int have; if (on == 2) on = fattr_cached("blockdiff.txt") != 0xFFFFFFFF; extern u32 g_mt_active; extern volatile s32 g_fake_dx;
        u8 *c = (u8 *)g_player_char;
        if (on && c && *(u8 **)(cam + 0x148) == c) { float *blk = *(float **)(c + 0x6B8);
            if (g_mt_active && g_fake_dx > 200 && n < 3) { if (have) { n++;
                { float *nd = ((float *(__thiscall *)(void *))(*(u32 **)(cam + 0x48))[0x14 / 4])(cam + 0x48); out("  [nodeNow]"); for (int k = 0; k < 12; k++) { s32 v = (s32)(nd[k] * 1000); out(" "); if (v < 0) { out("-"); v = -v; } dec((u32)v); } out("\r\n"); }
                out("  [blk]"); for (u32 w = 0; w < 0xC0; w++) if (blk[w] != prev[w] && blk[w] > -100000.0f && blk[w] < 100000.0f) { s32 v = (s32)(blk[w] * 1000); out(" "); hex(w * 4); out("="); if (v < 0) { out("-"); v = -v; } dec((u32)v); } out("\r\n"); } }
            for (u32 w = 0; w < 0xC0; w++) prev[w] = blk[w]; have = 1; } }
    {   /* respawn probe (Milestone 91): when the camera's target or the player pointer changes, log 40 samples every 100 ms */
        static u32 lt, lp, left, ts; u32 tg = *(u32 *)(cam + 0x148), pl = (u32)g_player_char, now = GetTickCount();
        if (pl != lp) { out("  [respawn] player "); hex(lp); out(" -> "); hex(pl); out("\r\n"); lt = tg; lp = pl; left = 0; ts = 0; } (void)lt;
        if (left && now - ts >= 100) { ts = now; left--; out("  [respawn] cam "); hex((u32)cam); out(" target "); hex(tg); out(" player "); hex(pl); out(" skip "); dec((u32)cam_skip(cam));
            out(" eye "); fo(g_eye_ours[0]); fo(g_eye_ours[1]); fo(g_eye_ours[2]);
            if (pl) { u8 *c = (u8 *)pl; float *x = ((float *(__thiscall *)(void *))(*(u32 **)c)[0x40 / 4])(c); out(" pos "); fo(x[9]); fo(x[10]); fo(x[11]);
                u8 *cam_block(u8 *); u8 *blk = cam_block(cam);   /* Milestone 91: through the camera object, for any character */ out(" blk "); hex((u32)blk); }
            if (tg) { u8 *t = (u8 *)tg; float *x = ((float *(__thiscall *)(void *))(*(u32 **)t)[0x40 / 4])(t); out(" tpos "); fo(x[9]); fo(x[10]); fo(x[11]); }
            float *node = ((float *(__thiscall *)(void *))(*(u32 **)(cam + 0x48))[0x14 / 4])(cam + 0x48); out(" node t "); fo(node[9]); fo(node[10]); fo(node[11]); out("\r\n"); } }
    if (GetFileAttributesA_cached_camoffset()) cam_build(cam);
    {   /* Milestone 93: apply the arm pose before anything is drawn (the rifle is drawn from data prepared before the
           character's palette is built); the palette hook applies it again only where it was not applied yet */
        extern u8 *g_pbones; void pose_apply(u8 *); static u32 early = 2; if (early == 2) early = fattr_cached("noearlypose.txt") == 0xFFFFFFFF;
        if (early && g_pbones && g_player_char && *(u8 **)(cam + 0x148) == (u8 *)g_player_char) pose_apply(g_pbones); }
    static u32 done, t0, chk = 2; if (chk == 2) chk = fattr_cached("camdump.txt") != 0xFFFFFFFF; extern u32 g_mt_active; if (!chk || done >= 10 || !g_mt_active) return;
    u8 *c = (u8 *)g_player_char; if (!c || *(u8 **)(cam + 0x148) != c) return;
    u32 t = GetTickCount(); if (done && t - t0 < 400) return; t0 = t; done++;
    {   /* pointed-to objects: their changing floats (first 0x200 bytes) */
        static float snap[96][128]; static u32 ptrs[96], np;
        if (!np) for (u32 o = 0; o < 0x254 && np < 96; o += 4) { u32 p = *(u32 *)(cam + o); if (p >= 0x80010000u && p < 0x84000000u && p != (u32)c && p != (u32)cam) { ptrs[np++] = (o << 16) | 0; snap[np - 1][0] = 0; *(u32 *)&snap[np - 1][127] = p; } }
        for (u32 q = 0; q < np; q++) { u8 *obj = (u8 *)*(u32 *)&snap[q][127]; u32 o = ptrs[q] >> 16;
            if (done > 1) { int any = 0; for (u32 w = 0; w < 126; w++) { float f = *(float *)(obj + w * 4); if (f != snap[q][w] && f > -100000.0f && f < 100000.0f && snap[q][w] > -100000.0f && snap[q][w] < 100000.0f) { if (!any) { out("  [camptr] cam+"); hex(o); out(" -> "); hex((u32)obj); out(":"); any = 1; } s32 v = (s32)(f * 100); out(" "); hex(w * 4); out("="); if (v < 0) { out("-"); v = -v; } dec((u32)v); } } if (any) out("\r\n"); }
            for (u32 w = 0; w < 126; w++) snap[q][w] = *(float *)(obj + w * 4); } }
    {   static float prev[0x95]; static int have; if (have) { int any = 0; for (u32 w = 0; w < 0x95; w++) { float f = *(float *)(cam + w * 4); if (f != prev[w] && f > -100000.0f && f < 100000.0f) { if (!any) { out("  [camchg]"); any = 1; } s32 v = (s32)(f * 1000); out(" "); hex(w * 4); out("="); if (v < 0) { out("-"); v = -v; } dec((u32)v); } } if (any) out("\r\n"); }
        for (u32 w = 0; w < 0x95; w++) prev[w] = *(float *)(cam + w * 4); have = 1; }
    out("  [camdump] camera "); hex((u32)cam); out(" floats:");
    for (u32 o = 0; o < 0; o += 4) { float f = *(float *)(cam + o); s32 v = (s32)(f * 100); if (f > -100000.0f && f < 100000.0f && v) { out(" "); hex(o); out("="); if (v < 0) { out("-"); v = -v; } dec((u32)v); } }
    out("\r\n  [camdump] player floats:");
    for (u32 o = 0; o < 0x80; o += 4) { float f = *(float *)(c + o); s32 v = (s32)(f * 100); if (f > -100000.0f && f < 100000.0f && v) { out(" "); hex(o); out("="); if (v < 0) { out("-"); v = -v; } dec((u32)v); } }
    out("\r\n"); }
static int readable(const void *p, u32 n) {   /* committed, readable memory (our own code must never fault) */
    /* performance (Nov 21): one VirtualQuery per call, thousands per frame from the pose / weapon / aim code, kept the game thread in the
       Windows kernel ~88% of the time in busy scenes. The answer is cached per 4 KB page for 1 s (the game's memory map does not change
       during play). uncachedread.txt = the old way. */
    IMP u32 WINAPI VirtualQuery(const void *, void *, u32);
    u32 a = (u32)p, last = a + (n ? n : 1) - 1; if (last < a) return 0;
    static u32 tag[4096], when[4096]; static u8 ok[4096]; static u32 tchk, off_; u32 now = GetTickCount();
    if (now - tchk > 1000) { tchk = now; off_ = fattr_cached("uncachedread.txt") != 0xFFFFFFFF; }
    if (off_) { u32 mb[7]; if (!VirtualQuery(p, mb, sizeof mb) || mb[4] != 0x1000 || (mb[5] & 0x101) || !(mb[5] & 0xEE)) return 0; return a + n <= mb[0] + mb[3]; }
    for (u32 pg = a >> 12; pg <= (last >> 12); pg++) {
        u32 s = pg & 4095;
        if (tag[s] != pg + 1 || now - when[s] > 1000) { u32 mb[7]; int r = VirtualQuery((void *)(pg << 12), mb, sizeof mb) && mb[4] == 0x1000 && !(mb[5] & 0x101) && (mb[5] & 0xEE);
            tag[s] = pg + 1; when[s] = now; ok[s] = (u8)r; }
        if (!ok[s]) return 0; }
    return 1; }
int part_like(u8 *p, float *pos) {   /* rotation (unit rows) at +0x14 and a position within 3 m of pos at +0x38 */
    if ((u32)p <= 0x10000 || (u32)p >= 0x7FFE0000u || ((u32)p & 3) || !readable(p + 0x14, 0x30)) return 0; float *W = (float *)(p + 0x14);
    for (int k = 0; k < 3; k++) { float l = W[k * 3] * W[k * 3] + W[k * 3 + 1] * W[k * 3 + 1] + W[k * 3 + 2] * W[k * 3 + 2]; if (!(l > 0.9f && l < 1.1f)) return 0; }
    float *q = (float *)(p + 0x38), d = (q[0] - pos[0]) * (q[0] - pos[0]) + (q[1] - pos[1]) * (q[1] - pos[1]) + (q[2] - pos[2]) * (q[2] - pos[2]); return d < 9.0f; }
int blk_has_rot(u8 *blk) {   /* Milestone 91: a block holding the game camera's world rotation at +0x214 */
    if ((u32)blk <= 0x10000 || (u32)blk >= 0x7FFE0000u || !readable(blk + 0x214, 0x28)) return 0; float *W = (float *)(blk + 0x214);
    for (int k = 0; k < 3; k++) { float l = W[k * 3] * W[k * 3] + W[k * 3 + 1] * W[k * 3 + 1] + W[k * 3 + 2] * W[k * 3 + 2]; if (!(l > 0.9f && l < 1.1f)) return 0; }
    float d01 = W[0] * W[3] + W[1] * W[4] + W[2] * W[5], d02 = W[0] * W[6] + W[1] * W[7] + W[2] * W[8]; return d01 < 0.1f && d01 > -0.1f && d02 < 0.1f && d02 > -0.1f; }
/* the game camera's world transform (Milestone 91): [[camera +0x50] +0x5C]: rotation at +0x14, eye at +0x38. Returned as
   "block - 0x200" so the old offsets (+0x214 rotation, +0x238 eye) still apply. (It used to be reached through character
   +0x6B8, a buffer that only happened to lie just before it for the first character.) */
u8 *cam_block(u8 *cam) { u32 a = *(u32 *)(cam + 0x50); if (a <= 0x10000 || a >= 0x7FFE0000u || !readable((void *)a, 0x60)) return 0;
    u32 b = *(u32 *)(a + 0x5C); if (b <= 0x10000 || b >= 0x7FFE0000u) return 0; return (u8 *)(b - 0x200); }
int cam_skip(u8 *cam) { if (g_online) return 0;   /* camskip.txt: the player's follow camera is not updated by the game while our camera is active */
    static u32 on = 2; if (on == 2) on = fattr_cached("gamecamera.txt") == 0xFFFFFFFF;   /* with our camera, the game's follow update is skipped for the player */
    static u32 ct = 2; if (ct == 2) ct = fattr_cached("camtest.txt") != 0xFFFFFFFF;
    if (!(on && g_player_char && *(void **)(cam + 0x148) == g_player_char && (g_mouse_on || ct))) return 0;
    u8 *c = (u8 *)g_player_char;
    {   /* Milestone 92: the game's follow update now always runs (its other per-frame work, e.g. the health bar, depends on
           it); cam_after then overwrites the camera. camskip2.txt brings back the skip (A/B) */
        static u32 sk, tl; u32 now = GetTickCount(); if (now - tl > 1000) { tl = now; sk = fattr_cached("camskip2.txt") != 0xFFFFFFFF; } if (!sk) return 0; }
    {   /* Milestone 91: after the camera's target changes (a squad member taken over), the game's follow update runs for
           1.5 s: it starts at the character and pulls back; skipped, the game kept thinking the camera was inside the
           character and hid him */
        static u32 lastc, tchange; u32 now = GetTickCount(); if ((u32)c != lastc) { lastc = (u32)c; tchange = now; }
        if (now - tchange < 1500) return 0; }
    if (blk_has_rot(cam_block(cam))) return 1;
    {   /* no camera block at +0x6B8 (a squad member taken over after a death): the game's camera runs; log which fields of the
           character and of the camera point to blocks holding a rotation at +0x214 (to support it later) */
        static u32 lc, n; if (lc != (u32)c || (n < 3 && (GetTickCount() & 0xFFF) < 20)) { if (lc != (u32)c) n = 0; lc = (u32)c; n++; out("  [cam] no camera block at +0x6B8 of "); hex((u32)c); out("; character fields:");
            for (u32 o = 0; o < 0xC00; o += 4) { u32 p = *(u32 *)(c + o); if (p > 0x10000 && p < 0x7FFE0000u && (p & 3) == 0 && blk_has_rot((u8 *)p)) { out(" +"); hex(o); } }
            out("; camera fields:"); for (u32 o = 0; o < 0x400; o += 4) { u32 p = *(u32 *)(cam + o); if (p > 0x10000 && p < 0x7FFE0000u && (p & 3) == 0 && blk_has_rot((u8 *)p)) { out(" +"); hex(o); out("="); hex(p); } }
            u8 *b0 = *(u8 **)(c + 0x6B8); out("; +6B8 block "); hex((u32)b0); out("\r\n"); } }
    return 0; }
__attribute__((naked)) static void cam_stub(void) { __asm__ volatile(
    "pushl %ecx\n\t pushl %ecx\n\t call _cam_skip\n\t addl $4, %esp\n\t popl %ecx\n\t testl %eax, %eax\n\t jz 3f\n\t"
    "pushl %ecx\n\t pushl %ecx\n\t call _cam_after\n\t addl $4, %esp\n\t popl %ecx\n\t movb $1, %al\n\t ret $4\n"
    "3:\n\t pushl %ecx\n\t pushl 8(%esp)\n\t call *_g_cam_orig\n\t popl %ecx\n\t pushl %eax\n\t pushl %ecx\n\t call _cam_after\n\t addl $4, %esp\n\t popl %eax\n\t ret $4"); }
/* over-the-shoulder camera (Milestone 87, aiming like The Division). Camera_ApplyView (0x6C2C0) builds the view
   matrix into the global 0x4A5858 and at 0x6C370 uploads it (shader constants c2..c5, and view x projection c10..c13);
   all world drawing uses it. While the mouse is captured the view is moved: 0.55 m right of the game's camera, and
   while the right button is held 0.65 m right and 1.6 m closer (eased). The view also turns slightly back so that the
   screen centre (the reticle) meets the character's aim line about 25 m ahead. Row-vector matrices: v_view = v_world * V. */
u32 g_aiming; static float g_cam_t;
u32 g_view_dump;
void view_adjust(void) {
    if (g_view_dump) { static u32 n, t0; u32 t = GetTickCount(); if (n < 6 && t - t0 > 3000) { t0 = t; n++; float *V = (float *)0x4A5858; out("  [view]");
        for (int k = 0; k < 16; k++) { s32 v = (s32)(V[k] * 1000); out(k % 4 ? " " : " | "); if (v < 0) { out("-"); v = -v; } dec((u32)v); } out("\r\n"); } return; }
    return;   /* the offset is now applied to the camera transform (cam_xform_adjust), for the view and the effects alike */
    static u32 camtest = 2; if (camtest == 2) camtest = fattr_cached("camtest.txt") != 0xFFFFFFFF;
    if (!g_mouse_on && !camtest) { g_cam_t = 0; return; }
    static s64 lt, qf; s64 now; if (!qf) QueryPerformanceFrequency(&qf); QueryPerformanceCounter(&now);
    float dt = lt ? (float)(now - lt) / (float)qf : 0.0f; lt = now; if (dt > 0.1f) dt = 0.1f;
    float goal = g_aiming ? 1.0f : 0.0f, step = dt * 6.0f;   /* ~0.17 s to ease in or out */
    if (g_cam_t < goal) { g_cam_t += step; if (g_cam_t > goal) g_cam_t = goal; } else if (g_cam_t > goal) { g_cam_t -= step; if (g_cam_t < goal) g_cam_t = goal; }
    float d = 0.55f + 0.10f * g_cam_t, f = 1.6f * g_cam_t, th = d / 25.0f;   /* right, forward (m); turn-in (rad) */
    float cs = 1.0f - th * th * 0.5f, sn = th;
    /* the game stores the view transposed for the shaders' dp4: rows give view x, y, z (translation in element 3 of
       rows 0-2, bottom row 0 0 0 1); view space: +x right, +y up, +z forward. V' = Ry(th) * T(-d, 0, -f) * V */
    float *V = (float *)0x4A5858;
    V[3] -= d; V[11] -= f;
    for (int k = 0; k < 4; k++) { float r0 = V[k], r2 = V[8 + k]; V[k] = cs * r0 + sn * r2; V[8 + k] = -sn * r0 + cs * r2; }
}
__attribute__((naked)) static void view_stub(void) { __asm__ volatile(
    "pushal\n\t call _view_adjust\n\t popal\n\t movl $0x4a5858, %edx\n\t pushl $0x6C375\n\t ret"); }
/* camera transform (Milestone 87, second approach): every user of the camera's world transform multiplies it by the
   constant matrix 0x46D034 with Mat_Mul 0x2338C0 (cdecl out, a, b): Camera_ApplyView (view), the effects (0xE9D1E,
   0xEA343: muzzle flash, tracers). Shifting that result shifts the camera for all of them; the follow camera's own call
   (returns to 0x7135F) is left alone so the offset cannot feed back. Result: 3x3 rotation, position at +0x24. */
u32 g_xf_log;
void cam_xform_adjust(float *m, float *node) {
    if (g_xf_log) { static u32 n, t0; u32 t = GetTickCount(); if (g_player_char && n < 4 && t - t0 > 3000) { t0 = t; n++;
        { out("  [node]"); for (int k = 0; k < 12; k++) { s32 v = (s32)(node[k] * 1000); out(k % 3 ? " " : " | "); if (v < 0) { out("-"); v = -v; } dec((u32)v); }
          out("  conv"); float *cv = (float *)0x46D034; for (int k = 0; k < 12; k++) { s32 v = (s32)(cv[k] * 1000); out(k % 3 ? " " : " | "); if (v < 0) { out("-"); v = -v; } dec((u32)v); } out("\r\n"); }
        {   u8 *c = (u8 *)g_player_char; if (c) { float *x = ((float *(__thiscall *)(void *))(*(u32 **)c)[0x40 / 4])(c); out("  [char] xform");
                for (int k = 0; k < 12; k++) { s32 v = (s32)(x[k] * 1000); out(k % 3 ? " " : " | "); if (v < 0) { out("-"); v = -v; } dec((u32)v); }
                out("  facing@5BC"); float *fm = (float *)(c + 0x5BC); for (int k = 0; k < 9; k++) { s32 v = (s32)(fm[k] * 1000); out(k % 3 ? " " : " | "); if (v < 0) { out("-"); v = -v; } dec((u32)v); }
                s32 pv = (s32)(*(float *)(c + 0x5F4) * 1000); out("  pitch "); if (pv < 0) { out("-"); pv = -pv; } dec((u32)pv); out("\r\n"); } }
        out("  [camxf]");
        for (int k = 0; k < 12; k++) { s32 v = (s32)(m[k] * 1000); out(k % 3 ? " " : " | "); if (v < 0) { out("-"); v = -v; } dec((u32)v); }
        float *V = (float *)0x4A5858; out("  view rows:"); for (int k = 0; k < 12; k++) { s32 v = (s32)(V[k] * 1000); out(k % 4 ? " " : " | "); if (v < 0) { out("-"); v = -v; } dec((u32)v); } out("\r\n"); } return; }
    return;   /* Milestone 87: the camera is now built in cam_after (camera node), not shifted here */
    static u32 camtest = 2; if (camtest == 2) camtest = fattr_cached("camtest.txt") != 0xFFFFFFFF;
    if (!g_mouse_on && !camtest) { g_cam_t = 0; return; }
    static s64 lt, qf; s64 now; if (!qf) QueryPerformanceFrequency(&qf); QueryPerformanceCounter(&now);
    float dt = lt ? (float)(now - lt) / (float)qf : 0.0f; lt = now; if (dt > 0.1f) dt = 0.1f;
    float goal = g_aiming ? 1.0f : 0.0f, step = dt * 6.0f;
    if (g_cam_t < goal) { g_cam_t += step; if (g_cam_t > goal) g_cam_t = goal; } else if (g_cam_t > goal) { g_cam_t -= step; if (g_cam_t < goal) g_cam_t = goal; }
    float d = 0.55f + 0.10f * g_cam_t, f = 1.6f * g_cam_t, th = d / 25.0f, cs = 1.0f - th * th * 0.5f, sn = th;
    m[9] -= d; m[11] -= f;
    for (int k = 0; k < 3; k++) { float r0 = m[k], r2 = m[6 + k]; m[k] = cs * r0 + sn * r2; m[6 + k] = -sn * r0 + cs * r2; }
    { float t0 = m[9], t2 = m[11]; m[9] = cs * t0 + sn * t2; m[11] = -sn * t0 + cs * t2; }
}
__attribute__((naked)) static void mul_stub(void) { __asm__ volatile(
    "cmpl $0x46d034, 8(%esp)\n\t jne 1f\n\t cmpl $0x7135F, (%esp)\n\t je 1f\n\t"
    "pushl 12(%esp)\n\t pushl 12(%esp)\n\t pushl 12(%esp)\n\t call 1f\n\t addl $12, %esp\n\t"
    "pushl %eax\n\t pushl 16(%esp)\n\t pushl %eax\n\t call _cam_xform_adjust\n\t addl $8, %esp\n\t popl %eax\n\t ret\n"
    "1:\n\t pushl %ebx\n\t movl 0x10(%esp), %ecx\n\t pushl $0x2338C5\n\t ret"); }
/* sprint (Milestone 87): Left Shift while moving and not aiming. The velocity update 0x12C6C0 (character at [ebp+8],
   velocity +0x470/+0x474/+0x478) eases the velocity toward a desired horizontal velocity ([ebp+0x14]: x at +0, z at +8);
   for the sprinting player that desired velocity is scaled by 1.45 (run ~8.5 m/s -> ~12). The camera eases back a little. */
u32 g_sprinting;
u32 net_flags(u8 *c);
void sprint_scale(u8 *c, float *desired) {
    { float sf_speed(u8 *); float k = sf_speed(c); if (k != 1.0f) { desired[0] *= k; desired[2] *= k; } }   /* Dec 14: side steps and diagonals at the speed of the dash */
    if (g_online) { u32 f = net_flags(c); if (f & 2) { desired[0] *= 1.45f; desired[2] *= 1.45f; } else if ((f & 5) == 5) { desired[0] *= 0.6f; desired[2] *= 0.6f; } return; }
    if (c != (u8 *)g_player_char) return;
    if (g_sprinting) { desired[0] *= 1.45f; desired[2] *= 1.45f; }
    else if (g_aiming && g_mouse_on) { desired[0] *= 0.6f; desired[2] *= 0.6f; } }   /* Milestone 90: slower while aiming (aiming also cancels sprint) */
__attribute__((naked)) static void sprint_stub(void) { __asm__ volatile(
    "pushal\n\t pushl 0x14(%ebp)\n\t pushl 0x8(%ebp)\n\t call _sprint_scale\n\t addl $8, %esp\n\t popal\n\t"
    "movl 0x8(%ebp), %ecx\n\t flds 0x478(%ecx)\n\t pushl $0x12CA51\n\t ret"); }
/* player bullets (Milestone 90): Weapon_SpawnProjectile (0x22BAC0) gets the muzzle position (esp+0x18) and direction
   (esp+0x30) from 0x232200; the hook at 0x22BC64 sees both before they are copied into the projectile. Weapon at esp+0x114,
   its owner at weapon+8. */
static void fo(float v) { s32 x = (s32)(v * 1000); if (x < 0) { out("-"); x = -x; } dec((u32)x); out(" "); }
/* Milestone 90: shots go where the reticle points. The reticle is a fixed HUD element (screen 320, 190 of 640x480); the
   viewer reads the depth there (pad[50]); the point is unprojected with the inverse of the view x projection constants
   (found by testing which 4 constant rows project our camera's forward axis to the screen centre) and the shot is aimed
   from the muzzle at it, with a random offset inside a disk (hip fire: wide, aiming: tight). */
float g_aim_t;   /* 0 = hip, 1 = aiming (eased in cam_build) */
u8 *g_pweapon;   /* the player's weapon, recorded when he fires */
static int inv4(const float *m, float *o) {   /* Gauss-Jordan, row-major 4x4 */
    float a[4][8]; for (int i = 0; i < 4; i++) for (int j = 0; j < 8; j++) a[i][j] = j < 4 ? m[i * 4 + j] : (j - 4 == i ? 1.0f : 0.0f);
    for (int c = 0; c < 4; c++) { int p = c; for (int r = c + 1; r < 4; r++) if ((a[r][c] < 0 ? -a[r][c] : a[r][c]) > (a[p][c] < 0 ? -a[p][c] : a[p][c])) p = r;
        if (a[p][c] == 0) return 0; if (p != c) for (int j = 0; j < 8; j++) { float t = a[p][j]; a[p][j] = a[c][j]; a[c][j] = t; }
        float iv = 1.0f / a[c][c]; for (int j = 0; j < 8; j++) a[c][j] *= iv;
        for (int r = 0; r < 4; r++) if (r != c) { float k = a[r][c]; if (k != 0) for (int j = 0; j < 8; j++) a[r][j] -= k * a[c][j]; } }
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) o[i * 4 + j] = a[i][j + 4]; return 1; }
static int vp_slot(float *C) {   /* first 4 constant rows that project eye + 10 x forward to the centre at w ~ 10 */
    static int cached = -1; float P[4], Q[4];
    for (int k = 0; k < 3; k++) { P[k] = g_eye_ours[k] - g_cb[k] * 10.0f; Q[k] = P[k] + g_cr[k] * 2.0f; } P[3] = Q[3] = 1;
    if (cached >= 0) { float we = 0, wp = 0; for (int k = 0; k < 4; k++) { float e = k < 3 ? g_eye_ours[k] : 1.0f; we += C[(cached + 3) * 4 + k] * e; wp += C[(cached + 3) * 4 + k] * P[k]; }
        if (we > -0.6f && we < 0.6f && wp > 7 && wp < 13) return cached; }   /* known rows: accept while the camera turns */
    for (int pass = 0; pass < 2; pass++) for (int s = pass ? 0 : (cached < 0 ? 0 : cached); s <= (pass ? 188 : (cached < 0 ? -1 : cached)); s++) {
        float c[4], d[4]; for (int r = 0; r < 4; r++) { c[r] = 0; d[r] = 0; for (int k = 0; k < 4; k++) { c[r] += C[(s + r) * 4 + k] * P[k]; d[r] += C[(s + r) * 4 + k] * Q[k]; } }
        if (c[3] > 8 && c[3] < 12 && c[0] / c[3] < 0.03f && c[0] / c[3] > -0.03f && c[1] / c[3] < 0.03f && c[1] / c[3] > -0.03f && d[0] / d[3] > 0.02f) { cached = s; return s; } }
    return -1; }
static int vp_matches(const float *M) {   /* does view-projection M still belong to our camera: eye + 10 x forward at the centre, w ~ 10 */
    float P[4] = {g_eye_ours[0] - g_cb[0] * 10.0f, g_eye_ours[1] - g_cb[1] * 10.0f, g_eye_ours[2] - g_cb[2] * 10.0f, 1.0f}, c[4];
    for (int r = 0; r < 4; r++) { c[r] = 0; for (int k = 0; k < 4; k++) c[r] += M[r * 4 + k] * P[k]; }
    return c[3] > 8 && c[3] < 12 && c[0] / c[3] < 0.05f && c[0] / c[3] > -0.05f && c[1] / c[3] < 0.05f && c[1] / c[3] > -0.05f; }
/* Milestone 97: the camera's projection, caught whenever the game uploads its view-projection (render.c calls this for every 4 rows
   just written): rows that put our camera's point 10 ahead at the centre (w ~ 10) and a point to its right to the right are the
   view-projection; Proj = VP x inverse(our view). Shots then use Proj x our view at that moment (the constants at the time of a
   shot are usually another pass's: a fast-firing minigun found them almost never in E01). */
static float g_projB[2][16]; static volatile u32 g_proj_t, g_proj_i;   /* double-buffered: a shot never reads one half written */
#define g_projM g_projB[g_proj_i & 1]
float g_hip_p11 = 1.732f;   /* set from the caught projection (vp_watch); 60 degrees until then */
static void our_view(float *V) { const float *ax[3] = {g_cr, g_cu, g_cb}; for (int r = 0; r < 3; r++) { for (int k = 0; k < 3; k++) V[r * 4 + k] = ax[r][k]; V[r * 4 + 3] = -(ax[r][0] * g_eye_ours[0] + ax[r][1] * g_eye_ours[1] + ax[r][2] * g_eye_ours[2]); } V[12] = V[13] = V[14] = 0; V[15] = 1; }
void vp_watch(const float *M) {
    extern u32 g_mouse_on; if (!g_mouse_on) return;
    float P[4], Q[4], c[4], d[4]; for (int k = 0; k < 3; k++) { P[k] = g_eye_ours[k] - g_cb[k] * 10.0f; Q[k] = P[k] + g_cr[k] * 2.0f; } P[3] = Q[3] = 1;
    for (int r = 0; r < 4; r++) { c[r] = 0; d[r] = 0; for (int k = 0; k < 4; k++) { c[r] += M[r * 4 + k] * P[k]; d[r] += M[r * 4 + k] * Q[k]; } }
    /* tight: the camera's own view-projection puts the point exactly there; an object's (world x view x projection) only nearly */
    if (!(c[3] > 9.9f && c[3] < 10.1f && c[0] / c[3] < 0.004f && c[0] / c[3] > -0.004f && c[1] / c[3] < 0.004f && c[1] / c[3] > -0.004f && d[3] > 9.5f && d[3] < 10.5f && d[0] / d[3] > 0.02f)) return;
    float V[16], iV[16]; our_view(V); if (!inv4(V, iV)) return;
    u32 nb = (g_proj_i + 1) & 1; float *pm = g_projB[nb];
    for (int r = 0; r < 4; r++) for (int cc = 0; cc < 4; cc++) { float a = 0; for (int k = 0; k < 4; k++) a += M[r * 4 + k] * iV[k * 4 + cc]; pm[r * 4 + cc] = a; }
    g_proj_i = nb; g_proj_t = GetTickCount() | 1;
    { float p11 = pm[5] < 0 ? -pm[5] : pm[5]; if (!scoped() && p11 > 0.5f && p11 < 5.0f) g_hip_p11 = p11; }   /* the unzoomed view's 1 / tan(half the vertical field of view) (scope lift) */
    {   /* probe: the projection's field of view over time (the view seemed to pull back after sprinting): P[0][0], P[1][1] and the
           camera object's floats that look like an angle (0.2 .. 3 rad) or a zoom, logged when P[1][1] changes by 2% */
        extern u8 *g_cam_obj; extern u32 g_sprinting; static float lp; static u32 n; float p11 = pm[5] < 0 ? -pm[5] : pm[5];
        if (n < 400 && (lp == 0 || p11 > lp * 1.02f || p11 < lp * 0.98f)) { n++; lp = p11; out("  [fov] P00 "); fo(pm[0]); out("P11 "); fo(pm[5]); out("sprint "); dec(g_sprinting);
            if (g_cam_obj && readable(g_cam_obj, 0x400)) { out(" cam"); for (u32 o = 0; o < 0x400; o += 4) { float f = *(float *)(g_cam_obj + o); if (f > 0.2f && f < 3.2f) { out(" +"); hex(o); out("="); fo(f); } } }
            out("\r\n"); } } }
/* Milestone 102: camera collision through the viewer.
   cam_probe_send: every 3D vertex the game draws comes out of its vertex program as o0 = screen position (x, y in pixels of
   the 640x480 frame, y down) and w = depth along the camera (the projection caught by vp_watch, P = M x inverse(our view)).
   The viewer forms in = (gl_x * w, gl_y * w, w, 1) from it (gl_x, gl_y: the frame's NDC, gl_y up); this matrix takes that
   back to the world (view = A in, world = inverse(V) view) and on into the probe's clip space (a GL camera at the pivot,
   looking at where the camera wants to be, 10 degrees wide). RING pad: [60] sequence (odd while written), [61] on,
   [62] near, [63] far, [64..79] the matrix (row-major), [80] the distance the viewer found, [81] its counter. */
static float sqrt_(float x);
static void mul4(const float *a, const float *b, float *o) { for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) { float s = 0; for (int k = 0; k < 4; k++) s += a[r * 4 + k] * b[k * 4 + c]; o[r * 4 + c] = s; } }
#define PROBE_TAN 0.0875f   /* tan(5 degrees): half the probe's view */
#define PROBE_NEAR 0.7f     /* the pivot sits inside the player's own body (and gun) */
void cam_probe_send(const float *st, const float *eye_want) {
    u32 *pd = gpu_pad(); if (!pd) return;
    static u32 off = 2; if (off == 2) off = fattr_cached("nocamcollide.txt") != 0xFFFFFFFF;
    if (off || !g_proj_t) { pd[61] = 0; return; }
    const float *P = g_projB[g_proj_i & 1]; float P00 = P[0], P11 = P[5], P02 = P[2], P12 = P[6], P32 = P[14], P33 = P[15];
    if (P00 > -1e-4f && P00 < 1e-4f) return; if (P11 > -1e-4f && P11 < 1e-4f) return; if (P32 > -1e-4f && P32 < 1e-4f) return;
    float A[16] = {1.0f / P00, 0, -(P02 / P00) / P32, (P02 / P00) * P33 / P32,
                   0, -1.0f / P11, -(P12 / P11) / P32, (P12 / P11) * P33 / P32,
                   0, 0, 1.0f / P32, -P33 / P32,
                   0, 0, 0, 1};
    /* (y: gl_y = -m_y, the frame's rows run down: m_y w = -in.y, so y_view = (-in.y - P12 z) / P11) */
    float V[16], iV[16]; our_view(V); if (!inv4(V, iV)) return;
    float f[3] = {eye_want[0] - st[0], eye_want[1] - st[1], eye_want[2] - st[2]}, L = sqrt_(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]); if (L < 0.5f) { pd[61] = 0; return; }
    for (int k = 0; k < 3; k++) f[k] /= L;
    float up[3] = {0, 1, 0}; if (f[1] > 0.95f || f[1] < -0.95f) { up[0] = 1; up[1] = 0; }
    float s[3] = {f[1] * up[2] - f[2] * up[1], f[2] * up[0] - f[0] * up[2], f[0] * up[1] - f[1] * up[0]}, sl = sqrt_(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]); for (int k = 0; k < 3; k++) s[k] /= sl;
    float u[3] = {s[1] * f[2] - s[2] * f[1], s[2] * f[0] - s[0] * f[2], s[0] * f[1] - s[1] * f[0]};
    float Vp[16] = {s[0], s[1], s[2], -(s[0] * st[0] + s[1] * st[1] + s[2] * st[2]),
                    u[0], u[1], u[2], -(u[0] * st[0] + u[1] * st[1] + u[2] * st[2]),
                    -f[0], -f[1], -f[2], f[0] * st[0] + f[1] * st[1] + f[2] * st[2],
                    0, 0, 0, 1};
    float n = PROBE_NEAR, fa = L + 0.6f, t = 1.0f / PROBE_TAN;
    float Pp[16] = {t, 0, 0, 0,  0, t, 0, 0,  0, 0, -(fa + n) / (fa - n), -2.0f * fa * n / (fa - n),  0, 0, -1, 0};
    float T1[16], T2[16], M[16]; mul4(Pp, Vp, T1); mul4(T1, iV, T2); mul4(T2, A, M);
    u32 sq = pd[60] | 1; pd[60] = sq; __sync_synchronize();
    for (int k = 0; k < 16; k++) pd[64 + k] = *(u32 *)&M[k];
    pd[62] = *(u32 *)&n; pd[63] = *(u32 *)&fa; pd[61] = 1;
    __sync_synchronize(); pd[60] = sq + 1; }
void cam_collide(const float *st, float *eye, float dt) {
    static u32 off = 2; if (off == 2) off = fattr_cached("nocamcollide.txt") != 0xFFFFFFFF; if (off) return;
    if (lock_mode() && fattr_cached("specialnocollide.txt") != 0xFFFFFFFF) return;   /* opt-in: skipping collision in a special made it shake */   /* only during Flint's lock-on: skipping it in every special made the specials shake (found by testing) */   /* every special (the probe pulled the camera in and out: shake) */   /* from the White press (before the energy drops the probe pulled the camera in and out: shake at a lock's start) */   /* the centred camera's probe hit the character itself: the camera jumped (shake) */
    u32 *pd = gpu_pad(); if (!pd) return;
    float dv[3] = {eye[0] - st[0], eye[1] - st[1], eye[2] - st[2]}, L = sqrt_(dv[0] * dv[0] + dv[1] * dv[1] + dv[2] * dv[2]); if (L < 0.5f) return;
    static u32 lastc, lastt; static float wall = 1e9f; u32 now = GetTickCount();
    if (pd[81] != lastc) { lastc = pd[81]; lastt = now; wall = *(float *)&pd[80]; }    float want = L; if (now - lastt < 400 && wall < L + 0.3f) { want = wall - 0.3f; if (want < 0.45f) want = 0.45f; if (want > L) want = L; }   /* a fresh measurement: stop 0.3 m in front of the surface */
    static float cur = -1; if (cur < 0 || want < cur) cur = want; else { float e = dt * 3.0f; if (e > 1) e = 1; cur += (want - cur) * e; }   /* in at once, out gently */
    if (cur > L) cur = L;
    for (int k = 0; k < 3; k++) eye[k] = st[k] + dv[k] / L * cur;
    { static u32 tl, nl; if (nl < 200 && cur < L - 0.05f && now - tl > 500) { tl = now; nl++; out("  [camcol] wall at "); fo(wall); out("camera at "); fo(cur); out("of "); fo(L); out("\r\n"); } } }
static u32 g_rng = 12345; static float frand(void) { g_rng = g_rng * 1664525u + 1013904223u; return (float)(g_rng >> 8) / 16777216.0f; }
static float sqrt_(float x) { float r; __asm__("fsqrt" : "=t"(r) : "0"(x)); return r; }
static float sin_(float x) { float r; __asm__("fsin" : "=t"(r) : "0"(x)); return r; }
static float cos_(float x) { float r; __asm__("fcos" : "=t"(r) : "0"(x)); return r; }
/* the world point under the over-the-shoulder reticle (320, 190): the viewer's depth there (pad[50]) unprojected with the caught
   projection x our view. 0 when there is none (sky, no projection yet) */
int screen_world(float sy, float *T);
int reticle_world(float *T) { return screen_world(190.0f, T); }
int screen_world(float sy, float *T) {   /* the world point under (320, sy) of 640x480: the depth sample (pad[50], taken at pad[52], pad[53]) */
    u32 *pd = gpu_pad(); if (!pd || !pd[51] || pd[53] != (u32)sy || !g_proj_t || (s32)(GetTickCount() - g_proj_t) > 30000) return 0;
    float V[16], VP[16], IV[16]; our_view(V); const float *pj = g_projB[g_proj_i & 1];
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) { float a = 0; for (int k = 0; k < 4; k++) a += pj[r * 4 + k] * V[k * 4 + c]; VP[r * 4 + c] = a; }
    if (!vp_matches(VP) || !inv4(VP, IV)) return 0;
    u32 dbits = pd[50]; float d01 = *(float *)&dbits; if (!(d01 > 0) || d01 > 0.99999f) return 0;
    float sc[4] = {0.0f, (240.0f - sy) / 240.0f, d01, 1.0f}, X[4];
    for (int r = 0; r < 4; r++) { X[r] = 0; for (int k = 0; k < 4; k++) X[r] += IV[r * 4 + k] * sc[k]; }
    if (X[3] == 0) return 0; for (int k = 0; k < 3; k++) T[k] = X[k] / X[3]; return 1; }
float g_xh[3]; u32 g_xh_t;   /* her special: the crosshair point of the burst, in our camera's axes (right, up, back) from the eye */
static int flint_gameaim(void) { return lock_mode() && fattr_cached("flintouraim.txt") == 0xFFFFFFFF; }   /* Dec 6: in Flint's special the game aims her shots, on our shoulder camera too (with the game's camera she hit every shot); flintouraim.txt = ours */
void aim_fix(u8 *w, float *pos, float *dir) {
    extern u32 g_ourcam; if (g_online || !g_ourcam || flint_gameaim()) return;   /* the game's camera: the game's own aiming */
    u8 *own = w ? *(u8 **)(w + 8) : 0;
    { static u32 nd; if (nd < 2) { nd++; out("  [aimdiag] weapon "); hex((u32)w); out(" owner "); hex((u32)own); out(" player "); hex((u32)g_player_char); out(" mouse "); dec(g_mouse_on); u32 *pp = gpu_pad(); out(" depth reads "); dec(pp ? pp[51] : 0);
            if (w) for (u32 o = 0; o < 0x400; o += 4) if (*(u32 *)(w + o) == (u32)g_player_char) { out(" w+"); hex(o); }
            if (own) for (u32 o = 0; o < 0x1000; o += 4) if (*(u32 *)(own + o) == (u32)g_player_char) { out(" own+"); hex(o); }
            if (g_player_char) for (u32 o = 0; o < 0x1000; o += 4) { u32 v = *(u32 *)((u8 *)g_player_char + o); if (v == (u32)own) { out(" player+"); hex(o); out("=own"); } if (v == (u32)w) { out(" player+"); hex(o); out("=weapon"); } }
            out("\r\n"); } }
    /* Milestone 92: the shooter is [[[weapon +0x1B0] +8] +0x1D4] (as Weapon_SpawnProjectile finds it). The old test (weapon +8 ==
       character +8) matched every character's shots: +8 is shared, so the AI's shots were re-aimed at the player's reticle. */
    u8 *shooter = 0; { u32 a = w && readable(w + 0x1B0, 4) ? *(u32 *)(w + 0x1B0) : 0; if (a > 0x10000 && a < 0x7FFE0000u && readable((void *)(a + 8), 4)) { u32 b = *(u32 *)(a + 8);
        if (b > 0x10000 && b < 0x7FFE0000u && readable((void *)(b + 0x1D4), 4)) shooter = *(u8 **)(b + 0x1D4); } }
    {   /* logged when the shooter / player pair changes (Milestone 97: after a death the shots went astray; the old log stopped at 12) */
        static u32 ls, lp, nl; if (((u32)shooter != ls || (u32)g_player_char != lp) && nl < 200) { nl++; ls = (u32)shooter; lp = (u32)g_player_char;
            out("  [shooter] weapon "); hex((u32)w); out(" +8 "); hex((u32)own); out(" shooter "); hex((u32)shooter); out(" player "); hex((u32)g_player_char); out(shooter == (u8 *)g_player_char ? " = PLAYER\r\n" : "\r\n"); } }
    if (!shooter || shooter != (u8 *)g_player_char) return;
    { extern u8 *g_pweapon; g_pweapon = w; }
    {   /* probe (Milestone 97): which character field holds the weapon in use: offsets (0..0x1000) holding the firing weapon; the
           candidates are narrowed (kept only if they matched every weapon fired so far) and logged when the weapon changes */
        static u32 cand[64], nc = 0xFFFFFFFF, lastw; u8 *ch = (u8 *)g_player_char;
        if ((u32)w != lastw && readable(ch, 0x1000)) { lastw = (u32)w;
            if (nc == 0xFFFFFFFF) { nc = 0; for (u32 o = 0; o < 0x1000 && nc < 64; o += 4) if (*(u32 *)(ch + o) == (u32)w) cand[nc++] = o; }
            else { u32 m = 0; for (u32 i = 0; i < nc; i++) if (*(u32 *)(ch + cand[i]) == (u32)w) cand[m++] = cand[i]; nc = m; }
            out("  [curweapon] fired "); hex((u32)w); out(", character fields holding it:"); for (u32 i = 0; i < nc; i++) { out(" +"); hex(cand[i]); } out("\r\n"); } }
    static u32 camtest = 2; if (camtest == 2) camtest = fattr_cached("camtest.txt") != 0xFFFFFFFF;
    if (!g_mouse_on && !camtest) return;
    static u32 off, tl; { u32 t = GetTickCount(); if (t - tl > 1000) { tl = t; off = fattr_cached("noaimfix.txt") != 0xFFFFFFFF; } } { int sp = lock_mode(), lk = locked_now(); static u32 ns; if (sp && ns++ < 3000) { out("  [specialshot] lock "); dec(lk); out(lk ? " -> the game aims" : " -> crosshair aim"); out("\r\n"); }
      if (off) return;
      /* Nov 23: the special shot path only with a REAL lock (the game's locked character, or one within the last second). In a special
         without one it searched the targeting object for any character and found the player's own squad-mate (shots steered 36 degrees
         off at a teammate 5 m away: "missing half my shots"); now such shots use the crosshair aim below. oldspecialaim.txt = old way. */
      if (sp && fattr_cached("realspecialaim.txt") != 0xFFFFFFFF) {   /* OPT-IN since the squad-mate fix below: it also cut Flint's lock-on aim */ u8 *lock_target(void); static u32 real_t; u32 nw0 = GetTickCount();
          if (lock_target() || locked_now()) real_t = nw0 | 1;
          if (!real_t || nw0 - real_t > 1000) sp = 0; }
      /* (zoomed in: re-aimed at the screen centre, the scope's crosshair - see g_scoped) */
      if (sp && fattr_cached("oldspecialshots.txt") == 0xFFFFFFFF) {   /* her special: the reticle is hidden (the lock box instead); the viewer now draws ours (pad[58]). A shot with the loader's lock on a target (mouse still 0.4 s) goes at it below; every other one to the crosshair with the usual hip / aim spread. Log: the game's direction against the screen centre */
          static u32 nl; extern float g_cb[3], atan2_ext(float, float); if (nl++ < 4000) { float F[3] = {-g_cb[0], -g_cb[1], -g_cb[2]}, c = dir[0] * F[0] + dir[1] * F[1] + dir[2] * F[2]; if (c > 1) c = 1; if (c < -1) c = -1;
              float hy = atan2_ext(dir[0], dir[2]) - atan2_ext(F[0], F[2]); while (hy > 3.14159f) hy -= 6.28318f; while (hy < -3.14159f) hy += 6.28318f;
              out("  [specialaim] shot vs crosshair: mrad "); dec((u32)(atan2_ext(sqrt_(1 - c * c), c) * 1000)); out(" sideways mrad "); { s32 v = (s32)(hy * 1000); if (v < 0) { out("-"); v = -v; } dec((u32)v); }
              out(" locked "); dec((u32)locked_now()); out(" mouse moving "); dec((u32)mouse_turning()); out(" target "); hex((u32)lock_target()); out("\r\n"); }
          if (!box_target()) sp = 0; }
      if (sp) {   /* during a special (Flint's auto-lock): aim from the muzzle at the locked character's chest (the game's own aim missed
                     at long range); no locked character: the game aims. nolockaim.txt = always the game's aim */
          int aimed = 0;   /* no target found -> the game's aim (Flint's special hits through it; crosshair aim made her miss). specialcrosshair.txt = crosshair aim */
          u8 *t = 0; u32 ty = 0;   /* the target the game has locked (targeting object +0x5D0) first: the last character the lock-on check saw changed
                                      between nearby enemies every frame (shots jumped between them) */
          { u8 *q = box_target(); if (!q) q = shot_target(); if (q) { t = q; ty = 3; } }
          if (ty != 3 && readable(w + 0x360, 4)) { u8 *q = *(u8 **)(w + 0x360); for (u32 i = 0; i < g_en_n; i++) if (g_en[i] == q && alive_(q)) { t = q; ty = 3; } }   /* the game's own target for this gun (weapon +0x360) */
          int newen = fattr_cached("oldenemies.txt") == 0xFFFFFFFF;   /* Dec 2: no visible enemy = the game's own aim, not the last target or a stray character */
          if (ty != 3 && !newen) { t = (u8 *)g_lock_t; if (locked_now() && t && readable(t, 0x10)) { u8 *k = *(u8 **)(t + 0xC); if (k && readable(k, 8)) ty = *(u32 *)(k + 4); } }
          if (ty != 3 && !newen) { u8 *r2 = (u8 *)g_rt; u32 ty2 = 0; if (r2 && readable(r2, 0x10)) { u8 *k = *(u8 **)(r2 + 0xC); if (k && readable(k, 8)) ty2 = *(u32 *)(k + 4); }
              { static u32 nr; if (nr++ < 40) { out("  [lockshot] reticle object "); hex((u32)r2); out(" type "); dec(ty2); out("\r\n"); } }
              if (ty2 == 3) { t = r2; ty = 3; }   /* the reticle's object (aim_reticle_keep) when it is a character */
              else if (ty2 == 16 && readable(r2, 0x800) && fattr_cached("nolockscan.txt") == 0xFFFFFFFF) {   /* the targeting object (type 16): the locked character is one of its fields. Nov 23: only characters the game offered as lock-on candidates (enemies) - the first character field was the player's squad-mate */
                  for (u32 o = 0; o < 0x800; o += 4) { u8 *q = *(u8 **)(r2 + o); if (!char_is(q)) continue;
                      { int isc = 0; u32 nc = GetTickCount(); for (int ci = 0; ci < 16; ci++) if (g_cand[ci] == q && nc - g_cand_t[ci] < 4000) isc = 1; if (!isc && fattr_cached("lockscanall.txt") == 0xFFFFFFFF) continue; }
                      u8 *k = *(u8 **)(q + 0xC); if (!k || !readable(k, 8) || *(u32 *)(k + 4) != 3) continue;
                      { static u32 nf; if (nf++ < 20) { out("  [lockshot] targeting object +"); hex(o); out(" -> character "); hex((u32)q); out("\r\n"); } }
                      t = q; ty = 3; break; } } }
          {   /* a shot in a gap of the lock (before it catches, or when it drops for a moment) goes at the last locked character, up to 1 s */
              static u8 *lt9; static u32 lt9_t; u32 n9 = GetTickCount(); if (ty == 3 && char_is(t)) { lt9 = t; lt9_t = n9; } else if (!newen && lt9 && n9 - lt9_t < 1000 && char_is(lt9)) { t = lt9; ty = 3; } }
          { static u32 nq; if (nq++ < 3000) { out("  [lockshot] locked "); dec(locked_now()); out(" target "); hex((u32)t); out(" type "); dec(ty); out("\r\n"); } }
          if (ty == 3 && char_is(t) && fattr_cached("nolockaim.txt") == 0xFFFFFFFF) { aimed = 1;
              float *x = ((float *(__thiscall *)(void *))(*(u32 **)t)[0x40 / 4])(t); extern int g_aim_part; static const float ap[5][2] = {{0.25f, 0.0f}, {0.75f, 0.0f}, {0.0f, 0.0f}, {0.35f, -0.3f}, {0.35f, 0.3f}};   /* chest, head, hips, left, right */
              float sxp = -(x[11] - pos[2]), szp = x[9] - pos[0], slp = sqrt_(sxp * sxp + szp * szp); if (slp > 1e-3f) { sxp /= slp; szp /= slp; }
              float T[3] = {x[9] + sxp * ap[g_aim_part][1], x[10] + ap[g_aim_part][0], x[11] + szp * ap[g_aim_part][1]};   /* the character's position is at the hips (0.7 m below the muzzle): +0.35 = chest (+1.1 went over the head) */
              float v[3] = {T[0] - pos[0], T[1] - pos[1], T[2] - pos[2]}, l = sqrt_(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
              if (l > 0.5f) { float od[3] = {dir[0], dir[1], dir[2]};
                  { static u32 nd; if (nd++ < 40) { float dt = (od[0] * v[0] + od[1] * v[1] + od[2] * v[2]) / l; out("  [lockshot] target dist x10 "); dec((u32)(l * 10)); out(" game-vs-ours cos x1000 "); dec((u32)(dt * 1000 + 1000)); out(" (1000+)"); out(" target y-muzzle y x100 "); dec((u32)((x[10] - pos[1]) * 100 + 10000)); out(" (10000+)\r\n"); } }
                  int bodyc = 0; { int body_center(u8 *, float *); float Bc[3]; if (fattr_cached("nobodyaim.txt") == 0xFFFFFFFF && body_center(t, Bc)) { for (int k2 = 0; k2 < 3; k2++) { T[k2] = Bc[k2]; v[k2] = T[k2] - pos[k2]; } l = sqrt_(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); bodyc = 1; } }   /* the body's middle */
                  if (!bodyc)                   {   /* the game's own lock aim knows each character's shape (tall / floating ones were shot over at a fixed height): when it
                         already points at the target (within ~6 degrees) the shot keeps that direction, at the target's distance */
                      float cs = (od[0] * v[0] + od[1] * v[1] + od[2] * v[2]) / l; if (cs > 0.9945f && fattr_cached("fixedaimheight.txt") == 0xFFFFFFFF) { for (int k2 = 0; k2 < 3; k2++) { v[k2] = od[k2] * l; T[k2] = pos[k2] + v[k2]; } } }
                  for (int k2 = 0; k2 < 3; k2++) dir[k2] = v[k2] / l;
                  { extern float g_zT[3], g_zM0[3]; extern u32 g_zT_t; extern float *g_zsd; for (int k2 = 0; k2 < 3; k2++) { g_zT[k2] = T[k2]; g_zM0[k2] = pos[k2]; } g_zT_t = GetTickCount() | 1; { extern u8 *g_zT_char; extern u32 g_zT_char_t; g_zT_char = t; g_zT_char_t = g_zT_t; }   /* the hit ray (bray_wrap) is steered at the chest too */
                    g_zsd = 0; for (int ix = 0; ix < 4; ix++) { float *sd = (float *)(w + 0x25C + ix * 12); if (readable(sd, 12) && sd[0] == od[0] && sd[1] == od[1] && sd[2] == od[2]) { g_zsd = sd; break; } } }
                  for (int ix = 0; ix < 4; ix++) { float *sd = (float *)(w + 0x25C + ix * 12); if (readable(sd, 12) && sd[0] == od[0] && sd[1] == od[1] && sd[2] == od[2]) { sd[0] = dir[0]; sd[1] = dir[1]; sd[2] = dir[2]; break; } } } }
          if (aimed || fattr_cached("specialcrosshair.txt") == 0xFFFFFFFF) return; } }
    if (scoped() && !special_steady() && fattr_cached("gamescope.txt") != 0xFFFFFFFF) return;
    if (scoped() && !lock_mode() && fattr_cached("scopedepthaim.txt") == 0xFFFFFFFF) {   /* zoomed (our camera): the bullet starts on the
            crosshair's own line beside the gun and flies along it - exact at any distance, no depth reading (aiming at the depth point
            from the gun, 19 cm off the line, landed above). scopedepthaim.txt = the depth re-aim */
        float F[3] = {-g_cb[0], -g_cb[1], -g_cb[2]}, m[3] = {pos[0] - g_eye_ours[0], pos[1] - g_eye_ours[1], pos[2] - g_eye_ours[2]}, t = m[0] * F[0] + m[1] * F[1] + m[2] * F[2];
        if (t > 0.1f && t < 5.0f) { float od[3] = {dir[0], dir[1], dir[2]}, M0[3] = {pos[0], pos[1], pos[2]};
            for (int q = 0; q < 3; q++) { pos[q] = g_eye_ours[q] + F[q] * t; dir[q] = F[q]; }
            /* the trail is drawn from the gun (24 cm off the line) along the weapon's stored direction: aimed at where the shot lands (the
               crosshair's point: depth there, else 150 m out) so it meets the crosshair instead of running parallel, low and left */
            float TD[3]; { int screen_world(float sy, float *T); float Tp[3], L = 100.0f; if (0 && screen_world(240.0f, Tp)) {   /* a fixed 100 m: the depth reading swung the shots (near and far readings) */ float e[3] = {Tp[0] - g_eye_ours[0], Tp[1] - g_eye_ours[1], Tp[2] - g_eye_ours[2]}; float dd = e[0] * F[0] + e[1] * F[1] + e[2] * F[2]; if (dd > 2.0f && dd < 400.0f) L = dd; }
                for (int q = 0; q < 3; q++) { TD[q] = g_eye_ours[q] + F[q] * L - M0[q]; g_zT[q] = g_eye_ours[q] + F[q] * L; } g_zT_t = GetTickCount() | 1; float tl = sqrt_(TD[0] * TD[0] + TD[1] * TD[1] + TD[2] * TD[2]); for (int q = 0; q < 3; q++) TD[q] /= tl; }
            for (int q = 0; q < 3; q++) { pos[q] = M0[q]; dir[q] = TD[q]; g_zM0[q] = M0[q]; } g_zsd = 0;
            for (int ix = 0; ix < 4; ix++) { float *sd = (float *)(w + 0x25C + ix * 12); if (readable(sd, 12) && sd[0] == od[0] && sd[1] == od[1] && sd[2] == od[2]) { g_zsd = sd; break; } }
            { static u32 nl; if (nl++ < 24) { out("  [scopeshot] pos "); fo(M0[0]); fo(M0[1]); fo(M0[2]); out("dir "); fo(TD[0]); fo(TD[1]); fo(TD[2]); out("muzzles"); for (int ix = 0; ix < 4; ix++) { float *mz = (float *)(w + 0x22C + ix * 12); if (readable(mz, 12)) { out(" |"); fo(mz[0]); fo(mz[1]); fo(mz[2]); } } out("\r\n"); } }   /* the game ignores a moved start (the hole was 45 px left): the bullet goes from the gun at the crosshair's point, like the trail */
            for (int ix = 0; ix < 4; ix++) { float *sd = (float *)(w + 0x25C + ix * 12); if (readable(sd, 12) && sd[0] == od[0] && sd[1] == od[1] && sd[2] == od[2]) { sd[0] = TD[0]; sd[1] = TD[1]; sd[2] = TD[2]; break; } }
            static u32 nl; if (nl++ < 20) { out("  [scopeshot] on the crosshair line, moved mm "); fo(m[0] - F[0] * t); fo(m[1] - F[1] * t); fo(m[2] - F[2] * t); out("\r\n"); } return; } }   /* only with the game's scope camera (opt-in); on our camera zoomed shots are re-aimed at the crosshair's point like hip shots (they flew parallel from the gun, above the eye: high) */   /* zoomed in: the game's scope camera, the game's aim */
    u32 *pd = gpu_pad(); if (!pd || !pd[51]) return;
    float *C = render_consts(); int s = vp_slot(C);
    static float lastVP[16]; static int have; static u32 vp_t; float VP[16], IV[16]; u32 tnow = GetTickCount();
    static u32 st_ok, st_old, st_none, st_t; if (tnow - st_t > 2000 && (st_ok + st_old + st_none)) { st_t = tnow; out("  [aim] shots re-aimed by search "); dec(st_ok); out(", with the caught projection "); dec(st_old); out(", left to the game (none found) "); dec(st_none); out("\r\n"); st_ok = st_old = st_none = 0; }
    /* Milestone 97: when the rows are found, their projection part (Proj = VP x inverse(our view then)) is kept; when they are not
       (a fast-firing minigun often catches the constants of another draw), VP = Proj x our view now: right while turning and after a death */
    float V[16]; our_view(V);
    int scope_vp = 0;
    if (scoped() && C && fattr_cached("scopeslots.txt") != 0xFFFFFFFF) {   /* test only: slots 10-13 were not the scope's view (shots ~60 degrees off) */   /* zoomed in: the game draws from its own scope camera; its view-projection
        is in the vertex shader constants (slots 10-13) - our camera's did not match the scope's picture (shots low and left) */
        for (int k = 0; k < 16; k++) VP[k] = C[40 + k]; scope_vp = 1; static u32 ns; if (ns++ < 5) out("  [aim] scoped: the scope camera's view-projection (slots 10-13)\r\n"); }
    if (!scope_vp) {
    if (g_proj_t && (s32)(tnow - g_proj_t) < 30000) {   /* signed: it may have been caught just after tnow was read */   /* the projection caught at upload x our view now (the projection itself rarely changes) */
        const float *pj = g_projB[g_proj_i & 1];
        for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) { float a = 0; for (int k = 0; k < 4; k++) a += pj[r * 4 + k] * V[k * 4 + c]; VP[r * 4 + c] = a; }
        if (!vp_matches(VP)) { st_none++;   /* why (Milestone 97 probe): the forward point's screen offset and depth */
            static u32 nb; if (nb++ < 30) { float P[4] = {g_eye_ours[0] - g_cb[0] * 10.0f, g_eye_ours[1] - g_cb[1] * 10.0f, g_eye_ours[2] - g_cb[2] * 10.0f, 1.0f}, c[4];
                for (int r = 0; r < 4; r++) { c[r] = 0; for (int k = 0; k < 4; k++) c[r] += VP[r * 4 + k] * P[k]; }
                out("  [aim] check failed: x "); fo(c[3] != 0 ? c[0] / c[3] : 99); out("y "); fo(c[3] != 0 ? c[1] / c[3] : 99); out("w "); fo(c[3]); out("age ms "); dec(tnow - g_proj_t); out("\r\n"); }
            return; } st_old++; }
    else if (s < 0) { static u32 ns; if (g_proj_t && ns++ < 10) { out("  [aim] caught projection too old: "); dec(tnow - g_proj_t); out(" ms\r\n"); } st_none++; return; }
    else if (s >= 0) { for (int k = 0; k < 16; k++) lastVP[k] = VP[k] = C[s * 4 + k]; have = 1; vp_t = tnow; st_ok++; }
    else { st_none++; return; }
    }
    if (!inv4(VP, IV)) return;
    u32 dbits = pd[50]; float d01 = *(float *)&dbits; if (!(d01 > 0) || d01 > 1) d01 = 1;
    if (d01 > 0.99999f) d01 = 0.99999f;
    /* spread: radius in pixels (640x480), hip fire wide, aiming tight */
    float rad = 18.0f * (1.0f - g_aim_t) + 1.2f * g_aim_t; if (scoped()) rad = 1.2f;   /* zoomed: tight (zooming with the zoom key alone counted as hip fire) */   /* the hip-fire reticle (scale 1.25) has a ring radius of ~20 px */
    {   /* Milestone 96: shotguns keep the hip-fire spread when aiming (user). A weapon type that fires several rays in the same
           millisecond (pellets) is remembered as multi-pellet. */
        static u32 lw_, lt_, multi[16], nm; u32 now = GetTickCount(); u32 ty = readable(w + 0x228, 4) ? *(u32 *)(w + 0x228) : 0;
        if ((u32)w == lw_ && now == lt_ && ty) { int k = 0; while (k < (int)nm && multi[k] != ty) k++; if (k == (int)nm && nm < 16) { multi[nm++] = ty; out("  [aim] multi-pellet weapon type "); hex(ty); out(": hip spread when aiming\r\n"); } }
        lw_ = (u32)w; lt_ = now;
        for (u32 k = 0; k < nm; k++) if (multi[k] == ty) rad = 18.0f; }
    float a = frand() * 6.2831853f, rr = rad * sqrt_(frand());
    float ry = scoped() ? 240.0f : 190.0f;   /* the scope's crosshair is the screen centre; the over-the-shoulder reticle sits at y 190 */
    float px = 320.0f + rr * cos_(a), py = ry + rr * sin_(a);
    if (scoped()) { static u32 nz; if (nz++ < 40) { out("  [scopeshot] offset px x100 "); fo((px - 320.0f) / 1000.0f * 100.0f); fo((py - 240.0f) / 1000.0f * 100.0f); out(" depth "); fo(d01); out("\r\n"); } }
    float sc[4] = {(px - 320.0f) / 320.0f, (240.0f - py) / 240.0f, d01, 1.0f}, X[4];
    for (int r = 0; r < 4; r++) { X[r] = 0; for (int k = 0; k < 4; k++) X[r] += IV[r * 4 + k] * sc[k]; }
    if (X[3] == 0) return; float T[3] = {X[0] / X[3], X[1] / X[3], X[2] / X[3]};
    float v[3] = {T[0] - pos[0], T[1] - pos[1], T[2] - pos[2]}, l = sqrt_(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l < 0.01f) return;
    float od[3] = {dir[0], dir[1], dir[2]};
    for (int k = 0; k < 3; k++) dir[k] = v[k] / l;
    if (lock_mode()) { extern float g_cu[3]; float e[3] = {T[0] - g_eye_ours[0], T[1] - g_eye_ours[1], T[2] - g_eye_ours[2]}; g_xh[0] = e[0] * g_cr[0] + e[1] * g_cr[1] + e[2] * g_cr[2]; g_xh[1] = e[0] * g_cu[0] + e[1] * g_cu[1] + e[2] * g_cu[2]; g_xh[2] = e[0] * g_cb[0] + e[1] * g_cb[1] + e[2] * g_cb[2]; g_xh_t = GetTickCount() | 1; }   /* her special: the burst's later bullets go there too (bray_wrap) */
    /* the bullet trail (0x2212E0, after the ray) is drawn from the weapon's own stored direction (+0x25C + barrel x 12), not
       from the copy the ray gets: write the new direction there too, so the trail follows the shot. notracerfix.txt = off */
    if (fattr_cached("notracerfix.txt") == 0xFFFFFFFF) for (int ix = 0; ix < 4; ix++) { float *sd = (float *)(w + 0x25C + ix * 12);
        if (readable(sd, 12) && sd[0] == od[0] && sd[1] == od[1] && sd[2] == od[2]) { sd[0] = dir[0]; sd[1] = dir[1]; sd[2] = dir[2]; break; } }
    static u32 n; if (n < 16) { n++; out("  [aim] slot "); dec((u32)s); out(" d "); fo(d01 * 1000); out("dist "); float e[3] = {T[0] - g_eye_ours[0], T[1] - g_eye_ours[1], T[2] - g_eye_ours[2]}; fo(sqrt_(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]));
        out("old "); fo(od[0]); fo(od[1]); fo(od[2]); out("new "); fo(dir[0]); fo(dir[1]); fo(dir[2]); out("muzzle-eye "); fo(pos[0] - g_eye_ours[0]); fo(pos[1] - g_eye_ours[1]); fo(pos[2] - g_eye_ours[2]); out("\r\n"); }
}
void fb_log(u8 *w, u32 type) { static u32 n; if (n < 10) { n++; out("  [fire] weapon "); hex((u32)w); out(" bullet type "); dec(type); out(" owner "); hex(w ? *(u32 *)(w + 8) : 0); out("\r\n"); } }
__attribute__((naked)) static void fb_stub(void) { __asm__ volatile(
    "pushal\n\t pushl %eax\n\t pushl %ecx\n\t call _fb_log\n\t addl $8, %esp\n\t popal\n\t subl $0x60, %esp\n\t pushl %ebx\n\t xorb %bl, %bl\n\t pushl $0x22F1D6\n\t ret"); }
/* Milestone 93 probe (vsclog.txt): who uploads vertex shader constants in big blocks (bone palettes): return address,
   register, dword count; 8 s of counts after 40 s, then a summary */
static u32 vsc_ra[48], vsc_n[48], vsc_reg[48], vsc_cnt[48], vsc_k, vsc_t0, vsc_done, vsc_on = 2;
void vsc_log(u32 ra, u32 reg, u32 cnt) {
    if (vsc_on == 2) vsc_on = fattr_cached("vsclog.txt") != 0xFFFFFFFF; if (!vsc_on || vsc_done || !g_player_char) return;
    u32 t = GetTickCount(); if (!vsc_t0) vsc_t0 = t; if (t - vsc_t0 < 15000) return;
    if (t - vsc_t0 > 23000) { vsc_done = 1; out("  [vsc] uploads of >= 12 dwords (return address, register, dwords, calls):\r\n"); for (u32 k = 0; k < vsc_k; k++) { out("    "); hex(vsc_ra[k]); out(" r"); dec(vsc_reg[k]); out(" n"); dec(vsc_cnt[k]); out(" x"); dec(vsc_n[k]); out("\r\n"); } return; }
    if (cnt < 12) return; u32 k = 0; while (k < vsc_k && !(vsc_ra[k] == ra && vsc_reg[k] == reg && vsc_cnt[k] == cnt)) k++;
    if (k == vsc_k && vsc_k < 48) { vsc_ra[k] = ra; vsc_reg[k] = reg; vsc_cnt[k] = cnt; vsc_k++; } if (k < 48) vsc_n[k]++; }
__attribute__((naked)) static void vsc_stub(void) { __asm__ volatile(
    "pushal\n\t pushl 36(%esp)\n\t pushl %ecx\n\t pushl 40(%esp)\n\t call _vsc_log\n\t addl $12, %esp\n\t popal\n\t"
    "pushl %esi\n\t pushl %edi\n\t movl 0x37bd40, %edi\n\t pushl $0x36F6C8\n\t ret"); }
/* Milestone 93 probe (bonedump.txt): the skin palette builder 0x95460(bones, index table, count) copies, for each slot,
   the 3x4 matrix at bones + 8 + index x 72. Dumps each big skeleton once after 15 s of play, plus the player's parts. */
void bone_log(u8 *bones, u8 *idx, u32 cnt) {
    static u32 on = 2, t0, seen[8], ns; if (on == 2) on = fattr_cached("bonedump.txt") != 0xFFFFFFFF;
    if (!on || !g_player_char || cnt < 20 || ns >= 4) return; u32 t = GetTickCount(); if (!t0) t0 = t; if (t - t0 < 15000) return;
    for (u32 k = 0; k < ns; k++) if (seen[k] == (u32)bones) return; seen[ns++] = (u32)bones;
    out("  [bones] array "); hex((u32)bones); out(" slots "); dec(cnt); out(" index:"); for (u32 k = 0; k < cnt; k++) { out(" "); dec(idx[k]); } out("\r\n");
    u32 mx = 0; for (u32 k = 0; k < cnt; k++) if (idx[k] > mx) mx = idx[k];
    for (u32 b = 0; b <= mx; b++) { float *m = (float *)(bones + 8 + b * 72); out("   b"); dec(b); out(":"); for (int q = 0; q < 12; q++) fo(m[q]); u32 *h = (u32 *)(bones + b * 72); out(" hdr "); hex(h[0]); out(" "); hex(h[1]); out("\r\n"); }
    u8 *c = (u8 *)g_player_char; float *pos = ((float *(__thiscall *)(void *))(*(u32 **)c)[0x40 / 4])(c) + 9;
    out("   player parts (char field: address, rotation, position):\r\n");
    static const u32 fl[] = {0x3E8, 0x3EC, 0x3F0, 0x3F4, 0x3F8, 0x3FC, 0x400, 0x404, 0x420, 0x424};
    for (int f = 0; f < 10; f++) { u8 *p = *(u8 **)(c + fl[f]); int part_like(u8 *, float *); if (!part_like(p, pos)) continue; float *W = (float *)(p + 0x14); out("    +"); hex(fl[f]); out(" "); hex((u32)p); out(":"); for (int q = 0; q < 12; q++) fo(W[q]); out("\r\n"); } }
/* Milestone 93: arm poses on the skin palette. The player's skeleton (#f18f3616): 27 R Clavicle, 29 R UpperArm,
   52 R Forearm, 55/59 R_Arm_Bone01/03, 57 R Hand, 65-69 75-79 85-89 R fingers; left = right - 1. Bone records are 72
   bytes: +4 part object (joint world position at part +0x38), +8 skin matrix 3x4 (rows: R | t, world space).
   A chain is turned rigidly about its shoulder joint: M' = [Q | S - Q S] M. Applied once per frame per bone (a bone that
   already holds our last output is left alone). posetest.txt: "<right deg> <left deg>" about the character's right axis. */
static const u8 arm_r[] = {29, 52, 55, 57, 59, 65, 66, 67, 68, 69, 75, 76, 77, 78, 79, 85, 86, 87, 88, 89};
static float pose_last[90][12];
static void rot_axis(float *Q, const float *a, float ang) { float c, s; __asm__("fcos" : "=t"(c) : "0"(ang)); __asm__("fsin" : "=t"(s) : "0"(ang)); float t = 1 - c, x = a[0], y = a[1], z = a[2];
    Q[0] = t * x * x + c; Q[1] = t * x * y - s * z; Q[2] = t * x * z + s * y; Q[3] = t * x * y + s * z; Q[4] = t * y * y + c; Q[5] = t * y * z - s * x; Q[6] = t * x * z - s * y; Q[7] = t * y * z + s * x; Q[8] = t * z * z + c; }
/* the gun forearm (pivot: the elbow, bone 52's joint) with hand, twist and fingers; the free arm (pivot: shoulder, bone 28) */
static const u8 fore_r[] = {52, 57, 59, 65, 66, 67, 68, 69, 75, 76, 77, 78, 79, 85, 86, 87, 88, 89};
static const u8 arm_l[] = {28, 51, 54, 56, 58, 60, 61, 62, 63, 64, 70, 71, 72, 73, 74, 80, 81, 82, 83, 84};
static float gun_last[12]; u8 *g_gun_part; float g_gun_orig[12];
static void xform_about(float *o, const float *m, const float *Q, const float *S) {   /* 3x4 (rows R|t) -> [Q | S - QS] m */
    for (int r = 0; r < 3; r++) { for (int k = 0; k < 3; k++) o[r * 4 + k] = Q[r * 3] * m[k] + Q[r * 3 + 1] * m[4 + k] + Q[r * 3 + 2] * m[8 + k];
        o[r * 4 + 3] = Q[r * 3] * (m[3] - S[0]) + Q[r * 3 + 1] * (m[7] - S[1]) + Q[r * 3 + 2] * (m[11] - S[2]) + S[r]; } }
static void pose_list(u8 *bones, const u8 *list, u32 n, float ang, const float *axis, int gun) {
    u8 *pv = *(u8 **)(bones + list[0] * 72 + 4); if (!readable(pv + 0x38, 12)) return; float *S = (float *)(pv + 0x38), Q[9]; rot_axis(Q, axis, ang);
    for (u32 i = 0; i < n; i++) { int b = list[i]; float *m = (float *)(bones + 8 + b * 72), *L = pose_last[b];
        int same = 1; for (int q = 0; q < 12; q++) if (m[q] != L[q]) { same = 0; break; } if (same) continue;
        float o[12]; xform_about(o, m, Q, S); for (int q = 0; q < 12; q++) { m[q] = o[q]; L[q] = o[q]; } }
    extern u8 *g_pweapon; u8 *gp = gun && g_pweapon ? *(u8 **)(g_pweapon + 0x6C) : 0;   /* the rifle's part: rotation +0x14 (3x3, rows), position +0x38 */
    if (gp && readable(gp + 0x14, 0x30)) { float *R = (float *)(gp + 0x14), *T = (float *)(gp + 0x38), m[12], o[12];
        for (int r = 0; r < 3; r++) { m[r * 4] = R[r * 3]; m[r * 4 + 1] = R[r * 3 + 1]; m[r * 4 + 2] = R[r * 3 + 2]; m[r * 4 + 3] = T[r]; }
        int same = 1; for (int q = 0; q < 12; q++) if (m[q] != gun_last[q]) { same = 0; break; }
        if (!same) { xform_about(o, m, Q, S); for (int r = 0; r < 3; r++) { R[r * 3] = o[r * 4]; R[r * 3 + 1] = o[r * 4 + 1]; R[r * 3 + 2] = o[r * 4 + 2]; T[r] = o[r * 4 + 3]; } for (int q = 0; q < 12; q++) gun_last[q] = o[q]; } } }
/* the free arm during the sprint (Milestone 93): bent at the elbow, swung from the shoulder with the right leg's phase
   (knee - hip along the character's forward direction): right leg forward = left arm forward */
static const u8 fore_l[] = {51, 56, 58, 60, 61, 62, 63, 64, 70, 71, 72, 73, 74, 80, 81, 82, 83, 84};
static void pose_free(u8 *bones, float a_sh, float a_el, const float *axis) {
    u8 *ps = *(u8 **)(bones + 28 * 72 + 4), *pe = *(u8 **)(bones + 51 * 72 + 4); if (!readable(ps + 0x38, 12) || !readable(pe + 0x38, 12)) return;
    float S[3], E[3], Qs[9], Qe[9]; for (int k = 0; k < 3; k++) { S[k] = ((float *)(ps + 0x38))[k]; E[k] = ((float *)(pe + 0x38))[k]; }
    rot_axis(Qs, axis, a_sh); rot_axis(Qe, axis, a_el);
    for (u32 i = 0; i < sizeof arm_l; i++) { int b = arm_l[i]; float *m = (float *)(bones + 8 + b * 72), *L = pose_last[b];
        int same = 1; for (int q = 0; q < 12; q++) if (m[q] != L[q]) { same = 0; break; } if (same) continue;
        int fore = 0; for (u32 j = 0; j < sizeof fore_l; j++) if (fore_l[j] == b) fore = 1;
        float t[12], o[12]; if (fore) { xform_about(t, m, Qe, E); xform_about(o, t, Qs, S); } else xform_about(o, m, Qs, S);
        for (int q = 0; q < 12; q++) { m[q] = o[q]; L[q] = o[q]; } } }
static float leg_phase(u8 *bones, const float *fwd) {   /* right leg: + forward, - back (about -0.6..0.6) */
    u8 *ph = *(u8 **)(bones + 4 * 72 + 4), *pk = *(u8 **)(bones + 9 * 72 + 4); if (!readable(ph + 0x38, 12) || !readable(pk + 0x38, 12)) return 0;
    float *H = (float *)(ph + 0x38), *Kn = (float *)(pk + 0x38), d[3] = {Kn[0] - H[0], Kn[1] - H[1], Kn[2] - H[2]}, l = sqrt_(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    return l > 0.01f ? (d[0] * fwd[0] + d[1] * fwd[1] + d[2] * fwd[2]) / l : 0; }
/* one arm (Milestone 93): every bone of the arm turns a_sh about the shoulder joint; the forearm bones (and the rifle,
   if gun) first turn a_el about the elbow. Each bone is changed once per frame (pose_last). */
static float *part_pos(u8 *bones, int b);
static float g_htwist;   /* hand twist about the forearm at the wrist, for the next pose_arm (radians) */
static float g_abd;   /* outward swing of the arm (radians, about the forward axis, toward the character's right) for the next pose_arm */
static void pose_arm(u8 *bones, const u8 *arm, u32 na, const u8 *fore, u32 nf, float a_sh, float a_el, const float *axis, int gun) {
    u8 *ps = *(u8 **)(bones + arm[0] * 72 + 4), *pe = *(u8 **)(bones + fore[0] * 72 + 4); if (!readable(ps + 0x38, 12) || !readable(pe + 0x38, 12)) return;
    float S[3], E[3], Qs[9], Qe[9]; for (int k = 0; k < 3; k++) { S[k] = ((float *)(ps + 0x38))[k]; E[k] = ((float *)(pe + 0x38))[k]; }
    rot_axis(Qs, axis, a_sh); rot_axis(Qe, axis, a_el);
    if (g_abd != 0) {   /* forward f = up x right (sign checked so that "down" swings toward the right axis) */
        float f[3] = {axis[2], 0, -axis[0]};   /* up (0,1,0) x right */
        float fl = sqrt_(f[0] * f[0] + f[2] * f[2]); if (fl > 1e-4f) { f[0] /= fl; f[2] /= fl;
            float sg = (f[2] * axis[0] - f[0] * axis[2]) >= 0 ? 1.0f : -1.0f;   /* f x (0,-1,0) = (f[2], 0, -f[0]): which way "down" turns */ float Qa[9], T[9]; rot_axis(Qa, f, g_abd * sg);
            for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) T[i * 3 + j] = Qa[i * 3] * Qs[j] + Qa[i * 3 + 1] * Qs[3 + j] + Qa[i * 3 + 2] * Qs[6 + j];
            for (int q = 0; q < 9; q++) Qs[q] = T[q]; } }
    for (u32 i = 0; i < na; i++) { int b = arm[i]; float *m = (float *)(bones + 8 + b * 72), *L = pose_last[b];
        int same = 1; for (int q = 0; q < 12; q++) if (m[q] != L[q]) { same = 0; break; } if (same) continue;
        int fo2 = 0; for (u32 j = 0; j < nf; j++) if (fore[j] == b) fo2 = 1;
        float t[12], o[12], h0[12]; const float *src = m;
        if (fo2 && g_htwist != 0 && b != fore[0] && b != 58 && b != 59 && b != 55 && b != 54) {   /* hand and fingers: twist about the forearm (elbow -> wrist) at the wrist */
            float *Wp = part_pos(bones, fore[1]); if (Wp) { float ax2[3] = {Wp[0] - E[0], Wp[1] - E[1], Wp[2] - E[2]}, l = sqrt_(ax2[0] * ax2[0] + ax2[1] * ax2[1] + ax2[2] * ax2[2]);
                if (l > 1e-4f) { for (int k = 0; k < 3; k++) ax2[k] /= l; float Qh[9]; rot_axis(Qh, ax2, g_htwist); xform_about(h0, m, Qh, Wp); src = h0; } } }
        if (fo2) { xform_about(t, src, Qe, E); xform_about(o, t, Qs, S); } else xform_about(o, src, Qs, S);
        for (int q = 0; q < 12; q++) { m[q] = o[q]; L[q] = o[q]; } }
    u8 *pick_weapon_part(u8 *); u8 *gp = gun ? pick_weapon_part(*(u8 **)(bones + fore[1] * 72 + 4)) : 0;
    if (gp && readable(gp + 0x14, 0x30)) { float *R = (float *)(gp + 0x14), *T = (float *)(gp + 0x38), m[12], t[12], o[12];
        for (int r = 0; r < 3; r++) { m[r * 4] = R[r * 3]; m[r * 4 + 1] = R[r * 3 + 1]; m[r * 4 + 2] = R[r * 3 + 2]; m[r * 4 + 3] = T[r]; }
        int same = 1; for (int q = 0; q < 12; q++) if (m[q] != gun_last[q]) { same = 0; break; }
        if (!same) { xform_about(t, m, Qe, E); xform_about(o, t, Qs, S); for (int r = 0; r < 3; r++) { R[r * 3] = o[r * 4]; R[r * 3 + 1] = o[r * 4 + 1]; R[r * 3 + 2] = o[r * 4 + 2]; T[r] = o[r * 4 + 3]; } for (int q = 0; q < 12; q++) gun_last[q] = o[q]; } } }
/* the sprint pose of the gun arm (Milestone 93, absolute): the arm swings out from the shoulder (g_abd), the forearm is
   turned about the elbow to point straight up, and the rifle is put in that hand, barrel up, keeping the offset it had
   from the hand that held it (the left, 56). The barrel axis is the rifle axis closest to the character's forward. */
/* Milestone 95: plain C. The x87 "fpatan" inline asm (input in st(1), popped) is mishandled by clang and could leave the FPU
   stack off, corrupting later float math (the arm IK landed 1-10 cm off). Error < 1e-5 rad. */
static float atan_unit(float z) { float z2 = z * z; return z * (0.99997726f + z2 * (-0.33262347f + z2 * (0.19354346f + z2 * (-0.11643287f + z2 * (0.05265332f + z2 * -0.01172120f))))); }
static float atan2_(float y, float x) {
    float ax = x < 0 ? -x : x, ay = y < 0 ? -y : y; if (ax == 0 && ay == 0) return 0;
    if (ax >= ay) { float r = atan_unit(y / x); if (x < 0) r += y >= 0 ? 3.14159265f : -3.14159265f; return r; }
    return (y > 0 ? 1.57079633f : -1.57079633f) - atan_unit(x / y); }
float atan2_ext(float y, float x) { return atan2_(y, x); }
static void rot_between(float *Q, const float *a, const float *b) {   /* the rotation taking unit a to unit b */
    float ax[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}, s = sqrt_(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]), c = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    if (s < 1e-6f) { for (int i = 0; i < 9; i++) Q[i] = (i % 4 == 0) ? 1.0f : 0.0f; return; } for (int k = 0; k < 3; k++) ax[k] /= s; rot_axis(Q, ax, atan2_(s, c)); }
static void mat3_vec(float *o, const float *Q, const float *v) { for (int r = 0; r < 3; r++) o[r] = Q[r * 3] * v[0] + Q[r * 3 + 1] * v[1] + Q[r * 3 + 2] * v[2]; }
/* the bind-pose joint positions of the player's skeleton #f18f3616 (model space, from its inverse bind matrices) */
const float bind_pos_ext[90][3] = {
    {-0.0000f, -0.0000f, -0.0000f},   /* 0 root */
    {-0.0000f, -0.0000f, -0.0000f},   /* 1 Bip01 */
    {0.0000f, -0.0000f, -0.0000f},   /* 2 Bip01 Pelvis */
    {-0.1141f, -0.0000f, 0.0000f},   /* 3 Bip01 L Thigh */
    {0.1141f, -0.0000f, 0.0000f},   /* 4 Bip01 R Thigh */
    {-0.0000f, 0.1003f, 0.0002f},   /* 5 Bip01 Spine */
    {-0.0955f, -0.0000f, 0.0000f},   /* 6 #0bc57686 */
    {0.0976f, -0.0000f, 0.0000f},   /* 7 #e5ca4be5 */
    {-0.2547f, -0.5162f, -0.1313f},   /* 8 Bip01 L Calf */
    {0.2547f, -0.5162f, -0.1313f},   /* 9 Bip01 R Calf */
    {-0.0000f, 0.3062f, 0.0001f},   /* 10 Bip01 Spine1 */
    {-0.1321f, -0.0697f, 0.1851f},   /* 11 #1b055735 */
    {0.1313f, -0.0709f, 0.1851f},   /* 12 #f50a6a56 */
    {-0.3408f, -0.9865f, 0.0539f},   /* 13 Bip01 L Foot */
    {0.3408f, -0.9865f, 0.0539f},   /* 14 Bip01 R Foot */
    {-0.0000f, 0.4782f, 0.0002f},   /* 15 Bip01 Spine2 */
    {-0.3982f, -1.1590f, -0.1191f},   /* 16 Bip01 L Toe0 */
    {0.0000f, 0.6761f, 0.0001f},   /* 17 Bip01 Neck */
    {0.3982f, -1.1590f, -0.1191f},   /* 18 Bip01 R Toe0 */
    {-0.1038f, 0.6405f, -0.0647f},   /* 19 L_Arm_Bone05 */
    {-0.1202f, 0.6538f, 0.1461f},   /* 20 L_Arm_Bone07 */
    {0.1086f, 0.6358f, -0.0647f},   /* 21 R_Arm_Bone05 */
    {0.1207f, 0.6491f, 0.1461f},   /* 22 R_Arm_Bone07 */
    {-0.2530f, 0.5554f, 0.1922f},   /* 23 #f2992043 */
    {0.2488f, 0.5554f, 0.1925f},   /* 24 #fe61bab3 */
    {0.0000f, 0.7996f, -0.0512f},   /* 25 Bip01 Head */
    {-0.0661f, 0.6761f, 0.0406f},   /* 26 Bip01 L Clavicle */
    {0.0663f, 0.6761f, 0.0406f},   /* 27 Bip01 R Clavicle */
    {-0.2278f, 0.6312f, 0.0462f},   /* 28 Bip01 L UpperArm */
    {0.2279f, 0.6312f, 0.0462f},   /* 29 Bip01 R UpperArm */
    {-0.0398f, 0.8679f, -0.1490f},   /* 30 #04a62930 */
    {0.0401f, 0.8679f, -0.1490f},   /* 31 #eaa91453 */
    {-0.0261f, 0.8829f, -0.1916f},   /* 32 #002bff10 */
    {0.0262f, 0.8829f, -0.1917f},   /* 33 #ee24c273 */
    {-0.0532f, 0.8928f, -0.1735f},   /* 34 #0efd825c */
    {0.0529f, 0.8928f, -0.1735f},   /* 35 #e0f2bf3f */
    {-0.0370f, 0.8679f, -0.1587f},   /* 36 #f2a60436 */
    {0.0369f, 0.8679f, -0.1587f},   /* 37 #1ca93955 */
    {-0.0371f, 0.8678f, -0.1594f},   /* 38 #0916c7cf */
    {0.0357f, 0.8678f, -0.1594f},   /* 39 #e719faac */
    {-0.0000f, 0.8509f, -0.1013f},   /* 40 #f5ddb1ef */
    {0.0000f, 0.7755f, -0.1822f},   /* 41 #e84b586c */
    {-0.0113f, 0.7740f, -0.1763f},   /* 42 #ef55bbdc */
    {0.0109f, 0.7741f, -0.1763f},   /* 43 #015a86bf */
    {-0.0229f, 0.7775f, -0.1633f},   /* 44 #e998baf5 */
    {0.0229f, 0.7775f, -0.1633f},   /* 45 #07978796 */
    {-0.0000f, 0.8211f, -0.1919f},   /* 46 #f003b628 */
    {-0.0003f, 0.7749f, -0.1364f},   /* 47 #f08d810f */
    {0.0000f, 0.7887f, -0.1822f},   /* 48 #ef9f7c54 */
    {-0.0104f, 0.7889f, -0.1810f},   /* 49 #1750d766 */
    {0.0101f, 0.7889f, -0.1810f},   /* 50 #f95fea05 */
    {-0.5186f, 0.3909f, -0.0443f},   /* 51 Bip01 L Forearm */
    {0.5188f, 0.3906f, -0.0433f},   /* 52 Bip01 R Forearm */
    {-0.0000f, 0.7832f, -0.0956f},   /* 53 #efd998c3 */
    {-0.2337f, 0.6263f, 0.0444f},   /* 54 L_Arm_Bone01 */
    {0.2417f, 0.6198f, 0.0420f},   /* 55 R_Arm_Bone01 */
    {-0.7315f, 0.2307f, -0.2350f},   /* 56 Bip01 L Hand */
    {0.7318f, 0.2302f, -0.2340f},   /* 57 Bip01 R Hand */
    {-0.7423f, 0.2226f, -0.2446f},   /* 58 L_Arm_Bone03 */
    {0.7425f, 0.2221f, -0.2436f},   /* 59 R_Arm_Bone03 */
    {-0.7349f, 0.2301f, -0.2881f},   /* 60 Bip01 L Finger0 */
    {-0.8059f, 0.1884f, -0.3358f},   /* 61 Bip01 L Finger1 */
    {-0.8110f, 0.1639f, -0.3084f},   /* 62 Bip01 L Finger2 */
    {-0.8130f, 0.1443f, -0.2842f},   /* 63 Bip01 L Finger3 */
    {-0.8070f, 0.1256f, -0.2586f},   /* 64 Bip01 L Finger4 */
    {0.7320f, 0.2285f, -0.2839f},   /* 65 Bip01 R Finger0 */
    {0.8060f, 0.1836f, -0.3365f},   /* 66 Bip01 R Finger1 */
    {0.8129f, 0.1655f, -0.3085f},   /* 67 Bip01 R Finger2 */
    {0.8111f, 0.1457f, -0.2829f},   /* 68 Bip01 R Finger3 */
    {0.8057f, 0.1236f, -0.2590f},   /* 69 Bip01 R Finger4 */
    {-0.7388f, 0.2170f, -0.3442f},   /* 70 Bip01 L Finger01 */
    {-0.8458f, 0.1558f, -0.3704f},   /* 71 Bip01 L Finger11 */
    {-0.8558f, 0.1287f, -0.3412f},   /* 72 Bip01 L Finger21 */
    {-0.8486f, 0.1119f, -0.3082f},   /* 73 Bip01 L Finger31 */
    {-0.8337f, 0.0945f, -0.2757f},   /* 74 Bip01 L Finger41 */
    {0.7384f, 0.2141f, -0.3395f},   /* 75 Bip01 R Finger01 */
    {0.8466f, 0.1529f, -0.3720f},   /* 76 Bip01 R Finger11 */
    {0.8567f, 0.1294f, -0.3417f},   /* 77 Bip01 R Finger21 */
    {0.8494f, 0.1120f, -0.3082f},   /* 78 Bip01 R Finger31 */
    {0.8333f, 0.0944f, -0.2772f},   /* 79 Bip01 R Finger41 */
    {-0.7506f, 0.1886f, -0.3962f},   /* 80 Bip01 L Finger02 */
    {-0.8620f, 0.1364f, -0.3894f},   /* 81 Bip01 L Finger12 */
    {-0.8753f, 0.1025f, -0.3632f},   /* 82 Bip01 L Finger22 */
    {-0.8679f, 0.0883f, -0.3260f},   /* 83 Bip01 L Finger32 */
    {-0.8473f, 0.0753f, -0.2861f},   /* 84 Bip01 L Finger42 */
    {0.7527f, 0.1872f, -0.3972f},   /* 85 Bip01 R Finger02 */
    {0.8624f, 0.1334f, -0.3913f},   /* 86 Bip01 R Finger12 */
    {0.8756f, 0.1024f, -0.3632f},   /* 87 Bip01 R Finger22 */
    {0.8670f, 0.0872f, -0.3261f},   /* 88 Bip01 R Finger32 */
    {0.8470f, 0.0762f, -0.2890f},   /* 89 Bip01 R Finger42 */
};
void joint_check(u8 *bones) { static u32 tl; u32 nw = GetTickCount(); if (nw - tl < 5000) return; tl = nw; static const int bb[4] = {29, 52, 57, 17}; out("  [joints] skin-based minus part object (mm):");
    for (int i = 0; i < 4; i++) { u8 *p = *(u8 **)(bones + bb[i] * 72 + 4); if (!readable(p + 0x38, 12)) continue; float *P = (float *)(p + 0x38), *m = (float *)(bones + 8 + bb[i] * 72), q[3]; extern const float bind_pos_ext[90][3];
        for (int r = 0; r < 3; r++) q[r] = m[r * 4] * bind_pos_ext[bb[i]][0] + m[r * 4 + 1] * bind_pos_ext[bb[i]][1] + m[r * 4 + 2] * bind_pos_ext[bb[i]][2] + m[r * 4 + 3];
        out(" b"); dec(bb[i]); out(" "); fo(q[0] - P[0]); fo(q[1] - P[1]); fo(q[2] - P[2]); } out("\r\n"); }
static int g_ik_skin;   /* Milestone 95: joints from the skin matrices (bind position x matrix), not the part objects (those lag a frame while turning) */
static float g_skinp[90][3];
static float *part_pos(u8 *bones, int b) {   /* the joint's position from its part object (what the sprint pose was tuned with) */
    if (g_ik_skin && b >= 0 && b < 90) { float *m = (float *)(bones + 8 + b * 72), *q = g_skinp[b];
        for (int r = 0; r < 3; r++) q[r] = m[r * 4] * bind_pos_ext[b][0] + m[r * 4 + 1] * bind_pos_ext[b][1] + m[r * 4 + 2] * bind_pos_ext[b][2] + m[r * 4 + 3]; return q; }
    u8 *p = *(u8 **)(bones + b * 72 + 4); return readable(p + 0x38, 12) ? (float *)(p + 0x38) : 0; }
static float g_twist = 0; float g_hand_h = 0.15f;   /* the hand above the shoulder (m) */   /* the wrist twist of the sprint pose (radians, about the vertical forearm) */
static void pose_gun_arm(u8 *bones, const float *right, float abd, float amount) {
    float *Sp = part_pos(bones, 29), *Ep = part_pos(bones, 52), *Wp = part_pos(bones, 57), *Lp = part_pos(bones, 56), *LFp = part_pos(bones, 61), *RFp = part_pos(bones, 66);
    if (!Sp || !Ep || !Wp || !Lp || !LFp || !RFp) return;
    float S[3], E[3], W[3], LH[3], RP[3]; for (int k = 0; k < 3; k++) { S[k] = Sp[k]; E[k] = Ep[k]; W[k] = Wp[k]; LH[k] = (Lp[k] + LFp[k]) * 0.5f; RP[k] = (Wp[k] + RFp[k]) * 0.5f; }   /* palms: wrist .. first finger joint */
    float f[3] = {right[2], 0, -right[0]}, fl = sqrt_(f[0] * f[0] + f[2] * f[2]); if (fl < 1e-4f) return; f[0] /= fl; f[2] /= fl;
    {   extern float g_cb[3]; if (-(g_cb[0] * f[0] + g_cb[2] * f[2]) < 0) { f[0] = -f[0]; f[2] = -f[2]; } }   /* f = the body's forward (sign only from the camera) */
    /* the elbow's goal: the hand at shoulder height straight in front of the shoulder, so the elbow sits one forearm length
       below the shoulder, forward by what is left of the upper arm, pulled in toward the chest by abd (metres) */
    float Qs[9]; {
        float *Np = part_pos(bones, 17); float in[3] = {0, 0, 0}; if (Np) { float d = (Np[0] - S[0]) * right[0] + (Np[2] - S[2]) * right[2]; float s = d >= 0 ? 1.0f : -1.0f; in[0] = right[0] * s; in[2] = right[2] * s; }
        float U = sqrt_((E[0] - S[0]) * (E[0] - S[0]) + (E[1] - S[1]) * (E[1] - S[1]) + (E[2] - S[2]) * (E[2] - S[2])), Lf = sqrt_((W[0] - E[0]) * (W[0] - E[0]) + (W[1] - E[1]) * (W[1] - E[1]) + (W[2] - E[2]) * (W[2] - E[2]));
        extern float g_hand_h; float dn = Lf - g_hand_h; if (dn > U * 0.95f) dn = U * 0.95f; if (dn < -U * 0.95f) dn = -U * 0.95f; float rest = U * U - dn * dn - abd * abd, fwd = rest > 0 ? sqrt_(rest) : 0;
        float g1[3] = {f[0] * fwd + in[0] * abd, -dn, f[2] * fwd + in[2] * abd}, c0[3] = {E[0] - S[0], E[1] - S[1], E[2] - S[2]};
        float gl = sqrt_(g1[0] * g1[0] + g1[1] * g1[1] + g1[2] * g1[2]), cl = U; if (gl < 1e-4f || cl < 1e-4f) return;
        for (int k = 0; k < 3; k++) { g1[k] /= gl; c0[k] /= cl; g1[k] = c0[k] + (g1[k] - c0[k]) * amount; } gl = sqrt_(g1[0] * g1[0] + g1[1] * g1[1] + g1[2] * g1[2]); for (int k = 0; k < 3; k++) g1[k] /= gl;
        rot_between(Qs, c0, g1); }
    float E1[3], W1[3], t[3]; for (int k = 0; k < 3; k++) t[k] = E[k] - S[k]; mat3_vec(E1, Qs, t); for (int k = 0; k < 3; k++) { E1[k] += S[k]; t[k] = W[k] - S[k]; } mat3_vec(W1, Qs, t); for (int k = 0; k < 3; k++) W1[k] += S[k];
    float d1[3] = {W1[0] - E1[0], W1[1] - E1[1], W1[2] - E1[2]}, dl = sqrt_(d1[0] * d1[0] + d1[1] * d1[1] + d1[2] * d1[2]); if (dl < 1e-4f) return; for (int k = 0; k < 3; k++) d1[k] /= dl;
    float up[3] = {0, 1, 0}, goal[3], Qe[9], Qfull[9], I[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    for (int k = 0; k < 3; k++) goal[k] = d1[k] + (up[k] - d1[k]) * amount; { float gl = sqrt_(goal[0] * goal[0] + goal[1] * goal[1] + goal[2] * goal[2]); for (int k = 0; k < 3; k++) goal[k] /= gl; }
    rot_between(Qe, d1, goal); (void)Qfull; (void)I;
    float W2[3], Qt[9]; for (int k = 0; k < 3; k++) t[k] = W1[k] - E1[k]; mat3_vec(W2, Qe, t); for (int k = 0; k < 3; k++) W2[k] += E1[k];   /* the wrist after the pose */
    { float dirv[3] = {W2[0] - E1[0], W2[1] - E1[1], W2[2] - E1[2]}, l = sqrt_(dirv[0] * dirv[0] + dirv[1] * dirv[1] + dirv[2] * dirv[2]); if (l < 1e-4f) return; for (int k = 0; k < 3; k++) dirv[k] /= l; rot_axis(Qt, dirv, g_twist * amount); }
    { static u32 n, tl; u32 now = GetTickCount(); n++; if (now - tl > 2000) { tl = now; out("  [pose] gun arm applied x"); dec(n); out(" twist deg "); fo(g_twist * 57.2958f); out("amount "); fo(amount); out("\r\n"); n = 0; } }
    for (u32 i = 0; i < sizeof arm_r; i++) { int b = arm_r[i]; float *m = (float *)(bones + 8 + b * 72), *L = pose_last[b];
        int same = 1; for (int q = 0; q < 12; q++) if (m[q] != L[q]) { same = 0; break; } if (same) continue;
        int fo2 = 0; for (u32 j = 0; j < sizeof fore_r; j++) if (fore_r[j] == b) fo2 = 1; int hand = fo2 && b != 52 && b != 59;   /* the hand and fingers also twist at the wrist */
        float a[12], o[12], h[12]; xform_about(a, m, Qs, S); if (fo2) xform_about(o, a, Qe, E1); else for (int q = 0; q < 12; q++) o[q] = a[q];
        if (hand) { xform_about(h, o, Qt, W2); for (int q = 0; q < 12; q++) o[q] = h[q]; }
        for (int q = 0; q < 12; q++) { m[q] = o[q]; L[q] = o[q]; } }
    float RH[3], P1[3]; for (int k = 0; k < 3; k++) t[k] = RP[k] - S[k]; mat3_vec(P1, Qs, t); for (int k = 0; k < 3; k++) { P1[k] += S[k]; t[k] = P1[k] - E1[k]; } mat3_vec(RH, Qe, t); for (int k = 0; k < 3; k++) { RH[k] += E1[k]; t[k] = RH[k] - W2[k]; } mat3_vec(RH, Qt, t); for (int k = 0; k < 3; k++) RH[k] += W2[k];   /* the right palm after the pose and the twist */
    /* the rifle moves rigidly with the right hand (its grip stays as animated; the barrel turns up with the forearm) */
    u8 *pick_weapon_part(u8 *); u8 *gp = pick_weapon_part(*(u8 **)(bones + 57 * 72 + 4));   /* the weapon he fired with, else the one nearest the right hand */ if (!gp || !readable(gp + 0x14, 0x30)) return;
    float *R = (float *)(gp + 0x14), *T = (float *)(gp + 0x38), cur[12];
    for (int r = 0; r < 3; r++) { cur[r * 4] = R[r * 3]; cur[r * 4 + 1] = R[r * 3 + 1]; cur[r * 4 + 2] = R[r * 3 + 2]; cur[r * 4 + 3] = T[r]; }
    { int same = 1; for (int q = 0; q < 12; q++) if (cur[q] != gun_last[q]) { same = 0; break; } if (same) return; }
    { extern u8 *g_gun_part; extern float g_gun_orig[12]; g_gun_part = gp; for (int q = 0; q < 12; q++) g_gun_orig[q] = cur[q]; }   /* the animation's placement, restored when the pose ends */
    float a1[12], a2[12], a3[12]; xform_about(a1, cur, Qs, S); xform_about(a2, a1, Qe, E1); xform_about(a3, a2, Qt, W2);
    {   /* then turn the rifle about the right palm until its barrel points straight up (the barrel: hardpoint 0's direction,
           carried through the same turns) */
        extern u8 *g_picked_weapon; float bl[3] = {0, 0, 1};
        if (g_picked_weapon) { float l = 1.0f;   /* the barrel: the rifle part's local Z axis (from its fresh rotation), signed to point forward (it does while running) */
            if (l > 0.5f) { float b0[3], b1[3], b2[3], b3[3]; for (int r = 0; r < 3; r++) b0[r] = cur[r * 4 + 2];
                {   /* sign: from the (fresh) right palm toward the rifle part's origin, which lies on the barrel side of the grip */
                    float og[3] = {cur[3] - RP[0], cur[7] - RP[1], cur[11] - RP[2]}; if (og[0] * b0[0] + og[1] * b0[1] + og[2] * b0[2] < 0) { for (int k = 0; k < 3; k++) b0[k] = -b0[k]; bl[2] = -1; } }
                { static u32 tlg; u32 nw = GetTickCount(); if (nw - tlg > 2000) { tlg = nw; out("  [barrel] local "); fo(bl[0]); fo(bl[1]); fo(bl[2]); out(" world . forward "); fo(b0[0] * f[0] + b0[2] * f[2]); out(" . up "); fo(b0[1]); out(" . right "); fo(b0[0] * right[0] + b0[1] * right[1] + b0[2] * right[2]);
                    extern u8 *g_pweapon; out(" weapon "); hex((u32)g_picked_weapon); out(" fired "); hex((u32)g_pweapon); out("\r\n"); } }
                mat3_vec(b1, Qs, b0); mat3_vec(b2, Qe, b1); mat3_vec(b3, Qt, b2);
                float upv[3] = {0, 1, 0}, Qb[9], a4[12]; rot_between(Qb, b3, upv); xform_about(a4, a3, Qb, RH); for (int q = 0; q < 12; q++) a3[q] = a4[q];
                {   /* roll: the rifle's underside (the part of "down" across the barrel before the pose) faces forward, as in the reference */
                    float dn0[3] = {0, -1, 0}, k0 = dn0[0] * b0[0] + dn0[1] * b0[1] + dn0[2] * b0[2]; for (int k = 0; k < 3; k++) dn0[k] -= k0 * b0[k];
                    float d1[3], d2[3], d3[3], d4[3]; mat3_vec(d1, Qs, dn0); mat3_vec(d2, Qe, d1); mat3_vec(d3, Qt, d2); mat3_vec(d4, Qb, d3);
                    float hl = sqrt_(d4[0] * d4[0] + d4[2] * d4[2]); extern float g_cb[3]; float fw2[3] = {-g_cb[0], 0, -g_cb[2]}, fl3 = sqrt_(fw2[0] * fw2[0] + fw2[2] * fw2[2]);
                    if (hl > 1e-3f && fl3 > 1e-3f) { float h[3] = {d4[0] / hl, 0, d4[2] / hl}; fw2[0] /= fl3; fw2[2] /= fl3; static float rollofs; (void)rollofs;
                        float Qr[9], a5[12]; rot_between(Qr, h, fw2); xform_about(a5, a3, Qr, RH); for (int q = 0; q < 12; q++) a3[q] = a5[q]; } } } } }
    for (int r = 0; r < 3; r++) { R[r * 3] = a3[r * 4]; R[r * 3 + 1] = a3[r * 4 + 1]; R[r * 3 + 2] = a3[r * 4 + 2]; T[r] = a3[r * 4 + 3]; }
    for (int q = 0; q < 12; q++) gun_last[q] = a3[q]; (void)RH; (void)LH; }
/* the shouldered aim pose (Milestone 93): the rifle is placed along the view direction with its grip in front of the right
   shoulder; both hands keep their grip on it (their placement relative to the rifle, from the unposed frame) and each arm
   is solved with two-bone IK (elbow bending down and outward). aimpose.txt: grip forward, up, side (mm). */
static const u8 up_r[] = {29, 55}, fa_r[] = {52, 59}, hd_r[] = {57, 65, 66, 67, 68, 69, 75, 76, 77, 78, 79, 85, 86, 87, 88, 89};
static const u8 up_l[] = {28, 54}, fa_l[] = {51, 58}, hd_l[] = {56, 60, 61, 62, 63, 64, 70, 71, 72, 73, 74, 80, 81, 82, 83, 84};
static float aim_fwd = 0.30f, aim_up = 0.0f, aim_side = 0.0f, aim_fore = 0.32f;   /* aim_fore: the left hand's distance along the barrel from the grip */
static void m3mul(float *o, const float *a, const float *b) { for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) o[i * 3 + j] = a[i * 3] * b[j] + a[i * 3 + 1] * b[3 + j] + a[i * 3 + 2] * b[6 + j]; }
static void m3t(float *o, const float *a) { for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) o[i * 3 + j] = a[j * 3 + i]; }
static void rows3(float *R, const float *m) { for (int r = 0; r < 3; r++) for (int k = 0; k < 3; k++) R[r * 3 + k] = m[r * 4 + k]; }
static void apply_list(u8 *bones, const u8 *list, u32 n, const float *Q, const float *P) {   /* turn the bones Q about P (once per frame) */
    for (u32 i = 0; i < n; i++) { int b = list[i]; float *m = (float *)(bones + 8 + b * 72), o[12]; xform_about(o, m, Q, P); for (int q = 0; q < 12; q++) { m[q] = o[q]; pose_last[b][q] = o[q]; } } }
static void ik_arm(u8 *bones, const u8 *up, u32 nu, const u8 *fa, u32 nf, const u8 *hd, u32 nh, const float *Wt, const float *RHt, const float *pole, float amount) {
    float *Sp = part_pos(bones, up[0]), *Ep = part_pos(bones, fa[0]), *Wp = part_pos(bones, hd[0]); if (!Sp || !Ep || !Wp) return;
    float S[3], E[3], W[3]; for (int k = 0; k < 3; k++) { S[k] = Sp[k]; E[k] = Ep[k]; W[k] = Wp[k]; }
    float U = sqrt_((E[0] - S[0]) * (E[0] - S[0]) + (E[1] - S[1]) * (E[1] - S[1]) + (E[2] - S[2]) * (E[2] - S[2])), L = sqrt_((W[0] - E[0]) * (W[0] - E[0]) + (W[1] - E[1]) * (W[1] - E[1]) + (W[2] - E[2]) * (W[2] - E[2]));
    float T[3]; for (int k = 0; k < 3; k++) T[k] = W[k] + (Wt[k] - W[k]) * amount;   /* eased target */
    float d[3] = {T[0] - S[0], T[1] - S[1], T[2] - S[2]}, D = sqrt_(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); if (D < 1e-3f || U < 1e-3f || L < 1e-3f) return;
    { static u32 tl[2]; int li = up[0] == 28; u32 nw = GetTickCount(); if (nw - tl[li] > 2000) { tl[li] = nw; out(li ? "  [ik] left" : "  [ik] right"); out(" target/reach x1000 "); fo(D / (U + L)); out("upper "); fo(U); out("fore "); fo(L);
        float sd[3] = {T[0] - S[0], T[1] - S[1], T[2] - S[2]}; out("target - shoulder "); fo(sd[0]); fo(sd[1]); fo(sd[2]); out("\r\n"); } }
    if (D > (U + L) * 0.999f) D = (U + L) * 0.999f;
    { float dl = sqrt_(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); for (int k = 0; k < 3; k++) d[k] /= dl; }   /* Milestone 95: the length was recomputed inside the loop after d[0] changed, so d was not a unit vector (hands landed 1-10 cm off) */
    float a = (U * U + D * D - L * L) / (2 * U * D); if (a > 1) a = 1; if (a < -1) a = -1; float sa = sqrt_(1 - a * a);
    float pd = pole[0] * d[0] + pole[1] * d[1] + pole[2] * d[2], n[3] = {pole[0] - pd * d[0], pole[1] - pd * d[1], pole[2] - pd * d[2]}, nl = sqrt_(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); if (nl < 1e-4f) return; for (int k = 0; k < 3; k++) n[k] /= nl;
    float E2[3], W2[3]; for (int k = 0; k < 3; k++) { E2[k] = S[k] + d[k] * U * a + n[k] * U * sa; W2[k] = S[k] + d[k] * D; }
    float u0[3] = {(E[0] - S[0]) / U, (E[1] - S[1]) / U, (E[2] - S[2]) / U}, u1[3] = {(E2[0] - S[0]) / U, (E2[1] - S[1]) / U, (E2[2] - S[2]) / U}, Q1[9]; rot_between(Q1, u0, u1);
    float f0[3] = {W[0] - E[0], W[1] - E[1], W[2] - E[2]}, f1[3], f2[3] = {(W2[0] - E2[0]) / L, (W2[1] - E2[1]) / L, (W2[2] - E2[2]) / L}, Q2[9];
    mat3_vec(f1, Q1, f0); for (int k = 0; k < 3; k++) f1[k] /= L; rot_between(Q2, f1, f2);
    float Q21[9]; m3mul(Q21, Q2, Q1);
    /* the hand's rotation after Q2.Q1, and the turn that brings it to the target (eased) */
    float *hm = (float *)(bones + 8 + hd[0] * 72), RH0[9], RH1[9], RHt2[9], Q3[9], It[9]; rows3(RH0, hm); m3mul(RH1, Q21, RH0);
    m3t(It, RH1); m3mul(Q3, RHt, It);   /* Q3 = target . current^T */
    {   /* ease Q3: turn about its axis by amount */
        float c = (Q3[0] + Q3[4] + Q3[8] - 1) * 0.5f; if (c > 1) c = 1; if (c < -1) c = -1; float ax[3] = {Q3[7] - Q3[5], Q3[2] - Q3[6], Q3[3] - Q3[1]}, al = sqrt_(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
        if (al > 1e-5f) { for (int k = 0; k < 3; k++) ax[k] /= al; rot_axis(Q3, ax, atan2_(al * 0.5f, c) * amount); } else { for (int i = 0; i < 9; i++) Q3[i] = (i % 4 == 0) ? 1.0f : 0.0f; } }
    (void)RHt2;
    /* upper arm: Q1 about S; forearm: Q1 about S then Q2 about E2; hand: then Q3 about the new wrist */
    float Wn[3], t0[3]; for (int k = 0; k < 3; k++) t0[k] = W[k] - S[k]; mat3_vec(Wn, Q1, t0); for (int k = 0; k < 3; k++) { Wn[k] += S[k]; t0[k] = Wn[k] - E2[k]; } { float t1[3]; mat3_vec(t1, Q2, t0); for (int k = 0; k < 3; k++) Wn[k] = E2[k] + t1[k]; }
    apply_list(bones, up, nu, Q1, S); apply_list(bones, fa, nf, Q1, S); apply_list(bones, fa, nf, Q2, E2);
    apply_list(bones, hd, nh, Q1, S); apply_list(bones, hd, nh, Q2, E2); apply_list(bones, hd, nh, Q3, Wn);
    {   /* probe (left arm): the wrist after the solve vs where the solve put it (W2) and vs the eased target; elbow vs E2 (mm) */
        static u32 tl, nik; u32 nw = GetTickCount(); if (up[0] == 28 && nik < 200 && nw - tl > 2000) { nik++; tl = nw; float *Wa = part_pos(bones, hd[0]), *Ea = part_pos(bones, fa[0]);
            if (Wa && Ea) { float a1 = sqrt_((Wa[0] - W2[0]) * (Wa[0] - W2[0]) + (Wa[1] - W2[1]) * (Wa[1] - W2[1]) + (Wa[2] - W2[2]) * (Wa[2] - W2[2]));
                float a2 = sqrt_((Wa[0] - T[0]) * (Wa[0] - T[0]) + (Wa[1] - T[1]) * (Wa[1] - T[1]) + (Wa[2] - T[2]) * (Wa[2] - T[2]));
                float a3 = sqrt_((Ea[0] - E2[0]) * (Ea[0] - E2[0]) + (Ea[1] - E2[1]) * (Ea[1] - E2[1]) + (Ea[2] - E2[2]) * (Ea[2] - E2[2]));
                float a4 = sqrt_((W[0] - T[0]) * (W[0] - T[0]) + (W[1] - T[1]) * (W[1] - T[1]) + (W[2] - T[2]) * (W[2] - T[2]));
                out("  [iksolve] wrist vs solved "); dec((u32)(a1 * 1000)); out(" vs target "); dec((u32)(a2 * 1000)); out(" elbow vs solved "); dec((u32)(a3 * 1000)); out(" start vs target "); dec((u32)(a4 * 1000)); out(" mm\r\n"); } } } }
/* the hip-fire grip (recorded while he fires without aiming or sprinting): wrists and hand rotations in the rifle's frame */
static u8 *grip_w; static int grip_ok; static float gripR_p[3], gripR_r[9], gripL_p[3], gripL_r[9];
void grip_record(u8 *bones) {
    u8 *pick_weapon_part(u8 *); extern u8 *g_picked_weapon; u8 *gp = pick_weapon_part(*(u8 **)(bones + 57 * 72 + 4)); if (!gp || !readable(gp + 0x14, 0x30)) return;
    float *GR = (float *)(gp + 0x14), *GT = (float *)(gp + 0x38), *WR = part_pos(bones, 57), *WL = part_pos(bones, 56); if (!WR || !WL) return;
    float GRt[9], RH[9]; m3t(GRt, GR);
    { float d[3] = {WR[0] - GT[0], WR[1] - GT[1], WR[2] - GT[2]}; mat3_vec(gripR_p, GRt, d); rows3(RH, (float *)(bones + 8 + 57 * 72)); m3mul(gripR_r, GRt, RH); }
    { float d[3] = {WL[0] - GT[0], WL[1] - GT[1], WL[2] - GT[2]}; mat3_vec(gripL_p, GRt, d); rows3(RH, (float *)(bones + 8 + 56 * 72)); m3mul(gripL_r, GRt, RH); }
    if (!grip_ok || grip_w != g_picked_weapon) { out("  [aimpose] hip-fire grip recorded for weapon "); hex((u32)g_picked_weapon); out(" (left wrist "); fo(sqrt_(gripL_p[0] * gripL_p[0] + gripL_p[1] * gripL_p[1] + gripL_p[2] * gripL_p[2])); out("mm from the rifle origin)\r\n"); }
    grip_w = g_picked_weapon; grip_ok = 1;
    {   static u32 ts; u32 nw = GetTickCount(); if (nw - ts > 3000) { ts = nw; HANDLE f = CreateFileA("aimgrip.bin", 0x40000000, 0, 0, 2, 0x80, 0);   /* kept for the next runs */
            if (f != (HANDLE)-1) { DWORD w; WriteFile(f, gripR_p, 12, &w, 0); WriteFile(f, gripR_r, 36, &w, 0); WriteFile(f, gripL_p, 12, &w, 0); WriteFile(f, gripL_r, 36, &w, 0); CloseHandle(f); } } } }
void grip_try(u8 *bones) {   /* record the grip when both wrists are close to the rifle's barrel line (left within 12 cm, right within 25 cm) */
    u8 *pick_weapon_part(u8 *); u8 *gp = pick_weapon_part(*(u8 **)(bones + 57 * 72 + 4)); if (!gp || !readable(gp + 0x14, 0x30)) return;
    float *GR = (float *)(gp + 0x14), *GT = (float *)(gp + 0x38), z[3] = {GR[2], GR[5], GR[8]}, *WR = part_pos(bones, 57), *WL = part_pos(bones, 56); if (!WR || !WL) return;
    float dl[3] = {WL[0] - GT[0], WL[1] - GT[1], WL[2] - GT[2]}, dr[3] = {WR[0] - GT[0], WR[1] - GT[1], WR[2] - GT[2]}, kl = dl[0] * z[0] + dl[1] * z[1] + dl[2] * z[2], kr = dr[0] * z[0] + dr[1] * z[1] + dr[2] * z[2];
    for (int k = 0; k < 3; k++) { dl[k] -= kl * z[k]; dr[k] -= kr * z[k]; }
    float el = sqrt_(dl[0] * dl[0] + dl[1] * dl[1] + dl[2] * dl[2]), er = sqrt_(dr[0] * dr[0] + dr[1] * dr[1] + dr[2] * dr[2]);
    { static u32 tl; u32 nw = GetTickCount(); if (nw - tl > 4000) { tl = nw; out("  [grip] wrists from the barrel line: left "); fo(el); out("right "); fo(er); out("\r\n"); } }
    if (el < 0.12f && er < 0.25f) grip_record(bones); }
static void grip_load(void) { static int tried; if (tried) return; tried = 1; HANDLE f = CreateFileA("aimgrip.bin", 0x80000000, 1, 0, 3, 0x80, 0); if (f == (HANDLE)-1) return;
    DWORD n = 0, t = 0; ReadFile(f, gripR_p, 12, &n, 0); t += n; ReadFile(f, gripR_r, 36, &n, 0); t += n; ReadFile(f, gripL_p, 12, &n, 0); t += n; ReadFile(f, gripL_r, 36, &n, 0); t += n; CloseHandle(f);
    if (t == 96) { grip_ok = 2; out("  [aimpose] hip-fire grip loaded from aimgrip.bin\r\n"); } }
static const u8 upper_body[] = {5, 10, 15, 17, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50,
    51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89};
static float aim_butt = 0.22f, aim_torso = 0.8f;   /* butt: distance behind the right wrist along the barrel; torso: share of the view pitch */
static void pose_aim(u8 *bones, const float *right, float amount) {
    if (pose_last[57][0] == ((float *)(bones + 8 + 57 * 72))[0] && pose_last[57][5] == ((float *)(bones + 8 + 57 * 72))[5]) return;   /* already posed this frame */
    u8 *pick_weapon_part(u8 *); u8 *gp = pick_weapon_part(*(u8 **)(bones + 57 * 72 + 4)); if (!gp || !readable(gp + 0x14, 0x30)) return;
    float *GRp = (float *)(gp + 0x14), *GTp = (float *)(gp + 0x38), GR[9], GT[3]; for (int q = 0; q < 9; q++) GR[q] = GRp[q]; for (int k = 0; k < 3; k++) GT[k] = GTp[k];
    {   /* the rifle part still holding our last output (not rewritten by the game): continue from its pre-pose placement, so the arms keep their pose */
        int same = 1; for (int r = 0; r < 3 && same; r++) if (GR[r * 3] != gun_last[r * 4] || GT[r] != gun_last[r * 4 + 3]) same = 0;
        if (same) { extern float g_gun_orig[12]; for (int r = 0; r < 3; r++) { GR[r * 3] = g_gun_orig[r * 4]; GR[r * 3 + 1] = g_gun_orig[r * 4 + 1]; GR[r * 3 + 2] = g_gun_orig[r * 4 + 2]; GT[r] = g_gun_orig[r * 4 + 3]; } } }
    {   /* the upper body tilts with the view pitch about the spine joint (looking up leans back, down hunches forward) */
        extern float g_view_pitch; float *Pv = part_pos(bones, 5); if (Pv) { float P5[3] = {Pv[0], Pv[1], Pv[2]}, Qt[9];
            {   /* yaw lock: turn the upper body about the vertical so the shoulder line matches the aim's right axis (the model turns with a lag) */
                float *Lsh = part_pos(bones, 28), *Rsh = part_pos(bones, 29);
                if (Lsh && Rsh) { float sx = Rsh[0] - Lsh[0], sz = Rsh[2] - Lsh[2], sl = sqrt_(sx * sx + sz * sz), rl = sqrt_(right[0] * right[0] + right[2] * right[2]);
                    if (sl > 1e-3f && rl > 1e-3f) { sx /= sl; sz /= sl; float rx = right[0] / rl, rz = right[2] / rl; float cr = sz * rx - sx * rz, dt2 = sx * rx + sz * rz; float yaw = atan2_(cr, dt2);
                        if (yaw > -1.2f && yaw < 1.2f) { float upv2[3] = {0, 1, 0}, Qy[9]; rot_axis(Qy, upv2, yaw * amount); apply_list(bones, upper_body, sizeof upper_body, Qy, P5); }
                        { static u32 tl; u32 nw = GetTickCount(); if (nw - tl > 2000) { tl = nw; out("  [aimpose] torso yaw lock deg "); fo(yaw * 57.3f); out("\r\n"); } } } } }
            rot_axis(Qt, right, g_view_pitch * aim_torso * amount); apply_list(bones, upper_body, sizeof upper_body, Qt, P5); } }
    float *Sp = part_pos(bones, 29), *WRp = part_pos(bones, 57), *WLp = part_pos(bones, 56), *RFp = part_pos(bones, 66); if (!Sp || !WRp || !WLp || !RFp) return;
    float RP[3]; for (int k = 0; k < 3; k++) RP[k] = (WRp[k] + RFp[k]) * 0.5f;
    extern float g_cb[3]; float dv[3] = {-g_cb[0], -g_cb[1], -g_cb[2]};   /* the view direction */
    grip_load(); float bar[3] = {GR[2], GR[5], GR[8]};
    if (grip_ok) { if (gripL_p[2] - gripR_p[2] < 0) for (int k = 0; k < 3; k++) bar[k] = -bar[k]; }   /* the support hand is toward the muzzle from the trigger hand */
    else { float og[3] = {GT[0] - RP[0], GT[1] - RP[1], GT[2] - RP[2]}; if (og[0] * bar[0] + og[1] * bar[1] + og[2] * bar[2] < 0) for (int k = 0; k < 3; k++) bar[k] = -bar[k]; }
    float Qa[9], R1[9]; rot_between(Qa, bar, dv); m3mul(R1, Qa, GR);
    {   /* roll: the rifle's "down" (world down across the barrel, before) ends up as close to world down as possible */
        float dn0[3] = {0, -1, 0}, k0 = -bar[1]; for (int k = 0; k < 3; k++) dn0[k] -= k0 * bar[k]; float dn1[3]; mat3_vec(dn1, Qa, dn0);
        float wd[3] = {0, -1, 0}, k1 = -dv[1]; for (int k = 0; k < 3; k++) wd[k] -= k1 * dv[k];
        float l1 = sqrt_(dn1[0] * dn1[0] + dn1[1] * dn1[1] + dn1[2] * dn1[2]), l2 = sqrt_(wd[0] * wd[0] + wd[1] * wd[1] + wd[2] * wd[2]);
        if (l1 > 1e-3f && l2 > 1e-3f) { for (int k = 0; k < 3; k++) { dn1[k] /= l1; wd[k] /= l2; } float Qr[9], R2[9]; rot_between(Qr, dn1, wd); m3mul(R2, Qr, R1); for (int q = 0; q < 9; q++) R1[q] = R2[q]; } }
    float D[9], GRt[9]; m3t(GRt, GR); m3mul(D, R1, GRt);   /* the rifle's turn: R1 = D . GR */
    float upw[3] = {0, 1, 0}, fh[3] = {dv[0], 0, dv[2]}, fl = sqrt_(fh[0] * fh[0] + fh[2] * fh[2]); if (fl < 1e-3f) return; fh[0] /= fl; fh[2] /= fl;
    float Pt[3]; for (int k = 0; k < 3; k++) Pt[k] = Sp[k] + dv[k] * aim_fwd + upw[k] * aim_up + right[k] * aim_side;   /* the grip target */
    extern u8 *g_picked_weapon;
    grip_load();
    { static u32 tl; u32 nw = GetTickCount(); if (nw - tl > 3000) { tl = nw; out(grip_ok ? "  [aimpose] using the hip-fire grip\r\n" : "  [aimpose] no hip-fire grip yet (fallback)\r\n"); } }
    if (grip_ok && (grip_w == g_picked_weapon || grip_ok == 2)) {   /* the recorded hip-fire grip: right wrist at the target, the rifle and the left hand where they were relative to it */
        float Tt2[3], WRt2[3], WLt2[3], RHRt2[9], RHLt2[9], a[3];
        {   /* the butt against the right shoulder: the butt is aim_butt behind the right wrist along the barrel (gun-local Z, signed) */
            float sz = (gripL_p[2] - gripR_p[2]) < 0 ? -1.0f : 1.0f, butt_l[3] = {gripR_p[0], gripR_p[1], gripR_p[2] - sz * aim_butt}, bw[3]; mat3_vec(bw, R1, butt_l);
            float St[3]; for (int k = 0; k < 3; k++) St[k] = Sp[k] + dv[k] * 0.04f + upw[k] * aim_up - right[k] * 0.04f + right[k] * aim_side;   /* the shoulder pocket */
            for (int k = 0; k < 3; k++) Tt2[k] = St[k] - bw[k]; mat3_vec(a, R1, gripR_p); for (int k = 0; k < 3; k++) WRt2[k] = Tt2[k] + a[k]; }
        mat3_vec(a, R1, gripL_p); for (int k = 0; k < 3; k++) WLt2[k] = Tt2[k] + a[k]; m3mul(RHRt2, R1, gripR_r); m3mul(RHLt2, R1, gripL_r);
        float poleR[3] = {right[0] * 0.6f, -1.0f, right[2] * 0.6f}, poleL[3] = {-right[0] * 0.6f, -1.0f, -right[2] * 0.6f};
        ik_arm(bones, up_r, sizeof up_r, fa_r, sizeof fa_r, hd_r, sizeof hd_r, WRt2, RHRt2, poleR, amount);
        ik_arm(bones, up_l, sizeof up_l, fa_l, sizeof fa_l, hd_l, sizeof hd_l, WLt2, RHLt2, poleL, amount);
        float Qe[9]; { float c = (D[0] + D[4] + D[8] - 1) * 0.5f; if (c > 1) c = 1; if (c < -1) c = -1; float ax[3] = {D[7] - D[5], D[2] - D[6], D[3] - D[1]}, al = sqrt_(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
            if (al > 1e-5f) { for (int k = 0; k < 3; k++) ax[k] /= al; rot_axis(Qe, ax, atan2_(al * 0.5f, c) * amount); } else for (int i = 0; i < 9; i++) Qe[i] = (i % 4 == 0) ? 1.0f : 0.0f; }
        float NR[9]; m3mul(NR, Qe, GR); float NT[3]; for (int k = 0; k < 3; k++) NT[k] = GT[k] + (Tt2[k] - GT[k]) * amount;
        for (int q = 0; q < 9; q++) GRp[q] = NR[q]; for (int k = 0; k < 3; k++) GTp[k] = NT[k];
        for (int r = 0; r < 3; r++) { gun_last[r * 4] = NR[r * 3]; gun_last[r * 4 + 1] = NR[r * 3 + 1]; gun_last[r * 4 + 2] = NR[r * 3 + 2]; gun_last[r * 4 + 3] = NT[r]; }
        { extern u8 *g_gun_part; extern float g_gun_orig[12]; g_gun_part = gp; for (int r = 0; r < 3; r++) { g_gun_orig[r * 4] = GR[r * 3]; g_gun_orig[r * 4 + 1] = GR[r * 3 + 1]; g_gun_orig[r * 4 + 2] = GR[r * 3 + 2]; g_gun_orig[r * 4 + 3] = GT[r]; } }
        return; }
    float Tt[3], v[3] = {GT[0] - RP[0], GT[1] - RP[1], GT[2] - RP[2]}, dvv[3]; mat3_vec(dvv, D, v); for (int k = 0; k < 3; k++) Tt[k] = Pt[k] + dvv[k];
    float WRt[3], WLt[3]; { float a[3] = {WRp[0] - RP[0], WRp[1] - RP[1], WRp[2] - RP[2]}, b[3]; mat3_vec(b, D, a); for (int k = 0; k < 3; k++) WRt[k] = Pt[k] + b[k]; }
    {   /* the left hand on the foregrip: along the barrel from the grip, a little under it (the standing animation holds the rifle in the right hand only) */
        float wd[3] = {0, -1, 0}, k1 = -dv[1]; for (int k = 0; k < 3; k++) wd[k] -= k1 * dv[k]; float l2 = sqrt_(wd[0] * wd[0] + wd[1] * wd[1] + wd[2] * wd[2]); if (l2 > 1e-3f) for (int k = 0; k < 3; k++) wd[k] /= l2;
        for (int k = 0; k < 3; k++) WLt[k] = Pt[k] + dv[k] * aim_fore + wd[k] * 0.05f; (void)Tt; }
    float RHR[9], RHL[9], RHRt[9], RHLt[9]; rows3(RHR, (float *)(bones + 8 + 57 * 72)); rows3(RHL, (float *)(bones + 8 + 56 * 72)); m3mul(RHRt, D, RHR); m3mul(RHLt, D, RHL);
    { static u32 tl; u32 nw = GetTickCount(); if (nw - tl > 2000) { tl = nw; out("  [aimpose] amount "); fo(amount); out("grip target - shoulder "); fo(Pt[0] - Sp[0]); fo(Pt[1] - Sp[1]); fo(Pt[2] - Sp[2]); out("rifle move "); fo(sqrt_((Tt[0] - GT[0]) * (Tt[0] - GT[0]) + (Tt[1] - GT[1]) * (Tt[1] - GT[1]) + (Tt[2] - GT[2]) * (Tt[2] - GT[2])));
        out("R wrist move "); fo(sqrt_((WRt[0] - WRp[0]) * (WRt[0] - WRp[0]) + (WRt[1] - WRp[1]) * (WRt[1] - WRp[1]) + (WRt[2] - WRp[2]) * (WRt[2] - WRp[2]))); out("L wrist move "); fo(sqrt_((WLt[0] - WLp[0]) * (WLt[0] - WLp[0]) + (WLt[1] - WLp[1]) * (WLt[1] - WLp[1]) + (WLt[2] - WLp[2]) * (WLt[2] - WLp[2])));
        out("shoulder y - char "); { u8 *cc = (u8 *)g_player_char; float *ps = ((float *(__thiscall *)(void *))(*(u32 **)cc)[0x40 / 4])(cc) + 9; fo(Sp[1] - ps[1]); } out("\r\n"); } }
    float poleR[3] = {right[0] * 0.6f, -1.0f, right[2] * 0.6f}, poleL[3] = {-right[0] * 0.6f, -1.0f, -right[2] * 0.6f};
    ik_arm(bones, up_r, sizeof up_r, fa_r, sizeof fa_r, hd_r, sizeof hd_r, WRt, RHRt, poleR, amount);
    ik_arm(bones, up_l, sizeof up_l, fa_l, sizeof fa_l, hd_l, sizeof hd_l, WLt, RHLt, poleL, amount);
    /* the rifle (eased: the same fraction of its turn and move) */
    float Qe[9]; { float c = (D[0] + D[4] + D[8] - 1) * 0.5f; if (c > 1) c = 1; if (c < -1) c = -1; float ax[3] = {D[7] - D[5], D[2] - D[6], D[3] - D[1]}, al = sqrt_(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
        if (al > 1e-5f) { for (int k = 0; k < 3; k++) ax[k] /= al; rot_axis(Qe, ax, atan2_(al * 0.5f, c) * amount); } else for (int i = 0; i < 9; i++) Qe[i] = (i % 4 == 0) ? 1.0f : 0.0f; }
    float NR[9]; m3mul(NR, Qe, GR); float NT[3]; for (int k = 0; k < 3; k++) NT[k] = GT[k] + (Tt[k] - GT[k]) * amount;
    for (int q = 0; q < 9; q++) GRp[q] = NR[q]; for (int k = 0; k < 3; k++) GTp[k] = NT[k];
    { static u32 tl; u32 nw = GetTickCount(); if (nw - tl > 2000) { tl = nw; float *nw57 = (float *)(bones + 8 + 57 * 72); out("  [aimpose] weapon "); extern u8 *g_picked_weapon; hex((u32)g_picked_weapon); out(" rifle from target "); fo(NT[0] - Tt[0]); fo(NT[1] - Tt[1]); fo(NT[2] - Tt[2]);
        out("rifle origin - grip target "); fo(Tt[0] - Pt[0]); fo(Tt[1] - Pt[1]); fo(Tt[2] - Pt[2]); out("R hand skin t now "); fo(nw57[3] - Pt[0]); fo(nw57[7] - Pt[1]); fo(nw57[11] - Pt[2]); out("\r\n"); } }
    for (int r = 0; r < 3; r++) { gun_last[r * 4] = NR[r * 3]; gun_last[r * 4 + 1] = NR[r * 3 + 1]; gun_last[r * 4 + 2] = NR[r * 3 + 2]; gun_last[r * 4 + 3] = NT[r]; }
    { extern u8 *g_gun_part; extern float g_gun_orig[12]; g_gun_part = gp; for (int r = 0; r < 3; r++) { g_gun_orig[r * 4] = GR[r * 3]; g_gun_orig[r * 4 + 1] = GR[r * 3 + 1]; g_gun_orig[r * 4 + 2] = GR[r * 3 + 2]; g_gun_orig[r * 4 + 3] = GT[r]; } } }
/* the player's weapons, seen in Weapon_Update (0x22EE30); the one whose part is nearest the gun hand is in his hand */
u8 *g_pweapons[4]; u8 *g_pbones;   /* the player's bone records (seen at the palette builder) */
/* Dec 8 (user): the Razorback is OFF; razorback.txt turns it back on (model, stats, sounds, left hand). Milestone 95: the Razorback replaces the MK-ASLT (type name hash 0x0C3DB625). Probe: the type's fields */
void razor_probe(u8 *w) {
    static u32 done[8], nd; u8 *t = readable(w + 0x228, 4) ? *(u8 **)(w + 0x228) : 0; if (!t || !readable(t, 0x400)) return;
    for (u32 k = 0; k < nd; k++) if (done[k] == (u32)t) return; if (nd < 8) done[nd++] = (u32)t;
    out("  [razor] type "); hex((u32)t); out(" hash at:"); for (u32 o = 0; o < 0x400; o += 4) if (*(u32 *)(t + o) == 0x0C3DB625) { out(" +"); hex(o); }
    out(" | ints 48 at:"); for (u32 o = 0; o < 0x400; o += 4) if (*(u32 *)(t + o) == 48) { out(" +"); hex(o); }
    out(" | float 48 at:"); for (u32 o = 0; o < 0x400; o += 4) if (*(float *)(t + o) == 48.0f) { out(" +"); hex(o); }
    out(" | CC "); fo(*(float *)(t + 0xCC)); out("D0 "); fo(*(float *)(t + 0xD0)); out("D8 "); fo(*(float *)(t + 0xD8)); out("DC "); dec(*(u32 *)(t + 0xDC)); out("\r\n"); }
void razor_patch(u8 *w) {   /* the MK-ASLT's type (the only 48-round magazine): 30 rounds, 625 rpm (10.42 shots/s; the second rate scaled alike) */
    static u32 off = 2; if (off == 2) off = fattr_cached("razorback.txt") == 0xFFFFFFFF; if (off) return;
    u8 *t = readable(w + 0x228, 4) ? *(u8 **)(w + 0x228) : 0; if (!t || !readable(t, 0x100)) return;
    if (*(u32 *)(t + 0xE4) == 48 && *(float *)(t + 0xCC) > 7.9f && *(float *)(t + 0xCC) < 8.1f) { *(u32 *)(t + 0xE4) = 30; *(float *)(t + 0xCC) = 625.0f / 60.0f; *(float *)(t + 0xD0) = 6.0f * 625.0f / 480.0f;
        out("  [razor] MK-ASLT type "); hex((u32)t); out(" patched: 30 rounds, 625 rpm\r\n"); }
    if (*(u32 *)(t + 0xE4) == 30 && *(float *)(t + 0xCC) > 10.4f && *(float *)(t + 0xCC) < 10.5f && readable(w + 0x1F8, 4) && *(s32 *)(w + 0x1F8) > 30) *(s32 *)(w + 0x1F8) = 30; }
void weapon_seen(u8 *w) {
    razor_patch(w);
    u8 *shooter = 0; u32 a = readable(w + 0x1B0, 4) ? *(u32 *)(w + 0x1B0) : 0; if (a > 0x10000 && a < 0x7FFE0000u && readable((void *)(a + 8), 4)) { u32 b = *(u32 *)(a + 8);
        if (b > 0x10000 && b < 0x7FFE0000u && readable((void *)(b + 0x1D4), 4)) shooter = *(u8 **)(b + 0x1D4); }
    if (!shooter || shooter != (u8 *)g_player_char) return;
    { /* Milestone 95: when the player's MK-ASLT's clip drops (a shot) or refills (a reload), list the sounds just played */
        u8 *t = readable(w + 0x228, 4) ? *(u8 **)(w + 0x228) : 0;
        if (t && readable(t, 0x100) && readable(w + 0x1F8, 4)) {
            static u8 *lw[4]; static s32 lc[4]; static u32 nshot, nrel; s32 c = *(s32 *)(w + 0x1F8); void snd_dump(const char *, u32);
            int k = 0; while (k < 3 && lw[k] && lw[k] != w) k++;
            int mk = *(u32 *)(t + 0xE4) == 30 && *(float *)(t + 0xCC) > 10.4f && *(float *)(t + 0xCC) < 10.5f;
            if (mk && lw[k] == w && c < lc[k] && (lc[k] - c > 1 || c == 0)) { void snd_razor_reload(void); snd_razor_reload(); }   /* the clip emptied: a reload starts */
            if (lw[k] == w && c != lc[k] && (c < lc[k] ? nshot < 40 : nrel < 8)) { if (c < lc[k]) nshot++; else nrel++;
                out("  [sndid] weapon "); hex((u32)w); out(" type "); hex((u32)t); out(" mag "); dec(*(u32 *)(t + 0xE4)); out(" clip "); dec((u32)lc[k]); out(" -> "); dec((u32)c); out(mk ? " MK-ASLT\r\n" : "\r\n");
                snd_dump(c < lc[k] ? "shot" : "reload done", c < lc[k] ? 150 : 5000); }
            lw[k] = w; lc[k] = c; } }
    for (int k = 0; k < 4; k++) if (g_pweapons[k] == w) return;
    for (int k = 0; k < 4; k++) if (!g_pweapons[k]) { g_pweapons[k] = w; return; } g_pweapons[0] = w; }
static u8 *bw[4]; static float bv[4][3]; static int bn[4];
void barrel_learn(void) {   /* while the arm pose is off: the barrel (hardpoint 0's direction, negated) in the rifle part's own axes */
    for (int k = 0; k < 4; k++) { u8 *w = g_pweapons[k]; if (!w || !readable(w + 0x6C, 4) || !readable(w + 0x25C, 12)) continue; u8 *p = *(u8 **)(w + 0x6C); if (!readable(p + 0x14, 0x24)) continue;
        float *R = (float *)(p + 0x14), *d = (float *)(w + 0x25C), l = sqrt_(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); if (l < 0.5f) continue;
        float v[3]; for (int c = 0; c < 3; c++) v[c] = -(R[c] * d[0] + R[3 + c] * d[1] + R[6 + c] * d[2]) / l;
        int s = 0; while (s < 4 && bw[s] && bw[s] != w) s++; if (s == 4) s = 0; bw[s] = w; for (int c = 0; c < 3; c++) bv[s][c] = v[c]; bn[s] = 1;
        { static u32 tlg; u32 nw = GetTickCount(); if (nw - tlg > 3000) { tlg = nw; out("  [barrel learn] weapon "); hex((u32)w); out(" dir "); fo(d[0] / l); fo(d[1] / l); fo(d[2] / l); out(" local "); fo(v[0]); fo(v[1]); fo(v[2]); out("\r\n"); } } } }
int barrel_local(u8 *w, float *out) { for (int s = 0; s < 4; s++) if (bw[s] == w && bn[s]) { for (int c = 0; c < 3; c++) out[c] = bv[s][c]; return 1; } return 0; }
u8 *g_picked_weapon;
u8 *g_held_weapon;   /* chosen while the pose is off: the weapon nearer the right wrist than the neck */
float g_held_base = 0.35f;   /* the held gun's origin from the right wrist when it was chosen (m): its own resting distance */
void held_choose(u8 *bones) {
    float *Wr = part_pos(bones, 57), *Nk = part_pos(bones, 17); if (!Wr || !Nk) return; u8 *best = 0; float bs = 1e9f;
    {   /* Milestone 97: the weapon in his hands is the one whose part moves (the animation sways it every frame; a put-away one stays
           still). The nearest-to-the-wrist guess picked a put-away gun for the RVG-50 minigun, which is carried low by its side grip. */
        static float last[4][12]; static u32 moved[4]; static u8 *lw[4]; u32 nw = GetTickCount(); u8 *mv = 0; u32 mt = 0;
        for (int k = 0; k < 4; k++) { u8 *w = g_pweapons[k]; if (!w || !readable(w + 0x6C, 4)) continue; u8 *p = *(u8 **)(w + 0x6C); if (!readable(p + 0x14, 0x30)) continue;
            float cur[12]; for (int q = 0; q < 9; q++) cur[q] = ((float *)(p + 0x14))[q]; for (int q = 0; q < 3; q++) cur[9 + q] = ((float *)(p + 0x38))[q];
            if (lw[k] != w) { lw[k] = w; moved[k] = 0; } else { int ch = 0; for (int q = 0; q < 12; q++) if (cur[q] != last[k][q]) ch = 1; if (ch) moved[k] = nw; }
            for (int q = 0; q < 12; q++) last[k][q] = cur[q];
            if (moved[k] && nw - moved[k] < 250 && moved[k] > mt) { mt = moved[k]; mv = w; } }
        int nmov = 0; for (int k = 0; k < 4; k++) if (lw[k] && moved[k] && nw - moved[k] < 250) nmov++;
        if (mv && nmov == 1) {   /* exactly one gun moving: that is the one in his hands */
            if (mv != g_held_weapon) { g_held_weapon = mv; u8 *p = *(u8 **)(mv + 0x6C); float *P = (float *)(p + 0x38);
                g_held_base = sqrt_((P[0] - Wr[0]) * (P[0] - Wr[0]) + (P[1] - Wr[1]) * (P[1] - Wr[1]) + (P[2] - Wr[2]) * (P[2] - Wr[2]));
                out("  [pose] weapon in hand (moving) "); hex((u32)mv); out(", its origin from the right wrist mm "); fo(g_held_base); out("\r\n"); }
            return; } }
    for (int k = 0; k < 4; k++) { u8 *w = g_pweapons[k]; if (!w || !readable(w + 0x6C, 4)) continue; u8 *p = *(u8 **)(w + 0x6C); if (!readable(p + 0x38, 12)) continue; float *P = (float *)(p + 0x38);
        float dw = sqrt_((P[0] - Wr[0]) * (P[0] - Wr[0]) + (P[1] - Wr[1]) * (P[1] - Wr[1]) + (P[2] - Wr[2]) * (P[2] - Wr[2])), dn = sqrt_((P[0] - Nk[0]) * (P[0] - Nk[0]) + (P[1] - Nk[1]) * (P[1] - Nk[1]) + (P[2] - Nk[2]) * (P[2] - Nk[2]));
        if (dw - dn < bs) { bs = dw - dn; best = w; } }
    if (best && best != g_held_weapon) { g_held_weapon = best; u8 *p = *(u8 **)(best + 0x6C); float *P = (float *)(p + 0x38);
        g_held_base = sqrt_((P[0] - Wr[0]) * (P[0] - Wr[0]) + (P[1] - Wr[1]) * (P[1] - Wr[1]) + (P[2] - Wr[2]) * (P[2] - Wr[2]));   /* its resting distance (a low-carried heavy gun: no sprint pose) */
        out("  [pose] weapon in hand "); hex((u32)best); out(", its origin from the right wrist mm "); fo(g_held_base); out("\r\n"); } }
u8 *pick_weapon_part(u8 *hand) {
    if (g_held_weapon && readable(g_held_weapon + 0x6C, 4)) { u8 *p = *(u8 **)(g_held_weapon + 0x6C); if (readable(p + 0x38, 12)) { g_picked_weapon = g_held_weapon; return p; } }   /* the weapon in his hand */
    if (!readable(hand + 0x38, 12)) return 0; float *H = (float *)(hand + 0x38); u8 *best = 0; float bd = 1.0f;   /* within 1 m */
    { static u32 tl; u32 now = GetTickCount(); if (now - tl > 5000) { tl = now; out("  [weapons]"); for (int k = 0; k < 4; k++) { u8 *w = g_pweapons[k]; if (!w || !readable(w + 0x6C, 4)) continue; u8 *p = *(u8 **)(w + 0x6C); if (!readable(p + 0x38, 12)) continue; float *P = (float *)(p + 0x38);
        out(" "); hex((u32)w); out(" dist mm "); fo(sqrt_((P[0] - H[0]) * (P[0] - H[0]) + (P[1] - H[1]) * (P[1] - H[1]) + (P[2] - H[2]) * (P[2] - H[2]))); } out("\r\n"); } }
    for (int k = 0; k < 4; k++) { u8 *w = g_pweapons[k]; if (!w || !readable(w + 0x6C, 4)) continue; u8 *p = *(u8 **)(w + 0x6C); if (!readable(p + 0x38, 12)) continue;
        float *P = (float *)(p + 0x38), d = (P[0] - H[0]) * (P[0] - H[0]) + (P[1] - H[1]) * (P[1] - H[1]) + (P[2] - H[2]) * (P[2] - H[2]); if (d < bd) { bd = d; best = p; g_picked_weapon = w; } }
    return best; }
__attribute__((naked)) static void wup_stub(void) { __asm__ volatile(
    "pushal\n\t pushl %ecx\n\t call _weapon_seen\n\t addl $4, %esp\n\t popal\n\t"
    "pushl %esi\n\t movl %ecx, %esi\n\t movl 0x228(%esi), %eax\n\t pushl $0x22EE39\n\t ret"); }
static void pose_chain(u8 *bones, int left, float ang, const float *axis) {
    if (!left) pose_list(bones, fore_r, sizeof fore_r, ang, axis, 1); else pose_list(bones, arm_l, sizeof arm_l, ang, axis, 0); }
float g_body_gap;   /* aim yaw - the body's heading (radians), from the body turn below */
void pose_apply(u8 *bones) {
    if (g_online) {   /* the bones place the muzzle and the hit shapes: only for the picture, put back after it (pic_end) */
        extern u8 *g_pbones; extern u32 g_pic_on; void pic_body(u8 *); u8 *c = (u8 *)g_player_char; int own_bones(u8 *, u8 *); if (!c || own_bones(c, bones) < 0) return;
        g_pbones = bones; if (g_pic_on) pic_body(bones); return; }
    {   /* probe: which threads build the player's palette, and which runs the player's input (mouse_apply) */
        extern u32 g_input_tid; static u32 tids[8], cnt[8], tl; u32 me = GetCurrentThreadId(); int k = 0; while (k < 8 && tids[k] && tids[k] != me) k++; if (k < 8) { tids[k] = me; cnt[k]++; }
        u32 nw = GetTickCount(); static u32 nth; if (nth < 3 && nw - tl > 3000) { tl = nw; nth++; out("  [threads] palette builders:"); for (int j = 0; j < 8 && tids[j]; j++) { out(" "); dec(tids[j]); out("x"); dec(cnt[j]); cnt[j] = 0; } out(" input thread "); dec(g_input_tid); out("\r\n"); } }
    static u32 tl, on; static float ar, al; u32 t = GetTickCount();
    if (t - tl > 1000) { tl = t; on = 0; HANDLE f = CreateFileA("posetest.txt", 0x80000000, 1, 0, 3, 0x80, 0);
        if (f != (HANDLE)-1) { char s[40] = {0}; DWORD n = 0; ReadFile(f, s, 39, &n, 0); CloseHandle(f); on = 1; float v[2] = {0, 0}; int k = 0, neg = 0, any = 0; float x = 0;
            for (DWORD i = 0; i <= n && k < 2; i++) { char ch = i < n ? s[i] : 0x20; if (ch == 0x2D) neg = 1; else if (ch >= 0x30 && ch <= 0x39) { x = x * 10 + (ch - 0x30); any = 1; } else if (any) { v[k++] = neg ? -x : x; x = 0; any = 0; neg = 0; } }
            ar = v[0] * 0.0174533f; al = v[1] * 0.0174533f; } }
    if (!g_player_char) return; u8 *c = (u8 *)g_player_char; u32 lh = *(u32 *)(c + 0x3F8); if (lh <= 0x10000 || !readable((void *)(bones + 4), 4)) return;
    if (*(u32 *)(bones + 4) != lh - 56 * 0x80) return;   /* bone 0's part = the player's part base */
    { static u32 seen; if (!seen) { seen = 1; out("  [pose] player skeleton drawn\r\n"); } extern u8 *g_pbones; g_pbones = bones; }
    {   /* Milestone 95: the lower body faces the aim. The game's body heading (character transform = bone 0) trails the aim while
           standing (it turns only by turn-in-place motions once the gap is large); the upper body already follows the aim. Every
           bone that is not upper body is turned about the vertical through the hips (bone 1) by aim yaw - bone 0 yaw.
           Once per frame per bone (pose_last). bodylag.txt = the game's own. */
        static u32 off = 2, tl; u32 nw = GetTickCount(); if (nw - tl > 1000) { tl = nw; off = fattr_cached("bodylag.txt") != 0xFFFFFFFF; }
        extern u32 g_ctl_tick; float *A = (float *)(c + 0x5BC), *m0 = (float *)(bones + 8);
        extern float g_pose_t;   /* not during the sprint pose (it pivots on the part objects; running, the body already follows the aim) */
        if (!off && g_mouse_on && nw - g_ctl_tick < 300 && g_pose_t < 0.001f) {
            float *W = ((float *(__thiscall *)(void *))(*(u32 **)c)[0x40 / 4])(c); (void)m0;   /* the body's heading: the character transform (bone 0 may still hold our last output) */
            float sf_yaw(u8 *); float d = atan2_(A[6], A[0]) - atan2_(W[6], W[0]) + sf_yaw(c);   /* (a side step: the body stands 90 degrees away) */ while (d > 3.14159f) d -= 6.28318f; while (d < -3.14159f) d += 6.28318f; g_body_gap = d;
            float *Pv = (float *)(bones + 8 + 72); float S[3] = {Pv[3], Pv[7], Pv[11]};   /* hips: bone 1's translation */
            /* the whole skeleton (the upper body follows the body heading too, not the aim), and the player's weapons' parts. Each one
               remembers the angle it holds: rewritten by the game -> turned by d; still our output -> turned by d - what it holds. */
            static float bang[90], wang[4]; static u32 nfresh, nheld, nwf, nwh, tlg; extern u8 *g_pweapons[4]; static float wl[4][12];
            #define TURN_BY(ang_, o_, m_) { float a_ = (ang_), cs_, sn_; __asm__("fcos" : "=t"(cs_) : "0"(a_)); __asm__("fsin" : "=t"(sn_) : "0"(a_)); float Q_[9] = {cs_, 0, -sn_, 0, 1, 0, sn_, 0, cs_}; xform_about(o_, m_, Q_, S); }
            for (int k = 0; k < 4; k++) { u8 *w = g_pweapons[k]; if (!w || !readable(w + 0x6C, 4)) continue; u8 *p = *(u8 **)(w + 0x6C); if (!readable(p + 0x14, 0x30)) continue;
                float *R = (float *)(p + 0x14), *T = (float *)(p + 0x38), m[12], o[12]; for (int r = 0; r < 3; r++) { m[r * 4] = R[r * 3]; m[r * 4 + 1] = R[r * 3 + 1]; m[r * 4 + 2] = R[r * 3 + 2]; m[r * 4 + 3] = T[r]; }
                int same = 1; for (int q = 0; q < 12; q++) if (m[q] != wl[k][q]) { same = 0; break; }
                float a = same ? d - wang[k] : d; if (same) nwh++; else nwf++; if (a < 1e-5f && a > -1e-5f && same) continue;
                TURN_BY(a, o, m); for (int r = 0; r < 3; r++) { R[r * 3] = o[r * 4]; R[r * 3 + 1] = o[r * 4 + 1]; R[r * 3 + 2] = o[r * 4 + 2]; T[r] = o[r * 4 + 3]; } for (int q = 0; q < 12; q++) wl[k][q] = o[q]; wang[k] = d; }
            for (int b = 0; b < 90; b++) { float *m = (float *)(bones + 8 + b * 72), *L = pose_last[b];
                int same = 1; for (int q = 0; q < 12; q++) if (m[q] != L[q]) { same = 0; break; }
                float a = same ? d - bang[b] : d; if (same) nheld++; else nfresh++; if (a < 1e-5f && a > -1e-5f) { bang[b] = d; continue; }
                float o[12]; TURN_BY(a, o, m); for (int q = 0; q < 12; q++) { m[q] = o[q]; L[q] = o[q]; } bang[b] = d; }
            #undef TURN_BY
            if (nw - tlg > 2000) { tlg = nw; out("  [bodyturn] gap mrad "); fo(d); out("bones fresh/held "); dec(nfresh); out("/"); dec(nheld); out(" weapons fresh/held "); dec(nwf); out("/"); dec(nwh); out("\r\n"); nfresh = nheld = nwf = nwh = 0; } }
        else { g_body_gap = 0; static u32 tlo; if (nw - tlo > 2000) { tlo = nw; out("  [bodyturn] off: mouse "); dec(g_mouse_on); out(" input age "); dec(nw - g_ctl_tick); out(" sprint pose x1000 "); fo(g_pose_t); out("\r\n"); } } }
    {   /* Milestone 95 probe: which transform trails the aim while turning. Yaw (mrad) of the aim's right axis, bone 0 and 1 skin
           matrices, bone 0's part object, the character transform (vfunc +0x40); logged when aim and bone 0 differ > 3 degrees */
        static u32 nl, tl; u32 nw = GetTickCount(); float *A = (float *)(c + 0x5BC), *m0 = (float *)(bones + 8), *m1 = (float *)(bones + 8 + 72);
        float ya = atan2_(A[6], A[0]), y0 = atan2_(m0[8], m0[0]), d = ya - y0; while (d > 3.14159f) d -= 6.28318f; while (d < -3.14159f) d += 6.28318f;
        if (nl < 150 && (d > 0.052f || d < -0.052f) && nw - tl > 150) { tl = nw; nl++; u8 *p0 = *(u8 **)(bones + 4); float *wx = ((float *(__thiscall *)(void *))(*(u32 **)c)[0x40 / 4])(c);
            out("  [turnlag] aim "); fo(ya); out("bone0 "); fo(y0); out("bone1 "); fo(atan2_(m1[8], m1[0]));
            if (readable(p0 + 0x14, 0x24)) { float *R = (float *)(p0 + 0x14); out("part0 rows "); fo(atan2_(R[6], R[0])); out("cols "); fo(atan2_(R[2], R[0])); }
            out("xform "); fo(atan2_(wx[6], wx[0])); fo(atan2_(wx[2], wx[0])); out("+4A0 "); fo(*(float *)(c + 0x4A0)); out("+434 "); fo(*(float *)(c + 0x434)); out("+5E8 "); fo(*(float *)(c + 0x5E8)); fo(*(float *)(c + 0x5F0));
            out("| char fields near bone0:"); for (u32 o = 0; o < 0x1000; o += 4) { float *f = (float *)(c + o); if (o == 0x5BC) continue;
                if ((f[0] - m0[0]) * (f[0] - m0[0]) < 1e-6f && (f[1] - m0[1]) * (f[1] - m0[1]) < 1e-6f && (f[2] - m0[2]) * (f[2] - m0[2]) < 1e-6f) { out(" +"); hex(o); out("r"); }
                if ((f[0] - m0[0]) * (f[0] - m0[0]) < 1e-6f && (f[3] - m0[4]) * (f[3] - m0[4]) < 1e-6f && (f[6] - m0[8]) * (f[6] - m0[8]) < 1e-6f) { out(" +"); hex(o); out("c"); } }
            out("\r\n"); } }
    {   /* weapon probe (gunprobe.txt): the character field holding his current weapon, and the weapon's part objects */
        static u32 on = 2, done, t0; if (on == 2) on = fattr_cached("gunprobe.txt") != 0xFFFFFFFF;
        extern u8 *g_pweapon; if (on && done < 2 && g_mouse_on && g_pweapon) { u32 t = GetTickCount(); if (!t0) t0 = t; if (t - t0 > 4000 + done * 2000) { done++;
            u8 *hand = *(u8 **)(c + 0x3FC); float *hp = (float *)(hand + 0x38); out("  [gun] gun hand part "); hex((u32)hand); out(" at "); fo(hp[0]); fo(hp[1]); fo(hp[2]); out("\r\n");
            for (u32 o = 0; o < 4; o += 4) { u32 w = (u32)g_pweapon; for (u32 f = 0; f < 0x1000; f += 4) if (*(u32 *)(c + f) == w) { out("   char+"); hex(f); out(" holds it"); }
                out("   weapon "); hex(w); out("\r\n");
                int part_like(u8 *, float *);
                for (u32 q = 0; q < 0x800; q += 4) { u8 *p = *(u8 **)(w + q); if (part_like(p, hp)) { float *pp = (float *)(p + 0x38); out("     w+"); hex(q); out(" part "); hex((u32)p); out(" rel hand "); fo(pp[0] - hp[0]); fo(pp[1] - hp[1]); fo(pp[2] - hp[2]); out("\r\n"); } }
                float *wx = ((float *(__thiscall *)(void *))(*(u32 **)w)[0x40 / 4])((void *)w); out("     weapon vfunc40 xform pos rel hand "); fo(wx[9] - hp[0]); fo(wx[10] - hp[1]); fo(wx[11] - hp[2]); out(" ptr "); hex((u32)wx); out("\r\n"); } } } }
    { void joint_check(u8 *); extern float g_pose_t; if (g_pose_t < 0.001f) joint_check(bones); }   /* only on unposed bones */
    {   static u32 fp, tlf; u32 nf = GetTickCount(); if (nf - tlf > 1000) { tlf = nf; fp = fattr_cached("forcepose.txt") != 0xFFFFFFFF; } if (fp) { extern float g_pose_t; g_pose_t = 1.0f; } }   /* test: hold the sprint pose */
    int noctl = 0;   /* no player input (cutscene, mouse not captured): no poses, but the Razorback's left hand still holds the gun (Milestone 95) */
    {   extern u32 g_ctl_tick; if (GetTickCount() - g_ctl_tick > 300 && fattr_cached("forcepose.txt") == 0xFFFFFFFF) { extern float g_pose_t, g_aim_t; g_pose_t = 0; noctl = 1; } }
    {   extern float g_pose_t; extern u8 *g_gun_part; extern float g_gun_orig[12];
        extern float g_aim_t; static u32 noaimpose2 = 2; if (noaimpose2 == 2) noaimpose2 = fattr_cached("aimpose_on.txt") == 0xFFFFFFFF;   /* the aim pose is off unless aimpose_on.txt exists (user: more trouble than it was worth) */
        if (g_pose_t < 0.001f && (g_aim_t < 0.001f || noaimpose2) && g_gun_part && readable(g_gun_part + 0x14, 0x30)) {   /* both poses off */   /* the pose has ended: if the rifle part still holds our last output, put the animation's placement back */
            float *R = (float *)(g_gun_part + 0x14), *T = (float *)(g_gun_part + 0x38); int same = 1;
            for (int r = 0; r < 3 && same; r++) { if (R[r * 3] != gun_last[r * 4] || R[r * 3 + 1] != gun_last[r * 4 + 1] || R[r * 3 + 2] != gun_last[r * 4 + 2] || T[r] != gun_last[r * 4 + 3]) same = 0; }
            static u32 nst; if (same) { for (int r = 0; r < 3; r++) { R[r * 3] = g_gun_orig[r * 4]; R[r * 3 + 1] = g_gun_orig[r * 4 + 1]; R[r * 3 + 2] = g_gun_orig[r * 4 + 2]; T[r] = g_gun_orig[r * 4 + 3]; } if (nst++ < 5) out("  [pose] rifle part was still posed after the sprint: restored\r\n"); }
            g_gun_part = 0; }
        if (g_pose_t < 0.001f && (g_aim_t < 0.001f || noaimpose2)) { void held_choose(u8 *); held_choose(bones);
            {   /* Milestone 95: holding the Razorback (the MK-ASLT's type), the left hand slides back along the gun toward the right hand.
                   razorhand.txt "<back mm> <down mm>" (read every second). Applied once per frame (pose_last check). */
                static float hb = 484, hd2 = 51, hs = -50; static u32 th; u32 nh = GetTickCount(); if (nh - th > 1000) { th = nh; hb = 484; hd2 = 51; hs = -50;   /* at ease, tuned with the user: 48.4 cm back, 5.1 cm down, 5 cm to his left */
                    HANDLE f = CreateFileA("razorhand.txt", 0x80000000, 1, 0, 3, 0x80, 0);   /* "<back mm> <down mm> <right mm>" */
                    if (f != (HANDLE)-1) { char s[48] = {0}; DWORD n = 0; ReadFile(f, s, 47, &n, 0); CloseHandle(f); float v[3] = {hb, hd2, hs}, x = 0; int k = 0, neg = 0, any = 0;
                        for (DWORD i = 0; i <= n && k < 3; i++) { char ch = i < n ? s[i] : 0x20; if (ch == 0x2D) neg = 1; else if (ch >= 0x30 && ch <= 0x39) { x = x * 10 + (ch - 0x30); any = 1; } else if (any) { v[k++] = neg ? -x : x; x = 0; any = 0; neg = 0; } }
                        hb = v[0]; hd2 = v[1]; hs = v[2]; } }
                /* the Razorback in his hands: of the player's weapons, the MK-ASLT type whose rifle part is nearest the right wrist
                   (within 60 cm). g_held_weapon flipped between guns, and the hand's target jumped ~30 cm between frames. */
                extern u8 *g_pweapons[4]; u8 *hw = 0; int rz = 0;
                { float *Wr = part_pos(bones, 57), best = 0.36f;   /* the held gun's origin is ~34 cm from the wrist; nearest within 60 cm */ if (Wr) for (int k = 0; k < 4; k++) { u8 *w = g_pweapons[k]; if (!w || !readable(w + 0x228, 4) || !readable(w + 0x6C, 4)) continue;
                    u8 *ty = *(u8 **)(w + 0x228), *p = *(u8 **)(w + 0x6C); if (!ty || !readable(ty, 0x100) || !(*(u32 *)(ty + 0xE4) == 30 && *(float *)(ty + 0xCC) > 10.4f && *(float *)(ty + 0xCC) < 10.5f)) continue;
                    if (!readable(p + 0x38, 12)) continue; float *P = (float *)(p + 0x38), d2 = (P[0] - Wr[0]) * (P[0] - Wr[0]) + (P[1] - Wr[1]) * (P[1] - Wr[1]) + (P[2] - Wr[2]) * (P[2] - Wr[2]);
                    if (d2 < best) { best = d2; hw = w; rz = 1; } } }
                /* weapon swaps: the hand lets go (from the switch press for 1.5 s, or while the gun is off its usual ~34 cm from the
                   wrist) and eases back on afterwards (in ~0.3 s, out ~0.1 s) */
                static float lh_t; static u32 lh_tl; { extern u32 g_switch_tick; u32 nq = GetTickCount(); float dtq = lh_tl ? (nq - lh_tl) * 0.001f : 0; lh_tl = nq; if (dtq > 0.1f) dtq = 0.1f;
                    float *Wr = part_pos(bones, 57); int near_ = 0; if (rz && Wr) { u8 *p = *(u8 **)(hw + 0x6C); float *P = (float *)(p + 0x38); near_ = (P[0] - Wr[0]) * (P[0] - Wr[0]) + (P[1] - Wr[1]) * (P[1] - Wr[1]) + (P[2] - Wr[2]) * (P[2] - Wr[2]) < 0.45f * 0.45f; }
                    int want = rz && near_ && !(g_switch_tick && nq - g_switch_tick < 1500); float rt = want ? 3.5f : 10.0f, a = dtq * rt; if (a > 1) a = 1;
                    lh_t += ((want ? 1.0f : 0.0f) - lh_t) * a; if (!want && lh_t < 0.02f) lh_t = 0;
                    {   /* probe: the hold while aiming or firing */
                        extern u32 g_aiming; int view_key(int); static u32 tlq, nq2; int fire = view_key(0x01);
                        if ((g_aiming || fire) && nq2 < 10 && nq - tlq > 400) { tlq = nq; nq2++; float dd = 0; if (rz && Wr) { u8 *p = *(u8 **)(hw + 0x6C); float *P = (float *)(p + 0x38); dd = sqrt_((P[0] - Wr[0]) * (P[0] - Wr[0]) + (P[1] - Wr[1]) * (P[1] - Wr[1]) + (P[2] - Wr[2]) * (P[2] - Wr[2])); }
                            out("  [lhold] aim "); dec(g_aiming); out(" fire "); dec((u32)fire); out(" razor "); dec((u32)rz); out(" gun-wrist mm "); dec((u32)(dd * 1000)); out(" hold x1000 "); dec((u32)(lh_t * 1000)); out("\r\n"); } }
                    if (lh_t <= 0) rz = 0; }
                float *m56 = (float *)(bones + 8 + 56 * 72); static float ikl[12]; int done = 1; for (int q = 0; q < 12; q++) if (m56[q] != ikl[q]) { done = 0; break; }
                g_ik_skin = fattr_cached("razorhand_parts.txt") == 0xFFFFFFFF;   /* A/B: the old part-object joints */
                float WLv[3], WRv[3], SLv[3], ELv[3], *WL = 0, *WR = 0, *SL = 0, *EL = 0, *t;
                if ((t = part_pos(bones, 56))) { for (int k = 0; k < 3; k++) WLv[k] = t[k]; WL = WLv; } if ((t = part_pos(bones, 57))) { for (int k = 0; k < 3; k++) WRv[k] = t[k]; WR = WRv; }
                if ((t = part_pos(bones, 28))) { for (int k = 0; k < 3; k++) SLv[k] = t[k]; SL = SLv; } if ((t = part_pos(bones, 51))) { for (int k = 0; k < 3; k++) ELv[k] = t[k]; EL = ELv; }
                if (rz && !done && (hb != 0 || hd2 != 0) && WL && WR && SL && EL && fattr_cached("razorback.txt") != 0xFFFFFFFF) {
                    float d[3] = {WR[0] - WL[0], WR[1] - WL[1], WR[2] - WL[2]}, l = sqrt_(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
                    /* the hand is held at a fixed place on the gun: captured once in the rifle part's frame (+0x14 rotation rows, +0x38
                       position) while he stands calmly, then followed every frame, so the turn animations no longer move it */
                    u8 *gp = readable(hw + 0x6C, 4) ? *(u8 **)(hw + 0x6C) : 0; if (gp && !readable(gp + 0x14, 0x30)) gp = 0;
                    /* captured once (calm, at ease) in the rifle part's frame: the animation's wrist B and the three offset directions
                       (back along the gun = toward the right wrist, down, the character's right); then per frame
                       spot = B + back x b + down x d + right x r, with (b, d, r) blended between at ease (razorhand.txt) and at the ready
                       (razorhand_ready.txt) by how closely the barrel points along the aim (ready: within ~10 degrees; at ease: beyond ~25) */
                    static u8 *cw; static float Bp[3], Vb[3], Vd[3], Vr[3], Vz[3], Lr[9]; static u32 hold0; extern float g_body_gap; u32 nn = GetTickCount();
                    static float rb = 408, rd = 51, rs = -177; static u32 trd; if (nn - trd > 1000) { trd = nn; rb = 408; rd = 51; rs = -177; HANDLE f = CreateFileA("razorhand_ready.txt", 0x80000000, 1, 0, 3, 0x80, 0);
                        if (f != (HANDLE)-1) { char s[48] = {0}; DWORD n = 0; ReadFile(f, s, 47, &n, 0); CloseHandle(f); float v[3] = {rb, rd, rs}, x = 0; int k = 0, neg = 0, any = 0;
                            for (DWORD i = 0; i <= n && k < 3; i++) { char ch = i < n ? s[i] : 0x20; if (ch == 0x2D) neg = 1; else if (ch >= 0x30 && ch <= 0x39) { x = x * 10 + (ch - 0x30); any = 1; } else if (any) { v[k++] = neg ? -x : x; x = 0; any = 0; neg = 0; } }
                            rb = v[0]; rd = v[1]; rs = v[2]; } }
                    if (cw != hw) { cw = 0; if (!hold0) hold0 = nn; }
                    if (l > 0.05f && l < 1.0f && gp) { float T[3], RH[9], pole[3], *GR = (float *)(gp + 0x14), *GT = (float *)(gp + 0x38);
                        int at_ease; { float *Am = (float *)(c + 0x5BC), cz0 = GR[2] * -Am[2] + GR[5] * -Am[5] + GR[8] * -Am[8]; if (cz0 < 0) cz0 = -cz0; at_ease = cz0 < 0.9f || GT[1] - SL[1] < -0.31f; }
                        if (!cw && !noctl && at_ease && nn - hold0 > 500 && g_body_gap < 0.03f && g_body_gap > -0.03f) {   /* captured only in play (an intro/cutscene pose gave a bad base) and at ease (a capture at the ready shifted every spot) */
                            float GRt[9], RHw[9], dl[3], w3[3]; m3t(GRt, GR);
                            for (int k = 0; k < 3; k++) dl[k] = WL[k] - GT[k]; mat3_vec(Bp, GRt, dl);
                            for (int k = 0; k < 3; k++) w3[k] = d[k] / l; mat3_vec(Vb, GRt, w3);
                            Vz[0] = 0; Vz[1] = 0; Vz[2] = Vb[2] < 0 ? -1.0f : 1.0f;   /* at ease, "back" runs along the barrel (local Z) toward the stock side: at ease the wrists sit side by side */
                            w3[0] = 0; w3[1] = -1; w3[2] = 0; mat3_vec(Vd, GRt, w3);
                            { float *Am = (float *)(c + 0x5BC), rx = Am[0], rzz = Am[6], rl = sqrt_(rx * rx + rzz * rzz); w3[0] = rl > 1e-3f ? rx / rl : 1; w3[1] = 0; w3[2] = rl > 1e-3f ? rzz / rl : 0; mat3_vec(Vr, GRt, w3); }
                            rows3(RHw, m56); m3mul(Lr, GRt, RHw);
                            cw = hw; hold0 = 0; out("  [razor] left hand base captured on the gun at "); fo(Bp[0] * 1000); fo(Bp[1] * 1000); fo(Bp[2] * 1000); out("\r\n"); }
                        if (!cw) goto lh_end;
                        float wr; {   /* readiness: |cos| between the barrel (local Z) and the aim's forward */
                            float *Am = (float *)(c + 0x5BC), z3[3] = {GR[2], GR[5], GR[8]}, cz = z3[0] * -Am[2] + z3[1] * -Am[5] + z3[2] * -Am[8]; if (cz < 0) cz = -cz;
                            /* hysteresis: ready once within ~14 degrees; at ease only after more than ~32 degrees for 0.25 s (recoil
                               shook the barrel between 0.92 and 1.0 and the hand slid between the two spots) */
                            /* and the gun raised: its origin 21-27 cm below the left shoulder at the ready, 32-48 cm at ease (the barrel alone
                               also matched the aim at ease when the camera was the game's own) */
                            float gh = GT[1] - SL[1];
                            static int rdy; static u32 tlow; if (cz > 0.97f && gh > -0.29f) { rdy = 1; tlow = 0; } else if (cz < 0.85f || gh < -0.31f) { if (!tlow) tlow = nn; if (nn - tlow > 250) rdy = 0; } else tlow = 0;
                            wr = rdy ? 1.0f : 0.0f;
                            static float sw; static u32 tsw; float dts = tsw ? (nn - tsw) * 0.001f : 0; tsw = nn; if (dts > 0.1f) dts = 0.1f; float al = dts * 6.0f; if (al > 1) al = 1; sw += (wr - sw) * al; wr = sw;
                            static u32 tlr, nlr; if (nlr < 400 && nn - tlr > 250) { tlr = nn; nlr++; extern u32 g_aiming; int view_key(int);
                                out("  [ready] barrel.aim x1000 "); dec((u32)(cz * 1000)); out(" ready x1000 "); dec((u32)(wr * 1000)); out(" barrel y x1000 "); fo(z3[1]); out("aim fwd y x1000 "); fo(-Am[5]);
                                out("gun above L shoulder mm "); fo(GT[1] - SL[1]); out("aim "); dec(g_aiming); out(" fire "); dec((u32)view_key(0x01)); out("\r\n"); } }
                        /* every frame from the animation's own left wrist in the gun's frame (no one-time anchor: one recorded in the other
                           stance shifted every spot), then the stance's offsets: back along the barrel toward the right hand, down, right */
                        {   float GRt[9], dl[3], Wg[3], w3[3], Dg[3], Rg[3], Zg[3] = {0, 0, 1}; m3t(GRt, GR);
                            for (int k = 0; k < 3; k++) dl[k] = WL[k] - GT[k]; mat3_vec(Wg, GRt, dl);
                            for (int k = 0; k < 3; k++) dl[k] = WR[k] - WL[k]; mat3_vec(w3, GRt, dl); if (w3[2] < 0) Zg[2] = -1;
                            w3[0] = 0; w3[1] = -1; w3[2] = 0; mat3_vec(Dg, GRt, w3);
                            { float *Am = (float *)(c + 0x5BC), rx = Am[0], rzz = Am[6], rl = sqrt_(rx * rx + rzz * rzz); w3[0] = rl > 1e-3f ? rx / rl : 1; w3[1] = 0; w3[2] = rl > 1e-3f ? rzz / rl : 0; mat3_vec(Rg, GRt, w3); }
                            float Lp[3]; for (int k = 0; k < 3; k++) { float le = Wg[k] + (Zg[k] * hb + Dg[k] * hd2 + Rg[k] * hs) * 0.001f, lr = Wg[k] + (Zg[k] * rb + Dg[k] * rd + Rg[k] * rs) * 0.001f; Lp[k] = le + (lr - le) * wr; }
                            mat3_vec(T, GR, Lp); for (int k = 0; k < 3; k++) T[k] += GT[k]; }
                        rows3(RH, m56);   /* the animation's own hand rotation */
                        (void)Bp; (void)Vb; (void)Vd; (void)Vr; (void)Vz; (void)Lr;
                        for (int k = 0; k < 3; k++) pole[k] = EL[k] - SL[k];
                        ik_arm(bones, up_l, sizeof up_l, fa_l, sizeof fa_l, hd_l, sizeof hd_l, T, RH, pole, lh_t);
                        if (lh_t > 0.99f) for (int it = 0; it < 3; it++) ik_arm(bones, up_l, sizeof up_l, fa_l, sizeof fa_l, hd_l, sizeof hd_l, T, RH, pole, 1.0f);   /* the first solve lands 1-10 cm off: repeat from where it ended */
                        for (int q = 0; q < 12; q++) ikl[q] = m56[q];
                        {   /* probe: the hand's distance from its target after the IK, the target's reach, and how far the gun moved
                               relative to the left shoulder since the last frame (mm, largest per 2 s) */
                            static float mxe, mxg, mxr, lg[3]; static u32 tlh; float *Wa = part_pos(bones, 56), e = 0, g = 0, rr = 0;
                            if (Wa) { float q0 = Wa[0] - T[0], q1 = Wa[1] - T[1], q2 = Wa[2] - T[2]; e = sqrt_(q0 * q0 + q1 * q1 + q2 * q2); }
                            { float r0 = GT[0] - SL[0], r1 = GT[1] - SL[1], r2 = GT[2] - SL[2]; float g0 = r0 - lg[0], g1 = r1 - lg[1], g2 = r2 - lg[2]; g = sqrt_(g0 * g0 + g1 * g1 + g2 * g2); lg[0] = r0; lg[1] = r1; lg[2] = r2;
                              float t0 = T[0] - SL[0], t1 = T[1] - SL[1], t2 = T[2] - SL[2]; rr = sqrt_(t0 * t0 + t1 * t1 + t2 * t2); }
                            if (e > mxe) mxe = e; if (g > mxg && g < 0.5f) mxg = g; if (rr > mxr) mxr = rr;
                            static u32 lhlog = 2; if (lhlog == 2) lhlog = fattr_cached("lefthandlog.txt") != 0xFFFFFFFF;
                            if (lhlog && nn - tlh > 2000) { tlh = nn; out("  [lefthand] off target mm "); dec((u32)(mxe * 1000)); out(" gun move vs shoulder per frame mm "); dec((u32)(mxg * 1000)); out(" farthest target from shoulder mm "); dec((u32)(mxr * 1000)); out("\r\n"); mxe = mxg = mxr = 0; } } } }
                lh_end: g_ik_skin = 0; }
            if (!noaimpose2) { void grip_try(u8 *); grip_try(bones); } } }   /* only while both poses are off: the two-handed grip whenever both hands are on the rifle */
    if (noctl) return;
    {   extern float g_pose_t; static u32 nopose = 2; if (nopose == 2) nopose = fattr_cached("nosprintpose.txt") != 0xFFFFFFFF;
        extern float g_aim_t; static u32 noaimpose = 2; if (noaimpose == 2) noaimpose = fattr_cached("aimpose_on.txt") == 0xFFFFFFFF;
        if (!on && !noaimpose && g_aim_t > 0.001f && g_pose_t < 0.001f) {   /* Milestone 93: shouldered aim (pose_aim) */
            static u32 tt; u32 now = GetTickCount(); if (now - tt > 1000) { tt = now; HANDLE f = CreateFileA("aimpose.txt", 0x80000000, 1, 0, 3, 0x80, 0);
                if (f != (HANDLE)-1) { char s[48] = {0}; DWORD n = 0; ReadFile(f, s, 47, &n, 0); CloseHandle(f); float v[3] = {aim_butt * 1000, aim_up * 1000, aim_side * 1000}, x = 0; int k = 0, neg = 0, any = 0;
                    for (DWORD i = 0; i <= n && k < 3; i++) { char ch = i < n ? s[i] : 0x20; if (ch == 0x2D) neg = 1; else if (ch >= 0x30 && ch <= 0x39) { x = x * 10 + (ch - 0x30); any = 1; } else if (any) { v[k++] = neg ? -x : x; x = 0; any = 0; neg = 0; } }
                    aim_butt = v[0] * 0.001f; aim_up = v[1] * 0.001f; aim_side = v[2] * 0.001f; } }   /* aimpose.txt: butt behind the wrist, up, side (mm) */
            float *A = (float *)(c + 0x5BC), ax[3] = {A[0], A[3], A[6]}; pose_aim(bones, ax, g_aim_t); return; }
        {   /* weapon switch: the held gun leaves the right hand (its origin is normally ~34 cm from the wrist); no pose for 0.6 s
               (the switch animation moved the guns and the left arm while the pose was grabbing them) */
            static u32 sw_until; u32 nw = GetTickCount(); extern u8 *g_held_weapon; float *Wr = part_pos(bones, 57);
            if (g_held_weapon && Wr && readable(g_held_weapon + 0x6C, 4)) { u8 *p = *(u8 **)(g_held_weapon + 0x6C);
                if (readable(p + 0x38, 12)) { float *P = (float *)(p + 0x38), Pf[3] = {P[0], P[1], P[2]};
                    { extern float g_gun_orig[12]; int same = 1; for (int r = 0; r < 3 && same; r++) if (P[r] != gun_last[r * 4 + 3]) same = 0; if (same) { Pf[0] = g_gun_orig[3]; Pf[1] = g_gun_orig[7]; Pf[2] = g_gun_orig[11]; } }
                    float d2 = (Pf[0] - Wr[0]) * (Pf[0] - Wr[0]) + (Pf[1] - Wr[1]) * (Pf[1] - Wr[1]) + (Pf[2] - Wr[2]) * (Pf[2] - Wr[2]);
                    extern float g_held_base; float lim = g_held_base + 0.30f; if (lim < 0.55f) lim = 0.55f;   /* relative to this gun's own resting distance (the minigun is carried low) */
                    if (d2 > lim * lim) { if (nw >= sw_until) out("  [pose] weapon switch: pose off\r\n"); sw_until = nw + 600; } } }
            {   /* the switch: only the gun arm lets go (its own weight, eased), so the game's reach animation plays while the left arm keeps swinging */
                extern u32 g_switch_tick; extern float g_gunarm_t; int sw = (g_switch_tick && nw - g_switch_tick < 1500) || nw < sw_until;
                static s64 qf, lq; s64 qn; if (!qf) QueryPerformanceFrequency(&qf); QueryPerformanceCounter(&qn); float dts = lq ? (float)(qn - lq) / (float)qf : 0; lq = qn; if (dts > 0.1f) dts = 0.1f;
                float tg = sw ? 0.0f : 1.0f, rate = sw ? 12.0f : 5.0f, a2 = dts * rate; if (a2 > 1) a2 = 1; g_gunarm_t += (tg - g_gunarm_t) * a2; if (sw && g_gunarm_t < 0.02f) g_gunarm_t = 0;
                if (g_gunarm_t < 0.02f) { void held_choose(u8 *); held_choose(bones); }   /* the gun arm is not posed: pick up the new weapon in his hand */ } }
        if (!on && !nopose && g_pose_t > 0.001f) { float *A = (float *)(c + 0x5BC), ax[3] = {A[0], A[3], A[6]};   /* Milestone 93: sprint pose */
            {   /* the body's own right axis (shoulder line, horizontal): the model turns a little behind the aim, so poses built on the
                   aim's axes lagged or led the torso while turning */
                /* from the root bone (Bip01, 1): its world rotation's X column is the model's right (the shoulder line twisted with every stride) */
                float *m1 = (float *)(bones + 8 + 1 * 72); float sx = m1[0], sz = m1[8], sl = sqrt_(sx * sx + sz * sz);
                float al2 = sqrt_(ax[0] * ax[0] + ax[2] * ax[2]); float dax = al2 > 1e-3f && sl > 1e-3f ? (sx * ax[0] + sz * ax[2]) / (sl * al2) : 0;
                if (dax > -0.707f && dax < 0.707f) sl = 0;   /* more than 45 degrees from the aim's right axis: not trusted, keep the aim's */
                if (sl > 1e-3f) { sx /= sl; sz /= sl; if (sx * ax[0] + sz * ax[2] < 0) { sx = -sx; sz = -sz; }
                    static float smx, smz; static u32 st; u32 nw = GetTickCount(); if (nw - st > 300) { smx = sx; smz = sz; } st = nw;   /* light smoothing */
                    smx += (sx - smx) * 0.5f; smz += (sz - smz) * 0.5f; float l2 = sqrt_(smx * smx + smz * smz); if (l2 > 1e-3f) { ax[0] = smx / l2; ax[1] = 0; ax[2] = smz / l2; } } }
            float fwd[3] = {ax[2], 0, -ax[0]}; { if (fwd[0] * -A[2] + fwd[2] * -A[8] < 0) { fwd[0] = -fwd[0]; fwd[2] = -fwd[2]; } } float ph = leg_phase(bones, fwd), D = 0.0174533f * g_pose_t;
            static float sel = 150.0f, sab = -100.0f;   /* hand 15 cm above the shoulder; elbow 10 cm out (user) */ static u32 st2; u32 now2 = GetTickCount(); if (now2 - st2 > 1000) { st2 = now2; HANDLE f = CreateFileA("sprintpose.txt", 0x80000000, 1, 0, 3, 0x80, 0);
                if (f != (HANDLE)-1) { char s[40] = {0}; DWORD n = 0; ReadFile(f, s, 39, &n, 0); CloseHandle(f); float v[2] = {sel, sab}, x = 0; int k = 0, neg = 0, any = 0;
                    for (DWORD i = 0; i <= n && k < 2; i++) { char ch = i < n ? s[i] : 0x20; if (ch == 0x2D) neg = 1; else if (ch >= 0x30 && ch <= 0x39) { x = x * 10 + (ch - 0x30); any = 1; } else if (any) { v[k++] = neg ? -x : x; x = 0; any = 0; neg = 0; } }
                    sel = v[0]; sab = v[1]; { extern float g_hand_h; g_hand_h = sel * 0.001f; } { float v3 = 0; int k3 = 0, ng = 0, an = 0; float x3 = 0; for (DWORD i = 0; i <= n; i++) { char ch = i < n ? s[i] : 0x20; if (ch == 0x2D) ng = 1; else if (ch >= 0x30 && ch <= 0x39) { x3 = x3 * 10 + (ch - 0x30); an = 1; } else if (an) { if (++k3 == 3) v3 = ng ? -x3 : x3; x3 = 0; an = 0; ng = 0; } } g_twist = v3 * 0.0174533f; } } }
            { extern float g_gunarm_t; (void)sel; if (g_gunarm_t > 0.001f) pose_gun_arm(bones, ax, sab * 0.001f, g_pose_t * g_gunarm_t); }   /* sprintpose.txt second value: elbow pulled in toward the chest, mm (default 60) */
            static float lb = 85, ls = 60, lt2 = 60, lr = -70, lbk = 60, lab = 15;   /* Milestone 95: more bend, less sway (user) */ static u32 tl3; u32 n3 = GetTickCount(); if (n3 - tl3 > 1000) { tl3 = n3; HANDLE f = CreateFileA("leftpose.txt", 0x80000000, 1, 0, 3, 0x80, 0);
                if (f != (HANDLE)-1) { char s[48] = {0}; DWORD n = 0; ReadFile(f, s, 47, &n, 0); CloseHandle(f); float v[6] = {lb, ls, lt2, lr, lbk, lab}, x = 0; int k = 0, neg = 0, any = 0;
                    for (DWORD i = 0; i <= n && k < 6; i++) { char ch = i < n ? s[i] : 0x20; if (ch == 0x2D) neg = 1; else if (ch >= 0x30 && ch <= 0x39) { x = x * 10 + (ch - 0x30); any = 1; } else if (any) { v[k++] = neg ? -x : x; x = 0; any = 0; neg = 0; } }
                    lb = v[0]; ls = v[1]; lt2 = v[2]; lr = v[3]; lbk = v[4]; lab = v[5]; } }
            {   /* smoothed: the leg phase jumps during quick turning steps */
                if (ph > 0.6f) ph = 0.6f; if (ph < -0.6f) ph = -0.6f;
                { float a0 = lr + ls * ph; (void)a0; }
                static float sm_sh, sm_el; static u32 st; u32 nw = GetTickCount(); float a_sh = lr + ls * ph, a_el = lb - lbk * (ph < 0 ? (-ph * 2.0f > 1.0f ? 1.0f : -ph * 2.0f) : 0.0f);
                {   static s64 qf, lq; s64 qn; if (!qf) QueryPerformanceFrequency(&qf); QueryPerformanceCounter(&qn); float dts = lq ? (float)(qn - lq) / (float)qf : 1.0f; lq = qn;
                    if (nw - st > 300 || dts > 0.3f) { sm_sh = a_sh; sm_el = a_el; } else { float al = dts / (dts + 0.06f); sm_sh += (a_sh - sm_sh) * al; sm_el += (a_el - sm_el) * al; } }   /* time-based (60 ms), not per call */
                st = nw; if (sm_sh < -100.0f) sm_sh = -100.0f; if (sm_sh > -20.0f) sm_sh = -20.0f;   /* never behind and up (it read as flung out sideways) */
                {   /* jump probe: big frame-to-frame changes of the swing, with its inputs */
                    static float last_sh, last_ax0, last_ax2, lS[3]; static u32 nj; float *Sq = part_pos(bones, 28);
                    if (nj < 40 && (sm_sh - last_sh > 4 || last_sh - sm_sh > 4 || (Sq && ((Sq[0] - lS[0]) * (Sq[0] - lS[0]) + (Sq[2] - lS[2]) * (Sq[2] - lS[2])) > 0.0025f))) { nj++;
                        out("  [swingjump] sh "); fo(last_sh); out("-> "); fo(sm_sh); out("raw "); fo(a_sh); out("ph "); fo(ph); out("ax "); fo(last_ax0); fo(last_ax2); out("-> "); fo(ax[0]); fo(ax[2]);
                        if (Sq) { out("shoulder moved "); fo(Sq[0] - lS[0]); fo(Sq[2] - lS[2]); } out("\r\n"); }
                    last_sh = sm_sh; last_ax0 = ax[0]; last_ax2 = ax[2]; if (Sq) for (int k = 0; k < 3; k++) lS[k] = Sq[k]; }
                {   /* on the backswing the arm also swings out from the side (away from the hip) */
                    float back = ph < 0 ? (-ph * 2.0f > 1.0f ? 1.0f : -ph * 2.0f) : 0.0f; g_abd = -lab * back * 0.0174533f * g_pose_t; }
                g_htwist = lt2 * D; pose_arm(bones, arm_l, sizeof arm_l, fore_l, sizeof fore_l, sm_sh * D, sm_el * D, ax, 0); g_htwist = 0; g_abd = 0; }   /* the forearm straightens on the backswing (lbk) so it clears the torso */   /* leftpose.txt: bend, sway, hand twist, rest angle (degrees) */
            { static u32 n; if (n < 20 && (GetTickCount() & 0x1FF) < 20) { n++; out("  [pose] right leg phase x1000 "); fo(ph); out("\r\n"); } }
            return; } }
    if (!on) return; float *A = (float *)(c + 0x5BC), ax[3] = {A[0], A[3], A[6]};
    if (ar != 0) pose_chain(bones, 0, ar, ax); if (al != 0) pose_chain(bones, 1, al, ax); }
__attribute__((naked)) static void bone_stub(void) { __asm__ volatile(
    "pushal\n\t pushl 44(%esp)\n\t pushl 44(%esp)\n\t pushl 44(%esp)\n\t call _bone_log\n\t call _hip_undo\n\t call _pose_apply\n\t call _hip_apply\n\t addl $12, %esp\n\t popal\n\t"
    "pushl %ebp\n\t movl %esp, %ebp\n\t subl $0x904, %esp\n\t pushl $0x95469\n\t ret"); }
/* Milestone 95: the body turns with the aim. Character_Update (0x11D7F7) turns the body heading +0x434 toward the target
   +0x4A0 (set just before by 0x119FA0: from the aim while moving, left alone standing) by at most
   min(|gap| x 0.64, 1) x +0x5FC x dt, then rebuilds the character transform from it. For the player the target is the
   aim's heading (pi - aim yaw) and +0x5FC (a rate set per frame by 0x11E950) is 1000, so the step is the whole gap.
   bodylag.txt = the game's own turning. */
/* Dec 6 (user: "the camera lock and body rotation fix disabled for Flint, I want to test something"): Flint (combat skill 2, type +0x324) keeps the game's own body turn and
   camera turn rate, online and offline, and her picture is not turned ahead. Since v0.122 off by default: noflintturn.txt = the game's turning for her */
int is_flint(u8 *c) { u8 *ty = c && readable(c + 0xC, 4) ? *(u8 **)(c + 0xC) : 0; return ty && readable(ty + 0x324, 4) && *(u32 *)(ty + 0x324) == 2 && fattr_cached("noflintturn.txt") != 0xFFFFFFFF; }   /* Dec 6 (v0.122): Flint has the turning fixes by default (her special uses the game camera); noflintturn.txt = off (both PCs alike online) */
#include "strafe.h"
void body_target(u8 *c, float dt) {
    static u32 off = 2, tl; u32 nw = GetTickCount(); if (nw - tl > 1000) { tl = nw; off = fattr_cached("bodylag.txt") != 0xFFFFFFFF; }
    int net_body(u8 *); if (g_online ? !net_body(c) : off || c != (u8 *)g_player_char || !g_mouse_on || lock_mode() || is_flint(c)) { sf_clear(c); return; }   /* (Flint's lock-on special: the game turns her, as online since v0.121) */ if (*(u32 *)(c + 0x604) || *(u32 *)(c + 0x638)) { sf_clear(c); return; }
    float *A = (float *)(c + 0x5BC), h = 3.14159265f - atan2_ext(A[6], A[0]); if (sf_ours(c)) h -= sf_update(c, dt); while (h < 0) h += 6.2831853f; while (h >= 6.2831853f) h -= 6.2831853f;
    *(float *)(c + 0x4A0) = h; *(float *)(c + 0x5FC) = 1000.0f; }
__attribute__((naked)) static void body_stub(void) { __asm__ volatile(
    "movl 0xc(%esp), %esi\n\t pushal\n\t pushl 8(%ebp)\n\t pushl %esi\n\t call _body_target\n\t addl $8, %esp\n\t popal\n\t flds 0x4a0(%esi)\n\t pushl $0x11D801\n\t ret"); }
/* Milestone 96: widescreen in the game itself. A camera's projection object holds the half-extents of the view at unit distance:
   +0x24 horizontal (1.0), +0x28 vertical (0.75; the game keeps +0x28 = +0x24 x 0.75 and the aspect +0x2c = 4/3). 0x6AB30 builds
   the projection from the viewport and +0x24, 0x6AD00 the left/right culling planes from +0x24, 0x6AD90 the top/bottom ones
   from +0x28. Hooked at both +0x24 users: a 4:3 object gets +0x24 = +0x28 x aspect, so the vertical view stays and the
   horizontal view (and its culling) widens; the 640x480 frame is then shown stretched to the wide window.
   aspect.txt: the aspect (e.g. 1.6 for 16:10; default 16:9 = 1.7778); nowide.txt: off. */
static float g_aspect = 0;
void cam_widen(u8 *pr) {
    if (g_aspect == 0) { g_aspect = 1.7777778f; IMP HANDLE WINAPI CreateFileA(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE); IMP BOOL WINAPI ReadFile(HANDLE, void *, DWORD, DWORD *, void *); IMP BOOL WINAPI CloseHandle(HANDLE);
        if (fattr_cached("nowide.txt") != 0xFFFFFFFF) g_aspect = 1.3333333f;
        else { HANDLE f = CreateFileA("aspect.txt", 0x80000000, 1, 0, 3, 0x80, 0); if (f != (HANDLE)-1) { char t[16] = {0}; DWORD n = 0; ReadFile(f, t, 15, &n, 0); CloseHandle(f);
            float v = 0, sc = 0; for (DWORD i = 0; i < n; i++) { if (t[i] >= 0x30 && t[i] <= 0x39) { if (sc) { v += (t[i] - 0x30) * sc; sc *= 0.1f; } else v = v * 10 + (t[i] - 0x30); } else if (t[i] == '.') sc = 0.1f; } if (v > 1.0f && v < 4.0f) g_aspect = v; } }
        out("  [wide] aspect x1000 "); dec((u32)(g_aspect * 1000)); out("\r\n"); }
    if (!readable(pr + 0x24, 8) || g_aspect <= 1.34f) return; float *h = (float *)(pr + 0x24), *v = (float *)(pr + 0x28);
    /* per object, what was set last: the gameplay camera recomputes +0x28 = +0x24 x 0.75 every frame, so widening its own output
       again made the view grow each frame (the world vanished into fog). That feedback is undone instead. */
    static u8 *obj[16]; static float lh[16], lv[16]; static u32 nob; int k = 0; while (k < (int)nob && obj[k] != pr) k++;
    if (k == (int)nob) { if (nob < 16) { obj[nob] = pr; lh[nob] = lv[nob] = 0; nob++; } else k = (int)(pr - (u8 *)0) % 16, obj[k] = pr, lh[k] = lv[k] = 0; }
    float d1 = *h - lh[k], d2 = *v - lh[k] * 0.75f, d3 = *v - lv[k];
    if (lh[k] > 0 && d1 > -1e-5f && d1 < 1e-5f && d3 > -1e-5f && d3 < 1e-5f) return;                 /* still what we set */
    if (lh[k] > 0 && d1 > -1e-5f && d1 < 1e-5f && d2 > -1e-5f && d2 < 1e-5f) { *v = lv[k]; return; } /* the game recomputed +0x28 from our +0x24: put it back */
    if (*v > 0.0001f) { float r = *h / *v; if (r > 1.32f && r < 1.345f) { *h = *v * g_aspect; lh[k] = *h; lv[k] = *v; } } }
/* Milestone 99 fix: the widening above stayed in the game's camera object, and the game's sprint zoom scales the value it finds
   there: each sprint multiplied the view by another 4:3 -> 16:9 step (the view kept pulling further back). Now +0x24 is widened
   only while 0x6AB30 / 0x6AD00 run (both end in a plain ret): the caller's return address is swapped for widen_after, which puts
   the game's own value back. oldwide.txt = the old persistent widening. */
static u32 g_wret[16]; static u8 *g_wobj[16]; static float g_wsave[16], g_wset[16]; static u32 g_wd;
void widen_begin(u8 *pr, u32 ret) {
    u32 d = g_wd < 16 ? g_wd : 15; g_wret[d] = ret; g_wobj[d] = 0;
    if (g_aspect == 0) cam_widen((u8 *)0);   /* reads aspect.txt once (and returns: no object) */
    if (readable(pr + 0x24, 8) && g_aspect > 1.34f) { float *h = (float *)(pr + 0x24), *v = (float *)(pr + 0x28);
        if (*v > 0.0001f) { float r = *h / *v; if (r > 1.32f && r < 1.345f) { g_wobj[d] = pr; g_wsave[d] = *h; *h = *v * g_aspect; g_wset[d] = *h; } }
        {   static u8 *lo[8]; static float lh[8]; static u32 tl, nl; u32 k = 0; while (k < 8 && lo[k] && lo[k] != pr) k++; if (k == 8) k = 0;
            float hv = g_wobj[d] ? g_wsave[d] : *h; u32 now = GetTickCount();
            if (nl < 300 && (lo[k] != pr || hv > lh[k] * 1.01f || hv < lh[k] * 0.99f || now - tl > 5000)) { nl++; tl = now; lo[k] = pr; lh[k] = hv;
                out("  [widen] obj "); hex((u32)pr); out(" ret "); hex(ret); out(" depth "); dec(g_wd); out(" h "); fo(hv); out("v "); fo(*v); out("aspect +2c "); fo(v[1]); out(g_wobj[d] ? "widened to " : "left "); fo(*h); out("\r\n"); } } }
    if (g_wd < 16) g_wd++; }
u32 widen_end(void) { if (g_wd) g_wd--; u32 d = g_wd;
    { static u32 n; if (n < 12 && g_wobj[d]) { n++; out("  [widen-end] obj "); hex((u32)g_wobj[d]); out(" h now "); fo(*(float *)(g_wobj[d] + 0x24)); out("set "); fo(g_wset[d]); out("saved "); fo(g_wsave[d]); out("ret "); hex(g_wret[d]); out("\r\n"); } }
    if (g_wobj[d] && readable(g_wobj[d] + 0x24, 4)) { float *h = (float *)(g_wobj[d] + 0x24); u32 a = *(u32 *)h, b = *(u32 *)&g_wset[d]; if (a == b) *h = g_wsave[d];
        { static u32 n; if (n < 12) { n++; out("  [widen-end2] bits "); hex(a); out(" vs "); hex(b); out(" after "); fo(*h); out("\r\n"); } } }
    return g_wret[d]; }
__attribute__((naked)) void widen_after(void) { __asm__ volatile(
    "pushl $0\n\t pushal\n\t call _widen_end\n\t movl %eax, 32(%esp)\n\t popal\n\t ret"); }   /* returns to the game's caller */
__attribute__((naked)) static void widen_stub1(void) { __asm__ volatile(   /* 0x6AB30: sub esp,0xc; test ecx,ecx */
    "pushal\n\t pushl 32(%esp)\n\t pushl %eax\n\t call _widen_begin\n\t addl $8, %esp\n\t popal\n\t movl $_widen_after, (%esp)\n\t"
    "subl $0xc, %esp\n\t testl %ecx, %ecx\n\t pushl $0x6AB35\n\t ret"); }
__attribute__((naked)) static void widen_stub2(void) { __asm__ volatile(   /* 0x6AD00: sub esp,0xc; fld dword [eax+0x24] */
    "pushal\n\t pushl 32(%esp)\n\t pushl %eax\n\t call _widen_begin\n\t addl $8, %esp\n\t popal\n\t movl $_widen_after, (%esp)\n\t"
    "subl $0xc, %esp\n\t flds 0x24(%eax)\n\t pushl $0x6AD06\n\t ret"); }
__attribute__((naked)) static void widen_old1(void) { __asm__ volatile(
    "pushal\n\t pushl %eax\n\t call _cam_widen\n\t addl $4, %esp\n\t popal\n\t subl $0xc, %esp\n\t testl %ecx, %ecx\n\t pushl $0x6AB35\n\t ret"); }
__attribute__((naked)) static void widen_old2(void) { __asm__ volatile(
    "pushal\n\t pushl %eax\n\t call _cam_widen\n\t addl $4, %esp\n\t popal\n\t subl $0xc, %esp\n\t flds 0x24(%eax)\n\t pushl $0x6AD06\n\t ret"); }
/* Milestone 101: hit markers. The hitscan ray 0x230860 calls the bullet ray 0x230040(weapon, hardpoint, ?, ?, result,
   &range) (stdcall, 6 arguments) at 0x2309ED; it returns the object hit and writes the character hit (if any) at result +0x34.
   When the shooter is the player and a character other than the player was hit, the hit sound plays (dsound.c), at most
   once per 70 ms (a shotgun's pellets give one sound). */
static void hit_note(u8 *w, u32 hit, u32 path);
static u32 (__stdcall *g_bray)(u32, u32, u32, u32, u32, u32) = (u32 (__stdcall *)(u32, u32, u32, u32, u32, u32))0x230040;
static u32 weapon_owner(u32 w);
#include "ledge.h"
u32 __stdcall bray_wrap(u32 a0, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5) {
    int mine_ = !g_online && g_player_char && weapon_owner(a0) == (u32)g_player_char;   /* Dec 2: a squad-mate within 3 m had his shots steered too */
    if (g_online && a3 > 0x10000 && readable((void *)a3, 12)) {   /* (no file switch: every PC must do the same) */   /* Dec 6: online, a zoomed player's ray follows the game's scope camera, ~110 mrad above the aim
           the player sees (shots off the scope's crosshair). Every PC steers it the same way, from that character's own state: its facing and aim pitch (+0x5F4, from the inputs) */
        u32 net_flags(u8 *); u8 *oc = (u8 *)weapon_owner(a0); float *d = (float *)a3;
        if (oc && readable(oc + 0x7A8, 4) && *(u32 *)(oc + 0x7A8) && (net_flags(oc) & 1) && readable(oc + 0x5F4, 4)) { float *A = (float *)(oc + 0x5BC), fx = -A[2], fz = -A[8], h = sqrt_(fx * fx + fz * fz), p = *(float *)(oc + 0x5F4);
            if (h > 0.01f && p > -1.5f && p < 1.5f) { float sp, cp; __asm__("fsin" : "=t"(sp) : "0"(p)); __asm__("fcos" : "=t"(cp) : "0"(p)); d[0] = fx / h * cp; d[1] = sp; d[2] = fz / h * cp; } } }
    if (g_online && scoped() && g_player_char && weapon_owner(a0) == (u32)g_player_char && a3 > 0x10000 && readable((void *)a3, 12)) {   /* Dec 6 probe: online scoped shot vs our scope's crosshair */
        extern float g_cb[3], atan2_ext(float, float); float *d = (float *)a3, F[3] = {-g_cb[0], -g_cb[1], -g_cb[2]}; static u32 nl;
        if (nl < 60) { nl++; float hd = sqrt_(d[0] * d[0] + d[2] * d[2]), hf = sqrt_(F[0] * F[0] + F[2] * F[2]); float dy = atan2_ext(d[0], d[2]) - atan2_ext(F[0], F[2]), dp = atan2_ext(d[1], hd) - atan2_ext(F[1], hf);
            while (dy > 3.14159f) dy -= 6.28318f; while (dy < -3.14159f) dy += 6.28318f; out("  [scopeshot] online ray vs crosshair mrad: sideways "); fo(dy); out("up "); fo(dp); out("\r\n"); } }
    {   /* the hit ray starts near Flint and points along her facing, not along the aim the loader chose: for a zoomed shot or a special's
           locked shot (g_zT set by aim_fix within 0.2 s) it is steered at that point. Only a ray starting within 3 m of Flint (the player's) */
        {   /* Dec 6: in her special the loader re-aims once per pull of the trigger (aim_fix); the game turned the burst's later bullets back to its own aim, 6-9 degrees off the
               crosshair: each of her bullets within 1.5 s goes at the burst's crosshair point, turned with our camera since */
            extern float g_xh[3]; extern u32 g_xh_t; extern float g_eye_ours[3], g_cr[3], g_cu[3], g_cb[3];
            if (mine_ && g_xh_t && GetTickCount() - g_xh_t < 1500 && lock_mode() && !scoped() && g_player_char && a2 > 0x10000 && a3 > 0x10000 && readable((void *)a2, 12) && readable((void *)a3, 12)) {
                u8 *pc = (u8 *)g_player_char; float *pp = ((float *(__thiscall *)(void *))(*(u32 **)pc)[0x40 / 4])(pc) + 9; float *o = (float *)a2, *d = (float *)a3, e[3] = {o[0] - pp[0], o[1] - pp[1], o[2] - pp[2]};
                if (e[0] * e[0] + e[1] * e[1] + e[2] * e[2] < 9.0f) { float v[3], l = 0; for (int q = 0; q < 3; q++) { v[q] = g_eye_ours[q] + g_cr[q] * g_xh[0] + g_cu[q] * g_xh[1] + g_cb[q] * g_xh[2] - o[q]; l += v[q] * v[q]; }
                    if (l > 1.0f) { float sl = sqrt_(l); for (int q = 0; q < 3; q++) d[q] = v[q] / sl; static u32 nb; nb++; static u32 tl; u32 nw = GetTickCount(); if (nw - tl > 2000) { tl = nw; out("  [specialray] bullets steered at the crosshair: "); dec(nb); out("\r\n"); } } } } }
        extern float g_zT[3]; extern u32 g_zT_t; if (mine_ && !scoped()) zt_refresh();   /* (zoomed shots keep their crosshair point) */
        if (mine_ && g_zT_t && GetTickCount() - g_zT_t < 200 && g_player_char && a2 > 0x10000 && a3 > 0x10000 && readable((void *)a2, 12) && readable((void *)a3, 12)) {
            u8 *pc = (u8 *)g_player_char; float *pp = ((float *(__thiscall *)(void *))(*(u32 **)pc)[0x40 / 4])(pc) + 9;
            float *o = (float *)a2, *d = (float *)a3, e[3] = {o[0] - pp[0], o[1] - pp[1], o[2] - pp[2]};
            if (e[0] * e[0] + e[1] * e[1] + e[2] * e[2] < 9.0f) { float v[3] = {g_zT[0] - o[0], g_zT[1] - o[1], g_zT[2] - o[2]}, l = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
                if (l > 1.0f) { float sl; __asm__("fsqrt" : "=t"(sl) : "0"(l)); for (int q = 0; q < 3; q++) d[q] = v[q] / sl; } } } }
    if (scoped()) { static u32 nl; if (nl++ < 24) {   /* probe: the hitscan's arguments while zoomed - which are points/directions (floats) */
        extern float g_eye_ours[3]; out("  [bray] zoomed args"); u32 ar[6] = {a0, a1, a2, a3, a4, a5};
        for (int i = 1; i < 6; i++) { out(" |"); hex(ar[i]); if (ar[i] > 0x10000 && readable((void *)ar[i], 24)) { float *f = (float *)ar[i]; for (int q = 0; q < 6; q++) { s32 v = (s32)(f[q] * 1000); out(" "); if (v < 0) { out("-"); v = -v; } dec((u32)v); } } }
        out(" | eye"); for (int q = 0; q < 3; q++) { s32 v = (s32)(g_eye_ours[q] * 1000); out(" "); if (v < 0) { out("-"); v = -v; } dec((u32)v); } out("\r\n"); } }
    float zr0 = (a5 > 0x10000 && readable((void *)a5, 4)) ? *(float *)a5 : 0;
    int steered_ = 0; { extern u32 g_zT_t; steered_ = mine_ && g_zT_t && GetTickCount() - g_zT_t < 200; }
    u32 r = g_bray(a0, a1, a2, a3, a4, a5);
    if (steered_ && lock_mode() && a4 > 0x10000 && readable((void *)(a4 + 0x44), 4)) {   /* a locked shot that hit cover: the next shot tries another part of
        the target (head, hips, left, right; kept while it hits). Retrying within one shot crashed the game (the target hit twice) */
        extern int g_aim_part; u8 *lock_target(void); u8 *tg = lock_target(); u32 h0 = *(u32 *)(a4 + 0x44);
        (void)tg; (void)h0; g_aim_part = 0; }   /* (off: aiming at the head after a miss went over shorter enemies) */
    if (steered_ && lock_mode() && a4 > 0x10000 && readable((void *)(a4 + 0x44), 4)) { extern int g_box_part; u8 *box_target(void); u8 *bt = box_target(); u32 hit = *(u32 *)(a4 + 0x44);
        if (bt && hit != (u32)bt) { g_box_part = (g_box_part + 1) % 3; static u32 nb; if (nb++ < 200) { out("  [boxpart] blocked, next shot at part "); dec((u32)g_box_part); out(" (0 chest, 1 head, 2 hips)\r\n"); } } }
    if (steered_ && lock_mode()) { static u32 nl; if (nl++ < 3000) { u32 hit = (a4 > 0x10000 && readable((void *)(a4 + 0x44), 4)) ? *(u32 *)(a4 + 0x44) : 0; u8 *lock_target(void);
        out("  [lockray] hit "); hex(hit); out(hit && hit == (u32)g_zT_char ? " = the target" : hit ? " (something else)" : " (nothing)"); out(" range left x10 "); if (a5 > 0x10000 && readable((void *)a5, 4)) dec((u32)(*(float *)a5 * 10));
        if (g_zT_char && hit != (u32)g_zT_char && char_is(g_zT_char) && a2 > 0x10000 && readable((void *)a2, 12)) { float *x = char_xf(g_zT_char) + 9, *o = (float *)a2;   /* a miss: how far the target, the aim point relative to its position */
            float v[3] = {g_zT[0] - o[0], g_zT[1] - o[1], g_zT[2] - o[2]}; out(" | target at m x1000 "); fo(sqrt_(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])); out("aim point - position "); fo(g_zT[0] - x[0]); fo(g_zT[1] - x[1]); fo(g_zT[2] - x[2]);
            if (readable(g_zT_char + 0x710, 12)) { float *vv = (float *)(g_zT_char + 0x710); out("speed "); fo(vv[0]); fo(vv[1]); fo(vv[2]); } }
        out("\r\n"); } }
    {   /* zoomed: the trail (drawn after this from the weapon's stored direction) from the gun to where the hit ray ended (range left in *a5) */
        extern float g_zM0[3]; extern float *g_zsd; extern u32 g_zT_t;
        if (mine_ && g_zsd && g_zT_t && GetTickCount() - g_zT_t < 200 && a2 > 0x10000 && a3 > 0x10000 && a5 > 0x10000 && readable((void *)a5, 4) && readable(g_zsd, 12)) {
            float *o = (float *)a2, *d = (float *)a3, R = *(float *)a5; if (!(R > 0.5f && R <= zr0)) R = zr0 > 1.0f ? zr0 : 100.0f;
            float v[3] = {o[0] + d[0] * R - g_zM0[0], o[1] + d[1] * R - g_zM0[1], o[2] + d[2] * R - g_zM0[2]}, l = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
            if (l > 0.25f) { float sl; __asm__("fsqrt" : "=t"(sl) : "0"(l)); for (int q = 0; q < 3; q++) g_zsd[q] = v[q] / sl; }
            static u32 nl; if (nl++ < 20) { out("  [bray] zoomed hit range x10 "); dec((u32)(R * 10)); out(" of "); dec((u32)(zr0 * 10)); out(r ? " hit" : " none"); out("\r\n"); } g_zsd = 0; } }
    /* the result: +0x34 the shooter, +0x44 the object hit (a character when [[obj +0xC] +4] == 3, as 0x2303A0 checks before
       its body-part damage) */
    if (r && a4 > 0x10000 && a4 < 0x7FFE0000u && readable((void *)(a4 + 0x44), 4)) { u32 hit = *(u32 *)(a4 + 0x44); if (hit) hit_note((u8 *)a0, hit, 1); }
    return r; }
/* the other bullet path (0x230400, 7 arguments, called at 0x2309CB; bullets that can pass through, up to arg6 hits): arg4 +4 /
   +8 = a list of result records, each with the character hit at +0x34. The slots are cleared before the call, so a character
   found there afterwards is a hit of this shot. */
static u32 (__stdcall *g_bray2)(u32, u32, u32, u32, u32, u32, u32) = (u32 (__stdcall *)(u32, u32, u32, u32, u32, u32, u32))0x230400;
static void hit_note(u8 *w, u32 hit, u32 path);
/* Nov 28: hit markers for projectile weapons (energy weapons: slow visible bolts). They never pass the bullet rays above; their hits go
   through Projectile_RecordHit (0x224320, stdcall 6: projectile, physics body, ...; returns al != 0 when recorded). Body +0x9C -> a
   holder {kind, object}; kinds 0 / 1 hold a game object. The shooter is projectile +0x44 (a character, or a weapon: both handled).
   Five call sites are redirected here at start. noprojhit.txt = off. */
static u8 *g_hn_shooter;
/* Nov 28, second step: projectile +0x44 is a handle, not the shooter, and no field holds it. So the player's projectiles are tracked:
   ProjectileManager_Alloc (0x2250B0, stdcall 1, called at 0x22BAD5 / 0x22BFD3) notes each new record (and drops it from the list: records are
   reused), Weapon_SpawnProjectile (0x22BAC0, stdcall: weapon +0xC, bullet data, weapon; called at 0x22F1F5) adds it when the weapon's owner
   is the player (the spawn code's own chain: [w+0x1B0] -> +8 -> +0x1D4, else +0x10 -> +0xB0). */
static u32 g_myproj[64], g_myproj_i, g_last_alloc;
static u32 (__stdcall *g_palloc)(u32) = (u32 (__stdcall *)(u32))0x2250B0;
u32 __stdcall palloc_wrap(u32 a) { u32 p = g_palloc(a); if (p) for (int k = 0; k < 64; k++) if (g_myproj[k] == p) g_myproj[k] = 0; g_last_alloc = p; return p; }
static u32 weapon_owner(u32 w) { if (w < 0x10000 || !readable((void *)(w + 0x1B0), 4)) return 0; u32 a = *(u32 *)(w + 0x1B0); if (a < 0x10000 || !readable((void *)a, 0x14)) return 0;
    u32 b = *(u32 *)(a + 8); if (b > 0x10000 && readable((void *)(b + 0x1D4), 4)) return *(u32 *)(b + 0x1D4);
    u32 d = *(u32 *)(a + 0x10); if (d > 0x10000 && readable((void *)(d + 0xB0), 4)) return *(u32 *)(d + 0xB0); return 0; }
static u32 (__stdcall *g_pspawn)(u32, u32, u32) = (u32 (__stdcall *)(u32, u32, u32))0x22BAC0;
u32 __stdcall pspawn_wrap(u32 a1, u32 a2, u32 a3) { g_last_alloc = 0; u32 r = g_pspawn(a1, a2, a3);
    if (g_last_alloc && g_player_char && weapon_owner(a3) == (u32)g_player_char) { g_myproj[g_myproj_i++ & 63] = g_last_alloc;
        static u32 nl; if (nl++ < 10) { out("  [projspawn] player projectile "); hex(g_last_alloc); out("\r\n"); } }
    return r; }
static u32 (__stdcall *g_rhit)(u32, u32, u32, u32, u32, u32) = (u32 (__stdcall *)(u32, u32, u32, u32, u32, u32))0x224320;
u32 __stdcall rhit_wrap(u32 a0, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5) {
    u32 r = g_rhit(a0, a1, a2, a3, a4, a5);
    if ((r & 0xFF) && fattr_cached("noprojhit.txt") == 0xFFFFFFFF && a0 > 0x10000 && a1 > 0x10000 && readable((void *)(a0 + 0x44), 4) && readable((void *)(a1 + 0x9C), 4)) {
        u32 *hd = *(u32 **)(a1 + 0x9C); u32 obj = 0; if (hd && readable(hd, 8) && (hd[0] == 0 || hd[0] == 1)) obj = hd[1];
        u32 sh = *(u32 *)(a0 + 0x44);
        { static u32 nl; if (nl++ < 30) { out("  [projhit] shooter "); hex(sh); out(sh == (u32)g_player_char ? " (player)" : ""); out(" object "); hex(obj); out("\r\n"); } }
        int mine = sh == (u32)g_player_char; for (int k = 0; k < 64 && !mine; k++) if (g_myproj[k] == a0) mine = 1;
        if (obj && mine) { g_hn_shooter = (u8 *)g_player_char; hit_note(0, obj, 3); g_hn_shooter = 0; } }
    return r; }
u32 __stdcall bray2_wrap(u32 a0, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6) {
    {   /* the pass-through bullet path (Flint's rifle?) gets the same steering as bray_wrap: origin a2, direction a3 - only when they look
           like that (a unit direction, an origin within 3 m of the player) and right after a steered shot */
        extern float g_zT[3]; extern u32 g_zT_t; static u32 nl; int mine_ = !g_online && g_player_char && weapon_owner(a0) == (u32)g_player_char; if (mine_ && !scoped()) zt_refresh();
        if (mine_ && g_zT_t && GetTickCount() - g_zT_t < 200 && g_player_char && a2 > 0x10000 && a3 > 0x10000 && readable((void *)a2, 12) && readable((void *)a3, 12)) {
            u8 *pc = (u8 *)g_player_char; float *pp = ((float *(__thiscall *)(void *))(*(u32 **)pc)[0x40 / 4])(pc) + 9;
            float *o = (float *)a2, *d = (float *)a3, e[3] = {o[0] - pp[0], o[1] - pp[1], o[2] - pp[2]}, dl = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
            if (e[0] * e[0] + e[1] * e[1] + e[2] * e[2] < 9.0f && dl > 0.9f && dl < 1.1f) { float v[3] = {g_zT[0] - o[0], g_zT[1] - o[1], g_zT[2] - o[2]}, l = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
                if (l > 1.0f) { float sl; __asm__("fsqrt" : "=t"(sl) : "0"(l)); for (int q = 0; q < 3; q++) d[q] = v[q] / sl; if (nl++ < 20) out("  [bray2] steered at the target\r\n"); } }
            else if (nl++ < 20) out("  [bray2] arguments do not look like origin / direction\r\n"); } }
    u32 *rec = 0, n = 0;
    if (a4 > 0x10000 && a4 < 0x7FFE0000u && readable((void *)(a4 + 4), 8)) { u32 b = *(u32 *)(a4 + 4), e = *(u32 *)(a4 + 8);
        if (b > 0x10000 && e > b && e - b <= 64 && readable((void *)b, e - b)) { rec = (u32 *)b; n = (e - b) / 4; if (n > a6) n = a6; } }
    u32 before[16]; if (n > 16) n = 16;   /* (each record's object hit at +0x44, as in the single-hit path; only a changed one is this shot's) */
    for (u32 i = 0; i < n; i++) before[i] = rec[i] > 0x10000 && rec[i] < 0x7FFE0000u && readable((void *)(rec[i] + 0x44), 4) ? *(u32 *)(rec[i] + 0x44) : 0;
    u32 r = g_bray2(a0, a1, a2, a3, a4, a5, a6);
    for (u32 i = 0; i < n; i++) if (rec[i] > 0x10000 && rec[i] < 0x7FFE0000u && readable((void *)(rec[i] + 0x44), 4)) { u32 h = *(u32 *)(rec[i] + 0x44); if (h && h != before[i]) hit_note((u8 *)a0, h, 2); }
    return r; }
static void hit_note(u8 *w, u32 hit, u32 path) {
    /* (game objects live at 0x80000000 and up: only readable() decides, no user-space range test) */
    if (!g_player_char || hit == (u32)g_player_char || hit < 0x10000 || !readable((void *)(hit + 0xC), 4)) return;
    {   u32 t = *(u32 *)(hit + 0xC); if (t < 0x10000 || !readable((void *)(t + 4), 4) || *(u32 *)(t + 4) != 3) return; }   /* a character ([[obj +0xC] +4] == 3, as the player) */
    u8 *shooter = g_hn_shooter; if (shooter) goto shooter_known;   /* Nov 28: projectiles carry their shooter themselves */
    u32 a = w && readable(w + 0x1B0, 4) ? *(u32 *)(w + 0x1B0) : 0;
    if (a > 0x10000 && a < 0x7FFE0000u && readable((void *)(a + 8), 4)) { u32 b = *(u32 *)(a + 8); if (b > 0x10000 && b < 0x7FFE0000u && readable((void *)(b + 0x1D4), 4)) shooter = *(u8 **)(b + 0x1D4); }
    shooter_known:
    if (shooter != (u8 *)g_player_char) return;
    {   /* a dead body is still a character: its health (character +0x54, a float; 20.5 -> 0 over five rifle hits in the probe) must
           be above 0. The killing shot still counts: the last health seen per character is kept, and a hit that took it from above
           0 to 0 is one (the damage may already be applied when the ray returns). */
        if (!readable((void *)(hit + 0x54), 4)) return; float hp = *(float *)(hit + 0x54);
        static u32 who[16]; static float seen[16]; static u32 rr; u32 k = 0; while (k < 16 && who[k] != hit) k++;
        float before = k < 16 ? seen[k] : 1.0f; if (k == 16) { k = rr++ & 15; who[k] = hit; } seen[k] = hp;
        if (!(hp > 0.0f) && !(before > 0.0f)) return; }
    static u32 last; u32 now = GetTickCount(); if (now - last > 70) { last = now; void snd_hitmarker(void); snd_hitmarker(); }
    { u32 *pd = gpu_pad(); if (pd && fattr_cached("nohitmark.txt") == 0xFFFFFFFF) pd[56] = now | 1; }   /* the viewer draws the hit marker (bfgl.c) */
    static u32 nl; if (nl < 20) { nl++; out("  [hit] player hit character "); hex(hit); out(path == 2 ? " (pass-through path)\r\n" : "\r\n"); } }
void hs_fix(u32 *s) { aim_fix((u8 *)s[1], (float *)s[3], (float *)s[4]); }
__attribute__((naked)) static void hs_stub(void) { __asm__ volatile(
    "pushal\n\t leal 32(%esp), %eax\n\t pushl %eax\n\t call _hs_fix\n\t addl $4, %esp\n\t popal\n\t pushl $0x230860\n\t ret"); }
void bullet_fix(u8 *f) {
    u8 *w = *(u8 **)(f + 0x114); float *pos = (float *)(f + 0x18), *dir = (float *)(f + 0x30);
    aim_fix(w, pos, dir);
    if (g_online && scoped() && w && *(u8 **)(w + 8) == (u8 *)g_player_char) {   /* Dec 6 probe: online scoped projectile vs our scope's crosshair (direction, and its start against our eye) */
        extern float g_cb[3], g_cr[3], g_cu[3], g_eye_ours[3], atan2_ext(float, float); float F[3] = {-g_cb[0], -g_cb[1], -g_cb[2]}; static u32 nl;
        if (nl < 60) { nl++; float hd = sqrt_(dir[0] * dir[0] + dir[2] * dir[2]), hf = sqrt_(F[0] * F[0] + F[2] * F[2]); float dy = atan2_ext(dir[0], dir[2]) - atan2_ext(F[0], F[2]), dp = atan2_ext(dir[1], hd) - atan2_ext(F[1], hf);
            while (dy > 3.14159f) dy -= 6.28318f; while (dy < -3.14159f) dy += 6.28318f; float e[3] = {pos[0] - g_eye_ours[0], pos[1] - g_eye_ours[1], pos[2] - g_eye_ours[2]};
            out("  [scopeproj] online projectile vs crosshair mrad: sideways "); fo(dy); out("up "); fo(dp); out("start from our eye mm right "); fo(e[0] * g_cr[0] + e[1] * g_cr[1] + e[2] * g_cr[2]); out("up "); fo(e[0] * g_cu[0] + e[1] * g_cu[1] + e[2] * g_cu[2]); out("back "); fo(e[0] * g_cb[0] + e[1] * g_cb[1] + e[2] * g_cb[2]); out("\r\n"); } }
    extern u32 g_ourcam; if (!g_ourcam || flint_gameaim()) return;   /* the game's camera: the game's own aiming */
    u8 *own = w ? *(u8 **)(w + 8) : 0;
    static u32 n; if (n < 12) { n++; out("  [bullet] own "); hex((u32)own); out(own == (u8 *)g_player_char ? " PLAYER" : ""); out(" pos "); fo(pos[0]); fo(pos[1]); fo(pos[2]); out(" dir "); fo(dir[0]); fo(dir[1]); fo(dir[2]);
        out(" eye "); fo(g_eye_ours[0]); fo(g_eye_ours[1]); fo(g_eye_ours[2]); out(" camfwd "); fo(-g_cb[0]); fo(-g_cb[1]); fo(-g_cb[2]); out(" camup "); fo(g_cu[0]); fo(g_cu[1]); fo(g_cu[2]);
        if (n == 1) { float *V = (float *)0x4A5858; out("\r\n  [view]"); for (int k = 0; k < 16; k++) fo(V[k]); float *C = render_consts(); out("\r\n  [consts 96..127]"); for (int k = 96 * 4; k < 128 * 4; k++) { if (k % 16 == 0) { out(" |"); dec(k / 4); out(":"); } fo(C[k]); } }
        out("\r\n"); }
}
__attribute__((naked)) static void bullet_stub(void) { __asm__ volatile(
    "pushal\n\t leal 32(%esp), %eax\n\t pushl %eax\n\t call _bullet_fix\n\t addl $4, %esp\n\t popal\n\t"
    "movl 0x20(%esp), %eax\n\t movl 0x1c(%esp), %ecx\n\t pushl $0x22BC6C\n\t ret"); }
#include "netsync.h"
void input_patch(void) {
    if (fattr_cached("nogamehooks.txt") != 0xFFFFFFFF) { out("Game hooks: all off (nogamehooks.txt)\r\n"); goto essential; }   /* test switch (Milestone 97): the clock and input patches stay */
    {   u8 *p = (u8 *)0x22BC64; static const u8 e[8] = {0x8B, 0x44, 0x24, 0x20, 0x8B, 0x4C, 0x24, 0x1C}; int ok = 1; for (int k = 0; k < 8; k++) if (p[k] != e[k]) ok = 0;
        if (ok) { p[0] = 0xE9; *(u32 *)(p + 1) = (u32)bullet_stub - (0x22BC64 + 5); p[5] = p[6] = p[7] = 0x90; out("Bullet hook: on\r\n"); } else out("Bullet hook: bytes differ\r\n"); }
    if (fattr_cached("noweaponhook.txt") == 0xFFFFFFFF) {   u8 *p = (u8 *)0x22EE30; static const u8 e[9] = {0x56, 0x8B, 0xF1, 0x8B, 0x86, 0x28, 0x02, 0x00, 0x00}; int ok = 1; for (int k = 0; k < 9; k++) if (p[k] != e[k]) ok = 0;
        if (ok) { p[0] = 0xE9; *(u32 *)(p + 1) = (u32)wup_stub - (0x22EE30 + 5); for (int k = 5; k < 9; k++) p[k] = 0x90; out("Weapon update hook: on\r\n"); } else out("Weapon update hook: bytes differ\r\n"); }
    {   u8 *p = (u8 *)0x95460; static const u8 e[9] = {0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x04, 0x09, 0x00, 0x00}; int ok = 1; for (int k = 0; k < 9; k++) if (p[k] != e[k]) ok = 0;
        if (ok) { p[0] = 0xE9; *(u32 *)(p + 1) = (u32)bone_stub - (0x95460 + 5); for (int k = 5; k < 9; k++) p[k] = 0x90; out("Bone probe: on\r\n"); } else out("Bone probe: bytes differ\r\n"); }
    {   static const u8 e1[5] = {0x83, 0xEC, 0x0C, 0x85, 0xC9}, e2[6] = {0x83, 0xEC, 0x0C, 0xD9, 0x40, 0x24}; u8 *p1 = (u8 *)0x6AB30, *p2 = (u8 *)0x6AD00; int ok = 1;
        for (int k = 0; k < 5; k++) if (p1[k] != e1[k]) ok = 0; for (int k = 0; k < 6; k++) if (p2[k] != e2[k]) ok = 0;
        /* Milestone 99: the in-game widening is OFF by default - with it the view kept pulling further back after sprinting (an A/B run
           with it off fixed that). wide.txt = culling-only widening + the viewer's squeeze; oldwide.txt = the Milestone 96 widening. */
        if (fattr_cached("wide.txt") == 0xFFFFFFFF && fattr_cached("oldwide.txt") == 0xFFFFFFFF) { out("Widescreen camera hooks: off (wide.txt turns them on)\r\n"); ok = 0; p1 = p2 = 0; }
        int old = fattr_cached("oldwide.txt") != 0xFFFFFFFF; u32 s1 = old ? (u32)widen_old1 : (u32)widen_stub1, s2 = old ? (u32)widen_old2 : (u32)widen_stub2;
        /* Milestone 99: by default only the culling planes (0x6AD00) are widened, and only while they are built; the projection
           (0x6AB30) stays the game's 4:3 one and the viewer squeezes the 3D scene horizontally (bfgl.c). The game copied the widened
           projection back into its own field of view, which compounded with the sprint zoom (the view kept pulling back). */
        if (ok && !old) { p2[0] = 0xE9; *(u32 *)(p2 + 1) = s2 - (0x6AD00 + 5); p2[5] = 0x90; out("Widescreen culling hook: on (projection left 4:3, squeezed by the viewer)\r\n"); ok = 0; p1 = 0; }
        if (ok) { p1[0] = 0xE9; *(u32 *)(p1 + 1) = s1 - (0x6AB30 + 5); p2[0] = 0xE9; *(u32 *)(p2 + 1) = s2 - (0x6AD00 + 5); p2[5] = 0x90; out("Widescreen camera hooks: on\r\n"); } else if (p1) out("Widescreen camera hooks: bytes differ\r\n"); }
    {   u8 *p = (u8 *)0x11D7F7; static const u8 e[10] = {0x8B, 0x74, 0x24, 0x0C, 0xD9, 0x86, 0xA0, 0x04, 0x00, 0x00}; int ok = 1; for (int k = 0; k < 10; k++) if (p[k] != e[k]) ok = 0;
        if (ok) { p[0] = 0xE9; *(u32 *)(p + 1) = (u32)body_stub - (0x11D7F7 + 5); for (int k = 5; k < 10; k++) p[k] = 0x90; out("Body turn hook: on\r\n"); sf_hooks(); } else out("Body turn hook: bytes differ\r\n"); }
    if (fattr_cached("vsclog.txt") != 0xFFFFFFFF) { static const u8 e[6] = {0x56, 0x57, 0x8B, 0x3D, 0x40, 0xBD}; if (hook6(0x36F6C0, vsc_stub, e)) out("VS constant probe: on\r\n"); }
    {   static const u8 e[6] = {0x83, 0xEC, 0x60, 0x53, 0x32, 0xDB}; if (hook6(0x22F1D0, fb_stub, e)) out("Fire probe: on\r\n"); else out("Fire probe: bytes differ\r\n"); }
    {   /* performance (Nov 21): D3D's write-combine flush 0x372180 sets bit 16 of the GPU register 0x100410 and polls it until clear - three
           reads/writes of a trapped page (three Windows exceptions) per call, called constantly: the game thread spent most of its time in
           exception dispatch (~42 fps in busy scenes). The emulated flush is done at once (kernel2.c reg_rd), so it becomes sfence; ret.
           wcflushtrap.txt = the original */
        u8 *p = (u8 *)0x372180; if (p[0] == 0xA1 && *(u32 *)(p + 1) == 0x37DD88 && p[0x2C] == 0xC3 && GetFileAttributesA("wcflushtrap.txt") == 0xFFFFFFFF) {
            p[0] = 0x0F; p[1] = 0xAE; p[2] = 0xF8; p[3] = 0xC3; out("Write-combine flush: no register trap\r\n"); } }
    {   static const u32 rs[5] = {0x16A8E3, 0x16AA06, 0x224E8A, 0x224FA7, 0x2258B2}; u32 nh = 0;   /* projectile hit markers (Nov 28) */
        for (int i = 0; i < 5; i++) { u8 *p = (u8 *)rs[i]; if (p[0] == 0xE8 && (u32)(p + 5) + *(s32 *)(p + 1) == 0x224320) { *(s32 *)(p + 1) = (s32)((u32)rhit_wrap - (rs[i] + 5)); nh++; } }
        out("Projectile hit marker hooks: "); dec(nh); out(" of 5\r\n");
        u32 na = 0; static const u32 as[2] = {0x22BAD5, 0x22BFD3};
        for (int i = 0; i < 2; i++) { u8 *p = (u8 *)as[i]; if (p[0] == 0xE8 && (u32)(p + 5) + *(s32 *)(p + 1) == 0x2250B0) { *(s32 *)(p + 1) = (s32)((u32)palloc_wrap - (as[i] + 5)); na++; } }
        { u8 *p = (u8 *)0x22F1F5; if (p[0] == 0xE8 && (u32)(p + 5) + *(s32 *)(p + 1) == 0x22BAC0) { *(s32 *)(p + 1) = (s32)((u32)pspawn_wrap - (0x22F1F5 + 5)); na += 10; } }
        out("Projectile owner hooks: "); dec(na); out(" (12 = all)\r\n"); }
    ledge_patch();
    {   u8 *p = (u8 *)0x2309ED; if (p[0] == 0xE8 && (u32)(p + 5) + *(s32 *)(p + 1) == 0x230040) { *(s32 *)(p + 1) = (s32)((u32)bray_wrap - (0x2309ED + 5)); out("Hit marker hook: on\r\n"); } else out("Hit marker hook: bytes differ\r\n"); }
    {   u8 *p = (u8 *)0x2309CB; if (p[0] == 0xE8 && (u32)(p + 5) + *(s32 *)(p + 1) == 0x230400) { *(s32 *)(p + 1) = (s32)((u32)bray2_wrap - (0x2309CB + 5)); out("Hit marker hook 2: on\r\n"); } else out("Hit marker hook 2: bytes differ\r\n"); }
    {   u8 *p = (u8 *)0x231868; if (p[0] == 0xE8 && (u32)(p + 5) + *(s32 *)(p + 1) == 0x230860) { *(s32 *)(p + 1) = (s32)((u32)hs_stub - (0x231868 + 5)); out("Hitscan aim hook: on\r\n"); } else out("Hitscan aim hook: bytes differ\r\n"); }
    {   u8 *p = (u8 *)0x12CA48; static const u8 e[9] = {0x8B, 0x4D, 0x08, 0xD9, 0x81, 0x78, 0x04, 0x00, 0x00}; int ok = 1; for (int k = 0; k < 9; k++) if (p[k] != e[k]) ok = 0;
        if (ok) { p[0] = 0xE9; *(u32 *)(p + 1) = (u32)sprint_stub - (0x12CA48 + 5); for (int k = 5; k < 9; k++) p[k] = 0x90; out("Sprint (Left Shift): on\r\n"); } }
    gt_hooks();   /* Dec 6: the gamer tag */
    lo_hooks(); zoom_hooks(); lb_hooks();   /* Dec 8: edit class (starting weapons) */
    pn_hooks();   /* Dec 8: renamed profiles (profile_names.txt) */
    if (fattr_cached("camxflog.txt") != 0xFFFFFFFF) { u8 *p = (u8 *)0x2338C0; if (p[0] == 0x53 && p[1] == 0x8B && p[2] == 0x4C && p[3] == 0x24 && p[4] == 0x10) { p[0] = 0xE9; *(u32 *)(p + 1) = (u32)mul_stub - (0x2338C0 + 5); g_xf_log = fattr_cached("camxflog.txt") != 0xFFFFFFFF; out("Camera transform hook: on\r\n"); } }
    out(fattr_cached("gamecamera.txt") == 0xFFFFFFFF ? "Camera: Division-style (gamecamera.txt for the game's own)\r\n" : "Camera: the game's own (gamecamera.txt)\r\n");
    if (fattr_cached("viewdump.txt") != 0xFFFFFFFF) { u8 *p = (u8 *)0x6C370; if (p[0] == 0xBA) { p[0] = 0xE9; *(u32 *)(p + 1) = (u32)view_stub - (0x6C370 + 5); g_view_dump = 1; } }
    { u32 *vt = (u32 *)(0x3A2640 + 0x6C); if (*vt == 0x702A0) { *vt = (u32)cam_stub; out("Follow camera update wrapped\r\n"); } }
    if (fattr_cached("aimassist.txt") == 0xFFFFFFFF) {
        static const u8 e1[6] = {0x83, 0xEC, 0x08, 0x8B, 0x50, 0x08}, e2[6] = {0x8B, 0x83, 0x38, 0x06, 0x00, 0x00};
        static const u8 e3[6] = {0xD9, 0x85, 0xDC, 0x07, 0x00, 0x00};
        u32 n = hook6(0x11E570, move_stub, e1) + hook6(0xC4E70, lock_stub1, e2) + hook6(0xC4EC0, lock_stub2, e2) + hook6(0x13389D, friction_stub, e3);
        out("Aim assist off while the mouse aims: "); dec(n); out(" of 4 hooks\r\n"); }
essential:
    net_patch();
    {   /* Milestone 99: XAPI's start-up disc authentication (0x2F801F: SCSI mode sense + security sectors through IOCTL 0x4D014).
           Our DVD drive cannot answer it; an original default.xbe then reboots to the dashboard (HalReturnToFirmware(2), so
           play.bat restarted it endlessly). Media-patched copies already jump past the result: do the same (jge -> jmp). */
        u8 *p = (u8 *)0x2F8257; if (p[0] == 0x7D && p[1] == 0x06) { p[0] = 0xEB; out("Disc authentication: skipped (original default.xbe)\r\n"); }
        else if (p[0] == 0xEB && p[1] == 0x06) out("Disc authentication: already skipped by this default.xbe\r\n"); }
    /* Dec 3 (user): no DEMOS on the title screen. When its button (0x16f9270e) is made the game hides and disables it if demos.xbe is not on the
       disc (0xF8A76: file check, jne past the hiding); the jne is taken out, so it always does. */
    {   u8 *p = (u8 *)0xF8A88; if (p[0] == 0x75 && p[1] == 0x12) { p[0] = p[1] = 0x90; out("Title screen: DEMOS hidden\r\n"); } else out("Title screen: DEMOS check not found\r\n"); }
    {   u8 *p = (u8 *)0x37834E; if (p[0] == 0x8B && p[1] == 0x08 && p[2] == 0x56) { p[0] = 0xE9; *(u32 *)(p + 1) = (u32)gamma_stub - (0x37834E + 5); out("Gamma ramp: captured\r\n"); } }
    {   u32 n = jmp_to(0x2F2986, QueryPerformanceCounter_, 0x8B) + jmp_to(0x377780, rdtsc_, 0x0F);
        out("Clock functions patched: "); dec(n); out(" of 2 (733 MHz time-stamp counter)\r\n"); }
    u32 n = jmp_to(0x37FCC0, XInitDevices_, 0xE9) + jmp_to(0x37FD54, XInputOpen_, 0x55) + jmp_to(0x37FDAA, XInputClose_, 0x8B)
          + jmp_to(0x37FDB6, XInputGetState_, 0x53) + jmp_to(0x37FE22, XInputSetState_, 0x8B);
    out("Input functions patched: "); dec(n); out(" of 5\r\n");
}
