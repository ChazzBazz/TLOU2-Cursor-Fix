/*
 * TLOU2CursorFix - ReShade add-on for The Last of Us Part II Remastered (PC)
 *
 * Problem: opening any UI that uses the mouse pointer (weapon cross, pause menu, workbench) makes the
 * game show the Windows cursor on top of its G-Sync/VRR swap chain, which hitches and flickers on
 * some systems. The same UI on a controller never shows the Windows cursor and stays smooth.
 *
 * Fix: the Windows cursor is kept hidden while the game is focused, exactly like in controller mode,
 * and the same cursor image is drawn into the game's own frame through ReShade instead.
 *
 * No game code is modified. Two entries in the game's import table (ShowCursor, GetCursorInfo) are
 * redirected, both looked up by name, so nothing depends on a specific game version's addresses.
 *
 * Built without the Windows SDK or a C runtime, hence the hand-written declarations below.
 */

typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64;
typedef int i32; typedef long long i64; typedef u16 wch;
typedef void *H;
#define API __declspec(dllimport)
#define EXPORT __declspec(dllexport)

/* ---- Windows ---- */
typedef struct { i32 x, y; } POINT;
typedef struct { i32 l, t, r, b; } RECT;
typedef struct { u32 cb, flags; H cursor; POINT pos; } CURSORINFO;
typedef struct { i32 icon; u32 hx, hy; H mask, color; } ICONINFO;
typedef struct { i32 type, w, h, wb; u16 planes, bpp; void *bits; } BITMAP;
typedef struct { u32 size; i32 w, h; u16 planes, bpp; u32 comp, isize; i32 xp, yp; u32 used, imp; u32 pal[4]; } BMI;

API H    GetModuleHandleW(const wch *);
API i32  GetModuleHandleExW(u32, const wch *, H *);
API void *GetProcAddress(H, const char *);
API i32  VirtualProtect(void *, u64, u32, u32 *);
API u32  GetCurrentProcessId(void);
API u32  GetCurrentThreadId(void);
API u64  GetTickCount64(void);
API i32  QueryPerformanceCounter(i64 *);
API i32  QueryPerformanceFrequency(i64 *);
API i32  DisableThreadLibraryCalls(H);
API i32  ShowCursor(i32);
API i32  GetCursorInfo(CURSORINFO *);
API i32  GetCursorPos(POINT *);
API H    FindWindowW(const wch *, const wch *);
API i32  IsWindow(H);
API u32  GetWindowThreadProcessId(H, u32 *);
API H    GetForegroundWindow(void);
API i32  ScreenToClient(H, POINT *);
API i32  GetClientRect(H, RECT *);
API u64  GetClassLongPtrW(H, i32);
API H    LoadCursorW(H, const wch *);
API H    CopyImage(H, u32, i32, i32, u32);
API i32  DestroyCursor(H);
API i32  GetIconInfo(H, ICONINFO *);
API i32  PostMessageW(H, u32, u64, i64);
API short GetAsyncKeyState(i32);
API u32  GetDpiForWindow(H);
API i32  GetSystemMetricsForDpi(i32, u32);
API i32  wsprintfA(char *, const char *, ...);
API H    GetDC(H);
API i32  ReleaseDC(H, H);
API i32  GetObjectW(H, i32, void *);
API i32  GetDIBits(H, H, u32, u32, void *, BMI *, u32);
API i32  DeleteObject(H);

#define WM_GAME_REAPPLY_CURSOR 0x500 /* the game's own message: "re-evaluate cursor visibility" */
#define SM_CXCURSOR 13
#define GCLP_HCURSOR (-12)

/* ---- ReShade 6.9 (API 21, Dear ImGui table 19310). Offsets generated with offsetof() from the official headers. ---- */
#define RESHADE_API 21
#define IMGUI_TABLE 19310
#define EV_reshade_overlay 81
#define OFF_GetIO 0x0
#define OFF_GetForegroundDrawList 0x9a0
#define OFF_AddRectFilled 0xc28
#define OFF_Checkbox 0x398
#define OFF_SliderFloat 0x480
#define OFF_TextUnformatted 0x338
#define OFF_Separator 0x280
#define IO_DisplaySize 8
#define IO_MouseDrawCursor 113
typedef struct { float x, y; } V2;
#define FN(ret, off, ...) (*(ret(**)(__VA_ARGS__))(g_imgui + (off)))

EXPORT const char *NAME = "TLOU2 Cursor Fix";
EXPORT const char *DESCRIPTION = "Draws the mouse cursor inside the game's frame instead of using the Windows cursor, "
	"so G-Sync/VRR keeps working in the weapon cross, pause menu and workbench.";

static H g_self, g_reshade;
static const u8 *g_imgui;
static volatile i32 g_registered;

/* settings (stored in ReShade.ini, section [TLOU2CursorFix]) */
static u8 g_enabled = 1;
static i32 g_key = 0x79; /* F10 */
static float g_scale = 1.0f;

/* cursor state; written on the game's window thread, read on the render thread */
static volatile i32 g_want = 1;      /* the game wants a cursor on screen */
static volatile i32 g_osShown = 1;   /* the Windows cursor is really shown */
static volatile i32 g_synced;        /* state above has been forced at least once */
static volatile i32 g_lastDraw = -1; /* draw mode used by the last sync */
static volatile u64 g_heartbeat;     /* last time ReShade asked us to draw */
static H g_hwnd;
static u32 g_tid;

static const wch CLASSNAME[] = { 'T','h','e',' ','L','a','s','t',' ','o','f',' ','U','s',' ','P','a','r','t',' ','I','I',0 };

#if defined(_MSC_VER) && !defined(__clang__)
#pragma function(memset, memcpy)
#endif
void *memset(void *d, int c, u64 n) { volatile u8 *p = d; while (n--) *p++ = (u8)c; return d; }
void *memcpy(void *d, const void *s, u64 n) { volatile u8 *p = d; const u8 *q = s; while (n--) *p++ = *q++; return d; }
int _fltused = 1;

static void say(i32 level, const char *msg)
{
	void (*f)(H, i32, const char *) = GetProcAddress(g_reshade, "ReShadeLogMessage");
	if (f) f(g_self, level, msg);
}
static i32 cfg_get(const char *key, i32 def)
{
	char b[32]; u64 n = sizeof(b) - 1; i32 v = 0, i = 0;
	u8 (*f)(H, void *, const char *, const char *, char *, u64 *) = GetProcAddress(g_reshade, "ReShadeGetConfigValue");
	memset(b, 0, sizeof(b));
	if (!f || !f(g_self, 0, "TLOU2CursorFix", key, b, &n) || b[0] < '0' || b[0] > '9') return def;
	while (i < 9 && b[i] >= '0' && b[i] <= '9') v = v * 10 + (b[i++] - '0');
	return v;
}
static void cfg_set(const char *key, i32 v)
{
	char b[16];
	void (*f)(H, void *, const char *, const char *, const char *) = GetProcAddress(g_reshade, "ReShadeSetConfigValue");
	wsprintfA(b, "%d", v);
	if (f) f(g_self, 0, "TLOU2CursorFix", key, b);
}

/* ---- Cursor state ---- */
static H game_window(void)
{
	H w = g_hwnd; u32 pid = 0, tid;
	if (w && IsWindow(w)) return w;
	w = FindWindowW(CLASSNAME, 0);
	if (!w) return 0;
	tid = GetWindowThreadProcessId(w, &pid);
	if (pid != GetCurrentProcessId()) return 0;
	g_tid = tid; g_hwnd = w;
	return w;
}
/* Only hide the Windows cursor when the game is focused and ReShade is really drawing frames,
 * so there is always exactly one usable cursor. */
static i32 draw_mode(H w)
{
	return g_enabled && g_registered && GetForegroundWindow() == w && GetTickCount64() - g_heartbeat < 500;
}
/* Window thread only: ShowCursor keeps a counter per input queue. */
static void sync_os_cursor(H w)
{
	i32 draw = draw_mode(w), show = g_want && !draw, guard = 64;
	if (!g_synced || show != g_osShown)
	{
		if (show) while (ShowCursor(1) < 0 && --guard) {}
		else      while (ShowCursor(0) >= 0 && --guard) {}
		g_osShown = show;
		g_synced = 1;
	}
	g_lastDraw = draw;
}
static i32 on_window_thread(H *w)
{
	*w = game_window();
	return *w && GetCurrentThreadId() == g_tid;
}
static i32 my_ShowCursor(i32 show)
{
	H w;
	if (!on_window_thread(&w)) return ShowCursor(show);
	g_want = show != 0;
	sync_os_cursor(w);
	return show ? 0 : -1; /* what the game's "repeat until it took effect" loops wait for */
}
static i32 my_GetCursorInfo(CURSORINFO *ci)
{
	H w; i32 r;
	if (!on_window_thread(&w)) return GetCursorInfo(ci);
	sync_os_cursor(w);
	r = GetCursorInfo(ci);
	if (r) ci->flags = g_want ? 1 : 0;
	return r;
}

/* ---- Cursor image: any Windows cursor, converted to horizontal runs of equal colour ---- */
#define MAXDIM 128
#define MAXRUN 12000 /* 4 vertices each, stays below ImGui's 16-bit index limit */
typedef struct { u8 x, y, n, pad; u32 col; } Run;
static Run g_run[MAXRUN];
static i32 g_runs, g_hotx, g_hoty;
static u32 g_px[MAXDIM * MAXDIM * 2], g_mk[MAXDIM * MAXDIM * 2];
static H g_curSrc; static i32 g_curSize;

static i32 read_bits(H dc, H bmp, i32 w, i32 h, u32 *out)
{
	BMI bi; memset(&bi, 0, sizeof(bi));
	bi.size = 40; bi.w = w; bi.h = -h; bi.planes = 1; bi.bpp = 32;
	return GetDIBits(dc, bmp, 0, h, out, &bi, 0) == h;
}
static void capture_cursor(H src, i32 size)
{
	ICONINFO ii; BITMAP bm; H cur, dc; i32 w, h, x, y, i, n = 0, ok = 0, alpha = 0, mono;
	if (src == g_curSrc && size == g_curSize) return;

	cur = CopyImage(src, 2, size, size, 0x4000 /* reload at this size from the original resource */);
	if (!cur) cur = CopyImage(src, 2, size, size, 0);
	memset(&ii, 0, sizeof(ii));
	if (!GetIconInfo(cur ? cur : src, &ii)) { if (cur) DestroyCursor(cur); return; }

	mono = !ii.color;
	memset(&bm, 0, sizeof(bm));
	GetObjectW(mono ? ii.mask : ii.color, sizeof(bm), &bm);
	w = bm.w; h = mono ? bm.h / 2 : bm.h;
	dc = GetDC(0);
	if (w > 0 && h > 0 && w <= MAXDIM && h <= MAXDIM)
	{
		if (mono) ok = read_bits(dc, ii.mask, w, h * 2, g_mk);
		else ok = read_bits(dc, ii.color, w, h, g_px) && read_bits(dc, ii.mask, w, h, g_mk);
	}
	ReleaseDC(0, dc);
	if (ii.color) DeleteObject(ii.color);
	if (ii.mask) DeleteObject(ii.mask);
	if (cur) DestroyCursor(cur);
	if (!ok) return;

	if (!mono) for (i = 0; i < w * h; i++) alpha |= (g_px[i] >> 24) != 0;
	for (y = 0; y < h; y++) for (x = 0; x < w; x++)
	{
		u32 c, a, col; i = y * w + x;
		if (mono)
		{
			u32 and = g_mk[i] & 0xffffff, xor = g_mk[i + w * h] & 0xffffff;
			a = and && !xor ? 0 : 255; c = xor ? 0xffffff : 0;
		}
		else { c = g_px[i]; a = alpha ? c >> 24 : (g_mk[i] & 0xffffff) ? 0 : 255; }
		if (!a) continue;
		col = a << 24 | (c & 0xff) << 16 | (c & 0xff00) | (c >> 16 & 0xff); /* BGRA -> ImGui RGBA */
		if (n && g_run[n-1].y == y && g_run[n-1].x + g_run[n-1].n == x && g_run[n-1].col == col) { g_run[n-1].n++; continue; }
		if (n == MAXRUN) break;
		g_run[n].x = (u8)x; g_run[n].y = (u8)y; g_run[n].n = 1; g_run[n].col = col; n++;
	}
	g_runs = n; g_hotx = ii.hx; g_hoty = ii.hy; g_curSrc = src; g_curSize = size;
}
static void draw_cursor(H w, const u8 *io)
{
	POINT p; RECT r; V2 a, b; float sx, sy, ox, oy; i32 i, size, cw, ch; u32 dpi; H cur, dl;
	V2 disp = *(const V2 *)(io + IO_DisplaySize);
	if (!GetCursorPos(&p) || !ScreenToClient(w, &p) || !GetClientRect(w, &r)) return;
	cw = r.r - r.l; ch = r.b - r.t;
	if (cw <= 0 || ch <= 0 || p.x < 0 || p.y < 0 || p.x >= cw || p.y >= ch) return;

	cur = (H)GetClassLongPtrW(w, GCLP_HCURSOR); /* the game keeps this equal to its active cursor */
	if (!cur) cur = LoadCursorW(0, (const wch *)32512);
	dpi = GetDpiForWindow(w); if (!dpi) dpi = 96;
	size = (i32)(GetSystemMetricsForDpi(SM_CXCURSOR, dpi) * g_scale + 0.5f);
	if (size < 16) size = 16;
	if (size > MAXDIM) size = MAXDIM;
	capture_cursor(cur, size);

	sx = disp.x / (float)cw; sy = disp.y / (float)ch;
	ox = (float)(i32)(p.x * sx) - g_hotx; oy = (float)(i32)(p.y * sy) - g_hoty;
	dl = FN(H, OFF_GetForegroundDrawList, H)(0);
	if (!dl) return;
	for (i = 0; i < g_runs; i++)
	{
		a.x = ox + g_run[i].x; a.y = oy + g_run[i].y;
		b.x = a.x + g_run[i].n; b.y = a.y + 1.0f;
		FN(void, OFF_AddRectFilled, H, const V2 *, const V2 *, u32, float, i32)(dl, &a, &b, g_run[i].col, 0.0f, 0);
	}
}

/* ---- Frame-time statistics: 0 gameplay, 1 menus with Windows cursor, 2 menus with drawn cursor ---- */
#define BINS 2000 /* 0.1 ms each */
typedef struct { u32 frames, worst; u64 total; u32 bin[BINS]; } Stat; /* times in microseconds */
static Stat g_all[3], g_seg;
static i32 g_segKind = -1, g_logged;
static i64 g_freq, g_prev;
static const char *const KIND[3] = { "Gameplay (no cursor)", "Menus, Windows cursor", "Menus, drawn cursor" };

static void stat_add(Stat *s, u32 us)
{
	u32 b = us / 100; if (b >= BINS) b = BINS - 1;
	s->frames++; s->total += us; s->bin[b]++; if (us > s->worst) s->worst = us;
}
static void stat_text(char *out, const char *name, const Stat *s)
{
	u32 need = s->frames / 100 + 1, seen = 0, avg, low; i32 b = BINS;
	if (!s->frames) { wsprintfA(out, "%s: no data yet", name); return; }
	while (b > 0 && seen < need) seen += s->bin[--b];
	avg = (u32)(s->total / s->frames); low = (u32)b * 100 + 50; if (!avg) avg = 1;
	wsprintfA(out, "%s: %u frames, avg %u.%02u ms (%u fps), 1%% low %u fps, worst frame %u.%u ms", name, s->frames,
		avg / 1000, avg % 1000 / 10, 1000000 / avg, 1000000 / low, s->worst / 1000, s->worst % 1000 / 100);
}
static void stat_frame(i32 kind)
{
	i64 now, us; char b[256];
	QueryPerformanceCounter(&now);
	us = g_prev ? (now - g_prev) * 1000000 / g_freq : 0;
	g_prev = now;
	if (kind != g_segKind)
	{
		if (g_segKind > 0 && g_seg.frames >= 60 && g_logged < 300) { stat_text(b, KIND[g_segKind], &g_seg); say(3, b); g_logged++; }
		memset(&g_seg, 0, sizeof(g_seg));
		g_segKind = kind;
	}
	if (kind < 0 || us <= 0 || us > 1000000) return;
	stat_add(&g_seg, (u32)us); stat_add(&g_all[kind], (u32)us);
}

/* ---- ReShade callbacks (render thread) ---- */
static void on_overlay(void *runtime)
{
	static i32 keyDown; static u64 lastPost;
	const u8 *io = FN(const u8 *, OFF_GetIO, void)();
	H w = game_window(); u64 now = GetTickCount64(); i32 focused, draw, k;
	(void)runtime;
	g_heartbeat = now;
	if (!w) return;
	focused = GetForegroundWindow() == w;

	k = focused && g_key > 0 && (GetAsyncKeyState(g_key) & 0x8000) != 0;
	if (k && !keyDown)
	{
		g_enabled = !g_enabled;
		cfg_set("Enabled", g_enabled);
		say(3, g_enabled ? "Switched to the drawn cursor (fix on)." : "Switched to the Windows cursor (fix off).");
	}
	keyDown = k;

	/* Ask the game to re-evaluate its cursor on its own window thread when our mode changed. */
	draw = draw_mode(w);
	if (draw != g_lastDraw && now - lastPost > 100) { lastPost = now; PostMessageW(w, WM_GAME_REAPPLY_CURSOR, 0, 0); }

	stat_frame(!focused ? -1 : !g_want ? 0 : g_osShown ? 1 : 2);
	/* ReShade draws its own cursor while its menu is open */
	if (g_want && !g_osShown && focused && !io[IO_MouseDrawCursor]) draw_cursor(w, io);
}
static void on_settings(void *runtime)
{
	char b[256]; i32 i;
	(void)runtime;
	if (FN(u8, OFF_Checkbox, const char *, u8 *)("Draw cursor in the game's frame (fix on)", &g_enabled)) cfg_set("Enabled", g_enabled);
	if (FN(u8, OFF_SliderFloat, const char *, float *, float, float, const char *, i32)("Cursor size", &g_scale, 0.5f, 2.0f, "%.2fx", 0))
		cfg_set("SizePercent", (i32)(g_scale * 100.0f + 0.5f));
	wsprintfA(b, "Toggle key: %d (121 = F10, 0 = none). Change ToggleKey under [TLOU2CursorFix] in ReShade.ini, then restart.", g_key);
	FN(void, OFF_TextUnformatted, const char *, const char *)(b, 0);
	FN(void, OFF_Separator, void)();
	for (i = 0; i < 3; i++) { stat_text(b, KIND[i], &g_all[i]); FN(void, OFF_TextUnformatted, const char *, const char *)(b, 0); }
}

/* ---- Setup ---- */
static i32 streq_nocase(const char *a, const char *b)
{
	for (; *a && *b; a++, b++) { char x = *a, y = *b; if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; if (x != y) return 0; }
	return *a == *b;
}
static u64 *import_slot(const char *dll, const char *name)
{
	u8 *m = GetModuleHandleW(0); u8 *nt = m + *(u32 *)(m + 0x3c); u32 rva = *(u32 *)(nt + 24 + 112 + 8);
	u32 *d;
	if (!rva) return 0;
	for (d = (u32 *)(m + rva); d[3]; d += 5)
	{
		u64 *names, *slots; i32 i;
		if (!d[0] || !streq_nocase((char *)m + d[3], dll)) continue;
		names = (u64 *)(m + d[0]); slots = (u64 *)(m + d[4]);
		for (i = 0; names[i]; i++) if (!(names[i] >> 63) && streq_nocase((char *)m + (u32)names[i] + 2, name)) return &slots[i];
	}
	return 0;
}
static i32 redirect(u64 *slot, void *to)
{
	u32 old;
	if (!VirtualProtect(slot, 8, 4, &old)) return 0;
	*(volatile u64 *)slot = (u64)to;
	VirtualProtect(slot, 8, old, &old);
	return 1;
}

EXPORT u8 AddonInit(H self, H reshade)
{
	static i32 hooked;
	u8 (*reg)(H, u32) = GetProcAddress(reshade, "ReShadeRegisterAddon");
	void (*ev)(u32, void *) = GetProcAddress(reshade, "ReShadeRegisterEvent");
	void (*ov)(const char *, void *) = GetProcAddress(reshade, "ReShadeRegisterOverlay");
	const u8 *(*tab)(u32) = GetProcAddress(reshade, "ReShadeGetImGuiFunctionTable");
	u64 *show = import_slot("USER32.dll", "ShowCursor"), *info = import_slot("USER32.dll", "GetCursorInfo");
	H pin;

	if (!reg || !ev || !ov || !tab) return 0;
	g_self = self; g_reshade = reshade;
	if (!reg(self, RESHADE_API)) return 0;
	/* ReShade also loads into the game's helper programs (crash reporter etc.). Stay idle there. */
	if (!show || !info) return 1;
	g_imgui = tab(IMGUI_TABLE);
	if (!g_imgui) { say(1, "This ReShade version is too old, please update it to 6.9 or later."); return 0; }

	g_enabled = cfg_get("Enabled", 1) != 0;
	g_key = cfg_get("ToggleKey", 0x79);
	g_scale = cfg_get("SizePercent", 100) / 100.0f;
	if (g_scale < 0.5f) g_scale = 0.5f;
	if (g_scale > 2.0f) g_scale = 2.0f;
	cfg_set("Enabled", g_enabled); cfg_set("ToggleKey", g_key); cfg_set("SizePercent", (i32)(g_scale * 100.0f + 0.5f));
	QueryPerformanceFrequency(&g_freq);

	if (!hooked)
	{
		/* Stay in memory: ReShade may unload and reload add-ons while the redirected functions are in use. */
		if (!GetModuleHandleExW(1 | 4, (const wch *)&AddonInit, &pin)) return 0;
		if (!redirect(info, my_GetCursorInfo) || !redirect(show, my_ShowCursor)) { say(1, "Could not redirect the game's cursor functions."); return 0; }
		hooked = 1;
	}
	ev(EV_reshade_overlay, on_overlay);
	ov(0, on_settings);
	g_registered = 1;
	say(3, g_enabled ? "Ready, fix is on." : "Ready, fix is off.");
	return 1;
}
EXPORT void AddonUninit(H self, H reshade)
{
	void (*unreg)(H) = GetProcAddress(reshade, "ReShadeUnregisterAddon");
	g_registered = 0; /* the Windows cursor comes back the next time the game touches it */
	if (unreg) unreg(self);
}
i32 __stdcall DllMain(H self, u32 reason, void *reserved)
{
	(void)reserved;
	if (reason == 1) DisableThreadLibraryCalls(self);
	return 1;
}
