#include "terrain.hpp"
#include <math.h>

namespace terrain {

static float h_grid[NX * NZ];
static float l_grid[NX * NZ];
static float h_min, h_max;
static bool built = false;

/* Deterministic hash -> [0,1). Same lawn on every run and in tests. */
static float hash2(int x, int z, int seed) {
	unsigned int n = (unsigned int)(x * 374761393 + z * 668265263 + seed * 2147483647u);
	n = (n ^ (n >> 13)) * 1274126177u;
	n ^= n >> 16;
	return (n & 0xffffff) / 16777216.0f;
}

static float smooth(float t) { return t * t * (3 - 2 * t); }

/* Value noise in [-1, 1] with feature size `scale` metres. */
static float noise(float x, float z, float scale, int seed) {
	float fx = x / scale, fz = z / scale;
	int ix = (int)floorf(fx), iz = (int)floorf(fz);
	float tx = smooth(fx - ix), tz = smooth(fz - iz);
	float a = hash2(ix, iz, seed), b = hash2(ix + 1, iz, seed);
	float c = hash2(ix, iz + 1, seed), d = hash2(ix + 1, iz + 1, seed);
	float v = (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * tz;
	return v * 2 - 1;
}

static float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

void build() {
	if (built) return;
	h_min = 1e9f; h_max = -1e9f;
	for (int iz = 0; iz < NZ; iz++)
		for (int ix = 0; ix < NX; ix++) {
			float x = X0 + ix * CELL, z = Z0 + iz * CELL;
			/* Bumps: +-6 mm rolling over ~1.5 m, plus +-3 mm over ~0.6 m. */
			float h = 0.006f * noise(x, z, 1.5f, 11) + 0.003f * noise(x, z, 0.6f, 23);
			/* Lushness: big patches, smaller clumps, then worn strips where
			 * throwers stand, 0.2-1.0 m behind EACH baseline (mirrored). */
			float l = 0.65f + 0.25f * noise(x, z, 3.0f, 37) + 0.15f * noise(x, z, 0.9f, 41);
			for (int side = -1; side <= 1; side += 2) {
				float behind = (z - side * 4.0f) * side;   /* metres behind this baseline */
				float wear = 1 - fabsf(behind - 0.6f) / 0.8f;
				if (wear > 0 && fabsf(x) < 2.6f) l -= 0.5f * wear;
			}
			h_grid[iz * NX + ix] = h;
			l_grid[iz * NX + ix] = clamp01(l);
			if (h < h_min) h_min = h;
			if (h > h_max) h_max = h;
		}
	built = true;
}

const float *heights() { build(); return h_grid; }
float min_height() { build(); return h_min; }
float max_height() { build(); return h_max; }

static float sample(const float *g, float x, float z) {
	build();
	float fx = (x - X0) / CELL, fz = (z - Z0) / CELL;
	if (fx < 0) fx = 0;
	if (fz < 0) fz = 0;
	if (fx > NX - 1.001f) fx = NX - 1.001f;
	if (fz > NZ - 1.001f) fz = NZ - 1.001f;
	int ix = (int)fx, iz = (int)fz;
	float tx = fx - ix, tz = fz - iz;
	float a = g[iz * NX + ix], b = g[iz * NX + ix + 1];
	float c = g[(iz + 1) * NX + ix], d = g[(iz + 1) * NX + ix + 1];
	return (a + (b - a) * tx) * (1 - tz) + (c + (d - c) * tx) * tz;
}

float height(float x, float z) { return sample(h_grid, x, z); }
float lush(float x, float z) { return sample(l_grid, x, z); }

/* Thick grass grips and deadens; worn ground lets pieces skid and bounce a little more. */
float friction(float l) { return 0.38f + 0.22f * l; }        /* 0.38 worn .. 0.60 lush */
float restitution(float l) { return 0.10f - 0.06f * l; }     /* 0.10 worn .. 0.04 lush */
float baton_rolling(float l) { return 0.06f + 0.12f * l; }   /* lush grass stops rolling */

}
