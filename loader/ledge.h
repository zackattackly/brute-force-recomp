/* ledge.h - guard for damaged collision data (Dec 13; part of input.c).
 *
 * A crash at 0x2CCC1D (single player, v0.128): an enemy's line-of-sight ray went through the level's collision tree (0x2B8640) to a
 * piece ("ledge") whose first word, the distance to its corner points, had been overwritten by the number 0.0949 (0x3DC2710C); the rest of
 * the piece was whole. Who wrote it is NOT known (the loader held no pointer near it when it crashed).
 * The ray's test of one piece, 0x2B7C70 (stdcall: solver, ledge), is called at 0x2B867E only: ledge_wrap remembers the first word of every piece
 * it passes; one that cannot be a distance (over 16 MB) is put back from memory, or, if never seen whole, the piece is left out of this ray.
 * Log "[ledge]" with the words around it, to find the writer. */
typedef struct { u32 at, off, w2, w3; } LedgeSeen;
static LedgeSeen g_ledge[16384]; static u32 g_ledge_bad;
static int ledge_ok(u8 *l) {   /* 1 = whole (or put back), 0 = leave it out */
    u32 *w = (u32 *)l, h = ((u32)l >> 4) * 2654435761u >> 18; LedgeSeen *e = &g_ledge[h];
    if (w[0] + 0x1000000u <= 0x2000000u) { if (e->at != (u32)l || e->off != w[0] || e->w3 != w[3]) { e->at = (u32)l; e->off = w[0]; e->w2 = w[2]; e->w3 = w[3]; } return 1; }
    int known = e->at == (u32)l && e->w2 == w[2] && e->w3 == w[3];
    if (g_ledge_bad++ < 12) { out("  [ledge] damaged collision piece at "); hex((u32)l); out(known ? " put back, was " : " left out of the ray, has "); hex(w[0]); out(" right "); hex(known ? e->off : 0); out(" | words from -16:");
        for (int i = -4; i < 12; i++) { out(" "); hex(w[i]); } out("\r\n"); }
    if (known) { w[0] = e->off; return 1; }
    return 0; }
static void (__stdcall *g_ledge_ray)(u32, u32) = (void (__stdcall *)(u32, u32))0x2B7C70;
static void __stdcall ledge_wrap(u32 solver, u32 ledge) { if (ledge_ok((u8 *)ledge)) g_ledge_ray(solver, ledge); }
static void ledge_patch(void) { u8 *p = (u8 *)0x2B867E;
    if (p[0] == 0xE8 && (u32)(p + 5) + *(s32 *)(p + 1) == 0x2B7C70) { *(s32 *)(p + 1) = (s32)((u32)ledge_wrap - 0x2B8683); out("Collision data guard: on\r\n"); } else out("Collision data guard: bytes differ\r\n"); }
