/*
 * Host tests for Wii Kubb rules + physics. Each test runs on BOTH teams
 * where a mirrored concept is involved (kass rule 10).
 * Run: tests/run_host_tests.sh [name ...]
 */
#include "game.hpp"
#include "btBulletDynamicsCommon.h"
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
	g.throw_baton(power);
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
			float tl = g.tilt(g.kubbs[t][i].body);
			V3 p = g.position(g.kubbs[t][i].body);
			CHECK(tl < 0.01f && !g.kubbs[t][i].toppled, "%s kubb %d tilted %.3f", TEAM_NAME[t], i, tl);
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
		float tx = g.kubbs[1 - team][slot].body->getWorldTransform().getOrigin().x();
		g.offset = tx / KubbGame::team_right_x(team);
		float power = i / 50.0f;
		run_throw(g, power);
		if (g.kubbs[1 - team][slot].toppled) { hits++; *best_power = power; }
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
	/* Physics chain: a kubb pushed over must topple a kubb standing just behind it. */
	KubbGame g;
	btRigidBody *a = g.kubbs[TEAM_B][2].body, *b = g.kubbs[TEAM_B][3].body;
	btTransform t = b->getWorldTransform();
	t.setOrigin(a->getWorldTransform().getOrigin() + btVector3(0, 0, 0.12f));
	b->setWorldTransform(t);
	a->activate(true);
	a->applyImpulse(btVector3(0, 0, 0.6f), btVector3(0, KUBB_H * 0.4f, 0));
	sim(g, 3.0f);
	CHECK(g.kubbs[TEAM_B][2].toppled, "pushed kubb did not topple (tilt %.2f)", g.tilt(a));
	CHECK(g.kubbs[TEAM_B][3].toppled, "kubb behind was not knocked over (tilt %.2f)", g.tilt(b));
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
			for (int k = 0; k < KUBBS_PER_TEAM; k++) g.kubbs[1 - t][k].toppled = true;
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
	Input in = { 0, 0, 0, true };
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
