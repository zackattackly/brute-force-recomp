/* Online play in step (Dec 3, after the third match; part of input.c). The game's online mode is lockstep: every PC runs the whole match itself from
   the players' inputs (a 36-byte record per player and step, 30 steps a second) and every ~2 s the host compares a checksum of all the characters.
   The smallest difference ends the match ("Peers out of sync!"). The mouse turn, sprint, aim-assist-off, re-aimed shots and our camera were applied on
   the player's own PC only, so the first mouse turn broke it. Now, while online:
   - the mouse's turn, the aim pitch and the flags travel in the record's unused bytes +0xA..+0x13 (the raw stick values, which only the sending PC
     uses; net_fill) and are applied on every PC, for every player, in the step the record belongs to (net_rec, net_apply);
   - everything else that changes the match on one PC only is off: our camera, the re-aimed shots, the arm poses (see g_online in input.c);
   - rsqrtss / rcpss are only estimates and differ between Intel and AMD: the game's 267 are replaced by exact ones (rs_patch; norsqrt.txt = off).
   Log: [sync] lines; when a match ends, the last 900 steps are listed, so the logs of two PCs show the first step that differs. */
typedef short s16;
static const char g_crlf[3] = {13, 10, 0};
u32 g_online;
typedef struct { u32 step, flags, hash; s16 yaw, pitch; u8 *c; u32 mv; } NetP;   /* mv: the last step with a mouse turn */
static NetP g_np[9];   /* players 1-8 */
#define NET_MARK 0xBF09
static u32 g_step(void) { return *(volatile u32 *)0x4698D0; }
static NetP *net_of(u8 *c) { if (c) for (int n = 1; n < 9; n++) if (g_np[n].c == c) return &g_np[n]; return 0; }
u32 net_flags(u8 *c) { NetP *p = net_of(c); return p ? p->flags : 0; }   /* 1 mouse, 2 sprint, 4 aiming, 8 lock-on special, 0x10 X held */
/* Flint's special locks onto enemies and the game then ignores all turning (0x11E5F4). A mouse turn lets go of the target for half a second (Dec 4, after the v0.113
   match: "can't turn for about five seconds"). Only what is in the records decides it, so it is the same on every PC. */
static u32 net_turning(NetP *p) { return p && p->step - p->mv < 30; }
u32 net_blank(u8 *c) { u32 f = net_flags(c); return (f & 1) && (!(f & 0x18) || ((f & 0x18) == 8 && net_turning(net_of(c)))); }   /* the lock-on's target is hidden (aim assist off), as offline */
u32 net_fric(u8 *c) { extern u32 g_rt; if (c == (u8 *)g_player_char) g_rt = *(u32 *)(c + 0x5E4);   /* what is under the reticle, for Interact (E); online it was never noted, so E did nothing */
    u32 f = net_flags(c); if (!(f & 1)) return 1; return f & 0x18 && !net_blank(c) ? *(u32 *)(c + 0x5E4) : 0; }   /* 1 = the game's own friction and pull */
static u32 g_replay;   /* netreplay.txt: a mission is played by itself, the same inputs at every step, fixed steps, fixed seed; what each step did goes to replayN.bin: two runs must be equal */
static u32 g_nettest;   /* nettest.txt: the online way of playing (mouse through the record, the game's camera) in a mission, to try it on one PC */
int rep_view(void);
static u32 g_nettest_(void) { return g_nettest && !g_replay; }
static u32 g_fill_st; static u16 tr_hash(u32 step); static void tr_peer(u32 n, u32 step, u16 theirs);
/* the mouse at once: every record of ours has a number (flags, bits 8-15); what the mouse did up to it is kept here, so that the picture can be turned by
   all that is sent but not yet played (draw_turn) */
static float g_mp_yaw, g_mp_y[256], g_mp_p[256]; static u32 g_mp_seq, g_mp_cur, g_mp_on;
static float g_nrt[3]; static u32 g_nrt_t;   /* Dec 6: the world point under the shoulder reticle (pic_begin), for the zoom-in lift */
static float g_cv_y, g_cv_p, g_cv_gy, g_cv_gp; /* the aim's correction, sent so far and wanted (pic_begin) */
static float net_k(void) { extern u32 g_ctl; float k = g_ctl ? 0.0004f /* VS_RAD */ : (float)g_sens[scoped() ? 2 : g_aiming ? 1 : 0] * 0.00006f; extern u32 g_sprint_pct; if (g_sprinting && g_sprint_pct && !g_ctl) k *= (float)g_sprint_pct * 0.01f; return k; }
/* ---- difficulty (the cause of the sixth match's difference) ---- Easy -4, Normal 0, Hard 4, read from this PC's own campaign with 0x7C720. Characters take
   1 + or - 0.1 x that damage (0x125600), triggers and the AI's aim use it too. The host was on Easy, the other PC on Normal: 1.4 times the damage to an enemy.
   The session is meant to bring it (0x1EEF81), but it arrived different. Now the host's records carry it (flags, bits 5-7) and the game gets that on every PC. */
s32 g_diff; static s32 g_diff_own; static u32 g_diff_set, g_diff_host;
static u8 *diff_game(void) { u8 *a = *(u8 **)0x469B58; return (u32)a > 0x10000 ? *(u8 **)(a + 8) : 0; }
u32 diff_on(void) { if (g_nettest_()) return g_diff_set; u8 *net = *(u8 **)0x46995C; return g_diff_set && (u32)net > 0x10000 && *(u32 *)(net + 0x1C) >= 3; }
__attribute__((naked)) static void diff_stub(void) { __asm__ volatile("pushl %ecx\n\t call _diff_on\n\t popl %ecx\n\t testl %eax, %eax\n\t je 1f\n\t movl _g_diff, %eax\n\t ret\n\t 1: movl (%ecx), %eax\n\t pushl %esi\n\t xorl %esi, %esi\n\t pushl $0x7C725\n\t ret"); }
static s32 diff_local(void) { u8 *g = diff_game(); u32 k = g_diff_set; g_diff_set = 0; s32 v = g ? ((s32 (__thiscall *)(void *))0x7C720)(g) : 0; g_diff_set = k; return v; }
static void diff_log(const char *t) { out("  [sync] difficulty "); out(g_diff < 0 ? "easy" : g_diff ? "hard" : "normal"); out(t); out(g_crlf); }
static u32 __thiscall diff_session(u8 *game, s32 v) {   /* a campaign match starts, on every PC: what the session says; the host keeps its own in its campaign */
    g_diff_own = diff_local(); u8 *net = *(u8 **)0x46995C; g_diff_host = (u32)net > 0x10000 && *(u32 *)(net + 0x18) ? ((u32 (__thiscall *)(void *))0x2E5880)(*(void **)(net + 0x18)) & 255 : 0;
    g_diff = v; g_diff_set = 1; diff_log(g_diff_host ? " in the session (this PC is the host)" : " in the session"); out("  [sync] this PC's own: "); out(g_diff_own < 0 ? "easy" : g_diff_own ? "hard" : "normal"); out(g_crlf);
    return ((u32 (__thiscall *)(void *, s32))0x7C750)(game, g_diff_host ? g_diff_own : v) & 255; }
static u32 diff_code(void) { if (g_nettest_()) { g_diff_own = diff_local(); g_diff_host = 1; } else if (!g_diff_host) return 0; return g_diff_own == -4 ? 1 << 5 : g_diff_own == 0 ? 2 << 5 : g_diff_own == 4 ? 3 << 5 : 0; }
static void diff_rec(u32 f) { u32 k = f >> 5 & 3; if (k < 1 || k > 3) return; s32 v = (s32)k * 4 - 8; if (v == g_diff && g_diff_set) return; g_diff = v; g_diff_set = 1; diff_log(", from the host's inputs"); }
/* Dead squad members come back at the next chapter (user, Dec 4). At a chapter's end 0x816F0 writes every member to the campaign (alive, health, weapons, ammo) and
   the next chapter builds the squad from it (0x129080). "Alive" is now always written, and for a dead one "has data" = 0: full health and the usual weapons. */
static void squad_patch(void) { static const u8 a0[5] = {0x0F, 0xB6, 0x54, 0x24, 0x13}, a1[5] = {0xBA, 1, 0, 0, 0},
        b0[24] = {0x85, 0xC0, 0x89, 0x44, 0x24, 0x60, 0x74, 8, 0x8A, 0x44, 0x24, 0x13, 0x84, 0xC0, 0x75, 8, 0xC7, 0x44, 0x24, 0x60, 1, 0, 0, 0},
        b1[24] = {0x80, 0x7C, 0x24, 0x13, 1, 0x74, 4, 0x31, 0xC0, 0xEB, 5, 0x85, 0xC0, 0x75, 1, 0x40, 0x89, 0x44, 0x24, 0x60, 0x90, 0x90, 0x90, 0x90};
    u8 *a = (u8 *)0x817B0, *b = (u8 *)0x81938; int ok = 1; for (int i = 0; i < 5; i++) ok &= a[i] == a0[i]; for (int i = 0; i < 24; i++) ok &= b[i] == b0[i];
    if (ok) { for (int i = 0; i < 5; i++) a[i] = a1[i]; for (int i = 0; i < 24; i++) b[i] = b1[i]; } out(ok ? "Dead squad members come back at the next chapter" : "Squad at the next chapter: bytes differ"); out(g_crlf); }
static void diff_patch(void) { u8 *p = (u8 *)0x1EEF81; if (*(u32 *)0x7C720 == 0x3356018B && *(u8 *)0x7C724 == 0xF6 && *(u32 *)p == 0x023092FF && !*(u16 *)(p + 4)) {
        *(u8 *)0x7C720 = 0xE9; *(s32 *)0x7C721 = (s32)((u32)diff_stub - 0x7C725); p[0] = 0xE8; *(s32 *)(p + 1) = (s32)((u32)diff_session - (u32)(p + 5)); p[5] = 0x90; out("Online: the host's difficulty for all PCs"); } else out("Online difficulty: bytes differ"); out(g_crlf); }
static u32 g_fire_t;   /* the player's fire button, last seen held in a step */
static float g_net_sp, g_net_cum;   /* the pitch as sent last; all changes of it so far (g_mp_p: up to each record) */
static float g_net_pend; static s32 g_net_lx, g_net_ly; static int g_net_init; static u8 *g_net_pc;
static u32 net_waiting(void);   /* 0x80: this PC had to wait for the others' inputs lately (Dec 6) */
void net_peer_wait(void);
void net_fill(u32 pad, u8 *rec) {   /* this PC's record for step + 3, just before it is queued and sent (once per step) */
    for (int i = 0xA; i < 0x14; i++) rec[i] = 0;
    *(u16 *)(rec + 0x10) = g_fill_st > 16 ? tr_hash(g_fill_st - 16) : 0;
    if (pad) return;
    int view_mouse(s32 *, s32 *), view_key(int); s32 mx, my; u32 on = view_mouse(&mx, &my) != 0, f = 0; mx += g_fake_dx; my += g_fake_dy;
    static u32 noff; if (!on) { g_net_init = 0; noff = 1; } if (on && !g_net_init) { g_net_init = 1; g_net_lx = mx; g_net_ly = my; g_net_pend = 0; }
    u8 *c = (u8 *)g_player_char; if (!c || !readable(c, 0x800)) c = 0; if (c != g_net_pc) { g_net_pc = c; g_net_pend = 0; g_cv_y = g_cv_p = g_cv_gy = g_cv_gp = 0; if (c) g_view_pitch = g_net_sp = *(float *)(c + 0x5F4); }
    if (on && noff) { noff = 0; if (c) g_view_pitch = g_net_sp = *(float *)(c + 0x5F4); g_cv_y = g_cv_p = g_cv_gy = g_cv_gp = 0; }   /* Dec 15: the mouse takes over from the controller: from where he looks now */
    extern float g_pose_t; g_pose_t = 0;
    if (on) { s32 dx = mx - g_net_lx, dy = my - g_net_ly; g_net_lx = mx; g_net_ly = my; f |= 1; g_aiming = aim_held();
        float k = net_k();
        if (c && lock_mode()) { f |= 8; g_cv_gy = g_cv_gp = 0; }   /* the special's lock turns her too: the pitch is sent as a change, not as a value */
        { g_net_pend += (float)(dx * g_yaw_sign) * k; if (g_net_pend > 3.0f) g_net_pend = 3.0f; if (g_net_pend < -3.0f) g_net_pend = -3.0f;
            if (!(f & 8)) g_view_pitch += (float)(-dy * g_pitch_sign) * k; if (g_view_pitch > 1.047f) g_view_pitch = 1.047f; if (g_view_pitch < -1.047f) g_view_pitch = -1.047f; }
        {   /* Dec 6: zooming in lifts the view onto where the shoulder reticle was (it sits 50 px above the centre), as offline (mouse_apply); zooming out lowers it back.
               In the pitch sent, so every PC aims there. (The scope came in low online.) */
            extern float g_hip_p11; static int wz; static float lt, la; static u32 zt; u32 nw = GetTickCount(); int z; if (scoped()) { z = 1; zt = nw; } else z = wz && nw - zt < 150;
            if (z && !wz && g_hip_p11 > 0.1f) { float t = (50.0f / 240.0f) / g_hip_p11; lt = t - t * t * t / 3.0f;
                if (g_nrt_t && nw - g_nrt_t < 1000 && c) { float P_[3], R_[3], F_[3], E[3], D[3]; char_basis(c, P_, R_, F_);   /* as offline: from the scope's eye onto the point that was under the reticle */
                    for (int q = 0; q < 3; q++) { E[q] = P_[q] + R_[q] * g_sc_off[0] + (q == 1 ? g_sc_off[1] : 0.0f) + F_[q] * g_sc_off[2]; D[q] = g_nrt[q] - E[q]; } float h = sqrt_(D[0] * D[0] + D[2] * D[2]);
                    if (h > 1.0f) lt = atan2_ext(D[1], h) - (g_view_pitch - la); }
                if (lt > 0.4f) lt = 0.4f; if (lt < -0.4f) lt = -0.4f; static u32 nl; if (nl++ < 20) { out("  [zoom] online in: pitch lift mrad "); fo(lt); out(g_crlf); } }
            if (!z && wz) lt = 0; wz = z;
            if (!(f & 8)) { float dl = (lt - la) * 0.25f; la += dl; g_view_pitch += dl; if (g_view_pitch > 1.047f) g_view_pitch = 1.047f; if (g_view_pitch < -1.047f) g_view_pitch = -1.047f; } }
        float st = g_net_pend; if (st > 1.5f) st = 1.5f; if (st < -1.5f) st = -1.5f; float cd = g_cv_gy - g_cv_y, ce = g_cv_gp - g_cv_p; if (cd > 0.03f) cd = 0.03f; if (cd < -0.03f) cd = -0.03f; if (ce > 0.03f) ce = 0.03f; if (ce < -0.03f) ce = -0.03f; g_cv_y += cd; g_cv_p += ce;
        s32 y = (s32)((st + cd) * 20000.0f); g_net_pend -= (float)y / 20000.0f - cd;   /* the rest waits for the next step */
        *(s16 *)(rec + 0xA) = (s16)y; { float sp = g_view_pitch + g_cv_p; if (sp > 1.047f) sp = 1.047f; if (sp < -1.047f) sp = -1.047f; if (f & 8) { s32 q = (s32)(((float)(-dy * g_pitch_sign) * k + ce) * 20000.0f); if (q > 20000) q = 20000; if (q < -20000) q = -20000; *(s16 *)(rec + 0xC) = (s16)q; g_net_cum += (float)q / 20000.0f;
                g_view_pitch = *(float *)(c + 0x5F4) + g_net_cum - g_mp_p[g_mp_cur] - g_cv_p; if (g_view_pitch > 1.047f) g_view_pitch = 1.047f; if (g_view_pitch < -1.047f) g_view_pitch = -1.047f; g_net_sp = g_view_pitch + g_cv_p; }
            else { *(s16 *)(rec + 0xC) = (s16)(s32)(sp * 20000.0f); g_net_cum += sp - g_net_sp; g_net_sp = sp; } }
        g_mp_yaw += (float)y / 20000.0f; if (g_aiming) f |= 4; if (x_held()) f |= 0x10; }
    if (g_sprinting) f |= 2; g_mp_on = on && c; g_mp_seq = (g_mp_seq + 1) & 255; g_mp_y[g_mp_seq] = g_mp_yaw; g_mp_p[g_mp_seq] = g_net_cum; f |= g_mp_seq << 8 | diff_code() | net_waiting();
    *(u16 *)(rec + 0xE) = (u16)f; *(u16 *)(rec + 0x12) = NET_MARK; }
void net_rec(u8 *dev, u8 *rec) {   /* every PC, every player: the record of the step that is about to run */
    u32 n = *(u32 *)(dev + 0xC0); if (n < 1 || n > 8) return; NetP *p = &g_np[n]; int ok = *(u16 *)(rec + 0x12) == NET_MARK;
    p->step = g_step(); p->flags = ok ? *(u16 *)(rec + 0xE) : 0; p->yaw = ok ? *(s16 *)(rec + 0xA) : 0; p->pitch = ok ? *(s16 *)(rec + 0xC) : 0; if (p->mv > p->step) p->mv = 0x80000000u; if ((p->flags & 1) && (p->yaw > 80 || p->yaw < -80)) p->mv = p->step; if (ok && p->c && p->c == (u8 *)g_player_char) { g_mp_cur = p->flags >> 8 & 255; if (rec[9] > 30) g_fire_t = GetTickCount() | 1; }
    if (ok) diff_rec(p->flags);
    if (ok && (p->flags & 0x80) && p->c && p->c != (u8 *)g_player_char) net_peer_wait();
    if (ok && p->step > 16) tr_peer(n, p->step - 16, *(u16 *)(rec + 0x10));
    u32 h = 2166136261u; for (int i = 0; i < 36; i++) h = (h ^ rec[i]) * 16777619u; p->hash = h; }
/* Dec 4 (ninth match: "their body should be locked to turning like Tex"): the game turns a body after the aim at the pace of its motion (+0x5FC), measured up to ~48
   degrees behind in a turn, more at the start of one. Every player's character with a mouse now has its body at the aim, as offline (body_target): part of the
   step, only from the record and the character, so the same on every PC. (atan2_ext is our own polynomial.) */
static u32 g_nb_at[9];   /* the step a player's character was last handled in */
int is_flint(u8 *c);
int net_body(u8 *c) { NetP *p = net_of(c); if (!p || is_flint(c) || !(p->flags & 1) || (p->flags & 8) || (c[0x70] & 1)) return 0; u32 d = g_step() - g_nb_at[p - g_np]; if (d >= 2) return 0; static u8 *last; static u32 nl; if (c != last && nl < 40) { last = c; nl++; out("  [body] held to the aim: character "); hex((u32)c); out(g_crlf); } return 1; }
/* ... and his shots: the guns aim at the point the game's camera looks at, and that camera turns toward the aim by at most 2 x the type's turn rate (+0x2D0) x step (0x7083E:
   in half angles, so ~6 rad/s): measured 20-85 degrees behind the aim after a fast swipe, with the body already there. For every player's character with a mouse the camera is at the aim at once. */
int flint_gamecam(void);
float __cdecl net_camrate(u8 *c) { extern u32 g_mouse_on; if (!g_online && c == (u8 *)g_player_char && g_mouse_on && g_sl_game && !is_flint(c) && fattr_cached("nospecialturn.txt") == 0xFFFFFFFF) return 1000.0f;   /* Dec 6: her special on the game camera with the turning lock (it jerked before the lock_mode flicker fix; on again for a test); nospecialturn.txt = off */ if (!g_online && c == (u8 *)g_player_char && g_mouse_on && flint_gamecam() && !is_flint(c) && !lock_mode()) return 1000.0f;   /* Dec 6: Flint offline on the game's camera with the turning lock (flintturn.txt): the camera at the aim at once, as online */
    if (g_online) { NetP *p = net_of(c); u8 *ty = readable(c + 0xC, 4) ? *(u8 **)(c + 0xC) : 0;   /* Dec 6: online, Flint's special with the turning lock: from the records alone (every PC the same) */
        if (p && (p->flags & 8) && (p->flags & 1) && ty && readable(ty + 0x324, 4) && *(u32 *)(ty + 0x324) == 2 && g_step() - g_nb_at[p - g_np] < 2) return 1000.0f; }
    return net_body(c) ? 1000.0f : *(float *)(*(u8 **)(c + 0xC) + 0x2D0) * 2.0f; }
__attribute__((naked)) static void camrate_stub(void) { __asm__ volatile("pushl %eax\n\t call _net_camrate\n\t popl %eax\n\t movl 0xc(%eax), %ecx\n\t ret"); }
void net_apply(u8 *pl, u8 *c) {   /* in CharacterType_HandlePlayerInput: only the record, the character and the fixed step length are used */
    if ((u32)pl < 0x10000) return; u32 n = *(u32 *)(pl + 0x18); if (n < 1 || n > 8) return; NetP *p = &g_np[n];
    for (int k = 1; k < 9; k++) if (g_np[k].c == c) g_np[k].c = 0; p->c = c; g_nb_at[n] = g_step();
    if (p->step != g_step() || !(p->flags & 1)) return;
    float dt = *(float *)0x469B4C; if (!(dt > 0.001f)) return;
    {   /* the lock target (+0x638) and the walk to a target (+0x604: 1 going, 2 and 3 there, 4 acting; gives up after 5 s) ignore all turning. A character the AI had can still be
           in them when the player takes it over. A mouse turn ends them, the way the game does when the 5 s are over (0x12096E); not while X is held */
        u32 st = *(u32 *)(c + 0x604), tg = *(u32 *)(c + 0x638); if ((tg || (st >= 1 && st <= 3)) && st != 4 && !(p->flags & 0x10) && (p->flags & 8 ? net_turning(p) : p->yaw != 0)) {
            if (st) { *(u32 *)(c + 0x604) = 0; *(u32 *)(c + 0x620) = 0; *(u32 *)(c + 0x7E0) = 0; } u32 a = (u32)c; __asm__ volatile("movl $0xC4F10, %%ecx\n\t call *%%ecx" : "+a"(a) : : "ecx", "edx", "memory", "cc");
            static u32 nl; if (nl++ < 60) { out("  [sync] step "); dec(p->step); out(": player "); dec(n); out(" turned, target let go (walk state "); dec(st); out(p->flags & 8 ? ", special)" : ")"); out(g_crlf); } } }
    if (p->yaw && !*(u32 *)(c + 0x604) && !*(u32 *)(c + 0x638)) { float st = (float)p->yaw / 20000.0f, ts = *(float *)(c + 0x7EC); if (ts < 0.001f) ts = 1.0f; *(float *)(c + 0x5F8) = st / (ts * dt);
        u8 *ty = *(u8 **)(c + 0xC); float tr = (u32)ty > 0x10000 ? *(float *)(ty + 0x2D0) : 1.57f; if (tr < 0.01f) tr = 1.57f; *(float *)(c + 0x600) = st / (tr * dt); }
    float a = (float)p->pitch / 20000.0f; if (p->flags & 8) { if (!p->pitch || *(u32 *)(c + 0x638)) return; a += *(float *)(c + 0x5F4); if (a > 1.047f) a = 1.047f; if (a < -1.047f) a = -1.047f; }
    if (a != *(float *)(c + 0x5F4)) { ((float (__stdcall *)(void *, float))0x11E7C0)(c, a); __asm__ volatile("fstp %%st(0)" ::: "memory"); } }

static int hook_call(u32 at, u32 to, void *fn) { u8 *p = (u8 *)at; if (p[0] != 0xE8 || (u32)(p + 5) + *(s32 *)(p + 1) != to) return 0; *(s32 *)(p + 1) = (s32)((u32)fn - (at + 5)); return 1; }

/* ---- random numbers (Dec 3, after the fourth match) ----
   The game has one sequence of random numbers for everything, effects included, and the host compares its position. In the fourth match both PCs agreed
   on every character for all 35 s, but the host's PC drew two numbers more when its own player was hit (an effect only that PC shows): "out of sync".
   While a match runs, each function now has its own sequence, started again at every step from the match's seed, the step and the function (for functions
   that several places call: also from the place and how often it has called in this step). An extra draw on one PC then changes nothing else.
   The game's own seed stays the same on every PC too. Single player: as it was. Log: "[sync] draws" = numbers drawn since the last check, by function. */
#include "rngtab.h"
#define RN_F (sizeof g_rn_f / sizeof g_rn_f[0])
#define RN_C (sizeof g_rn_call / sizeof g_rn_call[0])
static volatile u32 g_rn_s[RN_F]; static u32 g_rn_s0[RN_F], g_rn_on, g_rn_base, g_rn_cur, g_rn_tot[RN_F], g_rn_bad; static u16 g_rn_cnt[RN_C], g_rn_st[RN_F];
static u32 rn_mix(u32 a, u32 b) { u32 h = a ^ (b * 0x9E3779B9u); h ^= h >> 16; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; return h ^ h >> 16; }
static void rn_point(int own) { for (u32 i = 0; i < sizeof g_rn_ref / sizeof g_rn_ref[0]; i++) { u32 f = g_rn_ref[i].f, *p = (u32 *)g_rn_ref[i].a, v = (u32)&g_rn_s[f];
        if (*p == (own ? 0x46CFD8u : v)) *p = own ? v : 0x46CFD8u; else if (own) g_rn_bad++; } }
static u32 rn_drawn(u32 f) { u32 s = g_rn_s0[f], e = g_rn_s[f], n = 0; while (s != e && n < 5000) { s = s * 0x19660Du + 0x3C6EF35Fu; n++; } return n; }
static void rn_count(void) { for (u32 f = 0; f < RN_F; f++) { u32 d = rn_drawn(f); g_rn_tot[f] += d; g_rn_st[f] += (u16)d; g_rn_s0[f] = g_rn_s[f]; } }
static void replay_step(u32 step); static void tr_step(u32 step);
static void rn_step(u32 step) { if (!g_rn_on) { g_rn_base = g_replay ? 0x1234567u : *(u32 *)0x46CFD8; g_rn_bad = 0; rn_point(1); g_rn_on = 1; out("  [sync] random numbers: own sequence per function, match seed "); hex(g_rn_base); out(" from step "); dec(step); if (g_rn_bad) { out(", NOT PATCHED: "); dec(g_rn_bad); } out("\r\n");
        for (u32 f = 0; f < RN_F; f++) { g_rn_tot[f] = 0; g_rn_s0[f] = g_rn_s[f] = 0; } } else rn_count();
    tr_step(step); if (g_replay) replay_step(step); for (u32 f = 0; f < RN_F; f++) g_rn_st[f] = 0;
    g_rn_cur = rn_mix(g_rn_base, step); for (u32 f = 0; f < RN_F; f++) g_rn_s0[f] = g_rn_s[f] = rn_mix(g_rn_cur, f + 1); for (u32 k = 0; k < RN_C; k++) g_rn_cnt[k] = 0;
    *(u32 *)0x46CFD8 = g_rn_cur; }
static void rn_stop(void) { if (!g_rn_on) return; rn_point(0); g_rn_on = 0; }
static void rn_log(void) { out("  [sync] draws"); for (u32 f = 0; f < RN_F; f++) if (g_rn_tot[f]) { out(" "); hex(g_rn_f[f]); out(":"); dec(g_rn_tot[f]); g_rn_tot[f] = 0; } out("\r\n"); }
void rn_call(u32 k) { if (!g_rn_on) return; u32 f = g_rn_call[k].f, d = rn_drawn(f); g_rn_tot[f] += d; g_rn_st[f] += (u16)d; g_rn_s0[f] = g_rn_s[f] = rn_mix(g_rn_cur, 0x1000u * (k + 1) + ++g_rn_cnt[k]); }
static u32 rn_patch(void) {   /* the calls of shared functions go through: pushal; push k; call rn_call; add esp, 4; popal; jmp function */
    IMP void *WINAPI VirtualAlloc(void *, u32, DWORD, DWORD); u8 *t = VirtualAlloc(0, RN_C * 32, 0x3000, 0x40); u32 ok = 0; if (!t) return 0;
    for (u32 k = 0; k < RN_C; k++, t += 32) { u32 to = g_rn_f[g_rn_call[k].f]; u8 *q = t;
        *q++ = 0x60; *q++ = 0x68; *(u32 *)q = k; q += 4; *q++ = 0xE8; *(s32 *)q = (s32)((u32)rn_call - (u32)(q + 4)); q += 4;
        *q++ = 0x83; *q++ = 0xC4; *q++ = 4; *q++ = 0x61; *q++ = 0xE9; *(s32 *)q = (s32)(to - (u32)(q + 4));
        ok += (u32)hook_call(g_rn_call[k].a, to, t); }
    return ok; }

/* ---- the delay of the inputs, and waiting for the other players ----
   Online the game makes 60 steps a second (the Xbox: 30, one picture per step, so never more than 30 pictures a second; Dec 3). All numbers here are in
   steps of 1/60 s. A step runs when every player's input for it is there; the Xbox game sends its input 3 steps of 1/30 s (100 ms) ahead. Through the relay an input is on its way to the
   host and back for about as long, so the slightest delay made both games wait (pictures of 50-120 ms). Now the host sends 8 steps ahead, the others 10,
   and a PC that still has to wait twice in 10 s goes up, two steps at a time, to 16 (the steps in between get an input of their own), and down again after
   a minute without a wait. The first steps (0 to NET_PRE) have no input on any PC: this number must be the same on all PCs. */
#define NET_PRE 10
static u32 g_nd, g_nd_last, g_nd_low = 10, g_nw_n, g_nw_ms, g_nw_max, g_nw_t, g_nw_start, g_nw_prev, g_nd_t, g_nav_min = 99;
static int net_host(u8 *net) { void *s = *(void **)(net + 0x18); return s ? (((u32 (__thiscall *)(void *))0x2E5880)(s) & 0xFF) != 0 : 1; }
static void send_rec(u32 net, u32 pad, u8 *rec, u32 ahead) { g_fill_st = *(u32 *)(net + 0x1C) == 5 ? g_step() + ahead : 0; *(volatile u8 *)0x1EDD15 = (u8)ahead; u32 a = net, c = pad; __asm__ volatile("pushl %2\n\t movl $0x1EDD00, %%edx\n\t call *%%edx" : "+a"(a), "+c"(c) : "r"(rec) : "edx", "memory", "cc"); }
void net_send(u32 net, u32 pad, u8 *rec) {
    u32 st = g_step(); if (*(u32 *)(net + 0x1C) != 5) { send_rec(net, pad, rec, 3); return; }
    if (*(u32 *)(net + 0xA8) != 1) { send_rec(net, pad, rec, NET_PRE); return; }   /* two players on this PC: their inputs must be for the same step */
    if (g_nd_last < st) g_nd_last = st; if (g_nd_last < NET_PRE) g_nd_last = NET_PRE;
    while (g_nd_last < st + g_nd) { g_nd_last++; send_rec(net, pad, rec, g_nd_last - st); } }
__attribute__((naked)) static void send_stub(void) { __asm__ volatile("pushal\n\t pushl 36(%esp)\n\t pushl %ecx\n\t pushl %eax\n\t call _net_send\n\t addl $12, %esp\n\t popal\n\t ret $4"); }
/* Dec 6 ("big fps drops" with a friend): a PC waits for the OTHERS' inputs, and only their delay helps it. Until v0.121 only a joined PC raised its own delay, when it waited
   itself; the host waited up to ~200 ms at a time (its picture stood still) and nothing changed. Now a PC that waited (32 ms or more) says so in its records (flag 0x80),
   and the others each raise their own delay by 2 steps, at most every 2 s, up to 20 (333 ms; the turn of the view and the body is not delayed, the picture leads it).
   Back down by 2 after a minute in which nobody waited for this PC. */
static u32 g_nw_big, g_pw_t;
static u32 net_waiting(void) { u32 now = GetTickCount(); return (g_nw_big && now - g_nw_big < 1500) || (g_nw_start && now - g_nw_start >= 32) ? 0x80 : 0; }
/* Dec 13 (user, after the first match over a direct connection: guns, bullets and walking lag behind the aim): the delay was 8-20 steps, 11 on average (190 ms), at 23 ms
   round trip; every short wait took it up 2 and it came down 2 a minute. Over a direct connection (net_direct_rtt, under 60 ms) it now goes down a step every 3 s, to 5 (host) or
   8 (joined: its inputs go to the host and back), while nobody waited for 6 s and, on the host, 4 or more steps always lay ready; it goes up only for the second wait in 10 s
   and does not go below that again for a minute. Chosen with a simulation of two PCs (lower for the joined PC made the host wait). Relay: as before. Each PC decides for itself
   (the steps do not change), so it works with a v0.129 partner. olddelay.txt = the old way. */
u32 net_direct_rtt(void); static u32 g_dl_ep, g_dl_hold, g_dl_hold_t, g_dl_t, g_dl_min = 99, g_dl_seen; static int g_dl_host;
static int delay_direct(void) { u32 r = net_direct_rtt(); return r && r < 60 && fattr_cached("olddelay.txt") == 0xFFFFFFFF; }
static void delay_up(u32 now, u32 by, const char *why) {   /* someone waited: up for the second separate wait within 10 s */
    static u32 seen; if (g_dl_seen) { u32 q = now - seen; seen = now; if (q < 2000) return; } seen = now; g_dl_seen = 1;   /* (a wait is told for 1.5 s: one wait) */
    u32 last = g_dl_ep; g_dl_ep = now | 1; if (!last || (s32)(now - last) > 10000 || g_nd >= 20) return;
    g_nd += by; if (g_nd > 20) g_nd = 20; g_dl_hold = g_nd; g_dl_hold_t = now; g_nd_t = now; out("  [sync] "); out(why); out(": inputs now go "); dec(g_nd); out(" steps ahead (direct)\r\n"); }
static void delay_down(u32 now, u32 av) {
    if (g_step() > 60 && av < g_dl_min) g_dl_min = av; if ((s32)(now - g_dl_t) < 3000) return;
    u32 m = g_dl_min, fl = g_dl_host ? 5 : 8; g_dl_min = 99; g_dl_t = now; if (g_dl_hold && (s32)(now - g_dl_hold_t) < 60000 && g_dl_hold > fl) fl = g_dl_hold;
    if (g_nd <= fl || g_step() < 120 || (g_dl_ep && (s32)(now - g_dl_ep) < 6000) || (g_pw_t && (s32)(now - g_pw_t) < 6000) || (g_dl_host && m < 4)) return;
    g_nd--; g_nd_t = now; static u32 nl; if (nl++ < 60) { out("  [sync] direct connection: inputs now go "); dec(g_nd); out(" steps ahead\r\n"); } }
void net_peer_wait(void) { u32 now = GetTickCount(); g_pw_t = now; if (delay_direct()) { delay_up(now, g_dl_host ? 1 : 2, "another PC waited"); return; } if (g_nd < 20 && now - g_nd_t > 2000) { g_nd += 2; g_nd_t = now; out("  [sync] another PC waited for this one's inputs: they now go "); dec(g_nd); out(" steps ahead\r\n"); } }
static void delay_start(u8 *net) { g_nd = net_host(net) ? 8 : 10; g_nd_low = 10; g_nd_last = 0; g_nw_n = g_nw_ms = g_nw_max = g_nw_t = g_nw_start = g_nw_prev = 0; g_nw_big = g_pw_t = 0; g_nd_t = GetTickCount(); g_nav_min = 99; g_dl_host = net_host(net); g_dl_ep = g_dl_hold = g_dl_hold_t = g_dl_seen = 0; g_dl_min = 99; g_dl_t = g_nd_t; }
u32 steps_to_run(u8 *net, u32 want, u32 n) {   /* after the game's own choice (0x1EC680): n of the `want` steps that are due */
    if (*(u32 *)(net + 0x1C) != 5 || (s32)want <= 0) return n;
    u32 av; { u32 b = (u32)net; __asm__ volatile("movl $0x1EC790, %%eax\n\t call *%%eax" : "=a"(av), "+b"(b) : : "ecx", "edx", "memory", "cc"); }
    u32 now = GetTickCount() | 1; int host = net_host(net); if (g_step() > 60 && av < g_nav_min) g_nav_min = av;
    if (!host && n == want + 1 && av <= want + 4) n = want;   /* the game ran faster as soon as two inputs were waiting: keep them, they cover the next delay */
    if (!n) { if (!g_nw_start) g_nw_start = now; return n; }
    if (g_nw_start) { u32 w = now - g_nw_start; g_nw_start = 0; if (w >= 16 && g_step() > 60) { g_nw_n++; g_nw_ms += w; if (w > g_nw_max) g_nw_max = w;
            if (w >= 32) { g_nw_big = now; if (host && delay_direct()) delay_up(now, 1, "this PC waited"); }   /* (GetTickCount counts in 16 ms: a shorter one may be under a millisecond) */
            g_nw_t = now; } }
    if (delay_direct()) delay_down(now, av);
    else { u32 base = host ? 8 : 10; if (g_nd < base) g_nd = base; if (g_nd > base && now - g_nd_t > 60000 && now - g_pw_t > 60000) { g_nd -= 2; g_nd_t = now; out("  [sync] a minute without the others waiting: inputs now go "); dec(g_nd); out(" steps ahead\r\n"); } }
    return n; }
__attribute__((naked)) static void steps_stub(void) { __asm__ volatile(   /* in: eax = net, [esp+4] = steps due (removed by the callee); out: eax */
    "pushl %ebx\n\t pushl %eax\n\t movl 12(%esp), %ebx\n\t pushl %ebx\n\t movl $0x1EC680, %ecx\n\t call *%ecx\n\t"
    "popl %ecx\n\t pushl %eax\n\t pushl %ebx\n\t pushl %ecx\n\t call _steps_to_run\n\t addl $12, %esp\n\t popl %ebx\n\t ret $4"); }

/* ---- what each step looked like, for comparing two PCs' logs ---- */
#define SYNC_N 900
typedef struct { u32 n, hash, ck, x[3], yaw, hp; } SyncC; typedef struct { u32 step, seed; SyncC c[4]; } SyncS;
static SyncS g_sy[SYNC_N]; static u32 g_sy_i, g_sync_state, g_sync_checks;
static void hx(u32 v) { hex(v); out(" "); }
static void sync_dump(void) { out("  [sync] the last steps: step seed | player input checksum x y z facing health (raw bits)\r\n");
    for (u32 k = SYNC_N - 300; k < SYNC_N; k++) { SyncS *s = &g_sy[(g_sy_i + k) % SYNC_N]; if (!s->step) continue; out("  [step] "); dec(s->step); out(" "); hx(s->seed);
        for (int j = 0; j < 4; j++) if (s->c[j].n) { SyncC *q = &s->c[j]; out("| "); dec(q->n); out(" "); hx(q->hash); hx(q->ck); hx(q->x[0]); hx(q->x[1]); hx(q->x[2]); hx(q->yaw); hx(q->hp); }
        out("\r\n"); s->step = 0; } }
static u8 *sync_char(u32 n) { u8 *w = *(u8 **)0x469AB4; if (!*(u32 *)0x469AAC || (u32)w < 0x10000) return 0; u8 *o = ((u8 *(__thiscall *)(void *, u32))(*(u32 **)w)[8 / 4])(w, n); return o ? *(u8 **)(o + 0x10) : 0; }
static void tr_start(void);
static void sync_state(u8 *net, u32 st) {
    if (st != g_sync_state) { out("  [sync] network state "); dec(g_sync_state); out(" -> "); dec(st); out(" at step "); dec(g_step()); out("\r\n");
        if (g_sync_state == 5) sync_dump(); g_sync_state = st; if (st != 5) { for (int n = 0; n < 9; n++) { g_np[n].c = 0; g_np[n].flags = 0; g_np[n].step = 0; } g_net_init = 0; g_net_pc = 0; if (st < 3) g_diff_set = g_diff_host = 0; /* 3: the next chapter of the same session */ rn_stop(); } else { if (!g_diff_set) { g_diff = 0; g_diff_set = 1; } delay_start(net); tr_start(); } } }
/* ---- the whole world, compared at every step (after the fifth match) ----
   The game's own check looks at the players only, every 2 s: the enemies can do something else for a long time before a player is hurt by it. Now every
   input record also carries 16 bits about the world 16 steps before it: 4 from the random numbers the AI drew in the step before, 6 from the position, facing
   and health of every character, 6 from the characters' cameras (the game aims the shots with them). The first difference of each kind is logged on both
   PCs, with every character of the steps around it, and netdiff1 / 2 / 4.bin gets their memory. */
#define TR_N 64
#define TR_C 24
#define TR_A 0x900
#define TR_B 0x9C0
#define TR_V 0x270
#define TR_AI 20   /* g_rn_f[0..19]: AI and target search */
typedef struct { u32 ptr, type, list; u32 x[12]; u32 hp, yaw, dead, cam[12]; u8 a[TR_A], b[TR_B], v[TR_V]; } TrC;
typedef struct { u32 step, n, seed, h; u16 f[RN_F + 1], c[RN_C]; u32 cw, mxcsr, w[6]; TrC ch[TR_C]; } TrS;
static TrS *g_tr; static u32 g_tr_bad, g_tr_at, g_tr_who, g_tr_last;
static void tr_start(void) { g_tr_bad = 0; g_tr_last = 0; if (g_tr) for (u32 i = 0; i < TR_N; i++) g_tr[i].step = 0; }
static u32 tr_fnv(u32 h, u32 v) { h = (h ^ (v & 0xFFFF)) * 16777619u; return (h ^ (v >> 16)) * 16777619u; }
static u32 tr_fold(u32 h, u32 bits) { h ^= h >> 16; h ^= h >> 8; return (h ^ h >> bits) & ((1u << bits) - 1); }
static TrS *tr_of(u32 step) { TrS *t = g_tr ? &g_tr[step % TR_N] : 0; return t && t->step == step ? t : 0; }
static u16 tr_hash(u32 step) { TrS *t = tr_of(step); return t ? (u16)t->h : 0; }
static void tr_text(TrS *t) { out("  [world] step "); dec(t->step); out(" hash "); hx(t->h); out("fpu "); hx(t->cw); hx(t->mxcsr); out("load "); for (int k = 0; k < 6; k++) hx(t->w[k]); out("draws before it:");
    for (u32 f = 0; f < RN_F; f++) if (t->f[f]) { out(" "); hex(g_rn_f[f]); out(":"); dec(t->f[f]); } out(" calls:"); for (u32 k = 0; k < RN_C; k++) if (t->c[k]) { out(" "); hex(g_rn_call[k].a); out(":"); dec(t->c[k]); } out(g_crlf);
    for (u32 i = 0; i < t->n; i++) { TrC *q = &t->ch[i]; u32 a = 2166136261u, b = a; for (u32 k = 0; k < TR_A / 4; k++) { u32 v = ((u32 *)q->a)[k]; if (v <= 0x80000000u || v >= 0x90000000u) a = tr_fnv(a, v); }
        for (u32 k = 0; k < TR_B / 4; k++) { u32 v = ((u32 *)q->b)[k]; if (v <= 0x80000000u || v >= 0x90000000u) b = tr_fnv(b, v); }
        out("  [world]   "); dec(i); out(" type "); dec(q->type); out(q->dead ? " dead " : " "); hx(q->x[9]); hx(q->x[10]); hx(q->x[11]); hx(q->yaw); hx(q->hp); out("memory "); hx(a); hx(b); if (q->cam[0] | q->cam[2]) { out("camera "); for (int k = 0; k < 12; k++) hx(q->cam[k]); } out(g_crlf); } }
static void tr_dump(u32 at, u32 kind) { char nm[16] = "netdiff0.bin"; nm[7] = (char)('0' + kind);
    for (u32 s = at > 2 ? at - 2 : 1; s < at + 3; s++) { TrS *t = tr_of(s); if (t) tr_text(t); }
    HANDLE h = CreateFileA(nm, 0x40000000, 0, 0, 2, 0x80, 0); if (h == (HANDLE)-1) return; DWORD w; u32 hd[6] = {0x3144464E, RN_F, RN_C, TR_C, sizeof(TrS), at}; WriteFile(h, hd, sizeof hd, &w, 0);
    for (u32 s = at > 4 ? at - 4 : 1; s < at + 4; s++) { TrS *t = tr_of(s); if (t) WriteFile(h, t, sizeof(TrS), &w, 0); } CloseHandle(h); out("  [world] "); out(nm); out(" written"); out(g_crlf); }
static void tr_peer(u32 n, u32 step, u16 theirs) {   /* player n's PC had this hash at `step` */
    u16 mine = tr_hash(step); if (!theirs || !mine) return; g_tr_last = step; if (theirs == mine) return;
    u32 d = theirs ^ mine, k = (d & 0xF ? 1u : 0u) | (d & 0x3F0 ? 2u : 0u) | (d & 0xFC00 ? 4u : 0u); k &= ~g_tr_bad; if (!k) return;
    if (!g_tr_bad) g_tr_at = step; out(g_tr_bad ? "  [world] now also different:" : "  [world] FIRST DIFFERENCE:"); g_tr_bad |= k; if (k & 1) out(" AI's random numbers"); if (k & 2) out(" characters"); if (k & 4) out(" cameras");
    out(" at step "); dec(step); out(", player "); dec(n); out("'s PC "); hx(theirs); out("this PC "); hx(mine); out(g_crlf); tr_dump(step, k & 1 ? 1 : k & 2 ? 2 : 4); }
static void tr_step(u32 step) {   /* the start of a step: what the world looks like, and what the step before drew */
    IMP void *WINAPI VirtualAlloc(void *, u32, DWORD, DWORD); if (!g_tr) { g_tr = VirtualAlloc(0, TR_N * sizeof(TrS), 0x3000, 4); if (!g_tr) return; }
    TrS *t = &g_tr[step % TR_N]; t->step = step; t->n = 0; t->seed = *(u32 *)0x46CFD8; u32 a = 2166136261u, b = a, v = a;
    for (u32 f = 0; f < RN_F; f++) { t->f[f] = g_rn_st[f]; if (f < TR_AI) a = tr_fnv(a, g_rn_st[f]); } for (u32 k = 0; k < RN_C; k++) t->c[k] = g_rn_cnt[k];
    { u16 cw; u32 mx; __asm__ volatile("fnstcw %0" : "=m"(cw)); __asm__ volatile("stmxcsr %0" : "=m"(mx)); t->cw = cw; t->mxcsr = mx & ~0x3Fu; }
    u8 *w = *(u8 **)0x46999C; for (int k = 0; k < 6; k++) t->w[k] = 0; if ((u32)w > 0x10000 && readable(w + 0xC58, 0x20) && readable(w + 0x68, 0x10)) { for (int k = 0; k < 6; k++) t->w[k] = *(u32 *)(w + 0xC58 + 4 * k + (k == 5 ? 4 : 0));
        for (int l = 0; l < 2; l++) { u8 *hd = *(u8 **)(w + (l ? 0x74 : 0x68)); if ((u32)hd < 0x10000 || !readable(hd, 0x10)) continue; u8 *nd = *(u8 **)hd;
            for (int g = 0; g < 256 && nd != hd && (u32)nd > 0x10000 && readable(nd, 0x10) && t->n < TR_C; g++, nd = *(u8 **)nd) { u8 *c = *(u8 **)(nd + 0xC); if ((u32)c < 0x80000000u || ((u32)c & 3) || !readable(c, TR_A) || *(u32 *)c < 0x386340 || *(u32 *)c > 0x3B5B00) continue;
                TrC *q = &t->ch[t->n++]; float *x = char_xf(c); q->ptr = (u32)c; q->list = (u32)l; { u8 *ty = *(u8 **)(c + 0xC); q->type = (u32)ty > 0x10000 && readable(ty, 8) ? *(u32 *)(ty + 4) : 99; }
                for (int k = 0; k < 12; k++) { q->x[k] = *(u32 *)&x[k]; b = tr_fnv(b, q->x[k]); } q->hp = *(u32 *)(c + 0x54); q->yaw = *(u32 *)(c + 0x5BC); q->dead = c[0x70] & 1; b = tr_fnv(b, q->hp); b = tr_fnv(b, q->dead);
                memcpy_(q->a, c, TR_A); u8 *ai = *(u8 **)(c + 0x830); if ((u32)ai > 0x10000 && readable(ai, TR_B)) memcpy_(q->b, ai, TR_B); else for (u32 k = 0; k < TR_B; k++) q->b[k] = 0;
                u8 *cm = *(u8 **)(c + 0x5E4); for (int k = 0; k < 12; k++) q->cam[k] = 0; if ((u32)cm >= 0x80000000u && !((u32)cm & 3) && readable(cm, TR_V) && *(u32 *)cm == 0x3A2640) { memcpy_(q->v, cm, TR_V);
                    float *nd2 = ((float *(__thiscall *)(void *))(*(u32 **)(cm + 0x48))[0x14 / 4])(cm + 0x48); if ((u32)nd2 > 0x10000 && readable(nd2, 48)) for (int k = 0; k < 12; k++) { q->cam[k] = *(u32 *)&nd2[k]; v = tr_fnv(v, q->cam[k]); } } else for (u32 k = 0; k < TR_V; k++) q->v[k] = 0; } } }
    t->h = tr_fold(a, 4) | tr_fold(tr_fnv(b, t->n), 6) << 4 | tr_fold(v, 6) << 10; if (!t->h) t->h = 1;
    if (g_replay && step == 1800) { tr_dump(1800, 0); } }
/* The scene's load (world +0xC58, from the shots, the characters and the pictures of the last second) changes how often the enemies look for targets, and
   "is this seen by a player's camera" (0x126C60) depends on the window's shape. The game leaves both out (load 0, always seen) in one of its own modes
   (0xD90B4, 0x126DA4); online we do the same. netload.txt = the old way. */
static u32 g_noload; u32 g_seen = 1;   /* g_seen: 0 the game's own test, 1 always seen, 2 never seen (netload.txt: its first character) */
static void load_fix(void) { if (!g_online || g_noload) return; u8 *w = *(u8 **)0x46999C; if ((u32)w < 0x10000 || !readable(w + 0xC58, 0x14)) return;
    *(u32 *)(w + 0xC58) = 0; *(u32 *)(w + 0xC5C) = *(u32 *)(w + 0xC60) = 0x3F800000; *(u32 *)(w + 0xC64) = *(u32 *)(w + 0xC68) = 0; }
__attribute__((naked)) static void seen_stub(void) { __asm__ volatile("cmpl $0, _g_online\n\t je 1f\n\t cmpl $0, _g_seen\n\t je 1f\n\t cmpl $1, _g_seen\n\t sete %al\n\t ret $8\n\t 1: subl $0x18, %esp\n\t pushl %ebx\n\t pushl %esi\n\t pushl $0x126C65\n\t ret"); }
/* ---- the same game files on both PCs? ---- one number per folder of the game (names, sizes, and 3 x 4 KB of each file), written by a thread of its own */
typedef struct { u32 attr, t[6], sz_hi, sz_lo, r0, r1; char name[260]; char alt[14]; } NFind;
static void nf_dir(char *p, u32 n, u32 *h, u32 *cnt, u32 depth) {
    IMP HANDLE WINAPI FindFirstFileA(const char *, void *); IMP BOOL WINAPI FindNextFileA(HANDLE, void *); IMP BOOL WINAPI FindClose(HANDLE); static u8 buf[4096]; NFind fd;
    p[n] = '*'; p[n + 1] = 0; HANDLE f = FindFirstFileA(p, &fd); if (f == (HANDLE)-1) return;
    do { u32 l = 0; while (fd.name[l]) l++; if (fd.name[0] == '.' || n + l > 900) continue; for (u32 i = 0; i <= l; i++) p[n + i] = fd.name[i];
        if (fd.attr & 0x10) { if (depth < 5) { p[n + l] = '\\'; nf_dir(p, n + l + 1, h, cnt, depth + 1); } continue; }
        u32 e = 2166136261u; for (u32 i = 0; i < l; i++) { char c = fd.name[i]; if (c >= 'A' && c <= 'Z') c += 32; e = tr_fnv(e, (u8)c); } e = tr_fnv(e, fd.sz_lo);
        HANDLE q = CreateFileA(p, 0x80000000, 1, 0, 3, 0x80, 0); if (q != (HANDLE)-1) { for (u32 k = 0; k < 3; k++) { DWORD r = 0; IMP BOOL WINAPI SetFilePointerEx(HANDLE, s64, s64 *, DWORD);
                SetFilePointerEx(q, (s64)(k == 0 ? 0 : k == 1 ? (fd.sz_lo / 2 & ~4095u) : fd.sz_lo > 4096 ? fd.sz_lo - 4096 : 0), 0, 0); ReadFile(q, buf, 4096, &r, 0); for (u32 i = 0; i + 4 <= r; i += 4) e = tr_fnv(e, *(u32 *)(buf + i)); } CloseHandle(q); }
        *h += e; (*cnt)++; } while (FindNextFileA(f, &fd)); FindClose(f); }
static DWORD WINAPI nf_thread(void *a) { (void)a; extern char g_gamedir[600]; static char p[1024], line[600]; static const char *const D[] = {"data\\sounds\\", "data\\ml-sounds\\", "Mech\\", "fx\\", "media\\", "Images\\", "cdxmedia\\", "music\\", "data\\"};
    u32 n = 0; while (g_gamedir[n]) n++; Sleep(3000); u32 hs[9], cs[9];
    for (u32 k = 0; k < 9; k++) { hs[k] = cs[k] = 0; for (u32 i = 0; i < n; i++) p[i] = g_gamedir[i]; u32 l = 0; while (D[k][l]) { p[n + l] = D[k][l]; l++; } nf_dir(p, n + l, &hs[k], &cs[k], 0); }
    n = 0; for (const char *q = "Game files (number, fingerprint; must be the same on both PCs): "; *q; ) line[n++] = *q++;
    for (u32 k = 0; k < 9; k++) { for (u32 i = 0; D[k][i]; i++) line[n++] = D[k][i]; line[n++] = ' '; u32 c = cs[k]; if (c > 999) c = 999; line[n++] = (char)('0' + c / 100); line[n++] = (char)('0' + c / 10 % 10); line[n++] = (char)('0' + c % 10); line[n++] = ' ';
        for (int b = 28; b >= 0; b -= 4) line[n++] = "0123456789ABCDEF"[hs[k] >> b & 15]; line[n++] = ' '; line[n++] = ' '; }
    line[n++] = 13; line[n++] = 10; line[n] = 0; out(line); return 0; }

/* one record per step: step, draws per function (bytes), calls per place (bytes), players (position, health, facing) */
typedef struct { u32 step; u8 f[RN_F + 1], c[RN_C + 2]; u32 p[7][6]; } RepS;
#define REP_N 5400
static RepS *g_rep; static u32 g_rep_n;
static u32 g_rep_var;   /* netreplay.txt's first character, '0'-'7': +1 uneven speed (real time against steps), +2 the camera looks backwards, +4 no local player in our hooks (g_player_char = 0), as on another PC */
static void replay_step(u32 step) {
    if (g_rep_var & 1) Sleep((step * 7919u >> 3) % 5 * 12); 
    IMP void *WINAPI VirtualAlloc(void *, u32, DWORD, DWORD); if (!g_rep) { g_rep = VirtualAlloc(0, REP_N * sizeof(RepS), 0x3000, 4); if (!g_rep) return; }
    if (step == 1) g_rep_n = 0; if (g_rep_n < REP_N) { RepS *r = &g_rep[g_rep_n++]; r->step = step;
        for (u32 f = 0; f < RN_F; f++) r->f[f] = (u8)g_rn_st[f]; for (u32 k = 0; k < RN_C; k++) r->c[k] = (u8)g_rn_cnt[k];
        for (u32 n = 1; n < 8; n++) { u32 *q = r->p[n - 1]; for (int i = 0; i < 6; i++) q[i] = 0; u8 *c = sync_char(n); if (!c) continue; float *x = char_xf(c);
            for (int k = 0; k < 3; k++) q[k] = *(u32 *)&x[9 + k]; q[3] = *(u32 *)(c + 0x5BC); q[4] = *(u32 *)(c + 0x54); q[5] = ((u32 (__thiscall *)(void *))(*(u32 **)c)[0x84 / 4])(c); }
        if (g_rep_n == REP_N || g_rep_n == 1800) { char nm[16] = "replay0.bin"; static u32 no; if (g_rep_n == 1800) { no = 1; nm[6] = '1'; while (no < 9 && GetFileAttributesA(nm) != 0xFFFFFFFF) nm[6] = (char)('0' + ++no); } nm[6] = (char)('0' + no);
            HANDLE h = CreateFileA(nm, 0x40000000, 0, 0, 2, 0x80, 0); if (h != (HANDLE)-1) { DWORD w; WriteFile(h, g_rep, g_rep_n * sizeof(RepS), &w, 0); CloseHandle(h); out("  [replay] "); out(nm); out(" written, steps "); dec(g_rep_n); out("\r\n"); } } }
    }
static void replay_rec(u8 *rec) {   /* the input of a step: walk, turn and shoot */
    u32 s = g_step(); for (int i = 0; i < 36; i++) rec[i] = 0; *(u16 *)(rec + 0x12) = NET_MARK; *(u16 *)(rec + 0xE) = 1;
    if (s < 60) return;
    /* the way to the first fight of M05_a (from the fifth online match), then turns and shoots */
    static const float W[7][2] = {{-124, -113}, {-113.9f, -92}, {-111.6f, -83.7f}, {-110.8f, -73.4f}, {-105, -64.7f}, {-103, -50}, {-103, -41}}; static u32 w, stuck; static float lx, lz;
    if (s == 60) { w = stuck = 0; lx = lz = 0; } u8 *c = sync_char(1); if (!c) return; float *x = char_xf(c), *A = (float *)(c + 0x5BC);
    if (w < 7) { float dx = W[w][0] - x[9], dz = W[w][1] - x[11]; if (dx * dx + dz * dz < 4.0f) { w++; return; }
        float fx = A[6], fz = -A[0], cr = fx * dz - fz * dx, dt = fx * dx + fz * dz, l = cr < 0 ? -cr : cr; if (dt < l) cr = cr < 0 ? -1.0f : 1.0f; else cr = cr / dt;
        *(s16 *)(rec + 0xA) = (s16)(s32)(-cr * 1500.0f); *(float *)(rec + 0x18) = -1.0f;
        if (s % 30 == 0) { float a = x[9] - lx, b = x[11] - lz; stuck = a * a + b * b < 0.5f ? stuck + 1 : 0; lx = x[9]; lz = x[11]; } if (stuck) { *(float *)(rec + 0x14) = stuck & 4 ? -1.0f : 1.0f; if (stuck > 1) *(float *)(rec + 0x18) = 0.2f; }
        if (w >= 4 && s % 60 < 40) rec[9] = 255; return; }
    /* at the fight: turn to the nearest living enemy, aim at its body (the level shots went over the enemies on lower ground) and shoot */
    { u8 *wd = *(u8 **)(c + 8), *hd = (u32)wd > 0x10000 && readable(wd + 0x74, 4) ? *(u8 **)(wd + 0x74) : 0, *best = 0; float bd = 45.0f * 45.0f; if (hd && readable(hd, 0x10)) { u8 *nd = *(u8 **)hd;
        for (int g = 0; g < 256 && nd != hd && (u32)nd > 0x10000 && readable(nd, 0x10); g++, nd = *(u8 **)nd) { u8 *q = *(u8 **)(nd + 0xC); if ((u32)q < 0x80000000u || !readable(q, 0x100) || (q[0x70] & 1) || !(*(float *)(q + 0x54) > 0.0f)) continue;
            float *e = char_xf(q), a = e[9] - x[9], b = e[11] - x[11], d = a * a + b * b; if (d > 1.0f && d < bd) { bd = d; best = q; } } }
      if (best) { float *e = char_xf(best), a = e[9] - x[9], b = e[11] - x[11], l = sqrt_(a * a + b * b), fx = A[6], fz = -A[0], cr = (fx * b - fz * a) / l, dt = (fx * a + fz * b) / l; if (dt < 0.7f) cr = cr < 0 ? -0.7f : 0.7f;
        float up = (e[10] - x[10] - 1.85f) / l; if (up > 0.8f) up = 0.8f; if (up < -0.8f) up = -0.8f; *(s16 *)(rec + 0xA) = (s16)(s32)(-cr * 2500.0f); *(s16 *)(rec + 0xC) = (s16)(s32)(up * 20000.0f);
        if (dt > 0.97f && s % 60 < 45) rec[9] = 255; u32 m = s % 360; *(float *)(rec + 0x14) = m < 90 ? -0.6f : m < 180 ? 0.6f : 0.0f; if (l > 18.0f) *(float *)(rec + 0x18) = -0.7f; return; } }
    u32 t = s % 600; if (t < 120) *(float *)(rec + 0x18) = -1.0f; else if (t > 300 && t < 420) *(float *)(rec + 0x18) = 1.0f; if (t % 100 < 50) *(s16 *)(rec + 0xA) = t < 300 ? 500 : -700; if (s % 60 < 45) rec[9] = 255; if (t == 300) rec[6] = 255; }
int rep_view(void) { return g_replay && (g_rep_var & 2); }
int rep_nolocal(void) { return g_replay && (g_rep_var & 4); }
void sync_poll(void) {   /* every frame: the end of a match is seen here (no more steps run then) */
    if (g_replay) { static u32 ls, same; same = g_step() == ls ? same + 1 : 0; ls = g_step(); if (same > 30) rn_stop();   /* paused: off before a restart loads the level again, as between two matches */
        *(u32 *)0x469914 = 0x55667788; *(u8 *)0x469918 = 1; *(u8 *)0x40DE58 = 0; }   /* the level's seed; fixed steps as online */
    u8 *net = *(u8 **)0x46995C; if (g_sync_state != 5 || (u32)net < 0x10000 || !readable(net, 0x20)) return; u32 st = *(u32 *)(net + 0x1C); if (st != 5) sync_state(net, st); }
static void stack_fill(void);
void step_begin(u8 *net) { stack_fill();   /* the start of every game step */
    u32 st = *(u32 *)(net + 0x1C); sync_state(net, st);
    g_online = st != 0 || g_nettest; if (g_online) { extern float g_pose_t; g_pose_t = 0; g_forced = 0; }
    if (st != 5 && !g_replay && !(g_nettest && g_player_char)) return;
    load_fix(); rn_step(g_step());
    SyncS *s = &g_sy[g_sy_i]; g_sy_i = (g_sy_i + 1) % SYNC_N; s->step = g_step(); s->seed = *(u32 *)0x46CFD8; int j = 0; for (int q = 0; q < 4; q++) s->c[q].n = 0;
    for (u32 n = 1; n < 8 && j < 4; n++) { u8 *c = sync_char(n); if (!c) continue; SyncC *q = &s->c[j++]; float *x = char_xf(c);
        q->n = n; q->hash = g_np[n].hash; q->ck = ((u32 (__thiscall *)(void *))(*(u32 **)c)[0x84 / 4])(c);
        for (int k = 0; k < 3; k++) q->x[k] = *(u32 *)&x[9 + k]; q->yaw = *(u32 *)(c + 0x5BC); q->hp = *(u32 *)(c + 0x54); }
    if (g_nettest && st != 5) { static u32 n; if (++n % 60 == 0) rn_log(); if (n == 600) sync_dump(); return; }
    if (*(u32 *)(net + 0x2E1C) == g_step()) { g_sync_checks++; out("  [sync] check "); dec(g_sync_checks); out(" at step "); dec(g_step()); out(": seed "); hx(s->seed); for (int q = 0; q < j; q++) { out("player "); dec(s->c[q].n); out(" "); hx(s->c[q].ck); }
        out("| inputs "); dec(g_nd); out(" ahead, waited "); dec(g_nw_n); out(" times, "); dec(g_nw_ms); out(" ms, longest "); dec(g_nw_max); out(", fewest ready "); dec(g_nav_min); out(g_tr_bad ? " | world DIFFERENT since step " : " | world the same up to step "); dec(g_tr_bad ? g_tr_at : g_tr_last); out("\r\n"); g_nw_n = g_nw_ms = g_nw_max = 0; g_nav_min = 99; rn_log(); } }
void sync_bad(u8 *net) { out("  [sync] OUT OF SYNC at step "); dec(*(u32 *)(net + 0x5738)); out(": the host ends the match. Reports (in use, seed, count, checksum):");
    for (int i = 0; i < 4; i++) { u32 *r = (u32 *)(net + 0x563C + 0x18 * i); out(" | "); hx(r[0]); hx(r[1]); hx(r[2]); } out("\r\n"); sync_dump(); }
__attribute__((naked)) static void step_stub(void) { __asm__ volatile("pushal\n\t pushl %esi\n\t call _step_begin\n\t addl $4, %esp\n\t popal\n\t pushl $0x1EE700\n\t ret"); }
__attribute__((naked)) static void bad_stub(void) { __asm__ volatile("pushal\n\t pushl %esi\n\t call _sync_bad\n\t addl $4, %esp\n\t popal\n\t pushl $0x2E8C40\n\t ret"); }
__attribute__((naked)) static void rec_stub(void) { __asm__ volatile("pushal\n\t pushl %edx\n\t pushl %ecx\n\t call _net_rec\n\t addl $8, %esp\n\t popal\n\t pushl $0x1F2CF0\n\t ret"); }
void off_rec(u8 *dev, u8 *rec) { if (!g_nettest) return; u8 *b = *(u8 **)(dev + 0xC4); if (g_replay && g_step() <= REP_N) replay_rec(rec); else net_fill(b ? *(u32 *)(b + 0xBC) : 4, rec); net_rec(dev, rec); }
__attribute__((naked)) static void off_stub(void) { __asm__ volatile("pushal\n\t pushl %edx\n\t pushl %ecx\n\t call _off_rec\n\t addl $8, %esp\n\t popal\n\t pushl $0x1F2CF0\n\t ret"); }
__attribute__((naked)) static void fill_stub(void) { __asm__ volatile(   /* 0x1EDD1A: mov esi, [esp+0xC]; imul ecx, ecx, 0x2C */
    "movl 0xc(%esp), %esi\n\t pushal\n\t pushl %esi\n\t pushl %ecx\n\t call _net_fill\n\t addl $8, %esp\n\t popal\n\t imull $0x2c, %ecx, %ecx\n\t pushl $0x1EDD21\n\t ret"); }

/* ---- the same square roots and reciprocals on every CPU ---- */
#include "rstab.h"
static u32 rs_patch(void) {   /* each instruction becomes a jump to: the exact operation, the next instruction if it was moved, a jump back */
    IMP void *WINAPI VirtualAlloc(void *, u32, DWORD, DWORD); static const u32 one[8] __attribute__((aligned(16))) = {0x3F800000, 0x3F800000, 0x3F800000, 0x3F800000};
    u32 cnt = sizeof g_rs / sizeof g_rs[0], ok = 0; u8 *t = VirtualAlloc(0, cnt * 64, 0x3000, 0x40); if (!t) return 0;
    for (u32 i = 0; i < cnt; i++) { u8 *p = (u8 *)g_rs[i].a; u32 n = g_rs[i].n, x = g_rs[i].x, ss = p[0] == 0xF3; u8 *o = p + ss;
        if (o[0] != 0x0F || (o[1] != 0x52 && o[1] != 0x53) || n + x < 5) continue;
        u8 *q = t, mr = o[2]; u32 d = (mr >> 3) & 7, src = mr >= 0xC0 ? mr & 7u : 8u, v = 0; while (v == d || v == src) v++;   /* v: a register to borrow */
        if (o[1] == 0x52) { for (u32 k = 0; k < n; k++) *q++ = p[k]; q[(s32)(ss + 1) - (s32)n] = 0x51; }   /* d = sqrt(source) */
        *q++ = 0x0F; *q++ = 0x11; *q++ = (u8)(0x44 | v << 3); *q++ = 0x24; *q++ = 0xC0;                     /* movups [esp-64], v */
        if (ss) *q++ = 0xF3; *q++ = 0x0F; *q++ = 0x10; *q++ = (u8)(5 | v << 3); *(u32 *)q = (u32)one; q += 4;   /* v = 1 */
        if (o[1] == 0x52) { if (ss) *q++ = 0xF3; *q++ = 0x0F; *q++ = 0x5E; *q++ = (u8)(0xC0 | v << 3 | d); }   /* v /= d */
        else { for (u32 k = 0; k < n; k++) *q++ = p[k]; u8 *e = q - n + ss; e[1] = 0x5E; e[2] = (u8)((mr & 0xC7) | v << 3); }   /* v /= source */
        if (ss) *q++ = 0xF3; *q++ = 0x0F; *q++ = 0x10; *q++ = (u8)(0xC0 | d << 3 | v);                         /* d = v (the upper parts stay for ss) */
        *q++ = 0x0F; *q++ = 0x10; *q++ = (u8)(0x44 | v << 3); *q++ = 0x24; *q++ = 0xC0;                     /* v back */
        for (u32 k = 0; k < x; k++) *q++ = p[n + k];
        *q++ = 0xE9; *(s32 *)q = (s32)(p + n + x - (q + 4)); q += 4;
        p[0] = 0xE9; *(s32 *)(p + 1) = (s32)(t - (p + 5)); for (u32 k = 5; k < n + x; k++) p[k] = 0x90; t += 64; ok++; }
    return ok; }
static void cpu_log(void) {   /* the CPU, and a fingerprint of its sine / cosine / arc tangent (stored as float, as the game does): must be the same on both PCs */
    u32 r[13] = {0}; for (u32 k = 0; k < 3; k++) { u32 a = 0x80000002 + k, b, c, d; __asm__ volatile("cpuid" : "+a"(a), "=b"(b), "=c"(c), "=d"(d)); r[k * 4] = a; r[k * 4 + 1] = b; r[k * 4 + 2] = c; r[k * 4 + 3] = d; }
    out("CPU: "); out((char *)r); u32 h = 2166136261u; float v = -10.0f;
    for (u32 i = 0; i < 20000; i++, v += 0.001f) { float s, c, t; __asm__("fsin" : "=t"(s) : "0"(v)); __asm__("fcos" : "=t"(c) : "0"(v)); __asm__("fpatan" : "=t"(t) : "0"(c), "u"(v) : "st(1)"); volatile float f[3] = {s, c, t}; for (int k = 0; k < 3; k++) h = (h ^ *(volatile u32 *)&f[k]) * 16777619u; }
    out(", trigonometry "); hex(h); h = 2166136261u; v = -0.99f;   /* fptan, f2xm1, fyl2x, fprem: also used by the game (pow, exp, log, tan) */
    for (u32 i = 0; i < 9900; i++, v += 0.0002f) { float t, e, l, m, one, w = v * v + 0.001f; __asm__("fptan" : "=t"(one), "=u"(t) : "0"(v)); __asm__("f2xm1" : "=t"(e) : "0"(v)); __asm__("fyl2x" : "=t"(l) : "0"(w), "u"(1.0f) : "st(1)"); __asm__("fprem" : "=t"(m) : "0"(v * 1000.0f), "u"(0.7f));
        volatile float f[4] = {t, e, l, m}; for (int k = 0; k < 4; k++) h = (h ^ *(volatile u32 *)&f[k]) * 16777619u; } out(" powers "); hex(h); out("\r\n"); }
/* ---- the picture ---- (0x69340 draws it, after the steps; called at 0x69321) The camera can be changed here for the picture only and is put back after it:
   what the steps use stays the same on every PC. Replay variant 8: the picture looks backwards. */
static u8 *draw_cam(void) { u8 *c = (u8 *)g_player_char; if ((u32)c < 0x80000000u || !readable(c, 0x800)) return 0; u8 *cm = *(u8 **)(c + 0x5E4); if ((u32)cm < 0x80000000u || ((u32)cm & 3) || !readable(cm, 0x270) || *(u32 *)cm != 0x3A2640) return 0; return cm; }
static float g_dr_save[12], *g_dr_node;
/* Online the steps use the game's own camera (what it sees is part of the match). The picture uses ours, the one over the shoulder, as in single player:
   cam_build, run before the picture is drawn; everything it changes is put back after it. The inputs are played 8-10 steps after they are made; the picture does
   not wait for that: the aim and the player's own character are turned by all mouse movement that is not played yet. The two cameras stand at different places,
   so the aim that is sent is turned a little (g_cv_*) to let the game's shot go to the point under our crosshair. nolead.txt = the game's camera. */
u32 g_pic_on, g_pic_t, g_fx_n; static u8 *g_pic_cm; static u8 *g_pic_c; static float g_pic_A[9], g_pic_vp, g_pic_W[12], *g_pic_blk;
#define PIC_N 128   /* the most bones */
typedef struct { float *p; int held; u32 was[12], now[12]; } PicT; static PicT g_pic_b[PIC_N + 4 * 8];
static float g_pic_X[2][12], g_pic_Z[12]; static u32 g_pic_Xok;   /* the turn of this picture: legs and hips, upper body and guns (rows: rotation | place) */
static void pic_mul(const float *X, const float *m, float *o, int part) {   /* bones: rows of 4 with the place in the 4th; parts: 3x3, then the place */
    int w = part ? 3 : 4; float T[3]; for (int r = 0; r < 3; r++) T[r] = part ? m[9 + r] : m[r * 4 + 3];
    for (int r = 0; r < 3; r++) { const float *q = X + r * 4; for (int k = 0; k < 3; k++) o[r * w + k] = q[0] * m[k] + q[1] * m[w + k] + q[2] * m[2 * w + k]; o[part ? 9 + r : r * 4 + 3] = q[0] * T[0] + q[1] * T[1] + q[2] * T[2] + q[3]; } }
static void pic_turn(float *X, float a, const float *S) { float cs = cos_(a), sn = sin_(a), q[12] = {cs, 0, -sn, S[0] - cs * S[0] + sn * S[2], 0, 1, 0, 0, sn, 0, cs, S[2] - sn * S[0] - cs * S[2]}; for (int k = 0; k < 12; k++) X[k] = q[k]; }
static int pic_same(const u32 *a, const u32 *b) { for (int k = 0; k < 12; k++) if (a[k] != b[k]) return 0; return 1; }
static void pic_nodes(u8 *w, u8 **o) {   /* a gun's pieces: its first (+0x6C) and, piece by piece, what is attached to it (+0x4C..+0x50): the minigun's barrels, the muzzle */
    for (int i = 0; i < 8; i++) o[i] = 0; if (!w || !readable(w + 0x6C, 4)) return; u8 *q = *(u8 **)(w + 0x6C); if ((u32)q < 0x10000 || !readable(q, 0x80)) return; o[0] = q; int n = 1;
    for (int i = 0; i < n; i++) { u32 b = *(u32 *)(o[i] + 0x4C), e = *(u32 *)(o[i] + 0x50); if (b < 0x10000 || (b & 3) || e <= b || e - b > 64 || !readable((void *)b, e - b)) continue;
        for (; b < e && n < 8; b += 4) { u8 *c = *(u8 **)b; if ((u32)c < 0x10000 || ((u32)c & 3) || !readable(c, 0x80)) continue; float *R = (float *)(c + 0x14), l = R[0] * R[0] + R[1] * R[1] + R[2] * R[2]; if (!(l > 0.5f && l < 2.0f)) continue;
            int dup = 0; for (int k = 0; k < n; k++) if (o[k] == c) dup = 1; if (!dup) o[n++] = c; } } }
static float pic_wrap(float a) { while (a > 3.14159f) a -= 6.28318f; while (a < -3.14159f) a += 6.28318f; return a; }
static u8 *held_gun(u8 *c) {   /* the gun in his hands: one of his weapons that the weapon holder (+0x2E8) has as the current one */
    extern u8 *g_pweapons[4]; u8 *h = *(u8 **)(c + 0x2E8); if ((u32)h < 0x10000 || !readable(h + 0x164, 0x38)) return 0;
    for (int i = 0; i < 2; i++) { u8 *w = *(u8 **)(h + (i ? 0x164 : 0x198)); if (w) for (int k = 0; k < 4; k++) if (g_pweapons[k] == w && readable(w + 0x6C, 4)) return w; } return 0; }
/* The player's skeletons (Dec 4; objects-common.xmb): every character has its own. The left hand (+0x3F8) is part 56 of Tex, 28 of Brutus, 51 of Flint, 55 of Hawk; until v0.118
   only Tex's was accepted here, so the others' bodies and guns stayed behind the picture's aim by the delay of the inputs. Pelvis 1 and spine 5 are the same in all.
   The number of the left hand, or -1 if these are not the bones of the character. */
int own_bones(u8 *c, u8 *bones) {   /* (v0.119/v0.120 took the parts as lying 0x80 apart: true in the first chapter only, so the turn was gone after a load) */
    static const u8 H[4] = {56, 28, 51, 55}, N[4] = {90, 54, 90, 94}; if (!bones || !readable(c + 0x3F8, 8)) return -1; u32 l = *(u32 *)(c + 0x3F8), r = *(u32 *)(c + 0x3FC); if (l < 0x10000) return -1;
    for (int k = 0; k < 4; k++) if (readable(bones, 8 + N[k] * 72) && *(u32 *)(bones + H[k] * 72 + 4) == l && *(u32 *)(bones + (H[k] + 1) * 72 + 4) == r) return H[k]; return -1; }
static u32 low_body(int hand) { return hand == 56 ? 0x57BDFu : hand == 28 ? 0x1B6DFu : hand == 51 ? 0x56DFu : hand == 55 ? 0x15BDFu : 0; }   /* legs and hips, a bit for each part; everything else is the upper body */
u32 sf_low(int hand) { return low_body(hand); } u32 net_step_now(void) { return g_step(); }
void pic_body(u8 *bones) {   /* the player's own body and guns face the aim, in the picture only */
    u8 *c = (u8 *)g_player_char; extern u8 *g_pbones, *g_pweapons[4]; if (!c || c != g_pic_c || !g_pic_on || (c[0x70] & 1) || (net_flags(c) & 8) || is_flint(c) || *(u32 *)(c + 0x604) || *(u32 *)(c + 0x638)) return;
    int hand = bones ? own_bones(c, bones) : -1, nb = 0; if (hand < 0) return; u32 low = low_body(hand), b0 = *(u32 *)(bones + 4);
    nb = hand == 56 ? 90 : hand == 28 ? 54 : hand == 51 ? 90 : hand == 55 ? 94 : 0; if (!nb || !readable(bones, 8 + nb * 72)) return; (void)b0;   /* (the parts are not all one after another in memory: v0.119 counted 11 of Tex's 90, the rest stayed behind) */
    { static int lh; if (hand != lh) { lh = hand; out("  [body] picture: skeleton with left hand "); dec(hand); out(", parts "); dec(nb);  out(g_crlf); } }
    float sf_yaw(u8 *), sf_hip(u8 *); float *A = (float *)(c + 0x5BC), *W = char_xf(c), bw = atan2_ext(W[6], W[0]) - sf_yaw(c), d = atan2_ext(A[6], A[0]) - bw;   /* bw: where the aim was when the body was placed (a side step stands 90 degrees away) */ while (d > 3.14159f) d -= 6.28318f; while (d < -3.14159f) d += 6.28318f;
    static float S[3]; float *h = (float *)(bones + 8 + 72); if (!g_pic_b[1].held || !pic_same((u32 *)h, g_pic_b[1].now)) { S[0] = h[3]; S[1] = h[7]; S[2] = h[11]; }   /* about the hips */
    if (!g_pic_Xok) {   /* once for each picture: turned by the yaw about the hips; the upper body and the guns first by the up / down movement not played yet, about the spine.
        The game has already turned the gun toward the aim of the steps, away from the body (rel): the upper body is turned that much less, so the gun points where the camera looks */
        g_pic_Xok = 1; float *B = g_pic_A, lag = pic_wrap(atan2_ext(B[6], B[0]) - bw), rel = 0; u8 *hw = held_gun(c), *hn = hw ? *(u8 **)(hw + 0x6C) : 0;
        if ((u32)hn > 0x10000 && readable(hn + 0x14, 0x30)) { float *G = (float *)(hn + 0x14); rel = pic_wrap(atan2_ext(-G[2], G[8]) - bw); /* (its muzzle is at -z) */
            float lo = lag < 0 ? lag : 0, hi = lag < 0 ? 0 : lag; if (!(rel > lo)) rel = lo; if (rel > hi) rel = hi; }
        {   /* only while the gun is really pointed at something: shooting, aiming or standing. Running, it is carried across the body, which looks the same in a run to the
               right (the upper body stayed behind and leaned over) */
            static float px, pz, sp, kk; static u32 pt; u32 nw = GetTickCount(), dt = nw - pt; if (dt > 500) { px = W[9]; pz = W[11]; sp = 0; pt = nw; }
            else if (dt >= 50) { float x = W[9] - px, z = W[11] - pz; sp = sqrt_(x * x + z * z) * 1000.0f / (float)dt; px = W[9]; pz = W[11]; pt = nw; }
            float goal = (g_fire_t && nw - g_fire_t < 600) || (g_aiming && !g_sprinting) || sp < 0.7f ? 1.0f : 0.0f; static u32 kt; float st = (float)(nw - kt) * 0.008f; kt = nw; if (st > 1.0f) st = 1.0f; kk += (goal - kk) * st; rel *= kk; if (!low) rel = 0; }
        pic_turn(g_pic_X[0], low ? d + sf_hip(c) : d, S); pic_turn(g_pic_X[1], d - rel, S); pic_turn(g_pic_Z, d - lag, S); float *Pv = part_pos(bones, 5), e = g_view_pitch + g_cv_p - *(float *)(c + 0x5F4);
        if (g_mp_on && low && Pv && !g_sprinting && e == e && (e > 0.0005f || e < -0.0005f)) { if (e > 0.6f) e = 0.6f; if (e < -0.6f) e = -0.6f; float ax[3] = {cos_(bw), 0, sin_(bw)}, l = sqrt_(ax[0] * ax[0] + ax[2] * ax[2]), Q[9], P[12]; ax[0] /= l; ax[2] /= l; rot_axis(Q, ax, e);
            for (int i = 0; i < 3; i++) { P[i * 4 + 3] = Pv[i]; for (int k = 0; k < 3; k++) { P[i * 4 + k] = Q[i * 3 + k]; P[i * 4 + 3] -= Q[i * 3 + k] * Pv[k]; } } float t[12]; pic_mul(g_pic_X[1], P, t, 0); for (int k = 0; k < 12; k++) g_pic_X[1][k] = t[k]; pic_mul(g_pic_Z, P, t, 0); for (int k = 0; k < 12; k++) g_pic_Z[k] = t[k]; }
        float L[12], t[12]; if (low && sf_lean_mat(c, B, S, L)) { pic_mul(L, g_pic_X[1], t, 0); for (int k = 0; k < 12; k++) g_pic_X[1][k] = t[k]; pic_mul(L, g_pic_Z, t, 0); for (int k = 0; k < 12; k++) g_pic_Z[k] = t[k]; } }
    u8 *pn[4 * 8]; for (int k = 0; k < 4; k++) pic_nodes(g_pweapons[k], pn + k * 8);
    static int hl[4];   /* guns that go with the legs */
    for (int i = 0; i < PIC_N + 4 * 8; i++) { PicT *t = &g_pic_b[i]; float *p; if (i < PIC_N) { if (i >= nb) continue; p = (float *)(bones + 8 + i * 72); } else { u8 *q = pn[i - PIC_N]; if (!q) continue; p = (float *)(q + 0x14); }
        if (t->held && t->p == p && pic_same((u32 *)p, t->now)) continue;
        if (i >= PIC_N && !((i - PIC_N) & 7)) hl[(i - PIC_N) >> 3] = low && sf_holster(c, g_pweapons[(i - PIC_N) >> 3], pn[i - PIC_N], S[1]); t->p = p; t->held = 1; for (int k = 0; k < 12; k++) t->was[k] = ((u32 *)p)[k]; int up = i >= PIC_N ? !hl[(i - PIC_N) >> 3] : i >= 32 || !(low >> i & 1); pic_mul(g_pic_X[up], (float *)t->was, (float *)t->now, i >= PIC_N); for (int k = 0; k < 12; k++) ((u32 *)p)[k] = t->now[k]; } }
/* the muzzle flash and other effects at the player's guns: the effect system draws them with the camera's matrix, so that is turned the other way while
   one of them is drawn (slot +0x64 of the effects, 0x21BCC0); their own place stays, the steps use it */
static u32 (__thiscall *g_fx_draw)(u8 *, u8 *);
/* the player's bullet trails (made at 0x2318B5): a trail leaves the gun of the picture toward the crosshair, with the turn of the first picture it is in, and
   keeps that (turned with every picture it swung along with the gun) */
typedef struct { u8 *e; u32 type; float age, X[12]; int set; } Trail; static Trail g_trail[32]; static u32 g_trail_i;
static u32 (__stdcall *g_trail_mk)(u32, u32, u8 *, u32) = (u32 (__stdcall *)(u32, u32, u8 *, u32))0x2312E0;
static u32 __stdcall trail_make(u32 w, u32 b, u8 *e, u32 dist) { u32 r = g_trail_mk(w, b, e, dist);
    if (g_online && e && g_player_char && weapon_owner(w) == (u32)g_player_char) { for (int k = 0; k < 32; k++) if (g_trail[k].e == e) g_trail[k].e = 0; Trail *t = &g_trail[g_trail_i++ & 31]; t->e = e; t->type = *(u32 *)(e + 0xC); t->age = 0; t->set = 0; } return r; }
static Trail *trail_of(u8 *e) { for (int k = 0; k < 32; k++) if (g_trail[k].e == e) { Trail *t = &g_trail[k]; float a = *(float *)(e + 0xA8); if (t->type != *(u32 *)(e + 0xC) || a < t->age) { t->e = 0; return 0; } t->age = a; return t; } return 0; }
/* the grouping of the shots, about as in single player (aim_fix). The game turns every gun's direction by a random angle in its accuracy cone (0x2229B0, at each
   update); just before a shot leaves (0x22F3A8) the direction is brought close to the line from the muzzle to the point aimed at (weapon +0x1EC). All of it is part
   of the step and the button is in the player's record, so it is the same on every PC. Shotguns, the lock-on special and players without a mouse: the game's own */
static void shot_tight(const float *T, const float *P, float *v, float R) {
    float q[3], l = 0, m = 0, g = 0; for (int k = 0; k < 3; k++) { q[k] = T[k] - P[k]; l += q[k] * q[k]; } l = sqrt_(l); if (!(l > 1.0f)) return;
    for (int k = 0; k < 3; k++) { q[k] /= l; g += q[k] * v[k]; } if (!(g > 0.2f)) return; float e[3];   /* (0.9 until v0.115: from a relaxed pose the first shots left where the gun still pointed) */
    for (int k = 0; k < 3; k++) { e[k] = v[k] - q[k]; m += e[k] * e[k]; }
    m = sqrt_(m); g = R / (m + R); l = 0; for (int k = 0; k < 3; k++) { v[k] = q[k] + e[k] * g; l += v[k] * v[k]; } l = sqrt_(l); for (int k = 0; k < 3; k++) v[k] /= l;
 }
int box_point(float *T); extern int g_box_fb;   /* input.c */
void shot_fix(u8 *w) {
    if (!g_online) {   /* Dec 6 (user: Flint "missed a lot"): single player, her special with the box on someone: every bullet leaves straight at it. Only ~1 bullet in 10 went
        through the hit rays the loader steered; this is the gun's own direction for each bullet, just before it fires (as online) */
        u8 *c = (u8 *)weapon_owner((u32)w); u32 b = *(u32 *)(w + 0x1FC); float T[3]; if (!c || c != (u8 *)g_player_char || b > 3 || !(g_box_fb = 1, box_point(T))) { g_box_fb = 0; return; } g_box_fb = 0;
        shot_tight(T, (float *)(w + 0x22C + b * 12), (float *)(w + 0x25C + b * 12), 0.000001f); if (w[0x225] & 2) shot_tight(T, (float *)(w + 0x2DC), (float *)(w + 0x2E8), 0.000001f);
        static u32 n, tl; n++; u32 nw = GetTickCount(); if (nw - tl > 2000) { tl = nw; out("  [boxshot] bullets aimed at the boxed enemy: "); dec(n); out("\r\n"); } return; } u8 *c = (u8 *)weapon_owner((u32)w), *ty = *(u8 **)(w + 0x228); if (!c) return; u32 f = net_flags(c), b = *(u32 *)(w + 0x1FC);
    if ((f & 9) != 1 || b > 3 || !(w[0x224] & 1) || ty[0x170] || (*(s32 *)(ty + 0xDC) > 1 && *(float *)(ty + 0xD8) == 0.0f)) return;
    float R = (f & 4) || *(u32 *)(c + 0x7A8) ? 0.0025f : 0.03f; shot_tight((float *)(w + 0x1EC), (float *)(w + 0x22C + b * 12), (float *)(w + 0x25C + b * 12), R);
    if (w[0x225] & 2) shot_tight((float *)(w + 0x1EC), (float *)(w + 0x2DC), (float *)(w + 0x2E8), R); }
__attribute__((naked)) static void shot_stub(void) { __asm__ volatile("pushal\n\t pushl %ecx\n\t call _shot_fix\n\t addl $4, %esp\n\t popal\n\t pushl $0x22F1D0\n\t ret"); }
static u32 __thiscall fx_draw(u8 *e, u8 *vp) {
    extern u8 *g_pweapons[4]; float *n = g_dr_node, sv[12]; int on = 0; const float *X = g_pic_X[1]; Trail *tr = g_online ? trail_of(e) : 0;
    if (tr && n && *(u8 **)(vp + 0x8C) == g_pic_cm) {
        if (!tr->set && g_pic_on && g_pic_Xok) { tr->set = 1; float *p = (float *)(e + 0x6C); for (int r = 0; r < 3; r++) { float *q = tr->X + r * 4; q[3] = X[r * 4 + 3]; for (int k = 0; k < 3; k++) { q[k] = g_pic_Z[r * 4 + k]; q[3] += (X[r * 4 + k] - q[k]) * p[k]; } } }
        on = tr->set; X = tr->X; }
    else if (g_pic_on && g_pic_Xok && n && *(u8 **)(vp + 0x8C) == g_pic_cm) { float *p = (float *)(e + 0x6C);
        for (int k = 0; k < 4 && !on; k++) { u8 *w = g_pweapons[k]; if (!w || !readable(w + 0x22C, 0x30)) continue; for (int b = 0; b < 4 && !on; b++) { float *h = (float *)(w + 0x22C + b * 12), x = p[0] - h[0], y = p[1] - h[1], z = p[2] - h[2]; on = x * x + y * y + z * z < 0.5f; } } }
    if (!on) return g_fx_draw(e, vp);
    g_fx_n++; for (int k = 0; k < 12; k++) sv[k] = n[k];
    for (int r = 0; r < 3; r++) { const float *q = sv + r * 3; for (int k = 0; k < 3; k++) n[r * 3 + k] = q[0] * X[k] + q[1] * X[4 + k] + q[2] * X[8 + k]; n[9 + r] = sv[9 + r] + q[0] * X[3] + q[1] * X[7] + q[2] * X[11]; }
    u32 v = g_fx_draw(e, vp); for (int k = 0; k < 12; k++) n[k] = sv[k]; return v; }
/* is the character drawn? (characters' slot +0x88, 0x126C10) The game leaves out the player's own one while its own camera is zoomed (camera +0x4C bit 0) or
   against a wall behind him (+0x194 < 0.15, 0x126BC0); our picture is taken from another place. In the picture he is left out only while looking through a scope;
   the steps get the game's answer */
static float g_pic_fade; static u32 g_fade_n;   /* the fade of the player's own character (+0x72C, 0x11BE80: 1 -> 0.5-0.65 while the game's camera is near, as in aiming): see pic_begin */
static int (__thiscall *g_vis0)(u8 *, u8 *);
static int __thiscall char_vis(u8 *c, u8 *cm) {
    int v = g_vis0(c, cm); if (v || !g_pic_on || c != g_pic_c || cm != g_pic_cm || *(u32 *)(c + 0x7A8)) return v;
    static u32 n, tl; n++; u32 now = GetTickCount(); if (now - tl > 1000) { tl = now; out("  [vis] the player's character shown although the game's camera leaves it out: "); dec(n); out(" times; zoomed "); dec(cm[0x4C] & 1); out(", near "); dec(*(float *)(cm + 0x194) < 0.15f); out(g_crlf); }
    return 1; }
static int g_sf_on; static float g_sf_v;   /* Dec 6: her special on the game's camera: the camera faded her body (flicker); kept whole while drawn */
static void pic_begin(u8 *cm, float *n) {
    extern u32 g_mouse_on, g_eye_swap; extern float g_eye_follow[3], g_eye_follow_prev[3]; extern u8 *g_pbones; void cam_build(u8 *); u8 *cam_block(u8 *); int blk_has_rot(u8 *);
    u8 *c = (u8 *)g_player_char; if (!g_mouse_on || !net_of(c) || *(u8 **)(cm + 0x148) != c || fattr_cached("nolead.txt") != 0xFFFFFFFF) return;
    u8 *blk = cam_block(cm); if (!blk_has_rot(blk)) return;
    if (spec_gamecam()) {   /* Dec 6 (user): her special online too: the game's camera in the picture (it aims her shots), slid in from ours and back out, as offline */
        if (!g_sl_game) { g_sl_game = 1; g_sl_t = GetTickCount() | 1; }
        float r[3], u[3], b[3], e[3]; for (int i = 0; i < 3; i++) { r[i] = n[i]; u[i] = n[3 + i]; b[i] = n[6 + i]; e[i] = -(n[i] * n[9] + n[3 + i] * n[10] + n[6 + i] * n[11]); }
        if (GetTickCount() - g_sl_t < 350) { g_dr_node = n; for (int i = 0; i < 12; i++) g_dr_save[i] = n[i]; cam_slide(r, u, b, e); for (int i = 0; i < 3; i++) { n[i] = r[i]; n[3 + i] = u[i]; n[6 + i] = b[i]; }
            n[9] = -(r[0] * e[0] + r[1] * e[1] + r[2] * e[2]); n[10] = -(u[0] * e[0] + u[1] * e[1] + u[2] * e[2]); n[11] = -(b[0] * e[0] + b[1] * e[1] + b[2] * e[2]); }
        else cam_slide_save(r, u, b, e);
        if (readable(c + 0x72C, 4)) { g_sf_on = 1; g_sf_v = *(float *)(c + 0x72C); *(float *)(c + 0x72C) = 1.0f; } return; }
    int view_mouse(s32 *, s32 *); s32 mx, my; float k = net_k(), dy = 0, dp = 0, ty = 0, *x = char_xf(c), ge[3];
    if (g_mp_on && g_net_init && view_mouse(&mx, &my)) { dy = (float)((mx + g_fake_dx - g_net_lx) * g_yaw_sign) * k; dp = (float)(-(my + g_fake_dy - g_net_ly) * g_pitch_sign) * k; }   /* not in a record yet */
    if (g_mp_on && !(c[0x70] & 1) && !*(u32 *)(c + 0x604) && !*(u32 *)(c + 0x638)) { ty = g_mp_yaw - g_cv_y + g_net_pend + dy - g_mp_y[g_mp_cur]; if (!(ty < 6.3f && ty > -6.3f)) ty = 0; }
    for (int i = 0; i < 3; i++) ge[i] = -(n[i] * n[9] + n[3 + i] * n[10] + n[6 + i] * n[11]);   /* the game's eye */
    g_dr_node = n; for (int i = 0; i < 12; i++) g_dr_save[i] = n[i];
    g_pic_blk = (float *)(blk + 0x214); for (int i = 0; i < 12; i++) g_pic_W[i] = g_pic_blk[i];
    float *A = (float *)(c + 0x5BC), cs = cos_(ty), sn = sin_(ty); for (int i = 0; i < 9; i++) g_pic_A[i] = A[i];
    for (int i = 0; i < 3; i++) { A[i] = g_pic_A[i] * cs + g_pic_A[6 + i] * sn; A[6 + i] = g_pic_A[6 + i] * cs - g_pic_A[i] * sn; }
    g_pic_vp = g_view_pitch; g_view_pitch += dp; if (g_view_pitch > 1.047f) g_view_pitch = 1.047f; if (g_view_pitch < -1.047f) g_view_pitch = -1.047f;
    /* below 1 he goes through the see-through drawing, where he was not to be seen at all (he came and went while aiming, shooting and in the special): whole in the picture */
    g_pic_fade = *(float *)(c + 0x72C); *(float *)(c + 0x72C) = 1.0f; if (g_pic_fade < 1.0f && !(++g_fade_n & (g_fade_n - 1))) { out("  [fade] the game's camera fades the player's character, not in the picture: pictures "); dec(g_fade_n); out(g_crlf); }
    g_pic_c = c; g_pic_cm = cm; g_pic_Xok = 0; g_pic_on = 1; g_pic_t = GetTickCount() | 1; cam_build(cm);
    for (int i = 0; i < 3; i++) { g_eye_follow_prev[i] = g_eye_follow[i]; g_eye_follow[i] = ge[i]; } g_eye_swap = 1;
    {   /* where the aim must point, so that the game's shot (from its own camera) meets the point under our crosshair */
        float T[3], D = 0, E[3] = {x[9] + (ge[0] - x[9]) * cs + (ge[2] - x[11]) * sn, ge[1], x[11] + (ge[2] - x[11]) * cs - (ge[0] - x[9]) * sn}; int screen_world(float, float *); int ok = scoped() ? 0 : reticle_world(T); if (ok) { for (int i = 0; i < 3; i++) g_nrt[i] = T[i]; g_nrt_t = GetTickCount() | 1; }   /* Dec 6: zoomed, the scope's crosshair line (the depth under it is noisy zoomed, as offline): the point 60 m out below; it used the shoulder reticle's y 190 */
        if (ok) { for (int i = 0; i < 3; i++) D -= (T[i] - g_eye_ours[i]) * g_cb[i]; if (D > 60.0f) ok = 0; else if (D < 5.5f) ok = 2; }
        if (!ok) for (int i = 0; i < 3; i++) T[i] = g_eye_ours[i] - g_cb[i] * 60.0f;
        if (ok != 2) { float a[3], b[3]; for (int i = 0; i < 3; i++) { a[i] = T[i] - E[i]; b[i] = T[i] - g_eye_ours[i]; } float ha = sqrt_(a[0] * a[0] + a[2] * a[2]), hb = sqrt_(b[0] * b[0] + b[2] * b[2]);
            if (ha > 1.0f && hb > 1.0f) { float gy = atan2_ext(a[0], a[2]) - atan2_ext(b[0], b[2]), gp = atan2_ext(a[1], ha) - atan2_ext(b[1], hb); while (gy > 3.14159f) gy -= 6.28318f; while (gy < -3.14159f) gy += 6.28318f;
                if (gy > 0.15f) gy = 0.15f; if (gy < -0.15f) gy = -0.15f; if (gp > 0.15f) gp = 0.15f; if (gp < -0.15f) gp = -0.15f; if (gy == gy && gp == gp) { g_cv_gy = gy; g_cv_gp = gp; } if (scoped()) { static u32 nl, tl; u32 nw = GetTickCount(); if (nl < 60 && nw - tl > 500) { tl = nw; nl++; out("  [scopeaim] online correction mrad yaw "); fo(gy); out("pitch "); fo(gp); out("dist mm "); fo(D); out(g_crlf); } } } } }
    pic_body(g_pbones); }
static void pic_end(void) {
    if (!g_pic_on) return; g_pic_on = 0; *(float *)(g_pic_c + 0x72C) = g_pic_fade; float *A = (float *)(g_pic_c + 0x5BC); for (int i = 0; i < 9; i++) A[i] = g_pic_A[i]; g_view_pitch = g_pic_vp; for (int i = 0; i < 12; i++) g_pic_blk[i] = g_pic_W[i];
    for (int i = 0; i < PIC_N + 4 * 8; i++) { PicT *t = &g_pic_b[i]; if (t->held && pic_same((u32 *)t->p, t->now)) for (int k = 0; k < 12; k++) ((u32 *)t->p)[k] = t->was[k]; t->held = 0; } }
static u32 g_shift;   /* replay: the second character of netreplay.txt, '1'-'9': the game's memory blocks lie elsewhere, as on another PC */
static u32 g_fill, g_fills; static u8 *(__cdecl *g_malloc0)(u32);   /* '7' / '8' / '9' there: new memory and the unused stack are filled with 0 / 0.5 / 0xFF at every step: the fight must not change */
static u8 *__cdecl malloc_fill(u32 n) { u8 *q = g_malloc0(n); if (q) { u32 v = g_fill == 1 ? 0 : g_fill == 2 ? 0x3F000000u : 0xFFFFFFFFu; for (u32 i = 0; i + 4 <= n; i += 4) *(u32 *)(q + i) = v; g_fills++; } return q; }
static void stack_fill(void) { if (!g_fill) return; u32 v = g_fill == 1 ? 0 : g_fill == 2 ? 0x3F000000u : 0xFFFFFFFFu, sp; __asm__ volatile("movl %%esp, %0" : "=r"(sp)); for (u32 i = 0x40; i < 8192; i++) *(volatile u32 *)(sp - i * 4) = v; }
static void heap_shift(void) { if (g_shift >= 7) { g_fill = g_shift - 6; g_shift = 0; g_malloc0 = *(u8 *(__cdecl **)(u32))0x3BC650; *(u32 *)0x3BC650 = (u32)malloc_fill; out("  [fill] on"); out(g_crlf); } static int done; if (done || !g_shift) return; done = 1; u32 x = 12345 + g_shift * 7919u, t = 0; for (u32 i = 0; i < 3000 * g_shift; i++) { x = x * 1103515245u + 12345; u32 z = 8 + (x >> 16) % 700; u8 *q = ((u8 *(__cdecl *)(u32))0x2EA01D)(z); if (q) *q = 1; t += z; } out("  [shift] bytes "); dec(t); out(g_crlf); }
void draw_before(void) { heap_shift(); g_dr_node = 0; if (!g_online) { u8 *c = (u8 *)g_player_char; if (g_sl_game && c && readable(c + 0x72C, 4)) { g_sf_on = 1; g_sf_v = *(float *)(c + 0x72C); *(float *)(c + 0x72C) = 1.0f; } return; } u8 *cm = draw_cam(); if (!cm) return;
    float *n = ((float *(__thiscall *)(void *))(*(u32 **)(cm + 0x48))[0x14 / 4])(cm + 0x48); if ((u32)n < 0x10000 || !readable(n, 48)) return;
    if (!(g_replay && (g_rep_var & 8))) { pic_begin(cm, n); return; }
    if (g_rep_var & 8) { g_dr_node = n; for (int k = 0; k < 12; k++) g_dr_save[k] = n[k]; for (int k = 0; k < 3; k++) { n[k] = -n[k]; n[6 + k] = -n[6 + k]; } n[9] = -n[9]; n[11] = -n[11]; } }
void draw_after(void) { if (g_sf_on) { g_sf_on = 0; u8 *c = (u8 *)g_player_char; if (c && readable(c + 0x72C, 4)) *(float *)(c + 0x72C) = g_sf_v; } pic_end(); if (g_dr_node) { for (int k = 0; k < 12; k++) g_dr_node[k] = g_dr_save[k]; g_dr_node = 0; } }
__attribute__((naked)) static void draw_stub(void) { __asm__ volatile("pushal\n\t call _draw_before\n\t popal\n\t movl $0x69340, %edx\n\t call *%edx\n\t pushal\n\t call _draw_after\n\t popal\n\t ret"); }
static void net_patch(void) {
    squad_patch(); diff_patch(); if (*(u32 *)0x394CBC == 0x21BCC0) { *(void **)&g_fx_draw = (void *)0x21BCC0; *(u32 *)0x394CBC = (u32)fx_draw; } else { out("Effects hook: bytes differ"); out(g_crlf); }
    if (*(u32 *)0x39DE60 == 0x126C10) { *(void **)&g_vis0 = (void *)0x126C10; *(u32 *)0x39DE60 = (u32)char_vis; } else { out("Visibility hook: bytes differ"); out(g_crlf); }
    { u8 *p = (u8 *)0x7083E; static const u8 e[11] = {0x8B, 0x48, 0x0C, 0xD9, 0x81, 0xD0, 0x02, 0, 0, 0xDC, 0xC0}; int ok = 1; for (int k = 0; k < 11; k++) if (p[k] != e[k]) ok = 0;
      if (ok) { p[0] = 0xE8; *(s32 *)(p + 1) = (s32)((u32)camrate_stub - 0x70843); for (int k = 5; k < 11; k++) p[k] = 0x90; } else { out("Camera turn hook: bytes differ"); out(g_crlf); } }
    if (hook_call(0x2318B5, 0x2312E0, trail_make) + hook_call(0x22F3A8, 0x22F1D0, shot_stub) != 2) { out("Trail and shot hooks: bytes differ"); out(g_crlf); }
    cpu_log(); { void swap_header(int); swap_header(1); HANDLE t = CreateThread(0, 0, nf_thread, 0, 0, 0); swap_header(0); if (t) CloseHandle(t); }
    if (fattr_cached("netload.txt") != 0xFFFFFFFF) { char t[4] = {0}; DWORD w = 0; HANDLE h = CreateFileA("netload.txt", 0x80000000, 1, 0, 3, 0x80, 0); if (h != (HANDLE)-1) { ReadFile(h, t, 1, &w, 0); CloseHandle(h); } g_noload = 1; g_seen = t[0] >= '0' && t[0] <= '2' ? (u32)(t[0] - '0') : 0; out("Old scene load; sight test "); dec(g_seen); out(g_crlf); } if (*(u32 *)0x126C60 == 0x5318EC83 && *(u8 *)0x126C64 == 0x56) { *(u8 *)0x126C60 = 0xE9; *(s32 *)0x126C61 = (s32)((u32)seen_stub - 0x126C65); out("Online: same scene load and sight for all PCs"); out(g_crlf); }
    if (fattr_cached("norsqrt.txt") == 0xFFFFFFFF) { out("Exact square roots: "); dec(rs_patch()); out(" of "); dec(sizeof g_rs / sizeof g_rs[0]); out("\r\n"); }
    u32 n = hook_call(0x68FD6, 0x1EE700, step_stub) + hook_call(0x1F0C90, 0x1F2CF0, rec_stub) + hook_call(0x1EE88F, 0x2E8C40, bad_stub);
    g_nettest = fattr_cached("nettest.txt") != 0xFFFFFFFF; if (g_nettest && hook_call(0x1F0C3F, 0x1F2CF0, off_stub)) out("Online play test in missions (nettest.txt)\r\n");
    u8 *p = (u8 *)0x1EDD1A; static const u8 e[7] = {0x8B, 0x74, 0x24, 0x0C, 0x6B, 0xC9, 0x2C}; int ok = 1; for (int k = 0; k < 7; k++) if (p[k] != e[k]) ok = 0;
    if (ok) { p[0] = 0xE9; *(s32 *)(p + 1) = (s32)((u32)fill_stub - (0x1EDD1A + 5)); p[5] = p[6] = 0x90; n++; }
    out("Online play in step: "); dec(n); out(" of 4 hooks; random numbers: "); dec(rn_patch()); out(" of "); dec(RN_C); out(" calls");
    n = 0; if (*(u32 *)0x1EF580 == 0x7F04FA83) { *(u8 *)0x1EF582 = NET_PRE; n++; }   /* cmp edx, 4: the steps that start without an input */
    if (*(u8 *)0x1EDD15 == 3) n += hook_call(0x1F0C69, 0x1EDD00, send_stub); n += hook_call(0x68E96, 0x1EC680, steps_stub);
    /* 60 steps a second: the two places that set the number (25 on PAL consoles, else 30), at most 4 steps (was 2) for one picture, the host's check 20 (10) steps ahead */
    if (*(u32 *)0x68442 == 25 && *(u32 *)0x6844E == 30 && *(u16 *)0x68E79 == 0x026A && *(u32 *)0x1EE01E == 0x6A0AC083) {
        *(u32 *)0x68442 = *(u32 *)0x6844E = 60; *(u32 *)0x3FFC10 = 60; *(u8 *)0x68E7A = 4; *(u8 *)0x1EE020 = 20; n++; }
    if (!hook_call(0x69321, 0x69340, draw_stub)) out(" (picture hook: bytes differ)"); out("; input delay and 60 steps: "); dec(n); out(" of 4\r\n");
    /* Dec 9 (v0.127; user: "make the game wait out a few seconds of lost connection instead of kicking the player"): when a match starts (0x1EF613,
       state 5) the session object [net +0x10] gets +0x30 = 4000 ms: a player silent that long is reported to the game (0x2D2AC1 -> listeners' vfunc 4)
       and dropped. A Wi-Fi stall of 2-4 s ended two matches on Dec 9. Now 15 s: the match freezes (lockstep waits) and goes on when the data comes. */
    if (*(u8 *)0x1EF61B == 0xC7 && *(u8 *)0x1EF61D == 0x30 && *(u32 *)0x1EF61E == 4000) { *(u32 *)0x1EF61E = 15000; out("Online: a silent player is dropped after 15 s (was 4 s)\r\n"); }
    else out("Online: silent-player limit NOT changed (bytes differ)\r\n");
    g_replay = fattr_cached("netreplay.txt") != 0xFFFFFFFF; if (g_replay) { char t[4] = {0}; DWORD w = 0; HANDLE h = CreateFileA("netreplay.txt", 0x80000000, 1, 0, 3, 0x80, 0); if (h != (HANDLE)-1) { ReadFile(h, t, 2, &w, 0); CloseHandle(h); } if (w > 1 && t[1] > '0' && t[1] <= '9') g_shift = (u32)(t[1] - '0'); if (w && t[0] >= '0' && t[0] <= '9') g_rep_var = (u32)(t[0] - '0'); if (w && t[0] >= 'A' && t[0] <= 'F') g_rep_var = (u32)(t[0] - 'A' + 10); out("Replay variant "); dec(g_rep_var); out(" "); g_nettest = 1; hook_call(0x1F0C3F, 0x1F2CF0, off_stub); out("Replay test (netreplay.txt)\r\n"); } }
/* Dec 14 (user: "add friendly gamer tags over their heads"): online, the other players' gamer tags over their characters. Picture only. RING ui[160] = tick | 1,
   ui[161] = count, from ui[164] 8 words a tag: x << 16 | y (the 640 x 480 picture), distance in cm, flags (1 dead), name (4 words). tagtest.txt = also over your own
   character (to test alone); notags.txt = off. Drawn by bfgl.c tags_draw. */
const char *lb_tag_name(u32 n);
void tags_send(const float *eye, const float *r, const float *u, const float *b, const float *P) {
    u32 *ui = gpu_ui(); if (!ui) return; static u32 off = 2, test, tl; u32 now = GetTickCount(); if (off == 2 || now - tl > 1000) { tl = now; off = fattr_cached("notags.txt") != 0xFFFFFFFF; test = fattr_cached("tagtest.txt") != 0xFFFFFFFF; }
    ui[161] = 0; if (off || !g_online) { ui[160] = 0; return; }
    float V[16], VP[16]; const float *ax[3] = {r, u, b}; for (int q = 0; q < 3; q++) { for (int k = 0; k < 3; k++) V[q * 4 + k] = ax[q][k]; V[q * 4 + 3] = -(ax[q][0] * eye[0] + ax[q][1] * eye[1] + ax[q][2] * eye[2]); } V[12] = V[13] = V[14] = 0; V[15] = 1;
    for (int q = 0; q < 4; q++) for (int k = 0; k < 4; k++) { float a = 0; for (int m = 0; m < 4; m++) a += P[q * 4 + m] * V[m * 4 + k]; VP[q * 4 + k] = a; }
    u32 cnt = 0; static u32 nl;
    for (u32 n = 1; n <= 8 && cnt < 7; n++) { u8 *c = g_np[n].c; if (!c || (c == (u8 *)g_player_char && !test) || !readable(c, 0x800) || g_step() - g_np[n].step > 60) continue;
        float *x = char_xf(c), H[3] = {x[9], x[10] + 1.45f, x[11]}; u8 *hp = *(u8 **)(c + 0x3E8); if ((u32)hp > 0x80000000u && readable(hp + 0x38, 12)) { float *J = (float *)(hp + 0x38); H[0] = J[0]; H[1] = J[1] + 0.45f; H[2] = J[2]; }
        float cl[4]; for (int q = 0; q < 4; q++) { cl[q] = VP[q * 4 + 3]; for (int k = 0; k < 3; k++) cl[q] += VP[q * 4 + k] * H[k]; } if (!(cl[3] > 0.3f)) continue;
        float sx = 320 + 320 * cl[0] / cl[3], sy = 240 - 240 * cl[1] / cl[3]; if (!(sx > -40 && sx < 680 && sy > -20 && sy < 500)) continue;
        float d2 = 0; for (int k = 0; k < 3; k++) d2 += (H[k] - eye[k]) * (H[k] - eye[k]); u32 dist = (u32)(sqrt_(d2) * 100.0f);
        const char *nm = lb_tag_name(n); char t[16]; int L = 0; if (nm) for (; L < 16 && nm[L]; L++) t[L] = nm[L]; else { const char *d = "PLAYER "; for (; d[L]; L++) t[L] = d[L]; t[L++] = (char)('0' + n); } for (int i = L; i < 16; i++) t[i] = 0;
        u32 *w = ui + 164 + cnt * 8; s32 ix = (s32)sx + 40, iy = (s32)sy + 20; w[0] = (u32)ix << 16 | (u32)iy; w[1] = dist; w[2] = *(float *)(c + 0x54) > 0 ? 0 : 1;
        for (int i = 0; i < 4; i++) { u32 v = 0; for (int k = 0; k < 4; k++) v |= (u32)(u8)t[i * 4 + k] << (k * 8); w[4 + i] = v; } cnt++;
        if (nl < 20 && (now & 0x7FF) < 20) { nl++; out("  [tags] player "); dec(n); out(" "); out(nm ? nm : "?"); out(" at "); dec((u32)ix - 40); out(","); dec((u32)iy - 20); out(" distance cm "); dec(dist); out(g_crlf); } }
    ui[161] = cnt; ui[160] = now | 1; }
