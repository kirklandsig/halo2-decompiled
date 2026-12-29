/* port: checks the full house test's own planning without the game. That test
   plays games with up to 16 players on several copies (full_house_test.cpp).
   The checks here cover whom the host puts where (full_house_test_board.h,
   _looks.h), what a driver does with its gamepad (_drive.h), which copies hear of
   a meeting (_hits.h) and whom a copy holds for near enough to be heard
   (_voice_map.h). A meeting is a planned attack by one player on another. The
   file also checks the ground under a crate (_world.h), jumps (_jumps.h),
   announcements (_messages.h), the betrayal scene (_boot.h), the player and
   guest mute lists (_mute.h) and waits for the session to close (_meet.h).
   The files run here in a made-up world with a clock and files of its own,
   so nothing waits.
   Start at main for the checks in order. The code above the full_house_test
   includes supplies the world and the calls those headers need.
   full_house_plans_test.py builds and runs it. */
#define PORT_ONLINE_NATIVE	/* what online_host.h declares is for this */
#include "base_definitions.h"
#include <xtl.h>
#include "globals.h"
#include "data_array.h"
#include "network_session_records.h"
#include "equipment.h"
#include "items.h"
#include "kill_volumes.h"
#include "session_lobby.h"
#include "session_lobby_hosting.h"
#include "session_states.h"
#include "network_voice.h"
#include "object_datum.h"
#include "object_kinds.h"
#include "object_markers.h"
#include "online_host.h"
#include "player_queries.h"
#include "player_slot_state.h"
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
	PLAYERS = k_variant_player_limit,
	TICKS_A_SECOND = 30,
	LEFT_STICK_IN = 0x40,
	SEAT_ENTRY_MARKERS = 4,
	RIGHT_STICK_IN = 0x80,
	TEST_PLAYER_COUNT = 3,
	CARS = 4,
	/* Add the player's index to FIRST_UNIT. All players hold the same weapon. */
	FIRST_UNIT = 1,
	WEAPON = 50,
	/* the crate of the ground checks, which is in no table */
	TEST_CRATE = 7,
	OBJECT_SIZE = 0x400,
	/* and what lies in the game's table of objects: a weapon that somebody carries,
	   one that lies free, a power-up and a grenade. Their numbers have the place
	   in the table in the lower half and the identifier in the upper half.
	   This test uses 1 for every identifier. */
	THING_CARRIED = 0,
	THING_WEAPON = 1,
	THING_POWER_UP = 2,
	THING_GRENADE = 3,
	THINGS = 4,
	THING_IDENTIFIER = 1,
	/* Vehicles follow the pickups in the object table. */
	FIRST_PICKUP = THING_IDENTIFIER << k_record_pool_salt_shift,
	FIRST_VEHICLE = FIRST_PICKUP + THINGS,
	CAR_TAG = 2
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

enum { WORLD_FRAME_MS = 33 };	/* milliseconds per frame in the loops that use this clock step */
static unsigned int world_clock = 1000000;	/* milliseconds */
static byte unit_bytes[TEST_PLAYER_COUNT][OBJECT_SIZE], weapon_bytes[OBJECT_SIZE], car_bytes[CARS][OBJECT_SIZE];
static long rides_in[TEST_PLAYER_COUNT];			/* the vehicle a player rides in, or NONE */
static bool on_roof[CARS];
static unsigned int laid_at[CARS];
static long laid[CARS];				/* how often each was laid on its roof */
static bool this_copy_leads;

static byte thing_bytes[THINGS][OBJECT_SIZE];
static s_object_header_datum thing_headers[THINGS + CARS];
static s_record_pool thing_pool;
s_record_pool *g_object_headers = &thing_pool;
s_record_pool *g_player_records;
static byte thing_tags[2][sizeof(s_pickup_equipment_tag)];	/* the power-up's and the grenade's */
static s_tag_instance tag_instances[CAR_TAG + 1];
static s_vehicle_tag_definition car_definition;
static s_unit_seat_definition car_seats[2];
s_tag_instance *g_tag_instances = tag_instances;

/* Look up a simulated object by its table reference or its fixed test number. */
static byte *object_data(long object)
{
	if (object >= FIRST_PICKUP && object < FIRST_VEHICLE + CARS)
		return (byte *)thing_headers[object & k_record_pool_index_mask].object;
	if (object >= FIRST_UNIT && object < FIRST_UNIT + TEST_PLAYER_COUNT)
		return unit_bytes[object - FIRST_UNIT];
	if (object == WEAPON)
		return weapon_bytes;
	return NULL;
}

/* Place the object and center its bounding sphere a little above the ground. */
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
static long game_ticks(void) { return g_game_time_globals->game_time; }
s_loaded_scenario *g_scenario;
s_kill_volume_globals *g_kill_volume_globals;
/* The placement check puts one lethal region on the positive side of the x axis. */
bool __fastcall trigger_volume_contains_point(long, const point3f *point) { return point->x > 0; }

/* Use the same seat search and X button timing as the full house. */
#include "system_link_game_test_actions.h"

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
		put_object(FIRST_PICKUP + i, thing_place(i), 0.0f, 0.1f);
	}
	((s_weapon_firing_view *)thing_bytes[THING_CARRIED])->item_flags = k_item_carried_flag;
	((s_pickup_equipment_tag *)thing_tags[0])->kind = _equipment_camouflage;
	((s_pickup_equipment_tag *)thing_tags[1])->kind = _equipment_grenade;
	tag_instances[0].bytes = thing_tags[0];
	tag_instances[1].bytes = thing_tags[1];
	thing_pool.data = (byte *)thing_headers;
	thing_pool.size = sizeof(thing_headers[0]);
	thing_pool.maximum_count = THINGS + CARS;
}

static void make_the_world(void)
{
	static const vector3f forward = {{1.0f, 0.0f, 0.0f}}, up = {{0.0f, 0.0f, 1.0f}};
	for (long i = 0; i < TEST_PLAYER_COUNT; i++)
	{
		put_object(FIRST_UNIT + i, 100.0f + 3.0f * (real)i, 0.0f, 0.5f);
		unit_bytes_of(i)->weapon_object_indices[0] = WEAPON;
		unit_bytes_of(i)->secondary_weapon_slot = NONE;
		rides_in[i] = NONE;
	}
	((s_weapon_firing_view *)weapon_bytes)->magazines[0].rounds_loaded = 30;
	tag_instances[CAR_TAG].bytes = (byte *)&car_definition;
	car_definition.unit.seats.address = car_seats;
	car_definition.unit.seats.count = 1;
	car_seats[0].flag_bits = 1 << _seat_steer_bit;
	car_seats[1].flag_bits = 1 << _seat_boarding_bit;
	car_seats[1].boarding_target_seat = 0;
	for (long k = 0; k < CARS; k++)
	{
		s_unit_record *car = (s_unit_record *)car_bytes[k];
		thing_headers[THINGS + k].identifier = THING_IDENTIFIER;
		thing_headers[THINGS + k].object = (s_object_common_datum *)car;
		car->object_type = _object_kind_vehicle;
		car->definition_index = CAR_TAG;
		car->parent_index = NONE;
		car->driver_index = FIRST_UNIT;
		put_object(FIRST_VEHICLE + k, 20.0f * (real)k, 50.0f, 1.0f);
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
	long car = object - FIRST_VEHICLE;
	on_roof[car] = up->k < 0.0f;
	laid_at[car] = world_clock;
	laid[car]++;
}
void __stdcall object_change_velocities_and_wake(long, vector3f const *, vector3f const *) {}
static vector3f vehicle_velocity;
static void object_root_read_velocities(long, vector3f *linear, vector3f *angular)
{
	*linear = vehicle_velocity;
	memset(angular, 0, sizeof(*angular));
}
bool vehicle_is_overturned(long object) { return on_roof[object - FIRST_VEHICLE]; }
static s_object_marker entry_markers[SEAT_ENTRY_MARKERS];
static short marker_count;
static vector3f view;
short object_find_markers(long, long, s_object_marker *markers, short, bool)
{
	memcpy(markers, entry_markers, marker_count * sizeof(*markers));
	return marker_count;
}
void __stdcall player_find_interaction_target(long, void *) {}
static void unit_get_eye_position(long, point3f *eye) { memset(eye, 0, sizeof(*eye)); }
static void player_control_point_view(long, vector3f const *along) { view = *along; }
bool weapon_has_ammunition(long) { return true; }
bool weapon_can_dual_wield(long) { return true; }
short player_control_requested_magnification_index(long) { return NONE; }

/* ---- the full house test's own helpers ---- */

static real separation(const real *a, const real *b)
{
	return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}
/* returns the player's unit and, if asked, the vehicle it rides in, or NONE for an unused player slot */
static long player_unit(long player, long *parent)
{
	if (parent)
		*parent = player < TEST_PLAYER_COUNT ? rides_in[player] : NONE;
	return player < TEST_PLAYER_COUNT ? FIRST_UNIT + player : NONE;
}
static bool player_unit_position(long player, real *place)
{
	if (player >= TEST_PLAYER_COUNT)
		return false;
	memcpy(place, unit_bytes_of(player)->position.n, 3 * sizeof(real));
	return true;
}
static bool ground_missing;
static bool ground_at(real, real, real, real *ground)
{
	if (ground_missing)
		return false;
	*ground = 0.0f;
	return true;
}
static void evaluate_seat_marker(const s_unit_seat_definition *, long, const s_object_marker *, const real *, const real *,
	s_seat_marker_test *test)
{
	test->failed = 0;
}
static bool collision_ray(long, const point3f *, const vector3f *, long, long, real *, s_ray_hit *) { return false; }
static bool unit_vitality(long, real *shield, real *body) { *shield = *body = 1.0f; return true; }
bool simulation_object_get_smoothed_position(long, vector3f *) { return false; }
/* ignores requests to turn a player's view in the made-up world */
static void look_along(long, vector3f const *) {}
static int port_window_mouse_aims(int) { return 0; }
/* puts one of the made-up people at a place, and nobody else */
static bool objective_put(long player, const real *place)
{
	if (player >= TEST_PLAYER_COUNT)
		return false;
	put_object(FIRST_UNIT + player, place[0], place[1], 0.5f);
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
static long house_game = 1;
static bool leads(void) { return this_copy_leads; }
static const char *house_file(const char *what)
{
	static char name[64];
	sprintf(name, "client-%.40s", what);	/* this copy is the first client */
	return name;
}
static void path(char *out, const char *, const char *name) { strcpy(out, name); }

/* The copies share an in-memory folder. Each file holds its most recent write. */
enum { SHARED_FILES = 4 };
static struct { char name[64]; int size; byte bytes[256]; } shared_files[SHARED_FILES];

unsigned int PORT_LINK_TEST_CALL port_link_test_milliseconds(void) { return world_clock; }
unsigned int PORT_LINK_TEST_CALL port_link_test_shared_milliseconds(void) { return world_clock; }
/* Creates or replaces a file in memory. Returns 0 on success or -1 if a new
   file needs a slot and all slots are in use. The caller must supply a name
   of at most 63 characters and no more than 256 bytes of data. */
int PORT_LINK_TEST_CALL port_link_test_write(const char *name, const void *data, int size)
{
	for (long i = 0; i < SHARED_FILES; i++)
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
	for (long i = 0; i < SHARED_FILES; i++)
		if (strcmp(shared_files[i].name, name) == 0)
		{
			memcpy(data, shared_files[i].bytes, (size_t)shared_files[i].size);
			return shared_files[i].size;
		}
	return -1;
}

/* ---- voice: every player has a headset, and only what a check says comes from it ---- */

static const real VOICE_REACH = 9.5f;
static const struct { long own_mask; } house_samples = {1};		/* this copy has the first player */
static bool objective_teams;
static unsigned int frames_came[TEST_PLAYER_COUNT];

static long voice_get_player_mask(void) { return (1 << TEST_PLAYER_COUNT) - 1; }
dword voice_get_local_player_mask(void) { return house_samples.own_mask; }
static long voice_get_connected_members(void) { return (1 << TEST_PLAYER_COUNT) - 1; }
long voice_read_enabled_mask(void) { return (1 << TEST_PLAYER_COUNT) - 1; }
static bool voice_position(long player, real *place) { return player_unit_position(player, place); }
static real voice_reach(void) { return VOICE_REACH; }
static bool muted_pair(long, long) { return false; }
void PORT_NET_CALL port_voice_talk(int, int) {}
void PORT_NET_CALL port_voice_heard_anew(unsigned int) {}
int PORT_NET_CALL port_voice_heard_from(unsigned int talker, port_voice_heard *heard)
{
	if (talker >= TEST_PLAYER_COUNT)
		return -1;
	memset(heard, 0, sizeof(*heard));
	heard->frames = heard->off[0] = frames_came[talker];
	return 0;
}
static void step(const char *) {}
static void frame(void) {}
static void pace(void) { world_clock += WORLD_FRAME_MS; }
static void tell(const char *, const char *) {}
static const char *client_file(const char *name) { return name; }
static void wait_for_files(const char *, const char *, long, long, unsigned int) {}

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

/* In the betrayal scene the two clients are teammates. */
enum { SCENE_BOOT = 6 };
static long scene;
static const real OBJECTIVE_FAR = 4.0f;
static long objective_team(long) { return 0; }

#include "full_house_test_board.h"
#include "full_house_test_jumps.h"
#include "full_house_test_looks.h"
#include "full_house_test_hits.h"
#include "full_house_test_messages.h"
#include "full_house_test_boot.h"
#include "full_house_test_drive.h"
#include "full_house_test_voice.h"
#include "full_house_test_voice_map.h"
#include "full_house_test_world.h"

/* Only the session waits and their result run here. The rest of the lobby calls let the whole header compile. */
struct s_session_state_joining_view { long join_result; };
static struct { long state; s_session_state_joining_view state_joining; } g_session_lifecycle_state;
static long locals;
static void house_pads_still(void) {}
static bool menu_is_loaded(void) { return true; }
static void session_status(const char *) {}
static void status(const char *) {}
static void frames(unsigned int, bool (*)(void)) {}
void session_search_menu_open(bool);
void session_search_menu_close(void);
long session_search_menu_next(long);
void session_search_menu_join(long);
#include "test_output.h"
#define printf keep_what_is_said
#include "full_house_test_meet.h"
#undef printf

/* Only the mute lists and expected silence are tested here. The lobby timers are unused. */
extern const unsigned int MUTE_TALK, MUTE_LISTEN, MUTE_PART, MUTE_SETTLE;
extern long original_machine;
static long muted_by_controller[2];
static void set_mute_list(long player, long controller) { muted_by_controller[controller] = player; }
static void mute_list_done(long) {}
#include "full_house_test_mute.h"

/* ---- the checks ---- */

/* A missing floor and ground inside a kill volume both rule out a boarding position. */
static void check_board_ground(void)
{
	static s_loaded_scenario scenario;
	static s_kill_volume_globals volumes;
	static short trigger = 0;
	long count = 1;
	scenario.kill_volume_count = count;
	scenario.kill_volume_triggers = &trigger;
	memcpy(scenario.trigger_volume_count, &count, sizeof(count));
	g_scenario = &scenario;
	g_kill_volume_globals = &volumes;
	real place[3] = {-1, 0, 1};
	ground_missing = true;
	check(!board_safe_ground(place, place[2]), "no boarding over a gap");
	ground_missing = false;
	check(board_safe_ground(place, place[2]) && place[2] == 0, "boarding uses the ground height");
	place[0] = 1;
	check(!board_safe_ground(place, place[2]), "no boarding inside a kill volume");
	g_scenario = NULL;
	g_kill_volume_globals = NULL;
}

/* Check speed with and without the velocity output, then both aircraft maneuvers. */
static void check_drive_motion(void)
{
	real along[2];
	vehicle_velocity = {{3, -4, 12}};
	check(board_speed(FIRST_VEHICLE) == 5 && board_speed(FIRST_VEHICLE, along) == 5 && along[0] == 3 && along[1] == -4,
		"speed ignores vertical motion and the optional velocity keeps its direction");
	vehicle_velocity = {};
	short hint = car_definition.hint_type;
	car_definition.hint_type = _vehicle_hint_tricks;
	s_pad_state pad = {};
	const real at[3] = {};
	drive_steers(0, FIRST_VEHICLE, at, DRIVE_TRICK_CYCLE_MS, &pad);
	check(pad.analog[PAD_JUMP] && pad.left_y == -32767 && !pad.left_x, "a loop pulls the stick back");
	pad = {};
	drive_steers(0, FIRST_VEHICLE, at, 2 * DRIVE_TRICK_CYCLE_MS, &pad);
	check(pad.analog[PAD_JUMP] && !pad.left_y && pad.left_x == 32767, "a roll pushes the stick sideways");
	car_definition.hint_type = hint;
}

/* Equal distances take one turn. Skipping past the last distance keeps its target. */
static void check_drive_targets(void)
{
	const real at[3] = {};
	put_object(FIRST_UNIT + 1, 10, 0, 0.5f);
	put_object(FIRST_UNIT + 2, -10, 0, 0.5f);
	check(drive_target(0, at, 10, 0) == NONE && drive_target(0, at, 9, 1) == 1, "the minimum is strict and ties keep the first player");
	put_object(FIRST_UNIT + 2, 8, 0, 0.5f);
	check(drive_target(0, at, 0, 0) == 2 && drive_target(0, at, 0, 1) == 1 && drive_target(0, at, 0, 2) == 1,
		"the driver advances by distance and stops at the last opponent");
}

/* A rejected pickup must leave the caller's position alone. */
static void check_pickup_slots(void)
{
	s_object_header_datum &header = thing_headers[THING_WEAPON];
	real at[3] = {-1, -2, -3};
	header.identifier = 0;
	check(find_at(THING_WEAPON, at) == FIND_NOTHING, "an empty slot offers no pickup");
	header.identifier = THING_IDENTIFIER;
	header.flags = k_object_header_pending_deletion;
	check(find_at(THING_WEAPON, at) == FIND_NOTHING, "a weapon awaiting deletion stays out of the search");
	header.flags = 0;
	header.object->parent_index = FIRST_UNIT;
	check(find_at(THING_WEAPON, at) == FIND_NOTHING && at[0] == -1 && at[1] == -2 && at[2] == -3,
		"an attached weapon stays out of the search and rejected slots leave the position alone");
	header.object->parent_index = NONE;
	check(find_at(THING_WEAPON, at) == FIND_WEAPON && at[0] == thing_place(THING_WEAPON), "a loose weapon supplies its position");
}

/* Check both controllers' lists and both PCs' expectations through all three lobby parts. */
static void check_mute_parts(void)
{
	const long host = 0;
	house_mute(PLAYER_MUTES, host);
	check(muted_by_controller[0] == host && muted_by_controller[1] == NONE &&
		house_expects_silence(PLAYER_MUTES, true) && house_expects_silence(PLAYER_MUTES, false), "the player's mute affects both PCs");
	house_mute(GUEST_MUTES, host);
	check(muted_by_controller[0] == NONE && muted_by_controller[1] == host &&
		house_expects_silence(GUEST_MUTES, true) && !house_expects_silence(GUEST_MUTES, false), "the guest's mute affects only the client");
	house_mute(NOBODY_MUTES, host);
	check(muted_by_controller[0] == NONE && muted_by_controller[1] == NONE &&
		!house_expects_silence(NOBODY_MUTES, true) && !house_expects_silence(NOBODY_MUTES, false), "clearing both lists restores both PCs");
}

/* Check that the host puts every vehicle on its roof at least once in a
   minute of --board or --board roofs. Each vehicle turns upright one
   second after BOARD_ROOF milliseconds on its roof. */
static void every_vehicle_is_laid_on_its_roof(bool nothing_else, const char *what)
{
	board_asked = this_copy_leads = true;
	board_roofs_only = nothing_else;
	memset(laid, 0, sizeof(laid));
	for (unsigned int end = world_clock + 60000; world_clock < end; world_clock += WORLD_FRAME_MS)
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
	const byte *car = object_data(FIRST_VEHICLE);
	check(board_vehicle_is_free(FIRST_VEHICLE, car), "an empty vehicle on its wheels is free");
	rides_in[0] = FIRST_VEHICLE;
	unit_bytes_of(0)->parent_seat_index = 0;
	check(!board_vehicle_is_free(FIRST_VEHICLE, car), "a vehicle with a driver is taken");
	rides_in[0] = NONE;
	on_roof[0] = true;
	check(!board_vehicle_is_free(FIRST_VEHICLE, car), "an empty vehicle on its roof is unavailable");
	on_roof[0] = false;
}

/* A vehicle keeps its slot even when another slot was used less recently. */
static void check_drive_slots(void)
{
	long filled[MAXIMUM_VEHICLES] = {0};
	unsigned int filled_at[MAXIMUM_VEHICLES] = {0};
	check(drive_vehicle_slot(FIRST_VEHICLE, filled, filled_at) == 0, "the first driver uses the first empty slot");
	for (long i = 0; i < MAXIMUM_VEHICLES; i++)
	{
		filled[i] = FIRST_VEHICLE + i;
		filled_at[i] = 10;
	}
	filled_at[1] = filled_at[3] = 5;
	check(drive_vehicle_slot(FIRST_VEHICLE + 2, filled, filled_at) == 2, "a known vehicle keeps its slot");
	check(drive_vehicle_slot(FIRST_VEHICLE + MAXIMUM_VEHICLES, filled, filled_at) == 1, "a new vehicle takes the first of the oldest slots");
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
	rides_in[0] = FIRST_VEHICLE;
	for (unsigned int end = world_clock + DRIVE_STUCK + 1000; world_clock < end; world_clock += WORLD_FRAME_MS)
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
	put_object(FIRST_UNIT, 0.0f, 0.0f, 0.5f);
	put_object(FIRST_UNIT + 1, 30.0f, 0.0f, 0.5f);
	put_object(FIRST_UNIT + 2, 40.0f, 0.0f, 0.5f);
	check(backs_off(), "a driver that heads for somebody and stands against something backs off");
	put_object(FIRST_UNIT + 1, 3.0f, 0.0f, 0.5f);
	put_object(FIRST_UNIT + 2, 4.0f, 0.0f, 0.5f);
	check(backs_off(), "and so does one with nobody to head for");
}

/* Runs five seconds of hit checks and returns the number of meetings this
   copy knows about. The run lasts longer than the wait from a plan to its
   first shot. */
static long meetings_of_a_play(void)
{
	for (unsigned int end = world_clock + 5000; world_clock < end; world_clock += WORLD_FRAME_MS)
		hits_frame();
	return hits_count;
}

/* Check that this copy sees the first meeting after a player returns and
   can plan a meeting with a standing target when it becomes the host.
   In both cases the file still holds the last plan from an earlier stretch of the same game. */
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
	check(hits_count == 1 && !hits_seen[0].pair.runs, "the first pair in a new play starts with a standing target");
}

/* Check where the host puts players in a minute of --finds: at the weapon that lies
   free and at the power-up. Nobody who holds two weapons is put at the weapon, nobody
   who is busy is put anywhere, and nobody is put at the grenade or at the weapon that
   somebody carries. Things lie apart from each other by more than a player can reach. */
static void players_find_things(void)
{
	long at_weapon[TEST_PLAYER_COUNT] = {0}, at_power_up[TEST_PLAYER_COUNT] = {0};
	long at_carried_weapon_or_grenade = 0;
	unit_bytes_of(1)->secondary_weapon_slot = 0;		/* the second player holds two already, */
	for (unsigned int end = world_clock + 60000; world_clock < end; world_clock += WORLD_FRAME_MS)
	{
		real at[3];
		for (long i = 0; i < TEST_PLAYER_COUNT; i++)
			put_object(FIRST_UNIT + i, 0.0f, 0.0f, 0.5f);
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
	unit_bytes_of(1)->secondary_weapon_slot = NONE;
}

/* Simulates a minute of --voice and returns the milliseconds of speech
   this copy counts as coming from talkers who were never in reach.
   Each remote talker moves away parted milliseconds before its turn.
   Speech starts after the quiet part of the turn and stops when lasts
   milliseconds have passed since the talker moved away. */
static unsigned int far_talk_of_a_minute(unsigned int parted, unsigned int lasts)
{
	house_talks = true;
	house_turn_known = house_turn_judged = false;
	house_turns_judged = house_ms_far_heard = house_ms_heard = 0;
	memset(house_maybe_until, 0, sizeof(house_maybe_until));
	house_clock = world_clock;
	house_play_from = world_clock - HOUSE_MAP_FROM;
	put_object(FIRST_UNIT, 0.0f, 0.0f, 0.5f);
	for (unsigned int passed = 0; passed < 60000; passed += PORT_VOICE_FRAME_MILLISECONDS)
	{
		unsigned int into = passed % HOUSE_MAP_TURN;
		long talker = (long)(passed / HOUSE_MAP_TURN) % TEST_PLAYER_COUNT, next = (talker + 1) % TEST_PLAYER_COUNT;
		for (long i = 1; i < TEST_PLAYER_COUNT; i++)
			put_object(FIRST_UNIT + i, i == talker || (i == next && into >= HOUSE_MAP_TURN - parted) ? 60.0f : 3.0f * (real)i, 0.0f, 0.5f);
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

/* Check the shared start time and the counts a copy gets for a missing talker. */
static void check_lobby_voice(void)
{
	unsigned int start = world_clock;
	unsigned int begin = house_agree_when("", true, TEST_PLAYER_COUNT);
	check(begin == start + HOUSE_START_LEAD_MS && world_clock == start, "the host announces the start without waiting for a frame");
	check(house_agree_when("", false, TEST_PLAYER_COUNT) == begin && world_clock == start + WORLD_FRAME_MS,
		"the client runs a frame before reading the host's time");

	/* A nonzero byte is not a start time. Run through the clock wrap while waiting. */
	port_link_test_write("voice-from", "x", 1);
	start = world_clock = ~0u;
	check(!house_wait_for_start("voice-from", 0, start, 2 * WORLD_FRAME_MS) && world_clock == start + 2 * WORLD_FRAME_MS,
		"a short start file is ignored until the timeout");

	port_voice_heard mark = {};
	unsigned int heard, spoiled;
	house_talk_since(&mark, NONE, &heard, &spoiled);
	check(!heard && !spoiled && !house_frames_off(NONE), "a missing talker has zero frame counts");
}

/* Check repeated sampling while all pickups and vehicles are still in place. */
static void check_world_notes(void)
{
	world_anew();
	thing_headers[THING_WEAPON].flags = k_object_header_pending_deletion;
	world_frame();
	world_frame();
	thing_headers[THING_WEAPON].flags = 0;
	check(world_note_count == THINGS + CARS, "the frame records each object once, even a weapon awaiting deletion");
	const auto &weapon = world_notes[THING_WEAPON];
	const auto &car = world_notes[THINGS];
	check(weapon.clock == world_clock && weapon.type == _object_kind_weapon && weapon.value[0] == thing_place(THING_WEAPON) &&
		car.clock == world_clock && car.type == _object_kind_vehicle && car.number == 0 && car.value[1] == 50.0f && car.on_ground,
		"the weapon and vehicle keep their own positions and share the frame time");
}

/* Check the center and four sides in order, stopping at the first gap. */
static void check_crate_ground(void)
{
	for (hole = 0; hole < GROUND_POINTS; hole++)
	{
		ground_checks = 0;
		check(!world_on_ground(TEST_CRATE, crate_at) && ground_checks == hole + 1, "a gap under the crate stops the ground check");
	}
	ground_checks = 0;
	check(world_on_ground(TEST_CRATE, crate_at) && ground_checks == GROUND_POINTS, "ground under the center and all four sides supports the crate");
}

/* The rides file uses one for a vehicle on its roof and zero for one back on its wheels. */
static void check_roof_records(void)
{
	board_asked = true;
	this_copy_leads = false;
	s_unit_record *car = (s_unit_record *)car_bytes[0];
	board_frame();
	long first = board_note_count;
	car->up.k = -1;
	board_frame();
	car->up.k = 0;
	board_frame();
	car->up.k = 1;
	board_frame();
	check(board_note_count == first + 2 && board_notes[first].key == BOARD_VEHICLE && board_notes[first].value == 1 &&
		board_notes[first + 1].key == BOARD_VEHICLE && board_notes[first + 1].value == 0,
		"the rides record shows the flip and recovery without an extra change on the way");
	board_asked = false;
}

/* A marker too close to aim at is skipped. Of two at the same distance, the first wins. */
static void check_seat_aim(void)
{
	s_pad_state pad = {};
	real distance;
	entry_markers[0].matrix.position.x = 0.01f;
	entry_markers[1].matrix.position.x = 6;
	entry_markers[2].matrix.position.y = 5;
	entry_markers[3].matrix.position.x = 5;
	marker_count = SEAT_ENTRY_MARKERS;
	board_takes_seat(0, 0, FIRST_UNIT, FIRST_VEHICLE, car_seats, 100, &pad, &distance);
	check(distance == 5 && view.i == 0 && view.j == 1 && pad.analog[PAD_USE] == 255, "aim at the first nearest usable marker and press X");
	marker_count = 1;
	pad.analog[PAD_USE] = 0;
	board_takes_seat(0, 0, FIRST_UNIT, FIRST_VEHICLE, car_seats, 700, &pad, &distance);
	check(distance == 100 && view.j == 1 && !pad.analog[PAD_USE], "without a usable marker the view stays put");
	marker_count = 0;
	check(!board_presses(99) && board_presses(100) && board_presses(699) && !board_presses(700) &&
		!board_presses(999) && board_presses(1000), "X goes down and up at the same points in each seat try");
}

/* A driver needs a separate attacker on another machine before the host moves anyone. */
static void check_boarding_pair(void)
{
	car_definition.unit.seats.count = 2;
	entry_markers[0].matrix.position.x = 5;
	car_seats[0].entry_distance = car_seats[1].entry_distance = 2;
	marker_count = 1;
	board_turn = 0;
	for (long i = 0; i < TEST_PLAYER_COUNT; i++)
		session()->players[i].member_index = 0;
	real before = unit_bytes_of(0)->position.x;
	board_seats_a_driver();
	check(board_plan.step == PLAN_RESTS && unit_bytes_of(0)->position.x == before, "no driver is moved without an attacker on another machine");
	for (long i = 0; i < TEST_PLAYER_COUNT; i++)
		session()->players[i].member_index = i;
	board_seats_a_driver();
	check(board_plan.step == PLAN_SEATS && board_plan.driver == 1 && board_plan.attacker_or_flipper == 2 &&
		board_plan.vehicle == FIRST_VEHICLE + 1, "the next turn pairs a driver and attacker on different machines");
	car_definition.unit.seats.count = 1;
	marker_count = 0;
}

/* A passenger waits before asking to get out. A player on foot stops asking after the last try. */
static void check_drive_controls(void)
{
	s_pad_state pad = {};
	drive_asked = true;
	on_roof[0] = false;
	rides_in[1] = FIRST_VEHICLE;
	own_players.players_by_user[1] = 1;
	drive_pad(1, &pad);
	check(!pad.analog[PAD_USE], "a passenger waits before trying to leave");
	world_clock += 2000;
	drive_pad(1, &pad);
	check(pad.analog[PAD_USE] == 255, "a passenger tries to get out with X");
	rides_in[1] = NONE;
	put_object(FIRST_UNIT + 1, 3, 50, 0.5f);
	drive_pad(1, &pad);
	put_object(FIRST_UNIT + 1, 0, 50, 0.5f);
	drive_pad(1, &pad);
	world_clock += 200;
	drive_pad(1, &pad);
	check(pad.analog[PAD_USE] == 255, "a player moved beside a free vehicle tries to enter it");
	world_clock += DRIVE_ASKS;
	pad.analog[PAD_USE] = 0;
	drive_pad(1, &pad);
	check(!pad.analog[PAD_USE], "a player on foot stops asking after the seat tries");
	drive_asked = false;
}

/* Check late notice and a plan spanning clock wrap with room for only its first pair. */
static void check_last_meeting(void)
{
	this_copy_leads = false;
	hits_asked = true;
	hits_directory = "";
	hits_anew();
	const s_hits_plan late = {6, world_clock + HITS_NOTICE_MS, 1, {{0, 1, 0}}};
	port_link_test_write("host-hits-plan", &late, sizeof(late));
	hits_frame();
	check(hits_plan.number == late.number && !hits_count, "a plan arriving exactly at the notice limit is remembered but not watched");
	hits_count = HITS_MEETINGS - 1;
	world_clock = ~0u - HITS_AIM;
	const s_hits_plan plan = {7, world_clock + HITS_AIM, 2, {{1, 0, 1}, {0, 2, 0}}};
	port_link_test_write("host-hits-plan", &plan, sizeof(plan));
	hits_frame();
	s_hits_seen *last = &hits_seen[HITS_MEETINGS - 1];
	check(hits_count == HITS_MEETINGS && last->number == 7 * HITS_PLAN_STRIDE && last->pair.shooter == 1 &&
		last->pair.victim == 0 && last->pair.runs && !last->shot && !last->rounds, "the last free record holds the first pair");
	world_clock = plan.from + HITS_FIRE + HITS_AFTER - 1;
	check(next_watched_meeting(last - 1) == last && hits_busy() == 7, "the copy watches the meeting until the final millisecond");
	world_clock++;
	check(!next_watched_meeting(last - 1) && !hits_busy(), "the copy stops watching and frees the players at the same deadline");
}

/* A change in height alone affects neither the player's step nor the vehicle's change in horizontal velocity. */
static void check_jumps(void)
{
	rides_in[0] = FIRST_VEHICLE;
	jumps_anew();
	for (long tick = 0; tick < 3; tick++)
	{
		world_time.game_time++;
		put_object(FIRST_VEHICLE, tick == 2 ? 3 : 0, tick == 2 ? 4 : 0, 1);
		put_object(FIRST_UNIT + 1, tick == 2 ? 3 : 0, tick == 2 ? 4 : 0, 0.5f);
		unit_bytes_of(1)->position.z = (real)tick;
		((s_unit_record *)car_bytes[0])->position.z = (real)tick;
		jumps_frame();
	}
	check(jump_count == 2 && jump_notes[0].whose == JUMP_OWN_VEHICLE && jump_notes[0].step == 5 &&
		jump_notes[1].whose == JUMP_OTHERS && jump_notes[1].step == 5, "only horizontal changes count as jumps");
	check(jump_comparisons.others_on_foot == 4 && !jump_comparisons.own_on_foot && !jump_comparisons.others_driving &&
		jump_comparisons.own_driving == 1 && jump_way_own == 5 && !jump_way_others, "local driving and remote walking go into separate totals");
	rides_in[0] = NONE;
}

/* Waiting for a closed session must stop immediately on success and respect the time limit otherwise. */
static void check_session_wait(void)
{
	unsigned int start = world_clock;
	session()->state = _network_session_state_none;
	g_session_lifecycle_state.state = _session_manager_state_in_game;
	check(!on_its_own(3 * WORLD_FRAME_MS) && world_clock == start + 3 * WORLD_FRAME_MS, "the wait for the session ends at the time limit");
	said[0] = 0;
	check(!report_return_to_menu(start) && strstr(said, "timed out waiting to return to the main menu"),
		"a closed session and loaded menu are not enough while play continues");
	g_session_lifecycle_state.state = _session_manager_state_none;
	said[0] = 0;
	check(report_return_to_menu(start) && strstr(said, "out of the session and at the main menu"),
		"the last frame can complete the return to the main menu");
	check(on_its_own(0) && on_its_own(3 * WORLD_FRAME_MS) && world_clock == start + 3 * WORLD_FRAME_MS, "an idle session needs no frames even at the deadline");
}

/* The first rider drives and presses X to leave. The next starts out stationary. */
static void check_seated_controls(void)
{
	s_pad_state pad = {};
	board_asked = true;
	rides_in[0] = FIRST_VEHICLE;
	board_pad(0, &pad);
	check(pad.left_y > 0 && !pad.analog[PAD_USE], "the first rider drives on");
	world_clock += 12000;
	board_pad(0, &pad);
	check(!pad.left_y && pad.analog[PAD_USE] == 255, "the rider stops and presses X after the boarding window");
	rides_in[0] = NONE;
	board_pad(0, &pad);
	rides_in[0] = FIRST_VEHICLE;
	board_pad(0, &pad);
	check(!pad.left_y && !pad.analog[PAD_USE], "the next rider starts a fresh wait without driving");
	rides_in[0] = NONE;
	board_asked = false;
}

/* A copy writes the initial appearance and then records camouflage changes only beyond the two thresholds. */
static void check_appearance(void)
{
	static s_player_datum player;
	static s_record_pool players;
	player.identifier = 1;
	players.data = (byte *)&player;
	players.size = sizeof(player);
	players.high_water_index = 1;
	g_player_records = &players;
	looks_anew();
	looks_frame();
	unit_bytes_of(0)->camouflage_strength = 1;
	looks_frame();
	unit_bytes_of(0)->camouflage_strength = 0.5f;
	looks_frame();
	check(look_note_count == LOOKS + 1 && look_notes[LOOKS].about == LOOK_CAMOUFLAGE && look_notes[LOOKS].value == 1,
		"camouflage stays on between the thresholds");
	unit_bytes_of(0)->camouflage_strength = 0;
	looks_frame();
	check(look_note_count == LOOKS + 2 && !look_notes[LOOKS + 1].value, "losing camouflage adds one more appearance record");
	g_player_records = NULL;
}

/* Repeated estimates share a queue entry. Reusing that entry later gives a new announcement. */
static void check_announcements(void)
{
	s_event event = {};
	s_replication_event_node message = {};
	message.data = &event;
	words_anew();
	note_queued_announcement(&message);
	note_queued_announcement(&message);
	message.time++;
	event.subtype = 1;
	note_queued_announcement(&message);
	check(word_count == 2 && !words[0].event.subtype && words[1].event.subtype == 1,
		"the host records a queued announcement once and keeps it when the slot is reused");
}

/* Only the victim moves when the host brings the two clients together. */
static void check_boot_placement(void)
{
	this_copy_leads = true;
	scene = SCENE_BOOT;
	put_object(FIRST_UNIT + 1, 10, 0, 0.5f);
	put_object(FIRST_UNIT + 2, 20, 0, 0.5f);
	boot_host_frame();
	check(unit_bytes_of(1)->position.x == 22.5f && unit_bytes_of(2)->position.x == 20,
		"the host puts the victim beside the betrayer");
	this_copy_leads = false;
}

int __cdecl main(void)
{
	session()->player_count = TEST_PLAYER_COUNT;
	for (long i = 0; i < PLAYERS; i++)
		session()->players[i].member_index = session_players[i].member_index = i;
	world_time.game_time = 1000;
	make_the_world();
	lay_things_about();
	check_world_notes();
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
	check_lobby_voice();
	check_roof_records();
	check_seat_aim();
	check_boarding_pair();
	check_drive_controls();
	check_seated_controls();
	check_boot_placement();
	check_appearance();
	check_announcements();
	check_last_meeting();
	check_jumps();
	check_session_wait();
	check_board_ground();
	check_drive_motion();
	check_drive_targets();
	check_pickup_slots();
	check_mute_parts();
	printf("%d of %d checks pass\n", checks - failures, checks);
	return failures != 0;
}
