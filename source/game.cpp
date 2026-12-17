#include "game.hpp"
#include "btBulletDynamicsCommon.h"
#include <math.h>
#include <string.h>

static inline btVector3 bt(V3 v) { return btVector3(v.x, v.y, v.z); }
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* Small collision margins: Bullet's default 4 cm would round off a 7 cm kubb
 * and change how it tips. */
static const float SHAPE_MARGIN = 0.002f;

KubbGame::KubbGame() {
	config = new btDefaultCollisionConfiguration();
	dispatcher = new btCollisionDispatcher(config);
	broadphase = new btDbvtBroadphase();
	solver = new btSequentialImpulseConstraintSolver();
	world = new btDiscreteDynamicsWorld(dispatcher, broadphase, solver, config);
	world->setGravity(btVector3(0, -9.81f, 0));

	ground_shape = new btStaticPlaneShape(btVector3(0, 1, 0), 0);
	kubb_shape = new btBoxShape(btVector3(KUBB_W / 2, KUBB_H / 2, KUBB_W / 2));
	king_shape = new btBoxShape(btVector3(KING_W / 2, KING_H / 2, KING_W / 2));
	baton_shape = new btCylinderShape(btVector3(BATON_R, BATON_LEN / 2, BATON_R));
	kubb_shape->setMargin(SHAPE_MARGIN);
	king_shape->setMargin(SHAPE_MARGIN);
	baton_shape->setMargin(SHAPE_MARGIN);

	btRigidBody::btRigidBodyConstructionInfo gi(0, 0, ground_shape);
	gi.m_friction = 0.8f;      /* grass */
	gi.m_restitution = 0.1f;   /* soft lawn, little bounce */
	gi.m_rollingFriction = 0.02f;
	gi.m_spinningFriction = 0.02f;
	ground = new btRigidBody(gi);
	world->addRigidBody(ground);

	memset(kubbs, 0, sizeof(kubbs));
	memset(&king, 0, sizeof(king));
	memset(batons, 0, sizeof(batons));
	reset(TEAM_A);
}

KubbGame::~KubbGame() {
	clear_pieces();
	world->removeRigidBody(ground);
	delete ground;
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

float KubbGame::team_dir(int team) { return team == TEAM_A ? 1.0f : -1.0f; }
float KubbGame::team_right_x(int team) { return -team_dir(team); }
float KubbGame::team_baseline_z(int team) { return team == TEAM_A ? -PITCH_HALF_LEN : PITCH_HALF_LEN; }

int KubbGame::batons_for_turn(int turn) {
	if (turn == 0) return 2;
	if (turn == 1) return 4;
	return 6;
}

void KubbGame::add_piece(Piece &p, btCollisionShape *shape, float mass, float w, float h, int team,
	V3 pos, float friction, float restitution) {
	btVector3 inertia(0, 0, 0);
	shape->calculateLocalInertia(mass, inertia);
	btTransform t;
	t.setIdentity();
	t.setOrigin(bt(pos));
	btRigidBody::btRigidBodyConstructionInfo ci(mass, 0, shape, inertia);
	ci.m_startWorldTransform = t;
	ci.m_friction = friction;
	ci.m_restitution = restitution;
	ci.m_rollingFriction = 0.01f;
	ci.m_spinningFriction = 0.01f;
	ci.m_linearDamping = 0.05f;
	ci.m_angularDamping = 0.15f;
	ci.m_linearSleepingThreshold = 0.05f;   /* defaults (0.8 m/s) would freeze a wobbling kubb */
	ci.m_angularSleepingThreshold = 0.1f;
	p.body = new btRigidBody(ci);
	p.w = w;
	p.h = h;
	p.team = team;
	p.toppled = false;
	p.active = true;
	world->addRigidBody(p.body);
}

void KubbGame::remove_piece(Piece &p) {
	if (!p.body) return;
	world->removeRigidBody(p.body);
	delete p.body;
	p.body = 0;
	p.active = false;
}

void KubbGame::clear_pieces() {
	for (int t = 0; t < NUM_TEAMS; t++)
		for (int i = 0; i < KUBBS_PER_TEAM; i++) remove_piece(kubbs[t][i]);
	remove_piece(king);
	for (int i = 0; i < MAX_BATONS; i++) remove_piece(batons[i]);
}

void KubbGame::reset(int first_team) {
	clear_pieces();
	for (int t = 0; t < NUM_TEAMS; t++)
		for (int i = 0; i < KUBBS_PER_TEAM; i++) {
			V3 p = { -2.0f + i, KUBB_H / 2, team_baseline_z(t) };
			add_piece(kubbs[t][i], kubb_shape, KUBB_MASS, KUBB_W, KUBB_H, t, p, 0.6f, 0.25f);
		}
	V3 kp = { 0, KING_H / 2, 0 };
	add_piece(king, king_shape, KING_MASS, KING_W, KING_H, -1, kp, 0.6f, 0.25f);

	attacker = first_team;
	turn = 0;
	batons_left = batons_for_turn(0);
	batons_out = 0;
	winner = -1;
	result = RESULT_NONE;
	phase = PH_AIM;
	aim = 0;
	offset = 0;
	arc = ARC_DEFAULT;
	meter = meter_t = timer = throw_time = 0;
	rest_frames = 0;
	impacts_this_throw = 0;
}

V3 KubbGame::release_point() const {
	V3 r = { team_right_x(attacker) * offset, RELEASE_HEIGHT,
		team_baseline_z(attacker) - team_dir(attacker) * RELEASE_BACK };
	return r;
}

V3 KubbGame::aim_heading() const {
	V3 h = { team_right_x(attacker) * sinf(aim), 0, team_dir(attacker) * cosf(aim) };
	return h;
}

int KubbGame::standing_kubbs(int team) const {
	int n = 0;
	for (int i = 0; i < KUBBS_PER_TEAM; i++)
		if (kubbs[team][i].active && !kubbs[team][i].toppled) n++;
	return n;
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
	V3 v = { o.x(), o.y(), o.z() };
	return v;
}

float KubbGame::tilt(const btRigidBody *b) const {
	/* Angle between the piece's long axis (local Y) and world up. */
	float upy = b->getWorldTransform().getBasis()[1][1];
	return acosf(clampf(upy, -1.0f, 1.0f));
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

void KubbGame::input(const Input &in, float dt) {
	switch (phase) {
	case PH_AIM:
		aim = clampf(aim + in.aim_axis * 0.6f * dt, -AIM_MAX, AIM_MAX);
		offset = clampf(offset + in.move_axis * 1.2f * dt, -(PITCH_HALF_WID - 0.2f), PITCH_HALF_WID - 0.2f);
		arc = clampf(arc + in.arc_axis * 0.5f * dt, ARC_MIN, ARC_MAX);
		if (in.press_a) { phase = PH_METER; meter_t = 0; meter = 0; }
		break;
	case PH_METER: {
		/* Triangle wave 0 -> 1 -> 0 every 1.6 s. */
		meter_t += dt;
		float m = fmodf(meter_t, 1.6f) / 0.8f;
		meter = m > 1.0f ? 2.0f - m : m;
		if (in.press_a) throw_baton(meter);
		break;
	}
	case PH_GAME_OVER:
		if (in.press_a) reset(1 - winner); /* loser opens the next game */
		break;
	default:
		break;
	}
}

void KubbGame::throw_baton(float power) {
	if (batons_out >= MAX_BATONS || batons_left <= 0) return;
	float speed = SPEED_MIN + (SPEED_MAX - SPEED_MIN) * clampf(power, 0, 1);
	V3 h = aim_heading();
	V3 rp = release_point();
	Piece &b = batons[batons_out++];
	add_piece(b, baton_shape, BATON_MASS, BATON_R * 2, BATON_LEN, attacker, rp, 0.5f, 0.3f);

	btVector3 hv = bt(h), up(0, 1, 0);
	b.body->setLinearVelocity(hv * (speed * cosf(arc)) + up * (speed * sinf(arc)));
	/* Spin axis up x heading makes the top of the baton rotate forward. */
	b.body->setAngularVelocity(up.cross(hv) * SPIN_RATE);
	/* Continuous collision so a fast baton can't pass through a 7 cm kubb. */
	b.body->setCcdMotionThreshold(BATON_R);
	b.body->setCcdSweptSphereRadius(BATON_R * 0.9f);

	batons_left--;
	impacts_this_throw = 0;
	throw_time = 0;
	rest_frames = 0;
	phase = PH_FLIGHT;
}

void KubbGame::update_toppled() {
	for (int t = 0; t < NUM_TEAMS; t++)
		for (int i = 0; i < KUBBS_PER_TEAM; i++) {
			Piece &k = kubbs[t][i];
			if (k.active && !k.toppled && tilt(k.body) > TOPPLE_TILT) k.toppled = true;
		}
	if (king.active && !king.toppled && tilt(king.body) > TOPPLE_TILT) {
		king.toppled = true;
		if (winner < 0) {
			/* Rules I.D: toppling the king before every defender kubb is down loses. */
			int defender = 1 - attacker;
			if (standing_kubbs(defender) > 0) { winner = defender; result = RESULT_KING_EARLY; }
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

void KubbGame::end_throw() {
	/* A kubb left leaning past 45 degrees counts as toppled (rules II.B.9, simplified). */
	for (int t = 0; t < NUM_TEAMS; t++)
		for (int i = 0; i < KUBBS_PER_TEAM; i++) {
			Piece &k = kubbs[t][i];
			if (k.active && !k.toppled && tilt(k.body) > SETTLED_TILT) k.toppled = true;
		}
	if (winner >= 0) phase = PH_GAME_OVER;
	else if (batons_left > 0) phase = PH_AIM;
	else { phase = PH_TURN_CHANGE; timer = 1.5f; }
}

void KubbGame::step(float dt) {
	world->stepSimulation(dt, PHYS_MAX_SUBSTEPS, 1.0f / PHYS_HZ);
	update_toppled();
	if (phase == PH_FLIGHT) count_impacts();

	switch (phase) {
	case PH_FLIGHT:
		throw_time += dt;
		rest_frames = world_at_rest() ? rest_frames + 1 : 0;
		if ((throw_time > 0.5f && rest_frames >= 20) || throw_time > 7.0f) end_throw();
		break;
	case PH_TURN_CHANGE:
		timer -= dt;
		if (timer <= 0) {
			/* Thrown batons are collected. Toppled kubbs stay down until the
			 * field-kubb phase arrives in Step 3. */
			for (int i = 0; i < MAX_BATONS; i++) remove_piece(batons[i]);
			batons_out = 0;
			attacker = 1 - attacker;
			turn++;
			batons_left = batons_for_turn(turn);
			aim = 0;
			offset = 0;
			phase = PH_AIM;
		}
		break;
	default:
		break;
	}
}
