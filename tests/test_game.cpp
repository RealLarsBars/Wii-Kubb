/*
 * Host tests for Wii Kubb rules + physics. Each test runs on BOTH teams
 * where a mirrored concept is involved (kass rule 10).
 * Run: tests/run_host_tests.sh [name ...]
 */
#include "game.hpp"
#include "btBulletDynamicsCommon.h"
#include "terrain.hpp"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static int failures = 0, checks = 0;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("  FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static const float DT = 1.0f / 60.0f;
static const char *TEAM_NAME[2] = { "TEAM_A", "TEAM_B" };

/* Run one throw to completion; returns frames simulated. */
static int run_throw(KubbGame &g, float power) {
	int frames = 0;
	g.throw_current(power);
	while (g.phase == PH_FLIGHT && frames < 60 * 10) { g.step(DT); frames++; }
	return frames;
}

static void sim(KubbGame &g, float seconds) {
	for (int i = 0; i < (int)(seconds / DT); i++) g.step(DT);
}

static void test_pieces_stand_still() {
	KubbGame g;
	sim(g, 5.0f);
	for (int t = 0; t < 2; t++)
		for (int i = 0; i < KUBBS_PER_TEAM; i++) {
			float tl = g.tilt(g.kubbs[(t) * KUBBS_PER_TEAM + (i)].body);
			V3 p = g.position(g.kubbs[(t) * KUBBS_PER_TEAM + (i)].body);
			CHECK(tl < 0.01f && !g.kubbs[(t) * KUBBS_PER_TEAM + (i)].toppled, "%s kubb %d tilted %.3f", TEAM_NAME[t], i, tl);
			CHECK(fabsf(p.z - KubbGame::team_baseline_z(t)) < 0.005f, "%s kubb %d drifted to z=%.3f", TEAM_NAME[t], i, p.z);
		}
	CHECK(g.tilt(g.king.body) < 0.01f, "king tilted %.3f", g.tilt(g.king.body));
}

static void test_mirrored_sides() {
	KubbGame g;
	for (int t = 0; t < 2; t++) {
		g.reset(t);
		V3 rp = g.release_point();
		V3 h = g.aim_heading();
		/* Thrower stands behind their own baseline and faces the other one. */
		CHECK(fabsf(rp.z) > PITCH_HALF_LEN, "%s release z=%.2f not behind baseline", TEAM_NAME[t], rp.z);
		CHECK((rp.z < 0) == (t == TEAM_A), "%s release on wrong end", TEAM_NAME[t]);
		CHECK(h.z * KubbGame::team_dir(t) > 0.99f, "%s heading wrong way", TEAM_NAME[t]);
		/* Thrower's right: camera looks along team_dir with +y up, so right = -dir in x. */
		CHECK(KubbGame::team_right_x(t) == (t == TEAM_A ? -1.0f : 1.0f), "%s right_x", TEAM_NAME[t]);
		g.offset = 1.0f;
		rp = g.release_point();
		CHECK(rp.x * KubbGame::team_right_x(t) > 0.99f, "%s offset right went x=%.2f", TEAM_NAME[t], rp.x);
	}
}

static void test_aim_right_lands_right() {
	for (int t = 0; t < 2; t++) {
		KubbGame g;
		g.reset(t);
		g.aim = 0.3f;
		run_throw(g, 0.15f); /* short throw, lands in own half before any kubb */
		V3 p = g.position(g.batons[0].body);
		CHECK(p.x * KubbGame::team_right_x(t) > 0.3f, "%s aimed right but baton at x=%.2f", TEAM_NAME[t], p.x);
	}
}

/* Sweep power at a target kubb; return how many powers toppled it. */
static int sweep_hit_kubb(int team, int slot, float *best_power) {
	int hits = 0;
	for (int i = 0; i <= 50; i++) {
		KubbGame g;
		g.reset(team);
		float tx = g.kubbs[(1 - team) * KUBBS_PER_TEAM + (slot)].body->getWorldTransform().getOrigin().x();
		g.offset = tx / KubbGame::team_right_x(team);
		float power = i / 50.0f;
		run_throw(g, power);
		if (g.kubbs[(1 - team) * KUBBS_PER_TEAM + (slot)].toppled) { hits++; *best_power = power; }
		CHECK(g.winner < 0, "%s power %.2f toppled the king from offset %.2f", TEAM_NAME[team], power, g.offset);
	}
	return hits;
}

static void test_can_hit_baseline_kubb() {
	for (int t = 0; t < 2; t++) {
		float pw = -1;
		int hits = sweep_hit_kubb(t, 1, &pw);
		printf("  %s: %d of 51 powers topple opposing kubb 1 (e.g. power %.2f)\n", TEAM_NAME[t], hits, pw);
		CHECK(hits > 0, "%s could not topple a baseline kubb at any power", TEAM_NAME[t]);
	}
}

static void test_kubb_knocks_kubb() {
	/* Physics chain: a kubb pushed into the kubb standing just behind it knocks that one over. */
	KubbGame g;
	btRigidBody *a = g.kubbs[(TEAM_B) * KUBBS_PER_TEAM + (2)].body, *b = g.kubbs[(TEAM_B) * KUBBS_PER_TEAM + (3)].body;
	btTransform t = b->getWorldTransform();
	t.setOrigin(a->getWorldTransform().getOrigin() + btVector3(0, 0, 0.12f));
	b->setWorldTransform(t);
	b->activate(true);  /* b may be asleep: its broadphase box only moves when awake */
	a->activate(true);
	a->applyImpulse(btVector3(0, 0, 0.6f), btVector3(0, KUBB_H * 0.4f, 0));
	sim(g, 3.0f);
	/* The pushed kubb may rock back up after the clack (wood restitution); the
	 * one behind must go down. */
	CHECK(g.kubbs[(TEAM_B) * KUBBS_PER_TEAM + (3)].toppled, "kubb behind was not knocked over (tilt %.2f)", g.tilt(b));
}

static void test_king_early_loses() {
	for (int t = 0; t < 2; t++) {
		bool seen = false;
		for (int i = 0; i <= 50 && !seen; i++) {
			KubbGame g;
			g.reset(t);
			run_throw(g, i / 50.0f);
			if (g.king.toppled) {
				seen = true;
				CHECK(g.winner == 1 - t && g.result == RESULT_KING_EARLY,
					"%s toppled king early but winner=%d result=%d", TEAM_NAME[t], g.winner, g.result);
				CHECK(g.phase == PH_GAME_OVER, "%s phase %d after early king", TEAM_NAME[t], g.phase);
			}
		}
		CHECK(seen, "%s never hit the king straight down the middle", TEAM_NAME[t]);
	}
}

static void test_king_after_kubbs_wins() {
	for (int t = 0; t < 2; t++) {
		bool seen = false;
		for (int i = 0; i <= 50 && !seen; i++) {
			KubbGame g;
			g.reset(t);
			for (int k = 0; k < KUBBS_PER_TEAM; k++) g.kubbs[(1 - t) * KUBBS_PER_TEAM + (k)].toppled = true;
			run_throw(g, i / 50.0f);
			if (g.king.toppled) {
				seen = true;
				CHECK(g.winner == t && g.result == RESULT_KING_WIN,
					"%s toppled king after all kubbs but winner=%d result=%d", TEAM_NAME[t], g.winner, g.result);
			}
		}
		CHECK(seen, "%s never hit the king", TEAM_NAME[t]);
	}
}

static void test_turn_order_and_batons() {
	KubbGame g;
	g.reset(TEAM_A);
	const int expect[4] = { 2, 4, 6, 6 };
	for (int turn = 0; turn < 4; turn++) {
		int team = (turn % 2 == 0) ? TEAM_A : TEAM_B;
		CHECK(g.attacker == team, "turn %d attacker %d, expected %d", turn, g.attacker, team);
		CHECK(g.batons_left == expect[turn], "turn %d batons %d, expected %d", turn, g.batons_left, expect[turn]);
		g.aim = 0.3f; /* off to the side, short: never touches the king */
		for (int b = 0; b < expect[turn]; b++) { CHECK(g.phase == PH_AIM, "turn %d baton %d phase %d", turn, b, g.phase); run_throw(g, 0.0f); }
		CHECK(g.phase == PH_TURN_CHANGE, "turn %d did not end, phase %d", turn, g.phase);
		sim(g, 2.0f);
	}
}

static void test_power_meter() {
	KubbGame g;
	Input in = { 0, 0, 0, true, false, false };
	g.input(in, DT);
	CHECK(g.phase == PH_METER, "A did not start meter");
	in.press_a = false;
	float maxm = 0;
	for (int i = 0; i < 48; i++) { g.input(in, DT); if (g.meter > maxm) maxm = g.meter; }
	CHECK(maxm > 0.95f && maxm <= 1.0f, "meter peak %.2f", maxm);
	in.press_a = true;
	g.input(in, DT);
	CHECK(g.phase == PH_FLIGHT && g.batons_left == 1, "second A did not throw");
}


/* ---------- Step 3 ---------- */

static int K(int team, int slot) { return team * KUBBS_PER_TEAM + slot; }

static void lay_kubb(KubbGame &g, int idx, float x, float z, int half) {
	/* Lying flat with its long axis along world x. */
	Piece &k = g.kubbs[idx];
	btTransform t;
	t.setIdentity();
	t.setRotation(btQuaternion(btVector3(0, 0, 1), SIMD_HALF_PI));
	t.setOrigin(btVector3(x, KUBB_W / 2, z));
	k.body->setWorldTransform(t);
	k.body->setLinearVelocity(btVector3(0, 0, 0));
	k.body->setAngularVelocity(btVector3(0, 0, 0));
	k.half = half;
	k.baseline = false;
	k.toppled = false;
	k.body->activate(true);  /* moved while asleep: wake it so the broadphase sees the new spot */
}

static void stand_kubb(KubbGame &g, int idx, float x, float z, int half) {
	Piece &k = g.kubbs[idx];
	btTransform t;
	t.setIdentity();
	t.setOrigin(btVector3(x, KUBB_H / 2, z));
	k.body->setWorldTransform(t);
	k.half = half;
	k.baseline = false;
	k.toppled = false;
	k.body->activate(true);
}

/* B2 regression: resting pieces must fall asleep, or physics costs CPU every frame. */
static void test_pieces_sleep() {
	KubbGame g;
	sim(g, 4.0f);
	int awake = 0;
	for (int i = 0; i < NUM_KUBBS; i++) if (g.kubbs[i].body->isActive()) awake++;
	if (g.king.body->isActive()) awake++;
	CHECK(awake == 0, "%d of 11 resting pieces still awake after 4 s", awake);
}

static void test_fifty_percent_line() {
	for (int t = 0; t < 2; t++) {
		float s = KubbGame::team_dir(t) * -1.0f; /* toward this team's baseline */
		CHECK(KubbGame::in_half(t, PITCH_HALF_WID, s * 1.0f), "%s centre on sideline should be in", TEAM_NAME[t]);
		CHECK(!KubbGame::in_half(t, PITCH_HALF_WID + 0.01f, s * 1.0f), "%s centre past sideline should be out", TEAM_NAME[t]);
		CHECK(KubbGame::in_half(t, 0, 0), "%s centre on centre line should be in", TEAM_NAME[t]);
		CHECK(KubbGame::in_half(t, 0, s * PITCH_HALF_LEN), "%s centre on own baseline should be in", TEAM_NAME[t]);
		CHECK(!KubbGame::in_half(t, 0, -s * 0.5f), "%s other half should be out", TEAM_NAME[t]);
	}
}

static void test_footprints() {
	for (int t = 0; t < 2; t++) {
		KubbGame g;
		float z = KubbGame::team_dir(t) * -2.0f; /* middle of team t's half */
		lay_kubb(g, K(1 - t, 0), 1.0f, z, t);
		Footprint fp[2];
		g.footprints(g.kubbs[K(1 - t, 0)], fp);
		float d = (KUBB_H - KUBB_W) / 2;
		float xs[2] = { fp[0].pos.x, fp[1].pos.x };
		CHECK((fabsf(xs[0] - (1 + d)) < 0.002f && fabsf(xs[1] - (1 - d)) < 0.002f) ||
		      (fabsf(xs[1] - (1 + d)) < 0.002f && fabsf(xs[0] - (1 - d)) < 0.002f),
		      "%s footprints at x=%.3f, %.3f, expected 1+-%.3f", TEAM_NAME[t], xs[0], xs[1], d);
		CHECK(fp[0].valid && fp[1].valid, "%s both footprints should be in bounds", TEAM_NAME[t]);
		/* Straddling the sideline: only the inner end is in (II.C.6a). */
		lay_kubb(g, K(1 - t, 0), PITCH_HALF_WID, z, t);
		g.footprints(g.kubbs[K(1 - t, 0)], fp);
		CHECK(fp[0].valid != fp[1].valid, "%s kubb on sideline should have exactly one valid end", TEAM_NAME[t]);
	}
}

static void test_raise_choice() {
	/* Defender pushes right and the kubb is raised on the end on THEIR right. */
	for (int t = 0; t < 2; t++) {
		KubbGame g;
		g.reset(1 - t);  /* attacker = 1-t, defender = t */
		int idx = K(1 - t, 0);
		float z = KubbGame::team_dir(t) * -2.0f;
		lay_kubb(g, idx, 0.8f, z, t);
		g.kubbs[idx].tossed_now = true;
		sim(g, 0.05f);
		g.start_raise();
		CHECK(g.phase == PH_RAISE && g.raise_target() == &g.kubbs[idx], "%s raise did not wait for a choice", TEAM_NAME[t]);
		Input in = { 1, 0, 0, false, false, false };
		g.input(in, DT);
		in.aim_axis = 0; in.press_a = true;
		g.input(in, DT);
		V3 p = g.position(g.kubbs[idx].body);
		float rel = (p.x - 0.8f) * KubbGame::team_right_x(t);
		CHECK(rel > 0.03f, "%s raised at x=%.3f, not on the defender's right", TEAM_NAME[t], p.x);
		CHECK(g.tilt(g.kubbs[idx].body) < 0.01f, "%s raised kubb not upright", TEAM_NAME[t]);
		CHECK(g.phase == PH_AIM && !g.tossing, "%s did not move on to batons (phase %d)", TEAM_NAME[t], g.phase);
	}
}

/* Play turn 0 with two harmless batons; kubb slot `topple` of the defender is marked toppled. */
static void finish_opening(KubbGame &g, int topple_idx) {
	g.kubbs[topple_idx].toppled = true;
	g.aim = AIM_MAX;
	run_throw(g, 0.0f);
	run_throw(g, 0.0f);
	sim(g, 2.0f);
}

static void test_toss_flow() {
	for (int t = 0; t < 2; t++) {
		bool done = false;
		for (int i = 0; i <= 40 && !done; i++) {
			KubbGame g;
			g.reset(t);
			int idx = K(1 - t, 1);
			finish_opening(g, idx);
			CHECK(g.attacker == 1 - t && g.tossing && g.toss_count == 1, "%s: turn 1 should start with 1 kubb to toss (att %d tossing %d count %d)", TEAM_NAME[t], g.attacker, g.tossing, g.toss_count);
			g.offset = 0.6f;
			run_throw(g, 0.2f + i * 0.015f);
			if (g.phase == PH_RAISE) { Input in = { 0, 0, 0, true, false, false }; g.input(in, DT); }
			if (g.phase != PH_AIM || g.tossing) continue;
			done = true;
			const Piece &k = g.kubbs[idx];
			V3 p = g.position(k.body);
			CHECK(k.half == t && !k.baseline && !k.toppled, "%s tossed kubb state half %d baseline %d", TEAM_NAME[t], k.half, k.baseline);
			CHECK(KubbGame::in_half(t, p.x, p.z), "%s field kubb at %.2f,%.2f not in %s half", TEAM_NAME[t], p.x, p.z, TEAM_NAME[t]);
			CHECK(g.tilt(k.body) < 0.2f, "%s field kubb not raised (tilt %.2f)", TEAM_NAME[t], g.tilt(k.body));
			CHECK(g.batons_left == 4, "%s turn 1 batons %d", TEAM_NAME[t], g.batons_left);
			CHECK(g.standing_kubbs(t) == 6, "%s should defend 5 baseline + 1 field kubb, has %d", TEAM_NAME[t], g.standing_kubbs(t));
		}
		CHECK(done, "%s no toss power landed a kubb in bounds", TEAM_NAME[t]);
	}
}

static void test_rethrow_then_punishment() {
	for (int t = 0; t < 2; t++) {
		KubbGame g;
		g.reset(t);
		int idx = K(1 - t, 1);
		finish_opening(g, idx);
		g.arc = ARC_MIN;
		run_throw(g, 0.0f);  /* falls short in the tosser's own half: out */
		CHECK(g.tossing && g.toss_count == 1 && g.kubbs[idx].throws == 1, "%s short toss not returned for a re-throw", TEAM_NAME[t]);
		run_throw(g, 0.0f);
		CHECK(g.phase == PH_PUNISH && g.punish_count == 1, "%s second miss is not a punishment kubb (phase %d)", TEAM_NAME[t], g.phase);
		CHECK(g.controlling_team() == t, "%s defender should place the punishment kubb", TEAM_NAME[t]);
		Input in = { 0, 0, 0, true, false, false };
		g.input(in, DT);
		V3 p = g.position(g.kubbs[idx].body);
		CHECK(KubbGame::in_half(t, p.x, p.z) && g.tilt(g.kubbs[idx].body) < 0.01f, "%s punishment kubb not standing in %s half", TEAM_NAME[t], TEAM_NAME[t]);
		CHECK(hypotf(p.x, p.z) >= PUNISH_CLEARANCE, "%s punishment kubb too close to king", TEAM_NAME[t]);
		CHECK(g.phase == PH_AIM && !g.tossing, "%s should be in baton phase, phase %d", TEAM_NAME[t], g.phase);
	}
}

static void test_punish_spot_rules() {
	for (int t = 0; t < 2; t++) {
		KubbGame g;
		g.reset(1 - t);
		float s = KubbGame::team_dir(t) * -1.0f;
		CHECK(!g.punish_spot_ok({ 0, 0, s * 0.2f }), "%s spot 0.2 m from king accepted", TEAM_NAME[t]);
		CHECK(!g.punish_spot_ok({ PITCH_HALF_WID - 0.1f, 0, s * (PITCH_HALF_LEN - 0.1f) }), "%s spot by corner stake accepted", TEAM_NAME[t]);
		CHECK(g.punish_spot_ok({ 1.5f, 0, s * 2.0f }), "%s open spot rejected", TEAM_NAME[t]);
		CHECK(!g.punish_spot_ok({ 1.5f, 0, -s * 2.0f }), "%s spot in opponent half accepted", TEAM_NAME[t]);
	}
}

static void test_advantage_line() {
	for (int t = 0; t < 2; t++) {
		KubbGame g;
		g.reset(t);
		float s = KubbGame::team_dir(t) * -1.0f;  /* toward t's own baseline */
		stand_kubb(g, K(1 - t, 0), 1.0f, s * 1.0f, t);   /* field kubb left standing in t's own half */
		stand_kubb(g, K(1 - t, 1), -1.0f, s * 2.5f, t);
		sim(g, 0.2f);
		g.start_baton_phase();
		CHECK(g.has_advantage && fabsf(g.advantage_z - s * 1.0f) < 0.01f, "%s advantage line at %.2f, expected %.2f", TEAM_NAME[t], g.advantage_z, s * 1.0f);
		V3 rp = g.release_point();
		CHECK(fabsf(rp.z - (s * 1.0f + s * RELEASE_BACK)) < 0.01f, "%s throws from z=%.2f, not behind the advantage line", TEAM_NAME[t], rp.z);
		/* King shots always from the baseline. */
		for (int i = 0; i < NUM_KUBBS; i++) if (g.kubbs[i].half == 1 - t) g.kubbs[i].toppled = true;
		rp = g.release_point();
		CHECK(fabsf(rp.z - (KubbGame::team_baseline_z(t) + s * RELEASE_BACK)) < 0.01f, "%s king shot from z=%.2f, not baseline", TEAM_NAME[t], rp.z);
	}
}

static void test_baseline_before_field() {
	/* II.B.4a: a baseline kubb toppled while a field kubb stands is raised again. */
	for (int t = 0; t < 2; t++) {
		bool seen = false;
		for (int i = 0; i <= 50 && !seen; i++) {
			KubbGame g;
			g.reset(t);
			stand_kubb(g, K(t, 4), 2.2f, KubbGame::team_dir(t) * 1.5f, 1 - t);  /* field kubb in defender's half, off to the side */
			sim(g, 0.2f);
			int target = K(1 - t, 1);
			float tx = g.position(g.kubbs[target].body).x;
			g.offset = tx / KubbGame::team_right_x(t);
			g.turn = 2; g.batons_left = 6;
			V3 home = KubbGame::home_spot(target);
			run_throw(g, i / 50.0f);
			if (g.baseline_resets == 0) continue;
			seen = true;
			V3 p = g.position(g.kubbs[target].body);
			CHECK(!g.kubbs[target].toppled && g.tilt(g.kubbs[target].body) < 0.01f, "%s reset baseline kubb not standing", TEAM_NAME[t]);
			CHECK(fabsf(p.x - home.x) < 0.01f && fabsf(p.z - home.z) < 0.01f, "%s reset baseline kubb at %.2f,%.2f not home", TEAM_NAME[t], p.x, p.z);
			CHECK(g.kubbs[target].baseline, "%s reset kubb lost baseline status", TEAM_NAME[t]);
		}
		CHECK(seen, "%s never saw a baseline kubb raised again", TEAM_NAME[t]);
	}
}

/* Batons never come to rest standing on end on grass (Alex, 2026-12-17 12:04 PT). */
static void test_baton_not_upright() {
	const float arcs[4] = { ARC_MIN, 0.45f, 0.9f, ARC_MAX };
	for (int t = 0; t < 2; t++) {
		int upright = 0, total = 0;
		for (int a = 0; a < 4; a++)
			for (int i = 0; i <= 20; i++) {
				KubbGame g;
				g.reset(t);
				g.aim = AIM_MAX;  /* off to the side: nothing to hit, pure landing */
				g.arc = arcs[a];
				run_throw(g, i / 20.0f);
				sim(g, 1.0f);
				total++;
				if (g.tilt(g.batons[0].body) < 0.6f) upright++;
			}
		CHECK(upright == 0, "%s: %d of %d batons ended standing on end", TEAM_NAME[t], upright, total);
	}
}

/* The lawn varies: worn strips behind BOTH baselines, lush patches elsewhere. */
static void test_grass_varies() {
	float lo = 1, hi = 0;
	for (float x = -2.5f; x <= 2.5f; x += 0.25f)
		for (float z = -4; z <= 4; z += 0.25f) {
			float l = terrain::lush(x, z);
			if (l < lo) lo = l;
			if (l > hi) hi = l;
		}
	CHECK(hi - lo > 0.4f, "lushness on the pitch only spans %.2f..%.2f", lo, hi);
	for (int t = 0; t < 2; t++) {
		float zb = KubbGame::team_baseline_z(t) - KubbGame::team_dir(t) * 0.6f;  /* where the thrower stands */
		float worn = 0, mid = 0;
		int n = 0;
		for (float x = -2; x <= 2.01f; x += 0.25f, n++) {
			worn += terrain::lush(x, zb);
			mid += terrain::lush(x, KubbGame::team_baseline_z(t) * 0.5f);
		}
		worn /= n; mid /= n;  /* averages across the pitch width */
		CHECK(worn < mid - 0.15f, "%s: thrower's spot (%.2f) not more worn than mid-half (%.2f)", TEAM_NAME[t], worn, mid);
		CHECK(terrain::friction(worn) < terrain::friction(mid), "%s: worn grass should grip less", TEAM_NAME[t]);
	}
	float h = 0;
	for (float x = -8; x <= 8; x += 0.1f)
		for (float z = -11; z <= 11; z += 0.1f) h = fmaxf(h, fabsf(terrain::height(x, z)));
	CHECK(h < 0.012f, "lawn bumps up to %.1f mm, expected under 12 mm", h * 1000);
}

static double now_us() { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec * 1e6 + ts.tv_nsec / 1e3; }

/* Not a pass/fail test: host-side cost of one 60 Hz frame of physics during
 * busy throws (all 6 batons on the pitch). Wii numbers need the on-screen meter. */
static void test_bench() {
	KubbGame g;
	g.reset(TEAM_A);
	g.turn = 2; g.batons_left = 6;
	double worst = 0, total = 0; int frames = 0;
	for (int b = 0; b < 6; b++) {
		g.aim = -0.3f + b * 0.12f;
		g.throw_baton(0.86f);
		while (g.phase == PH_FLIGHT && frames < 6000) {
			double t0 = now_us(); g.step(DT); double us = now_us() - t0;
			total += us; frames++; if (us > worst) worst = us; if (us > 300) printf("  slow frame %d (throw %d, t=%.2fs): %.0f us\n", frames, b, g.throw_time, us);
		}
	}
	printf("  host: %d frames, avg %.0f us, worst %.0f us per frame\n", frames, total / frames, worst);
	CHECK(frames > 0, "no frames");
}

struct Test { const char *name; void (*fn)(); };
static const Test TESTS[] = {
	{ "stand_still", test_pieces_stand_still },
	{ "mirrored_sides", test_mirrored_sides },
	{ "aim_right", test_aim_right_lands_right },
	{ "hit_kubb", test_can_hit_baseline_kubb },
	{ "kubb_chain", test_kubb_knocks_kubb },
	{ "king_early", test_king_early_loses },
	{ "king_win", test_king_after_kubbs_wins },
	{ "turns", test_turn_order_and_batons },
	{ "meter", test_power_meter },
	{ "sleep", test_pieces_sleep },
	{ "fifty_percent", test_fifty_percent_line },
	{ "footprints", test_footprints },
	{ "raise_choice", test_raise_choice },
	{ "toss_flow", test_toss_flow },
	{ "rethrow_punish", test_rethrow_then_punishment },
	{ "punish_spot", test_punish_spot_rules },
	{ "advantage", test_advantage_line },
	{ "baseline_first", test_baseline_before_field },
	{ "baton_upright", test_baton_not_upright },
	{ "grass", test_grass_varies },
	{ "bench", test_bench },
};

int main(int argc, char **argv) {
	for (unsigned i = 0; i < sizeof(TESTS) / sizeof(TESTS[0]); i++) {
		bool run = argc < 2;
		for (int a = 1; a < argc; a++) if (!strcmp(argv[a], TESTS[i].name)) run = true;
		if (!run) continue;
		int before = failures;
		printf("%s\n", TESTS[i].name);
		TESTS[i].fn();
		printf("  %s\n", failures == before ? "ok" : "FAILED");
	}
	printf("%d checks, %d failures\n", checks, failures);
	return failures ? 1 : 0;
}
