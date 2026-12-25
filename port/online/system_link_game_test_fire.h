/* port: the system link game test: players who fire from a vehicle: the
   plan and its state. full_house_test.cpp includes it too. */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_FIRE_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_FIRE_H

/* ---- weapons fired from a vehicle (PORT_TEST_ACTIONS 4): the
   players take turns, one a cycle of thirty seconds of game time from tick
   300 on (the walk's ten seconds), in the order of their player slots
   (cycle k's shooter is player k modulo the session's players, the same on
   every copy because each reads the game's own tick count). The shooter is
   put beside a vehicle and asks for a seat with its X button, as in the
   varied cycle; once it sits, the host puts every other player in front of
   that vehicle, and the shooter's gamepad turns its player to the nearest
   of them and holds the right trigger:

     0 to 9 s     the seat: ten tries of 0.9 s, the shooter only
     9 s          the host puts the others 8 from the shooter's
                  vehicle on a clear line (the pair moved 2 to a side
                  when that clears it; 12 or 16 away when nothing at 8
                  does), 2 apart, facing it (a long
                  move: the host's moves of a client's player within 2
                  of where that client has it do not hold, README.md)
     10 to 16 s   the shooter aims at the nearest other player and fires
     16 to 17 s   the X button, to leave the seat
     17 to 30 s   all still (a player killed comes back)

   Every copy keeps, for each cycle, whether the shooter sat in a vehicle
   when the fire began, the objects made while it fired, the frames in
   which the vehicle's weapon had a barrel firing, and each other player's
   shield and body (the object's vitality at 0xf0 and 0xec, damage.cpp's
   object) at the start and at their lowest, or that its unit was gone or
   replaced (killed). The host hands its cycles to the clients (host-fire
   in the shared folder). ---- */
enum
{
	FIRE_CYCLE = 30000,	/* milliseconds of game time */
	FIRE_SEAT_TO = 9000,
	FIRE_FROM = 10000,
	FIRE_TO = 16000,
	FIRE_LEAVE_TO = 17000,
	FIRE_CYCLES = 16
};

/* how far from the vehicle the others stand: 8, or when no way out is
   clear at 8 (a turret on a platform), the first of 12 and 16 that has one */
static const real FIRE_AHEAD[] = {8.0f, 12.0f, 16.0f};
enum { FIRE_DISTANCES = sizeof(FIRE_AHEAD) / sizeof(FIRE_AHEAD[0]) };
static const real FIRE_APART = 2.0f;	/* and how far apart */
/* how far above a vehicle's origin its shots begin: they
   start 0.26 to 0.43 above a gunner's-seat-only vehicle's origin, and 0.03
   to 0.6 above that of a vehicle its driver fires */
static const real FIRE_MUZZLE = 0.4f;
/* where the shooter aims: this far above the target unit's origin (a
   unit put on the ground has its origin there) */
static const real FIRE_AIM = 0.5f;

struct s_fire_cycle
{
	long shooter;		/* NONE until the cycle begins on this copy */
	long vehicle;		/* what the shooter sat in when the fire began, or NONE */
	long gunner;		/* the shooter sat in a gunner's seat (1), and was the vehicle's gunner too (3) */
	long sat_frames;	/* frames of the fire with the shooter in a seat */
	long fire_frames;	/* frames of the fire */
	long objects_start;
	long objects_most;
	long shot_frames;	/* frames of the fire with a barrel of the vehicle's weapon firing */
	unsigned int shot, hurt;	/* when this copy saw the first of them, and the first player hurt, by the clock that all copies share; or 0 */
	long target;		/* the player the shooter aims at, the nearest at the fire's first frame (or NONE) */
	long placed;		/* the host put the others in front (how many; -1: no way kept the place rules) */
	long judged;		/* the fire's end was seen (silent_vehicles) */
	long units[SAMPLED_PLAYERS];	/* each other player's unit when the fire began, or NONE */
	real shield_start[SAMPLED_PLAYERS];
	real body_start[SAMPLED_PLAYERS];
	real shield_least[SAMPLED_PLAYERS];
	real body_least[SAMPLED_PLAYERS];
	long killed[SAMPLED_PLAYERS];	/* the unit was gone or replaced before the fire's end */
};

struct s_host_fire
{
	long count;
	s_fire_cycle cycles[FIRE_CYCLES];
};

static s_host_fire own_fire;
static s_host_fire host_fire;
static bool fire_listed;

/* an object's shield and body vitality (damage.cpp's object: 0xf0 and
   0xec, the fractions of the maximum the damage code keeps) */
static bool unit_vitality(long unit_index, real *shield, real *body)
{
	byte *object = object_data(unit_index);
	if (!object)
		return false;
	*body = *(real *)(object + 0xec);
	*shield = *(real *)(object + 0xf0);
	return true;
}

/* whether a cycle's other player was hurt: its shield or body went down
   by more than a hundredth, or its unit was killed */
static bool fire_hurt(const s_fire_cycle *cycle, long i)
{
	if (cycle->units[i] == NONE)
		return false;
	return cycle->killed[i] || cycle->shield_least[i] < cycle->shield_start[i] - 0.01f ||
		cycle->body_least[i] < cycle->body_start[i] - 0.01f;
}

/* the game's collision ray from a point along a vector, with the flags
   given: whether it hits, and where. FOOTSTEP_RAY is ground_under's flags
   for the biped's footstep probe; SHOT_RAY is the projectile's path test's
   (`projectile_path_has_collision`, 0xfc030), which also stops at things the
   footstep flags pass through (a turret's platform edge, hit type 3) */
static const long FOOTSTEP_RAY = 0x84000d;
static const long SHOT_RAY = 0x2480000f;
/* what a ray hit: the kind of hit (1 the level, 4 an object, as the
   projectile's impact code reads them), how far along the vector (0 to 1),
   where, and the object (NONE for the level) */
struct s_ray_hit
{
	long type;
	real t;
	real point[3];
	long object_index;
};
static bool collision_ray(long flags, const point3f *from, const vector3f *along, long ignore_object, long ignore_unit, real *hit_z,
	s_ray_hit *what = NULL)
{
	union
	{
		byte bytes[0x100];
		struct { long type; real t; real point[3]; byte unknown14[0x40 - 0x14]; long object_index; } hit;
	} result;
	memset(&result, 0, sizeof(result));
	bool hit = collision_trace_line(flags, from, along, ignore_object, ignore_unit, (s_collision_test_result *)&result);
	if (hit && hit_z)
		*hit_z = result.hit.point[2];
	if (hit && what)
	{
		what->type = result.hit.type;
		what->t = result.hit.t;
		memcpy(what->point, result.hit.point, sizeof(what->point));
		what->object_index = result.hit.type == 4 ? result.hit.object_index : NONE;
	}
	return hit;
}

/* the ground within 4 under a place (a ray from 1 above it); false when
   there is none */
static bool ground_at(real x, real y, real z, real *ground_z)
{
	point3f from;
	vector3f down;
	from.x = x;
	from.y = y;
	from.z = z + 1.0f;
	down.i = 0.0f;
	down.j = 0.0f;
	down.k = -5.0f;
	return collision_ray(FOOTSTEP_RAY, &from, &down, NONE, NONE, ground_z);
}

#endif
