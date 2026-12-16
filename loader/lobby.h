/* lobby.h - part of input.c (Dec 14, user: "i want the lobby to be the last screen before the mission and the host readying up should not start the
   mission there should be a green check mark next to the persons gamer tag ... and the changing of weapons doesnt seem to stick").

   What was wrong: after the host's A in the lobby (0xE3366B5D) the game opens JOIN CAMPAIGN (0x0130D4E8), four panes, one per controller, each going
   through 0x1CA7CB7B Press START to join, 0xEFF8BF10 Select Profile, 0xFA2E32B7 Select Team, 0xEBAD668D Select Character, 0xE3CB03C9 Controller ready. Only
   there the hero is really chosen (0xF2E40: record +0x10 = the character's name hash, flags |= 4 | 0x20). The lobby's CHOOSE HERO wrote record
   +0x98 / +0x14, which are the TEAM (Blue, Red, Green, Yellow), so the pick never counted. EDIT CLASS was hooked into the deathmatch squads only (0x884B0).

   Now:
   - Each player's lobby choice (hero, two weapons, picked, ready) travels in three spare bytes of the game's own record (+0xA5..+0xA7; records
     are 0xA8 bytes and sent whole, 0x1EBA10; the game uses only the low byte of +0xA4). lb_make / lb_get. The owner writes it again if it got lost.
   - Enter = ready on / off. The host's PC presses A for the host once every joined player is ready with a different hero (1.2 s, so that all see the checks).
   - JOIN CAMPAIGN is then passed by lb_join_stage on every PC, under the lobby's picture (RING ui[100]: the viewer covers the game's screen): profile A, team A,
     character = the lobby's hero (or, where the mission does not have the hero, the first one the game offers), and START on the host when everybody has the game's
     own ready flag (0x20). A message box, or 25 s without a start, gives the game's own screen and the keys back.
   - The weapons are given where a campaign level gives a player character his inventory (0x112F45 from the campaign, 0x112FB6 from the level): lb_give, on every
     PC alike from the records, at the start of every chapter. A weapon that the level does not have is left out (the usual one stays).
   A player with an older version has no such bytes: counts as ready, and then nobody gets changed weapons (the world must be the same on all PCs). */
#define LB_JOIN 0x0130D4E8u
static const u32 g_lb_char[4] = {0xFC310D72u, 0xF1DA9590u, 0x1639D89Cu, 0x023E2095u};   /* tex, brutus, hawk, flint */
static u32 lb_sum(u32 v) { return ((v ^ v >> 4 ^ v >> 8 ^ v >> 12 ^ v >> 16) & 15) ^ 5; }
int wpn_pack(void);   /* patch.c: this PC's chapters have all 27 weapons (0x2C in place of 0x2B) */
static u32 lb_make(int hero, int w0, int w1, int picked, int ready) {
    u32 v = (u32)(w0 < 0 ? 31 : w0) | (u32)(w1 < 0 ? 31 : w1) << 5 | (u32)(hero & 3) << 10 | (u32)(picked != 0) << 12 | (u32)(ready != 0) << 13 | (wpn_pack() ? 0x2Cu : 0x2Bu) << 14; return v | lb_sum(v) << 20; }
static int lb_get(u8 *r, u32 *out_v) {   /* 1 = this player's loader sent its lobby choice */
    u32 v = *(u32 *)(r + 0xA4) >> 8; *out_v = v; return ((v >> 14 & 63) == 0x2B || (v >> 14 & 63) == 0x2C) && (v >> 20) == lb_sum(v & 0xFFFFF); }
#define LB_HERO(v) ((int)((v) >> 10 & 3))
#define LB_PICKED(v) ((v) >> 12 & 1)
#define LB_READY(v) (((v) >> 12 & 3) == 3)
static u32 g_lb_snap[8];   /* the last choice seen of each player since the lobby opened (for a player who left before a later chapter) */
static int g_lb_old;       /* a player without this feature was in the lobby */
static int lb_dm(void) {   /* a deathmatch lobby (game type): left to the game */
    u8 *top = *(u8 **)0x469B58; if (!top || !readable(top + 8, 4)) return 0; u8 *o = *(u8 **)(top + 8); if (!o || !readable(o, 4)) return 0;
    u32 *vt = *(u32 **)o; if (!readable(vt + 0x58 / 4, 4)) return 0; u32 fn = vt[0x58 / 4]; if (fn < 0x10000 || fn > 0x400000) return 0;
    u32 *t = ((u32 *(__thiscall *)(void *))fn)(o); return t && readable(t, 4) && (*t == 0x120785EFu || *t == 0xEFB18D28u); }
static void lb_send(u32 n) {   /* passes the record on to the other PCs (lobby object vfunc 0x134) */
    u8 *o = *(u8 **)(*(u8 **)0x469B58 + 8); u32 *vt = *(u32 **)o; if (!readable(vt + 0x134 / 4, 4)) return; u32 fn = vt[0x134 / 4]; if (fn < 0x10000 || fn > 0x400000) return;
    ((void (__thiscall *)(void *, u32))fn)(o, n); }
static void lb_keep(u32 n, u32 want) {   /* this PC's player: the record carries want */
    static u32 t; u8 *r = lobby_rec(n); if (!r) return; u32 *p = (u32 *)(r + 0xA4); if (*p >> 8 == want) return;
    u32 now = GetTickCount(); if (t && now - t < 200) return; t = now | 1;
    *p = (*p & 0xFF) | want << 8; lb_send(n); out("  [lobby] own choice sent: "); hex(want); out("\r\n"); }
static int hero_taken(int h, u32 me) {   /* a ready player holds this hero */
    for (u32 n = 1; n <= 8; n++) { if (n == me) continue; u8 *r = lobby_rec(n); u32 v; if (r && (r[0] & 1) && lb_get(r, &v) && LB_READY(v) && LB_HERO(v) == h) return (int)n; }
    return 0; }
static int lb_all_ready(u32 *joined) {   /* everyone joined is ready, with different heroes */
    u32 j = 0, ok = 1, used = 0; for (u32 n = 1; n <= 8; n++) { u8 *r = lobby_rec(n); u32 v; if (!r || !(r[0] & 1)) continue; j++; if (!lb_get(r, &v)) continue;   /* an older version: cannot say it */
        if (!LB_READY(v) || (used >> LB_HERO(v) & 1)) ok = 0; used |= 1u << LB_HERO(v); }
    *joined = j; return ok && j > 0; }
static char g_tag_nm[9][17];   /* Dec 14: each player's name as the lobby showed it, kept for the match (name tags) */
const char *lb_tag_name(u32 n) { return n >= 1 && n <= 8 && g_tag_nm[n][0] ? g_tag_nm[n] : 0; }
static void lobby_feed(void) {   /* RING ui[16..18], ui[32..95]: the roster for the viewer (bfgl.c roster_draw, lab_draw) */
    u32 *ui = gpu_ui(); if (!ui) return; u32 now = GetTickCount(); static int was; static char names[8][16];
    if (!menu_is_open(LOBBY_MENU)) { ui[16] = 0; ui[100] = 0; was = 0; return; }
    if (!was) { was = 1; g_lb_old = 0; for (int i = 0; i < 8; i++) { g_lb_snap[i] = 0; names[i][0] = 0; } }
    gt_load(); u32 cnt = 0; static u32 seen[8];
    for (u32 n = 1; n <= 8; n++) {
        u32 *w = ui + 32 + (n - 1) * 8; for (int k = 0; k < 8; k++) w[k] = 0;
        u8 *r = lobby_rec(n); if (!r || !(r[0] & 1)) { seen[n - 1] = 0; names[n - 1][0] = 0; g_lb_snap[n - 1] = 0; continue; }
        u32 con = *(u32 *)(r + 8), fl = r[0] & 0xFF, v, ch = 4; int loc = gt_player_local(n);
        if (lb_get(r, &v)) { g_lb_snap[n - 1] = v; fl &= ~0x20u; if (LB_READY(v)) fl |= 0x20; if (LB_PICKED(v)) ch = (u32)LB_HERO(v); }   /* 0x20 for the viewer = ready in the lobby */
        else if (r[0] & 4) for (u32 h = 0; h < 4; h++) if (*(u32 *)(r + 0x10) == g_lb_char[h]) ch = h;
        if (loc) fl |= 0x100; if (con == 0) fl |= 0x200;
        char nm[17]; int L = 0;
        if (loc && g_gt_len) for (; L < g_gt_len; L++) nm[L] = g_gt[L];
        else { u16 *t = (u16 *)(r + 0x18); for (; L < 16 && t[L]; L++) nm[L] = t[L] < 0x80 ? (char)t[L] : '?'; }
        if (!L) { const char *d = "PLAYER "; for (; d[L]; L++) nm[L] = d[L]; nm[L++] = (char)('0' + n); }
        for (; L < 16; L++) nm[L] = 0;
        if (!loc) { static const char df[8] = "DEFAULT"; int d = 1; for (int i = 0; i < 8; i++) if (nm[i] != df[i]) d = 0;   /* the JOIN CAMPAIGN screen puts the profile's name over the gamer tag */
            if (d && names[n - 1][0]) for (int i = 0; i < 16; i++) nm[i] = names[n - 1][i]; else if (!d) for (int i = 0; i < 16; i++) names[n - 1][i] = nm[i]; }
        w[0] = fl; w[1] = con; w[2] = ch; for (int i = 0; i < 4; i++) { u32 x = 0; for (int b = 0; b < 4; b++) x |= (u32)(u8)nm[i * 4 + b] << (b * 8); w[3 + i] = x; }
        cnt++; nm[16] = 0; for (int i = 0; i < 17; i++) g_tag_nm[n][i] = nm[i];
        u32 sig = ((fl << 16 | (u32)r[0] << 4) ^ con << 8 ^ ch) + 1; if (sig != seen[n - 1]) { seen[n - 1] = sig; out("  [lobby] player "); dec(n); out(": "); out(nm[0] ? nm : "?"); out(" flags "); hex(fl); out(" game's "); hex(r[0]); out(" console "); dec(con); out(" hero "); dec(ch); out(lb_get(r, &v) ? "\r\n" : " (no lobby choice sent)\r\n"); } }
    { u8 *mt = menu_top(); u32 top = mt ? *(u32 *)(mt + 0x24) : 0; static u32 last_top; ui[18] = top;   /* Dec 7: the menu on top (the viewer hides the lab while another one is) */
      if (top != last_top) { last_top = top; out("  [lobby] top menu "); hex(top); out("\r\n"); } }
    ui[17] = cnt; ui[16] = now | 1; }
static u8 *lb_menu(u32 name) {   /* the open menu of this name, anywhere in the list */
    u8 *m = menu_system(); if (!m || !readable(m + 8, 4)) return 0; u8 *sen = *(u8 **)(m + 8); if (!sen || !readable(sen, 12)) return 0;
    int k = 0; for (u8 *nd = *(u8 **)(sen + 4); nd && nd != sen && k < 48 && readable(nd, 12); nd = *(u8 **)(nd + 4), k++) { u8 *mo = *(u8 **)(nd + 8); if (mo && readable(mo, 0x7C) && *(u32 *)(mo + 0x24) == name && menu_mine(mo)) return mo; }
    return 0; }
static int lb_select(u8 *mo, int h, u32 me) {   /* Select Character: the list (child 0xF39F1075, items +0x64..+0x68, item +0x24 = character, +0x70 = the chosen one) on this hero; else on the first one nobody has */
    u8 **b = *(u8 ***)(mo + 0x74), **e = *(u8 ***)(mo + 0x78); u8 *c = 0; if (!b || e < b || e - b > 64 || !readable(b, (u32)((e - b) * 4) + 4)) return -1;
    for (u8 **q = b; q < e; q++) if (*q && readable(*q, 0x74) && *(u32 *)(*q + 0x24) == 0xF39F1075u) { c = *q; break; }
    if (!c) return -1; u8 **ib = *(u8 ***)(c + 0x64), **ie = *(u8 ***)(c + 0x68); if (!ib || ie <= ib || ie - ib > 32 || !readable(ib, (u32)((ie - ib) * 4))) return -1;
    u8 *o = *(u8 **)(*(u8 **)0x469B58 + 8); u32 fn = (*(u32 **)o)[0x158 / 4]; u8 *r = lobby_rec(me); if (!r || fn < 0x10000 || fn > 0x400000) return -1;   /* vfunc 0x158 (record, character): 0 = this player may have it */
    int idx = -1; for (int pass = 0; pass < 2 && idx < 0; pass++) for (int i = 0; ib + i < ie && idx < 0; i++) { u8 *it = ib[i]; if (!it || !readable(it + 0x24, 4)) continue;
        if (pass == 0 && (h < 0 || *(u32 *)(it + 0x24) != g_lb_char[h & 3])) continue; if (!((int (__thiscall *)(void *, void *, void *))fn)(o, r, it + 0x24)) idx = i; }
    if (idx >= 0) *(s32 *)(c + 0x70) = idx; return idx; }
static int g_lb_solo;
static void lb_solo(int on) {   /* Dec 14 (user: "allow me to start an online match alone"): the game wants 2 consoles at three places (lobby A 0xF53DC, launch 0xF30AF, a player left
    the join screen 0xF6304). Lowered only while a lone host has pressed S, so that a friend dropping out still stops a normal start */
    if (on == g_lb_solo) return; u8 *a = (u8 *)0xF53DC, *b = (u8 *)0xF30AF, *c = (u8 *)0xF6304; int o = g_lb_solo;
    if (a[0] != 0x83 || a[1] != 0xF8 || a[2] != 2 - o || b[0] != 0x83 || b[1] != 0xF8 || b[2] != 1 - o || c[0] != 0x83 || c[1] != 0xF8 || c[2] != 1 - o) { out("  [lobby] start alone: bytes differ\r\n"); return; }
    a[2] = (u8)(2 - on); b[2] = c[2] = (u8)(1 - on); g_lb_solo = on; out(on ? "  [lobby] starting alone\r\n" : "  [lobby] start alone off\r\n"); }
static int g_lb_auto;   /* 1 = passing JOIN CAMPAIGN, 2 = given back to the player */
static void lb_join_stage(u32 me, int hero, u16 *pb, u8 *an, XSTATE *s) {   /* JOIN CAMPAIGN is open over the lobby */
    static u32 t0, tm, last; static int why; u32 now = GetTickCount(); u32 *ui = gpu_ui();
    if (!g_lb_auto) { g_lb_auto = 1; t0 = now; tm = now; last = 0; why = 0; out("  [lobby] everyone is ready: passing the game's join screen\r\n"); }
    if (g_lb_auto == 2) { ui[100] = 0; return; }
    if (now - t0 > 25000) { g_lb_auto = 2; out("  [lobby] no start after 25 s: the game's own screen is shown\r\n"); ui[100] = 0; return; }
    u8 *top = menu_top(); u32 th = top ? *(u32 *)(top + 0x24) : 0;
    if (th != LB_JOIN && th != LOBBY_MENU && th != 0x1CA7CB7Bu && th != 0xEFF8BF10u && th != 0xFA2E32B7u && th != SELCHAR_MENU && th != 0xE3CB03C9u) {   /* a message: the player's */
        ui[100] = 0; if (why != 9) { why = 9; out("  [lobby] a message on the join screen: "); hex(th); out("\r\n"); } return; }
    u8 *mo; u32 nm; if ((mo = lb_menu(0xE3CB03C9u))) nm = 0xE3CB03C9u; else if ((mo = lb_menu(SELCHAR_MENU))) nm = SELCHAR_MENU; else if ((mo = lb_menu(0xFA2E32B7u))) nm = 0xFA2E32B7u; else if ((mo = lb_menu(0xEFF8BF10u))) nm = 0xEFF8BF10u; else nm = 0x1CA7CB7Bu;
    if (nm != last) { last = nm; tm = now; out("  [lobby] join screen step "); hex(nm); out("\r\n"); }
    u32 el = now - tm, ph = el % 700; int press = el >= 150 && ph >= 150 && ph < 330, st = 0, a = 0;   /* let go first, then short presses */
    if (nm == 0xE3CB03C9u) {   /* this player is in: the host starts once every record has the game's own ready flag */
        u8 *r = lobby_rec(me); if (r && *(u32 *)(r + 8) == 0) { u32 j = 0, k = 0; for (u32 n = 1; n <= 8; n++) { u8 *q = lobby_rec(n); if (q && (q[0] & 1)) { j++; if (q[0] & 0x20) k++; } }
            static u32 tr; if (j != k || j < (g_lb_solo ? 1u : 2u)) tr = 0; else if (!tr) tr = now | 1; if (tr && (s32)(now - tr) > 500) st = press; } }
    else if (nm == SELCHAR_MENU) { int i = lb_select(mo, hero, me); if (i >= 0) a = press; if (why != 100 + i) { why = 100 + i; out("  [lobby] select character: item "); dec((u32)i); out("\r\n"); } }
    else if (nm == 0x1CA7CB7Bu) { if (el > 1500) st = press; }   /* a joined player's pane goes on by itself */
    else a = press;
    *pb = st ? 0x10 : 0; for (int i = 0; i < 8; i++) an[i] = 0; s->lx = s->ly = s->rx = s->ry = 0; if (a) an[0] = 255;
    ui[100] = now | 1; ui[101] = 1; }
/* Dec 15 (user: "make it so only the available option show in edit class"): the weapons that every chapter of a mission has (bit = g_wpn_name index; from the object types
   DEFINED in objecttypes-<chapter>.xmb). Mission: the session's own record (0x1ED100: 0x224 bytes, the same on the host and a joined PC), +0x184 = the level's file name. */
static const struct { char n[4]; u32 m; } g_lo_lv[] = {{"e01", 0x111C4B2}, {"e05", 0x101C692}, {"e06", 0x139C4A4}, {"e10", 0x139C4A4}, {"e13", 0x02E2C05}, {"e16", 0x1138964}, {"e23", 0x11B8FAF}, {"e34", 0x4BE3E0C}, {"e40", 0x7B2BA68}, {"m01", 0x1018480}, {"m02", 0x109C6CA}, {"m03", 0x009C49A}, {"m04", 0x10BEDED}, {"m05", 0x11B81E4}, {"m07", 0x10FE60D}, {"m08", 0x12FEC65}, {"m09", 0x03E3B49}, {"m14", 0x372328C}, {"tut", 0x0014400}};
static u32 lb_avail(void) {   /* asked twice a second; all bits = not known, or the weapon packs are in */
    static u32 t, mask = 0x7FFFFFF; static char was[4]; u32 now = GetTickCount(); if (t && now - t < 500) return mask; t = now | 1; u32 m = 0x7FFFFFF;
    u8 *net = *(u8 **)0x46995C; static u32 rec[0xA0]; char nm[4] = {0};
    if (!wpn_pack() && net && readable(net, 0x24) && *(u32 *)(net + 0x1C) && *(u32 *)(net + 0x18)) {
        u32 a = (u32)net, c, d; __asm__ volatile("pushl %%edx\n\tcall *%%ecx" : "+a"(a), "=c"(c), "=d"(d) : "1"(0x1ED100u), "2"(rec) : "memory", "cc");
        if (a & 255) { const char *s = (const char *)rec + 0x184; for (int i = 0; i < 3 && s[i]; i++) nm[i] = s[i] >= 'A' && s[i] <= 'Z' ? (char)(s[i] + 32) : s[i];
            for (u32 i = 0; i < sizeof g_lo_lv / sizeof g_lo_lv[0]; i++) if (nm[0] == g_lo_lv[i].n[0] && nm[1] == g_lo_lv[i].n[1] && nm[2] == g_lo_lv[i].n[2]) m = g_lo_lv[i].m; } }
    if (m != mask || nm[0] != was[0] || nm[1] != was[1] || nm[2] != was[2]) { for (int i = 0; i < 4; i++) was[i] = nm[i]; out("  [loadout] mission "); out(nm[0] ? nm : "not known"); out(": weapons "); hex(m); out("\r\n"); }
    return mask = m; }
static int lo_cur(int h, int sl) {   /* the choice where the mission has it, else -1 = the usual one (loadout.txt keeps the choice for other missions) */
    int k = g_lo[h][sl]; return k >= 0 && (lb_avail() >> k & 1) ? k : -1; }
static int lo_shown(int h, int sl) { int k = lo_cur(h, sl); return k >= 0 ? k : g_lo_def[h][sl]; }
static void class_screen(u16 *pb, u8 *an, XSTATE *s) {
    static int open, sel, need_release, eh, pick, hero, picked, ready; static u8 prev[256]; static int pdir;   /* eh = the hero shown in CHOOSE HERO (H) / edited in EDIT CLASS (C); hero: the one taken */
    static u32 tried, t_all, me_last, want; static int aprev;   /* tried: a ready press held back */
    u32 *ui = gpu_ui(); if (!ui) return; u32 now = GetTickCount();
    if (!menu_is_open(LOBBY_MENU)) { if (open) lo_save(); lb_solo(0); open = pick = picked = ready = 0; t_all = 0; want = 0; aprev = 1; g_lb_auto = 0; ui[20] = ui[27] = 0; ui[19] = 0; ui[100] = ui[101] = 0; return; }
    u8 *mo = menu_top(); int lobby = mo && *(u32 *)(mo + 0x24) == LOBBY_MENU, join = lb_menu(LB_JOIN) != 0;
    if (lb_dm()) { ui[19] = ui[20] = ui[27] = ui[100] = ui[101] = 0; if (lobby && key(0x0D)) { *pb &= ~0x10; an[0] = 255; } return; }   /* deathmatch: Enter = the game's A, as before */
    u32 me = 0; for (u32 n = 1; n <= 8; n++) { u8 *r = lobby_rec(n); if (r && (r[0] & 1) && gt_player_local(n)) { me = n; break; } }
    if (me) me_last = me;
    if (join) { if (open) { open = 0; lo_save(); } pick = 0; ui[20] = ui[27] = 0; ui[19] = 0;
        if (me && want) lb_keep(me, want); if (picked && me_last) lb_join_stage(me_last, hero, pb, an, s); return; }
    g_lb_auto = 0; ui[100] = 0;
    if (!lobby || !me) { if (open) { open = 0; lo_save(); } pick = 0; ui[20] = ui[27] = 0; ui[19] = 0; return; }
    if (!pick && !open && picked) eh = hero;
    lo_load();
    u8 down[256]; for (int k = 1; k < 256; k++) down[k] = (u8)key(k);
    {   /* Dec 15: the controller here: Y (Triangle) = CHOOSE HERO, X (Square) = EDIT CLASS, A = ready / take it, B = back */
        int pa = g_padm >> PB_A & 1, pbk = g_padm >> PB_B & 1, st = g_padm >> PB_START & 1;
        if (g_padm >> PB_Y & 1) down['H'] = 1; if (g_padm >> PB_X & 1) down['C'] = 1; if (pbk) down[0x1B] = 1; if (pa && (pick || open || prev[0x20])) down[0x20] = 1;
        if (open && (pa || st)) down[0x0D] = 1;
        if (pick && (s->lx < -16000 || (g_padm >> PB_LEFT & 1))) down['A'] = 1; if (pick && (s->lx > 16000 || (g_padm >> PB_RIGHT & 1))) down['D'] = 1; }
    #define LO_PRESSED(k) (down[k] && !prev[k])
    int auto_a = 0, taken = picked ? hero_taken(hero, me) : 0;
    if (ready && taken && taken < (int)me) { ready = 0; tried = now | 1; out("  [lobby] hero taken by a player before this one: not ready\r\n"); }   /* both took it at the same time: the first player keeps it */
    static int hold; if (hold) { if (down[0x20] || down[0x1B]) { *pb = 0; for (int i = 0; i < 8; i++) an[i] = 0; } else hold = 0; }   /* the Space / Esc that closed CHOOSE HERO is not also the game's A / B */
    if (pick) {   /* CHOOSE HERO: A / D the hero, Space = this hero, Esc = keep the one you had */
        int dir = down['A'] ? 3 : down['D'] ? 4 : 0;   /* Dec 8 (user): A / D switch the hero */
        int ok = LO_PRESSED(0x20), cancel = LO_PRESSED(0x1B);
        if (need_release) { if (!dir && !down['H'] && !down[0x20]) need_release = 0; dir = 0; ok = cancel = 0; }
        if (dir && dir != pdir) { for (int t = 0; t < 4; t++) { eh = (eh + (dir == 4 ? 1 : 3)) & 3; if (!hero_taken(eh, me)) break; } }   /* Dec 9: heroes a ready player holds are skipped */
        else if (hero_taken(eh, me)) { for (int t = 0; t < 4; t++) { eh = (eh + 1) & 3; if (!hero_taken(eh, me)) break; } }
        pdir = dir;
        if (ok && hero_taken(eh, me)) ok = 0;
        if (ok) { pick = 0; hold = 1; hero = eh; picked = 1; out("  [loadout] choose hero: confirmed "); dec((u32)hero); out("\r\n"); }
        else if (cancel) { pick = 0; hold = 1; eh = hero; out("  [loadout] choose hero: cancelled\r\n"); }
        *pb = 0; for (int i = 0; i < 8; i++) an[i] = 0; s->lx = s->ly = s->rx = s->ry = 0; }
    else if (!open) {
        int go = down[0x0D] || an[0] > 64 || (*pb & 0x10), edge = go && !aprev; an[0] = 0; *pb &= ~0x10; if (g_ctl) an[2] = an[3] = 0;   /* Enter / A / START = ready on and off; none of them reaches the game (nor the controller's X and Y) */
        if (edge && !hold) { if (ready) { ready = 0; out("  [lobby] not ready\r\n"); }
            else if (!picked || hero_taken(hero, me)) { tried = now | 1; out("  [loadout] ready held back: no free hero picked\r\n"); }
            else { ready = 1; out("  [lobby] ready\r\n"); } }
        if (LO_PRESSED('C')) { open = 1; ready = 0; sel = 0; need_release = 1; out("  [loadout] edit class opened\r\n"); }   /* changing something takes the ready back */
        else if (LO_PRESSED('H')) { pick = 1; ready = 0; need_release = 1; out("  [loadout] choose hero opened\r\n"); }
        aprev = go;
        u8 *r = lobby_rec(me); u32 j = 0; int all = ready && lb_all_ready(&j);
        if (all && j == 1 && *(u32 *)(r + 8) == 0 && fattr_cached("startalone.txt") != 0xFFFFFFFF) { if (LO_PRESSED('S')) lb_solo(1); } else lb_solo(0);   /* (user: not in the download; startalone.txt = on) */
        if (!all || (j < 2 && !g_lb_solo)) t_all = 0; else if (!t_all) { t_all = now | 1; out("  [lobby] everyone is ready\r\n"); }
        if (t_all && r && *(u32 *)(r + 8) == 0) { u32 el = now - t_all; if ((s32)el > 1200 && (el - 1200) % 900 < 200) auto_a = 1; } }   /* the host's PC goes on for everybody */
    else {
        int dir = (*pb & 1) || s->ly > 16000 || down[0x26] || down['W'] ? 1 : (*pb & 2) || s->ly < -16000 || down[0x28] || down['S'] ? 2 : (*pb & 4) || s->lx < -16000 || down[0x25] || down['A'] ? 3 : (*pb & 8) || s->lx > 16000 || down[0x27] || down['D'] ? 4 : 0;
        int done = LO_PRESSED('C') || LO_PRESSED(0x1B) || LO_PRESSED(0x0D);
        if (need_release) { if (!dir && !down['C']) need_release = 0; dir = 0; done = 0; }
        if (dir && dir != pdir) {
            if (dir == 1 || dir == 2) sel ^= 1;
            else { int sl = eh == 2 ? sel ^ 1 : sel;   /* Hawk: the panel's PRIMARY row is her rifle, the game's second slot */
                u32 m = g_lo_allow[eh][sl] & (lb_avail() | 1u << g_lo_def[eh][sl]); int k = lo_shown(eh, sl);
                for (int t = 0; t < 27; t++) { k = dir == 4 ? (k + 1) % 27 : (k + 26) % 27; if (m >> k & 1) break; }
                g_lo[eh][sl] = k == g_lo_def[eh][sl] ? -1 : k; } }
        pdir = dir;
        if (done) { open = 0; hold = 1; aprev = 1; lo_save(); out("  [loadout] edit class closed\r\n"); }
        *pb = 0; for (int i = 0; i < 8; i++) an[i] = 0; s->lx = s->ly = s->rx = s->ry = 0; }
    #undef LO_PRESSED
    for (int k = 0; k < 256; k++) prev[k] = down[k];
    if (auto_a) an[0] = 255;
    want = lb_make(hero, lo_cur(hero, 0), lo_cur(hero, 1), picked, ready); lb_keep(me, want);
    ui[26] = (u32)hero;   /* ui[26] = this PC's own hero */
    ui[21] = (u32)eh; ui[22] = (u32)sel; { int s0 = eh == 2 ? 1 : 0; ui[23] = (u32)lo_shown(eh, s0); ui[24] = (u32)lo_shown(eh, s0 ^ 1); }   /* shown order: primary, secondary */
    ui[25] = 0; ui[20] = open ? (now | 1) : 0; ui[27] = pick ? (now | 1) : 0;
    ui[101] = t_all ? 1 : 0;   /* everyone is ready */
    {   /* Dec 9: ui[19] = the lobby prompt: 0 none, 1 pick a hero first, 2 your hero was taken, 4 = ready (Enter takes it back); | 0x100 while a ready press was just held back */
        u32 st = !picked ? 1u : hero_taken(hero, me) && !ready ? 2u : ready ? 4u : 0u; if ((st & 3) && tried && (s32)(now - tried) < 2500) st |= 0x100; ui[19] = st; } }
/* ---- the weapons, when a campaign level gives a player character his inventory ---- */
static void lb_weapon(u8 *inv, u32 type, u32 slot) {   /* 0x14DCB0: eax = inventory, ebx = weapon type, stack = slot (1, 2); callee cleans */
    u32 a = (u32)inv; __asm__ volatile("pushl %%ecx\n\tmovl $0x14DCB0, %%ecx\n\tcall *%%ecx" : "+a"(a), "+c"(slot) : "b"(type) : "edx", "memory", "cc"); }
void __cdecl lb_give(u8 *c) {
    u8 *ty = *(u8 **)(c + 0xC), *inv = *(u8 **)(c + 0x2E8); if (!ty || !inv || !(ty[0x1A8] & 1)) return;   /* player characters only */
    static const signed char sk2h[5] = {-1, 1, 3, 0, 2}; u32 sk = *(u32 *)(ty + 0x324); int h = sk < 5 ? sk2h[sk] : -1; if (h < 0) return;   /* combat skill: 1 Brutus, 2 Flint, 3 Tex, 4 Hawk */
    int w[2] = {-1, -1}; u8 *net = *(u8 **)0x46995C; int on = (u32)net > 0x10000 && *(u32 *)(net + 0x1C) != 0;
    if (!on) { lo_load(); w[0] = g_lo[h][0]; w[1] = g_lo[h][1]; }
    else { int any = 0; for (u32 n = 1; n <= 8; n++) { u8 *r = lobby_rec(n); u32 v = 0; int live = r && (r[0] & 1);
            if (live && !lb_get(r, &v)) { if (!g_lb_snap[n - 1]) { g_lb_old = 1; continue; } v = g_lb_snap[n - 1]; } else if (!live) v = g_lb_snap[n - 1];
            if (!v) continue; g_lb_snap[n - 1] = v; if ((v >> 14 & 63) != (wpn_pack() ? 0x2Cu : 0x2Bu)) g_lb_old = 1;   /* not the same weapons in the levels of all PCs */
            if (!any && LB_READY(v) && LB_HERO(v) == h) { any = 1; w[0] = (int)(v & 31); w[1] = (int)(v >> 5 & 31); } }
        if (g_lb_old) { out("  [loadout] a player has an older version or not the same weapons: the usual ones\r\n"); return; } }
    static const char *const hn[4] = {"Tex", "Brutus", "Hawk", "Flint"};
    for (int sl = 0; sl < 2; sl++) { int k = w[sl]; if (k < 0 || k > 26 || !(g_lo_allow[h][sl] >> k & 1)) continue;
        u32 t = lo_type(g_wpn_hash[k]); out("  [loadout] "); out(hn[h]); out(sl ? " weapon 2: " : " weapon 1: "); out(g_wpn_name[k]);
        if (!t) { out(" is not in this level, the usual one stays\r\n"); continue; }
        lb_weapon(inv, t, (u32)sl + 1); out(on ? " (online)\r\n" : "\r\n"); } }
static u32 __stdcall lb_campaign(u8 *c) { u32 r = ((u32 (__stdcall *)(u8 *))0x129080)(c); if (r & 255) lb_give(c); return r; }
__attribute__((naked)) static void lb_level(void) { __asm__ volatile(   /* in place of the call to 0x14DD50 (edi = inventory, ebx = the level's list); ebp = the character */
    "movl $0x14DD50, %eax\n\tcall *%eax\n\tpushal\n\tpushl %ebp\n\tcall _lb_give\n\taddl $4, %esp\n\tpopal\n\tret"); }
static void lb_hooks(void) {
    u8 *a = (u8 *)0x112F45, *b = (u8 *)0x112FB6; if (a[0] != 0xE8 || (u32)(a + 5) + *(s32 *)(a + 1) != 0x129080 || b[0] != 0xE8 || (u32)(b + 5) + *(s32 *)(b + 1) != 0x14DD50) { out("Lobby weapons: bytes differ\r\n"); return; }
    *(s32 *)(a + 1) = (s32)((u32)lb_campaign - (u32)(a + 5)); *(s32 *)(b + 1) = (s32)((u32)lb_level - (u32)(b + 5)); out("Lobby weapons: given at the start of each campaign level\r\n"); }
