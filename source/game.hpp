/*
 * Wii Kubb game rules on top of Bullet Physics rigid bodies.
 *
 * No Wii headers here, so the same code runs on the Wii and in host-side
 * tests (tests/test_game.cpp).
 *
 * Mirrored concepts (kass rule 10), named explicitly:
 *   - TEAM vs PORT: a team is a side of the game (TEAM_A = 0, TEAM_B = 1).
 *     Ports are controller sockets; main.cpp maps ports to teams.
 *   - SIDES / HALVES: TEAM_A defends the baseline at z = -PITCH_HALF_LEN and
 *     the half z in [-L, 0]; it throws toward +z. TEAM_B is the mirror image.
 *     A kubb's `half` is the team whose half it stands in, i.e. the team that
 *     defends it. Baseline kubbs have half == their own team.
 *   - ATTACKER vs DEFENDER: per turn. The attacker tosses kubbs into the
 *     defender's half, the DEFENDER raises them, then the attacker throws
 *     batons. controlling_team() says whose controller is live.
 *   - LEFT vs RIGHT: aim, offset and cursor input are relative to the
 *     controlling player's view. Positive = their right. team_right_x()
 *     converts to world x: -1 for TEAM_A, +1 for TEAM_B.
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

enum { TEAM_A = 0, TEAM_B = 1, NUM_TEAMS = 2, KUBBS_PER_TEAM = 5, NUM_KUBBS = 10, MAX_BATONS = 6 };

/* Metres and kilograms, from the US National Kubb Championship rules v4.0, I.B and I.C. */
const float PITCH_HALF_WID = 2.5f;
const float PITCH_HALF_LEN = 4.0f;
const float KUBB_W = 0.07f, KUBB_H = 0.15f, KUBB_MASS = 0.4f;
const float KING_W = 0.09f, KING_H = 0.30f, KING_MASS = 1.0f;
const float BATON_LEN = 0.30f, BATON_R = 0.022f, BATON_MASS = 0.25f;
const float PUNISH_CLEARANCE = 0.30f;  /* one baton length from king and stakes (II.D.11) */
/* Pitch marking stakes (I.B lists 6; size not given in the rules: assumed 2.5 cm round, 20 cm tall). */
const float STAKE_R = 0.0125f, STAKE_H = 0.20f;
enum { NUM_STAKES = 6 };
/* Wood and grass. Bullet multiplies the two bodies' values, so wood-on-wood
 * restitution is 0.65*0.65 = 0.42 (lively clack) and wood-on-grass 0.065 (dead). */
const float WOOD_FRICTION = 0.63f, WOOD_RESTITUTION = 0.65f;
const float GRASS_FRICTION = 0.8f, GRASS_RESTITUTION = 0.1f;

/* Throw controls. */
const float AIM_MAX = 0.6f;            /* +-34 deg: corner to opposite corner is ~31 deg */
const float ARC_MIN = 0.08f, ARC_MAX = 1.25f, ARC_DEFAULT = 0.45f, KUBB_ARC_DEFAULT = 0.6f;
const float SPEED_MIN = 4.0f, SPEED_MAX = 11.0f;
const float SPIN_RATE = 8.0f;         /* baton, rad/s end over end (II.B.1) */
const float KUBB_SPIN_RATE = 5.0f;    /* tossed kubb, any rotation allowed (II.C.2) */
const float RELEASE_HEIGHT = 0.5f, RELEASE_BACK = 0.25f;

/* Physics tuning (see Performance ideas P4-P7 in docs/TASKS.md). */
const float PHYS_HZ = 240.0f;
const int PHYS_MAX_SUBSTEPS = 6;
const float TOPPLE_TILT = 1.05f;      /* ~60 deg: past the 25 deg tipping point */
const float SETTLED_TILT = 0.785f;    /* 45 deg at rest counts as toppled / lying */

enum Phase {
	PH_AIM,          /* attacker aims (baton or kubb, see tossing) */
	PH_METER,        /* power meter running */
	PH_FLIGHT,       /* thrown object moving; wait for rest */
	PH_PUNISH,       /* defender places punishment kubbs (II.D.11) */
	PH_RAISE,        /* defender raises field kubbs (II.D) */
	PH_TURN_CHANGE,
	PH_GAME_OVER
};
enum Result { RESULT_NONE, RESULT_KING_WIN, RESULT_KING_EARLY };

struct Piece {
	btRigidBody *body;
	float w, h;
	bool active;      /* in the world (false while collected / waiting to be tossed) */
	bool toppled;
	bool baseline;    /* still a baseline kubb (never toppled-and-thrown) */
	int half;         /* team whose half it stands in = team that defends it; king: -1 */
	int throws;       /* times tossed this turn */
	bool tossed_now;  /* tossed this turn, still to be judged/raised */
};

struct Pose { float m[3][4]; };

struct Input {
	float aim_axis;   /* -1..1, + = player's right */
	float move_axis;  /* -1..1, + = player's right */
	float arc_axis;   /* -1..1, + = higher arc / cursor forward */
	bool press_a;
	bool press_b;     /* raise: auto-raise the rest */
	bool press_x;     /* baton phase: toggle baseline / advantage line */
};

struct Footprint { V3 pos; bool valid; bool blocked; };  /* valid = centre in bounds */

class KubbGame {
public:
	KubbGame();
	~KubbGame();

	void reset(int first_team);
	void input(const Input &in, float dt);
	void step(float dt);
	void throw_baton(float power);
	void toss_kubb(float power);
	void throw_current(float power) { if (tossing) toss_kubb(power); else throw_baton(power); }

	static float team_dir(int team);
	static float team_right_x(int team);
	static float team_baseline_z(int team);
	static int batons_for_turn(int turn);
	static bool in_half(int team, float x, float z);  /* 50% rule: centre inside */
	static V3 stake_pos(int i);
	static V3 home_spot(int kubb_index);              /* baseline spot of slot */

	int defender() const { return 1 - attacker; }
	int controlling_team() const;
	V3 release_point() const;
	V3 aim_heading() const;
	int standing_kubbs(int team) const;   /* standing kubbs the team defends */
	int standing_field_kubbs(int team) const;
	bool must_throw_from_baseline() const;
	Pose pose(const btRigidBody *b) const;
	V3 position(const btRigidBody *b) const;
	float tilt(const btRigidBody *b) const;
	bool world_at_rest() const;
	bool is_lying(const Piece &k) const;
	void footprints(const Piece &k, Footprint out[2]) const;
	void raise_on(Piece &k, V3 foot);
	void place_kubb_upright(Piece &k, V3 base);
	bool punish_spot_ok(V3 p) const;
	/* Phase entry points (public so host tests can set up rule situations). */
	void judge_tosses();
	void start_raise();
	void start_baton_phase();
	Piece *raise_target() const { return raise_index >= 0 ? (Piece *)&kubbs[raise_index] : 0; }

	Phase phase;
	int attacker, turn, batons_left, winner;
	Result result;
	float aim, offset, arc, meter, meter_t, timer, throw_time;
	int rest_frames;
	int impacts_this_throw;

	/* Kubb tossing (II.C): toss_queue holds indices of kubbs still to toss. */
	bool tossing;
	int toss_queue[NUM_KUBBS], toss_count;
	int tossed_piece;                 /* kubb in flight, or -1 */
	/* Punishment kubbs waiting for the defender (II.D.11). */
	int punish_queue[NUM_KUBBS], punish_count;
	V3 cursor;
	/* Raising (II.D). */
	int raise_index, raise_choice;
	/* Advantage line (II.B.2): z of the line, valid if has_advantage. */
	bool has_advantage, use_advantage;
	float advantage_z;
	/* Rule II.B.11: a baton hit a field kubb in the attacker's own half. */
	bool own_half_hit, last_throw_forfeited;
	int baseline_resets;   /* baseline kubbs raised again by II.B.4a on the last throw */

	Piece kubbs[NUM_KUBBS];   /* slot t*5+i starts on team t's baseline */
	Piece king;
	Piece batons[MAX_BATONS];
	int batons_out;
	btRigidBody *active_baton() const { return batons_out ? batons[batons_out - 1].body : 0; }
	btRigidBody *active_body() const;

	btDiscreteDynamicsWorld *world;

private:
	void clear_pieces();
	void add_body(Piece &p, btCollisionShape *shape, float mass, V3 pos, float friction, float restitution);
	void remove_body(Piece &p);
	void update_toppled();
	void end_throw();
	void end_toss();
	void next_raise();
	void begin_turn();
	void snapshot();
	void restore(int idx);
	void scan_contacts();
	void count_impacts();
	void grass_tips_batons();

	btDefaultCollisionConfiguration *config;
	btCollisionDispatcher *dispatcher;
	btBroadphaseInterface *broadphase;
	btSequentialImpulseConstraintSolver *solver;
	btRigidBody *ground;
	btCollisionShape *ground_shape, *kubb_shape, *king_shape, *baton_shape;

	struct Snap { float t[16]; bool toppled, active; } snaps[NUM_KUBBS];
	Snap king_snap;
	int winner_before;
	Result result_before;
	btRigidBody *stakes[NUM_STAKES];
	btCollisionShape *stake_shape;
	void restore_body(Piece &p, const Snap &s);
};

#endif
