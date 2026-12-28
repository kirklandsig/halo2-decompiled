/* port: what the full house test's own planning does, without the game: whom the
   host puts where (full_house_test_board.h, _looks.h), what a driver does with its
   gamepad (_drive.h), which copies hear of a meeting (_hits.h) and whom a copy
   holds for near enough to be heard (_voice_map.h). It also checks the ground
   under a crate (_world.h). The files run here in a made-up
   world with a clock and files of its own, so nothing waits.
   Start at main for the checks in order. The code above the full_house_test
   includes supplies the world and the calls those headers need.
   full_house_plans_test.py builds and runs it. */
#define PORT_ONLINE_NATIVE	/* what online_host.h declares is for this */
#include "base_definitions.h"
#include <xtl.h>
#include "globals.h"
#include "network_session_records.h"
#include "equipment.h"
#include "items.h"
#include "network_voice.h"
#include "object_datum.h"
#include "object_kinds.h"
#include "object_markers.h"
#include "online_host.h"
#include "player_queries.h"
#include "system_link_test_host.h"
#include "test_checks.h"
#include "unit_record.h"
#include "unit_object_type.h"
#include "units.h"
#include "vehicle_tag_definition.h"
#include "weapons.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

/* the compiler layer's copy (port/compat/msvc_runtime.c, which is not linked here) */
extern "C" void *__cdecl port_memcpy(void *to, const void *from, size_t size) { return memmove(to, from, size); }

/* ---- the world: some players, each on a machine of its own, and some vehicles ---- */

enum
{
	PLAYERS = 16,
	MAXIMUM_VEHICLES = 16,
	SEAT_ENTRY_MARKERS = 4,
	RIGHT_STICK_IN = 0x80,
	TEST_PLAYER_COUNT = 3,
	CARS = 4,
	/* the numbers of the objects: a unit for each player, their weapon, the vehicles */
	UNITS = 1,
	WEAPON = 50,
	VEHICLES = 100,
	/* the crate of the ground checks, which is in no table */
	TEST_CRATE = 7,
	OBJECT_SIZE = 0x400,
	/* and what lies in the game's table of objects: a weapon that somebody carries,
	   one that lies free, a power-up and a grenade. Their numbers are as the game
	   makes them: the place in the table, and 1 in the upper half */
	THING_CARRIED = 0,
	THING_WEAPON = 1,
	THING_POWER_UP = 2,
	THING_GRENADE = 3,
	THINGS = 4,
	THING_IDENTIFIER = 1
};
static const real SEAT_UPRIGHT = 0.5f, FIRE_AIM = 0.5f;
static const long SEAT_LINE_RAY = 0, SHOT_RAY = 0;

struct s_pad_state
{
	unsigned short buttons;
	unsigned char analog[8];
	short left_x, left_y, right_x, right_y;
};
struct s_ray_hit
{
	long type;
	long object_index;
};
struct s_seat_marker_test
{
	int failed;
};

static unsigned int world_clock = 1000000;	/* milliseconds */
static byte unit_bytes[TEST_PLAYER_COUNT][OBJECT_SIZE], weapon_bytes[OBJECT_SIZE], car_bytes[CARS][OBJECT_SIZE];
static long rides_in[TEST_PLAYER_COUNT];			/* the vehicle a player drives, or NONE */
static bool on_roof[CARS];
static unsigned int laid_at[CARS];
static long laid[CARS];				/* how often each was laid on its roof */
static bool this_copy_leads;

static byte thing_bytes[THINGS][OBJECT_SIZE];
static s_object_header_datum thing_headers[THINGS];
static s_record_pool thing_pool;
s_record_pool *g_object_headers = &thing_pool;
static byte thing_tags[2][sizeof(s_pickup_equipment_tag)];	/* the power-up's and the grenade's */
static s_tag_instance tag_instances[2];
s_tag_instance *g_tag_instances = tag_instances;

/* Look up a simulated object by its table reference or its fixed test number. */
static byte *object_data(long object)
{
	if (object != NONE && object >> 16 == THING_IDENTIFIER)
		return thing_bytes[object & 0xffff];
	if (object >= UNITS && object < UNITS + TEST_PLAYER_COUNT)
		return unit_bytes[object - UNITS];
	if (object == WEAPON)
		return weapon_bytes;
	if (object >= VEHICLES && object < VEHICLES + CARS)
		return car_bytes[object - VEHICLES];
	return NULL;
}

/* Place the object and centre its bounding sphere a little above the ground. */
static void put_object(long object, real x, real y, real radius)
{
	s_object_common_datum *data = (s_object_common_datum *)object_data(object);
	data->position.x = x;
	data->position.y = y;
	data->position.z = 0.0f;
	data->bounds_center = data->position;
	data->bounds_center.z = 0.3f;
	data->bounds_radius = radius;
}

static s_unit_record *unit_bytes_of(long player) { return (s_unit_record *)unit_bytes[player]; }
static real thing_place(long thing) { return 200.0f + 50.0f * (real)thing; }		/* its x */
static const s_unit_record *unit_data(long unit) { return (const s_unit_record *)object_data(unit); }

static void lay_things_about(void)
{
	for (long i = 0; i < THINGS; i++)
	{
		s_object_common_datum *thing = (s_object_common_datum *)thing_bytes[i];
		thing->parent_index = NONE;
		thing->object_type = i < THING_POWER_UP ? _object_kind_weapon : _object_kind_equipment;
		thing->definition_index = i == THING_GRENADE;
		thing_headers[i].identifier = THING_IDENTIFIER;
		thing_headers[i].object = thing;
		put_object(THING_IDENTIFIER << 16 | i, thing_place(i), 0.0f, 0.1f);
	}
	((s_weapon_firing_view *)thing_bytes[THING_CARRIED])->item_flags = k_item_carried_flag;
	((s_pickup_equipment_tag *)thing_tags[0])->kind = _equipment_camouflage;
	((s_pickup_equipment_tag *)thing_tags[1])->kind = _equipment_grenade;
	tag_instances[0].bytes = thing_tags[0];
	tag_instances[1].bytes = thing_tags[1];
	thing_pool.data = (byte *)thing_headers;
	thing_pool.size = sizeof(thing_headers[0]);
	thing_pool.maximum_count = THINGS;
}

static void make_the_world(void)
{
	static const vector3f forward = {{1.0f, 0.0f, 0.0f}}, up = {{0.0f, 0.0f, 1.0f}};
	for (long i = 0; i < TEST_PLAYER_COUNT; i++)
	{
		put_object(UNITS + i, 100.0f + 3.0f * (real)i, 0.0f, 0.5f);
		unit_bytes_of(i)->weapon_object_indices[0] = WEAPON;
		unit_bytes_of(i)->secondary_weapon_index = NONE;
		rides_in[i] = NONE;
	}
	((s_weapon_firing_view *)weapon_bytes)->magazines[0].rounds_loaded = 30;
	for (long k = 0; k < CARS; k++)
	{
		put_object(VEHICLES + k, 20.0f * (real)k, 50.0f, 1.0f);
		s_unit_record *car = (s_unit_record *)car_bytes[k];
		car->forward = forward;
		car->up = up;
		car->replication_entity_index = k;
	}
}

/* ---- the game's calls, as this world answers them ---- */

static s_local_player_assignments own_players;
s_local_player_assignments *g_local_player_assignments = &own_players;
static s_game_time_globals world_time;
s_game_time_globals *g_game_time_globals = &world_time;
static byte session_bytes[sizeof(c_network_game_session)];
static s_network_session_player session_players[PLAYERS];

static c_network_game_session *session(void) { return (c_network_game_session *)session_bytes; }
static void *voice_get_players(void) { return session_players; }
static long voice_get_host_member(void) { return 0; }
bool __fastcall voice_players_on_same_side(long, long) { return false; }
bool voice_player_is_alive(long) { return true; }

static point3f *object_get_world_position(long object, point3f *place)
{
	*place = ((const s_object_common_datum *)object_data(object))->position;
	return place;
}
static void object_set_position_and_axes(long object, point3f const *, vector3f const *, vector3f const *up, void const *, bool)
{
	on_roof[object - VEHICLES] = up->k < 0.0f;
	laid_at[object - VEHICLES] = world_clock;
	laid[object - VEHICLES]++;
}
void __stdcall object_change_velocities_and_wake(long, vector3f const *, vector3f const *) {}
static void object_root_read_velocities(long, vector3f *linear, vector3f *angular)
{
	memset(linear, 0, sizeof(*linear));		/* every vehicle stands against something */
	memset(angular, 0, sizeof(*angular));
}
bool vehicle_is_overturned(long object) { return on_roof[object - VEHICLES]; }
short object_find_markers(long, long, s_object_marker *, short, bool) { return 0; }
void __stdcall player_find_interaction_target(long, void *) {}
static void unit_get_eye_position(long, point3f *eye) { memset(eye, 0, sizeof(*eye)); }
static void player_control_point_view(long, vector3f const *) {}
bool weapon_has_ammunition(long) { return true; }
bool weapon_can_dual_wield(long) { return true; }
short player_control_requested_magnification_index(long) { return NONE; }

/* ---- the full house test's own helpers ---- */

static real separation(const real *a, const real *b)
{
	return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}
/* returns the player's unit and, if asked, the vehicle it drives, or NONE for an unused player slot */
static long player_unit(long player, long *parent)
{
	if (parent)
		*parent = player < TEST_PLAYER_COUNT ? rides_in[player] : NONE;
	return player < TEST_PLAYER_COUNT ? UNITS + player : NONE;
}
static bool player_unit_position(long player, real *place)
{
	if (player >= TEST_PLAYER_COUNT)
		return false;
	memcpy(place, unit_bytes_of(player)->position.n, 3 * sizeof(real));
	return true;
}
/* lists all the vehicles in the made-up world and returns their count */
static long find_vehicles(long *vehicles)
{
	for (long k = 0; k < CARS; k++)
		vehicles[k] = VEHICLES + k;
	return CARS;
}
static long vehicle_seats(const byte *) { return 1; }
static const s_unit_seat_definition *seat_definition(const byte *, long seat)
{
	static s_unit_seat_definition driver;
	driver.flag_bits = 1 << _seat_steer_bit;
	return seat == 0 ? &driver : NULL;
}
static const s_unit_definition *unit_definition(const s_unit_record *) { return NULL; }
static bool vehicle_barrel_firing(long) { return false; }
static long driven_by(long player) { return rides_in[player]; }
static bool ground_at(real, real, real, real *ground) { *ground = 0.0f; return true; }
static long kill_volume_at(const real *) { return NONE; }
static void evaluate_seat_marker(const s_unit_seat_definition *, long, const s_object_marker *, const real *, const real *,
	s_seat_marker_test *test)
{
	test->failed = 1;
}
static bool collision_ray(long, const point3f *, const vector3f *, long, long, real *, s_ray_hit *) { return false; }
static bool unit_vitality(long, real *shield, real *body) { *shield = *body = 1.0f; return true; }
static bool drawn_place(long player, long *unit, real *place) { *unit = player_unit(player, NULL); return player_unit_position(player, place); }
/* ignores requests to turn a player's view in the made-up world */
static void look_along(long, vector3f const *) {}
static int port_window_mouse_aims(int) { return 0; }
/* puts one of the made-up people at a place, and nobody else */
static bool objective_put(long player, const real *place)
{
	if (player >= TEST_PLAYER_COUNT)
		return false;
	put_object(UNITS + player, place[0], place[1], 0.5f);
	return true;
}
/* always finds a place the requested distance along the x axis from the given point */
static bool objective_in_sight(const real *middle, long, real apart, real, real *place)
{
	memcpy(place, middle, 3 * sizeof(real));
	place[0] += apart;
	return true;
}
static bool objective_beside(const real *middle, long turn, real *place) { return objective_in_sight(middle, turn, 2.5f, 0.6f, place); }
static unsigned int objective_put_at[PLAYERS];

static bool drive_asked;
static real jump_way[2], jump_fastest;
static long house_game = 1;
static bool leads(void) { return this_copy_leads; }
static const char *house_file(const char *what)
{
	static char name[64];
	sprintf(name, "client-%.40s", what);	/* this copy is the first client */
	return name;
}
static void path(char *out, const char *, const char *name) { strcpy(out, name); }

/* the folder that all copies share: the last files written. A read ignores the size given it. */
static struct { char name[64]; int size; byte bytes[256]; } shared_files[4];

unsigned int PORT_LINK_TEST_CALL port_link_test_milliseconds(void) { return world_clock; }
unsigned int PORT_LINK_TEST_CALL port_link_test_shared_milliseconds(void) { return world_clock; }
/* Creates or replaces a file in memory. Returns 0 on success or -1 if a new
   file needs a slot and all four are in use. The caller must supply a name
   of at most 63 characters and no more than 256 bytes of data. */
int PORT_LINK_TEST_CALL port_link_test_write(const char *name, const void *data, int size)
{
	for (long i = 0; i < 4; i++)
		if (!shared_files[i].name[0] || strcmp(shared_files[i].name, name) == 0)
		{
			strcpy(shared_files[i].name, name);
			shared_files[i].size = size;
			memcpy(shared_files[i].bytes, data, (size_t)size);
			return 0;
		}
	return -1;
}
/* reads the whole file from memory regardless of the size given and returns its size, or -1 if missing */
int PORT_LINK_TEST_CALL port_link_test_read(const char *name, void *data, int)
{
	for (long i = 0; i < 4; i++)
		if (strcmp(shared_files[i].name, name) == 0)
		{
			memcpy(data, shared_files[i].bytes, (size_t)shared_files[i].size);
			return shared_files[i].size;
		}
	return -1;
}

/* ---- voice: every player has a headset, and only what a check says comes from it ---- */

static const real VOICE_REACH = 9.5f;
static struct { long own_mask; } house = {1};		/* this copy has the first player */
static bool objective_teams;
static unsigned int frames_came[TEST_PLAYER_COUNT];

static long voice_get_player_mask(void) { return (1 << TEST_PLAYER_COUNT) - 1; }
dword voice_get_local_player_mask(void) { return house.own_mask; }
static long voice_get_connected_members(void) { return (1 << TEST_PLAYER_COUNT) - 1; }
long voice_read_enabled_mask(void) { return (1 << TEST_PLAYER_COUNT) - 1; }
static bool voice_position(long player, real *place) { return player_unit_position(player, place); }
static real voice_reach(void) { return VOICE_REACH; }
static bool muted_pair(long, long) { return false; }
void PORT_NET_CALL port_voice_talk(int, int) {}
void PORT_NET_CALL port_voice_heard_anew(unsigned int) {}
int PORT_NET_CALL port_voice_heard_from(unsigned int talker, port_voice_heard *heard)
{
	memset(heard, 0, sizeof(*heard));
	heard->frames = heard->off[0] = frames_came[talker];
	return 0;
}
static void step(const char *) {}
static void frame(void) {}
static void pace(void) {}
static void tell(const char *, const char *) {}
static const char *client_file(const char *name) { return name; }
static void wait_for_files(const char *, const char *, long, long, unsigned int) {}

/* The switch has no part in the ground checks. */
enum { SEARCH_DIRECTIONS = 1 };
static const double SEARCH_ANGLE = 0.0;
static void objective_put_somebody(const real *, bool (*)(long, long), long) {}

/* The ground under the crate: world_on_ground has to ask for these points, its center and four sides, in this order. */
static const real crate_at[] = {2, 3, 4};
static const real ground_points[][2] = {{2, 3}, {2.4f, 3}, {1.6f, 3}, {2, 3.4f}, {2, 2.6f}};
static const long GROUND_POINTS = sizeof(ground_points) / sizeof(ground_points[0]);
static long ground_checks;	/* calls of ground_below so far */
static long hole;	/* the point with no ground under it, or one past the last for none */

/* Whether there is ground: true for each point in its turn but the hole, false for anything unexpected. */
static bool ground_below(long thing, real x, real y, real z, real depth)
{
	long i = ground_checks++;
	return i < GROUND_POINTS && i != hole && thing == TEST_CRATE && x == ground_points[i][0] && y == ground_points[i][1] &&
		z == crate_at[2] && depth == 1;
}

#include "full_house_test_board.h"
#include "full_house_test_looks.h"
#include "full_house_test_hits.h"
#include "full_house_test_drive.h"
#include "full_house_test_voice.h"
#include "full_house_test_voice_map.h"
#include "full_house_test_world.h"

/* ---- the checks ---- */

enum { FRAME = 33 };

/* Check that the host puts every vehicle on its roof at least once in a
   minute of --board or --board roofs. Each vehicle turns upright one
   second after BOARD_ROOF milliseconds on its roof. */
static void every_vehicle_is_laid_on_its_roof(bool nothing_else, const char *what)
{
	board_asked = this_copy_leads = true;
	board_roofs_only = nothing_else;
	memset(laid, 0, sizeof(laid));
	for (unsigned int end = world_clock + 60000; world_clock < end; world_clock += FRAME)
	{
		board_frame();
		for (long k = 0; k < CARS; k++)
			on_roof[k] = on_roof[k] && world_clock - laid_at[k] < BOARD_ROOF + 1000;
	}
	long none = 0;
	for (long k = 0; k < CARS; k++)
		none += laid[k] == 0;
	printf("laid on their roofs in a minute: %ld, %ld, %ld and %ld times\n", laid[0], laid[1], laid[2], laid[3]);
	check(none == 0, what);
	board_asked = this_copy_leads = false;
}

/* Only an empty vehicle on its wheels is available for driving or a roof trial. */
static void check_free_vehicle(void)
{
	const byte *car = object_data(VEHICLES);
	check(board_vehicle_is_free(VEHICLES, car), "an empty vehicle on its wheels is free");
	rides_in[0] = VEHICLES;
	unit_bytes_of(0)->parent_seat_index = 0;
	check(!board_vehicle_is_free(VEHICLES, car), "a vehicle with a driver is taken");
	rides_in[0] = NONE;
	on_roof[0] = true;
	check(!board_vehicle_is_free(VEHICLES, car), "an empty vehicle on its roof is unavailable");
	on_roof[0] = false;
}

/* A vehicle keeps its slot even when another slot was used less recently. */
static void check_drive_slots(void)
{
	long filled[MAXIMUM_VEHICLES] = {0};
	unsigned int filled_at[MAXIMUM_VEHICLES] = {0};
	check(drive_vehicle_slot(VEHICLES, filled, filled_at) == 0, "the first driver uses the first empty slot");
	for (long i = 0; i < MAXIMUM_VEHICLES; i++)
	{
		filled[i] = VEHICLES + i;
		filled_at[i] = 10;
	}
	filled_at[1] = filled_at[3] = 5;
	check(drive_vehicle_slot(VEHICLES + 2, filled, filled_at) == 2, "a known vehicle keeps its slot");
	check(drive_vehicle_slot(VEHICLES + MAXIMUM_VEHICLES, filled, filled_at) == 1, "a new vehicle takes the first of the oldest slots");
}

/* --drive: whether a driver whose vehicle does not move backs off within some seconds */
static bool backs_off(void)
{
	bool backs = false;
	s_pad_state pad;
	drive_asked = true;
	rides_in[0] = NONE;
	memset(&pad, 0, sizeof(pad));
	drive_pad(0, &pad);
	rides_in[0] = VEHICLES;
	for (unsigned int end = world_clock + DRIVE_STUCK + 1000; world_clock < end; world_clock += FRAME)
	{
		drive_pad(0, &pad);
		backs = backs || pad.left_y < 0;
	}
	rides_in[0] = NONE;
	drive_asked = false;
	return backs;
}

static void a_driver_backs_off(void)
{
	put_object(UNITS, 0.0f, 0.0f, 0.5f);
	put_object(UNITS + 1, 30.0f, 0.0f, 0.5f);
	put_object(UNITS + 2, 40.0f, 0.0f, 0.5f);
	check(backs_off(), "a driver that heads for somebody and stands against something backs off");
	put_object(UNITS + 1, 3.0f, 0.0f, 0.5f);
	put_object(UNITS + 2, 4.0f, 0.0f, 0.5f);
	check(backs_off(), "and so does one with nobody to head for");
}

/* Runs five seconds of hit checks and returns the number of meetings this
   copy knows about. The run lasts longer than the wait from a plan to its
   first shot. */
static long meetings_of_a_play(void)
{
	for (unsigned int end = world_clock + 5000; world_clock < end; world_clock += FRAME)
		hits_frame();
	return hits_count;
}

/* Check that this copy sees the first meeting after a player returns and
   can plan a meeting with a standing target when it becomes the host.
   In both cases the file still holds the last plan from the previous game. */
static void every_copy_hears_of_a_meeting(void)
{
	static const s_hits_plan before = {3, 500000, 1, {{0, 1, 0}}};
	hits_asked = true;
	hits_directory = "";
	port_link_test_write("host-hits-plan", &before, sizeof(before));
	hits_anew();
	hits_frame();
	world_clock += 1000;
	const s_hits_plan first = {1, world_clock + HITS_AIM, 1, {{1, 0, 0}}};
	port_link_test_write("host-hits-plan", &first, sizeof(first));
	check(meetings_of_a_play() == 1, "a copy hears of the first meeting after somebody came back");

	world_clock += 20000;
	port_link_test_write("host-hits-plan", &before, sizeof(before));
	hits_anew();
	this_copy_leads = true;
	check(meetings_of_a_play() > 0, "and of those that a client plans, once it leads in the host's place");
	check(hits_count == 1 && !hits_seen[0].plan.runs, "the first pair in a new play starts with a standing target");
}

/* --finds: who has been put at what in a minute. Things lie apart from each other
   by more than a player can reach */
static void players_find_things(void)
{
	long at_weapon[TEST_PLAYER_COUNT] = {0}, at_power_up[TEST_PLAYER_COUNT] = {0};
	long at_carried_weapon_or_grenade = 0;
	unit_bytes_of(1)->secondary_weapon_index = 0;		/* the second player holds two already, */
	rides_in[2] = NONE;
	for (unsigned int end = world_clock + 60000; world_clock < end; world_clock += FRAME)
	{
		real at[3];
		for (long i = 0; i < TEST_PLAYER_COUNT; i++)
			put_object(UNITS + i, 0.0f, 0.0f, 0.5f);
		finds_host_frame(FIND_WEAPON | FIND_POWER_UP, 1 << 2);		/* and the third is busy */
		for (long i = 0; i < TEST_PLAYER_COUNT; i++)
		{
			player_unit_position(i, at);
			at_weapon[i] += at[0] == thing_place(THING_WEAPON);
			at_power_up[i] += at[0] == thing_place(THING_POWER_UP);
			at_carried_weapon_or_grenade += at[0] == thing_place(THING_CARRIED) || at[0] == thing_place(THING_GRENADE);
		}
	}
	printf("put at the weapon that lies free: %ld, %ld and %ld times; at the power-up: %ld, %ld and %ld times; elsewhere %ld times\n",
		at_weapon[0], at_weapon[1], at_weapon[2], at_power_up[0], at_power_up[1], at_power_up[2], at_carried_weapon_or_grenade);
	check(at_weapon[0] > 2 && at_power_up[0] + at_power_up[1] > 2, "players are put at a weapon that lies free, and at a power-up");
	check(!at_weapon[1] && !at_weapon[2] && !at_power_up[2] && !at_carried_weapon_or_grenade,
		"at the weapon nobody who holds two, and nobody who is busy anywhere, nor anybody at a grenade or at what somebody carries");
	unit_bytes_of(1)->secondary_weapon_index = NONE;
}

/* Simulates a minute of --voice and returns the milliseconds of speech
   this copy counts as coming from talkers who were never in reach.
   Each remote talker moves away parted milliseconds before its turn.
   Speech starts after the quiet part of the turn and stops when lasts
   milliseconds have passed since the talker moved away. */
static unsigned int far_talk_of_a_minute(unsigned int parted, unsigned int lasts)
{
	house_talks = true;
	house_turn_known = house_turn_on = false;
	house_turns_judged = house_ms_far_heard = house_ms_heard = 0;
	memset(house_maybe_until, 0, sizeof(house_maybe_until));
	house_clock = world_clock;
	house_play_from = world_clock - HOUSE_MAP_FROM;
	put_object(UNITS, 0.0f, 0.0f, 0.5f);
	for (unsigned int passed = 0; passed < 60000; passed += PORT_VOICE_FRAME_MILLISECONDS)
	{
		unsigned int into = passed % HOUSE_MAP_TURN;
		long talker = (long)(passed / HOUSE_MAP_TURN) % TEST_PLAYER_COUNT, next = (talker + 1) % TEST_PLAYER_COUNT;
		for (long i = 1; i < TEST_PLAYER_COUNT; i++)
			put_object(UNITS + i, i == talker || (i == next && into >= HOUSE_MAP_TURN - parted) ? 60.0f : 3.0f * (real)i, 0.0f, 0.5f);
		frames_came[talker] += into >= HOUSE_MAP_QUIET && into + parted < lasts;
		house_voice_frame();
		world_clock += PORT_VOICE_FRAME_MILLISECONDS;
	}
	house_talks = false;
	printf("talkers that part %u ms before their turns and are heard for %u ms more: %ld turns of others, %u ms came, %u of them from out of reach\n",
		parted, lasts, house_turns_judged, house_ms_heard, house_ms_far_heard);
	return house_ms_far_heard;
}

static void a_copy_knows_who_was_near(void)
{
	check(far_talk_of_a_minute(20, 900) == 0 && house_ms_heard > 0, "who was near until just before its turn may still be heard for a while");
	check(far_talk_of_a_minute(2000, 2900) > 0, "but not who has been far away for longer");
}

/* Check the centre and four sides in order, stopping at the first gap. */
static void check_crate_ground(void)
{
	for (hole = 0; hole < GROUND_POINTS; hole++)
	{
		ground_checks = 0;
		check(!world_on_ground(TEST_CRATE, crate_at) && ground_checks == hole + 1, "a gap under the crate stops the ground check");
	}
	ground_checks = 0;
	check(world_on_ground(TEST_CRATE, crate_at) && ground_checks == GROUND_POINTS, "ground under the centre and all four sides supports the crate");
}

int __cdecl main(void)
{
	session()->player_count = TEST_PLAYER_COUNT;
	for (long i = 0; i < PLAYERS; i++)
		session()->players[i].member_index = session_players[i].member_index = i;
	world_time.game_time = 1000;
	make_the_world();
	lay_things_about();
	check_free_vehicle();
	check_drive_slots();
	every_vehicle_is_laid_on_its_roof(true, "with nothing but vehicles on their roofs, every vehicle has its turn");
	/* Between roof trials the host tries to arrange a boarding. Each car has
	   only a driver's seat, so the host skips it before placing a driver. */
	every_vehicle_is_laid_on_its_roof(false, "and with drivers in between");
	a_driver_backs_off();
	players_find_things();
	every_copy_hears_of_a_meeting();
	a_copy_knows_who_was_near();
	check_crate_ground();
	printf("%d of %d checks pass\n", checks - failures, checks);
	return failures != 0;
}
