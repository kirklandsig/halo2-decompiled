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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the compiler layer's copy (port/compat/msvc_runtime.c, which is not linked here) */
extern "C" void *__cdecl port_memcpy(void *to, const void *from, size_t size) { return memmove(to, from, size); }

#include "test_output.h"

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
/* The session, game clock, countdown and menu change in the end tests.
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
static int test_exit_status;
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
static int client_number = 1;
int PORT_LINK_TEST_CALL port_link_test_setting_number(const char *name, int fallback)
{
	return !strcmp(name, "PORT_TEST_CLIENT") ? client_number : fallback;
}
void PORT_LINK_TEST_CALL port_link_test_sleep(int) {}
void PORT_LINK_TEST_CALL port_link_test_exit(int status) { test_exit_status = status; }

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
s_local_player_assignments *g_local_player_assignments;
s_record_pool *g_object_headers;
s_record_pool *g_player_records;

enum { HOST_BIT = 1 << 0, CLIENT_BIT = 1 << 1, BOTH_PLAYERS = HOST_BIT | CLIENT_BIT };

dword voice_get_player_mask(void) { return BOTH_PLAYERS; }
dword voice_get_local_player_mask(void) { return this_is_the_host() ? HOST_BIT : CLIENT_BIT; }
long voice_get_connected_members(void) { return BOTH_PLAYERS; }
bool voice_player_is_speaking(long) { return false; }
bool __stdcall voice_mail_is_active(long port) { return g_voice_xhv.voice_mail_active[port]; }

/* The game's collision ray in this world. It hits a level floor, or an object if
   it is a shot, after as many misses as misses says. probes counts the rays since
   a check set it to 0, so misses = probes + 1 makes only the next ray miss.
   last_ignored to ray_drop keep what the last ray was given. */
enum { STRUCK_OBJECT = 17 };
static int probes, misses;
static long last_ignored, other_ignored;
static short initial_material;
static real ray_height, ray_drop;
static point3f vehicle_positions[4];
static point3f probe_starts[40];

bool __stdcall collision_trace_line(long flags, const point3f *from, const vector3f *along,
	long ignored, long other, s_collision_test_result *result)
{
	last_ignored = ignored;
	other_ignored = other;
	initial_material = result->material_type;
	ray_height = from->z;
	ray_drop = along->k;
	if (probes < (int)NUMBEROF(probe_starts))
		probe_starts[probes] = *from;
	if (++probes <= misses)
		return false;
	result->type = flags == SHOT_RAY ? _collision_hit_object : _collision_hit_level;
	result->struck_object_index = STRUCK_OBJECT;
	result->t = 0.25f;
	result->point = *from;
	result->point.z = 2.0f;
	return true;
}

point3f *object_get_world_position(long index, point3f *place)
{
	*place = vehicle_positions[index & k_record_pool_index_mask];
	return place;
}

s_tag_instance *g_tag_instances;
s_loaded_scenario *g_scenario;
s_kill_volume_globals *g_kill_volume_globals;
static transform4x3f box_matrix;
static bool inside_box;
bool __fastcall trigger_volume_contains_point(long, const point3f *) { return inside_box; }
bool __fastcall trigger_volume_get_matrix(long, transform4x3f *matrix)
{
	*matrix = box_matrix;
	return true;
}

s_voice_globals g_voice_globals;
s_hud_globals_definition *g_hud_tag_settings;
s_online_mutelist_globals g_online_mutelist_globals;
#undef g_player_slots
s_player_slots_storage g_player_slots;
vector3f *g_real_math_up3d;
bool voice_player_is_muted(long, long) { return false; }
bool voice_players_on_same_side(long, long) { return true; }
void *voice_get_players(void) { return NULL; }
static point3f placed;
static vector3f placed_forward;
static long detached = NONE;
void __stdcall object_detach_by_type(long index) { detached = index; }
void object_set_position_and_axes(long index, const point3f *point, const vector3f *forward, const vector3f *, const s_location *, bool)
{
	if (index == detached)
	{
		placed = *point;
		placed_forward = *forward;
		detached = NONE;
	}
}
unsigned int PORT_NET_CALL port_voice_speakers_bins(unsigned int, unsigned int *, int *) { return 0; }

/* The player has a seat in reach. The game may still refuse entry. */
static bool entry_allowed;
void __stdcall player_find_interaction_target(long, void *output)
{
	s_player_action_target *offer = (s_player_action_target *)output;
	offer->reference.kind = entry_allowed ? _interaction_available_seat : _interaction_weapon;
	offer->reference.index = 3;
	offer->reference.vehicle_seat_index = 1;
}
bool __stdcall vehicle_seat_is_in_reach(long, long, short) { return true; }
bool __stdcall vehicle_seat_can_take_unit(long, long, short, long *, bool *) { return entry_allowed; }
void object_root_read_velocities(long index, vector3f *linear, vector3f *)
{
	const vector3f player = {{3, 1, 4}}, vehicle = {{2, -1, 2}};
	*linear = (index & k_record_pool_index_mask) == 0 ? player : vehicle;
}
void unit_get_eye_position(long, point3f *eye) { eye->x = eye->y = 0; eye->z = 1; }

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
static port_voice_heard headset_counts[PORT_VOICE_MAIL_EAR + PORT_VOICE_PORTS];
int PORT_NET_CALL port_voice_heard_from(unsigned int talker, port_voice_heard *heard)
{
	if (talker >= NUMBEROF(headset_counts))
		return -1;
	*heard = headset_counts[talker];
	return 0;
}
unsigned int PORT_NET_CALL port_voice_speakers_fed(unsigned int) { return 0; }
static bool speakers_on;
static unsigned int speakers_held;
int PORT_NET_CALL port_voice_speakers_on(unsigned int) { return speakers_on; }
unsigned int PORT_NET_CALL port_voice_speakers_held(unsigned int) { return speakers_held; }

/* ---- the checks ----
   expect counts the checks of this program. check, checks and failures belong to
   the tested headers (test_checks.h). A failure counted there can be just what
   expect asks for. */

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
	expect(voice_get_local_player_mask() == HOST_BIT, "the host's headset belongs to player zero");
	expect(!this_is_the_last_client(), "the host is not the last client, so it does not vanish in its place");
	begin_as("(client) ");
	expect(voice_get_local_player_mask() == CLIENT_BIT, "the client's headset belongs to player one");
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

/* Checks that the host and a client each report a failure when the other does not
   come to talk in the lobby, and that nothing fails when everybody is there.
   The names of the clients' files are checked first. */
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

/* Check the last line and exit status both at a normal end and when a client vanishes. */
static void check_copy_exit(void)
{
	begin_as("(host) ");
	test_exit_status = -1;
	check(true, "a passing check");
	report_checks_and_exit();
	expect(test_exit_status == 0 && !strcmp(said, "(host) 1 of 1 checks pass\n"), "a successful copy reports its total");

	begin_as("(client) ");
	disk_is_full = true;
	vanish("DIR");
	expect(test_exit_status == 1 && strstr(said, "(client) 0 of 2 checks pass\n"),
		"a vanishing client counts both failed writes before it exits");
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

/* Checks how walks are sampled and measured: a sample's time by the shared clock,
   the total distance and the distance in a seat, and the comparison with the host's
   samples. Sample time covers the entire unsigned millisecond clock. */
static void walk_samples(void)
{
	begin_as("(client) ");
	own_samples.count = 0;
	samples_by_clock = true;
	const unsigned int times[] = {0, 33, 34, 100, ~0u};
	const long ticks[] = {0, 0, 1, 3, 128849018};
	for (unsigned int i = 0; i < NUMBEROF(times); i++)
	{
		world_clock = times[i];
		sample_players();
		expect(own_samples.samples[i].game_time == ticks[i], "shared clock rounds down to whole ticks");
	}
	samples_by_clock = false;
	for (unsigned int i = 0; i < NUMBEROF(times); i++)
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

/* This test gives the host one counted unit and two sample runs.
   For a plain walk the host checks the unit count and the client checks runs. */
static void walk_with_a_replacement(void)
{
	begin_as("(host) ");
	map_anew(10, 0);
	own_samples.walker = 0;
	units_had[1] = 1;
	own_samples.count = 6;
	for (int i = 0; i < own_samples.count; i++)
	{
		s_player_sample &sample = own_samples.samples[i];
		memset(&sample, 0, sizeof(sample));
		sample.unit_mask = i == 1 ? 0 : CLIENT_BIT;
		sample.position[1][0] = i * 0.5f;
	}
	host_samples = own_samples;
	check_clients_walk(0);
	expect(!failures && strstr(said, "units 1, sample runs 2"), "a gap alone does not replace the unit on the host");
	begin_as("(client) ");
	check_own_walk(0, 1, 0, 10);
	expect(failures == 1 && strstr(said, "sample runs 2"), "a plain walk on the client requires one continuous run");

	begin_as("(host) ");
	own_samples.second = NONE;
	units_had[1] = 2;
	check_clients_walk(0);
	expect(failures == 1 && own_samples.second == NONE, "a plain walk on the host requires one unit");
	check_clients_walk(ACTION_VARIED);
	voice_asked = true;
	check_own_walk(0, 1, 0, 10);
	voice_asked = false;
	speak_map.wanted = true;
	check_clients_walk(0);
	speak_map.wanted = false;
	expect(failures == 1 && own_samples.second == 1 && own_samples.second_on_ground == 150,
		"actions and voice allow a replacement and keep the walk in the sample header");
}

/* The host reports hundredths. A client walking exactly three quarters as far passes. */
static void check_seen_ground(void)
{
	begin_as("(client) ");
	host_samples.walker = 0;
	host_samples.walker_on_ground = 400;
	own_samples.count = host_samples.count = 7;
	for (long i = 0; i < own_samples.count; i++)
	{
		s_player_sample sample = {};
		sample.unit_mask = HOST_BIT;
		sample.position[0][0] = 0.5f * i;
		own_samples.samples[i] = host_samples.samples[i] = sample;
	}
	expect(check_seen_walk() == 0 && !failures && strstr(said, "4.00 and 3.000 of it on the ground"),
		"the walk report and the three-quarter check use the same ground distances");
	host_samples.walker_on_ground++;
	check_seen_walk();
	expect(failures == 1 && strstr(said, "4.01 and 3.000 of it on the ground"), "one more hundredth fails the check");
}

/* Check both walks at each change of direction, the client's pauses and the wrap to the start. */
static void check_walk_sticks(void)
{
	static const short host[][2] = {{0, 32767}, {32767, 0}, {0, -32767}, {-32767, 0}};
	static const short client[][2] = {{32767, 0}, {0, 32767}, {-32767, 0}, {0, -32767}};
	s_pad_state a = {}, b = {};
	host_stick(999, &a);
	client_stick(999, &b);
	expect(!a.left_x && !a.left_y && !b.left_x && !b.left_y, "both sticks wait a second");
	for (unsigned i = 0; i <= 4; i++)
	{
		unsigned start = 1000 + i * 2000;
		host_stick(start, &a);
		client_stick(start, &b);
		expect(a.left_x == host[i % 4][0] && a.left_y == host[i % 4][1] &&
			b.left_x == client[i % 4][0] && b.left_y == client[i % 4][1], "the two sticks follow different paths");
		a = b = s_pad_state();
		host_stick(start + 1000, &a);
		client_stick(start + 1000, &b);
		expect(a.left_x == host[i % 4][0] && a.left_y == host[i % 4][1] && !b.left_x && !b.left_y,
			"only the host keeps pushing for both seconds");
	}
}

/* Check the eight analog slots in the order port_gamepad_set_state reads them, then both crouches. */
static void check_walk_buttons(void)
{
	static const unsigned int press_ms[] = {0, 8000, 9000, 10000, 15000, 14000, 4500, 1000};
	for (unsigned int button = 0; button < NUMBEROF(press_ms); button++)
	{
		s_pad_state pad = {};
		pad_actions(press_ms[button], &pad);
		expect(pad.analog[button] == 255, "the plain action presses the intended gamepad button");
	}
	s_pad_state plain = {}, varied = {};
	pad_actions(13000, &plain);
	pad_varied(4000, false, false, &varied);
	expect(plain.buttons == LEFT_STICK_IN && varied.buttons == LEFT_STICK_IN, "both crouches press the left stick");
}

/* Checks the rays for ground and for shots, the search for a row of places in
   front of a vehicle and the survey of all such rows.
   The survey counts every row with ground. Placement stops at the first row that meets its requirements. */
static void ground_and_shots(void)
{
	real position[3] = {1.0f, 2.0f, 5.0f}, height;
	probes = misses = 0;
	expect(height_above_ground(9, position, &height) && height == 3.0f && last_ignored == 9 &&
		ray_height == 5.5f && ray_drop == -20.5f, "the deep walk probe ignores the unit");
	expect(ground_at(1, 2, 5, &height, 9) && height == 2.0f && last_ignored == 9 &&
		ray_height == 6.0f && ray_drop == -5.0f, "the placement probe ignores the measured unit");
	point3f from = {};
	vector3f along = {{1, 0, 0}};
	s_ray_hit hit;
	expect(collision_ray(SHOT_RAY, &from, &along, NONE, NONE, NULL, &hit) && hit.object_index == STRUCK_OBJECT &&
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
	begin_as("(host) ");
	party.count = 1;
	probes = 0;
	misses = 1;
	tell_what_stops_the_forward(&party);
	expect(probes == 7 && strstr(said, "at 8 ahead: no ground") && strstr(said, "at 12 ahead, 0.0 to the side: object 0x11") &&
		probe_starts[2].z == 3, "forward shots skip missing ground and probe from the row height");
	point3f vehicle_origin = {};
	vehicle_origin.z = 7;
	misses = probes + 1;
	beside_place(&vehicle_origin, along.n, 0, point);
	expect(point[2] == vehicle_origin.z && probes == misses, "a missing place beside a vehicle keeps its height");
	misses = 0;
}

/* Check a trigger box's height and the order of the active kill volumes. */
static void check_volume_list(void)
{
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
	s_kill_volume_list list = {NUMBEROF(volumes), volumes, NUMBEROF(boxes)};
	long index = NONE;
	short volume;
	expect(next_active_kill_volume(list, index, volume) && index == 3 && volume == 1,
		"disabled and invalid kill volumes are skipped");
	expect(next_active_kill_volume(list, index, volume) && index == 4 && volume == 0 &&
		!next_active_kill_volume(list, index, volume), "the last trigger is visited once");
	g_kill_volume_globals = NULL;
}

/* Checks which vehicle a player turns to, and that the seat tries and the varied
   gamepad press X at the same times.
   The vehicle nearest on the ground wins, in list order on a tie. */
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

	s_pad_state leaving = {}, released = {}, on_foot = {};
	pad_varied(VARIED_DRIVE_TO + LEAVE_SEAT_PRESS_MS - 1, true, false, &leaving);
	pad_varied(VARIED_DRIVE_TO + LEAVE_SEAT_PRESS_MS, true, false, &released);
	pad_varied(VARIED_DRIVE_TO, false, false, &on_foot);
	expect(LEAVE_SEAT_PRESS_MS == 700 && leaving.analog[_gamepad_button_x] &&
		!released.analog[_gamepad_button_x] && !on_foot.analog[_gamepad_button_x],
		"only a rider presses X to leave, for the first 700 milliseconds after the drive");
}

struct s_test_units
{
	s_unit_record objects[3];
	s_player_datum players[3];
	s_object_header_datum headers[3];
	s_record_pool units, slots;
};

/* Give each player the unit at the same index. Extra objects can serve as vehicles.
   An object's index has its header's identifier, 1 here, in the high half. */
static void set_up_players(s_test_units &world, int player_count, int object_count)
{
	for (int i = 0; i < object_count; i++)
	{
		world.headers[i].identifier = 1;
		world.headers[i].object = &world.objects[i];
		world.objects[i].parent_index = NONE;
	}
	world.units.data = (byte *)world.headers;
	world.units.size = sizeof(world.headers[0]);
	world.units.high_water_index = world.units.maximum_count = object_count;
	for (int i = 0; i < player_count; i++)
	{
		world.players[i].identifier = 1;
		world.players[i].unit_index = data_datum_index(&world.units, i);
	}
	world.slots.data = (byte *)world.players;
	world.slots.size = sizeof(world.players[0]);
	world.slots.high_water_index = world.slots.maximum_count = player_count;
	g_object_headers = &world.units;
	g_player_records = &world.slots;
}

/* Each side gets a single column of probes. With no ground, every height
   tries all three offsets before the search moves on. */
static void kill_volume_searches(void)
{
	begin_as("(host) ");
	static s_test_units world;
	set_up_players(world, 0, 1);
	world.objects[0].object_type = _object_kind_vehicle;
	world.objects[0].definition_index = NONE;
	static s_loaded_scenario scenario;
	s_scenario_trigger_volume box = {};
	box.extents.i = box.extents.j = 1;
	box.extents.k = 5;
	long count = 1;
	short volume = 0;
	scenario.trigger_volume_entries = &box;
	memcpy(scenario.trigger_volume_count, &count, sizeof(count));
	scenario.kill_volume_count = count;
	scenario.kill_volume_triggers = &volume;
	s_kill_volume_globals switches = {};
	g_scenario = &scenario;
	g_kill_volume_globals = &switches;
	box_matrix.forward.i = box_matrix.left.j = box_matrix.up.k = 1;
	box_matrix.scale = 2;
	real point[3] = {4, 1, 2}, volume_center[3];
	expect(volume_distance(0, point, volume_center) == 2 && volume_center[0] == 1 &&
		volume_center[1] == 1 && volume_center[2] == 5,
		"the survey scales the diagonal and the distance outside the box");
	box_matrix.scale = 1;
	probes = 0;
	misses = NUMBEROF(probe_starts);
	kill_edge_move();
	expect(probes == 37 && probe_starts[1].z == 6 && probe_starts[4].z == 2 && probe_starts[7].z == 1 &&
		probe_starts[1].x < 0 && probe_starts[10].x > 1 && probe_starts[19].y < 0 && probe_starts[28].y > 1,
		"the search visits the top, intermediate height and foot on each near and far side in order");
	box.extents.k = 4;
	box_matrix.forward.i = 0;
	probes = 0;
	kill_edge_move();
	expect(probes == 13 && strstr(said, "no spot found along 2 sides"),
		"a short normal skips two sides and an exact step visits the foot once");

	box.extents.k = 0.00000001f;
	probes = 0;
	kill_edge_move();
	expect(probes == 7, "a step that rounds to a full step below the box adds no probe");

	/* With the whole search inside the box, count every place beside
	   the vehicle, but only the first refusal of a row in front. */
	inside_box = true;
	misses = 0;
	bool moving[SAMPLED_PLAYERS] = {};
	s_beside_search beside;
	point3f origin = {};
	real forward[] = {1, 0};
	search_beside(NONE, NONE, &origin, forward, 0, moving, NULL, 0, false, &beside);
	tell_beside_search(0, 0, 1, &beside);
	expect(!beside.found && beside_refused[PLACE_KILL_VOLUME] == BESIDE_PLACE_COUNT &&
		strstr(said, "the first place in a kill volume: (0.000 0.900 2.000), trigger volume 0"),
		"the search beside the vehicle keeps the first refusal even when all places fail");
	s_fire_party party = {};
	party.count = 2;
	s_way_out way = {1, 0, 8, 0, 0, 0};
	s_place_refusals refused = {};
	refused.first_volume = NONE;
	expect(!way_keeps_the_rules(&party, &way, &refused) && !way_keeps_the_rules(&party, &way, NULL) &&
		front_ways_refused[PLACE_KILL_VOLUME] == 1 && refused.count[PLACE_KILL_VOLUME] == 1 &&
		refused.first_killing[0] == 8 && refused.first_killing[1] == -1 && refused_first[1] == 0.9f,
		"the fallback does not double count a row or replace the first refusal of the game");
	inside_box = false;
	g_scenario = NULL;
	g_kill_volume_globals = NULL;
	g_object_headers = g_player_records = NULL;
}

enum { TEST_WEAPON = 3 };	/* a nonempty weapon slot, never dereferenced */

struct s_seat_test
{
	s_test_units world;
	s_tag_instance tag;
	s_unit_definition definition;
	s_unit_seat_definition seats[2];
	long unit, vehicle;
};

/* Put one player beside the first vehicle and give each vehicle the same two seats. */
static void set_up_seat_vehicles(s_seat_test &test, int vehicle_count)
{
	set_up_players(test.world, 1, 1 + vehicle_count);
	test.unit = test.world.players[0].unit_index;
	test.vehicle = data_datum_index(&test.world.units, 1);
	for (int i = 1; i <= vehicle_count; i++)
	{
		test.world.objects[i].object_type = _object_kind_vehicle;
		test.world.objects[i].up.k = 1;
		test.world.objects[i].weapon_object_indices[0] = TEST_WEAPON;
	}
	vehicle_positions[1].x = 1;
	g_tag_instances = &test.tag;
	test.tag.bytes = (byte *)&test.definition;
	test.definition.unit.seats.address = test.seats;
	test.definition.unit.seats.count = NUMBEROF(test.seats);
}

/* Check both seat bounds, then keep one seat for the entry tries at the vehicle's first place. */
static void check_seat_lookup(s_seat_test &test)
{
	const byte *object = object_data(test.vehicle);
	expect(!seat_definition(object, -1) && seat_definition(object, 1) == &test.seats[1] &&
		!seat_definition(object, 2), "the seat lookup checks both bounds");
	test.definition.unit.seats.count = 1;
	s_unit_seat_definition &seat = test.seats[0];
	seat.entry_distance = 2;
	seat.maximum_aim_angle = seat.maximum_approach_angle = 1;
	seat_eye_height = 1;
	seat_line_height = 0.5f;
	vehicle_positions[1] = {{1, -2, 0.5f}};
	note_vehicle_places();
	vehicle_positions[1] = {{1, 0, 0}};
	note_vehicle_places();
	expect(first_places[0][0] == 1 && first_places[0][1] == -2 && first_places[0][2] == 0.5f,
		"all three coordinates come from the first sighting");
	expect(first_count == 1 && first_place_of(test.vehicle) == 0 && first_place_of(test.unit) == NONE,
		"each vehicle keeps its first place");
	expect(face_seat_vehicle(0, 0) == test.vehicle && player_direction.i == 1, "the player faces the free vehicle");
}

/* Try a blocked line, a clear line and a marker beyond the player's reach. */
static void check_entry_line(s_seat_test &test)
{
	const long vehicle = test.vehicle, unit = test.unit;
	s_unit_seat_definition &seat = test.seats[0];
	seat_reason_text why;
	real ground[3] = {};
	expect(!seat_test_at_place(vehicle, unit, ground, why) && strstr(why, "0.25 of the way") &&
		initial_material == NONE && last_ignored == unit && other_ignored == vehicle,
		"a blocked entry line starts without a material and ignores both objects");
	misses = probes + 1;
	expect(seat_test_at_place(vehicle, unit, ground, why), "the same seat with a clear line is accepted");
	seat.entry_distance = 0.5f;
	expect(!seat_test_at_place(vehicle, unit, ground, why) && strstr(why, "facing it, ") == why &&
		strstr(why, "seat 0's: 1.00 from the eye (reach 0.50)") && strstr(why, "its cone 0.00 (limit 1.00)"),
		"a failed marker appends the distance and both angles after the facing description");
	seat.entry_distance = 2;
}

/* Turn the vehicle and check the marker report and the offers on two successive tries. */
static void check_entry_offers(s_seat_test &test)
{
	test.world.objects[1].forward.j = 1;
	seat_entries_report();
	expect(strstr(said, "at (0.00 0.00 1.00) facing (0.00 1.00 0.00)"), "marker coordinates use the vehicle's axes");
	entry_allowed = true;
	seat_check_frame(0, 1, true, test.vehicle, false);
	expect(seat_check.max_relative_speed == 3.0f, "relative speed includes all three velocity differences");
	entry_allowed = false;
	seat_check_frame(0, 2, true, test.vehicle, false);
	seat_check_end();
	seat_check_end();
	expect(game_enterable_tries == 1 && game_refused_tries == 1 && strstr(said, "offered a seat in 1 (the last: priority 5") &&
		strstr(said, "offered a seat in 0 (the last: priority 1"), "each try reports only its own offers and counts once");
}

/* Check where the host puts the shooter and the targets once the vehicle has a weapon. */
static void check_shooter_placement(s_unit_record &vehicle)
{
	vehicle.weapon_object_indices[0] = NONE;
	place_by_vehicles(FIRST_FIRE_TRY, 0);
	expect(!placed_count[0], "the shooter skips an unarmed vehicle");
	vehicle.weapon_object_indices[0] = TEST_WEAPON;
	place_by_vehicles(FIRST_FIRE_TRY, 0);
	place_by_vehicles(FIRST_FIRE_TRY, 0);
	expect(placed_count[0] == 1 && placed_try[0] == FIRST_FIRE_TRY, "the host places the shooter once per try");
	char attempt[32];
	sprintf(attempt, "(try %ld;", (long)FIRST_FIRE_TRY);
	expect(strstr(said, attempt), "a placement reports the try number even on the first successful move");
	expect(placed.z == 0.3f && placed_forward.i == 1, "beside a vehicle the lift starts at its origin");
	s_fire_party targets = {};
	targets.count = 1;
	s_way_out way = {1, 0, 8, 0, 0, 0};
	put_on_the_way(&targets, &way);
	expect(placed.x == 8 && placed.z == 2.3f && placed_forward.i == -1, "targets face back from above the ground");
}

/* Check which seat controls the weapon and how a rider affects placement and further tries. */
static void check_occupied_seat(s_seat_test &test)
{
	const long vehicle = test.vehicle, unit = test.unit;
	test.world.objects[0].parent_index = vehicle;
	test.world.objects[0].parent_seat_index = 0;
	test.seats[0].flags.controls_weapon = true;
	expect(in_gunner_seat(unit), "the occupied seat controls the weapon");
	test.world.objects[0].parent_seat_index = 1;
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
}

/* Follow one player from the first offer of a seat to riding in the vehicle. */
static void seat_entry(void)
{
	begin_as("(host) ");
	map_anew(50, ACTION_VARIED);
	static s_seat_test test;
	set_up_seat_vehicles(test, 1);
	check_seat_lookup(test);
	check_entry_line(test);
	check_entry_offers(test);
	check_shooter_placement(test.world.objects[1]);
	check_occupied_seat(test);
	g_tag_instances = NULL;
	g_object_headers = g_player_records = NULL;
}

/* Prefer gunner seats, fall back to other armed vehicles and forget harmless shots at the next map. */
static void check_vehicle_list(void)
{
	begin_as("(host) ");
	map_anew(50, ACTION_VEHICLE_FIRE);
	static s_seat_test test;
	set_up_seat_vehicles(test, 2);
	test.seats[1].flags.controls_weapon = true;
	s_unit_record &other = test.world.objects[2];
	other.definition_index = NONE;
	long vehicles[MAXIMUM_VEHICLES];
	expect(find_vehicles(vehicles, true) == 1 && vehicles[0] == test.vehicle,
		"the shooter prefers a vehicle with a gunner seat");

	/* Both vehicles now have a gunner seat, so the shooter can switch after a miss. */
	other.definition_index = test.world.objects[1].definition_index;
	test.world.objects[0].parent_index = test.vehicle;
	test.world.objects[0].parent_seat_index = 1;
	test.world.objects[1].gunner_index = test.unit;
	s_fire_cycle cycle = {};
	note_the_start(&cycle, 0, test.unit, test.vehicle);
	expect(cycle.gunner_flags == (GUNNER_SEAT | GUNNER_OF_VEHICLE), "the seat and vehicle both identify the gunner");
	cycle.shot_frames = cycle.sat_frames = cycle.fire_frames = 1;
	judge_the_fire(&cycle);

	/* The first vehicle stays excluded even if the alternative loses its gunner seat. */
	other.definition_index = NONE;
	expect(find_vehicles(vehicles, true) == 1 && vehicles[0] == data_datum_index(&test.world.units, 2),
		"a shot that hurt nobody rules out that vehicle even on the second pass");
	expect(find_vehicles(vehicles) == 2, "ordinary seat tries still use both vehicles");
	map_anew(50, ACTION_VEHICLE_FIRE);
	expect(find_vehicles(vehicles, true) == 1 && vehicles[0] == test.vehicle, "a new map restores the gunner's choice");
	g_tag_instances = NULL;
	g_object_headers = g_player_records = NULL;
}

/* Check which seat tries carry over from a window with a rider and one without. */
static void check_seat_windows(void)
{
	first_count = 0;
	expect(lowest_first_place() == 0, "there is no lowest vehicle yet");
	first_count = 3;
	first_places[1][2] = -5;
	expect(lowest_first_place() == -5, "the lowest first place can be below the origin");
	window_tries_at[1] = 2;
	window_tries_at[2] = 1;
	window_ridden[2] = 1;
	close_seat_window();
	expect(counted_at[1] == 0 && counted_at[2] == 1 && unentered_tries == 2 &&
		unentered_windows == 1 && unentered_place == 1 && !unentered_counted,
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

/* The first seat try has a short listing window. The verdict comes
   half a second after firing stops, while the shooter still holds X. */
static void fire_timing(void)
{
	begin_as("(client) ");
	map_anew(50, ACTION_VEHICLE_FIRE);
	s_local_player_assignments local = {};
	long slot = 0;
	expect(own_player(&slot) == NONE && slot == NONE, "no local assignments means no shooter here");
	for (long i = 0; i < k_local_player_limit; i++)
		local.players_by_user[i] = NONE;
	static s_test_units world;
	set_up_players(world, 1, 2);
	local.players_by_user[k_local_player_limit - 1] = data_datum_index(&world.slots, 0);
	g_local_player_assignments = &local;
	expect(own_player(&slot) == 0 && slot == k_local_player_limit - 1, "the last local user controls player zero");
	world.objects[0].parent_index = data_datum_index(&world.units, 1);
	world.objects[1].definition_index = NONE;
	s_game_time_globals clock = {};
	g_game_time_globals = &clock;
	s_pad_state pad = {};
	clock.game_time = FIRST_CYCLE_TICK + FIRE_LIST_WINDOW_MS * TICKS_A_SECOND / 1000;
	pad_fire(false, &pad);
	expect(!fire_listed, "a late first frame skips the vehicle list");
	clock.game_time = FIRST_CYCLE_TICK + (FIRE_TO + FIRE_JUDGE_DELAY_MS) * TICKS_A_SECOND / 1000;
	pad_fire(false, &pad);
	expect(own_fire.cycles[0].judged && pad.analog[_gamepad_button_x], "the verdict comes during the exit press");
	clock.game_time = FIRST_CYCLE_TICK + (FIRE_TO + LEAVE_SEAT_PRESS_MS) * TICKS_A_SECOND / 1000;
	pad.analog[_gamepad_button_x] = 0;
	pad_fire(false, &pad);
	expect(!pad.analog[_gamepad_button_x], "the exit press ends after 700 milliseconds");
	g_game_time_globals = NULL;
	g_local_player_assignments = NULL;
	g_object_headers = g_player_records = NULL;
}

/* The first damage fixes the time, but later damage still counts.
   The host counts the whole cycle once for both victims. */
static void fire_damage(void)
{
	begin_as("(host) ");
	map_anew(50, ACTION_VEHICLE_FIRE);
	static s_test_units world;
	set_up_players(world, 3, 3);
	world.objects[1].shield_vitality = 1;
	fire_cycle_begins(0, 0);
	s_fire_cycle *cycle = &own_fire.cycles[0];
	note_the_start(cycle, 0, world.players[0].unit_index, 7);
	world.objects[1].shield_vitality = 0.99f;
	note_the_fire(cycle, true, true);
	expect(!cycle->hurt, "a shield loss of exactly one hundredth does not count");
	world_clock = 100;
	world.players[2].unit_index = NONE;
	note_the_fire(cycle, true, true);
	world_clock = 200;
	world.objects[1].shield_vitality = 0.5f;
	note_the_fire(cycle, false, false);
	judge_the_fire(cycle);
	check_host_fire("DIR");
	expect(cycle->hurt == 100 && cycle->killed[2] && cycle->shield_least[1] == 0.5f &&
		strstr(said, "0 of those fired, 1 hurt another player"), "two victims give one hurt cycle at the first loss");
	g_object_headers = g_player_records = NULL;
}

/* Two steps at a drop release the stick twice but print the warning only once per game. */
static void check_walk_at_drop(void)
{
	static s_test_units world;
	set_up_players(world, 1, 1);
	for (int game = 0; game < 2; game++)
	{
		begin_as("(host) ");
		map_anew(10, 0);
		for (int step = 0; step < 2; step++)
		{
			s_pad_state pad = {};
			pad.left_y = 32767;
			misses = probes + 3;	/* no ground here, ahead or above the step */
			safe_walk(0, 0, 1000, &pad);
			expect(!pad.left_y && safe_walk_released_frames == step + 1, "a drop stops each step");
		}
		const char *warning = "the walk lets the stick go";
		const char *first = strstr(said, warning);
		expect(first && !strstr(first + 1, warning), "each walk reports its first drop only");
	}
	g_object_headers = g_player_records = NULL;
}

/* Walk samples and voice use world coordinates for a rider. Only voice follows the body after death. */
static void check_voice_positions(void)
{
	static s_test_units world;
	set_up_players(world, 1, 2);
	world.objects[0].parent_index = data_datum_index(&world.units, 1);
	vehicle_positions[0] = {{2, -3, 4}};
	real walk[3], voice[3];
	expect(player_unit_position(0, walk) && walk[0] == 2 && walk[1] == -3 && walk[2] == 4 &&
		voice_position(0, voice) && separation(walk, voice) == 0, "walk and voice agree on the rider's world position");
	world.players[0].previous_unit_index = world.players[0].unit_index;
	world.players[0].unit_index = NONE;
	vehicle_positions[0] = {{5, 6, 7}};
	expect(!player_unit_position(0, walk) && voice_position(0, voice) && voice[0] == 5 && voice[1] == 6 && voice[2] == 7,
		"only voice uses the previous unit");
	world.players[0].previous_unit_index = NONE;
	expect(!voice_position(0, voice), "no voice position without a unit or a body");
	g_object_headers = g_player_records = NULL;
}

/* Place a listener on foot, then try with each player riding and with the talker missing. */
static void check_voice_placement(void)
{
	begin_as("(host) ");
	static s_test_units world;
	set_up_players(world, 2, 3);
	real here[3] = {}, given[1][3] = {{PLACE_APART, 0, 0}};
	bool exempt[SAMPLED_PLAYERS] = {true, true};
	expect(check_place_spacing(here, exempt, given, 1) == PLACE_ACCEPTED,
		"exactly the minimum spacing suffices with both players exempt");
	given[0][0] = 1;
	expect(check_place_spacing(here, exempt, given, 1) == PLACE_NEAR_PLACE, "a previous place blocks a nearby target");
	exempt[1] = false;
	expect(check_place_spacing(here, exempt, given, 1) == PLACE_NEAR_PLAYER, "a stationary player takes precedence");
	probes = misses = 0;
	placed = {};
	voice_place(0, true);
	expect(placed.z == 2.3f && strstr(said, "player 1 is put"), "the listener moves above level ground");
	long vehicle = data_datum_index(&world.units, 2);
	world.objects[1].parent_index = vehicle;
	placed = {};
	voice_place(0, true);
	expect(placed.z == 0, "a seated listener stays put");
	world.objects[1].parent_index = NONE;
	world.objects[0].parent_index = vehicle;
	voice_place(0, true);
	expect(placed.z == 0 && strstr(said, "has no unit on foot"), "a seated talker leaves the listener in place");
	world.players[0].unit_index = NONE;
	voice_place(0, true);
	expect(placed.z == 0, "a missing talker leaves the listener in place");
	g_object_headers = g_player_records = NULL;
}

/* Check the reach both with the default motion sensor and with the map's own range. */
static void check_voice_range(void)
{
	s_hud_globals_definition hud = {};
	expect(voice_reach() == 9.5f, "voice reaches 1.5 beyond the default sensor range");
	hud.motion_sensor_range = 12;
	g_hud_tag_settings = &hud;
	expect(voice_reach() == 13.5f, "voice reaches 1.5 beyond the map's sensor range");
	g_hud_tag_settings = NULL;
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

/* Check the loss allowance for one slow frame and that each voice mail wait starts fresh. */
static void check_mail_waits(void)
{
	begin_as("(host) ");
	world_clock = ~0u;	/* the slow frame crosses the clock's wrap */
	long_frame_from = world_clock;
	long_frame = (PORT_VOICE_BACKLOG + 1) * PORT_VOICE_FRAME_MILLISECONDS;
	expect(run_frames_and_estimate_voice_loss(1, false) == 2, "a slow recording frame can cost two headset frames");
	unsigned int start = world_clock;
	expect(run_frames_and_estimate_voice_loss(0, false) == 0 && world_clock == start, "an empty wait has no losses");
	expect(run_frames_and_estimate_voice_loss(100, true) == 0 && world_clock == start, "a finished message needs no more frames");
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
	clock.game_time = fifth_turn + quiet_tick - 1;
	voice_frame(0, false);
	expect(!voice_turns[4].quiet, "quiet checks wait a full second after speech");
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
	expect(sum.other_team_silent == 1 && sum.mates == 1 && sum.muted_near == 1 && sum.muted_silent == 1,
		"radio separates teams and a mute takes precedence inside reach");
}

/* Exactly nine tenths heard or half shown falls short at both distances. */
static void check_voice_thresholds(void)
{
	s_voice_turn turn = {};
	s_voice_sum sum = {};
	turn.radio = turn.one_team = true;
	turn.frames = 100;
	turn.marked = 50;
	turn.heard.frames = 180;
	for (int i = 0; i < 2; i++)
	{
		voice_count_turn(&turn, VOICE_INSIDE, &sum);
		voice_count_turn(&turn, VOICE_OUTSIDE, &sum);
		expect(sum.inside_heard == i && sum.inside_shown == i && sum.mates_heard == i && sum.mates_shown == i,
			"nearby players and distant teammates use the same strict voice thresholds");
		turn.marked++;
		turn.heard.frames++;
	}
}

/* In a three-copy game only the last client should hear no teammates by radio. */
static void check_radio_teams(void)
{
	voice_radio = true;
	members_expected = 3;
	for (client_number = 1; client_number <= 2; client_number++)
	{
		for (long mates = 0; mates <= 1; mates++)
		{
			begin_as("(client) ");
			s_voice_sum sum = {};
			sum.mates = sum.mates_heard = sum.mates_shown = mates;
			sum.other_team = sum.other_team_silent = 1;
			voice_check_radio(&sum);
			expect(failures == (client_number == 1 ? !mates : mates), "only the last client is alone on its team");
		}
	}
	client_number = 1;
	members_expected = 2;
	voice_radio = false;
}

/* Count only frames since the mark and discount missing frames that arrived late. */
static void check_voice_marks(void)
{
	s_voice_mark mark;
	headset_counts[1].frames = 3;
	voice_mark(&mark);
	headset_counts[1].frames = 8;
	headset_counts[1].lost = 2;
	headset_counts[1].out_of_order = 1;
	s_voice_heard heard;
	voice_since(&mark, 1, &heard);
	expect(heard.frames == 5 && heard.lost == 1 && heard.swapped == 1, "the talk starts at the mark");
	headset_counts[1] = port_voice_heard();
	begin_as("(client) ");
	s_speak_look look = {};
	look.talker = NONE;
	speak_was_heard(&look, false);
	expect(failures == 1 && strstr(said, "got 0 frames from player -1"), "a missing talker gives no frames");
}

/* Check which talker the map test judges and when silence is a failure. */
static void check_map_speakers(void)
{
	begin_as("(client) ");
	speak_lobby_talker = NONE;
	speak_map = {};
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

/* Checks that the system link test counts the ticks before and after a clock restart.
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
	end_of_game();
	const char *change = "the session's state changes";
	int changes = 0;
	for (const char *at = said; (at = strstr(at, change)) != NULL; at += strlen(change))
		changes++;
	expect(!failures && back_in_the_menu && changes == 3 && strstr(said, "finish countdown 2 ticks left"),
		"initial state, mode and owner changes are reported separately from countdown changes");
	on_frame = NULL;
	expect(!return_for_second_game() && game_number == 1, "a lobby timeout keeps the first game number");
	owner.state = _session_manager_state_pre_game;
	expect(return_for_second_game() && game_number == 2, "a return to the lobby starts the second game");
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
	walk_with_a_replacement();
	check_seen_ground();
	check_walk_sticks();
	check_walk_buttons();
	ground_and_shots();
	check_volume_list();
	seat_choices();
	kill_volume_searches();
	seat_entry();
	check_vehicle_list();
	check_seat_windows();
	aim_choices();
	fire_timing();
	fire_damage();
	check_walk_at_drop();
	check_voice_positions();
	check_voice_placement();
	check_voice_range();
	check_lobby_headsets();
	check_speaker_queue();
	check_mail_waits();
	check_voice_turn_timing();
	check_voice_coverage();
	check_voice_distances();
	check_voice_thresholds();
	check_radio_teams();
	check_voice_marks();
	check_copy_exit();
	/* The speaker checks must start fresh even after the two failed writes. */
	check_map_speakers();
	clock_after_loss();
	session_changes();
	printf("%d of %d checks pass\n", parts_checked - parts_wrong, parts_checked);
	return parts_wrong != 0;
}
