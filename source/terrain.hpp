/*
 * The lawn: a fixed, seeded grass map shared by physics (game.cpp) and
 * drawing (main.cpp), so what you see is what the pieces roll on.
 *
 *  - height(x, z): gentle bumps, about +-1 cm, like a mown lawn.
 *  - lush(x, z):   0 = worn / bare, 1 = thick grass. Worn strips sit behind
 *                  both baselines where players stand (mirrored, rule 10).
 *
 * Grid: 0.25 m cells over 16 m x 22 m centred on the pitch.
 */
#ifndef TERRAIN_HPP
#define TERRAIN_HPP

namespace terrain {

const float CELL = 0.25f;
const int NX = 65;               /* samples along x: -8 .. +8 m */
const int NZ = 89;               /* samples along z: -11 .. +11 m */
const float X0 = -8.0f, Z0 = -11.0f;

void build();                    /* fills the grid; call once (idempotent) */
const float *heights();          /* NX * NZ, row-major by z: [iz * NX + ix] */
float min_height();
float max_height();

float height(float x, float z);  /* bilinear, matches the physics triangles closely */

/* With flat physics (perf P10) the drawn bumps are scaled down so pieces
 * resting at y = 0 don't visibly sink or float (max ~3 mm). */
const float VISUAL_BUMP_SCALE = 0.3f;
float lush(float x, float z);    /* 0..1 */

/* Contact material between a wooden piece and the grass at a lushness. */
float friction(float lushness);
float restitution(float lushness);
float baton_rolling(float lushness);

}

#endif
