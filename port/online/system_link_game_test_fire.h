/* port: the system link game test: players who fire from a vehicle: the plan of
   a cycle, what a copy keeps of each, and the game's collision ray, by which the
   tests find the ground and what stands in a shot's way. full_house_test.cpp
   includes it too. */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_FIRE_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_FIRE_H

/* ---- the vehicle fire (PORT_TEST_ACTIONS 4). The players take turns as the
   shooter, one a cycle, in the order of their player slots: cycle k's is player
   k modulo the session's players. A cycle is thirty seconds of game time, and
   the first begins at FIRST_CYCLE_TICK; every copy reads the same tick count, so
   all agree on who fires:

     0 to 9 s     the seat: the shooter, put beside a vehicle, asks for one
                  with its X button, ten tries of 0.9 s
     9 s          the host puts the others on foot before that vehicle, facing
                  it, where a shot can reach them if possible (place_before_vehicle)
     10 to 16 s   the shooter aims at the nearest of them and holds the right
                  trigger
     16 to 17 s   the X button, to leave the seat
     17 to 30 s   all still: a player killed comes back

   Every copy keeps what it saw of each cycle (s_fire_cycle). The host hands its
   own to the clients, in the file host-fire of the shared folder. ---- */
enum
{
	FIRE_CYCLE = 30000,	/* milliseconds of game time */
	FIRE_SEAT_TO = 9000,
	FIRE_FROM = 10000,
	FIRE_TO = 16000,
	FIRE_LEAVE_TO = 17000,
	FIRE_CYCLES = 16	/* so many are kept: eight minutes of them */
};

/* how far from the vehicle the others stand: 8, or, where no way out is clear
   that near (a turret on a platform), the first of 12 and 16 that has one. A
   shorter move of a client's player would not hold: docs/system_link_game.md, "The host's
   moves of a client's player" */
static const real FIRE_AHEAD[] = {8.0f, 12.0f, 16.0f};
enum { FIRE_DISTANCES = sizeof(FIRE_AHEAD) / sizeof(FIRE_AHEAD[0]) };
static const real FIRE_APART = 2.0f;	/* and how far apart */
/* how far above a vehicle's origin its shots begin, about: 0.26 to 0.43 for a
   turret, 0.03 to 0.6 for a vehicle whose driver fires */
static const real FIRE_MUZZLE = 0.4f;
/* how far above its target's origin the shooter aims (a unit that stands on
   the ground has its origin there) */
static const real FIRE_AIM = 0.5f;
/* the bits of s_fire_cycle's gunner */
enum { GUNNER_SEAT = 1, GUNNER_OF_VEHICLE = 2 };

struct s_fire_cycle
{
	long shooter;		/* NONE until the cycle begins on this copy */
	long vehicle;		/* what the shooter sat in when the fire began, or NONE */
	long gunner;		/* GUNNER_SEAT: the shooter's seat fires the weapon; GUNNER_OF_VEHICLE: the vehicle had it as its gunner */
	long sat_frames;	/* frames of the fire with the shooter in a seat */
	long fire_frames;	/* frames of the fire */
	long objects_start;
	long objects_most;
	long shot_frames;	/* frames of the fire with a barrel of the vehicle's weapon firing */
	unsigned int shot;	/* when this copy saw the first of those, by the clock that all copies share; or 0 */
	unsigned int hurt;	/* and when it saw the first player hurt */
	long target;		/* the nearest player when the shooter takes aim, chosen anew if lost (or NONE) */
	long placed;		/* how many players the host put in front; -1: no way kept the place rules */
	long judged;		/* judge_the_fire has seen it */
	long units[SAMPLED_PLAYERS];	/* each other player's unit when the fire began, or NONE */
	real shield_start[SAMPLED_PLAYERS];
	real body_start[SAMPLED_PLAYERS];
	real shield_least[SAMPLED_PLAYERS];
	real body_least[SAMPLED_PLAYERS];
	long killed[SAMPLED_PLAYERS];	/* the unit was gone or replaced during the fire or the second after it */
};

struct s_host_fire
{
	long count;
	s_fire_cycle cycles[FIRE_CYCLES];
};

static s_host_fire own_fire;
static s_host_fire host_fire;	/* on a client: the host's */
static bool fire_listed;	/* list_the_vehicles has been called in this game */

/* what is left of a unit's shield and body, as fractions of the whole; false
   when there is no such unit */
static bool unit_vitality(long unit_index, real *shield, real *body)
{
	const s_unit_record *object = unit_data(unit_index);
	if (!object)
		return false;
	*body = object->body_vitality;
	*shield = object->shield_vitality;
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

/* what a collision ray stops at: what the game's probe for a biped's footsteps
   does, or what a projectile does (projectile_path_has_collision 0xfc030), which
   hits things that the first passes through, such as the edge of a turret's
   platform */
static const long FOOTSTEP_RAY = 0x84000d;
static const long SHOT_RAY = 0x2480000f;
enum { HIT_AN_OBJECT = 4 };	/* of the kinds of hit; 1 is the level */

struct s_ray_hit
{
	long type;		/* the kind of hit */
	real t;			/* how far along the ray, 0 to 1 */
	real point[3];
	long object_index;	/* what was hit, or NONE for the level */
};

/* the game's collision ray from a point along a vector, past one object and one
   unit (or NONE): whether it hits something, and then how high that is (hit_z)
   and what (what), for who asks */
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
		what->object_index = result.hit.type == HIT_AN_OBJECT ? result.hit.object_index : NONE;
	}
	return hit;
}

/* how high the ground under a place is, from 1 above the place to 4 below it;
   false when there is none */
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
