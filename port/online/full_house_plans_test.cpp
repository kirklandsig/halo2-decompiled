/* port: what the full house test's own planning does, without the game: whom the
   host puts where (full_house_test_board.h), what a driver does with its gamepad
   (_drive.h) and which copies hear of a meeting (_hits.h). The three files run
   here in a made-up world with a clock and files of its own, so nothing waits.
   full_house_plans_test.py builds and runs it. */
#include "base_definitions.h"
#include <xtl.h>
#include "globals.h"
#include "network_session_records.h"
#include "network_voice.h"
#include "object_markers.h"
#include "player_queries.h"
#include "system_link_test_host.h"
#include "test_checks.h"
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
	PEOPLE = 3,
	CARS = 4,
	/* the numbers of the objects: a unit for each player, their weapon, the vehicles */
	UNITS = 1,
	WEAPON = 50,
	VEHICLES = 100,
	OBJECT_SIZE = 0x400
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
static byte unit_bytes[PEOPLE][OBJECT_SIZE], weapon_bytes[OBJECT_SIZE], car_bytes[CARS][OBJECT_SIZE];
static long rides_in[PEOPLE];			/* the vehicle a player drives, or NONE */
static bool on_roof[CARS];
static unsigned int laid_at[CARS];
static long laid[CARS];				/* how often each was laid on its roof */
static bool this_copy_leads;

static byte *object_data(long object)
{
	return object >= UNITS && object < UNITS + PEOPLE ? unit_bytes[object - UNITS] : object == WEAPON ? weapon_bytes :
		object >= VEHICLES && object < VEHICLES + CARS ? car_bytes[object - VEHICLES] : NULL;
}

/* an object's place (0x64), and the ball around it (0x30: its middle and radius) */
static void put_object(long object, real x, real y, real radius)
{
	real place[3] = {x, y, 0.0f}, ball[4] = {x, y, 0.3f, radius};
	memcpy(object_data(object) + 0x64, place, sizeof(place));
	memcpy(object_data(object) + 0x30, ball, sizeof(ball));
}

static void make_the_world(void)
{
	static const real forward[3] = {1.0f, 0.0f, 0.0f}, up[3] = {0.0f, 0.0f, 1.0f};
	for (long i = 0; i < PEOPLE; i++)
	{
		put_object(UNITS + i, 100.0f + 3.0f * (real)i, 0.0f, 0.5f);
		*(long *)(unit_bytes[i] + 0x218) = WEAPON;
		rides_in[i] = NONE;
	}
	*(short *)(weapon_bytes + 0x22c) = 30;		/* its rounds */
	for (long k = 0; k < CARS; k++)
	{
		put_object(VEHICLES + k, 20.0f * (real)k, 50.0f, 1.0f);
		memcpy(car_bytes[k] + 0x70, forward, sizeof(forward));
		memcpy(car_bytes[k] + 0x7c, up, sizeof(up));
		*(long *)(car_bytes[k] + 0xd4) = k;
	}
}

/* ---- the game's calls, as this world answers them ---- */

static s_index_table own_players;
s_index_table *g_local_player_assignments = &own_players;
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
	memcpy(place, object_data(object) + 0x64, sizeof(*place));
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
		*parent = player < PEOPLE ? rides_in[player] : NONE;
	return player < PEOPLE ? UNITS + player : NONE;
}
static bool player_unit_position(long player, real *place)
{
	if (player >= PEOPLE)
		return false;
	memcpy(place, unit_bytes[player] + 0x64, 3 * sizeof(real));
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
static const byte *seat_definition(const byte *, long seat)
{
	static byte driver[0xb0];
	*(dword *)driver = 1 << 2;
	return seat == 0 ? driver : NULL;
}
static bool vehicle_barrel_firing(long) { return false; }
static long driven_by(long player) { return rides_in[player]; }
static bool ground_at(real, real, real, real *ground) { *ground = 0.0f; return true; }
static long kill_volume_at(const real *) { return NONE; }
static void seat_marker_test(const byte *, long, const s_object_marker *, const real *, const real *, s_seat_marker_test *test) { test->failed = 1; }
static bool collision_ray(long, const point3f *, const vector3f *, long, long, real *, s_ray_hit *) { return false; }
static bool unit_vitality(long, real *shield, real *body) { *shield = *body = 1.0f; return true; }
static bool drawn_place(long player, long *unit, real *place) { *unit = player_unit(player, NULL); return player_unit_position(player, place); }
/* ignores requests to turn a player's view in the made-up world */
static void look_along(long, vector3f const *) {}
static int port_window_mouse_aims(int) { return 0; }
static bool objective_put(long player, const real *place) { put_object(UNITS + player, place[0], place[1], 0.5f); return true; }
/* always finds a place the requested distance along the x axis from the given point */
static bool objective_in_sight(const real *middle, long, real apart, real, real *place)
{
	memcpy(place, middle, 3 * sizeof(real));
	place[0] += apart;
	return true;
}
static bool objective_beside(const real *middle, long turn, real *place) { return objective_in_sight(middle, turn, 2.5f, 0.6f, place); }
static unsigned int marked(unsigned int now) { return (now - 1) | 1; }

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
/* creates or replaces a file in memory and returns -1 if there is no room for a new file */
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

#include "full_house_test_board.h"
#include "full_house_test_hits.h"
#include "full_house_test_drive.h"

/* ---- the checks ---- */

enum { FRAME = 33 };

/* --board, or --board roofs: each vehicle turns upright BOARD_ROOF plus a second after it was laid there */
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

/* the frames of a new play, for longer than from a plan to its first shot; the
   meetings this copy heard of */
static long meetings_of_a_play(void)
{
	for (unsigned int end = world_clock + 5000; world_clock < end; world_clock += FRAME)
		hits_frame();
	return hits_count;
}

/* --hits with somebody who leaves: the file holds the last plan from before */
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
}

int __cdecl main(void)
{
	session()->player_count = PEOPLE;
	for (long i = 0; i < PLAYERS; i++)
		session()->players[i].member_index = session_players[i].member_index = i;
	world_time.game_time = 1000;
	make_the_world();
	every_vehicle_is_laid_on_its_roof(true, "with nothing but vehicles on their roofs, every vehicle has its turn");
	every_vehicle_is_laid_on_its_roof(false, "and with drivers in between");
	a_driver_backs_off();
	every_copy_hears_of_a_meeting();
	printf("%d of %d checks pass\n", checks - failures, checks);
	return failures != 0;
}
