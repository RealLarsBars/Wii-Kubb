/*
 * Wii Kubb game rules on top of Bullet Physics rigid bodies.
 *
 * No Wii headers here, so the same code runs on the Wii and in host-side
 * tests (tests/test_game.cpp).
 *
 * Mirrored concepts (kass rule 10), named explicitly:
 *   - TEAM vs PORT: a team is a side of the game (TEAM_A = 0, TEAM_B = 1).
 *     Ports are controller sockets; main.cpp maps ports to teams.
 *   - SIDES: TEAM_A defends the baseline at z = -PITCH_HALF_LEN and throws
 *     toward +z. TEAM_B defends z = +PITCH_HALF_LEN and throws toward -z.
 *   - LEFT vs RIGHT: aim and offset are relative to the THROWER's view.
 *     Positive = the thrower's right. team_right_x() converts to world x:
 *     -1 for TEAM_A, +1 for TEAM_B.
 */
#ifndef GAME_HPP
#define GAME_HPP

class btDiscreteDynamicsWorld;
class btRigidBody;
class btCollisionShape;
class btDefaultCollisionConfiguration;
class btCollisionDispatcher;
class btBroadphaseInterface;
class btSequentialImpulseConstraintSolver;

struct V3 { float x, y, z; };

enum { TEAM_A = 0, TEAM_B = 1, NUM_TEAMS = 2, KUBBS_PER_TEAM = 5, MAX_BATONS = 6 };

/* Metres and kilograms, from the US National Kubb Championship rules v4.0, I.B and I.C. */
const float PITCH_HALF_WID = 2.5f;
const float PITCH_HALF_LEN = 4.0f;
const float KUBB_W = 0.07f, KUBB_H = 0.15f, KUBB_MASS = 0.4f;
const float KING_W = 0.09f, KING_H = 0.30f, KING_MASS = 1.0f;
const float BATON_LEN = 0.30f, BATON_R = 0.022f, BATON_MASS = 0.25f;

/* Throw controls. */
const float AIM_MAX = 0.35f;          /* radians either side of straight */
const float ARC_MIN = 0.15f, ARC_MAX = 1.0f, ARC_DEFAULT = 0.45f; /* launch elevation */
const float SPEED_MIN = 4.0f, SPEED_MAX = 11.0f;
const float SPIN_RATE = 8.0f;         /* rad/s end over end (rules II.B.1) */
const float RELEASE_HEIGHT = 0.5f, RELEASE_BACK = 0.25f;

/* Physics tuning (see Performance ideas P4-P7 in docs/TASKS.md). */
const float PHYS_HZ = 240.0f;
const int PHYS_MAX_SUBSTEPS = 6;
const float TOPPLE_TILT = 1.05f;      /* ~60 deg: past the 25 deg tipping point, counts as toppled */
const float SETTLED_TILT = 0.785f;    /* 45 deg: at rest leaning this far counts as toppled */

enum Phase { PH_AIM, PH_METER, PH_FLIGHT, PH_TURN_CHANGE, PH_GAME_OVER };
enum Result { RESULT_NONE, RESULT_KING_WIN, RESULT_KING_EARLY };

struct Piece {
	btRigidBody *body;
	float w, h;
	int team;        /* baseline it started on; -1 = king */
	bool toppled;
	bool active;     /* in the world */
};

struct Pose { float m[3][4]; };  /* row-major 3x4, ready for GX */

struct Input {
	float aim_axis;   /* -1..1, + = thrower's right */
	float move_axis;  /* -1..1, + = thrower's right */
	float arc_axis;   /* -1..1, + = higher arc */
	bool press_a;
};

class KubbGame {
public:
	KubbGame();
	~KubbGame();

	void reset(int first_team);
	void input(const Input &in, float dt);
	void step(float dt);
	void throw_baton(float power);

	static float team_dir(int team);
	static float team_right_x(int team);
	static float team_baseline_z(int team);
	static int batons_for_turn(int turn);

	V3 release_point() const;
	V3 aim_heading() const;
	int standing_kubbs(int team) const;
	Pose pose(const btRigidBody *b) const;
	V3 position(const btRigidBody *b) const;
	float tilt(const btRigidBody *b) const;
	bool world_at_rest() const;

	Phase phase;
	int attacker, turn, batons_left, winner;
	Result result;
	float aim, offset, arc, meter, meter_t, timer, throw_time;
	int rest_frames;
	int impacts_this_throw;      /* for wood-clack sounds in Step 4 */

	Piece kubbs[NUM_TEAMS][KUBBS_PER_TEAM];  /* [team whose baseline][slot] */
	Piece king;
	Piece batons[MAX_BATONS];
	int batons_out;              /* batons thrown this turn */
	btRigidBody *active_baton() const { return batons_out ? batons[batons_out - 1].body : 0; }

	btDiscreteDynamicsWorld *world;

private:
	void clear_pieces();
	void add_piece(Piece &p, btCollisionShape *shape, float mass, float w, float h, int team,
		V3 pos, float friction, float restitution);
	void remove_piece(Piece &p);
	void update_toppled();
	void end_throw();
	void count_impacts();

	btDefaultCollisionConfiguration *config;
	btCollisionDispatcher *dispatcher;
	btBroadphaseInterface *broadphase;
	btSequentialImpulseConstraintSolver *solver;
	btRigidBody *ground;
	btCollisionShape *ground_shape, *kubb_shape, *king_shape, *baton_shape;
};

#endif
