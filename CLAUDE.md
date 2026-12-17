# Brute Force recomp: notes for Claude Code

Goal: run the original Xbox game Brute Force (owned by the user) natively on this Windows PC.
History, findings and milestones are in `README.md` (stage 3 = the PC loader, Milestones 72-77).

## The PC loader (`loader\`)
- `bflaunch.exe`: linked at 0x10000 so the Xbox address range is free. It allows only one copy at a time
  (a named mutex), deletes `stop_loader.txt`, swaps in `bfcore_new.dll` if present, then loads `bfcore.dll`.
- `bfcore.dll`: `bfcore.c` (XBE loading, fs: patches, exception handling, port I/O), `kernel.c` + `kernel2.c`
  (the 147 Xbox kernel imports, files, waits, timers, GPU register emulation), `gpu.c` (push-buffer reader, NOP
  interrupts, fences, frame handoff), `render.c` (software NV2A renderer + GPU-path command sender), `input.c`
  (XInput replacement), `dsound.c` (DirectSound replacement and mixer).
- `bfview.exe` (`bfview.c` + `bfgl.c`): the game window, started by the loader; draws with OpenGL from the command
  ring (or shows the software renderer's frames); keys go back through shared memory.
- The game's files come from `C:\Users\zackh\OneDrive\Desktop\iso\Brute Force (USA) (En,Fr,De,Es,It).xiso\` (D:).
  The Xbox hard disk is `loader\xbox_hdd\` (the older `loader\hdd\` is a stale cache and can be deleted).
- Run: `run_loader.bat`, log in `loader\bfloader.log` (status every 3 s, GPU stats every 5 s).
- Stop: close the game window, create `loader\stop_loader.txt`, or `taskkill /f /im bflaunch.exe`.
  It stops by itself after 10 minutes. Never start a second copy (six copies at once once crashed the PC).

## Building (freestanding, no Windows SDK)
Run `loader\build.bat` (it does the steps below with `C:\Program Files\LLVM\bin`; clang writes `.o` files, not `.obj`).
Needs LLVM (clang, lld-link, llvm-dlltool). Import libs come from the `.def` files:
```
llvm-dlltool -m i386 -d kernel32.def -l kernel32.lib -k   (same for ntdll, user32, gdi32, k32_launch)
set F=--target=i686-pc-windows-msvc -O1 -ffreestanding -fno-builtin -fno-stack-protector -mno-sse -Wno-incompatible-pointer-types -Wno-pointer-sign
clang %F% -c bfcore.c util.c kernel.c kernel2.c gpu.c
lld-link /dll /entry:DllMain /base:0x10000000 /nodefaultlib /out:bfcore.dll bfcore.obj util.obj kernel.obj kernel2.obj gpu.obj kernel32.lib ntdll.lib user32.lib gdi32.lib
clang %F% -c bflaunch.c
lld-link /subsystem:console /entry:start /base:0x10000 /fixed /dynamicbase:no /largeaddressaware /opt:noref /nodefaultlib /out:bflaunch.exe bflaunch.obj k32_launch.lib user32.lib
```

## Where it stands (Nov 5, 2026, Milestone 77)
- The game is drawn by the software renderer `render.c` (vertex programs, textures, combiners) and shown by
  `bfview.exe`, a separate window program fed through shared memory (a window inside the loader process made
  Windows freeze the process). `frame.bmp` in `loader\` is refreshed about every 5 s with the current picture.
- Input: `input.c` replaces the game's XInput functions (PC controller + keyboard via the viewer).
  `auto_press.txt` in `loader\` taps START+A every 4 s, for unattended tests (delete it afterwards).
- Milestone 79: the viewer draws with OpenGL (`bfgl.c`, protocol `bfgl.h`, shared memory + command ring); the
  tutorial mission runs at ~27 frames/s. `software.txt` in `loader\` forces the software renderer.
  The NOP software interrupts need the DPCs run at once and PFIFO CACHE1 status following the pending NOP (page 0x3000 trapped).
- Milestone 80: sound by HLE of DirectSound (`dsound.c`; output played by the viewer from the shared ring
  "BruteForcePCLoader_Audio"), Bink movies shown (CPU-written frame buffers presented from memory).
  `nosound.txt` disables sound. No music yet (the soundtrack is WMA).
- Milestone 81: vertex programs run on the GPU (VSH -> GLSL in bfgl.c; vertex arrays read from shared memory,
  cached per range). The mission now runs at ~50-90 game frames/s. `cpuvertex.txt` forces CPU vertex programs.
  Mipmaps are generated in the viewer.
- Milestone 82: fog in the viewer's fragment shader (0x2A4 enable, 0x29C mode, 0x9C0 params, oFog -> R3.a).
  A 9.5-minute mission run had no faults.
- Music: the game's real music is streamed from `data\sounds\<level>.xwb` through the dsound.c stream HLE (works
  since M80). `music\default.wma` is unused by the game; the viewer loops it through MCI only if `wmamusic.txt`
  exists (Milestones 83-84).
- Milestone 85: the game's clock: XAPI QueryPerformanceCounter (0x2F2986) and Bink's timer (0x377780) are bare
  rdtsc with an assumed 733 MHz; both are patched (input.c) to return the PC timer scaled to 733 MHz. Movies and
  splash were ~5x too fast before. The mixer has a soft limiter (Bink's 4 tracks clipped).
- Milestone 86: stutter fixed. Cause: the loader polling PC XInput with no controller connected; each check left
  every other loader thread suspended ~1.5 s. The controller is now polled by bfview.exe (ring pad[30..34]); never
  load XInput in the loader. What the window shows: the surface just drawn at each flip (0x130); for CPU-written
  screens (Bink) the candidate buffer whose memory changes (gpu_display_addr). Game CRTC writes are skipped when
  device +0x1B8 (present params +0x48) is set; don't patch that (menus flicker).
  Vblank on the performance counter (16,667 us). Opt-in: profile.txt, flipstall.txt, vsync.txt, canary.txt.
- Milestone 87: mouse (click to capture, F10 releases; left = fire, right = grenade; mouse_sens.txt), pixel-count
  reports (0x17C8/0x17CC/0x17D0 -> CMD_ZPASS -> GL occlusion query; report at physical offset; fixed false lens
  glare), F12 screenshots (shotN.bmp), game reboot -> restart_loader.txt -> run_loader.bat restarts.
  Aim notes in README (lock-on not yet removed).
- Milestone 88 (README has the details): direct mouse look (hook 0x11E570 -> mouse_apply; turn input +0x5F8,
  pitch via 0x11E7C0), aim assist off (0xC4E70/0xC4EC0 lock, 0x13389D friction/magnetism), Division camera built
  from the character in cam_after (camera node + game camera world transform [char+0x6B8]+0x214; follow update
  skipped; gamecamera.txt = original), sprint Left Shift (0x12CA48 scales desired velocity), right click = aim,
  middle/Q = grenade. Pixel counts min 1, full vertex-range hashing, vsync on.
- Testing with the user: run, they report; never start a second loader. The tutorial pop-ups and auto_press START
  presses disturb automated turn tests.
- Milestone 89 (README has details): character shadow map = PROJECT3D on a depth texture (0x2E), sampled with sampler2DShadow;
  NV2A compares stored OP r (reverse of GL, so the func is swapped), bias toward lit 0.003 (no polygon offset from the game).
  Glow haze: the glow threshold is the scene's STENCIL, read as an R8G8B8A8 texture at the depth buffer's address;
  dep_color copies stencil -> alpha of a colour texture each frame. Border colour, shared depth buffers, cube maps also done.
  Live A/B switches (read every second): shadowmode.txt, glowmode.txt, glowlog.txt.
- Milestone 90: player shots (hitscan 0x2317E0 -> ray 0x230860, hooked at 0x231868) are re-aimed from the muzzle at the
  world point under the fixed reticle (viewer depth at 320,190 -> pad[50]; unprojected with VP constants slots 10-13).
  Spread: disk 18 px hip, 1.2 px aiming. Reticle quad scaled in the viewer by pad[54] (1.25 hip -> 0.8 aim). Aiming moves at 0.6.
  The shooter of a weapon: [[[weapon+0x1B0]+8]+0x1D4] (NOT weapon+8, which every character shares - that re-aimed the AI's
  shots). noaimfix.txt turns it off. bf.dis offset = VA - 0x10000.
- Milestone 92: the game's follow camera update (0x702A0) always runs now (skipping it froze the health bar); cam_after
  overrides the camera after it. camskip2.txt / noblockwrite.txt are A/B switches.
- Milestone 91: the game camera's world transform is [[camera+0x50]+0x5C] (+0x14 rotation, +0x38 eye) - NOT
  [char+0x6B8]+0x214 (that only worked by heap adjacency for the first character; after a death it crashed or hid the world).
  Written only if it holds a rotation; the follow update runs 1.5 s after a target change. Loader probes must check
  memory with readable() (VirtualQuery) - a fault in our own code kills the process. The new squad member being invisible for
  a few seconds is the game's own behaviour.
- Milestone 93 (weapon poses): no gun-up motion exists; MT_DASH (8) is already the run; requesting a motion every frame
  freezes the animation. Poses are done on the skin palette: hook 0x95460 (bones, index, count); bone records 72 bytes
  (+4 part, joint pos at part+0x38; +8 skin 3x4 world). Player skeleton #f18f3616 (29 R UpperArm, 52 R Forearm, 57 R Hand,
  L = R-1). Rifle = weapon+0x6C part (+0x14 rot, +0x38 pos); barrel = its local Z (signed palm -> origin). Sprint pose done
  (README). The aim pose is switched OFF at the user's request (aimpose_on.txt re-enables it). Test aids: forcepose.txt,
  forceaim.txt, camorbit.txt. The 30-minute safety stop is opt-in (timelimit.txt).
- Milestone 94 (unfinished): camera collision via the world raycast 0xDDD10 (README has the arguments and filters); the
  camera ray never hits the walls yet, so it is off unless camcollide.txt exists.
- Milestone 95 (README has details): the user's Razorback replaces the MK-ASLT: 30 rounds / 625 rpm (razor_patch, type +0xE4/+0xCC),
  razorback.stl drawn instead of its mesh with razorback_tex.raw (side projection), name in the xbox_hdd string tables (.orig backups),
  shot/reload sounds from razor_shots.wav / razor_reload.wav (dsound.c, by ADPCM region). Off switches: norazorback.txt, norazortex.txt,
  norazorsound.txt. Left hand pinned to the gun by IK; the body heading follows the aim via a hook at 0x11D7F7 (+0x4A0 target,
  +0x5FC rate; bodylag.txt = original); mouse turn cap 60 rad/s. Launch bflaunch.exe directly (Start-Process on run_loader.bat silently did nothing); check the process is up.
- Milestone 96 (README has details): KEY BINDINGS in the pause menu. tools\xmbedit.py edits .xmb files token by token (blocks of
  at most ~3,900 words or the game crashes); tools\kbmenu_patch.py adds the button and screen (English; *.kb_orig = originals).
  Top menu = [[0x469b58]+8]->vfunc 0x78, list sentinel +8, node +8 = menu, name hash at +0x24. Bindings in loader\keybinds.txt
  (Esc = START, V = B; wheel = keys 0x0E/0x0F). Shotguns keep hip spread when aiming.
- Milestone 97 (README has details):
  - **Online:** System Link over UDP (`net.c`, emulated NVNET chip; `netplay.txt` = `host` / `join addr`). Hosting is tested; joining from a 2nd PC is not yet.
  - **Window:** full screen by default (F11 toggles, `windowed.txt`).
  - **Download:** `dist\make_dist.ps1` -> BruteForceRecomp.zip. It holds an installer plus patches (`tools\make_patches.py` after editing game files); never put xbox_hdd in it.
    Dec 1: patch.c applies an updated patch to the kept `<file>.orig` when the file is an older patched version (before, it was
    left alone, so menu fixes never reached existing players). Same day: KEY BINDINGS panel 30 px taller, Accept hint y 332 -> 362
    (kbmenu_patch.py; it sat over the last list lines).
- Milestone 100 (online relay): PLAY ONLINE needs no setup. Every loader runs net.c's BFN2 "online" mode against bflist.exe
  ("relay" mode) on 127.0.0.1:<port-1>; the helper carries the frames over a WebSocket to the worker's Durable Object relay
  rooms (dist\matchlist, wss://brute-force-list...workers.dev/relay?room=R, a MAC-learning switch). On by default from
  server.txt; old "list" lines mean the relay; "offline" in netplay.txt turns it off; "password" = private room.
  Deploy the worker: `npx wrangler@4 deploy` in dist\matchlist. relay_log.txt = helper connects/disconnects.
  On a friend's PC the WebSocket upgrade got no answer and the helper (no receive limit) hung forever: the handshake now has
  10 s limits, each failure is logged with its step and Windows error, the session uses the system proxy (WinHttpOpen 4),
  and a quiet connected room (receive timeout 12002) is not treated as lost. relay_log.txt starts with the helper's version
  ("relay helper started (version ...)"), a watchdog logs a step still waiting after 15 s / 60 s, a busy port is logged.
  The installer closes bflist/bfview/bfserver running from the install folder before copying (an old hung helper kept
  bflist.exe locked, so updates silently failed) and stops with a message if a file can't be replaced.
  THE real cause on the friend's PC: 41 days of uptime. GetTickCount above 2^31 (24.8 days) makes (int)(now - 0) negative;
  the helper's "time to connect" (tryat = 0) was never true. Never compare ticks signed against a value that may be 0: start
  timers at GetTickCount() or test for 0 first (fixed in bflist.c, net.c is_hosting, dsound.c g_rz_mute).
  After that fix the friend's helper said "relay connected" but none of its frames reached the room. Round-trip test: the
  worker answers a 4-byte "PING" with "PONG"; relay_log.txt says "relay round trip ok (N ms)" or "FAILED: no answer in 6 s";
  "relay data: sent N, received M (send errors)" every 30 s. To test the room from here: a .NET ClientWebSocket on
  wss://.../relay?room=0 hears every broadcast (my game's "received" count went up from test frames).
- Milestone 104: THE online bug: every System Link frame was all zeros. The game's NIC buffers live outside the 64 MB pool
  (e.g. 0x00B84E2E, from NtAllocateVirtualMemory); MmGetPhysicalAddress returns such addresses unchanged and net.c read
  0x80000000 + address (zeros) and wrote received frames there. kernel.c now remembers the pages it handed out unchanged
  (phys_is_direct) and net.c PHYS() uses them directly. [frame] log lines show the first 24 frames sent/dropped.
  Live room view: https://brute-force-list.zacharyhill1234.workers.dev/stats?room=0 (connections, frames, last frame bytes;
  room objects keep their code until everyone disconnects - ROOM_PREFIX in worker.js gives fresh rooms).
  Original (unpatched) default.xbe: the start-up disc authentication is skipped in memory (jge -> jmp at 0x2F8257).
  The in-game widescreen widening is off by default (wide.txt): it made the view pull back further after each sprint.
- Milestone 106 (online joining, untested with 2 PCs): nothing answered the consoles' DHCP, so they had no IP and the match
  reply carried address 0.0.0.0 (the joiner ignored it). net.c local_answer answers DHCP (10.<MAC bytes 3-5>, mask 255.0.0.0,
  server/gateway 10.0.0.1 = MAC 02:42:46:00:00:01, ARP for it answered too) on the PC itself; noaddr.txt = off. Verified: the host's
  reply now carries its 10.x address (a stand-in joiner replaying a real search over a .NET WebSocket into room 0).
- Performance panel (F3 in the game window; perf.txt = shown at start): bfgl.c perf_present/perf_render/perf_draw (GDI text into a DIB,
  drawn top-left in present_tex), log perf_log.csv (one line per second while shown). Loader numbers in RING pad[84..93] from gpu.c
  perf_sample (game flips/s, slowest flip, CPU via GetProcessTimes/GetSystemTimes, net_stats); relay ping = bflist.exe PING every 2 s ->
  "BFNP" report to net.c. Screen capture of the full-screen window comes out black; ask the user to look.
- Performance (Nov 17): busy scenes were 27-37 fps. Causes found with the panel + perf_profile.txt (viewer ms/s per command type, GPU ms/s
  from sampled GL_TIME_ELAPSED queries) and live switches: (1) the camera probe switched render targets twice per draw -> now recorded
  during the frame and replayed in one batch at the flip (bfgl.c probe_draw/probe_replay; probeevery.txt = groups); (2) render.c sent
  the full 8 KB register block before every draw (~370 MB/s) -> gpu.c tracks changed registers, render.c sends CMD_STATE_DELTA pairs
  (fullstate.txt = old way); (3) plain vsync halved late frames to 30 -> adaptive vsync (-1; fullvsync.txt = plain). Now ~60 in busy
  scenes. Left: waits on pixel counts (zq_poll; zlag.txt = one frame late, once flickered objects) and the reticle depth read.
  Then: plain vsync again (tearing with adaptive; adaptivevsync.txt / novsyncpresent.txt, read every second); specialised pixel
  shaders (bfgl.c spec_prog/fs_spec: per vertex program + combiner setup, stages written out with literal register numbers - const
  arrays + loop were SLOWER; nospecfs.txt = the general g_fs; spec_fs_sample.txt = one generated source). GPU fill was the limit
  (resscale.txt 1 test). With NVIDIA Control Panel triple buffering on for bfview.exe, busy scenes hold 60.
  No driver setting needed now: the full-screen window is 1 px taller than the monitor (bfview.c set_full; exactfull.txt = exact),
  which keeps Windows compositing it (an exact-size window got independent flip and tore), and the viewer presents without waiting
  (swap interval 0); the compositor shows the newest frame each refresh = triple buffering on any card. plainvsync.txt = interval 1.
- Missing terrain (Nov 19): the game sends a terrain section only if its visibility test (pixel count of an 18-vertex triangle-strip
  box, prim 6) counts enough; ours were 0 or too few, so ground appeared only when walked up to (also in older versions). bfgl.c
  zrep_write: 18-vertex strip tests report 50000 (realquads.txt = real counts); 4-vertex quads (probably the sun glare) stay real -
  glare not yet checked on a day level. Found with frame_capture.txt (capframe.txt: every draw of one frame + any-samples query)
  and fixedreports.txt. Ruled out: speed fixes, camera, probe, depth clamp/range, drawing rules (dbg.txt letters), disc streaming.
  With the whole map drawn, per-frame vertex hashing and CMP unpacking cost ~400 ms/s: CMP normals now cached per source range
  (cmp_get; oldcmp.txt), faster 64-bit hash (oldhash.txt), and ranges unchanged for 30 checks are re-hashed every 8th frame
  (staggered; hashall.txt = every frame). Busy spots ~55 fps; left: waits on pixel counts (~140 ms/s) and the probe readback.
- Prompts and interact (Nov 19): HUD messages ("Y switch to ...") use a 2nd icon sheet 256x512 hash 0x255B36DC (4 A/B/X/Y sets, found
  by colour in texdump\); bfgl.c keysheet2_build puts key caps on them (g_cells2). Interact is its own action KB_INTERACT (22nd line
  of keybinds.txt, default E): X icons show it. input.c: Reload presses X with the reticle object hidden (always reloads), Interact
  presses X only when an object that is not a character is under the reticle (g_rt from aim_reticle_keep). E/R not yet tested.
- Waits/ping (Nov 19): terrain box reports are written at once in do_zpass (no GPU wait); the probe reads its PBO two cycles later
  (3 PBOs). bflist.c times the panel ping with QPC (version 2026-11-19a): 42-58 ms, but TCP connect to the nearest edge (PDX) is
  ~45 ms itself, so the relay adds little; player-to-player = both pings. Lower needs direct connections (hole punching).
- Specials and shots (Nov 20): special energy = player char +0x490 (float, 100 full), draining while a special is on (special_on:
  dropped within 1.5 s). During it lock-on/reticle targets pass, shots are not re-aimed (the game aims at the lock), and the camera
  centres (goal shoulder 0) so the game's target box (placed from its camera) lines up. nospeciallock.txt / nospecialcenter.txt = off.
  Bullet trail (0x2212E0) reads the weapon's stored direction +0x25C+barrel*12: aim_fix writes the re-aimed direction there too
  (notracerfix.txt). Freeze guard: D3D push-buffer wait 0x371DFB on device+0x196C released after 0.5 s if the GPU is idle ([unstuck]).
  Correction: special centring is now opt-in (specialcenter.txt, it shook); the special's shots aim at the locked character
  (targeting object g_rt +0x5D0, chest = position y + 0.35). Scope (zoom = player +0x7A8 non-zero): cam_build keeps the game's
  own scope camera and aim_fix leaves the shot to the game (our shoulder camera was 4.4 m behind the gun: shots low-left);
  ourscope.txt = old behaviour. Shader slots 10-13 are NOT the scope's view-projection.
- Performance (Nov 21): a busy mission ran ~42 fps with the viewer ~16% busy and the GPU ~25%: the GAME thread was the limit,
  ~88% "in Windows" (profile.txt profiler, kernel.c; it now also prints Ke waits, sleeps, and the loader function the game thread
  entered Windows from). Cause: input.c readable() did a VirtualQuery per call, thousands per frame (pose / weapon / aim code) -
  now cached per 4 KB page for 1 s (uncachedread.txt = old). Also: D3D's write-combine flush 0x372180 (3 trapped register accesses
  per call) patched to sfence; ret (wcflushtrap.txt = original); switch files in input.c go through fattr_cached (1 s). Remaining
  traps ~10k/s, all in D3D's interrupt routine 0x3777xx-0x377Cxx on the ticker ([traps] line every 10 s, kernel2.c mmio_fault).
  Rule: never call Windows per object per frame from hooks - cache it.
- Specials (Nov 21): skipping camera collision during every special made ALL specials shake (found by A/B against the published
  build + specialcollide.txt) - collision is skipped only in lock_mode. The Flint lock-on package (target pass-through, steering,
  smoothing, swipe, shot steering, sprint ban) is OFF by default (flintlock.txt = on) because it leaked into other specials
  (Tex's Berserker also makes the type-16 targeting object). lock_mode learns per character type (c+0xC) whether a special
  really locks (+0x5D0 character). The Flint package now = targets pass + shot steering (hit ray) + swipe + sprint ban; the
  mouse lock-out / steering (locksteer.txt), lock smoothing (locksmooth.txt) and collision-off (specialnocollide.txt) are opt-in.
- Flint lock, final (Nov 21, user: "feels right"): lock_mode (flintlock.txt, learned per character type) -> input.c lock_target():
  the nearest valid character (alive: health +0x54 != 0; within 45 m; in front ~70 deg) from the game's candidates (aim_is_character)
  + its pick (+0x5D0), once the mouse has been still 0.4 s; any mouse movement (> 3 px) releases it. While locked the camera turns
  to the target (cam_build lock camera, nolockcam.txt), Flint follows it (pend 0.6), shots aim at the body's middle (body_center:
  mean of the part objects, 0x80 apart, [+0x3F8] = part 56) and the hit ray is steered there (bray_wrap). NEVER write the game's
  +0x5D0 (froze it). Re-running the hit ray within one shot crashed the game. The cover test (coverunlock.txt) is off; its RING
  slots are pad[96..107] (pad[64..79] = the camera probe matrix - overwriting it broke collision). oldlock.txt = hard lock + swipes.

- Performance (Nov 23, Return to Osiris): busy spots (1,500-3,500 draws/frame) had bfview 97-100% busy at 36-47 fps while the GPU was
  ~55%. Fixed in bfgl.c: (1) index + immediate-vertex uploads go into 8 MB streaming rings (sring_put, glBufferSubData) instead of a
  glBufferData per draw (~4 us -> ~0.3 us; oldupload.txt = old); (2) probe_replay sets only attribute state that changed (255 -> ~95
  ms/s; oldprobereplay.txt); (3) the flip no longer waits for this frame's pixel counts: zq_poll_prev forces only earlier frames'
  reports, so counts are exactly one frame late (wait 390 -> 0 ms/s; zsameframe.txt = old wait, zlag.txt still = drifting).
  Result: 90 s at 60.0 fps, average worst frame 19 ms (was ~41), no frame over 100 ms, viewer ~22%.
  FAILED: one uniform buffer for the 192 vertex constants with per-draw glBufferSubData -> driver stalls, 200-1,000 ms hitches; kept
  opt-in only (constbuffer.txt). A ring of snapshots + glBindBufferRange would be the way if constants matter again.
  hitch_log.txt: every viewer command or gap over 25 ms (secs, cmd/gap, type, ms, frame, spec programs, vertex programs built).
  Later the same day, the HEAVIEST part of Return to Osiris (2,200-3,800 draws/frame) still ran 44-50 fps (low ~38). Findings:
  the probe step ("probe+menu", ~450 ms/s) is a WAIT, not work: replay ~0.4 ms/frame, the time sits in the first call that blocks
  (glReadPixels) - the driver throttling. Proven NOT the limit: GPU fill (resscale 1 = no gain), probe redraws (probeevery 3 = no
  gain), constants (constring.txt ring = no gain), depth-read format (probedepth32.txt / probecolor.txt = no gain). nvidia-smi:
  GPU 15-64% while bfview jumps from ~28% busy at 870 draws to ~96% at 1,540 - a cliff, so the driver blocks once a frame holds
  that many small draws. Next idea: fewer GL draw calls (merge consecutive draws sharing program/state/buffers, or multi-draw).
  Automatic probe groups (by replay time, > 2.5 ms) stay in but rarely trigger; probe stats in the perf_profile.txt line.
  MISSED SHOTS (Nov 23, fixed, user: "hitting now"): during a special with no real lock, aim_fix's special path scanned the type-16
  targeting object for "the locked character" and took the first character field - the player's own squad-mate (log: target 5.4 m,
  36 degrees off). Now the special path runs only with a real lock (lock_target() / locked_now(), or one within 1 s); otherwise the
  normal crosshair aim. Correction (that also cut FLINT's lock aim, which found her locked enemy by that scan): the scan is back but
  accepts only characters the game offered as lock-on candidates (g_cand, i.e. enemies; nolockscan.txt / lockscanall.txt), no target
  -> the game's aim (Flint hits through it; specialcrosshair.txt = crosshair); the real-lock-only gate is opt-in (realspecialaim.txt).
  FRAME CAP: it lived only in mouse_apply, which the game sometimes does not call (game ran 86-150 frames/s). Now ONLY in cam_after
  (player camera, once per frame in every state) as a time limit, frame_limit(): one frame per 16.67 ms, a late frame never waits, Sleep(0)
  only. Mistakes on the way: a vblank wait halved busy scenes; Sleep(1) slept 15.6 ms; caps in both hooks waited twice (game 42-44).
  vblankcap.txt = vblank wait; nofpscap.txt / nocapbackup.txt = off; [cap] log line every 5 s.
  FLINT FOLLOW-UP SHOTS (Nov 28, fixed, user: "hitting now"): aim_fix runs once per burst; the burst's later shots only pass the hit ray
  (bray_wrap / bray2_wrap), which steered them at g_zT captured for the first shot - moving enemies had left it (log [lockray]: follow-ups
  hit scenery 20-58 m away). zt_refresh() re-aims each steered ray at the locked character's current body_center (g_zT_char, up to 1 s,
  while alive; not when scoped). stalelock.txt = old. A/B against the Nov 21 code (git 96519ba input.c) missed the same way, so it was
  not caused by the Nov 23 changes. Special-shot log lines ([specialshot], [lockshot], [lockray]) now go up to 3,000 per run.
  FLINT'S LOCK, REAL ENEMY LIST (Dec 2, user: "both fixed"): log of a missing session: 94 of 94 special shots had no target. The "targeting
  object +0x5D0" is really the second pistol's own target (weapon +0x360, set by 0x22DC60 at the trigger, cleared on release), the g_cand list was
  empty, and any mouse movement dropped the lock for 0.4 s. Now en_scan() reads the game's own data, as its turret code 0x229AE0 does: world
  (character +8) lists +0x68 / +0x74 (next at +0, object +0xC), dead = +0x70 bit 0, alignment = vfunc 0x9C of the part at +0x1B4, enemy = byte table
  0x3FFD80[theirs * 10 + ours], line of sight = visibility records (world +0x1F8: +4..+8, 0x1C each, pair +8 / +0x10, flag +0x14 bit 0). shot_target()
  picks per shot, whatever the mouse does: the camera lock, else the visible enemy nearest the crosshair, the last one keeping a 10 degree head start.
  The camera lock keeps its mouse rule but uses the same list. A learned lock-on character no longer needs a fresh type-16 object. Log: [enemies],
  [lockray]. oldenemies.txt = the old way.
  Same day, second round (user: "most hit but the camera is a bit shaky", "other characters are getting the aim bot"): (1) lock_mode now asks the game
  whose special it is: character type (+0xC) +0x324 = combat skill, 2 = CSKILL_FLINT (enum 0x3BD810, factory 0x12E590); the learning is gone
  (oldskill.txt = old). (2) The shake was a sawtooth: the lock camera swung up to 0.29 rad off Flint (who did not follow), the lock dropped for a
  frame, the view snapped back. Now short drops are bridged 0.3 s (nolockhold.txt), the turn is a critically damped spring, and at the lock's end the
  camera keeps its direction while Flint turns to it (g_hand_on; nohandover.txt). Log: [lockdrop], [lockgap]. (3) Rays are steered / logged only when
  weapon_owner() is the player (squad-mates within 3 m were steered). [lockray] misses print the target's distance, aim point offset and speed.
  HD MOVIES (Nov 28, user: "looks good"): all 40 Bink movies are 640x480 (the mission-start "flyover" M05_CS1 is one: a frame capture
  showed no GPU draws). tools\hdmovies.py: ffmpeg decode -> Real-ESRGAN x4 (tools
ealesrgan, downloaded; x4plus 1.7 s/frame + animevideov3
  0.2 s/frame) -> 50/50 average (the user's pick: x4plus alone sharpens the source's stair-steps) -> 1920x1440 -> h264_nvenc ->
  loader\hdmovies\<name>.mp4 (git-ignored, never distributed; resumable; ~21 min and 25 MB for M05_CS1, ~31 h for all 59,903 frames).
  Playback: kernel2.c puts each opened .bik's name in RING pad[109..119] and bumps pad[108]; bfgl.c hd_movie_frame (from present_memory)
  runs a worker thread (Media Foundation loaded at run time, NV12 into 4 slots), the viewer uploads Y/UV and converts on the GPU. Clock =
  first new picture of the game's movie, minus the sound's latency (shared ring fill + 80 ms output + 30 ms; hdavsync.txt ms adds).
  A warm-up thread decodes one frame at boot (the first open took ~2 s). Lessons: decoding on the viewer thread stalled the game (choppy,
  no sound); the "movie stopped" gap must be measured from the end of a call; only menu* movies loop. hd_log.txt; nohdmovies.txt = off.
  Movies still use the bicubic present path (oldmovie.txt = bilinear) when no HD file exists.
  Dec 1 (user: "looks right"): briefings ran ~2.75 s behind their sound (the game draws no movie frame while loading; its Bink skips
  ahead to the sound). Now the HD time = the game's own Bink frame: its BINK struct (640, 480, Frames, FrameNum, LastFrameNum, 2997,
  100) is found in Xbox memory, the match whose FrameNum moves (log "Bink frame counter found"; oldhdclock.txt = clock only). Over
  1.5 s behind, the worker seeks (IMFSourceReader::SetCurrentPosition, vtable 8) and skips past frames; until within 0.2 s the
  game's own frame shows (decoding every missed frame looked like fast-forward). hdavsync.txt is 0 again.
  PROJECTILE HIT MARKERS (Nov 28, user: "working now"): energy weapons fire projectiles (Milestone 7), never the bullet rays. Hits go
  through Projectile_RecordHit (0x224320, stdcall 6: projectile, physics body; body +0x9C -> {kind 0/1, object}); its 5 call sites go to
  rhit_wrap. Projectile +0x44 is a handle, NOT the shooter, and no field holds one, so the player's projectiles are tracked: palloc_wrap on
  ProjectileManager_Alloc (0x2250B0, calls 0x22BAD5 / 0x22BFD3) notes each record, pspawn_wrap on Weapon_SpawnProjectile (0x22BAC0,
  call 0x22F1F5; args weapon+0xC, bullet data, weapon) keeps it when weapon_owner() is the player. hit_note takes g_hn_shooter.
  noprojhit.txt = off; [projspawn] / [projhit] log lines.
  TEX'S SPECIAL (Nov 28, user: "stays down"): (1) lock_mode treated any unknown special as a lock-on one for its first 3 s (longer with no
  enemies offered), so Tex got no sprint (lock_mode bans it) and the lock handling; now a special counts as lock-on only once the game's
  targeting object holds a locked character at +0x5D0 (oldlocklearn.txt = old). (2) The sprint pose is off during a special: active =
  energy below its 4 s maximum (sampled every 62 ms in cam_build) or special_steady; the drop-based check flickered between Tex's drain
  steps and the right hand kept rising. Sprint speed stays. sprintposespecial.txt = pose during specials.
  Infinite special energy was brought back and removed again the same day at the user's request: refilling during a special kept it
  on for ever (shots went to the special's lock / the game's aim, half missed); refilling only after it ended still left specials missing.
  Batching survey (perf_profile.txt "batch:" line, batch_regs.txt = most-changed registers): the registers changed between draws are
  mostly NOT state - 0x0B80-0x0BA8 (constant upload window), 0x1800 (indices), 0x1880/0x18C8 (inline vertex data), 0x1720-0x1744
  (vertex addresses). Ignoring those, ~26-32% of indexed draws differ from the previous one only in constants/indices ("clean") and
  another ~10-20% also in vertex addresses. So at most ~45% could merge, and only with per-draw constants indexed in the shader
  (multi-draw + gl_DrawID or similar) - a large renderer change. newstateok.txt (live) skips apply_state for those registers: pictures
  match, but no measurable gain (setup ~1.3 us/draw either way), so it is opt-in.
- Frame cap (Nov 21): after the readable() fix the game ran ~170 frames/s on a 60 Hz screen (choppy, skipping turns). input.c
  mouse_apply waits for the next vblank (g_vblanks follows the monitor; max 20 ms) - one game frame per refresh as on the Xbox.
  nofpscap.txt = uncapped. (The earlier "Tex runs 4 updates per frame" was this.)
- Zoom, final design (Nov 20): OUR camera does the scope (gamescope.txt = the game's scope camera, which popped/slid).
  Eye eases to the scope eye (g_sc_off: right 0, up 0.444, forward -0.485 from Flint's position); on zoom-in the pitch
  (g_view_pitch) and the camera's own yaw (g_cam_yaw + g_yaw_off) ease onto the point that was under the hip reticle
  (reticle_world, depth at 320,190); zoom-out eases back. Flint turns after the camera at 0.35 x the gap per frame (pend,
  sign g_turn_sgn learnt from hip mouse turns) - a full-gap turn overshot and swung her (jitter). The hit is the hitscan
  0x230860 -> 0x230040 (bray_wrap): origin ~0.5 m ahead of the eye, direction = Flint's facing, *a5 = range; zoomed shots
  steer its direction at the crosshair line 100 m out, and the trail (stored dir, drawn from the gun) is pointed at the
  ray's end point after the call. A moved projectile start (pos) is ignored by the game. Depth under the crosshair is
  noisy while zoomed (near/far swings): not used for zoomed aim. Sprint is off during a special (it shook the lock view);
  the lock (lock_char) is held through gaps < 0.5 s and uses a 2.2 s special window.
- Milestone 101 (hit marker): hitmarker.wav (from the user's clip) plays when the player's shot hits a character. Hook on the
  bullet ray call 0x2309ED (0x230040, stdcall 6 args; result arg4: +0x34 = SHOOTER, +0x44 = object hit; a character when
  [[obj+0xC]+4] == 3; alive when health, a float at character +0x54, is above 0) and on the pass-through path 0x2309CB
  (0x230400). The red X (hitmarker_img.raw, 96x96 RGBA) is drawn by bfgl.c present_tex from RING pad[56] (pad is now 64
  words). nohitsound.txt / nohitmark.txt = off. Game objects live at
  0x80000000+: never range-test game pointers with < 0x7FFE0000 (that hid every hit).
- Milestone 102 (camera collision, works): the viewer measures it. input.c cam_probe_send puts a probe matrix in RING
  pad[60..79] (pivot -> wanted eye, 10 degrees, near 0.7); every game vertex shader has a probe mode (u_pr/u_pon) that takes
  (gl_x w, gl_y w, w, 1) back to the world and into the probe; bfgl.c probe_draw redraws solid 3D draws (depth test + writes,
  no blend, 640x480 target) into a 16x16 depth FBO with culling off; probe_flip reads it back via PBOs -> pad[80] distance,
  pad[81] counter; cam_collide stops the camera 0.3 m in front (in at once, out over ~1/3 s). nocamcollide.txt = off.
  (The world raycast 0xDDD10 never hit walls from the camera: Milestone 94 is superseded.)
- MOUSE SENSITIVITY in the pause menu (Dec 2, user asked for 3 sliders; keys, dragging, saving and Back checked on screen): LOOK, AIM (right
  button), SCOPE, 1-100 each on one scale (50 = 0.003 rad/px), loader\mouse_speed.txt (replaces mouse_sens.txt / scopesens.txt, which are
  only read when it is missing). kbmenu_patch.py adds the button and screen MS_MENU (labels); input.c ms_screen runs it; bfgl.c ms_draw /
  gl_ms_mouse draw and drag the sliders; RING pad[120..125]. Menu pictures have a fixed size: bfgl.c pause_panel makes the pause menu's
  panel 50 px taller for its 7 entries. After kbmenu_patch.py: copy string-table-en.xmb over .ol_orig, online_strings.py, make_patches.py.
  No mouse arrow in the pause menu (Dec 2, user: "good"): RING pad[126] = pause menu open anywhere in the menu list; bfview.c keeps the mouse
  captured there (buttons and movement dropped) and frees it only while the sensitivity screen is open.
  Missions without chapters (Dec 3): the game hides RESTART CHAPTER and moves AIMING and QUIT up (0xF7420), which put QUIT above our entries
  while the keys reach it last ("skips over quit"); input.c pause_order puts KEY BINDINGS, MOUSE SENSITIVITY, QUIT below AIMING.
- Dec 3: no DEMOS on the title screen (user). The game hides that button itself when demos.xbe is missing; input_patch removes the jne at 0xF8A88 so it always does (all languages, no menu file change).
- Dec 3 (online: "No online games currently available" although every answer arrived): the searching game's list filter (0xF18F0) compares the
  host's region, 4 bits in the match answer (+0x220 bits 4-7), with its own XGetGameRegion (0x2F5C41, kept at 0x3BC934). The loader gave region
  0x10000 (real North America = 1), so 0 was sent and never matched. kernel.c ExQueryNonVolatileSetting 0x104 = 1 now. Both players need the fix.
  Tested with a stand-in host (a script in a private relay room: the recorded 714-byte answer with the search's session id + time copied in, signed
  HMAC-SHA1(key, nonce nonce type payload), first 10 bytes): the match lists, and Select sends the XNet key exchange (298 bytes). The join
  with 2 real PCs worked on Dec 3 (v0.106, ~12 s in M05, then both back in the menu; why it ended: most likely out of step, see the third match and lockstep below). Network objects: game net = [0x46995C] (+0x24 count, +0x28 found sessions), handler 0x1EF990.
- Dec 3 (first online match, friend's log): the mouse did not turn the joining player. CharacterType_HandlePlayerInput runs for every player of the match on
  every PC ([cap] showed mouse_apply twice per camera frame), so g_player_char was the last one handled and the mouse went to the first. input.c move_mine: only
  the player bound to a controller on this PC ([players] log lines). Second match (v0.107): both logs show each PC turning its own player; nobody has confirmed yet that the other PC shows it.
- Dec 3 (second online match, v0.107): the friend's game crashed after ~12 s of play in XNet's heap free (0x34C71B, broken free list). Probable cause (not
  proven): raising IRQL did nothing, so DPCs on the ticker thread ran at the same time as XNet code on the game thread. Level 2 is now a real lock
  (kernel.c dpc_enter/dpc_leave; DPCs, the network interrupt and KeSynchronizeExecution take it first, then g_isr_lock; taken over after 1 s with an
  "[irql]" log line). The "[net] frames sent" log line shows raises and waits. The host's game then crashed in input_report on a freed character: checked now.
  Local test: netplay.txt "join 127.0.0.1:34600" + a fake host sending 1,000 replies/s. The menu's network work runs right after the ticker wakes the game, so
  nothing overlaps (waits 0) unless random delays are added before the raise. With them: lock off, ~16,000 overlaps in 9 min, NO crash (the friend's crash was
  not reproduced); lock on, ~6,000 waits, no takeover, no lost packets. A real match with the lock is still to be tested.
  bfcore.c keeps the last session's log as bfloader_prev.log (bfloader.exe, the old v0 loader, had overwritten the host's log; moved to loader\old).
- HUD corner move and text (Dec 2): the SQUAD KILLED screen keeps the player camera running (pad[55] says gameplay), so hud_move shifted
  its letters in the radar area ("DNA Se|quences", "Clone Squad"). hud_move now skips font quads (256x512) and icon quads next to them.
- Milestone 103 (mouse in the menus, works): silver arrow cursor (bfview.c make_arrow); hovering an option highlights it, left click
  = A, right click = B. bfgl.c menu_glyph/menu_flip find the options each frame from the font quads (256x512 fonts; unselected
  colour 30,110,150, selected 215,236,251; lines touching/overlapping = one option); gl_menu_keys steps the game's selection with
  private keys 0x88 up / 0x89 down / 0x8A A / 0x8B B (input.c adds them to the pad). bfview.c must not rewrite those keys from
  GetAsyncKeyState (a held key flickering to 0 read as extra presses). Where the game stores a menu's selection was not found
  (not in the top menu object or one level down); pad[57] = the top menu's +0x88 busy flag (not set on every menu).
  Test aids: menutext.txt (menu_text_log.txt), menulog.txt (menu_mouse_log.txt), menusel.txt.
- Milestone 105: weapons on the ground could not be picked up (hold X = R). Found by A/B with nogamehooks.txt, then
  aimassist.txt / noweaponhook.txt: the aim-assist removal blanked every lock / reticle target, and pick-up uses the object
  under the reticle (+0x5E4). +0x5E4 is NOT the enemy: one targeting object (type 16, the follow camera's vtable 0x3A2640)
  drives both the lock-on and the pick-up choice, so a "characters only" filter brought the lock-on back. Final: lock and
  reticle targets are blanked while the mouse aims, except while X is held (g_last_pad[1] >> 16 > 30): then pick-up works.
- Power throttling (bfcore.c): the request with IGNORE_TIMER_RESOLUTION is Windows 11 only; Windows 10 refused the whole
  call ("could not be turned off" on a friend's PC with frame drops and flicker), so it retries with EXECUTION_SPEED alone.
- Next: weapon poses (bone level), START icon in HUD text draws black.
- Semaphore releases (0x1D70) are now written to D3D's fence word, replacing the GET==PUT fence shortcut.
- Test aids: `bench.txt` (renderer benchmark at start), `rbench.bat` (standalone), the `[profile]` log lines
  (ticker samples by bfcore RVA, look up in `bfcore.map`), `noviewer.txt`, `noxinput.txt`.
- Next: mission speed (vertex programs on the workers, vertex cache, maybe a GPU backend), then sound.

## Earlier notes (Milestone 76)
- Build with `loader\build.bat` (LLVM is installed in `C:\Program Files\LLVM`). It also writes `bfcore.map`,
  which resolves loader addresses (the DLL is relocated, e.g. 0x73B3xxxx -> 0x1000xxxx).
- The game boots, unpacks `data\common.tgz` into Z:, loads everything for the `splash_screen` level, and runs its
  frame loop: about 35 flips/s, about 145 draw calls per frame. Only clears reach the screen.
- Fixed in M76: NULL handles in NtWaitForMultipleObjectsEx (the I/O thread used to exit), KeDelayExecutionThread(0) = yield
  plus 1 ms timer resolution (the old "bfns.xsb loop" was just slow), APU free-space register 0xFE820010 = 0x80,
  NV2A NOP(param != 0) -> PGRAPH INTR_ERROR software interrupt.
- To look at game code: flatten the XBE (sections at their addresses, base 0x10000) and disassemble with llvm-objdump.
- GPU: semaphore releases are recorded but not written to memory (writing them to PA offset stalled the game).
- Next: draw (vertex arrays, vertex shader programs, textures, register combiners), then input (XInput), then sound.

### Online play: the third match and lockstep (Dec 3, not yet tested with two PCs)
- Third match (v0.108): no crash, no packet lost, but it ended on both PCs at the same moment after ~20 s. Almost certainly the game's own check: online
  is **lockstep** (every PC runs the match from the same inputs, 30 steps/s, step number 0x4698D0); every ~2 s each PC reports its random seed and a
  checksum of all characters (0x1EE700), the host compares (0x1EE7E0) and ends the match on a difference ("Peers out of sync!"). Probably why the first match ended too.
- So **anything that changes a character, weapon, camera or bone must happen on every PC alike**. The follow camera is included: it is the character's
  targeting object (+0x5E4). `loader/netsync.h` (part of input.c; read its header first): mouse turn, pitch, sprint, aim and lock flags travel in bytes
  +0xA..+0x13 of the 36-byte input record and are applied on all PCs; `g_online` turns our camera, re-aimed shots, arm poses and body turn off.
  Both PCs need the same version. A new gameplay hook must either check `g_online` or use the record.
- rsqrtss / rcpss differ between Intel and AMD: 267 instructions replaced with exact ones (`rstab.h` table; norsqrt.txt = off).
- Log: `CPU:` line (the trigonometry value must match on both PCs), `[sync]` lines, and after a match the last 900 steps (`[step]`): compare two logs for
  the first step that differs (input differs = record problem; checksum differs with equal input = simulation problem).
- nettest.txt: plays missions the online way on one PC (record path, game's camera), and lists 600 steps in the log.

### Online play: the fourth match, random numbers and input delay (Dec 3, v0.110; not yet tested with two PCs)
- v0.109's 18 checks (35 s) gave identical character checksums on both PCs (Intel + AMD). The match still ended as "out of sync": only the **random seed**
  differed. The game has one sequence for everything (seed 0x46CFD8, seed = seed*0x19660D + 0x3C6EF35F, inlined in 55 functions) and the host's PC drew 2
  numbers more when its own player was first hit (an effect only that PC shows).
- `netsync.h`, `rn_*`: while the network state is 5, the seed's address in each function (165 places, `rngtab.h`) points to a slot of its own; every step
  the slots and the shared seed restart from (match seed, step, function). Functions with several callers also restart per call (call place + count), 86
  calls hooked. Extra draws on one PC then change nothing else. Restored when the state leaves 5 (level loading uses the shared seed). Offline unchanged.
- Stutter online = waiting for inputs: the game sends its input 3 steps (100 ms) ahead, about the round trip through the relay. Now `net_send` sends 4 ahead
  (host) or 5 (others; up to 8 after two waits in 10 s, down after a minute without one). Steps 0-5 start without an input (0x1EF582, NET_PRE): **must be
  the same on all PCs**, so versions cannot be mixed. `steps_to_run` (hook at 0x68E96) counts the waits and lets a joined PC keep 2 inputs ready.
  frame_limit is off online. The engine draws one picture per step: 30 fps is the most online.
- Log: every check also has "inputs N ahead, waited .. times, .. ms, longest .." and `[sync] draws` (random numbers per function since the last check:
  compare two logs for the function that differs). The last 300 steps are listed on both PCs when a match ends (sync_poll, every frame).
- nettest.txt covers the random numbers, not the input delay (that needs a real session; a host cannot start alone: tests at 0xF30B2 and 0xF6307).

### Online play: the fifth match, 60 steps and the world recorder (Dec 3, v0.111; not yet tested with two PCs)
- Fifth match (v0.110, Intel host + AMD friend): players equal up to step 544, different from 603; the enemies' random draws already differed in steps 246-305.
  **The game's own check only covers players 1-7, not the enemies.**
- 60 steps a second online (0x3FFC10, 0x68442, 0x6844E), up to 4 steps per picture, inputs 8 (host) / 10 (others) to 16 steps ahead, NET_PRE 10.
- Replay test (`netreplay.txt`, needs a continue point in M05_a): same inputs at every step, result in replayN.bin; its first character = variant bits
  (1 uneven speed, 2 camera backwards, 4 no local player in our hooks). Since Dec 3 the script aims at the nearest enemy; **the earlier runs shot over the
  enemies and proved too little**. With hits: speed, no local player, 0x8B880 = not local and restarts are bit-identical; the camera does change the fight.
- Two things of the game that change the enemies and can differ between PCs, both off online now (as the game does itself in one of its modes):
  the scene's load (world +0xC58, `load_fix`; changing it changed the fight from step 523) and "seen by a player's camera" (0x126C60, `seen_stub`; forcing the
  other answer changed the player from step 2982). netload.txt = the old way. **Likely, not proven, the cause of the fifth match's end.**
- Every input record carries 16 bits about the world 16 steps earlier (`tr_*`: AI draws, characters, cameras). The first difference of each kind is logged on
  both PCs (`[world] FIRST DIFFERENCE`) with all characters, and netdiff1/2/4.bin is written; `tools/netdiff.py A B` compares two PCs' files. The check line says
  "world the same up to step N". Start-up log: program, CPU (trigonometry, powers) and game file fingerprints, which must be equal on both PCs.

### Online play: the sixth match, difficulty and our camera (Dec 4, v0.112)
- The match (v0.111) differed first at step 902: the same shot did exactly 1.4 times the damage on the host (43.26 / 30.90). Cause (by the numbers; the other
  PC's setting was not seen): **difficulty**. 0x7C720 = the campaign's difficulty of this PC (Easy -4, Normal 0, Hard 4; setter 0x7C750); 0x125600 makes
  characters take 1 +/- 0.1 x that damage, triggers and the AI's aim read it too. The session brings the host's value (0x1EEF81), but the PCs still differed.
  Now the host's records carry it (flags bits 5-7) and 0x7C720 returns it on every PC (`diff_*` in netsync.h; log "[sync] difficulty").
- Ruled out with the replay test: where memory lies, unset memory and stack, where the picture looks. Character +0x1C (time since drawn) is only read while
  drawing. No two guns' damage for that roll is 1.4 apart.
- The picture uses our shoulder camera online as well: `pic_begin` / `pic_end` around 0x69340 (called at 0x69321) run cam_build, turn the aim and the player's
  bones and guns by all mouse movement not yet played (records have a number, flags bits 8-15), and put everything back, so the steps never see it.
  The sent aim is turned a little (`g_cv_*`) so that the game's shot, from its own camera, meets the point under our crosshair. nolead.txt = the game's camera.
  The game's camera turns at ~6 rad/s at most, so a picture built on it trails fast swipes.
- netreplay.txt: first character 8 = the picture looks backwards; second character 1-6 = memory elsewhere, 7 / 8 / 9 = new memory and stack filled (0, 0.5, 0xFF).
- Hardware watch points work from outside with Wow64SetThreadContext plus a recorder in first_chance (a debugger cannot attach, error 193).

### Online play: the seventh match, guns, effects and grouping (Dec 4, v0.113; seen only in solo test mode, not yet played online)
- The match (v0.112) did not end by itself: both PCs had the same world for 18,196 steps (~5 minutes). Wrong was only the picture: barrel, muzzle flash and tracers.
- A gun's pieces: first node weapon +0x6C, children in the pointer vector +0x4C..+0x50 (`pic_nodes`); the muzzle is at the node's -z.
- Effects (vtable 0x394C58, +0x64 draw = 0x21BCC0) are drawn with the camera node's matrix: `fx_draw` turns that matrix while an effect at the player's muzzle is drawn.
  Trails (made at 0x2318B5) keep the turn of the first picture they are in (`Trail`), else they swing along with the gun.
- The game has already turned the gun toward the aim of the step; the upper body is turned that much less (`rel` in pic_body), but only while shooting, aiming or
  standing: carried in a run to the right the gun looks the same and the upper body leaned over.
- Grouping: 0x2229B0 turns the direction (+0x25C + 12 x barrel) by a random angle in the accuracy cone at every update; 0x22E1D0 is only for pellets and bursts.
  `shot_fix` (call at 0x22F3A8) brings it close to the line to the point aimed at (+0x1EC); part of the step, the button comes from the record. Shotguns
  (type +0xDC > 1 and +0xD8 = 0) are left alone (user). The replay comparison between PCs was NOT run for this (stopped by the user): first suspect if v0.113 differs.
- The v0.113 match did not end by itself either. Found there: no turning for ~5 s after switching to Flint and in her special. Causes: the loader sent no mouse at all
  while lock_mode() (flag 8) was on, and the game ignores turning while a lock target (+0x638) or the walk to a target (+0x604: 1-3, 5.0 s limit at +0x620, 0x120290) is
  set, which a character can still have from the AI. v0.114 (built, not yet played): with flag 8 the record's pitch is a change, not a value; a mouse turn
  ends both states in net_apply (0xC4F10) and hides the special's target for 30 steps (`net_turning`). Log: "[sync] ... turned, target let go".
  The player's character came and went while aiming / shooting / in the special: 0x11BE80 fades him (+0x72C 1 -> 0.5-0.65, measured live)
  while the GAME's camera is near (~1.6 m), and below 1 he is drawn by the see-through path, where the viewer showed nothing (that path
  itself is not looked into). pic_begin sets +0x72C to 1 for the picture, pic_end puts it back (log "[fade]"). Also `char_vis` (slot +0x88,
  0x126C10): the game leaves him out with its camera zoomed or against a wall (cam +0x194 < 0.15); seen just after zooming in or out (log "[vis]").
  Who is drawn: 0xE7850 (one object; lists 0x41B690 whole, 0x41B510 see-through).
- Eighth match (Dec 4, v0.114; "when my friend pause it messed up the whole game"): the world stayed the same on both PCs to the end (step 6904).
  Online every PC opens every player's menus (0x8C8C0; device = player + 8, menu +0x60). One of a player on another PC (0x8B880) gets menu +0x28 bit
  0x20: kept 2048 px off the screen (0x1012E0), no sound (+0x66 bit 0), and menus opened from it inherit it (0xFC2C0). The loader took them for its own:
  pad[126] stopped the mouse's movement and buttons in the viewer, and the friend's KEY BINDINGS screen took the keyboard (and could change this PC's keys).
  v0.115 (built, not yet played with two players): `menu_mine` in input.c; menu_top / menu_is_open / pad[57] skip the others (log "[pause] menu ... belongs
  to a player on another PC"); bfgl.c menu_glyph ignores text off the screen; Esc in the player's own online pause menu is B (was START: pad[55] keeps running).
  QUIT (0x85090) handles one player at a time; not tested.
- Ninth match (Dec 4, v0.115, two PCs): still the same world at step 37,000+ (10 minutes). User: "every other character besides Tex: the body isn't rotating at the
  same pace as the aim, shots take a second to go where aiming". Measured live (lag.py in the session): body up to ~48 degrees behind the aim (+0x5FC 0-12.6 rad/s by motion);
  an idle gun points anywhere until the shooting pose is reached. v0.116 (built, not yet played): `net_body` (netsync.h) lets `body_target` hold every player's
  character to its aim online too, as part of the step; `shot_tight` takes a shot up to ~78 degrees off the aim point (was ~26). Changes the steps: all players need it.
- Tenth match (Dec 4, v0.116, two PCs, still in step at 21,000+): "better but they still lag behind a bit, Tex works fine". Measured: the body is at the aim (0.0 degrees), the
  guns' aim point (weapon +0x1EC, set from the game's camera at 0x11AA20) is 20-85 degrees behind after a fast swipe: FollowCamera_Update turns at most type +0x2D0 x 2 x dt
  in half angles (0x7083E, limit in 0x73E40) = ~6 rad/s. v0.117 (built, not yet played): `net_camrate` lifts that for every player's character, in the step. Why Tex looked
  fine is not known (his +0x2D0 was not compared). All players need the same version.
- Same tenth match, "we disconnected" (user, host): m05_b stayed in step to its end (21,760), the next chapter m05_x differed from step 2: 3 living characters on the host, 4 on
  the friend's PC. Cause: the loader only logged deletions (NtSetInformationFile class 13). A joining PC keeps the host's campaign in z:\syslinkcoop and removes and makes that
  folder at each session (0x7F4B0); it was still there ("directory exists" in every friend log), so the host's campaign was never loaded and the PC had none (also behind the
  difficulty mismatch before v0.112). v0.118 (built, not yet played): `delete_now` in kernel2.c really deletes, for that folder only. Check in a friend log: "(deleted)".
  How the squad goes to the next chapter: 0x207FE0 -> game +0x1F4 (0x7ED30) -> 0x816F0 writes alive / health / weapons / ammo of each member to the campaign; 0x129080 reads them.
  `squad_patch` (netsync.h, also single-player; user: "respawn dead teammates"): dead members come back at the next chapter with full health and usual weapons. Within a chapter
  nothing is changed. The host's difficulty is now kept from chapter to chapter (sync_state cleared it at 5 -> 3).
- Eleventh match (Dec 4, v0.118, two PCs): two chapter changes went through, the same world to the end. "Just crashed" was the Claude desktop app updating itself: the game had been
  started from its shell. Start it with explorer.exe and the desktop shortcut.
- Same match, "the body turns slower" (everyone but Tex, since the ninth match): the cause was in the picture. `pic_body` (turns the own body and guns by the mouse movement not played
  yet, ~0.13 s) took only Tex's skeleton, with the left hand as part 56; Brutus has 28 (54 parts), Flint 51 (90), Hawk 55 (94). v0.119 (built, not yet played): `own_bones` finds
  the bones through the left hand part (+0x3F8), `low_body` has the legs of each skeleton. Picture only, the steps are unchanged. Log: "[body] picture: skeleton with left hand N, parts M".
  Single-player arm poses (sprint) still know only Tex's skeleton.
  v0.119 stretched the models: it counted the bones as parts lying one after another in memory (found 11 of Tex's 90, 44 of Hawk's 94; only those turned). v0.120 takes the
  number from the skeleton (90 / 54 / 90 / 94).
- Twelfth match (Dec 4, v0.120, several chapters, same world throughout). User: Flint misses in her special, can't pick up / interact, the turn is gone after a new chapter.
  v0.121 (built, not yet played): (1) `own_bones` looks for the hands (+0x3F8 / +0x3FC) in the bone records at each skeleton's index; the parts lie 0x80 apart only in the
  first chapter. (2) Online `g_rt` was never set (aim_reticle_keep runs offline only), so Interact (E, `interact_target`) never pressed X; `net_fric` sets it now. (3) In the
  lock-on special (record flag 8) `net_body` is off: the game's own camera rate and body turn, as before v0.116; `pic_body` leaves it too. (3) changes the steps.
  User (solo test mode): Flint's special works. Single-player too now: `body_target` leaves the body to the game during `lock_mode()`.
  User: no mouse in her special offline: aim_is_character kept the game's lock all the time. Now, as online, it lets go while the mouse moved in the last 0.5 s (`mouse_turning`; also aim_reticle_keep's pull).
  Then "missing shots": aim_fix still steered each special shot at an enemy it chose (shot_target), wherever the mouse aimed. Now the special's shots are the game's own, as online (oldspecialshots.txt = the steering).
- "Big fps drops" in the twelfth match (m13, user host): bursts where the host waited for the friend's inputs (up to ~200 ms at a time, 1-2 s of every 2 s at worst,
  "fewest ready 0"); its own delay (8) never changed: only a joined PC raised its delay, on its own waits, which helps the OTHER PC. (The "[sync] check ... waited" counts are
  GetTickCount-coarse: a wait counts from 16 ms.) v0.121: a PC that waited 32 ms or more sets flag 0x80 in its records for 1.5 s (`net_waiting`); every other PC then raises its
  own delay by 2 (at most every 2 s, up to 20; `net_peer_wait`), and lowers it by 2 after a minute without. diff_rec now reads only bits 5-6. Changes the records: all need it.
  Also some drops with no waiting at all (86% shown, e.g. after loads): not looked into.
- v0.121 published. User: Flint misses a lot (single-player, special): all 157 shots had no lock (`locked_now` 0, the mouse moving), and left to the game they went where its aim points, not at our crosshair. v0.122: in the special only locked shots are the game's; the rest take the crosshair re-aim.
  User: "missing all shots now" (as the old comment there said: crosshair aim in the special made her miss). Back to the game's shots (v0.121); every special shot now logs
  "[specialaim]" (angle from the crosshair, sideways, locked, mouse moving, target) to see which ones miss.
  User: in her special the reticle disappears, the lock box instead (single player: the game's lock never caught; measured her shots 2-9 degrees from the screen centre, mostly
  up/down). So aiming was blind. Now: pad[58] = heartbeat while lock_mode() offline; bfgl.c present_tex draws our ring at (320, 192), radius = the shots' spread (pad[54]). Special shots go
  to the crosshair with the usual spread, except with the loader's lock on a target and the mouse still (then the old steering at it).
- Dec 6, Flint's special in single player, after more tests (unpublished, version still 0.122): the ring is gone (user). `is_flint`: Flint keeps the game's own body turn,
  camera rate and picture (flintturn.txt = ours), online too. User: "aim at whatever the lock-on box is locked on to": `box_target` = the targeting object's (g_rt) +0x5D0.
  Most of her bullets never reached bray_wrap (10 of many): `shot_fix` now also works offline and sets each bullet's direction (weapon +0x25C + barrel x 12) at `box_point`
  (its position, chest high, 50 ms lead from +0x710) just before it fires; zt_refresh keeps g_zT on the boxed enemy as long as the box is on it. Then 13 of 17 hit, 4 struck
  scenery in between: a blocked one moves the next to the next part (`g_box_part`: chest, head part +0x3E8, hips; log "[boxpart]"). Log "[boxshot]" counts the aimed bullets.
- Dec 6, later (v0.122): on our shoulder camera the game seldom locked in her special (shots missed); on the game's camera every shot hit (user). Now her special uses the
  game's camera: `spec_gamecam` (on from the first energy drain until 0.2 s after it stops; a 1-2 frame lock_mode drop is ignored; re-arms on a new special), slid in/out over
  0.35 s (`cam_slide`, g_sl_*), her fade (+0x72C) held at 1 while drawn, the old lock camera off. Online the same in `pic_begin` (picture only). Bug found: `now - (now | 1)`
  unsigned read as 49 days: use (s32). The camera turning lock is on in the special (net_camrate: online from record flags 8 + 1 and skill 2; offline g_sl_game).
  Offline the special now uses only the game's lock box (no 45 m loader lock, no nearest-enemy fallback) unless nospecialgamecam.txt. Flint's turning fixes are default
  (noflintturn.txt = off). Online scope: zoom-in lift onto the point under the shoulder reticle from the scope eye (net_fill, in the sent pitch), and a zoomed player's hit
  ray steered to that character's facing + aim pitch (bray_wrap, all PCs: changes the steps). Zoom hint: input.c `zoom_hint` (current gun = [char +0x2E8] +0x164, type 0x14,
  zoom levels [+0x228] +0x16C, from 0x124840) -> RING pad[112] / pad[113] (key of KB_R3) -> bfgl.c `hint_draw` ("Press X to zoom", bottom middle, 3.5 s). nozoomhint.txt = off.
- nettest.txt = solo missions with the online code, good for testing the picture alone. Delete it before a real match.

### Co-op lobby and profiles (Dec 7-8, v0.123)
- Lobby: roster on the right, lab scene with 4 podiums and the heroes (bfgl.c lab_*). Keys: H choose hero (A/D, Space, Esc), C edit loadout (offline
  weapons only), Enter = ready. Change a lobby player's hero only with input.c set_hero (the game's accept steps).
- The hero/gun models (loader\lobby\char*.bin, weapons.bin) come from the game's data: NEVER put them in the download. The installer builds them on
  each PC from the player's own game: tools\make_lobby.py (11 archives: common, e01, e05..e40, m09_b - this order gives byte-identical files), run with
  the official portable Python 3.15.2 from python.org (SHA-256 checked), stamp lobby\made_v1.txt (rename it to rebuild after a change). names.json /
  enums.json stay out (game data): lobby_names.json = the 319 names the tools' code spells out; lobby_weapons.py also accepts object-type 20 (OT_WEAPON).
  lobby\sockets.bin (our own hand measurements) is shipped.
- Razorback off by default (razorback.txt = on); MK-ASLT back. This changes weapon stats online: all players need the same version.
- Profiles: R on the PROFILES screen renames (input.c rn_screen; loader\profile_names.txt maps real save names to shown ones; save calls hooked).
  profile.xmb holds the shown name, and its header +0xC is a checksum = the game's name hash (loader\bfhash.h) over the whole file with that field 0.
  The bottom "New Profile" hint is off screen (kbmenu_patch.py); bfgl.c rn_hint_draw draws an R key cap + "Rename" there.
- Text: key caps anti-aliased; the 3 font sheets (hashes 0x4FA6C9A6, 0xE9CD59C5, 0xF16D0ACD) rebuilt 4x sharp with mipmaps (font_build; nofontsharp.txt = off).
- v0.124 (Dec 9): friend had NO input at all on v0.123: rn_screen's close_until (0 at start) was compared signed against GetTickCount; on a PC up over
  24.8 days that read as "closing" forever and wiped every key and button. Same trap as Milestone 100: test a timer for 0 first.
- Test aid (Dec 9, user: "All working"): loader\uptimetest.txt (days, default 25) moves GetTickCount in bfcore.dll and bfview.exe (ticktest.h, IAT redirect) to
  test long-uptime bugs; the log says "UPTIME TEST". Built locally, not in v0.124.
- v0.125 (Dec 9, user: "make it so we cant ready up until we pick a hero and give us a prompt saying so"): input.c class_screen holds back the lobby's ready
  (A / Enter / START) until CHOOSE HERO was confirmed this lobby visit; RING ui[19] = prompt (1 pick a hero, 2 hero taken, | 0x100 just held back), drawn by
  bfgl.c on the roster's count line. hero_taken: a hero held by a READY player on another PC (every record starts as Tex, so unready ones say nothing);
  CHOOSE HERO skips those. The game's SELECT CHARACTER screen (0xEBAD668D, shown to a joiner after ready) is accepted at once with the lobby pick (sc_auto:
  list child 0x17E9B6BD of menu +0x74, items +0x24 = name hash, +0x70 = index, then A). Not yet tested with two PCs.
- v0.126 (Dec 9): the friend's game lost 73 received frames as the mission started (no free receive buffer while loading), waited at step 28
  and left the match. net.c now holds such frames (g_rxq, 256 frames, 5 s, in order) and hands them over on every NIC register access / new
  frame (rx_flush). "[net] frames" line: held N late M. Not yet tested with two PCs.
- v0.127 (Dec 9): two matches ended after 2-4 s Wi-Fi stalls on the user's side (relay ping 1.9 s). At match start (0x1EF613, state 5) the session object
  [net +0x10] +0x30 = 4000 ms is the silence after which a player is reported (0x2D2AC1 -> listeners' vfunc 4) and dropped; netsync.h net_patch makes it
  15000 (log "a silent player is dropped after 15 s"). Reading of the code, not yet confirmed by a stall in a real match. All players need it.
- Direct connections (Dec 13, unpublished, will be v0.128): the relay is TCP, so one lost packet held every later one back ~200 ms (the 204 ms "longest"
  waits in laggy matches; the user's line lost 2.5-11% past the router). loader\punch.h (part of bflist.c, read its header): STUN (Cloudflare + Google)
  for the public address, an "announce" (ethertype 0x88B5, "BFHP") broadcast through the relay room every 2 s, UDP hole punching to the other player's
  public + home address, then game frames to that console go straight over UDP with the previous 2 frames as spare copies (sequence numbers drop
  duplicates). No direct path in 15 s = relay (retry 30 s); silent 1 s = back to the relay. No worker change. Panel: "DIRECT to the other PC ping N"
  (BFNP state 2 -> net.c state 3). relay_log.txt: "hole punch: easy/hard", "direct connection to player ..:xx up / lost", "direct: sent, received,
  saved by spare copies". nodirect.txt = relay only; punchloss.txt = test aid, drops 1 in 8 direct packets. Tested with two helpers on this PC in a
  private room (scratchpad punchtest.ps1): up in ~1 s, all frames, 0 duplicates; with punchloss 124 lost packets covered in 30 s. The user's side: easy
  router (same public port to 3 STUN servers, no shared ISP address). Not yet tested with two PCs; the friend's router is unknown.
- v0.128's first real use (Dec 13): the user's helper got a direct connection to another player (23 ms round trip, up 52 s in the lobby; no match data yet).
- Crash Dec 13 (single player, m04_c, at 0x2CCC1D, about an hour in): an AI line-of-sight ray through the level's collision tree met a piece whose first word
  (distance to its points) had been overwritten by 0x3DC2710C (0.0949). Writer NOT found: the full dump (%LOCALAPPDATA%\CrashDumps) has no pointer near
  it in the loader's data. loader\ledge.h (v0.129) remembers and puts back such words and logs "[ledge]" with the words around: read that line to find
  the writer. Repair logic tested on its own only; only the ray path is guarded, not the physics' other uses of the pieces.
- First match over a direct connection (Dec 13, v0.129, user host): 34 minutes, 23 ms median ping, 58.7 fps average, 626 frames saved by spare copies, same world to the end
  over several chapters; the friend left on purpose. User: "guns and bullets are lagging a bit behind the actual aim and the characters feel like they slide a bit when
  changing direction". Cause found by the log: the host's input delay averaged 11 steps (190 ms), up to 20, ratcheting up after each short wait. v0.130, not yet
  played: `delay_direct` in netsync.h (floors 5 host / 8 joined, only over a direct connection under 60 ms; olddelay.txt = old). Chosen with a simulation of two PCs.
  If guns still trail after that, look at the picture's own lead (pic_body) next. Say in chat before closing the game for a build.

### The lobby as the last screen (Dec 14, published in v0.131; works alone in the lobby and a mission; not yet with two PCs)
- `loader/lobby.h` (part of input.c; read its header). The hero is record +0x10 (name hash; flags 4 | 0x20, accepted at 0xF2E40, list 0xF39F1075). **+0x98 / +0x14 are the
  TEAM**, so the Dec 8-9 notes on set_hero / sc_auto above are wrong and that code is gone: the lobby pick never counted before.
- Each player's choice (hero, two weapons, picked, ready) travels in the record's spare bytes +0xA5..+0xA7 (`lb_make` / `lb_get`). Enter = ready on / off; the host's PC goes on by
  itself once all joined players are ready with different heroes. JOIN CAMPAIGN (0x0130D4E8) is passed by `lb_join_stage`, hidden by the viewer (RING ui[100], ui[101] = all ready).
  25 s without a start, or a message box, gives the game's own screen back. Log: "[lobby]".
- Weapons: the old hook (0x8857D) is the deathmatch squads only. Now `lb_give` after 0x112F45 (campaign) and 0x112FB6 (level), each chapter. A level holds only some guns: others
  keep the usual one (log "[loadout] ... is not in this level"). Online, one player with an older version = usual weapons for all. Changes the steps: all need the same version.
- Start alone (Dec 14, user: "works"; 4,215 steps alone, about a minute, and Tex got his missile cannon): a ready host with nobody else joined presses S in the lobby. `lb_solo` lowers the game's two-console checks (0xF53DC, 0xF30AF, 0xF6304)
  only while that is on. Log "[lobby] starting alone". Since v0.131 only with loader\startalone.txt (user: not in the download; the "Press S" hint is hidden too).

### Side steps and diagonals (Dec 14, published in v0.131; user: "feels good"; not played online)
- `loader/strafe.h` (part of input.c; read its header). The game picks the run / side / back clip in 0x1195C0 by comparing the body's heading (+0x434) with the aim; the side clips are made
  for a body standing 90 degrees away from the aim. `body_target` held the body at the aim, so only the plain run ever came; and a full stick is MT_DASH (8), which has no side steps.
  Now: left / right = side clip + body eased 90 degrees (0.25 s); diagonals = body at the aim, hips and legs turned up to 35 degrees in the picture only; dash only straight forward, the
  other directions run at the dash's speed (`sf_speed`). Body, clip and speed are part of the step: all players need the same version. A friend's hips do not turn on this PC (picture of the own player only).
- Code that turns the picture by "aim - body heading" must add `sf_yaw(c)`. Log "[strafe]": direction (1 ahead, 2 back, 3 side, 4 / 5 diagonal), motion id. nosidestep.txt = off (offline only).
- User: "working but the upper half doesn't look right", "lean in the direction a bit": upper body and gun now tilt toward the movement (12 degrees sideways, 8 on a diagonal; `sf_lean_mat`, picture only,
  about the aim's forward axis so the gun keeps its direction). A gun that is not in the hands and hangs below the hips goes with the legs (`sf_holster`). Not yet judged.
- Brutus' dash (legs and left hand) stays on forward diagonals, the whole body turned toward the movement (`sf_brutus`: type +0x324 == 1; CSKILL enum 0x3BD810 = {name id, string, value}:
  0 none, 1 Brutus, 2 Flint, 3 Tex). Aiming gives the upright run. The other heroes take the run with hips turned on diagonals.

### Name tags (Dec 14, v0.132; user: "they look good")
- User: "add friendly gamer tags over their heads". Online, the other players' names over their heads: netsync.h `tags_send` (from cam_build: the head part +0x3E8 joint + 0.45 m,
  projected with our camera and the game's projection) -> RING ui[160..] -> bfgl.c `tags_draw` (green, dark outline, smaller / fainter far away, grey when dead, seen through walls).
  Names = what the lobby showed (lobby.h g_tag_nm). Picture only: mixing versions is fine. tagtest.txt = also over your own character; notags.txt = off.

### Drawing speed and the falling camera (Dec 14, v0.133; not yet judged by the user)
- Busy jungle (m05_a, ~2,000 draws/frame) showed ~35 fps with the game at 62: bfview 97-100% busy. perf_profile.txt: draw_idx 424, draw_imm 232, swap 127, zpass 92 ms/s.
  (1) vsh_setup sent all 192 constants (3 KB, ~190 MB/s) whenever any changed; now only the union of the changed ranges since that program's last upload (g_cl, last 64
  changes; locations u_c + i checked once per program, PROG.cok; prog_locs resets cgen/cok for reused slots). (2) Immediate draws use their own VAO with fixed pointers into
  the streaming ring, each draw on a 256-byte vertex (first = offset / 256), instead of 32 attribute calls per draw. olddraw.txt (live) = both old. First look: 2,200 draws ~45-48 fps.
  Next candidates: redundant attribute pointer calls in do_draw_idx, fewer per-draw uniform/state calls, multi-draw.
- "Character jitters when jumping off high ramps": cam_build's pivot height smoothing (k = 12 dt) trailed a fall up to 0.6 m and then snapped, over and over. Now at most 8 cm
  behind (input.c, py_s). nocamheightsmooth.txt = no smoothing.

### Controllers and UPDATE NOW (Dec 15, v0.134; the user plays with a PS4 controller)
- `loader/pad.h` (viewer): XInput pads, DS4 / DualSense over raw HID, icons. `loader/padmap.h` (game side): layout (padbinds.txt; White -> RB, Black -> LB, rest original), AUTO / KEYBOARD / CONTROLLER
  (inputmode.txt; AUTO = the one used last), crouch on / off, always sprint with the stick well forward. RING ui[220] kind, [222] controller plays, [224..227] layout. No PlayStation pad here: its HID part is untested.
- Pause menu KEY BINDING/BUTTON LAYOUT = one page, two columns (user's choice), three texts in kb_screen (slots found by their first words: no other string may start the same way). Text after its end is 0 while
  open: padding spaces are drawn as letters (27 fps). SENSITIVITY: mouse rows 0-2, controller rows 3-5 (pad_speed.txt, 50 = original; AIM = aim button held), applied in padmap.h pad_look.
- Update: `bflist.exe update <pid> <version>` (update.h) asks GitHub for the newest release -> ui[232..238]; button in bfgl.c upd_draw, upd_poll in input.c; play.bat then runs `dist/update.ps1` (download, SHA-256, backup,
  install.ps1 -Update, restart; log update_log.txt). Never in this dev folder (needs play.bat + update.ps1 beside the loader). Version: bump version.h too. Tests: updatetest.txt (pretend to be v0.1), winshot.txt (F12 -> win.bmp),
  noupdate.txt = off. The release asset must stay named BruteForceRecomp.zip.
- While the controller plays, its right stick IS the mouse (gpu.c view_mouse adds g_vs_x / g_vs_y over time; 0.0004 rad per count): our camera, aim and online records (user: the original camera and no aim were
  wrong). So no aim assist, and the profile's inverted look is not followed. Default: LT = aim (hold), grenade on R3. Only Flint zooms (user): each press of aim (LT / right mouse button) with her scoped gun steps level 1, 2, out (padmap.h auto_zoom, log [autozoom]); then g_aiming stays 0 (aim_held): shoulder aim and zoom fought over the camera. No Zoom key any more. Lobby panels (bfgl.c ro_pad / ro_pad_blit): a row of drawn controller buttons under the keyboard row while a controller is connected (ui[220]); the zoom prompt is gone (user). The user's PS4 pad is read (Dec 15).

### All 27 weapons in every chapter (Dec 15) - BROKEN, TURNED OFF, not in the installer
- **The level is invisible with a pack on** (e16: only characters and HUD drawn; user: "the game is totally broken"). Off through loader/noweapons.txt; installer step 2c and add_weapons.py/xmbedit.py taken out of the download. Do not turn it on again without telling the user it is a retry.
- Cause NOT found. Ruled out: lost, changed or duplicate items in objects/materials/textures/objecttypes; the level mesh (its commands, points, materials are byte-identical); memory; the header count _e27fc8e7 (= number of blocks with (_0fdf830e & 0xffff) >= 0x514 and a high word, 20 bytes each at 25e1f1; matches in all 38 chapters and in the packs); positions stored in other files. Draws per frame were normal (604 against 490), so the level is sent but not seen: look at run time (world drawer 1f4a90, render states, world-materials, textures), not at the file layout.
- The level mesh (last in every chapter) is one block of ready GPU commands at the end of the index part; 1f4a90 finds it as first world block index - [level+0x88] (3336 on e16), size [level+0x8c].
- Dec 15: the panel is called EDIT LOADOUT and lists only weapons that EVERY chapter of the chosen mission defines, plus the usual one (lobby.h g_lo_lv, lb_avail, lo_cur; masks from the original objecttypes files). Mission = session record (0x1ED100, +0x184 level name, host and joined PC alike). Unknown mission or packs on: everything. A saved choice the mission lacks is shown and sent as the usual gun, loadout.txt keeps it. Log: "[loadout] mission e16: weapons 0x...". Seen in real lobbies (log: m03, e16).
- A chapter's files only hold the weapons its mission uses, so EDIT LOADOUT's choice was dropped (log "[loadout] ... is not in this level"; e16 has no L-Shot-50 = standard_rifle).
- tools/add_weapons.py GAME loader/weapons: per campaign chapter one .bfw with the missing weapons and all they need (object types, archetypes, meshes, collision, materials, textures, sounds; found by name hash; donors m09_b, m07_c, m14_c). All chapters' name tables are the same. Sound ids stay sorted; vertex offsets in .ivd count from the file start, so they grow with the index part.
- patch.c wpn_check: when the game opens p5\<chapter>\world-materials.xmb, all files are checked (size, CRC-32) and written, or none. noweapons.txt = off (a chapter already changed: delete its xbox_hdd\p5 folder).
- Online: the lobby choice carries 0x2C (has the packs) or 0x2B; a mix = usual weapons for everybody. Made per PC by install.ps1 step 2c (weapons\made_v1.txt); game data, never distribute loader/weapons.
- Dec 15: Flint's scope clicks (padmap.h auto_zoom): counted (3 wait, 0.6 s), 50 ms on + 50 ms off, a trigger half let go counts as released (g_pad_tap); the game's 0.85 / 0.9 s wait between steps is patched out (zoom_hooks, 0x1223D6 and 0x122470): step-affecting, so online both PCs need the same version.

### Busy scenes at 60 fps (Dec 16, v0.135; user: "Smooth now")
- E23 (2,400-3,300 draws/frame) ran 23-28 fps, bfview 99% busy. Found by sampling the viewer thread from outside (suspend, read its position and first return address in our code, symbols from a /debug link). Removed:
  the panel's own timers (~9%: PM/PT slots now only every 8th frame, GPU timers every 64th command), glBufferSubData per draw (~9%: sring_put writes persistently mapped memory, 3 x 8 MB with fences; noringmap.txt at start = old),
  CMP normals cache of 512 entries thrashing and linear searches (now 4096 + hash chains, also vbuf_get), GetFileAttributesA("realquads.txt") at every terrain test (~3%). Result in the same scenes: ~56 fps.
- Then the driver's own worker thread was the limit (the wait shows up in the probe's glReadPixels; GPU only 33%), and the game filled the 32 MB queue (~5 frames late). do_draw_idx now sets only attributes that differ from the last
  indexed draw (g_va2, va2_forget / va2_leave: gl_pump forgets them before draws that use other arrays; oldattribs.txt live = all), and input.c lag_limit makes the game wait while more than 2 pictures are queued (solo only; nolagcap.txt).
  First look: 60 fps at 2,400-2,800 draws, only 4 s measured. Online the lag limit is not used.
- If it must go further: anything returning a value from OpenGL (glReadPixels, query results, fences) waits for the driver's worker thread.
