/* The system link game test schedules vehicle fire and records the results.
   Start with the cycle below and s_fire_cycle. The gamepad follows this
   plan in pad_fire in system_link_game_test_fire_pad.h. full_house_test.cpp
   also uses FIRE_AIM and unit_vitality here. */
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
     10 to 16 s   while seated, the shooter picks the nearest other player
                  and holds the right trigger. It keeps aiming at that player
                  until it loses the player's position, then picks again
     16 to 17 s   the shooter holds X while seated during the first 700 ms
                  to leave the seat
     17 to 30 s   all still: a player killed comes back

   Every copy keeps what it sees of the first 16 cycles (s_fire_cycle).
   Later cycles stop after the seat tries. The host hands its
   own to the clients for runs longer than 40 seconds, in the shared folder's
   host-fire file for the first game and host-fire-2 for the second. ---- */
enum
{
	FIRST_FIRE_TRY = 1000,	/* first try number reserved for vehicle fire */
	FIRE_CYCLE = 30000,	/* milliseconds of game time */
	FIRE_SEAT_TO = 9000,
	FIRE_FROM = 10000,
	FIRE_TO = 16000,
	FIRE_LEAVE_TO = 17000,
	FIRE_CYCLES = 16	/* so many are kept: eight minutes of them */
};

/* The host looks for a clear shot at distances of 8, 12 and 16, in that
   order. A turret on a platform may need the extra distance. If no clear
   row meets the placement rules, the host tries straight ahead at 8,
   then any row with ground under its center that meets the rules.
   A shorter move of a client's player would not hold. See
   docs/system_link_game.md, "The host's moves of a client's player". */
static const real FIRE_AHEAD[] = {8.0f, 12.0f, 16.0f};
enum { FIRE_DISTANCES = NUMBEROF(FIRE_AHEAD) };
static const real FIRE_APART = 2.0f;	/* how far apart the players of a row stand, side by side */
/* how far above a vehicle's origin its shots begin, about: 0.26 to 0.43 for a
   turret, 0.03 to 0.6 for a vehicle whose driver fires */
static const real FIRE_MUZZLE = 0.4f;
/* how far above its target's origin the shooter aims (a unit that stands on
   the ground has its origin there) */
static const real FIRE_AIM = 0.5f;
/* What the copy saw at the start of firing. Both bits can be set. */
enum
{
	GUNNER_SEAT = 1,		/* the shooter's seat controls the weapon */
	GUNNER_OF_VEHICLE = 2	/* the vehicle named the shooter as its gunner */
};

struct s_fire_cycle
{
	long shooter;		/* NONE until the cycle begins on this copy */
	long vehicle;		/* what the shooter sat in when the fire began, or NONE */
	long gunner_flags;	/* GUNNER_SEAT and GUNNER_OF_VEHICLE */
	long sat_frames;	/* frames of the fire with the shooter in a seat */
	long fire_frames;	/* frames of the fire */
	long objects_start;	/* how many objects the game had when the fire began; -1 until then */
	long objects_most;	/* the most it had at once from then to a second after the fire */
	long shot_frames;	/* frames of the fire with a barrel of the vehicle's weapon firing */
	unsigned int shot;	/* when this copy saw the first of those, by the clock that all copies share; or 0 */
	unsigned int hurt;	/* and when it saw the first player hurt */
	long target;		/* on the shooter's own copy: the nearest player when it takes aim, chosen anew if lost. NONE before that, and on the other copies */
	long placed;		/* how many players the host put in front; -1: no way kept the place rules */
	long judged;		/* judge_the_fire has seen it */
	long units[SAMPLED_PLAYERS];	/* each other player's unit when the fire began, or NONE */
	real shield_start[SAMPLED_PLAYERS];
	real body_start[SAMPLED_PLAYERS];
	real shield_least[SAMPLED_PLAYERS];
	real body_least[SAMPLED_PLAYERS];
	long killed[SAMPLED_PLAYERS];	/* the unit was gone or replaced during the fire or the second after it */
};

struct s_fire_record
{
	long count;
	s_fire_cycle cycles[FIRE_CYCLES];
};

static s_fire_record own_fire;
static s_fire_record host_fire;	/* on a client: the host's */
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

#endif
