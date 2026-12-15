/* Side steps and diagonals (Dec 14, user: "fix the run and sprint animation for diagonally forward and back and add a side step animation for left and right";
   "i want their hips to pitch slightly in the direction they are walking diagonally"; "it used them on the old cam"). Part of input.c.
   The game has run / back_run / f_side_run_l / _r for every hero. 0x1195C0 (Character_Update, after the body turn) picks one: it turns the body (+0x4A0) toward the
   MOVEMENT (+0x5E8 x right, +0x5F0 z back, in the aim's frame) and compares the body with the aim; the side clips are made for a body turned 90 degrees away from the
   aim, with the chest twisted back. Our body_target holds the body at the aim, so it always took the plain run; and a full stick is a "dash" (motion 8), which has
   no side steps at all. Now, for the characters whose body we hold:
   - left / right: side clip, the body eased 90 degrees toward the movement in the 0.25 s the clips blend, so the chest stays on the aim;
   - diagonals: body at the aim, run or back_run, and in the picture only hips and legs turned toward the movement (backward: the legs' back points there);
   - dash only straight forward; otherwise the speed of the dash is kept (sf_speed).
   The body, the clip and the speed are part of the step online (from the record and the character only): all players need the same version. nosidestep.txt = off (offline only). */
typedef struct { u8 *c; float yo, hip, lean; int side, fast; u32 at; } Strafe; static Strafe g_sf[32]; static u32 g_sf_i;
u32 net_step_now(void);
static int sf_ours(u8 *c) {   /* the same test as body_target */
    static u32 off = 2, tl; u32 nw = GetTickCount(); if (off == 2 || nw - tl > 1000) { tl = nw; off = fattr_cached("bodylag.txt") != 0xFFFFFFFF || fattr_cached("nosidestep.txt") != 0xFFFFFFFF; }
    int net_body(u8 *); if (g_online ? !net_body(c) : off || c != (u8 *)g_player_char || !g_mouse_on || lock_mode() || is_flint(c)) return 0;
    return !*(u32 *)(c + 0x604) && !*(u32 *)(c + 0x638); }
static Strafe *sf_find(u8 *c) { for (int k = 0; k < 32; k++) if (g_sf[k].c == c) return &g_sf[k]; return 0; }
static Strafe *sf_get(u8 *c) { u32 at = g_online ? net_step_now() : 0x80000000u; Strafe *s = sf_find(c); if (!s) { s = &g_sf[g_sf_i++ & 31]; s->c = c; s->at = at ^ 0x40000000u; }
    if (at - s->at > 1) { s->yo = s->hip = s->lean = 0; s->side = s->fast = 0; } s->at = at; return s; }
/* the body's yaw away from the aim (radians, to the right), and the hips' in the picture */
float sf_yaw(u8 *c) { Strafe *s = sf_find(c); return s ? s->yo : 0; }
float sf_hip(u8 *c) { Strafe *s = sf_find(c); return s ? s->hip : 0; }
/* the lean (Dec 14, user: "lean in the direction a bit"): upper body and gun tilted sideways toward the movement, about the hips (S) and the aim's forward axis, so the gun
   keeps pointing where it did. Picture only. The matrix, 3x4; 0 = no lean. A: the aim (right axis in column 0) */
float sf_lean(u8 *c) { Strafe *s = sf_find(c); return s ? s->lean : 0; }
static int sf_lean_mat(u8 *c, const float *A, const float *S, float *L) { float a = sf_lean(c), l = sqrt_(A[0] * A[0] + A[6] * A[6]); if ((a < 0.001f && a > -0.001f) || !(l > 0.01f)) return 0;
    float ax[3] = {A[6] / l, 0, -A[0] / l}, Q[9]; rot_axis(Q, ax, a); for (int r = 0; r < 3; r++) { L[r * 4 + 3] = S[r]; for (int k = 0; k < 3; k++) { L[r * 4 + k] = Q[r * 3 + k]; L[r * 4 + 3] -= Q[r * 3 + k] * S[k]; } } return 1; }
/* Brutus (combat skill 1, type +0x324) dashes on his legs and left hand (user: "make his limbs sweep in the correct direction for diagonal movement"): on a forward
   diagonal he keeps the dash, and his whole body turns toward the movement (the dash does not aim, so nothing has to stay on the aim). Aiming = the upright run. */
static int sf_brutus(u8 *c) { u8 *ty = *(u8 **)(c + 0xC); return (u32)ty > 0x10000 && readable(ty + 0x324, 4) && *(u32 *)(ty + 0x324) == 1; }
u32 net_flags(u8 *c);
static int sf_aiming(u8 *c) { extern u32 g_aiming; return g_online ? (net_flags(c) & 5) == 5 : c == (u8 *)g_player_char && g_aiming && g_mouse_on; }
static int sf_runs(u32 id) { return id == 3 || id == 26 || id == 27 || id == 30 || id == 31 || id == 34; }
/* 0 standing, 1 straight forward, 2 straight back, 3 left / right, 4 forward diagonal, 5 back diagonal */
static int sf_dir(u8 *c, float *x, float *f) { *x = *(float *)(c + 0x5E8); *f = -*(float *)(c + 0x5F0); float ax = *x < 0 ? -*x : *x, af = *f < 0 ? -*f : *f;
    if (!(ax * ax + af * af > 0.01f)) return 0; if (af < 0.35f * ax) return 3; if (ax < 0.25f * af) return *f > 0 ? 1 : 2; return *f > 0 ? 4 : 5; }
static void sf_ease(float *v, float to, float st) { float d = to - *v; if (d > st) d = st; if (d < -st) d = -st; *v += d; }
/* once for each update of a character, from body_target: how far its body stands away from the aim */
float sf_update(u8 *c, float dt) {
    Strafe *s = sf_get(c); float x, f; int dir = sf_dir(c, &x, &f); u32 id = *(u32 *)(c + 0x1F8); if (s->fast) s->fast--; if (!(dt > 0 && dt < 0.2f)) dt = 0.0166667f;
    int can = sf_runs(id) || id == 0 || id == 4 || id == 8 || id == 19 || id == 28 || id == 29 || id == 32 || id == 33 || id == 43 || id == 47; s->side = can && dir == 3 ? (x < 0 ? -1 : 1) : 0;
    int dd = id == 8 && dir == 4 && sf_brutus(c);   /* his dash on a diagonal */
    float to = dd ? atan2_ext(x, f) : (float)s->side * 1.5707963f, gap = to - s->yo; sf_ease(&s->yo, to, (gap > 1.7f || gap < -1.7f ? 12.6f : 6.3f) * dt);
    float h = 0; if (can && !dd && (dir == 4 || dir == 5)) { h = dir == 4 ? atan2_ext(x, f) : atan2_ext(-x, -f); h *= 0.78f; if (h > 0.61f) h = 0.61f; if (h < -0.61f) h = -0.61f; } sf_ease(&s->hip, h, 4.0f * dt);
    float le = 0, l2 = x * x + f * f; if (can && !dd && dir >= 3) le = 0.21f * x / sqrt_(l2);   /* 12 degrees to the side, 8 on a diagonal */ sf_ease(&s->lean, le, 1.2f * dt);
    if (c == (u8 *)g_player_char) { static u32 lid, n; static int ld; if ((id != lid || dir != ld) && n < 150) { n++; lid = id; ld = dir; out("  [strafe] direction "); dec(dir); out(" motion "); dec(id); out(" body "); fo(s->yo); out("hips "); fo(s->hip); out(s->fast ? "dash speed\r\n" : "\r\n"); } }
    return s->yo; }
void sf_clear(u8 *c) { Strafe *s = sf_find(c); if (s) { s->yo = s->hip = s->lean = 0; s->side = s->fast = 0; } }
float sf_speed(u8 *c) { Strafe *s = sf_find(c); if (!s || !s->fast || !sf_runs(*(u32 *)(c + 0x1F8))) return 1.0f; u8 *ty = *(u8 **)(c + 0xC); float r = *(float *)(ty + 0x700), d = *(float *)(ty + 0x704), k = r > 0.01f ? d / r : 1.0f; return k > 1.0f && k < 3.0f ? k : 1.0f; }
static u32 __fastcall sf_action(u8 *c, u32 edx, u32 act, u32 val) {   /* the call at 0x119E2F: Character_DoAction(3 run, 6 / 7 left / right, 12 back, 13 / 14 back-left / -right) */
    (void)edx; Strafe *s = sf_find(c); if (s && sf_ours(c)) { if (s->side) act = s->side < 0 ? 6 : 7; else if (act == 6 || act == 7) act = 3; else if (act == 13 || act == 14) act = 12; }
    return ((u32 (__thiscall *)(u8 *, u32, u32))(*(u32 **)c)[0x15C / 4])(c, act, val); }
static int sf_can_dash(u8 *c) { u32 r, f = 0x117500, d = (u32)c; __asm__ volatile("call *%2" : "=a"(r), "+d"(d) : "S"(f) : "ecx", "memory", "cc"); return r & 0xFF; }
u32 __cdecl sf_dash(u8 *c, u8 *pl) {   /* at 0x134F20, full stick: +0x44 <= 0 = he may dash now. 1 = dealt with */
    if (*(float *)(pl + 0x44) > 0 || !sf_ours(c)) return 0; float x, f; int dir = sf_dir(c, &x, &f); if (dir < 2 || !sf_can_dash(c)) return 0; if (dir == 4 && sf_brutus(c) && !sf_aiming(c)) return 0;
    sf_get(c)->fast = 3; if (*(u32 *)(c + 0x1F8) == 8) ((u32 (__thiscall *)(u8 *, u32, u32))(*(u32 **)c)[0x15C / 4])(c, 0x13, 0); return 1; }
__attribute__((naked)) static void sf_dash_stub(void) { __asm__ volatile(
    "pushal\n\t movl 0x34(%esp), %eax\n\t pushl %eax\n\t pushl %ebp\n\t call _sf_dash\n\t addl $8, %esp\n\t testl %eax, %eax\n\t popal\n\t jne 1f\n\t"
    "movl 0x14(%esp), %ecx\n\t flds 0x44(%ecx)\n\t pushl $0x134F27\n\t ret\n\t 1: pushl $0x13502C\n\t ret"); }
/* single player: hips, legs and the lean in the skin palette and the guns. Undone before anything else of ours looks at the bones (they compare them with what they wrote) */
static void pic_mul(const float *X, const float *m, float *o, int part); static void pic_nodes(u8 *w, u8 **o); static u8 *held_gun(u8 *c);
static struct { float *p; float was[12], now[12]; int held; } g_hipb[96 + 32]; static u8 *g_hipb_of;
void hip_undo(u8 *bones) { int own_bones(u8 *, u8 *); u8 *c = (u8 *)g_player_char; if (g_online || !c || !g_hipb_of || own_bones(c, bones) < 0) return; g_hipb_of = 0; for (int i = 0; i < 96 + 32; i++) { if (!g_hipb[i].held) continue; g_hipb[i].held = 0; float *m = g_hipb[i].p;
    if (!readable(m, 48)) continue; int same = 1; for (int q = 0; q < 12; q++) if (m[q] != g_hipb[i].now[q]) same = 0; if (same) for (int q = 0; q < 12; q++) m[q] = g_hipb[i].was[q]; } }
static void hip_one(int i, float *p, const float *X, int part) { if (!X || !readable(p, 48)) return; for (int q = 0; q < 12; q++) g_hipb[i].was[q] = p[q]; pic_mul(X, g_hipb[i].was, g_hipb[i].now, part); for (int q = 0; q < 12; q++) p[q] = g_hipb[i].now[q]; g_hipb[i].p = p; g_hipb[i].held = 1; }
/* a gun that is not in the hands and hangs below the hips goes with the legs */
int sf_holster(u8 *c, u8 *w, u8 *node, float hips) { return w != held_gun(c) && readable(node + 0x3C, 4) && *(float *)(node + 0x3C) < hips; }
void hip_apply(u8 *bones) {
    u8 *c = (u8 *)g_player_char; if (g_online || !c || !g_mouse_on || !sf_find(c)) return; float a = sf_hip(c), H[12], L[12], *low_ = 0, *up_ = 0;
    int own_bones(u8 *, u8 *); u32 sf_low(int); int hand = own_bones(c, bones); if (hand < 0) return; u32 low = sf_low(hand); float *P = (float *)(bones + 8 + 72), S[3] = {P[3], P[7], P[11]};
    if (a > 0.002f || a < -0.002f) { float cs, sn; __asm__("fcos" : "=t"(cs) : "0"(a)); __asm__("fsin" : "=t"(sn) : "0"(a)); float Q[9] = {cs, 0, -sn, 0, 1, 0, sn, 0, cs};
        for (int r = 0; r < 3; r++) { H[r * 4 + 3] = S[r]; for (int k = 0; k < 3; k++) { H[r * 4 + k] = Q[r * 3 + k]; H[r * 4 + 3] -= Q[r * 3 + k] * S[k]; } } low_ = H; }
    if (sf_lean_mat(c, (float *)(c + 0x5BC), S, L)) up_ = L; if (!low_ && !up_) return; g_hipb_of = bones; int nb = hand == 28 ? 54 : hand == 55 ? 94 : 90;
    for (int i = 0; i < nb; i++) hip_one(i, (float *)(bones + 8 + i * 72), i < 32 && (low >> i & 1) ? low_ : up_, 0);
    extern u8 *g_pweapons[4]; for (int k = 0; k < 4; k++) { int dup = 0; for (int j = 0; j < k; j++) if (g_pweapons[j] == g_pweapons[k]) dup = 1; if (dup) continue; u8 *pn[8]; pic_nodes(g_pweapons[k], pn); if (!pn[0]) continue;
        float *X = sf_holster(c, g_pweapons[k], pn[0], S[1]) ? low_ : up_; for (int j = 0; j < 8; j++) if (pn[j]) hip_one(96 + k * 8 + j, (float *)(pn[j] + 0x14), X, 1); } }
static void sf_hooks(void) {
    static const u8 e1[6] = {0xFF, 0x90, 0x5C, 0x01, 0, 0}, e2[7] = {0x8B, 0x4C, 0x24, 0x14, 0xD9, 0x41, 0x44}; u8 *p = (u8 *)0x119E2F, *q = (u8 *)0x134F20; int ok = 1;
    for (int k = 0; k < 6; k++) if (p[k] != e1[k]) ok = 0; for (int k = 0; k < 7; k++) if (q[k] != e2[k]) ok = 0; if (!ok) { out("Side steps: bytes differ\r\n"); return; }
    p[0] = 0xE8; *(u32 *)(p + 1) = (u32)sf_action - (0x119E2F + 5); p[5] = 0x90; q[0] = 0xE9; *(u32 *)(q + 1) = (u32)sf_dash_stub - (0x134F20 + 5); q[5] = q[6] = 0x90; out("Side steps and diagonals: on\r\n"); }
