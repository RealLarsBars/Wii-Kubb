#include "game.hpp"
#include "btBulletDynamicsCommon.h"
#include "BulletCollision/CollisionShapes/btHeightfieldTerrainShape.h"
#include "terrain.hpp"
#include <math.h>
#include <string.h>

static inline btVector3 bt(V3 v) { return btVector3(v.x, v.y, v.z); }
static inline V3 v3(float x, float y, float z) { V3 r = { x, y, z }; return r; }
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* Small collision margins: Bullet's default 4 cm would round off a 7 cm kubb
 * and change how it tips. */
static const float SHAPE_MARGIN = 0.002f;

/* Rolling friction only for a baton (a round piece) on the grass. Bullet's
 * default mixes it into every contact, which also resists a kubb TIPPING
 * over and stopped knock-on chains (bug B3). */
enum { TAG_NONE = 0, TAG_BATON = 1, TAG_GROUND = 2 };
static const float BATON_GRASS_ROLLING = 0.12f;
static btScalar combined_rolling(const btCollisionObject *a, const btCollisionObject *b) {
	int ta = a->getUserIndex(), tb = b->getUserIndex();
	bool baton_on_grass = (ta == TAG_BATON && tb == TAG_GROUND) || (tb == TAG_BATON && ta == TAG_GROUND);
	return baton_on_grass ? BATON_GRASS_ROLLING : 0;
}
static btScalar combined_spinning(const btCollisionObject *a, const btCollisionObject *b) {
	return combined_rolling(a, b) * 0.1f;
}

/* Every new contact with the lawn takes the grass material at that spot:
 * thick patches grip and deaden, worn patches let pieces skid (terrain.cpp). */
static bool grass_contact(btManifoldPoint &cp, const btCollisionObjectWrapper *w0, int, int,
	const btCollisionObjectWrapper *w1, int, int) {
	const btCollisionObject *o0 = w0->getCollisionObject(), *o1 = w1->getCollisionObject();
	bool g0 = o0->getUserIndex() == TAG_GROUND, g1 = o1->getUserIndex() == TAG_GROUND;
	if (!g0 && !g1) return false;
	const btVector3 &p = g0 ? cp.getPositionWorldOnA() : cp.getPositionWorldOnB();
	const btCollisionObject *piece = g0 ? o1 : o0;
	float l = terrain::lush(p.x(), p.z());
	cp.m_combinedFriction = terrain::friction(l);
	cp.m_combinedRestitution = terrain::restitution(l);
	bool baton = piece->getUserIndex() == TAG_BATON;
	cp.m_combinedRollingFriction = baton ? terrain::baton_rolling(l) : 0;
	cp.m_combinedSpinningFriction = baton ? terrain::baton_rolling(l) * 0.1f : 0;
	return true;
}

/* Height of the lawn under a point (pieces are placed on it, not at y = 0). */
#ifndef KUBB_BUMPY_GROUND
#define KUBB_BUMPY_GROUND 0
#endif
#if KUBB_BUMPY_GROUND
static float ground_y(float x, float z) { return terrain::height(x, z); }
#else
static float ground_y(float, float) { return 0; }
#endif

KubbGame::KubbGame() {
	config = new btDefaultCollisionConfiguration();
	dispatcher = new btCollisionDispatcher(config);
	broadphase = new btDbvtBroadphase();
	solver = new btSequentialImpulseConstraintSolver();
	world = new btDiscreteDynamicsWorld(dispatcher, broadphase, solver, config);
	world->setGravity(btVector3(0, -9.81f, 0));
	gCalculateCombinedRollingFrictionCallback = &combined_rolling;
	gCalculateCombinedSpinningFrictionCallback = &combined_spinning;
	gContactAddedCallback = &grass_contact;

	/* Lawn. Performance idea P10: the physics ground is flat (a bumpy
	 * heightfield cost 5.7x more physics time), while grip and bounce still
	 * change patch by patch through grass_contact. KUBB_BUMPY_GROUND=1 switches
	 * the real bumps back on if the Wii has time to spare. */
	terrain::build();
	float hmin = 0, hmax = 0;
#if KUBB_BUMPY_GROUND
	hmin = terrain::min_height();
	hmax = terrain::max_height();
	ground_shape = new btHeightfieldTerrainShape(terrain::NX, terrain::NZ, terrain::heights(),
		hmin, hmax, 1, false);
	ground_shape->setLocalScaling(btVector3(terrain::CELL, 1, terrain::CELL));
#else
	ground_shape = new btStaticPlaneShape(btVector3(0, 1, 0), 0);
#endif
	kubb_shape = new btBoxShape(btVector3(KUBB_W / 2, KUBB_H / 2, KUBB_W / 2));
	king_shape = new btBoxShape(btVector3(KING_W / 2, KING_H / 2, KING_W / 2));
	baton_shape = new btCylinderShape(btVector3(BATON_R, BATON_LEN / 2, BATON_R));
	stake_shape = new btCylinderShape(btVector3(STAKE_R, STAKE_H / 2, STAKE_R));
	kubb_shape->setMargin(SHAPE_MARGIN);
	king_shape->setMargin(SHAPE_MARGIN);
	baton_shape->setMargin(SHAPE_MARGIN);
	stake_shape->setMargin(SHAPE_MARGIN);

	btRigidBody::btRigidBodyConstructionInfo gi(0, 0, ground_shape);
	gi.m_friction = GRASS_FRICTION;        /* overridden per contact by grass_contact */
	gi.m_restitution = GRASS_RESTITUTION;
	/* Bullet centres a heightfield on its height range. */
	gi.m_startWorldTransform.setIdentity();
	gi.m_startWorldTransform.setOrigin(btVector3(0, (hmin + hmax) / 2, 0));
	ground = new btRigidBody(gi);
	ground->setUserIndex(TAG_GROUND);
	ground->setCollisionFlags(ground->getCollisionFlags() | btCollisionObject::CF_CUSTOM_MATERIAL_CALLBACK);
	world->addRigidBody(ground);

	for (int i = 0; i < NUM_STAKES; i++) {
		btTransform t;
		t.setIdentity();
		V3 p = stake_pos(i);
		t.setOrigin(btVector3(p.x, ground_y(p.x, p.z) + STAKE_H / 2, p.z));
		btRigidBody::btRigidBodyConstructionInfo si(0, 0, stake_shape);
		si.m_startWorldTransform = t;
		si.m_friction = WOOD_FRICTION;
		si.m_restitution = WOOD_RESTITUTION;
		stakes[i] = new btRigidBody(si);
		world->addRigidBody(stakes[i]);
	}

	memset(kubbs, 0, sizeof(kubbs));
	memset(&king, 0, sizeof(king));
	memset(batons, 0, sizeof(batons));
	reset(TEAM_A);
}

KubbGame::~KubbGame() {
	clear_pieces();
	for (int i = 0; i < NUM_STAKES; i++) { world->removeRigidBody(stakes[i]); delete stakes[i]; }
	world->removeRigidBody(ground);
	delete ground;
	delete stake_shape;
	delete baton_shape;
	delete king_shape;
	delete kubb_shape;
	delete ground_shape;
	delete world;
	delete solver;
	delete broadphase;
	delete dispatcher;
	delete config;
}

/* ---------- geometry helpers ---------- */

float KubbGame::team_dir(int team) { return team == TEAM_A ? 1.0f : -1.0f; }
float KubbGame::team_right_x(int team) { return -team_dir(team); }
float KubbGame::team_baseline_z(int team) { return team == TEAM_A ? -PITCH_HALF_LEN : PITCH_HALF_LEN; }

int KubbGame::batons_for_turn(int turn) {
	if (turn == 0) return 2;
	if (turn == 1) return 4;
	return 6;
}

bool KubbGame::in_half(int team, float x, float z) {
	if (fabsf(x) > PITCH_HALF_WID) return false;
	return team == TEAM_A ? (z >= -PITCH_HALF_LEN && z <= 0) : (z >= 0 && z <= PITCH_HALF_LEN);
}

V3 KubbGame::stake_pos(int i) {
	/* Corners of both baselines, then both ends of the centre line. */
	static const float sx[NUM_STAKES] = { -1, 1, -1, 1, -1, 1 };
	static const float sz[NUM_STAKES] = { -1, -1, 1, 1, 0, 0 };
	return v3(sx[i] * PITCH_HALF_WID, 0, sz[i] * PITCH_HALF_LEN);
}

V3 KubbGame::home_spot(int idx) {
	/* 5 kubbs 1 m apart: the outer ones are 0.5 m (> one baton length) from the corner stakes (I.C). */
	return v3(-2.0f + (idx % KUBBS_PER_TEAM), 0, team_baseline_z(idx / KUBBS_PER_TEAM));
}

int KubbGame::controlling_team() const {
	return (phase == PH_PUNISH || phase == PH_RAISE) ? defender() : attacker;
}

int KubbGame::standing_kubbs(int team) const {
	int n = 0;
	for (int i = 0; i < NUM_KUBBS; i++)
		if (kubbs[i].active && !kubbs[i].toppled && kubbs[i].half == team && !kubbs[i].tossed_now) n++;
	return n;
}

int KubbGame::standing_field_kubbs(int team) const {
	int n = 0;
	for (int i = 0; i < NUM_KUBBS; i++)
		if (kubbs[i].active && !kubbs[i].toppled && kubbs[i].half == team && !kubbs[i].baseline && !kubbs[i].tossed_now) n++;
	return n;
}

bool KubbGame::must_throw_from_baseline() const {
	/* The king is only attacked from the baseline (glossary: Baseline). */
	return !tossing && standing_kubbs(defender()) == 0;
}

V3 KubbGame::release_point() const {
	float line = team_baseline_z(attacker);
	if (!tossing && has_advantage && use_advantage && !must_throw_from_baseline()) line = advantage_z;
	float x = team_right_x(attacker) * offset, z = line - team_dir(attacker) * RELEASE_BACK;
	return v3(x, ground_y(x, z) + RELEASE_HEIGHT, z);
}

V3 KubbGame::aim_heading() const {
	return v3(team_right_x(attacker) * sinf(aim), 0, team_dir(attacker) * cosf(aim));
}

Pose KubbGame::pose(const btRigidBody *b) const {
	Pose p;
	const btTransform &t = b->getWorldTransform();
	const btMatrix3x3 &m = t.getBasis();
	for (int r = 0; r < 3; r++) {
		for (int c = 0; c < 3; c++) p.m[r][c] = m[r][c];
		p.m[r][3] = t.getOrigin()[r];
	}
	return p;
}

V3 KubbGame::position(const btRigidBody *b) const {
	const btVector3 &o = b->getWorldTransform().getOrigin();
	return v3(o.x(), o.y(), o.z());
}

float KubbGame::tilt(const btRigidBody *b) const {
	float upy = b->getWorldTransform().getBasis()[1][1];
	return acosf(clampf(upy, -1.0f, 1.0f));
}

bool KubbGame::is_lying(const Piece &k) const { return k.body && tilt(k.body) > SETTLED_TILT; }

btRigidBody *KubbGame::active_body() const {
	if (tossing) return tossed_piece >= 0 ? kubbs[tossed_piece].body : 0;
	return active_baton();
}

bool KubbGame::world_at_rest() const {
	for (int i = 0; i < world->getNumCollisionObjects(); i++) {
		const btRigidBody *b = btRigidBody::upcast(world->getCollisionObjectArray()[i]);
		if (!b || b->isStaticObject() || !b->isActive()) continue;
		if (b->getLinearVelocity().length2() > 0.05f * 0.05f) return false;
		if (b->getAngularVelocity().length2() > 0.3f * 0.3f) return false;
	}
	return true;
}

/* ---------- bodies ---------- */

void KubbGame::add_body(Piece &p, btCollisionShape *shape, float mass, V3 pos, float friction, float restitution) {
	btVector3 inertia(0, 0, 0);
	shape->calculateLocalInertia(mass, inertia);
	btTransform t;
	t.setIdentity();
	t.setOrigin(bt(pos));
	btRigidBody::btRigidBodyConstructionInfo ci(mass, 0, shape, inertia);
	ci.m_startWorldTransform = t;
	ci.m_friction = friction;
	ci.m_restitution = restitution;
	ci.m_rollingFriction = 0.01f;   /* only non-zero so Bullet calls the combiner; value set in combined_rolling */
	ci.m_spinningFriction = 0.01f;
	ci.m_linearDamping = 0.05f;
	ci.m_angularDamping = 0.15f;
	ci.m_linearSleepingThreshold = 0.05f;   /* defaults (0.8 m/s) would freeze a wobbling kubb */
	ci.m_angularSleepingThreshold = 0.3f;  /* resting 7 cm kubbs jitter up to ~0.2 rad/s in contact */
	p.body = new btRigidBody(ci);
	p.active = true;
	world->addRigidBody(p.body);
}

void KubbGame::remove_body(Piece &p) {
	if (!p.body) return;
	world->removeRigidBody(p.body);
	delete p.body;
	p.body = 0;
	p.active = false;
}

void KubbGame::clear_pieces() {
	for (int i = 0; i < NUM_KUBBS; i++) remove_body(kubbs[i]);
	remove_body(king);
	for (int i = 0; i < MAX_BATONS; i++) remove_body(batons[i]);
}

static void set_still(btRigidBody *b, const btTransform &t) {
	b->setWorldTransform(t);
	b->setInterpolationWorldTransform(t);
	b->setLinearVelocity(btVector3(0, 0, 0));
	b->setAngularVelocity(btVector3(0, 0, 0));
	b->clearForces();
	b->activate(true);
}

void KubbGame::place_kubb_upright(Piece &k, V3 base) {
	V3 c = v3(base.x, ground_y(base.x, base.z) + KUBB_H / 2 + 0.001f, base.z);
	if (!k.body) add_body(k, kubb_shape, KUBB_MASS, c, WOOD_FRICTION, WOOD_RESTITUTION);
	btTransform t;
	t.setIdentity();
	t.setOrigin(bt(c));
	set_still(k.body, t);
	k.toppled = false;
	k.active = true;
}

/* ---------- game flow ---------- */

void KubbGame::reset(int first_team) {
	clear_pieces();
	for (int s = 0; s < NUM_KUBBS; s++) {
		Piece &k = kubbs[s];
		memset(&k, 0, sizeof(k));
		k.w = KUBB_W;
		k.h = KUBB_H;
		k.baseline = true;
		k.half = s / KUBBS_PER_TEAM;
		V3 h = home_spot(s);
		add_body(k, kubb_shape, KUBB_MASS, v3(h.x, ground_y(h.x, h.z) + KUBB_H / 2 + 0.001f, h.z), WOOD_FRICTION, WOOD_RESTITUTION);
	}
	memset(&king, 0, sizeof(king));
	king.w = KING_W;
	king.h = KING_H;
	king.half = -1;
	add_body(king, king_shape, KING_MASS, v3(0, ground_y(0, 0) + KING_H / 2 + 0.001f, 0), WOOD_FRICTION, WOOD_RESTITUTION);

	attacker = first_team;
	turn = 0;
	batons_left = batons_for_turn(0);
	batons_out = 0;
	winner = -1;
	result = RESULT_NONE;
	aim = offset = 0;
	arc = ARC_DEFAULT;
	meter = meter_t = timer = throw_time = 0;
	rest_frames = 0;
	impacts_this_throw = 0;
	tossing = false;
	toss_count = punish_count = 0;
	tossed_piece = -1;
	raise_index = -1;
	raise_choice = 0;
	has_advantage = use_advantage = false;
	advantage_z = 0;
	own_half_hit = last_throw_forfeited = false;
	baseline_resets = 0;
	cursor = v3(0, 0, 0);
	phase = PH_AIM;  /* turn 0: no kubbs to toss, straight to batons (Fig 2) */
}

void KubbGame::input(const Input &in, float dt) {
	switch (phase) {
	case PH_AIM:
		aim = clampf(aim + in.aim_axis * 0.6f * dt, -AIM_MAX, AIM_MAX);
		offset = clampf(offset + in.move_axis * 1.2f * dt, -(PITCH_HALF_WID - 0.2f), PITCH_HALF_WID - 0.2f);
		arc = clampf(arc + in.arc_axis * 0.5f * dt, ARC_MIN, ARC_MAX);
		if (in.press_x && has_advantage && !tossing) use_advantage = !use_advantage;
		if (in.press_a) { phase = PH_METER; meter_t = 0; meter = 0; }
		break;
	case PH_METER: {
		meter_t += dt;
		float m = fmodf(meter_t, 1.6f) / 0.8f;  /* triangle wave 0 -> 1 -> 0 every 1.6 s */
		meter = m > 1.0f ? 2.0f - m : m;
		if (in.press_a) throw_current(meter);
		break;
	}
	case PH_PUNISH: {
		int d = defender();
		cursor.x += in.aim_axis * team_right_x(d) * 1.5f * dt;
		cursor.z += in.arc_axis * team_dir(d) * 1.5f * dt;
		cursor.x = clampf(cursor.x, -PITCH_HALF_WID, PITCH_HALF_WID);
		cursor.z = d == TEAM_A ? clampf(cursor.z, -PITCH_HALF_LEN, 0) : clampf(cursor.z, 0, PITCH_HALF_LEN);
		if (in.press_a && punish_spot_ok(cursor) && punish_count > 0) {
			Piece &k = kubbs[punish_queue[--punish_count]];
			place_kubb_upright(k, cursor);
			k.half = d;
			k.baseline = false;
			k.tossed_now = false;
			if (punish_count == 0) start_raise();
		}
		break;
	}
	case PH_RAISE: {
		Piece *k = raise_target();
		if (!k) break;
		if (in.press_b) {
			/* Auto-raise everything left on the defender's default choice. */
			while (raise_target()) {
				Footprint fp[2];
				footprints(*raise_target(), fp);
				raise_on(*raise_target(), fp[raise_choice].pos);
				next_raise();
			}
			break;
		}
		if (in.aim_axis < -0.5f || in.aim_axis > 0.5f) {
			/* Pick the footprint on the side the player pushes (their left / right). */
			Footprint fp[2];
			footprints(*k, fp);
			float rx = team_right_x(defender());
			int right = (fp[0].pos.x * rx > fp[1].pos.x * rx) ? 0 : 1;
			int want = in.aim_axis > 0 ? right : 1 - right;
			if (fp[want].valid) raise_choice = want;
		}
		if (in.press_a) {
			Footprint fp[2];
			footprints(*k, fp);
			raise_on(*k, fp[raise_choice].pos);
			next_raise();
		}
		break;
	}
	case PH_GAME_OVER:
		if (in.press_a) reset(1 - winner);
		break;
	default:
		break;
	}
}

static void launch(btRigidBody *b, V3 heading, float speed, float arc, float spin) {
	btVector3 hv = bt(heading), up(0, 1, 0);
	b->setLinearVelocity(hv * (speed * cosf(arc)) + up * (speed * sinf(arc)));
	b->setAngularVelocity(up.cross(hv) * spin);  /* top rotates forward: end over end */
	b->setCcdMotionThreshold(BATON_R);
	b->setCcdSweptSphereRadius(BATON_R * 0.9f);
}

void KubbGame::throw_baton(float power) {
	if (batons_out >= MAX_BATONS || batons_left <= 0) return;
	snapshot();
	float speed = SPEED_MIN + (SPEED_MAX - SPEED_MIN) * clampf(power, 0, 1);
	Piece &b = batons[batons_out++];
	b.w = BATON_R * 2;
	b.h = BATON_LEN;
	b.half = -1;
	add_body(b, baton_shape, BATON_MASS, release_point(), WOOD_FRICTION, WOOD_RESTITUTION);
	b.body->setUserIndex(TAG_BATON);
	launch(b.body, aim_heading(), speed, arc, SPIN_RATE);
	batons_left--;
	impacts_this_throw = 0;
	throw_time = 0;
	rest_frames = 0;
	own_half_hit = false;
	last_throw_forfeited = false;
	baseline_resets = 0;
	phase = PH_FLIGHT;
}

void KubbGame::toss_kubb(float power) {
	if (toss_count <= 0) return;
	int idx = toss_queue[0];
	for (int i = 1; i < toss_count; i++) toss_queue[i - 1] = toss_queue[i];
	toss_count--;
	Piece &k = kubbs[idx];
	float speed = SPEED_MIN + (SPEED_MAX - SPEED_MIN) * clampf(power, 0, 1);
	add_body(k, kubb_shape, KUBB_MASS, release_point(), WOOD_FRICTION, WOOD_RESTITUTION);
	launch(k.body, aim_heading(), speed, arc, KUBB_SPIN_RATE);
	k.throws++;
	k.tossed_now = true;
	k.baseline = false;
	k.toppled = false;
	k.half = defender();
	tossed_piece = idx;
	impacts_this_throw = 0;
	throw_time = 0;
	rest_frames = 0;
	phase = PH_FLIGHT;
}

void KubbGame::update_toppled() {
	if (!tossing) {
		for (int i = 0; i < NUM_KUBBS; i++) {
			Piece &k = kubbs[i];
			if (k.active && !k.toppled && !k.tossed_now && tilt(k.body) > TOPPLE_TILT) k.toppled = true;
		}
	}
	if (king.active && !king.toppled && tilt(king.body) > TOPPLE_TILT) {
		king.toppled = true;
		if (winner < 0) {
			/* I.D: toppling the king before every defender kubb is down loses,
			 * and a tossed kubb can never legally topple it. */
			if (tossing || standing_kubbs(defender()) > 0) { winner = defender(); result = RESULT_KING_EARLY; }
			else { winner = attacker; result = RESULT_KING_WIN; }
		}
	}
}

void KubbGame::count_impacts() {
	int n = dispatcher->getNumManifolds();
	for (int i = 0; i < n; i++) {
		btPersistentManifold *m = dispatcher->getManifoldByIndexInternal(i);
		if (m->getBody0() == ground || m->getBody1() == ground) continue;
		for (int c = 0; c < m->getNumContacts(); c++) {
			const btManifoldPoint &p = m->getContactPoint(c);
			if (p.getLifeTime() == 1 && p.getAppliedImpulse() > 0.05f) impacts_this_throw++;
		}
	}
}

void KubbGame::scan_contacts() {
	/* II.B.11: did this baton touch a field kubb in the attacker's own half? */
	btRigidBody *b = active_baton();
	if (!b || tossing) return;
	int n = dispatcher->getNumManifolds();
	for (int i = 0; i < n; i++) {
		btPersistentManifold *m = dispatcher->getManifoldByIndexInternal(i);
		const btCollisionObject *other = 0;
		if (m->getBody0() == b) other = m->getBody1();
		else if (m->getBody1() == b) other = m->getBody0();
		if (!other) continue;
		bool touching = false;
		for (int c = 0; c < m->getNumContacts(); c++)
			if (m->getContactPoint(c).getDistance() < 0.001f) touching = true;
		if (!touching) continue;
		for (int k = 0; k < NUM_KUBBS; k++) {
			const Piece &p = kubbs[k];
			if (p.body == other && p.active && !p.baseline && p.half == attacker) own_half_hit = true;
		}
	}
}

void KubbGame::snapshot() {
	for (int i = 0; i < NUM_KUBBS; i++) {
		snaps[i].active = kubbs[i].active;
		snaps[i].toppled = kubbs[i].toppled;
		if (kubbs[i].body) kubbs[i].body->getWorldTransform().getOpenGLMatrix(snaps[i].t);
	}
	king_snap.active = king.active;
	king_snap.toppled = king.toppled;
	king.body->getWorldTransform().getOpenGLMatrix(king_snap.t);
	winner_before = winner;
	result_before = result;
}

void KubbGame::restore_body(Piece &p, const Snap &s) {
	if (!s.active || !p.body) return;
	btTransform t;
	t.setFromOpenGLMatrix(s.t);
	set_still(p.body, t);
	p.toppled = s.toppled;
}

void KubbGame::restore(int idx) { restore_body(kubbs[idx], snaps[idx]); }

void KubbGame::end_throw() {
	int d = defender();
	for (int i = 0; i < NUM_KUBBS; i++) {
		Piece &k = kubbs[i];
		/* Leaning past 45 degrees at rest counts as toppled (II.B.9, simplified). */
		if (k.active && !k.toppled && tilt(k.body) > SETTLED_TILT) k.toppled = true;
	}

	if (own_half_hit) {
		/* II.B.11: everything goes back, including a king on a game-ending throw; baton forfeited. */
		for (int i = 0; i < NUM_KUBBS; i++) restore(i);
		restore_body(king, king_snap);
		winner = winner_before;
		result = result_before;
		remove_body(batons[batons_out - 1]);
		last_throw_forfeited = true;
	} else {
		bool field_standing = standing_field_kubbs(d) > 0;
		for (int i = 0; i < NUM_KUBBS; i++) {
			Piece &k = kubbs[i];
			if (!k.active || k.half != d) continue;
			V3 p = position(k.body);
			/* II.B.7: pushed out of bounds without toppling -> back where it was. */
			if (!k.toppled && !in_half(d, p.x, p.z)) restore(i);
			/* II.B.4a: baseline kubb toppled while a field kubb still stands -> raised again. */
			if (k.baseline && k.toppled && !snaps[i].toppled && field_standing) { restore(i); baseline_resets++; }
		}
	}

	if (winner >= 0) phase = PH_GAME_OVER;
	else if (batons_left > 0) phase = PH_AIM;
	else { phase = PH_TURN_CHANGE; timer = 1.5f; }
}

void KubbGame::footprints(const Piece &k, Footprint out[2]) const {
	const btMatrix3x3 &m = k.body->getWorldTransform().getBasis();
	float ax = m[0][1], az = m[2][1];  /* long axis, flattened onto the ground */
	float len = sqrtf(ax * ax + az * az);
	V3 c = position(k.body);
	if (len < 1e-4f) { ax = 0; az = 1; len = 1; }
	ax /= len; az /= len;
	/* II.D.1: raised on an end with two corners kept on the ground, so the
	 * standing kubb's centre ends up (h - w) / 2 from the lying centre. */
	float d = (k.h - k.w) / 2;
	for (int s = 0; s < 2; s++) {
		float sg = s == 0 ? 1.0f : -1.0f;
		out[s].pos = v3(c.x + ax * d * sg, 0, c.z + az * d * sg);
		out[s].valid = in_half(k.half, out[s].pos.x, out[s].pos.z);
		out[s].blocked = false;
		/* II.D.5: obstructed by the king, a stake or another standing kubb. */
		V3 kp = position(king.body);
		if (fabsf(kp.x - out[s].pos.x) < (KING_W + KUBB_W) / 2 && fabsf(kp.z - out[s].pos.z) < (KING_W + KUBB_W) / 2) out[s].blocked = true;
		for (int i = 0; i < NUM_STAKES; i++) {
			V3 sp = stake_pos(i);
			if (fabsf(sp.x - out[s].pos.x) < KUBB_W / 2 + STAKE_R && fabsf(sp.z - out[s].pos.z) < KUBB_W / 2 + STAKE_R) out[s].blocked = true;
		}
		for (int i = 0; i < NUM_KUBBS; i++) {
			const Piece &o = kubbs[i];
			if (&o == &k || !o.active || !o.body || is_lying(o)) continue;
			V3 op = position(o.body);
			if (fabsf(op.x - out[s].pos.x) < KUBB_W && fabsf(op.z - out[s].pos.z) < KUBB_W) out[s].blocked = true;
		}
	}
}

void KubbGame::raise_on(Piece &k, V3 foot) {
	/* Keep the kubb's heading so its square base lines up with where it lay. */
	const btMatrix3x3 &m = k.body->getWorldTransform().getBasis();
	float yaw = atan2f(m[0][1], m[2][1]);
	/* II.D.5b: if something is in the way, raise it touching the obstruction. */
	for (int iter = 0; iter < 20; iter++) {
		bool moved = false;
		for (int i = 0; i < NUM_KUBBS; i++) {
			const Piece &o = kubbs[i];
			if (&o == &k || !o.active || !o.body || is_lying(o)) continue;
			V3 op = position(o.body);
			float dx = foot.x - op.x, dz = foot.z - op.z, dist = sqrtf(dx * dx + dz * dz);
			float need = KUBB_W * 1.02f;
			if (dist < need) {
				if (dist < 1e-4f) { dx = 0; dz = 1; dist = 1; }
				foot.x = op.x + dx / dist * need;
				foot.z = op.z + dz / dist * need;
				moved = true;
			}
		}
		if (!moved) break;
	}
	btTransform t;
	t.setIdentity();
	t.setRotation(btQuaternion(btVector3(0, 1, 0), yaw));
	t.setOrigin(btVector3(foot.x, ground_y(foot.x, foot.z) + KUBB_H / 2 + 0.001f, foot.z));
	set_still(k.body, t);
	k.toppled = false;
	k.tossed_now = false;
	k.baseline = false;
	k.half = defender();
}

bool KubbGame::punish_spot_ok(V3 p) const {
	if (!in_half(defender(), p.x, p.z)) return false;
	V3 kp = position(king.body);
	if (hypotf(p.x - kp.x, p.z - kp.z) < PUNISH_CLEARANCE) return false;
	for (int i = 0; i < NUM_STAKES; i++) {
		V3 s = stake_pos(i);
		if (hypotf(p.x - s.x, p.z - s.z) < PUNISH_CLEARANCE) return false;
	}
	for (int i = 0; i < NUM_KUBBS; i++) {
		const Piece &o = kubbs[i];
		if (!o.active || !o.body) continue;
		V3 op = position(o.body);
		if (hypotf(p.x - op.x, p.z - op.z) < KUBB_W * 1.5f) return false;
	}
	return true;
}

void KubbGame::end_toss() {
	tossed_piece = -1;
	if (winner >= 0) { phase = PH_GAME_OVER; return; }
	if (toss_count > 0) { phase = PH_AIM; return; }
	judge_tosses();
}

void KubbGame::judge_tosses() {
	int d = defender();
	for (int i = 0; i < NUM_KUBBS; i++) {
		Piece &k = kubbs[i];
		if (!k.active || k.half != d || k.baseline) continue;
		bool ok;
		V3 p = position(k.body);
		if (!is_lying(k)) {
			ok = in_half(d, p.x, p.z);      /* II.D.2: landed on an end, 50% in -> already raised */
		} else {
			Footprint fp[2];
			footprints(k, fp);
			ok = fp[0].valid || fp[1].valid;  /* II.C.6: can it be raised in bounds? */
		}
		if (ok) continue;
		remove_body(k);
		if (!k.tossed_now) {
			/* II.C.5a: an established field kubb knocked out is thrown again as if not yet thrown. */
			k.throws = 0;
			k.tossed_now = true;
			toss_queue[toss_count++] = i;
		} else if (k.throws >= 2) {
			punish_queue[punish_count++] = i;  /* II.D.11 */
		} else {
			toss_queue[toss_count++] = i;      /* II.C.6: re-throw */
		}
	}
	if (toss_count > 0) { phase = PH_AIM; return; }
	if (punish_count > 0) {
		phase = PH_PUNISH;
		cursor = v3(0, 0, team_baseline_z(d) * 0.5f);
		return;
	}
	start_raise();
}

void KubbGame::start_raise() {
	int d = defender();
	/* Defender's baseline kubbs bumped over by a tossed kubb go back on their spot. */
	for (int i = 0; i < NUM_KUBBS; i++) {
		Piece &k = kubbs[i];
		if (k.active && k.baseline && k.half == d && is_lying(k)) place_kubb_upright(k, home_spot(i));
	}
	raise_index = -1;
	phase = PH_RAISE;
	next_raise();
}

void KubbGame::next_raise() {
	int d = defender();
	for (;;) {
		raise_index = -1;
		for (int i = 0; i < NUM_KUBBS; i++) {
			const Piece &k = kubbs[i];
			if (k.active && !k.baseline && k.half == d && is_lying(k)) { raise_index = i; break; }
		}
		if (raise_index < 0) { start_baton_phase(); return; }
		Piece &k = kubbs[raise_index];
		Footprint fp[2];
		footprints(k, fp);
		bool ok0 = fp[0].valid && !fp[0].blocked, ok1 = fp[1].valid && !fp[1].blocked;
		if (ok0 && ok1) { raise_choice = 0; return; }  /* II.D.1: defender chooses */
		int pick;
		if (ok0 || ok1) pick = ok0 ? 0 : 1;                       /* II.D.5: the open end */
		else if (fp[0].valid || fp[1].valid) pick = fp[0].valid ? 0 : 1; /* II.D.5c: in-bounds end, touching */
		else pick = 0;                                             /* judged in already; fall back */
		raise_on(k, fp[pick].pos);
	}
}

void KubbGame::start_baton_phase() {
	tossing = false;
	raise_index = -1;
	for (int i = 0; i < NUM_KUBBS; i++) { kubbs[i].tossed_now = false; kubbs[i].throws = 0; }
	/* II.B.2: field kubbs left standing in the attacker's own half create an
	 * advantage line through the one closest to the centre line. */
	has_advantage = false;
	for (int i = 0; i < NUM_KUBBS; i++) {
		const Piece &k = kubbs[i];
		if (!k.active || k.toppled || k.baseline || k.half != attacker) continue;
		float z = position(k.body).z;
		if (!has_advantage || fabsf(z) < fabsf(advantage_z)) advantage_z = z;
		has_advantage = true;
	}
	use_advantage = has_advantage;
	aim = offset = 0;
	arc = ARC_DEFAULT;
	phase = PH_AIM;
}

void KubbGame::begin_turn() {
	for (int i = 0; i < MAX_BATONS; i++) remove_body(batons[i]);
	batons_out = 0;
	attacker = 1 - attacker;
	turn++;
	batons_left = batons_for_turn(turn);
	/* II.C.1: the new attacker gathers every kubb the opponent toppled. */
	toss_count = 0;
	punish_count = 0;
	for (int i = 0; i < NUM_KUBBS; i++) {
		Piece &k = kubbs[i];
		if (!k.active || !k.toppled) continue;
		remove_body(k);
		k.toppled = false;
		k.baseline = false;
		k.throws = 0;
		k.tossed_now = true;
		k.half = defender();
		toss_queue[toss_count++] = i;
	}
	if (toss_count > 0) {
		tossing = true;
		aim = offset = 0;
		arc = KUBB_ARC_DEFAULT;
		phase = PH_AIM;
	} else {
		start_baton_phase();
	}
}

/* Real grass is soft and uneven: a baton cannot balance on its end. A perfectly
 * rigid flat contact lets it, so a slow, near-upright baton touching the lawn
 * gets the tiny push the grass would give (fix for batons landing upright). */
void KubbGame::grass_tips_batons() {
	for (int i = 0; i < MAX_BATONS; i++) {
		Piece &b = batons[i];
		if (!b.active || !b.body) continue;
		if (tilt(b.body) > 0.6f) continue;  /* not near upright */
		const btVector3 &v = b.body->getLinearVelocity();
		if (v.length2() > 0.3f * 0.3f) continue;
		V3 p = position(b.body);
		if (p.y - ground_y(p.x, p.z) > BATON_LEN / 2 + 0.03f) continue;  /* still in the air */
		/* Tip away from straight up along the current lean (or a fixed direction if dead upright). */
		const btMatrix3x3 &m = b.body->getWorldTransform().getBasis();
		btVector3 lean(m[0][1], 0, m[2][1]);
		if (lean.length2() < 1e-6f) lean = btVector3(0.6f, 0, 0.8f);
		lean.normalize();
		btVector3 axis = btVector3(0, 1, 0).cross(lean);
		b.body->activate(true);
		b.body->applyTorqueImpulse(axis * 0.004f);
	}
}

void KubbGame::step(float dt) {
	world->stepSimulation(dt, PHYS_MAX_SUBSTEPS, 1.0f / PHYS_HZ);
	grass_tips_batons();
	update_toppled();
	if (phase == PH_FLIGHT) { count_impacts(); scan_contacts(); }

	switch (phase) {
	case PH_FLIGHT:
		throw_time += dt;
		rest_frames = world_at_rest() ? rest_frames + 1 : 0;
		if ((throw_time > 0.5f && rest_frames >= 20) || throw_time > 7.0f) {
			if (tossing) end_toss(); else end_throw();
		}
		break;
	case PH_TURN_CHANGE:
		timer -= dt;
		if (timer <= 0) begin_turn();
		break;
	default:
		break;
	}
}
