/*
 * Wii Kubb - Step 1 test build
 *
 * Shows a 3D Kubb pitch (grass, lines, 10 baseline kubbs, the king) and a
 * controller check row so we can confirm video, GameCube controllers and
 * Wiimotes all work on real hardware.
 *
 * Controls (any connected controller):
 *   GameCube: control stick = orbit / zoom camera, A = light your port's cube,
 *             START = exit to the Homebrew Channel
 *   Wiimote:  D-pad = orbit / zoom camera, A = light your port's cube,
 *             HOME = exit to the Homebrew Channel
 *
 * Mirrored concepts (kass rule 10):
 *   - Port vs player: cubes are indexed by PORT (GC port 1-4, Wiimote 1-4),
 *     not by player. Players come later.
 *   - Baseline sides: SIDE_A is at z = -PITCH_HALF_LEN, SIDE_B at
 *     z = +PITCH_HALF_LEN. Both are drawn by the same loop with a sign flip.
 *   - Left vs right: GC ports sit on the left of the indicator row, Wiimotes
 *     on the right.
 */
#include <gccore.h>
#include <wiiuse/wpad.h>
#include <math.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>

#define FIFO_SIZE (256 * 1024)

/* Pitch dimensions in metres (championship pitch is 5 m x 8 m). */
#define PITCH_HALF_WID 2.5f
#define PITCH_HALF_LEN 4.0f

/* Piece sizes in metres. */
#define KUBB_W 0.07f
#define KUBB_H 0.15f
#define KING_W 0.09f
#define KING_H 0.30f

#define KUBBS_PER_SIDE 5
#define NUM_PORTS 4

static GXRModeObj *rmode;
static void *xfb[2];
static int fb_index;
static Mtx view;

/* Static scenery is recorded once into a display list (performance idea P1). */
static void *scene_dl;
static u32 scene_dl_size;

static void set_vertex_format(void) {
	GX_ClearVtxDesc();
	GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
	GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
}

static inline void vtx(f32 x, f32 y, f32 z, u8 r, u8 g, u8 b) {
	GX_Position3f32(x, y, z);
	GX_Color4u8(r, g, b, 255);
}

static inline u8 shade(u8 c, f32 k) { return (u8)(c * k); }

/*
 * Axis-aligned box with its base centred at (cx, 0 + cy, cz).
 * Uses baked per-face shading instead of hardware lighting (cheap: no
 * normals, no light setup).
 */
static void box(f32 cx, f32 cy, f32 cz, f32 w, f32 h, f32 d, u8 r, u8 g, u8 b) {
	f32 x0 = cx - w / 2, x1 = cx + w / 2;
	f32 y0 = cy, y1 = cy + h;
	f32 z0 = cz - d / 2, z1 = cz + d / 2;

	GX_Begin(GX_QUADS, GX_VTXFMT0, 24);
	/* top */
	vtx(x0, y1, z0, r, g, b); vtx(x1, y1, z0, r, g, b);
	vtx(x1, y1, z1, r, g, b); vtx(x0, y1, z1, r, g, b);
	/* bottom */
	{ u8 R = shade(r, .45f), G = shade(g, .45f), B = shade(b, .45f);
	vtx(x0, y0, z1, R, G, B); vtx(x1, y0, z1, R, G, B);
	vtx(x1, y0, z0, R, G, B); vtx(x0, y0, z0, R, G, B); }
	/* front (+z) */
	{ u8 R = shade(r, .80f), G = shade(g, .80f), B = shade(b, .80f);
	vtx(x0, y1, z1, R, G, B); vtx(x1, y1, z1, R, G, B);
	vtx(x1, y0, z1, R, G, B); vtx(x0, y0, z1, R, G, B); }
	/* back (-z) */
	{ u8 R = shade(r, .70f), G = shade(g, .70f), B = shade(b, .70f);
	vtx(x1, y1, z0, R, G, B); vtx(x0, y1, z0, R, G, B);
	vtx(x0, y0, z0, R, G, B); vtx(x1, y0, z0, R, G, B); }
	/* right (+x) */
	{ u8 R = shade(r, .60f), G = shade(g, .60f), B = shade(b, .60f);
	vtx(x1, y1, z1, R, G, B); vtx(x1, y1, z0, R, G, B);
	vtx(x1, y0, z0, R, G, B); vtx(x1, y0, z1, R, G, B); }
	/* left (-x) */
	{ u8 R = shade(r, .90f), G = shade(g, .90f), B = shade(b, .90f);
	vtx(x0, y1, z0, R, G, B); vtx(x0, y1, z1, R, G, B);
	vtx(x0, y0, z1, R, G, B); vtx(x0, y0, z0, R, G, B); }
	GX_End();
}

static void flat_quad(f32 x0, f32 z0, f32 x1, f32 z1, f32 y, u8 r, u8 g, u8 b) {
	GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
	vtx(x0, y, z0, r, g, b); vtx(x1, y, z0, r, g, b);
	vtx(x1, y, z1, r, g, b); vtx(x0, y, z1, r, g, b);
	GX_End();
}

/* Everything that never moves in this test build: grass, lines, kubbs, king. */
static void draw_static_scene(void) {
	const f32 line = 0.04f;
	int side, i;

	/* Lawn around the pitch, then the pitch itself. */
	flat_quad(-6, -9, 6, 9, 0.000f, 52, 110, 44);
	flat_quad(-PITCH_HALF_WID, -PITCH_HALF_LEN, PITCH_HALF_WID, PITCH_HALF_LEN, 0.002f, 70, 145, 60);

	/* Boundary lines and centre line. */
	flat_quad(-PITCH_HALF_WID, -PITCH_HALF_LEN, -PITCH_HALF_WID + line, PITCH_HALF_LEN, 0.004f, 240, 240, 240);
	flat_quad(PITCH_HALF_WID - line, -PITCH_HALF_LEN, PITCH_HALF_WID, PITCH_HALF_LEN, 0.004f, 240, 240, 240);
	flat_quad(-PITCH_HALF_WID, -PITCH_HALF_LEN, PITCH_HALF_WID, -PITCH_HALF_LEN + line, 0.004f, 240, 240, 240);
	flat_quad(-PITCH_HALF_WID, PITCH_HALF_LEN - line, PITCH_HALF_WID, PITCH_HALF_LEN, 0.004f, 240, 240, 240);
	flat_quad(-PITCH_HALF_WID, -line / 2, PITCH_HALF_WID, line / 2, 0.004f, 240, 240, 240);

	/* Baseline kubbs: SIDE_A (sign -1) and SIDE_B (sign +1), mirrored. */
	for (side = -1; side <= 1; side += 2) {
		f32 z = side * PITCH_HALF_LEN;
		for (i = 0; i < KUBBS_PER_SIDE; i++) {
			f32 x = -PITCH_HALF_WID + (PITCH_HALF_WID * 2.0f) * (i + 0.5f) / KUBBS_PER_SIDE;
			box(x, 0, z, KUBB_W, KUBB_H, KUBB_W, 205, 165, 105);
		}
	}

	/* The king, centre of the pitch, with a darker crown band. */
	box(0, 0, 0, KING_W, KING_H, KING_W, 225, 185, 120);
	box(0, KING_H, 0, KING_W * 0.6f, 0.04f, KING_W * 0.6f, 150, 105, 55);
}

static void build_scene_display_list(void) {
	/* Generous size; GX_EndDispList returns the real size. Must be 32-byte aligned. */
	const u32 cap = 64 * 1024;
	scene_dl = memalign(32, cap);
	memset(scene_dl, 0, cap);
	DCInvalidateRange(scene_dl, cap);
	GX_BeginDispList(scene_dl, cap);
	draw_static_scene();
	scene_dl_size = GX_EndDispList();
}

static void load_identity_modelview(void) {
	GX_LoadPosMtxImm(view, GX_PNMTX0);
}

static void init_video(void) {
	f32 yscale;
	u32 xfbHeight;
	void *gp_fifo;
	Mtx44 proj;
	GXColor sky = { 140, 190, 235, 255 };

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

	gp_fifo = memalign(32, FIFO_SIZE);
	memset(gp_fifo, 0, FIFO_SIZE);
	GX_Init(gp_fifo, FIFO_SIZE);

	GX_SetCopyClear(sky, 0x00ffffff);
	GX_SetViewport(0, 0, rmode->fbWidth, rmode->efbHeight, 0, 1);
	yscale = GX_GetYScaleFactor(rmode->efbHeight, rmode->xfbHeight);
	xfbHeight = GX_SetDispCopyYScale(yscale);
	GX_SetScissor(0, 0, rmode->fbWidth, rmode->efbHeight);
	GX_SetDispCopySrc(0, 0, rmode->fbWidth, rmode->efbHeight);
	GX_SetDispCopyDst(rmode->fbWidth, xfbHeight);
	GX_SetCopyFilter(rmode->aa, rmode->sample_pattern, GX_TRUE, rmode->vfilter);
	GX_SetFieldMode(rmode->field_rendering,
		((rmode->viHeight == 2 * rmode->xfbHeight) ? GX_ENABLE : GX_DISABLE));
	GX_SetPixelFmt(rmode->aa ? GX_PF_RGB565_Z16 : GX_PF_RGB8_Z24, GX_ZC_LINEAR);
	GX_SetCullMode(GX_CULL_NONE);
	GX_CopyDisp(xfb[0], GX_TRUE);
	GX_SetDispCopyGamma(GX_GM_1_0);

	set_vertex_format();

	/* Untextured, vertex-coloured: one TEV stage passing the vertex colour. */
	GX_SetNumChans(1);
	GX_SetNumTexGens(0);
	GX_SetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
	GX_SetNumTevStages(1);
	GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0);
	GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);

	GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
	GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
	GX_SetColorUpdate(GX_TRUE);

	{
		/* 16:9 if the console is set to widescreen, else 4:3. */
		f32 aspect = (CONF_GetAspectRatio() == CONF_ASPECT_16_9) ? 16.0f / 9.0f : 4.0f / 3.0f;
		guPerspective(proj, 45, aspect, 0.1f, 100.0f);
		GX_LoadProjectionMtx(proj, GX_PERSPECTIVE);
	}
}

/* Indicator colours: grey = no controller, blue = connected, yellow = A held. */
static void port_cube(f32 x, int connected, int pressed) {
	u8 r = 90, g = 90, b = 90;
	if (pressed) { r = 250; g = 210; b = 40; }
	else if (connected) { r = 40; g = 110; b = 230; }
	box(x, 0.9f, -PITCH_HALF_LEN - 1.2f, 0.25f, 0.25f, 0.25f, r, g, b);
}

int main(int argc, char **argv) {
	f32 yaw = 0.35f, dist = 9.5f, pitch_angle = 0.45f;
	int i;

	init_video();
	PAD_Init();
	WPAD_Init();
	build_scene_display_list();

	for (;;) {
		u32 gc_connected = PAD_ScanPads();
		int quit = 0;
		f32 dyaw = 0, ddist = 0;
		guVector cam, up = { 0, 1, 0 }, look = { 0, 0.2f, 0 };

		WPAD_ScanPads();

		/* Camera input from every port; deadzone avoids stick drift. */
		for (i = 0; i < NUM_PORTS; i++) {
			s8 sx = PAD_StickX(i), sy = PAD_StickY(i);
			u32 wb = WPAD_ButtonsHeld(i);
			if (abs(sx) > 20) dyaw += sx / 128.0f * 0.03f;
			if (abs(sy) > 20) ddist -= sy / 128.0f * 0.12f;
			/* Wiimote held sideways is not assumed yet: D-pad read upright. */
			if (wb & WPAD_BUTTON_LEFT)  dyaw -= 0.03f;
			if (wb & WPAD_BUTTON_RIGHT) dyaw += 0.03f;
			if (wb & WPAD_BUTTON_UP)    ddist -= 0.12f;
			if (wb & WPAD_BUTTON_DOWN)  ddist += 0.12f;
			if (PAD_ButtonsDown(i) & PAD_BUTTON_START) quit = 1;
			if (WPAD_ButtonsDown(i) & WPAD_BUTTON_HOME) quit = 1;
		}
		if (quit) break;

		yaw += dyaw;
		dist += ddist;
		if (dist < 3.0f) dist = 3.0f;
		if (dist > 20.0f) dist = 20.0f;

		cam.x = sinf(yaw) * cosf(pitch_angle) * dist;
		cam.y = sinf(pitch_angle) * dist;
		cam.z = cosf(yaw) * cosf(pitch_angle) * dist;
		guLookAt(view, &cam, &up, &look);

		load_identity_modelview();
		GX_CallDispList(scene_dl, scene_dl_size);

		/* Controller check row: GC ports 1-4 on the left, Wiimotes 1-4 on the right. */
		for (i = 0; i < NUM_PORTS; i++) {
			u32 type;
			int gc_on = (gc_connected >> i) & 1;
			int wm_on = WPAD_Probe(i, &type) == WPAD_ERR_NONE;
			port_cube(-2.2f + i * 0.4f, gc_on, gc_on && (PAD_ButtonsHeld(i) & PAD_BUTTON_A));
			port_cube(1.0f + i * 0.4f, wm_on, wm_on && (WPAD_ButtonsHeld(i) & WPAD_BUTTON_A));
		}

		GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
		GX_SetColorUpdate(GX_TRUE);
		GX_DrawDone();

		fb_index ^= 1;
		GX_CopyDisp(xfb[fb_index], GX_TRUE);
		VIDEO_SetNextFramebuffer(xfb[fb_index]);
		VIDEO_Flush();
		VIDEO_WaitVSync();
	}

	WPAD_Shutdown();
	return 0; /* returning from main goes back to the Homebrew Channel loader */
}
