/* punch.h - direct connections between the players' PCs (Dec 13, v0.128; part of bflist.c, the relay helper).
 *
 * Why: the relay is a WebSocket (TCP). One lost packet holds back everything behind it until TCP sends it again (~200 ms+),
 * which was the 204 ms "longest" wait in every laggy match log; and every frame took the trip through Cloudflare.
 *
 * How (UDP hole punching):
 *   1. STUN: the helper asks public STUN servers (Cloudflare, Google) from its own UDP socket which address and port the
 *      internet sees ("public address"). Two servers giving the same port = an easy router (logged once: "hole punch: easy").
 *   2. Address swap: every 2 s, while connected to the relay, the helper sends an "announce" through the relay room as an
 *      Ethernet broadcast with its own ethertype 0x88B5: its console address (MAC), a random token, its public and home
 *      addresses. The room passes broadcasts to everyone (no worker change). Helpers keep these frames out of the game; an
 *      older helper passes them on and the game ignores a frame type it does not know.
 *   3. Punch: on an announce from another console, both helpers send PINGs to all of that player's addresses every 100 ms.
 *      Each router sees its own PC sending first and lets the replies in. A PONG back = both directions work = "up".
 *      Packets are accepted only with our token (learned only through the relay), so strangers cannot inject frames.
 *   4. Data: a frame from the game to a console whose direct path is up goes over UDP, with the previous 2 frames to that
 *      console riding along (spare copies: a lost packet is covered by the next one). Sequence numbers drop the duplicates.
 *      Everything else (broadcasts, consoles without a direct path) goes through the relay as before.
 *   5. Fallback: PINGs every 250 ms while up; nothing from that player for 1 s = down, frames go through the relay again and
 *      punching starts over. No direct path within 15 s = stay on the relay (retried after 30 s).
 * relay_log.txt gets the results but never an address (the logs are sent around). nodirect.txt next to the game = relay only. */
static u32 (WINAPI *p_connect)(u32, const SIN *, int); static int (WINAPI *p_getsockname)(u32, SIN *, int *); static int (WINAPI *p_closesocket)(u32);
static void *(WINAPI *p_gethostbyname)(const char *); static int (WINAPI *p_wsaerr)(void);
K32 DWORD WINAPI GetFileAttributesA(const char *);
#define HP_N 8
#define HP_HIST 2
#define HP_FMAX 1514
typedef struct { u8 mac[6], tok[8]; SIN cand[4]; u32 nc; SIN addr; int st;   /* st: 0 free, 1 punching, 2 up, 3 gave up */
    u32 t_ann, t_p0, t_ping, t_rx, t_up, t_fail, rtt, txseq, rxhi, seen[256], tx, rx, spare_used, ups;
    u32 hseq[HP_HIST]; u16 hlen[HP_HIST]; u8 hist[HP_HIST][HP_FMAX]; } HPeer;
static HPeer g_hp[HP_N]; static volatile u32 g_hpl; static u32 g_ps = 0xFFFFFFFF;   /* peers, their lock, the direct (punch) socket */
static u32 g_dtx, g_drx;   /* direct frames sent / given to the game (for the 30 s log line) */
static u8 g_tok[8], g_mymac[6]; static int g_mymac_ok, g_hp_off; static u32 g_hp_loss, g_hp_rnd;   /* g_hp_loss: test aid punchloss.txt (drop every packet with chance 1 in 8) */
static SIN g_pub, g_lan; static int g_pub_ok;   /* our public address (STUN) and home address, both network byte order */
static SIN g_stun[2]; static volatile int g_stun_ok[2]; static u32 g_stun_t, g_stun_port[2], g_stun_n, g_stun_told;
static void hl(void) { while (__sync_lock_test_and_set(&g_hpl, 1)) Sleep(0); } static void hu(void) { __sync_lock_release(&g_hpl); }
static void cpy(void *d, const void *s, u32 n) { u8 *a = (u8 *)d; const u8 *b = (const u8 *)s; while (n--) *a++ = *b++; }
static int same(const void *d, const void *s, u32 n) { const u8 *a = (const u8 *)d, *b = (const u8 *)s; while (n--) if (*a++ != *b++) return 0; return 1; }
static u32 hp_ms(void) { long long t, f; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&f); return (u32)((double)t * 1000.0 / (double)f); }
static void putmac(char **w, const u8 *m) { static const char hx[] = "0123456789abcdef"; for (int k = 3; k < 6; k++) { *(*w)++ = hx[m[k] >> 4]; *(*w)++ = hx[m[k] & 15]; if (k < 5) *(*w)++ = ':'; } }
static void hp_logp(const char *a, HPeer *p, const char *b, u32 v, const char *c) {   /* "direct connection to player ..:ab:cd up (round trip 23 ms)" */
    char t[160], *w = t; put(&w, a); putmac(&w, p->mac); put(&w, b); if (c) { putn(&w, v); put(&w, c); } *w = 0; logl(t); }

static u32 WINAPI hp_dns(void *unused) {   /* the STUN servers' addresses (a lookup can take seconds: not on the main loop) */
    (void)unused; static const char *const h[2] = {"stun.cloudflare.com", "stun.l.google.com"}; static const u16 pt[2] = {3478, 19302};
    for (int i = 0; i < 2; i++) { u8 *he = (u8 *)p_gethostbyname(h[i]); if (!he) continue; u8 **list = *(u8 ***)(he + 12); if (!list || !list[0]) continue;
        SIN a = {2, bswap16(pt[i]), *(u32 *)list[0]}; g_stun[i] = a; g_stun_ok[i] = 1; }
    return 0; }
static void hp_init(void) {
    if (GetFileAttributesA("punchloss.txt") != 0xFFFFFFFF) { g_hp_loss = 1; logl("TEST: punchloss.txt drops 1 in 8 direct packets"); }
    if (GetFileAttributesA("nodirect.txt") != 0xFFFFFFFF) { g_hp_off = 1; logl("direct connections off (nodirect.txt): relay only"); return; }
    void *ws2 = LoadLibraryA("ws2_32.dll");
    *(void **)&p_connect = GetProcAddress(ws2, "connect"); *(void **)&p_getsockname = GetProcAddress(ws2, "getsockname");
    *(void **)&p_closesocket = GetProcAddress(ws2, "closesocket"); *(void **)&p_gethostbyname = GetProcAddress(ws2, "gethostbyname"); *(void **)&p_wsaerr = GetProcAddress(ws2, "WSAGetLastError");
    if (!p_connect || !p_getsockname || !p_gethostbyname) { g_hp_off = 1; return; }
    u32 s = p_socket(2, 2, 17); SIN any = {2, 0, 0}; if (s == 0xFFFFFFFF || p_bind(s, &any, sizeof any)) { g_hp_off = 1; logl("direct connections: no UDP socket, relay only"); return; }
    { u32 one = 1; p_ioctlsocket(s, 0x8004667E, &one); }
    { int big = 1 << 20; static int (WINAPI *so)(u32, int, int, const void *, int); *(void **)&so = GetProcAddress(ws2, "setsockopt"); if (so) { so(s, 0xFFFF, 0x1002, &big, 4); so(s, 0xFFFF, 0x1001, &big, 4); } }
    g_ps = s; SIN me; int ml = sizeof me; p_getsockname(s, &me, &ml);
    {   /* our home address: the one Windows would use toward the internet (a connected UDP socket sends nothing) */
        u32 t = p_socket(2, 2, 17); SIN cf = {2, bswap16(53), 0x01010101}; SIN la; int ll = sizeof la;
        if (t != 0xFFFFFFFF) { if (!p_connect(t, &cf, sizeof cf) && !p_getsockname(t, &la, &ll)) { g_lan = la; g_lan.port = me.port; } if (p_closesocket) p_closesocket(t); } }
    long long q; QueryPerformanceCounter(&q); u32 x = (u32)q ^ (u32)(q >> 32) ^ GetTickCount() * 2654435761u;
    for (int k = 0; k < 8; k++) { x = x * 1664525u + 1013904223u; g_tok[k] = (u8)(x >> 24); }
    u32 tid; CreateThread(0, 0, hp_dns, 0, 0, &tid); }

static void hp_stun_send(u32 now) {   /* a Binding Request to each server; every 30 s (it also keeps the router's opening alive) */
    for (int i = 0; i < 2; i++) if (g_stun_ok[i]) { u8 r[20] = {0, 1, 0, 0, 0x21, 0x12, 0xA4, 0x42, 'B', 'F', 'S', (u8)i};
        for (int k = 12; k < 20; k++) r[k] = g_tok[k - 12]; p_sendto(g_ps, r, 20, 0, &g_stun[i], sizeof g_stun[i]); }
    g_stun_t = now | 1; }
static void hp_stun_answer(const u8 *b, int n) {
    if (n < 20 || b[0] != 1 || b[1] != 1 || b[8] != 'B' || b[9] != 'F' || b[10] != 'S' || b[11] > 1 || !same(b + 12, g_tok, 8)) return;
    int i = b[11];
    for (int o = 20; o + 4 <= n; ) { u32 ty = (u32)b[o] << 8 | b[o + 1], ln = (u32)b[o + 2] << 8 | b[o + 3];
        if ((ty == 0x20 || ty == 1) && ln >= 8 && o + 12 <= n && b[o + 5] == 1) {
            u16 port = (u16)((u32)b[o + 6] << 8 | b[o + 7]); u8 ip[4] = {b[o + 8], b[o + 9], b[o + 10], b[o + 11]};
            if (ty == 0x20) { port ^= 0x2112; ip[0] ^= 0x21; ip[1] ^= 0x12; ip[2] ^= 0xA4; ip[3] ^= 0x42; }
            g_pub.fam = 2; g_pub.port = bswap16(port); g_pub.addr = *(u32 *)ip; g_pub_ok = 1; g_stun_port[i] = port; g_stun_n |= 1u << i; break; }
        o += 4 + ((ln + 3) & ~3u); }
    if (!g_stun_told && g_stun_n == 3) { g_stun_told = 1;
        logl(g_stun_port[0] == g_stun_port[1] ? "hole punch: easy (the same public port from 2 STUN servers)" : "hole punch: hard (the router gives each server another port; may stay on the relay)"); } }

static HPeer *hp_find(const u8 *mac) { for (int i = 0; i < HP_N; i++) if (g_hp[i].st && same(g_hp[i].mac, mac, 6)) return &g_hp[i]; return 0; }
static void hp_addcand(HPeer *p, const SIN *a) {
    if (!a->addr || !a->port) return; for (u32 k = 0; k < p->nc; k++) if (p->cand[k].addr == a->addr && p->cand[k].port == a->port) return;
    if (p->nc < 4) p->cand[p->nc++] = *a; else p->cand[3] = *a; }
/* an announce from the relay: dst ff.., src MAC, 0x88B5, "BFHP", version 1, token[8], public ip port, home ip port (network order) */
static int hp_announce_in(const u8 *f, u32 n) {   /* 1 = it was one (keep it out of the game) */
    if (n < 14 || f[12] != 0x88 || f[13] != 0xB5) return 0;
    if (g_hp_off || n < 14 + 4 + 1 + 8 + 12 || f[14] != 'B' || f[15] != 'F' || f[16] != 'H' || f[17] != 'P' || f[18] != 1) return 1;
    if (g_mymac_ok && same(f + 6, g_mymac, 6)) return 1;
    u32 now = GetTickCount(); hl();
    HPeer *p = hp_find(f + 6);
    if (p && !same(p->tok, f + 19, 8)) { p->st = 0; p = 0; }   /* that player's helper started again */
    if (!p) { for (int i = 0; i < HP_N; i++) if (!g_hp[i].st) { p = &g_hp[i]; break; }
        if (p) { u8 *z = (u8 *)p; for (u32 k = 0; k < (u32)sizeof *p - sizeof p->hist; k++) z[k] = 0;
            cpy(p->mac, f + 6, 6); cpy(p->tok, f + 19, 8); p->st = 1; p->t_p0 = now; p->t_ping = now - 1000; } }
    if (p) { SIN a = {2, 0, 0}; a.addr = *(u32 *)(f + 27); a.port = *(u16 *)(f + 31); hp_addcand(p, &a);
        SIN l = {2, 0, 0}; l.addr = *(u32 *)(f + 33); l.port = *(u16 *)(f + 37); hp_addcand(p, &l); p->t_ann = now;
        if (p->st == 3 && (s32)(now - p->t_fail) > 30000) { p->st = 1; p->t_p0 = now; } }
    hu(); return 1; }
static void hp_announce_out(void *ws) {   /* (relay lock held by the caller) */
    if (!g_mymac_ok || g_hp_off) return;
    u8 f[40]; for (int k = 0; k < 6; k++) f[k] = 0xFF; cpy(f + 6, g_mymac, 6); f[12] = 0x88; f[13] = 0xB5; f[14] = 'B'; f[15] = 'F'; f[16] = 'H'; f[17] = 'P'; f[18] = 1;
    cpy(f + 19, g_tok, 8); SIN z = {2, 0, 0}; const SIN *pb = g_pub_ok ? &g_pub : &z;
    *(u32 *)(f + 27) = pb->addr; *(u16 *)(f + 31) = pb->port; *(u32 *)(f + 33) = g_lan.addr; *(u16 *)(f + 37) = g_lan.port; f[39] = 0;
    w_wsend(ws, 0, f, 40); }

/* direct packets: "BFHQ", type (1 ping, 2 pong, 3 data), from MAC[6], to token[8] (the receiver's), from token[8], then:
   ping / pong: time[4]; data: count[1], count x (seq[4], len[2], frame) - oldest first */
#define HQ 27
static void hp_head(u8 *b, int ty, HPeer *p) { b[0] = 'B'; b[1] = 'F'; b[2] = 'H'; b[3] = 'Q'; b[4] = (u8)ty; cpy(b + 5, g_mymac, 6); cpy(b + 11, p->tok, 8); cpy(b + 19, g_tok, 8); }
static void hp_ping(HPeer *p, const SIN *to, int ty, u32 t) { u8 b[HQ + 4]; hp_head(b, ty, p); *(u32 *)(b + HQ) = t; p_sendto(g_ps, b, HQ + 4, 0, to, sizeof *to); }
static int hp_send(const u8 *f, u32 n) {   /* a frame from the game: 1 = sent directly */
    if (g_hp_off || n < 14 || n > HP_FMAX || (f[0] & 1)) return 0;
    hl(); HPeer *p = hp_find(f); if (!p || p->st != 2) { hu(); return 0; }
    static u8 b[HQ + 1 + 3 * (6 + HP_FMAX)]; hp_head(b, 3, p); u32 o = HQ + 1, cnt = 0;
    for (int k = 0; k < HP_HIST; k++) { u32 j = (p->txseq + 1 + k) % HP_HIST; if (!p->hseq[j] || o + 6 + p->hlen[j] + 6 + n > 1400) continue;   /* the spare copies, oldest first, if they fit */
        *(u32 *)(b + o) = p->hseq[j]; *(u16 *)(b + o + 4) = p->hlen[j]; cpy(b + o + 6, p->hist[j], p->hlen[j]); o += 6 + p->hlen[j]; cnt++; }
    u32 sq = ++p->txseq; *(u32 *)(b + o) = sq; *(u16 *)(b + o + 4) = (u16)n; cpy(b + o + 6, f, n); o += 6 + n; cnt++; b[HQ] = (u8)cnt;
    { u32 j = sq % HP_HIST; p->hseq[j] = sq; p->hlen[j] = (u16)n; cpy(p->hist[j], f, n); }
    SIN to = p->addr; p->tx++; g_dtx++; hu();
    if (g_hp_loss) { g_hp_rnd = g_hp_rnd * 1664525u + 1013904223u; if ((g_hp_rnd >> 24) < 32) return 1; }
    p_sendto(g_ps, b, (int)o, 0, &to, sizeof to); return 1; }
static void hp_recv(u32 now) {   /* everything on the direct socket: STUN answers, pings, data */
    static u8 b[2048], o[2048];
    for (int k = 0; k < 128; k++) {
        SIN f; int fl = sizeof f; int n = p_recvfrom(g_ps, b, sizeof b, 0, &f, &fl);
        if (n < 0 && p_wsaerr && p_wsaerr() == 10054) continue;   /* (an ICMP "port unreachable" from a stale address: Windows reports it here) */
        if (n <= 0) break;
        if (n >= 20 && b[4] == 0x21 && b[5] == 0x12 && b[6] == 0xA4 && b[7] == 0x42) { hp_stun_answer(b, n); continue; }
        if (n < HQ || b[0] != 'B' || b[1] != 'F' || b[2] != 'H' || b[3] != 'Q' || !same(b + 11, g_tok, 8)) continue;
        hl(); HPeer *p = hp_find(b + 5); if (!p || !same(b + 19, p->tok, 8)) { hu(); continue; }
        int ty = b[4];
        if (ty == 1 && n >= HQ + 4) { hp_addcand(p, &f); hp_ping(p, &f, 2, *(u32 *)(b + HQ)); if (p->st == 2 && p->addr.addr == f.addr && p->addr.port == f.port) p->t_rx = now; }
        else if (ty == 2 && n >= HQ + 4) { u32 r = hp_ms() - *(u32 *)(b + HQ); p->rtt = r < 5000 ? r : p->rtt; p->t_rx = now;
            if (p->st != 2) { p->st = 2; p->addr = f; p->t_up = now; p->ups++; hu(); hp_logp("direct connection to player ", p, " up (round trip ", p->rtt, " ms)"); continue; } }
        else if (ty == 3 && n > HQ && p->st == 2) {
            p->t_rx = now; u32 cnt = b[HQ], at = HQ + 1;
            for (u32 e = 0; e < cnt && at + 6 <= (u32)n; e++) { u32 sq = *(u32 *)(b + at); u32 ln = *(u16 *)(b + at + 4); if (at + 6 + ln > (u32)n || ln < 14) break;
                int fresh = sq && p->seen[sq & 255] != sq && (s32)(p->rxhi - sq) < 200;
                if (fresh) { p->seen[sq & 255] = sq; if ((s32)(sq - p->rxhi) > 0) p->rxhi = sq; if (e + 1 < cnt) p->spare_used++; p->rx++;
                    *(u32 *)o = 0x324E4642; *(u32 *)(o + 4) = g_room; cpy(o + 8, b + at + 6, ln); p_sendto(g_sock, o, (int)ln + 8, 0, &g_loader, sizeof g_loader); g_drx++; }
                at += 6 + ln; } }
        hu(); } }
static void hp_tick(u32 now) {   /* punching, keep-alives, fallback */
    if (g_hp_off) return;
    if (!g_stun_t ? (g_stun_ok[0] || g_stun_ok[1]) : (s32)(now - g_stun_t) > 30000) hp_stun_send(now);
    if (g_stun_t && !g_stun_told && (s32)(now - g_stun_t) > 4000 && (g_stun_ok[0] || g_stun_ok[1])) { g_stun_told = 1;
        logl(g_stun_n ? "hole punch: only one STUN server answered (may work)" : "hole punch: no answer from the STUN servers (UDP blocked? staying on the relay)"); }
    char msg[4][160]; int nm = 0;
    hl(); u32 tms = hp_ms();
    for (int i = 0; i < HP_N; i++) { HPeer *p = &g_hp[i]; if (!p->st) continue;
        if (p->st != 2 && (s32)(now - p->t_ann) > 15000) { p->st = 0; continue; }   /* gone from the room */
        if (p->st == 1) {
            if ((s32)(now - p->t_p0) > 15000) { p->st = 3; p->t_fail = now; if (nm < 4) { char *w = msg[nm++]; put(&w, "direct connection to player "); putmac(&w, p->mac); put(&w, " not possible in 15 s: the relay carries the game (tried again in 30 s)"); *w = 0; } }
            else if ((s32)(now - p->t_ping) >= 100) { p->t_ping = now; for (u32 k = 0; k < p->nc; k++) hp_ping(p, &p->cand[k], 1, tms); } }
        else if (p->st == 2) {
            if ((s32)(now - p->t_rx) > 1000) { p->st = 1; p->t_p0 = now; p->t_ping = now - 1000;
                if (nm < 4) { char *w = msg[nm++]; put(&w, "direct connection to player "); putmac(&w, p->mac); put(&w, " lost after "); putn(&w, (now - p->t_up) / 1000); put(&w, " s: the relay carries the game, trying again"); *w = 0; } }
            else if ((s32)(now - p->t_ping) >= 250) { p->t_ping = now; hp_ping(p, &p->addr, 1, tms); } } }
    hu();
    for (int k = 0; k < nm; k++) logl(msg[k]); }
static u32 hp_best_rtt(void) { u32 r = 0; hl(); for (int i = 0; i < HP_N; i++) if (g_hp[i].st == 2 && (!r || g_hp[i].rtt > r)) r = g_hp[i].rtt ? g_hp[i].rtt : 1; hu(); return r; }   /* (the slowest direct player) */
static void hp_stats(char **w) {   /* for the 30 s line */
    u32 sp = 0, up = 0; hl(); for (int i = 0; i < HP_N; i++) { sp += g_hp[i].spare_used; if (g_hp[i].st == 2) up++; } hu();
    put(w, "; direct: sent "); putn(w, g_dtx); put(w, ", received "); putn(w, g_drx); put(w, ", saved by spare copies "); putn(w, sp); put(w, ", players direct "); putn(w, up); }
