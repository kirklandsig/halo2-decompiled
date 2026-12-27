/* port: checks how the system link game test handles problems without running
   the game. A missing copy or a full disk must cause a check to fail. The
   microphone must turn off even when one frame takes seconds. When the sample
   array fills, recording must stop and the test must say so once. We also
   check that the host never counts as the last client.

   The parts (system_link_game_test_run.h, _walk.h, _voice.h) use a simulated
   clock, folder and headset so nothing waits. system_link_game_parts_test.py
   builds and runs this program. */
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
#include "system_link_game_test_voice.h"
#undef printf

/* ---- the world ---- */

enum { FRAME = 33 };

static unsigned int world_clock = 1000000;	/* milliseconds */
static unsigned int long_frame_from;		/* the first frame from this time on takes long_frame, or 0 */
static unsigned int long_frame;
static bool microphone_on;
static unsigned int microphone_gave;
static bool disk_is_full;
static char files_there[8][64];			/* the files in the shared folder */

static void frame(void)
{
	bool slow = long_frame_from && world_clock >= long_frame_from;
	world_clock += slow ? long_frame : FRAME;
	if (slow)
		long_frame_from = 0;
	microphone_gave += microphone_on;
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
	for (long i = 0; i < 8 && !disk_is_full; i++)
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
	for (long i = 0; i < 8; i++)
		if (strcmp(files_there[i], name_in(path)) == 0)
			return 1;
	return -1;
}

/* ---- the game and the headset, as this world answers for them: two members, the
   host's player 0 and the client's player 1, and nobody has a unit ---- */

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
bool __stdcall collision_trace_line(long, point3f const *, vector3f const *, long, long, s_collision_test_result *) { return false; }
point3f *object_get_world_position(long, point3f *place) { return place; }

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
int PORT_NET_CALL port_voice_speakers_on(unsigned int) { return 0; }
unsigned int PORT_NET_CALL port_voice_speakers_held(unsigned int) { return 0; }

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

/* the host speaks its file in the lobby, and one frame takes longer than the listen */
static void the_microphone_goes_off(void)
{
	speak_milliseconds = 2000;
	begin_as("(host) ");
	port_link_test_write("DIR/client-voice-ready", "", 0);
	speak_in_the_lobby("DIR");
	expect(failures == 0 && !microphone_on, "the host speaks its file in the lobby, and is silent after it");

	begin_as("(host) ");
	port_link_test_write("DIR/client-voice-ready", "", 0);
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

/* one of the two is not there when they are to talk */
static void who_is_missing_is_told(void)
{
	begin_as("(host) ");
	voice_wait_in_the_lobby("DIR");
	expect(failures == 1 && strstr(said, "not every copy is ready"), "the host says when a client never came to talk");
	begin_as("(client) ");
	voice_wait_in_the_lobby("DIR");
	expect(failures == 1, "and a client when the host never said when");

	begin_as("(host) ");
	port_link_test_write("DIR/client-voice-ready", "", 0);
	voice_wait_in_the_lobby("DIR");
	expect(failures == 0 && strstr(said, "every copy is ready") && !strstr(said, "not every"), "with everybody there nothing is wrong");
}

static void a_full_disk_is_told(void)
{
	begin_as("(host) ");
	tell("DIR", "hosting");
	expect(failures == 0 && file_there("DIR", "hosting"), "a copy leaves its word for the others");
	begin_as("(host) ");
	disk_is_full = true;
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

extern "C" int __cdecl parts_test_main(void) __asm__("main");

extern "C" int __cdecl parts_test_main(void)
{
	the_microphone_goes_off();
	the_last_client_is_no_host();
	who_is_missing_is_told();
	a_full_disk_is_told();
	the_end_of_the_samples_is_told();
	printf("%d of %d checks pass\n", parts_checked - parts_wrong, parts_checked);
	return parts_wrong != 0;
}
