/* padmap.h - part of input.c (Dec 15, user: "add controller support and an option to switch from mouse and keyboard to controller ... detect
   whether it is Xbox or PlayStation ... key bindings / button layout ... sprint always on for the controller, crouch toggle on both").

   The viewer (bfgl.c, pad.h) reads the controller and hands it over as an Xbox gamepad (RING pad[30..33]) with its kind (ui[220]: 0 none, 1 Xbox,
   2 PlayStation). Here: which button does what (g_pl, padbinds.txt: a button has one job, so a new one swaps the two), and who plays:
   inputmode.txt = auto (the device used last, the default), keyboard or controller. g_ctl = 1 while the controller plays: its right stick
   then takes the mouse's place (pad_look, gpu.c view_mouse): our camera and aim, not the Xbox's. In the menus both always work, with the usual buttons.
   To the viewer: ui[222] = g_ctl, ui[224..227] = g_pl (the button icons). */
enum { PB_A, PB_B, PB_X, PB_Y, PB_LB, PB_RB, PB_LT, PB_RT, PB_L3, PB_R3, PB_UP, PB_DOWN, PB_LEFT, PB_RIGHT, PB_START, PB_BACK, PB_N };
enum { PA_JUMP, PA_ITEM, PA_RELOAD, PA_WEAPON, PA_SPECIAL, PA_MEDKIT, PA_USE, PA_FIRE, PA_CROUCH, PA_AIM, PA_SUP, PA_SDOWN, PA_SLEFT, PA_SRIGHT, PA_PAUSE, PA_OBJ };
static const char *const g_pa_label[PB_N] = {"Jump", "Inventory", "Reload / pick up", "Switch weapon", "Special skill", "Medkit", "Use item", "Fire", "Crouch (on / off)",
    "Aim (hold)", "Squad: up", "Squad: down", "Squad: left", "Squad: right", "Pause", "Objectives"};
/* the original layout; White -> RB, Black -> LB (user). Dec 15 (user: no way to aim): LT = aim (hold), as the right mouse button; the grenade ("use item") moved to R3
   (the original's zoom button): aiming a gun with a scope zooms by itself (auto_zoom). g_pl_menu: the Xbox's own buttons, for the menus. */
static const u8 g_pl_menu[PB_N] = {PB_A, PB_B, PB_X, PB_Y, PB_RB, PB_LB, PB_LT, PB_RT, PB_L3, PB_R3, PB_UP, PB_DOWN, PB_LEFT, PB_RIGHT, PB_START, PB_BACK};
u32 g_pad_aim;         /* the aim button is held */
static int g_pad_tap;  /* the same for quick clicks: a trigger let go by a fifth counts as released, pulled again by a fifth as pressed */
static const u8 g_pl_default[PB_N] = {PB_A, PB_B, PB_X, PB_Y, PB_RB, PB_LB, PB_R3, PB_RT, PB_L3, PB_LT, PB_UP, PB_DOWN, PB_LEFT, PB_RIGHT, PB_START, PB_BACK};
static u8 g_pl[PB_N]; static int g_pl_loaded;
static int g_inmode;   /* 0 auto, 1 keyboard and mouse, 2 controller */
u32 g_ctl;             /* 1 = the controller plays */
static u32 g_padm;     /* the controller's buttons held now (1 << PB_*) */
u32 g_crouch;          /* crouch is switched on */
static const char *pb_name(u32 b) {
    static const char *const xb[PB_N] = {"A", "B", "X", "Y", "LB", "RB", "LT", "RT", "L3 (left stick click)", "R3 (right stick click)", "D-pad up", "D-pad down", "D-pad left", "D-pad right", "Menu", "View"};
    static const char *const ps[PB_N] = {"Cross", "Circle", "Square", "Triangle", "L1", "R1", "L2", "R2", "L3 (left stick click)", "R3 (right stick click)", "D-pad up", "D-pad down", "D-pad left", "D-pad right", "Options", "Share / Create"};
    u32 *ui = gpu_ui(); return b < PB_N ? (ui && ui[220] == 2 ? ps[b] : xb[b]) : "?"; }
static void pl_load(void) {
    if (g_pl_loaded) return; g_pl_loaded = 1; for (int i = 0; i < PB_N; i++) g_pl[i] = g_pl_default[i];
    IMP HANDLE WINAPI CreateFileA(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE); IMP BOOL WINAPI ReadFile(HANDLE, void *, DWORD, DWORD *, void *); IMP BOOL WINAPI CloseHandle(HANDLE);
    char t[900]; DWORD n = 0; HANDLE f = CreateFileA("inputmode.txt", 0x80000000, 1, 0, 3, 0x80, 0);
    if (f != (HANDLE)-1) { ReadFile(f, t, 15, &n, 0); CloseHandle(f); g_inmode = n && t[0] == 'k' ? 1 : n && t[0] == 'c' ? 2 : 0; }
    f = CreateFileA("padbinds.txt", 0x80000000, 1, 0, 3, 0x80, 0); if (f == (HANDLE)-1) return;
    n = 0; ReadFile(f, t, 899, &n, 0); CloseHandle(f); u8 v[PB_N]; u32 k = 0, x = 0, used = 0; int st = 0, ok = 1;   /* the number at the start of each line; every button once */
    for (DWORD i = 0; i <= n && k < PB_N; i++) { char c = i < n ? t[i] : 10;
        if (c >= '0' && c <= '9' && st < 2) { x = x * 10 + (u32)(c - '0'); st = 1; } else if (c == 10) { if (st) { if (x >= PB_N || (used >> x & 1)) { ok = 0; break; } used |= 1u << x; v[k++] = (u8)x; } x = 0; st = 0; } else st = 2; }
    if (ok && k == PB_N) { for (int i = 0; i < PB_N; i++) g_pl[i] = v[i]; out("  [pad] loaded padbinds.txt\r\n"); } else out("  [pad] padbinds.txt is not complete: the usual layout\r\n"); }
static void pl_save(void) {
    IMP HANDLE WINAPI CreateFileA(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE); IMP BOOL WINAPI WriteFile(HANDLE, const void *, DWORD, DWORD *, void *); IMP BOOL WINAPI CloseHandle(HANDLE);
    char t[900]; u32 q = 0; DWORD w; HANDLE f;
    for (int i = 0; i < PB_N; i++) { if (g_pl[i] >= 10) t[q++] = '1'; t[q++] = (char)('0' + g_pl[i] % 10); const char *l = " # "; while (*l) t[q++] = *l++; for (l = g_pa_label[i]; *l; l++) t[q++] = *l; l = " = "; while (*l) t[q++] = *l++; for (l = pb_name(g_pl[i]); *l; l++) t[q++] = *l; t[q++] = 13; t[q++] = 10; }
    f = CreateFileA("padbinds.txt", 0x40000000, 0, 0, 2, 0x80, 0); if (f != (HANDLE)-1) { WriteFile(f, t, q, &w, 0); CloseHandle(f); }
    static const char *const md[3] = {"auto\r\n", "keyboard\r\n", "controller\r\n"}; const char *m = md[g_inmode]; q = 0; while (m[q]) q++;
    f = CreateFileA("inputmode.txt", 0x40000000, 0, 0, 2, 0x80, 0); if (f != (HANDLE)-1) { WriteFile(f, m, q, &w, 0); CloseHandle(f); } }
static void pm_poll(PCSTATE *p, int have) {   /* the buttons held, and who plays now */
    static const u16 xb[PB_N] = {0x1000, 0x2000, 0x4000, 0x8000, 0x100, 0x200, 0, 0, 0x40, 0x80, 1, 2, 4, 8, 0x10, 0x20};
    pl_load(); u32 m = 0; if (have) { for (int i = 0; i < PB_N; i++) if (p->buttons & xb[i]) m |= 1u << i; if (p->lt > 60) m |= 1u << PB_LT; if (p->rt > 60) m |= 1u << PB_RT; }
    g_padm = m; u32 was = g_ctl, now = GetTickCount();
    int view_mouse_raw(s32 *, s32 *); static s32 mx0, my0, acc; static u32 mt; s32 mx, my; int cap = view_mouse_raw(&mx, &my);
    if (g_inmode == 1 || !have) g_ctl = 0; else if (g_inmode == 2) g_ctl = 1;
    else {
        #define BIG(v) ((v) > 12000 || (v) < -12000)
        int kb = 0; for (int k = 1; k < 256 && !kb; k++) if (k != 0x0E && k != 0x0F && view_key(k)) kb = 1;
        if (now - mt > 300) { mt = now; acc = 0; } s32 dx = mx - mx0, dy = my - my0; if (cap) acc += (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy); if (acc > 60) kb = 1;   /* a nudged mouse is not the player's */
        if (m || BIG(p->lx) || BIG(p->ly) || BIG(p->rx) || BIG(p->ry)) g_ctl = 1; else if (kb) g_ctl = 0;
        #undef BIG
    }
    mx0 = mx; my0 = my;
    static u32 nl; if (g_ctl != was && nl++ < 60) { u32 *ui = gpu_ui(); out(g_ctl ? "  [pad] the controller plays" : "  [pad] keyboard and mouse play"); if (g_ctl && ui) out(ui[220] == 2 ? " (PlayStation)" : " (Xbox)"); out("\r\n"); }
    { u32 *ui = gpu_ui(); if (ui) { ui[222] = g_ctl; for (int i = 0; i < 4; i++) ui[224 + i] = (u32)g_pl[i * 4] | (u32)g_pl[i * 4 + 1] << 8 | (u32)g_pl[i * 4 + 2] << 16 | (u32)g_pl[i * 4 + 3] << 24; } } }
static int gun_zooms(u8 *w); static u8 *cur_gun(u8 *c);
static void pm_apply(PCSTATE *p, int play, u16 *b, u8 *an) {   /* the controller as the Xbox's own gamepad: the layout in play, the usual buttons in the menus */
    static const u8 ana[8] = {0, 1, 2, 3, 5 /* white */, 4 /* black */, 6, 7}; static const u16 dig[8] = {0x40, 0x80, 1, 2, 4, 8, 0x10, 0x20};
    g_pad_aim = play && (g_pl[PA_AIM] == PB_LT ? p->lt > 60 : g_padm >> g_pl[PA_AIM] & 1);
    { static int ext; int v = g_pl[PA_AIM] == PB_LT ? p->lt : g_pl[PA_AIM] == PB_RT ? p->rt : g_pad_aim ? 255 : 0;   /* ext: the highest value while pressed, the lowest while released */
      if (g_pad_tap) { if (v > ext) ext = v; if (v < ext - 50 || v <= 30) { g_pad_tap = 0; ext = v; } } else { if (v < ext) ext = v; if (v > 60 && v > ext + 50) { g_pad_tap = 1; ext = v; } } }
    for (int a = 0; a < PB_N; a++) { u32 ph = play ? g_pl[a] : g_pl_menu[a]; u32 v = ph == PB_LT ? p->lt : ph == PB_RT ? p->rt : (g_padm >> ph & 1) ? 255 : 0;
        if (play && a == PA_AIM) continue;
        if (a < 8) { if (v > an[ana[a]]) an[ana[a]] = (u8)v; } else if (v > 60) *b |= dig[a - 8]; } }
/* The right stick as the mouse: a round dead zone, slow near the middle, full speed at the rim; SENSITIVITY's controller sliders: LOOK, AIM (aim button held), SCOPE. */
static float sqrt_(float x); u32 pk_milli(int row);
#define VS_RAD 0.0004f   /* radians per count */
static void pad_look(PCSTATE *p, int play) {
    extern float g_vs_x, g_vs_y; g_vs_x = g_vs_y = 0; if (!g_ctl) g_pad_aim = 0; if (!g_ctl || !play) return;
    int scoped_ext(void); int row = scoped_ext() ? 2 : g_pad_aim ? 1 : 0; static const float full[3] = {3.4f, 1.7f, 0.6f};   /* radians per second at 50 */
    float x = (float)p->rx / 32767.0f, y = (float)p->ry / 32767.0f, m = sqrt_(x * x + y * y); if (m < 0.16f) return;
    float t = (m - 0.16f) / 0.80f; if (t > 1) t = 1; t = t * (0.35f + 0.65f * t); float r = full[row] * (float)pk_milli(row) * 0.001f / VS_RAD * t / m;
    g_vs_x = x * r; g_vs_y = -y * r * 0.6f; }
/* Flint's scoped guns (user, Dec 15: "flint is the only one to zoom in snipers", "make it a toggle for her so she can cycle through"): each press of aim (LT, right mouse button) is one
   step: level 1, level 2, out. Everybody else aims over the shoulder with every gun. Done with the game's own zoom button (0x80: DoAction 16, 0x122399: one level further, after the last
   one out), so it goes through the records online. */
static int flint_scope(void) { u8 *c = (u8 *)g_player_char; if (!c || !readable(c + 0xC, 4)) return 0; u8 *ty = *(u8 **)(c + 0xC); return (u32)ty > 0x10000 && readable(ty + 0x324, 4) && *(u32 *)(ty + 0x324) == 2 && gun_zooms(cur_gun(c)); }
u32 g_zooming;   /* zoomed in, or about to be: no sprint */
int aim_held(void) { return (view_key(0x02) || g_pad_aim) && !flint_scope(); }   /* the shoulder aim: not with her scoped gun (it pulled the camera against the zoom) */
/* Dec 15 (user: "flints zooming with sniper should be more responsive with fast clicks"): the presses are counted (up to 3 wait, 0.6 s at most) instead of one being remembered,
   each is 50 ms on + 50 ms off, and the game's own wait (timer +0x7C8: 0.85 s after zooming in, 0.9 s after zooming out) no longer holds a step back (zoom_hooks; the
   slide 0x122FA0 starts from where the view is, so it can be cut short). On every PC alike: online both need the same version. */
static void auto_zoom(u16 *b, int play) {
    static u32 t0, tq; static int was, q; static void *who; u8 *c = (u8 *)g_player_char; u32 now = GetTickCount(); int lock_mode_ext(void);
    int aim = (g_ctl && g_pad_tap) || (g_mouse_on && view_key(0x02)), edge = aim && !was; was = aim; g_zooming = 0;
    if (!play || !c || !readable(c + 0x7A8, 0x24)) { q = 0; return; } if (who != c) { who = c; q = 0; }
    int z = *(s32 *)(c + 0x7A8); u32 el = t0 ? now - t0 : 100000;
    if (!flint_scope() || lock_mode_ext() || (q && now - tq > 600)) q = 0; else if (edge) { if (q < 3) q++; tq = now; }
    g_zooming = z != 0 || q || el < 300;
    if (el < 50) { *b |= 0x80; return; }   /* the press */
    if (!q || el < 100) return;
    q--; t0 = now | 1; *b |= 0x80; static u32 nl; if (nl++ < 40) { out("  [autozoom] Flint, from level "); dec((u32)z); out("\r\n"); } }
static void zoom_hooks(void) {   /* the two tests of +0x7C8 in DoAction 16: first step in, step out */
    u8 *a = (u8 *)0x1223D6, *b = (u8 *)0x122470; if (a[0] != 0x7A || a[1] != 0x4C || b[0] != 0x7A || b[1] != 0xB2) { out("Zoom wait: bytes differ\r\n"); return; }
    a[0] = a[1] = b[0] = b[1] = 0x90; out("Zoom wait: off\r\n"); }
/* Crouch on / off with one press (the game crouches only while the button is held). Ended by a jump, by sprinting (keyboard), or by changing character. */
static void crouch_toggle(u16 *b, u8 *an, int play) {
    static int prev; static void *who; int c = (*b & 0x40) != 0; *b &= ~0x40;
    if (!play) { prev = c; return; }
    if (who != g_player_char) { who = g_player_char; g_crouch = 0; }
    if (c && !prev) { g_crouch ^= 1; static u32 nl; if (nl++ < 20) out(g_crouch ? "  [crouch] on\r\n" : "  [crouch] off\r\n"); } prev = c;
    if (an[0] > 60) g_crouch = 0;
    if (g_crouch) *b |= 0x40; }
