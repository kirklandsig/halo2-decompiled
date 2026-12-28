/* port: checks how the system link game test handles problems without running
   the game. A missing copy or a full disk must cause a check to fail. The
   microphone must turn off even when one frame takes seconds. When the sample
   array fills, recording must stop and the test must say so once. We also
   check that the host never counts as the last client.

   The map checks cover collision probes, seats, walks, voice and clock
   restarts after a host change. Start at parts_test_main for the list of
   checks. See frame for how the simulated clock advances. The tests use
   a simulated folder and headset too, so nothing waits.
   system_link_game_parts_test.py builds and runs this program. */
#include "base_definitions.h"
#include <xtl.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the compiler layer's copy (port/compat/msvc_runtime.c, which is not linked here) */
extern "C" void *__cdecl port_memcpy(void *to, const void *from, size_t size) { return memmove(to, from, size); }

/* the host's own, which that layer has under Microsoft's name alone */
extern "C" int __cdecl vsnprintf(char *text, size_t size, const char *format, va_list values);

/* what the parts print is kept, and searched by the checks below */
static char said[0x4000];

static int __cdecl keep_what_is_said(const char *format, ...)
{
	size_t length = strlen(said);
	va_list values;
	va_start(values, format);
	int count = vsnprintf(said + length, sizeof(said) - length, format, values);
	va_end(values);
	return count;
}

/* the parts, with this world's frame in the place of the game's */
#define printf keep_what_is_said
#define frame frame_of_the_game
#define pace pace_of_the_game
#include "system_link_game_test_run.h"
#undef frame
#undef pace
static void frame(void);
static void pace(void) {}
#include "system_link_game_test_walk.h"
#include "system_link_game_test_actions.h"
#include "system_link_game_test_places.h"
#include "system_link_game_test_seats.h"
#include "system_link_game_test_fire.h"
#include "system_link_game_test_seat_entry.h"
#include "system_link_game_test_fire_places.h"
#include "system_link_game_test_kill_volumes.h"
#include "system_link_game_test_fire_pad.h"
#include "system_link_game_test_voice.h"
#include "system_link_game_test_mute.h"
#include "system_link_game_test_voice_map.h"
#include "system_link_game_test_map.h"
/* Only the session, the countdown and the menu change in the end tests.
   Leave out the status dumps that need the network and simulation. */
static c_network_game_session party;
static struct { long state; } owner;
#define session() (&party)
#define g_session_lifecycle_state owner
#define session_status(label) ((void)0)
#define world_status(label) ((void)0)
#define status(label) ((void)0)
#include "system_link_game_test_end.h"
#undef status
#undef world_status
#undef session_status
#undef g_session_lifecycle_state
#undef session
#undef printf

/* ---- the world ---- */

enum { FRAME = 33, FILE_SLOTS = 8 };

static unsigned int world_clock = 1000000;	/* milliseconds */
static unsigned int long_frame_from;		/* the first frame from this time on takes long_frame, or 0 */
static unsigned int long_frame;
static bool microphone_on;
static unsigned int microphone_gave;
static bool disk_is_full;
static void (*on_frame)(void);
static char files_there[FILE_SLOTS][64];		/* the files in the shared folder */

static void frame(void)
{
	bool slow = long_frame_from && world_clock >= long_frame_from;
	world_clock += slow ? long_frame : FRAME;
	if (slow)
		long_frame_from = 0;
	microphone_gave += microphone_on;
	if (on_frame)
		on_frame();
}

static const char *name_in(const char *path)
{
	const char *slash = strrchr(path, '/');
	return slash ? slash + 1 : path;
}

unsigned int PORT_LINK_TEST_CALL port_link_test_milliseconds(void) { return world_clock; }
unsigned int PORT_LINK_TEST_CALL port_link_test_shared_milliseconds(void) { return world_clock; }
int PORT_LINK_TEST_CALL port_link_test_setting_number(const char *, int fallback) { return fallback; }
void PORT_LINK_TEST_CALL port_link_test_sleep(int) {}

/* Simulates a write to the shared folder by recording only the file's name. */
int PORT_LINK_TEST_CALL port_link_test_write(const char *path, const void *, int)
{
	for (long i = 0; i < FILE_SLOTS && !disk_is_full; i++)
		if (!files_there[i][0])
		{
			strcpy(files_there[i], name_in(path));
			return 0;
		}
	return -1;
}

/* Simulates a read by checking whether the shared folder has a file of that name. */
int PORT_LINK_TEST_CALL port_link_test_read(const char *path, void *, int)
{
	for (long i = 0; i < FILE_SLOTS; i++)
		if (strcmp(files_there[i], name_in(path)) == 0)
			return 1;
	return -1;
}

/* ---- the game and the headset, as this world answers for them: two members, the
   host's player 0 and the client's player 1, with no units unless a check supplies them ---- */

s_game_time_globals *g_game_time_globals;
s_record_pool *g_object_headers;
s_record_pool *g_player_records;

enum { HOST_BIT = 1 << 0, CLIENT_BIT = 1 << 1, BOTH_PLAYERS = HOST_BIT | CLIENT_BIT };

/* Recognizes the host by the initial in the output prefix "(host) ". */
static bool playing_as_host(void)
{
	return who[1] == 'h';
}

dword voice_get_player_mask(void) { return BOTH_PLAYERS; }
dword voice_get_local_player_mask(void) { return playing_as_host() ? HOST_BIT : CLIENT_BIT; }
long voice_get_connected_members(void) { return BOTH_PLAYERS; }
bool voice_player_is_speaking(long) { return false; }

/* A level floor with a configurable number of misses before the first hit. */
static int probes, misses;
static long last_ignored, other_ignored;
static short initial_material;
static real ray_height, ray_drop;
static point3f vehicle_positions[4];

bool __stdcall collision_trace_line(long flags, const point3f *from, const vector3f *along,
	long ignored, long other, s_collision_test_result *result)
{
	last_ignored = ignored;
	other_ignored = other;
	initial_material = result->material_type;
	ray_height = from->z;
	ray_drop = along->k;
	if (++probes <= misses)
		return false;
	result->type = flags == SHOT_RAY ? _collision_hit_object : _collision_hit_level;
	result->struck_object_index = 17;
	result->t = 0.25f;
	result->point = *from;
	result->point.z = 2.0f;
	return true;
}

point3f *object_get_world_position(long index, point3f *place)
{
	*place = vehicle_positions[index & 0xffff];
	return place;
}

s_tag_instance *g_tag_instances;
s_loaded_scenario *g_scenario;
s_kill_volume_globals *g_kill_volume_globals;
bool __fastcall trigger_volume_contains_point(long, const point3f *) { return false; }

s_voice_globals g_voice_globals;
s_hud_globals_definition *g_hud_tag_settings;
s_online_mutelist_globals g_online_mutelist_globals;
#undef g_player_slots
s_player_slots_storage g_player_slots;
vector3f *g_real_math_up3d;
bool voice_player_is_muted(long, long) { return false; }
bool voice_players_on_same_side(long, long) { return true; }
void *voice_get_players(void) { return NULL; }
void __stdcall object_detach_by_type(long) {}
void object_set_position_and_axes(long, const point3f *, const vector3f *, const vector3f *, const s_location *, bool) {}
unsigned int PORT_NET_CALL port_voice_speakers_bins(unsigned int, unsigned int *, int *) { return 0; }

/* One entry marker faces the player at eye level. */
short object_find_markers(long, long, s_object_marker *markers, short, bool)
{
	memset(markers, 0, sizeof(*markers));
	markers->matrix.position.x = markers->matrix.position.z = 1;
	markers->matrix.forward.i = -1;
	return 1;
}

bool weapon_prevents_driver_seat(long) { return false; }
bool weapon_prevents_gunner_seat(long) { return false; }
point3f *object_get_center_of_mass(long index, point3f *place) { return object_get_world_position(index, place); }
static vector3f player_direction;
void player_control_point_view(long, const vector3f *forward) { player_direction = *forward; }

HRESULT __stdcall c_voice_xhv::LocalChatDataReady(DWORD, DWORD, VOID *) { return 0; }
HRESULT __stdcall c_voice_xhv::CommunicatorStatusUpdate(DWORD, XHV_VOICE_COMMUNICATOR_STATUS) { return 0; }
HRESULT __stdcall c_voice_xhv::SpeechRecognized(DWORD, XHV_SR_ITEM *, DWORD) { return 0; }
HRESULT __stdcall c_voice_xhv::VoiceMailDataReady(DWORD, DWORD, DWORD) { return 0; }
HRESULT __stdcall c_voice_xhv::VoiceMailStopped(DWORD) { return 0; }
HRESULT __stdcall c_voice_xhv::MicrophoneRawDataReady(DWORD, DWORD, VOID *, BOOL *) { return 0; }
c_voice_xhv g_voice_xhv;

void PORT_NET_CALL port_voice_talk(int, int on) { microphone_on = on != 0; }
unsigned int PORT_NET_CALL port_voice_captured(int) { return microphone_gave; }
void PORT_NET_CALL port_voice_heard_anew(unsigned int) {}
int PORT_NET_CALL port_voice_heard_from(unsigned int, port_voice_heard *heard) { memset(heard, 0, sizeof(*heard)); return 0; }
unsigned int PORT_NET_CALL port_voice_speakers_fed(unsigned int) { return 0; }
static bool speakers_on;
static unsigned int speakers_held;
int PORT_NET_CALL port_voice_speakers_on(unsigned int) { return speakers_on; }
unsigned int PORT_NET_CALL port_voice_speakers_held(unsigned int) { return speakers_held; }

/* ---- the checks ---- */

static int parts_checked, parts_wrong;

static void expect(bool right, const char *what)
{
	parts_checked++;
	parts_wrong += !right;
	if (!right)
		printf("FAIL: %s\n", what);
}

/* a new folder and nothing said, for this copy ("(host) " or "(client) ") */
static void begin_as(const char *copy)
{
	who = copy;
	failures = checks = 0;
	said[0] = 0;
	memset(files_there, 0, sizeof(files_there));
	disk_is_full = false;
	long_frame_from = 0;
	g_voice_xhv.initialized = g_voice_xhv.communicator_present[0] = true;
}

/* Start as the host with the client's voice-ready file already in the shared folder. */
static void begin_with_client_ready(void)
{
	begin_as("(host) ");
	port_link_test_write("DIR/client-voice-ready", "", 0);
}

/* the host speaks its file in the lobby, and one frame takes longer than the listen */
static void the_microphone_goes_off(void)
{
	speak_milliseconds = 2000;
	begin_with_client_ready();
	speak_in_the_lobby("DIR");
	expect(failures == 0 && !microphone_on, "the host speaks its file in the lobby, and is silent after it");

	begin_with_client_ready();
	long_frame_from = world_clock + 1500;
	long_frame = 4000;
	speak_in_the_lobby("DIR");
	expect(!microphone_on, "so it is when one frame takes the rest of the talk and the whole listen");
	microphone_on = false;
}

/* with two copies the client is the last one, though the host goes by the same number where none is set */
static void the_last_client_is_no_host(void)
{
	begin_as("(host) ");
	expect(!this_is_the_last_client(), "the host is not the last client, so it does not vanish in its place");
	begin_as("(client) ");
	expect(this_is_the_last_client(), "the one client is");
}

/* Only the final client waits, even when the earlier clients now expect one fewer member. */
static void late_join_roles(void)
{
	late_asked = true;
	for (long size = 3; size <= 4; size++)
	{
		set_initial_members(size, false, size - 1);
		expect(!joins_late && members_expected == size - 1, "the host waits for the initial clients");
		set_initial_members(size, true, size - 2);
		expect(!joins_late && members_expected == size - 1, "the previous client joins before the invitation");
		set_initial_members(size, true, size - 1);
		expect(joins_late && members_expected == size, "only the final client waits for the invitation");
	}
	set_initial_members(5, true, 1);
	expect(joins_late && members_expected == 2, "an invalid size defaults to the host and one client");
	late_asked = false;
	set_initial_members(2, true, 1);
	expect(!joins_late && members_expected == 2, "without a late join both members start together");
}

/* one of the two is not there when they are to talk */
static void who_is_missing_is_told(void)
{
	char name[48];
	client_event_file(name, 1, "done");
	expect(!strcmp(name, "client-done"), "client one has no suffix");
	client_event_file(name, 2, "voice-ready");
	expect(!strcmp(name, "client2-voice-ready"), "later clients have a suffix");
	begin_as("(host) ");
	voice_wait_in_the_lobby("DIR");
	expect(failures == 1 && strstr(said, "not every copy is ready"), "the host says when a client never came to talk");
	begin_as("(client) ");
	voice_wait_in_the_lobby("DIR");
	expect(failures == 1, "and a client when the host never said when");

	begin_with_client_ready();
	voice_wait_in_the_lobby("DIR");
	expect(failures == 0 && strstr(said, "every copy is ready") && !strstr(said, "not every"), "with everybody there nothing is wrong");
}

static void a_full_disk_is_told(void)
{
	begin_as("(host) ");
	tell("DIR", "hosting");
	expect(failures == 0 && file_there("DIR", "hosting"), "a copy leaves its word for the others");
	begin_as("(host) ");
	expect(write_samples("DIR", "late-samples") && file_there("DIR", "late-samples"), "the first game leaves late samples unnumbered");
	disk_is_full = true;
	expect(!write_samples("DIR", "late-samples"), "a full disk refuses the late samples");
	tell("DIR", "hosting");
	expect(failures == 1 && strstr(said, "hosting"), "and says so when it cannot");
}

static void the_end_of_the_samples_is_told(void)
{
	begin_as("(host) ");
	own_samples.count = 0;
	for (long i = 0; i < MAXIMUM_SAMPLES - 1; i++)
		sample_players();
	expect(!strstr(said, "samples are full"), "a game has room for its samples");
	for (long i = 0; i < 100; i++)
		sample_players();
	const char *first = strstr(said, "samples are full");
	expect(own_samples.count == MAXIMUM_SAMPLES && first && !strstr(first + 1, "samples are full"),
		"when they are full, no more are taken, and it is said once");
}

/* Sample time covers the entire unsigned millisecond clock. */
static void walk_samples(void)
{
	begin_as("(client) ");
	own_samples.count = 0;
	samples_by_clock = true;
	const unsigned int times[] = {0, 33, 34, 100, ~0u};
	const long ticks[] = {0, 0, 1, 3, 128849018};
	for (int i = 0; i < 5; i++)
	{
		world_clock = times[i];
		sample_players();
		expect(own_samples.samples[i].game_time == ticks[i], "shared clock rounds down to whole ticks");
	}
	samples_by_clock = false;
	for (int i = 0; i < 5; i++)
	{
		s_player_sample &sample = own_samples.samples[i];
		sample.unit_mask = sample.seat_mask = i == 3 ? 0 : 1;
		sample.position[0][0] = i == 0 ? 0.0f : i == 1 ? 0.5f : i == 2 ? 1.1f : 1.2f;
		sample.position[0][2] = (real)i;
	}
	real rode = 0.0f;
	expect(walked(&own_samples, 0, false) == 0.5f && walked(&own_samples, 0, true) == 0.0f,
		"a half-unit step counts, a longer step or a gap does not, and a steep rise is off the ground");
	expect(seated_samples(&own_samples, 0, &rode) == 4 && rode == 0.5f, "the same horizontal limit applies in a seat");
	host_samples = own_samples;
	check_places();
	expect(!failures && strstr(said, "4 samples with a unit on both, 4 within"), "matching paths on both copies");
}

/* The survey counts every row with ground. Placement stops at the first. */
static void ground_and_shots(void)
{
	real position[3] = {1.0f, 2.0f, 5.0f}, height;
	probes = misses = 0;
	expect(height_above_ground(9, position, &height) && height == 3.0f && last_ignored == 9 &&
		ray_height == 5.5f && ray_drop == -20.5f, "the deep walk probe ignores the unit");
	expect(ground_at(1, 2, 5, &height, 9) && height == 2.0f && last_ignored == 9 &&
		ray_height == 6.0f && ray_drop == -5.0f, "the placement probe ignores the measured unit");
	point3f from = {};
	vector3f along = {1, 0, 0};
	s_ray_hit hit;
	expect(collision_ray(SHOT_RAY, &from, &along, NONE, NONE, NULL, &hit) && hit.object_index == 17 &&
		hit.t == 0.25f && hit.point[2] == 2.0f, "a shot identifies its object");
	expect(collision_ray(FOOTSTEP_RAY, &from, &along, NONE, NONE, NULL, &hit) && hit.object_index == NONE,
		"a level hit has no object");

	s_fire_party party = {};
	s_way_out way = {};
	probes = 0;
	misses = 1;
	expect(find_way_out(&party, false, NULL, &way) && probes == 2 && way.turn == 0 && way.distance == 8.0f &&
		way.shift == 2.0f && way.ground_z == 2.0f && last_ignored == NONE, "first row missed, second has ground");
	real point[3];
	misses = probes + 1;
	expect(!ground_on_way(&from, &way, -1.0f, point) && point[0] == 8.0f && point[1] == -1.0f && point[2] == 2.0f,
		"a missing individual place uses the row height");
	const int expected_rows = FIRE_DISTANCES * WAY_TURNS * WAY_SHIFTS;
	expect(FIRE_DISTANCES == 3 && WAY_TURNS == 8 && WAY_SHIFTS == 3,
		"the survey covers three distances, eight directions and three shifts");
	s_survey survey;
	probes = 0;
	misses = 1;
	survey_front_of_vehicle(&from, along.n, 0, &survey);
	expect(probes == expected_rows && survey.tried == expected_rows - 1,
		"survey passes over missing ground and visits the last row");
	probes = 0;
	misses = expected_rows;
	expect(!find_way_out(&party, false, NULL, &way) && probes == expected_rows && way.shift == 2.0f,
		"when no row has ground the caller keeps its fallback");
	misses = 0;
	static s_loaded_scenario scenario;
	s_scenario_trigger_volume boxes[2] = {};
	boxes[1].extents.k = 4.0f;
	scenario.trigger_volume_entries = boxes;
	g_scenario = &scenario;
	expect(trigger_volume_extents(1)[2] == 4.0f, "the second box has its own height");
	g_scenario = NULL;

	s_kill_volume_globals switches = {};
	g_kill_volume_globals = &switches;
	switches.disabled_bits[0] = 1;
	short volumes[] = {0, -1, 2, 1, 0};
	s_kill_volume_list list = {5, volumes, 2};
	long index = NONE;
	short volume;
	expect(next_active_kill_volume(list, index, volume) && index == 3 && volume == 1,
		"disabled and invalid kill volumes are skipped");
	expect(next_active_kill_volume(list, index, volume) && index == 4 && volume == 0 &&
		!next_active_kill_volume(list, index, volume), "the last trigger is visited once");
	g_kill_volume_globals = NULL;
}

/* The vehicle nearest on the ground wins, in list order on a tie. */
static void seat_choices(void)
{
	const long vehicles[] = {0, 1, 2, 3};
	vehicle_positions[0].x = 0.01f;
	vehicle_positions[1].x = SEAT_NEAR;
	vehicle_positions[2].y = 1.0f;
	vehicle_positions[2].z = 10.0f;
	vehicle_positions[3].x = 1.0f;
	real origin[3] = {};
	expect(nearest_vehicle_from(origin, vehicles, 2).vehicle == NONE, "both distance limits are strict");
	s_vehicle_facing best = nearest_vehicle_from(origin, vehicles, 4);
	expect(best.vehicle == 2 && best.distance == 1 && best.forward.j == 1 && best.forward.k == 0, "first tied vehicle wins");
	bool agrees = true;
	for (unsigned int t = 0; t < VARIED_TRY; t++)
	{
		s_pad_state pad = {};
		pad_varied(VARIED_SEAT_FROM + t, false, true, &pad);
		bool pressed = t >= VARIED_TRY_PRESS && t < VARIED_TRY_LET_GO;
		agrees = agrees && seat_try_presses_x(t) == pressed && (pad.analog[_gamepad_button_x] != 0) == pressed;
	}
	expect(agrees, "the seat counter and the shooter follow the varied gamepad's X press");
}

struct s_test_units
{
	s_unit_record objects[3];
	s_player_datum players[3];
	s_object_header_datum headers[3];
	s_record_pool units, slots;
};

/* Give each player the unit at the same index. Extra objects can serve as vehicles. */
static void set_up_players(s_test_units &world, int player_count, int object_count)
{
	for (int i = 0; i < object_count; i++)
	{
		world.headers[i].identifier = 1;
		world.headers[i].object = &world.objects[i];
		world.objects[i].parent_index = NONE;
	}
	for (int i = 0; i < player_count; i++)
	{
		world.players[i].identifier = 1;
		world.players[i].unit_index = (1 << 16) + i;
	}
	world.units.data = (byte *)world.headers;
	world.units.size = sizeof(world.headers[0]);
	world.units.high_water_index = world.units.maximum_count = object_count;
	world.slots.data = (byte *)world.players;
	world.slots.size = sizeof(world.players[0]);
	world.slots.high_water_index = world.slots.maximum_count = player_count;
	g_object_headers = &world.units;
	g_player_records = &world.slots;
}

/* Give one player a vehicle, first empty and then occupied by that player. */
static void seat_entry(void)
{
	const long unit = 1 << 16, vehicle = unit + 1;
	static s_test_units world;
	set_up_players(world, 1, 2);
	s_unit_record *objects = world.objects;
	objects[1].object_type = _object_kind_vehicle;
	objects[1].up.k = 1;
	vehicle_positions[1].x = 1;

	s_tag_instance tag = {};
	static s_unit_definition definition;
	s_unit_seat_definition seats[2] = {};
	s_unit_seat_definition &seat = seats[0];
	g_tag_instances = &tag;
	tag.bytes = (byte *)&definition;
	definition.unit.seats.address = seats;
	definition.unit.seats.count = 2;
	const byte *object = (const byte *)&objects[1];
	expect(!seat_definition(object, -1) && seat_definition(object, 1) == &seats[1] &&
		!seat_definition(object, 2), "the seat lookup checks both bounds");
	definition.unit.seats.count = 1;
	seat.entry_distance = 2;
	seat.maximum_aim_angle = seat.maximum_approach_angle = 1;
	seat_eye_height = 1;
	seat_line_height = 0.5f;
	note_vehicle_places();
	note_vehicle_places();
	expect(first_count == 1 && first_place_of(vehicle) == 0 && first_place_of(unit) == NONE,
		"each vehicle keeps its first place");
	expect(face_seat_vehicle(0, 0) == vehicle && player_direction.i == 1, "the player faces the free vehicle");
	char why[512];
	real ground[3] = {};
	expect(!seat_test_at_place(vehicle, unit, ground, why, sizeof(why)) && strstr(why, "0.25 of the way") &&
		initial_material == NONE && last_ignored == unit && other_ignored == vehicle,
		"a blocked entry line starts without a material and ignores both objects");
	misses = probes + 1;
	expect(seat_test_at_place(vehicle, unit, ground, why, sizeof(why)), "the same seat with a clear line is accepted");
	objects[1].weapon_object_indices[0] = NONE;
	place_by_vehicles(FIRST_FIRE_TRY, 0);
	expect(!placed_count[0], "the shooter skips an unarmed vehicle");
	objects[1].weapon_object_indices[0] = 3;
	place_by_vehicles(FIRST_FIRE_TRY, 0);
	place_by_vehicles(FIRST_FIRE_TRY, 0);
	expect(placed_count[0] == 1 && placed_try[0] == FIRST_FIRE_TRY, "the host places the shooter once per try");
	objects[0].parent_index = vehicle;
	objects[0].parent_seat_index = 0;
	seat.flags.controls_weapon = true;
	expect(in_gunner_seat(unit), "the occupied seat controls the weapon");
	objects[0].parent_seat_index = 1;
	expect(!in_gunner_seat(unit), "a missing seat cannot control a weapon");
	long rider, parent;
	real position[3];
	expect(player_unit_position(0, position, &rider, &parent) && rider == unit && parent == vehicle,
		"the position and the seat belong to the same unit");
	expect(!player_unit_position(1, position, &rider, &parent) && rider == NONE && parent == NONE,
		"an empty player slot returns neither a unit nor a vehicle");
	place_by_vehicles(FIRST_FIRE_TRY + 1, 0);
	expect(placed_count[0] == 1, "the seated shooter stays put");
	expect(vehicle_rider(vehicle) == 0 && !seat_vehicle_free(vehicle), "a rider in slot zero rules out a seat try");
	g_tag_instances = NULL;
	g_object_headers = g_player_records = NULL;
}

/* Check which seat tries carry over from a window with a rider and one without. */
static void check_seat_windows(void)
{
	first_count = 3;
	window_tries_at[1] = 2;
	window_tries_at[2] = 1;
	window_ridden[2] = 1;
	close_seat_window();
	expect(counted_at[1] == 0 && counted_at[2] == 1 && unentered_tries == 2 &&
		unentered_windows == 1 && unentered_vehicle == 1 && !unentered_counted,
		"only tries at the ridden vehicle count, and an untried vehicle is skipped");

	window_tries_at[1] = 3;
	close_seat_window();
	expect(counted_at[1] == 3 && counted_at[2] == 1 && unentered_counted == 3 &&
		unentered_windows == 1 && unentered_tries == 2,
		"the next window starts empty and counts all tries when nobody rides");
}

/* Keep a live target, then choose the nearest remaining unit, in slot order on a tie. */
static void aim_choices(void)
{
	static s_test_units world;
	set_up_players(world, 3, 3);
	s_unit_record *objects = world.objects;
	objects[1].position.z = objects[2].position.z = -FIRE_AIM;
	objects[1].position.x = objects[2].position.y = 4;
	long target = NONE;
	aim_at_target(0, 0, &target);
	expect(target == 1 && player_direction.i == 1, "the earlier slot wins a tie");
	objects[2].position.y = 2;
	aim_at_target(0, 0, &target);
	expect(target == 1 && player_direction.i == 1, "a nearer player cannot displace a live target");
	world.players[1].unit_index = NONE;
	aim_at_target(0, 0, &target);
	expect(target == 2 && player_direction.j == 1, "the shooter finds another target after losing one");
	world.players[2].unit_index = NONE;
	aim_at_target(0, 0, &target);
	expect(target == 2 && player_direction.j == 1, "without another unit the shooter keeps the last direction");
	g_object_headers = g_player_records = NULL;
}

/* Check that the lobby's look at the voice passes with a headset and with speakers alone, and that it fails with speakers
   alone if the voice engine does not run. */
static void check_lobby_headsets(void)
{
	begin_as("(host) ");
	check_lobby_headset(true);
	g_voice_xhv.communicator_present[0] = false;
	check_lobby_headset(false);
	expect(!failures && checks == 2, "the lobby checks both headset configurations");
	g_voice_xhv.initialized = false;
	check_lobby_headset(false);
	expect(failures == 1, "even speakers need a running voice engine");
}

/* Check that a silent frame preserves the peak queue and the count of frames with speakers on. */
static void check_speaker_queue(void)
{
	begin_as("(host) ");
	long on_frames = 0;
	unsigned int most = 0;
	speakers_on = true;
	speakers_held = 320;
	observe_speakers(1, on_frames, most);
	speakers_on = false;
	speakers_held = 0;
	observe_speakers(1, on_frames, most);
	expect(on_frames == 1 && most == 320, "the speaker count and peak queue survive a silent frame");
}

/* Check when the radio opens, speech starts and the quiet tail counts. */
static void check_voice_turn_timing(void)
{
	s_game_time_globals clock = {};
	g_game_time_globals = &clock;
	const long turn_ticks = VOICE_TURN * TICKS_A_SECOND / 1000;
	const long fifth_turn = VOICE_TURNS_FROM + 4 * turn_ticks;
	const long radio_tick = (VOICE_TALK_FROM - VOICE_RADIO_AROUND) * TICKS_A_SECOND / 1000;
	const long speech_tick = VOICE_TALK_FROM * TICKS_A_SECOND / 1000;
	const long quiet_tick = (VOICE_TALK_TO + 1000) * TICKS_A_SECOND / 1000;
	clock.game_time = fifth_turn + radio_tick;
	voice_radio = true;
	voice_frame(0, false);
	expect(voice_radio_down && !microphone_on && voice_turn_count == 5, "the radio opens before the fifth turn's speech");
	clock.game_time = fifth_turn + speech_tick;
	voice_frame(0, false);
	expect(microphone_on && voice_turns[4].frames == 1, "the talk starts one second into the turn");
	clock.game_time = fifth_turn + quiet_tick;
	voice_frame(0, false);
	expect(!voice_radio_down && !microphone_on && voice_turns[4].quiet == 1, "the quiet tail is counted separately");
	g_game_time_globals = NULL;
	voice_radio = false;
}

/* Check the strict frame threshold for both whole and fractional cutoffs. */
static void check_voice_coverage(void)
{
	expect(!more_than_nine_tenths(180, VOICE_LOBBY_TALK) && more_than_nine_tenths(181, VOICE_LOBBY_TALK),
		"exactly nine in ten frames is too few in the lobby");
	expect(!more_than_nine_tenths(112, MUTE_TALK) && more_than_nine_tenths(113, MUTE_TALK),
		"the shorter mute test requires the first whole frame above nine in ten");
}

/* Check which listeners should hear a talker given distance, team and mute settings. */
static void check_voice_distances(void)
{
	s_voice_sum sum = {};
	s_voice_turn turn = {};
	turn.farthest = -1.0f;
	voice_others_turn(0, &turn, 10, true, &sum);
	turn.nearest = turn.farthest = 9.75f;
	voice_others_turn(1, &turn, 10, true, &sum);
	turn.farthest = 10.25f;
	voice_others_turn(2, &turn, 10, true, &sum);
	turn.nearest = 10.25f;
	voice_others_turn(3, &turn, 10, true, &sum);
	expect(sum.other_turns == 4 && sum.missing == 1 && sum.inside == 1 && sum.outside_silent == 1,
		"distance margins count, a crossing and a missing unit do not");
	turn.radio = true;
	voice_others_turn(4, &turn, 10, true, &sum);
	turn.one_team = true;
	voice_others_turn(5, &turn, 10, true, &sum);
	turn.muted = true;
	turn.nearest = turn.farthest = 5;
	voice_others_turn(6, &turn, 10, true, &sum);
	expect(sum.others_silent == 1 && sum.mates == 1 && sum.muted_near == 1 && sum.muted_silent == 1,
		"radio separates teams and a mute takes precedence inside reach");
}

/* Check which talker the map test judges and when silence is a failure. */
static void check_map_speakers(void)
{
	speak_map.wanted = speak_map.ended = true;
	speak_map.marked[1] = 1;
	speak_map.marked[2] = 10;
	speak_map.farthest = -1.0f;
	speakers_asked = true;
	speak_map_report(0, false);
	expect(!checks && strstr(said, "from player 1 (no distance known)"), "the first marked slot wins without a lobby talker");
	speak_lobby_talker = 1;
	speak_map.nearest = speak_map.farthest = voice_reach();
	speak_map_report(0, false);
	expect(!checks, "a listener at the edge has no speaker verdict");
	speak_map.nearest = speak_map.farthest = voice_reach() + VOICE_MARGIN;
	speak_map_report(0, false);
	expect(checks == 1 && !failures, "outside reach, a silent speaker passes");
	speak_map.nearest = speak_map.farthest = voice_reach() - VOICE_MARGIN;
	speak_map_report(0, false);
	expect(checks == 5 && failures == 4, "inside reach, a silent speaker fails all four checks");
}

/* Checks that the game counts the ticks before and after a clock restart.
   A restart must not subtract the ticks that already ran. */
static void clock_after_loss(void)
{
	s_machine_loss loss = {};
	loss.time_last = -1;
	count_ticks_after_loss(loss, 300);
	count_ticks_after_loss(loss, 330);
	count_ticks_after_loss(loss, 0);
	count_ticks_after_loss(loss, 60);
	expect(loss.ran_on == 90 && loss.restarts == 1, "ticks on both sides of the restart count");
}

s_current_game *g_current_game;
bool session_party_request_game_end(void) { return true; }
void session_party_return_to_lobby(void) { owner.state = _session_manager_state_pre_game; }

static int frame_number;

/* The session loses a member, then the new host's world resets the clock. */
static void lose_host(void)
{
	if (++frame_number == 8)
		party.member_count--;
	if (frame_number == 10)
		g_game_time_globals->game_time = 0;
	else
		g_game_time_globals->game_time++;
}

/* Change the session mode, count down, leave the game and load the menu. */
static void finish_game(void)
{
	switch (++frame_number)
	{
	case 2: party.session_mode++; break;
	case 3:
		g_current_game->finish_countdown_started = true;
		g_current_game->finish_ticks_left = 2;
		break;
	case 4: g_current_game->finish_ticks_left = 0; break;
	case 6: owner.state = _session_manager_state_post_game; break;
	case 8:
		g_current_game->is_running = true;
		strcpy(g_current_game->map_path, "mainmenu");
		break;
	}
}

/* A client plays on after losing its host, then returns to the menu. */
static void session_changes(void)
{
	begin_as("(client) ");
	static s_current_game game;
	s_game_time_globals clock = {};
	g_current_game = &game;
	g_game_time_globals = &clock;
	clock.game_time = 440;
	party.member_count = members_expected = 3;
	party.state = _network_session_state_established;
	owner.state = _session_manager_state_in_game;
	vanish_asked = VANISH_HOST;
	tell("DIR", "vanished");
	frame_number = 0;
	on_frame = lose_host;
	expect(after_a_vanish("DIR") && !failures && members_expected == 2 && strstr(said, "clock started over 1 times"),
		"the client joins the new host and keeps playing");

	frame_number = 0;
	on_frame = finish_game;
	end_of_game("DIR");
	const char *change = "the session's state changes";
	int changes = 0;
	for (const char *at = said; (at = strstr(at, change)) != NULL; at += strlen(change))
		changes++;
	expect(!failures && back_in_the_menu && changes == 3 && strstr(said, "finish countdown 2 ticks left"),
		"initial state, mode and owner changes are reported separately from countdown changes");
	on_frame = NULL;
	expect(!start_second_game_if_ready() && game_number == 1, "a lobby timeout keeps the first game number");
	owner.state = _session_manager_state_pre_game;
	expect(start_second_game_if_ready() && game_number == 2, "a return to the lobby starts the second game");
	game_number = 1;

	begin_as("(client) ");
	members_expected = 3;
	owner.state = _session_manager_state_in_game;
	expect(after_a_vanish("DIR") && failures == 2 && strstr(said, "does not leave out the machine"),
		"a timeout in game reports both missing notice and lack of progress");
	g_current_game = NULL;
	g_game_time_globals = NULL;
}

extern "C" int __cdecl parts_test_main(void) __asm__("main");

extern "C" int __cdecl parts_test_main(void)
{
	the_microphone_goes_off();
	the_last_client_is_no_host();
	late_join_roles();
	who_is_missing_is_told();
	a_full_disk_is_told();
	the_end_of_the_samples_is_told();
	walk_samples();
	ground_and_shots();
	seat_choices();
	seat_entry();
	check_seat_windows();
	aim_choices();
	check_lobby_headsets();
	check_speaker_queue();
	check_voice_turn_timing();
	check_voice_coverage();
	check_voice_distances();
	check_map_speakers();
	clock_after_loss();
	session_changes();
	printf("%d of %d checks pass\n", parts_checked - parts_wrong, parts_checked);
	return parts_wrong != 0;
}
