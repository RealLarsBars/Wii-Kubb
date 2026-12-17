/*
 * Wii Kubb - Step 2: playable 1v1 with Bullet Physics.
 *
 * Controls (the controlling team's controller, see port_for_team):
 *   GameCube: stick left/right = aim, stick up/down = arc (higher/flatter),
 *             L / R triggers = walk along your throwing line,
 *             X = switch baseline / advantage line,
 *             A = start power meter, A again = throw, START = quit
 *             Raising: stick left/right = pick end, A = raise, B = raise all
 *             Punishment kubb: stick moves the marker, A = place
 *   Wiimote (held upright): D-pad left/right = aim, D-pad up/down = arc,
 *             - / + = walk along your throwing line, 1 = baseline / advantage line,
 *             A = start power meter, A again = throw, HOME = quit
 *             Raising: D-pad left/right = pick end, A = raise, B = raise all
 *
 * Mirrored concepts (kass rule 10):
 *   - Team vs port: TEAM_A uses port 1, TEAM_B uses port 2. If nothing is
 *     plugged into port 2, port 1 plays both teams (pass the controller).
 *   - Left vs right: inputs are "thrower's right" and game.cpp converts to
 *     world x per team, so right always means right on screen.
 */
#include <gccore.h>
#include <wiiuse/wpad.h>
#include <ogc/lwp_watchdog.h>
#include <math.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>
#include "game.hpp"
#include "terrain.hpp"

#define FIFO_SIZE (256 * 1024)

static GXRModeObj *rmode;
static void *xfb[2];
static int fb_index;
static Mtx view;
static Mtx44 proj3d;

static const u8 TEAM_COLOR[2][3] = { { 220, 60, 50 }, { 50, 110, 230 } }; /* A red, B blue */

/* ---------- drawing helpers ---------- */

static inline void vtx(f32 x, f32 y, f32 z, u8 r, u8 g, u8 b, u8 a = 255) {
	GX_Position3f32(x, y, z);
	GX_Color4u8(r, g, b, a);
}
static inline u8 shade(u8 c, f32 k) { return (u8)(c * k); }

/* Box centred on the origin of the current model matrix, with baked face shading. */
static void box(f32 w, f32 h, f32 d, u8 r, u8 g, u8 b) {
	f32 x0 = -w / 2, x1 = w / 2, y0 = -h / 2, y1 = h / 2, z0 = -d / 2, z1 = d / 2;
	const f32 k[6] = { 1.0f, 0.45f, 0.80f, 0.70f, 0.60f, 0.90f };
	GX_Begin(GX_QUADS, GX_VTXFMT0, 24);
	vtx(x0, y1, z0, r, g, b); vtx(x1, y1, z0, r, g, b); vtx(x1, y1, z1, r, g, b); vtx(x0, y1, z1, r, g, b);
	u8 R = shade(r, k[1]), G = shade(g, k[1]), B = shade(b, k[1]);
	vtx(x0, y0, z1, R, G, B); vtx(x1, y0, z1, R, G, B); vtx(x1, y0, z0, R, G, B); vtx(x0, y0, z0, R, G, B);
	R = shade(r, k[2]); G = shade(g, k[2]); B = shade(b, k[2]);
	vtx(x0, y1, z1, R, G, B); vtx(x1, y1, z1, R, G, B); vtx(x1, y0, z1, R, G, B); vtx(x0, y0, z1, R, G, B);
	R = shade(r, k[3]); G = shade(g, k[3]); B = shade(b, k[3]);
	vtx(x1, y1, z0, R, G, B); vtx(x0, y1, z0, R, G, B); vtx(x0, y0, z0, R, G, B); vtx(x1, y0, z0, R, G, B);
	R = shade(r, k[4]); G = shade(g, k[4]); B = shade(b, k[4]);
	vtx(x1, y1, z1, R, G, B); vtx(x1, y1, z0, R, G, B); vtx(x1, y0, z0, R, G, B); vtx(x1, y0, z1, R, G, B);
	R = shade(r, k[5]); G = shade(g, k[5]); B = shade(b, k[5]);
	vtx(x0, y1, z0, R, G, B); vtx(x0, y1, z1, R, G, B); vtx(x0, y0, z1, R, G, B); vtx(x0, y0, z0, R, G, B);
	GX_End();
}

/* 8-sided prism along Y, for batons. */
static void cylinder(f32 r, f32 h, u8 cr, u8 cg, u8 cb) {
	const int N = 8;
	GX_Begin(GX_QUADS, GX_VTXFMT0, N * 4);
	for (int i = 0; i < N; i++) {
		f32 a0 = i * 2 * M_PI / N, a1 = (i + 1) * 2 * M_PI / N;
		f32 k = 0.6f + 0.4f * fabsf(cosf((a0 + a1) / 2 - 0.8f));
		u8 R = shade(cr, k), G = shade(cg, k), B = shade(cb, k);
		vtx(r * cosf(a0), -h / 2, r * sinf(a0), R, G, B);
		vtx(r * cosf(a1), -h / 2, r * sinf(a1), R, G, B);
		vtx(r * cosf(a1), h / 2, r * sinf(a1), R, G, B);
		vtx(r * cosf(a0), h / 2, r * sinf(a0), R, G, B);
	}
	GX_End();
	for (int s = -1; s <= 1; s += 2) {
		GX_Begin(GX_TRIANGLEFAN, GX_VTXFMT0, N);
		for (int i = 0; i < N; i++) {
			f32 a = i * 2 * M_PI / N;
			vtx(r * cosf(a), s * h / 2, r * sinf(a), shade(cr, 0.85f), shade(cg, 0.85f), shade(cb, 0.85f));
		}
		GX_End();
	}
}

static void flat_quad(f32 x0, f32 z0, f32 x1, f32 z1, f32 y, u8 r, u8 g, u8 b, u8 a = 255) {
	GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
	vtx(x0, y, z0, r, g, b, a); vtx(x1, y, z0, r, g, b, a); vtx(x1, y, z1, r, g, b, a); vtx(x0, y, z1, r, g, b, a);
	GX_End();
}

static void load_model(const Pose &p) {
	Mtx m, mv;
	for (int r = 0; r < 3; r++)
		for (int c = 0; c < 4; c++) m[r][c] = p.m[r][c];
	guMtxConcat(view, m, mv);
	GX_LoadPosMtxImm(mv, GX_PNMTX0);
}

static void load_world() { GX_LoadPosMtxImm(view, GX_PNMTX0); }

/* ---------- the lawn ---------- */

/* Grass blade texture: 64x64 greyscale (I8, 4 KB), tinted by vertex colour (perf P3). */
static u8 grass_tex[64 * 64] ATTRIBUTE_ALIGN(32);
static GXTexObj grass_obj;

static u32 tex_hash(u32 n) { n = (n ^ 61) ^ (n >> 16); n *= 9; n ^= n >> 4; n *= 0x27d4eb2d; n ^= n >> 15; return n; }

static void build_grass_texture() {
	static u8 img[64 * 64];
	for (int i = 0; i < 64 * 64; i++) img[i] = 175 + (tex_hash(i) % 30);  /* soil-and-blade speckle */
	/* Blades: short slanted strokes, lighter and darker, wrapping at the edges so the tile repeats. */
	for (int b = 0; b < 420; b++) {
		u32 h = tex_hash(b * 7919 + 17);
		int x = h % 64, y = (h >> 8) % 64, len = 3 + (h >> 16) % 6;
		int slant = (int)((h >> 20) % 3) - 1;
		u8 v = ((h >> 24) & 1) ? 235 : 135;
		for (int k = 0; k < len; k++) {
			int px = (x + (k * slant) / 3 + 64) % 64, py = (y + k) % 64;
			img[py * 64 + px] = v;
		}
	}
	/* GX I8 textures are stored in 8x4 texel tiles. */
	int o = 0;
	for (int by = 0; by < 64; by += 4)
		for (int bx = 0; bx < 64; bx += 8)
			for (int y = 0; y < 4; y++)
				for (int x = 0; x < 8; x++) grass_tex[o++] = img[(by + y) * 64 + bx + x];
	DCFlushRange(grass_tex, sizeof(grass_tex));
	GX_InitTexObj(&grass_obj, grass_tex, 64, 64, GX_TF_I8, GX_REPEAT, GX_REPEAT, GX_FALSE);
}

/* Draw modes. Every draw picks one, so no texture state leaks (lesson B1). */
static void use_grass_texture() {
	Mtx tm = { { 2.5f, 0, 0, 0 }, { 0, 0, 2.5f, 0 }, { 0, 0, 0, 0 } };  /* one tile per 40 cm */
	GX_SetNumTexGens(1);
	GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_POS, GX_TEXMTX0);
	GX_LoadTexMtxImm(tm, GX_TEXMTX0, GX_MTX2x4);
	GX_LoadTexObj(&grass_obj, GX_TEXMAP0);
	GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
	GX_SetTevOp(GX_TEVSTAGE0, GX_MODULATE);
}

static void use_vertex_colour() {
	GX_SetNumTexGens(0);
	GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0);
	GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
}

/* Drawn lawn height: the grass map's bumps, scaled down to match flat physics (perf P10). */
static f32 lawn_y(f32 x, f32 z) { return terrain::height(x, z) * terrain::VISUAL_BUMP_SCALE; }

static void lawn_vertex(f32 x, f32 z) {
	f32 l = terrain::lush(x, z);
	/* Worn = dry yellow-brown, lush = deep green; mowing stripes every metre; per-spot jitter. */
	f32 r = 150 + (66 - 150) * l, g = 146 + (160 - 146) * l, b = 82 + (54 - 82) * l;
	int stripe = ((int)floorf((z + 11.0f) / 1.0f)) & 1;
	f32 k = (fabsf(x) < 6 && fabsf(z) < 9) ? (stripe ? 1.07f : 0.94f) : 1.0f;
	k *= 0.93f + (tex_hash((u32)((x + 8) * 40) * 977 + (u32)((z + 11) * 40)) % 15) / 100.0f;
	GX_Position3f32(x, lawn_y(x, z), z);
	GX_Color4u8((u8)fminf(255, r * k), (u8)fminf(255, g * k), (u8)fminf(255, b * k), 255);
}

static void *lawn_dl, *lines_dl;
static u32 lawn_dl_size, lines_dl_size;

static void record_lawn() {
	using namespace terrain;
	for (int iz = 0; iz < NZ - 1; iz++) {
		GX_Begin(GX_TRIANGLESTRIP, GX_VTXFMT0, NX * 2);
		for (int ix = 0; ix < NX; ix++) {
			f32 x = X0 + ix * CELL;
			lawn_vertex(x, Z0 + iz * CELL);
			lawn_vertex(x, Z0 + (iz + 1) * CELL);
		}
		GX_End();
	}
}

/* A painted line from (x0,z0) to (x1,z1), following the drawn bumps. */
static void line_strip(f32 x0, f32 z0, f32 x1, f32 z1, f32 w) {
	f32 dx = x1 - x0, dz = z1 - z0, len = sqrtf(dx * dx + dz * dz);
	int n = (int)(len / 0.25f) + 1;
	f32 px = -dz / len * w / 2, pz = dx / len * w / 2;
	GX_Begin(GX_TRIANGLESTRIP, GX_VTXFMT0, (n + 1) * 2);
	for (int i = 0; i <= n; i++) {
		f32 t = (f32)i / n, x = x0 + dx * t, z = z0 + dz * t;
		vtx(x + px, lawn_y(x + px, z + pz) + 0.004f, z + pz, 238, 238, 232);
		vtx(x - px, lawn_y(x - px, z - pz) + 0.004f, z - pz, 238, 238, 232);
	}
	GX_End();
}

static void record_lines() {
	const f32 L = PITCH_HALF_LEN, W = PITCH_HALF_WID, w = 0.04f;
	line_strip(-W, -L, -W, L, w);
	line_strip(W, -L, W, L, w);
	line_strip(-W, -L, W, -L, w);
	line_strip(-W, L, W, L, w);
	line_strip(-W, 0, W, 0, w);
}

static void *record_dl(void (*fn)(), u32 cap, u32 *size) {
	void *dl = memalign(32, cap);
	memset(dl, 0, cap);
	DCInvalidateRange(dl, cap);
	GX_BeginDispList(dl, cap);
	fn();
	*size = GX_EndDispList();
	return dl;
}

/* Lawn and lines never move: recorded once into display lists (perf P1). */
static void build_scene_display_list() {
	terrain::build();
	build_grass_texture();
	/* 88 strips x 130 vertices x 16 bytes ~ 183 KB. Indexed arrays would shrink it (perf P11). */
	lawn_dl = record_dl(record_lawn, 192 * 1024, &lawn_dl_size);
	lines_dl = record_dl(record_lines, 16 * 1024, &lines_dl_size);
}

static void draw_lawn() {
	load_world();
	use_grass_texture();
	GX_CallDispList(lawn_dl, lawn_dl_size);
	use_vertex_colour();
	GX_CallDispList(lines_dl, lines_dl_size);
}

/* ---------- video setup ---------- */

static void init_video() {
	VIDEO_Init();
	rmode = VIDEO_GetPreferredMode(NULL);
	xfb[0] = MEM_K0_TO_K1(SYS_AllocateFramebuffer(rmode));
	xfb[1] = MEM_K0_TO_K1(SYS_AllocateFramebuffer(rmode));
	VIDEO_Configure(rmode);
	VIDEO_SetNextFramebuffer(xfb[0]);
	VIDEO_SetBlack(FALSE);
	VIDEO_Flush();
	VIDEO_WaitVSync();
	if (rmode->viTVMode & VI_NON_INTERLACE) VIDEO_WaitVSync();

	void *gp_fifo = memalign(32, FIFO_SIZE);
	memset(gp_fifo, 0, FIFO_SIZE);
	GX_Init(gp_fifo, FIFO_SIZE);

	GXColor sky = { 140, 190, 235, 255 };
	GX_SetCopyClear(sky, 0x00ffffff);
	GX_SetViewport(0, 0, rmode->fbWidth, rmode->efbHeight, 0, 1);
	f32 yscale = GX_GetYScaleFactor(rmode->efbHeight, rmode->xfbHeight);
	u32 xfbHeight = GX_SetDispCopyYScale(yscale);
	GX_SetScissor(0, 0, rmode->fbWidth, rmode->efbHeight);
	GX_SetDispCopySrc(0, 0, rmode->fbWidth, rmode->efbHeight);
	GX_SetDispCopyDst(rmode->fbWidth, xfbHeight);
	GX_SetCopyFilter(rmode->aa, rmode->sample_pattern, GX_TRUE, rmode->vfilter);
	GX_SetFieldMode(rmode->field_rendering, ((rmode->viHeight == 2 * rmode->xfbHeight) ? GX_ENABLE : GX_DISABLE));
	GX_SetPixelFmt(rmode->aa ? GX_PF_RGB565_Z16 : GX_PF_RGB8_Z24, GX_ZC_LINEAR);
	GX_SetCullMode(GX_CULL_NONE);
	GX_CopyDisp(xfb[0], GX_TRUE);
	GX_SetDispCopyGamma(GX_GM_1_0);

	GX_ClearVtxDesc();
	GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
	GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);

	GX_SetNumChans(1);
	GX_SetNumTexGens(0);
	GX_SetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
	GX_SetNumTevStages(1);
	GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0);
	GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
	GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
	GX_SetColorUpdate(GX_TRUE);

	f32 aspect = (CONF_GetAspectRatio() == CONF_ASPECT_16_9) ? 16.0f / 9.0f : 4.0f / 3.0f;
	guPerspective(proj3d, 45, aspect, 0.05f, 100.0f);
}

/* ---------- input ---------- */

static u32 gc_mask;

static bool port_connected(int port) {
	u32 type;
	return ((gc_mask >> port) & 1) || WPAD_Probe(port, &type) == WPAD_ERR_NONE;
}

static int port_for_team(int team) {
	if (team == TEAM_B && !port_connected(1)) return 0; /* one controller: pass it around */
	return team;
}

static Input read_input(int port) {
	Input in = { 0, 0, 0, false, false, false };
	s8 sx = PAD_StickX(port), sy = PAD_StickY(port);
	u32 gh = PAD_ButtonsHeld(port), gd = PAD_ButtonsDown(port);
	u32 wh = WPAD_ButtonsHeld(port), wd = WPAD_ButtonsDown(port);
	if (abs(sx) > 18) in.aim_axis += sx / 100.0f;
	if (abs(sy) > 18) in.arc_axis += sy / 100.0f;
	if (gh & PAD_TRIGGER_L) in.move_axis -= 1;
	if (gh & PAD_TRIGGER_R) in.move_axis += 1;
	if (wh & WPAD_BUTTON_LEFT) in.aim_axis -= 1;
	if (wh & WPAD_BUTTON_RIGHT) in.aim_axis += 1;
	if (wh & WPAD_BUTTON_UP) in.arc_axis += 1;
	if (wh & WPAD_BUTTON_DOWN) in.arc_axis -= 1;
	if (wh & WPAD_BUTTON_MINUS) in.move_axis -= 1;
	if (wh & WPAD_BUTTON_PLUS) in.move_axis += 1;
	in.press_a = (gd & PAD_BUTTON_A) || (wd & WPAD_BUTTON_A);
	in.press_b = (gd & PAD_BUTTON_B) || (wd & WPAD_BUTTON_B);
	in.press_x = (gd & PAD_BUTTON_X) || (wd & WPAD_BUTTON_1);
	if (in.aim_axis > 1) in.aim_axis = 1;
	if (in.aim_axis < -1) in.aim_axis = -1;
	if (in.arc_axis > 1) in.arc_axis = 1;
	if (in.arc_axis < -1) in.arc_axis = -1;
	return in;
}

/* ---------- camera ---------- */

static guVector cam_eye = { 0, 3, -7 }, cam_at = { 0, 0, 0 };

static void lerp_vec(guVector &a, const guVector &b, f32 k) {
	a.x += (b.x - a.x) * k; a.y += (b.y - a.y) * k; a.z += (b.z - a.z) * k;
}

static void update_camera(const KubbGame &g, f32 t) {
	guVector eye, at;
	V3 h = g.aim_heading();
	f32 k = 0.12f;
	if (g.phase == PH_FLIGHT && g.active_body()) {
		V3 b = g.position(g.active_body());
		eye.x = b.x - h.x * 2.8f; eye.y = 1.4f; eye.z = b.z - h.z * 2.8f;
		at.x = b.x + h.x * 2; at.y = 0.2f; at.z = b.z + h.z * 2;
		k = 0.08f;
	} else if (g.phase == PH_RAISE || g.phase == PH_PUNISH) {
		/* Look down on the defender's half from behind the defender's baseline. */
		int d = g.defender();
		V3 f = g.cursor;
		if (g.phase == PH_RAISE && g.raise_target()) f = g.position(g.raise_target()->body);
		f32 dir = KubbGame::team_dir(d);
		eye.x = f.x; eye.y = 2.2f; eye.z = f.z - dir * 2.0f;
		at.x = f.x; at.y = 0; at.z = f.z;
	} else if (g.phase == PH_GAME_OVER) {
		eye.x = sinf(t * 0.3f) * 6; eye.y = 3; eye.z = cosf(t * 0.3f) * 6;
		at.x = 0; at.y = 0.2f; at.z = 0;
		k = 0.03f;
	} else {
		V3 rp = g.release_point();
		eye.x = rp.x - h.x * 2.2f; eye.y = 1.5f; eye.z = rp.z - h.z * 2.2f;
		at.x = rp.x + h.x * 7; at.y = 0; at.z = rp.z + h.z * 7;
	}
	lerp_vec(cam_eye, eye, k);
	lerp_vec(cam_at, at, k);
	guVector up = { 0, 1, 0 };
	guLookAt(view, &cam_eye, &up, &cam_at);
}

/* ---------- scene ---------- */

static void draw_piece(const KubbGame &g, const Piece &p, bool king) {
	if (!p.active) return;
	load_model(g.pose(p.body));
	if (king) {
		/* Body plus a darker crown, together exactly KING_H tall like the physics box. */
		const f32 crown = 0.04f;
		Pose bp = g.pose(p.body);
		for (int r = 0; r < 3; r++) bp.m[r][3] -= bp.m[r][1] * (crown / 2);
		load_model(bp);
		box(p.w, p.h - crown, p.w, 225, 185, 120);
		Pose cp = g.pose(p.body);
		for (int r = 0; r < 3; r++) cp.m[r][3] += cp.m[r][1] * ((p.h - crown) / 2);
		load_model(cp);
		box(p.w * 0.6f, crown, p.w * 0.6f, 150, 105, 55);
	} else {
		box(p.w, p.h, p.w, 205, 165, 105);
	}
}

/* Dotted line along the aim on the grass. Shows direction only, not where it lands. */
static void draw_aim_guide(const KubbGame &g) {
	V3 rp = g.release_point(), h = g.aim_heading();
	const u8 *c = TEAM_COLOR[g.attacker];
	load_world();
	/* Short on purpose (Alex, 2026-12-17): it shows the direction, you judge the distance. */
	for (int i = 1; i <= 4; i++) {
		f32 d = 0.3f + i * 0.3f;
		f32 x = rp.x + h.x * d, z = rp.z + h.z * d;
		flat_quad(x - 0.03f, z - 0.03f, x + 0.03f, z + 0.03f, lawn_y(x, z) + 0.008f, c[0], c[1], c[2], 200);
	}
}

/* Stakes, advantage line, raise footprints and the punishment marker. */
static void draw_stakes_and_markers(const KubbGame &g) {
	for (int i = 0; i < NUM_STAKES; i++) {
		V3 p = KubbGame::stake_pos(i);
		Pose sp = { { { 1, 0, 0, p.x }, { 0, 1, 0, STAKE_H / 2 }, { 0, 0, 1, p.z } } };
		load_model(sp);
		cylinder(STAKE_R, STAKE_H, 235, 235, 225);
	}
	load_world();
	if (!g.tossing && g.has_advantage && (g.phase == PH_AIM || g.phase == PH_METER)) {
		const u8 *c = TEAM_COLOR[g.attacker];
		u8 a = g.use_advantage && !g.must_throw_from_baseline() ? 230 : 90;
		flat_quad(-PITCH_HALF_WID, g.advantage_z - 0.015f, PITCH_HALF_WID, g.advantage_z + 0.015f, 0.007f, c[0], c[1], c[2], a);
	}
	if (g.phase == PH_RAISE && g.raise_target()) {
		Footprint fp[2];
		g.footprints(*g.raise_target(), fp);
		const u8 *c = TEAM_COLOR[g.defender()];
		for (int s = 0; s < 2; s++) {
			if (!fp[s].valid) continue;
			f32 r = (s == g.raise_choice) ? 0.06f : 0.035f;
			u8 a = (s == g.raise_choice) ? 240 : 120;
			flat_quad(fp[s].pos.x - r, fp[s].pos.z - r, fp[s].pos.x + r, fp[s].pos.z + r, 0.008f, c[0], c[1], c[2], a);
		}
	}
	if (g.phase == PH_PUNISH) {
		bool ok = g.punish_spot_ok(g.cursor);
		f32 r = 0.05f;
		flat_quad(g.cursor.x - r, g.cursor.z - r, g.cursor.x + r, g.cursor.z + r, 0.008f, ok ? 60 : 230, ok ? 220 : 50, 60, 230);
	}
}

/* ---------- HUD (2D, 640x480 virtual) ---------- */

static void hud_rect(f32 x, f32 y, f32 w, f32 h, u8 r, u8 g, u8 b, u8 a = 255) {
	GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
	vtx(x, y, 0, r, g, b, a); vtx(x + w, y, 0, r, g, b, a);
	vtx(x + w, y + h, 0, r, g, b, a); vtx(x, y + h, 0, r, g, b, a);
	GX_End();
}

static void draw_hud(const KubbGame &g, f32 frame_ms, f32 budget_ms) {
	Mtx44 ortho;
	Mtx id;
	guOrtho(ortho, 0, 479, 0, 639, 0, 300);
	GX_LoadProjectionMtx(ortho, GX_ORTHOGRAPHIC);
	guMtxIdentity(id);
	guMtxTransApply(id, id, 0, 0, -50);
	GX_LoadPosMtxImm(id, GX_PNMTX0);
	GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
	use_vertex_colour();

	/* Team panels: TEAM_A top-left, TEAM_B top-right. Kubbs left standing below each. */
	for (int t = 0; t < NUM_TEAMS; t++) {
		const u8 *c = TEAM_COLOR[t];
		f32 x = (t == TEAM_A) ? 40 : 600 - 110;
		bool att = (g.attacker == t);
		if (att) hud_rect(x - 4, 26, 118, 52, 255, 255, 255, 220);
		hud_rect(x, 30, 110, 22, c[0], c[1], c[2]);
		/* One block per kubb this team still has to defend (baseline + field). */
		int n = g.standing_kubbs(t);
		for (int i = 0; i < n; i++) hud_rect(x + 2 + i * 11, 56, 8, 18, 205, 165, 105);
	}

	/* Batons left for the attacker, bottom-left. */
	const u8 *ac = TEAM_COLOR[g.attacker];
	if (g.tossing) {
		/* Kubbs still to toss: short wide blocks. */
		for (int i = 0; i < g.toss_count; i++) hud_rect(44 + i * 16, 418, 10, 22, 205, 165, 105);
	} else {
		for (int i = 0; i < g.batons_left; i++) hud_rect(44 + i * 16, 400, 8, 40, ac[0], ac[1], ac[2]);
	}
	/* Raise / punish: a band in the defender's colour says whose turn it is. */
	if (g.phase == PH_RAISE || g.phase == PH_PUNISH) {
		const u8 *dc = TEAM_COLOR[g.defender()];
		hud_rect(0, 440, 640, 10, dc[0], dc[1], dc[2], 200);
	}

	/* Arc indicator: small bar bottom-left above batons. */
	f32 arc01 = (g.arc - ARC_MIN) / (ARC_MAX - ARC_MIN);
	hud_rect(44, 380, 100, 8, 40, 40, 40, 180);
	hud_rect(44, 380, 100 * arc01, 8, 240, 240, 240);

	/* Power meter, bottom-right. */
	if (g.phase == PH_METER || g.phase == PH_AIM) {
		hud_rect(570, 290, 26, 154, 30, 30, 30, 200);
		f32 m = (g.phase == PH_METER) ? g.meter : 0;
		hud_rect(573, 293 + 148 * (1 - m), 20, 148 * m, (u8)(80 + 175 * m), (u8)(220 - 140 * m), 60);
	}

	if (g.phase == PH_TURN_CHANGE) {
		const u8 *nc = TEAM_COLOR[1 - g.attacker];
		hud_rect(0, 210, 640, 60, nc[0], nc[1], nc[2], 170);
	}
	if (g.phase == PH_GAME_OVER) {
		const u8 *wc = TEAM_COLOR[g.winner];
		hud_rect(0, 0, 640, 480, wc[0], wc[1], wc[2], 90);
		/* King icon in the middle; crossed out if the loser toppled it early. */
		hud_rect(300, 180, 40, 100, 225, 185, 120);
		hud_rect(310, 165, 20, 15, 150, 105, 55);
		if (g.result == RESULT_KING_EARLY) {
			hud_rect(260, 225, 120, 10, 30, 30, 30);
		}
	}

	/* Frame-time meter (perf P6): bar length = CPU ms this frame, white tick = frame budget. */
	f32 px = 6.0f; /* pixels per ms */
	hud_rect(40, 455, budget_ms * px, 6, 40, 40, 40, 160);
	hud_rect(40, 455, frame_ms * px, 6, frame_ms > budget_ms ? 255 : 80, frame_ms > budget_ms ? 60 : 230, 80);
	hud_rect(40 + budget_ms * px, 451, 2, 14, 255, 255, 255);
}

/*
 * Console buttons (bug B4: without these, the power button, the reset button
 * and Dolphin's Stop did nothing and the console had to be hard shut down).
 * Dolphin's Stop sends a power-button press, so handling power fixes both.
 * Callbacks run in interrupt context: only set flags here.
 */
static volatile bool power_pressed = false, reset_pressed = false;
static void on_power_button() { power_pressed = true; }
static void on_reset_button(u32 irq, void *ctx) { reset_pressed = true; }
static void on_wiimote_power(s32 chan) { power_pressed = true; }

static void install_button_handlers() {
	SYS_SetPowerCallback(on_power_button);
	SYS_SetResetCallback(on_reset_button);
	WPAD_SetPowerButtonCallback(on_wiimote_power);
}

/*
 * The only place a frame is shown. GX_CopyDisp(..., GX_TRUE) clears the depth
 * buffer only while Z updates are enabled, so Z writes must be switched back on
 * here: the HUD turns them off. (Bug 1, 2026-12-17: depth from old frames
 * piled up and the 3D scene broke apart.)
 */
static void end_frame() {
	GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
	GX_SetColorUpdate(GX_TRUE);
	GX_DrawDone();
	fb_index ^= 1;
	GX_CopyDisp(xfb[fb_index], GX_TRUE);
	VIDEO_SetNextFramebuffer(xfb[fb_index]);
	VIDEO_Flush();
	VIDEO_WaitVSync();
}

int main(int argc, char **argv) {
	init_video();
	PAD_Init();
	WPAD_Init();
	install_button_handlers();  /* after WPAD_Init, which resets the Wiimote callback */
	build_scene_display_list();

	static KubbGame game;  /* static: Bullet world lives for the whole run */
	const f32 dt = (VIDEO_GetCurrentTvMode() == VI_PAL) ? 1.0f / 50.0f : 1.0f / 60.0f;
	f32 t = 0, frame_ms = 0;

	for (;;) {
		u64 t0 = gettime();
		gc_mask = PAD_ScanPads();
		WPAD_ScanPads();

		/* Power (console, Wiimote, or Dolphin's Stop): switch off with one press. */
		if (power_pressed) {
			WPAD_Shutdown();
			SYS_ResetSystem(SYS_POWEROFF, 0, 0);
		}
		/* Reset button: back to the Homebrew Channel. */
		bool quit = reset_pressed;
		for (int i = 0; i < 4; i++) {
			if (PAD_ButtonsDown(i) & PAD_BUTTON_START) quit = true;
			if (WPAD_ButtonsDown(i) & WPAD_BUTTON_HOME) quit = true;
		}
		if (quit) break;

		int team = (game.phase == PH_GAME_OVER) ? TEAM_A : game.controlling_team();
		Input in = read_input(port_for_team(team));
		if (game.phase == PH_GAME_OVER && !in.press_a) in = read_input(port_for_team(TEAM_B));
		game.input(in, dt);
		game.step(dt);
		t += dt;

		update_camera(game, t);
		GX_LoadProjectionMtx(proj3d, GX_PERSPECTIVE);
		GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
		draw_lawn();

		for (int tm = 0; tm < NUM_TEAMS; tm++)
			for (int i = 0; i < KUBBS_PER_TEAM; i++) draw_piece(game, game.kubbs[tm * KUBBS_PER_TEAM + i], false);
		draw_piece(game, game.king, true);
		for (int i = 0; i < MAX_BATONS; i++) {
			const Piece &b = game.batons[i];
			if (!b.active) continue;
			load_model(game.pose(b.body));
			cylinder(BATON_R, BATON_LEN, 190, 150, 95);
		}
		if (game.phase == PH_AIM || game.phase == PH_METER) draw_aim_guide(game);
		draw_stakes_and_markers(game);

		frame_ms = ticks_to_microsecs(gettime() - t0) / 1000.0f;
		draw_hud(game, frame_ms, dt * 1000.0f);

		end_frame();
	}

	WPAD_Shutdown();
	return 0;
}
