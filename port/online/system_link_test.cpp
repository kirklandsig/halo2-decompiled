/* port: the system link check through the game's own code. Two copies of
   the game, each a whole-game image from port/link.py with the native
   networking (--online-native), find each other on the loopback network
   the way two consoles on one network do: one hosts a session, the other
   opens the system link list, broadcasts its session query and lists the
   host's answer. Every step is the game's own code; this file only calls
   the game's functions in the game's order and reads what they leave.

   The start-up is the game's, with the subsystems discovery does not use
   left out:
   - function_12b400 0x12b400 reserves the game's physical memory
     (function_12190 0x12190, second step);
   - then, as function_12000 0x12000 begins: the utility drive, the
     floating-point control word, the async worker (function_120a90
     0x120a90) and the game state (function_123b30 0x123b30); the graphics
     device, the preferences and sound are left out;
   - then, as function_137c20 0x137c20 walks the subsystem table g_440dd8,
     its first 24 entries in order: the transport (function_8d690 0x8d690,
     which starts the native networking when the link is up), the random
     seeds, the network (function_8d9f0 0x8d9f0: the link, its endpoints
     on ports 1000, 1001, 1005 and 1006, the message types, the gateway
     and its handler, the observer, the sessions and their manager), and
     the rest up to the simulation world (entry 23), which the network's
     frame reads.
   A frame is the network part of the game's frame, function_12b450
   0x12b450, in its order: the link's receive (network_link_receive
   0x92f80), the network update (function_8df50 0x8df50: the transport,
   then the system link query, function_b2ea0 0xb2ea0), the simulation and
   session manager updates (function_680f0 0x680f0, function_59940
   0x59940), and the gateway's send (function_8dfc0 0x8dfc0).

   The host hosts with network_session_manager_host_online 0x591f0 (a
   networked session, type 1), which the game calls to host a system link
   game; its summary is what function_64d70 0x64d70 makes of the session.
   The client starts the system link list as the system link screen does
   (function_199b33 0x199b33 at 0x25329b, with the user interface heap
   function_1a474c 0x1a474c makes), and reads it as the screen does
   (function_199b6a 0x199b6a, function_199bbf 0x199bbf). In between, the
   game's own code sends the query to 255.255.255.255:1001
   (function_b2ea0), the host's handler answers it by broadcast with its
   summary (function_093fa0 0x93fa0), and the client's handler keeps the
   answer (network_message_handler_handle_session_query 0x940b0,
   function_0b2fc0 0xb2fc0).

   With "join" both copies go on: the client joins the session it found
   as the network squad browser does (function_199c47 0x199c47, at
   0x2530ec), and the game's join runs (network_session_manager_join_description,
   the joining state's update 0x6fd10, the session join function_59e50
   0x59e50, the observer's channel and its link connection, the host's
   acceptance). A join needs what discovery does not, and the port build
   lacks one of those pieces; join mode stands in for it, says so, and the
   stand-in goes when its cause is fixed (three went that way: one for
   five globals retail keeps inside the network configuration g_4ce040,
   when the game source made them the configuration's fields; one for
   eight do-nothing slots for each connection's own client, when the game
   source gave its class, c_base_450d40, the eight slots of retail's table
   at 0x450d40; and one for the streams' message types, when the game
   source's network_stream_allocate 0x82150 began storing the address of
   g_528000.collection, where it stored retail's own address of that
   object, 0x528588; join mode now checks each stream it hands out names
   the object):
   - the network's memory stage: function_81780 0x81780, the first entry
     of the stage table g_453c00 (function_18ef00 0x18ef00 runs the table
     when a map's stage changes), with stage 1: the link connections and
     their streams and the network heap.
   The process then ends without the game's exit-time destructors (the
   console never runs them; here they close the joined connection after
   the network is gone).

   Usage (system_link_test.py runs it): system_link_test host DIR [join],
   or system_link_test client DIR [alone|join]. The two copies share DIR:
   the host writes its summary there (summary.bin) once it hosts, and runs
   until the client writes done (or 60 s pass). The client waits for the
   summary, searches, and checks what it found against it. With "alone"
   the client expects to find nothing (its broadcasts reach no host).
   Each prints one line per failed check and ends 0 when all pass. The
   settings (PORT_ONLINE_ADDRESS, PORT_ONLINE_PORT_BASE,
   PORT_ONLINE_LINK_BASES, HALO2_PORT_ROOT) come from the script. */

#ifdef PORT_ONLINE_NATIVE

#include "unknown_11c920.h"
#include "globals.h"
#include "unknown_440dd8.h"
#include "session_search_results.h"
#include "unknown_059ad0.h"
#include "unknown_058ee0.h"
#include "unknown_0820f0.h"
#include "unknown_0662e0.h"
#include "network_lifecycle.h"
#include <xtl.h>
#include <float.h>
#include <stdio.h>
#include <string.h>

/* the system link globals (src/unknown_0b3570.cpp's layout) */
struct s_system_link_globals
{
	bool active;
	byte unknown01[7];
	s_session_id session_id;
};
#include "system_link_globals.h"

class c_class_93590;
class c_class_58d20;
struct s_session_browser_summary;

/* the game's functions, declared as their files define them */
void function_12b400(void);
void function_120a90(void);
void function_123b30(void);
void network_link_receive(c_class_93590 *link);
void function_8df50(void);
void function_680f0(void);
void function_59940(void);
void function_8dfc0(void);
bool network_session_manager_host_online(void);
bool network_session_manager_get_hosted_session(c_class_58d20 **session);
bool __stdcall function_64d70(s_session_browser_summary *output);
void __stdcall function_1a474c(long stage);
void function_199b33(bool flag);
void function_199b45(void);
long function_199b6a(long start);
byte *function_199bbf(long index);
void function_199c47(long index);
void __stdcall function_81780(long stage);
extern c_class_93590 *g_510560;
extern bool g_4d8ba0;

extern "C" {
void __attribute__((cdecl)) port_link_test_sleep(int milliseconds);
unsigned int __attribute__((cdecl)) port_link_test_milliseconds(void);
int __attribute__((cdecl)) port_link_test_write(const char *path, const void *data, int size);
int __attribute__((cdecl)) port_link_test_read(const char *path, void *data, int size);
void __attribute__((cdecl)) port_link_test_exit(int status);
int __attribute__((cdecl)) port_link_test_setting_number(const char *name, int fallback);
}
extern c_class_58d20 *g_510574;     /* the three sessions (network_session_initialize's) */

/* Join mode's frame time (round 247): with PORT_ONLINE_TEST_JOIN_FRAME_MS
   set, both copies make one frame every that many milliseconds from the
   moment the client starts its join (the client writes "joining" in the
   shared folder), as a copy of the whole game drawing slowly does, and the
   client reports each change of its sessions' join state: the joining
   session's own timeouts (g_network_configuration, unknown_0662e0.cpp:
   8000 ms for the channel to the host, 8000 ms more for the membership)
   count the machine's clock, not frames. Without it, 16 ms. */
static int join_frame_ms(void)
{
	int ms = port_link_test_setting_number("PORT_ONLINE_TEST_JOIN_FRAME_MS", 16);
	return ms < 1 ? 1 : ms > 10000 ? 10000 : ms;
}

/* the summary function_64d70 fills (src/unknown_064d70.cpp's layout, the
   fields read here); the answer carries its first 0x714 bytes */
const int summary_size = 0x714;
#pragma pack(push, 1)
struct test_summary
{
	short version;
	short kind;            /* 0: offered (session_search_results_get 0xb35e0) */
	long protocol;
	long build;
	long compatible_build;
	short type;
	short local;
	short mode;
	short unknown16;
	wchar_t name[32];
	s_session_id id;
	byte key[16];
	dword identity[9];
	short public_open;
	short private_open;
	short public_used;
	short private_used;
	short variant;
	short state;
	byte unknowna0[0xbc - 0xa0];
	short player_count;    /* function_199bbf takes 0 to 16 */
	byte unknownbe[0x718 - 0xbe];
};
#pragma pack(pop)
typedef char test_summary_size[sizeof(test_summary) == 0x718 ? 1 : -1];
typedef char test_summary_count[offsetof(test_summary, player_count) == 0xbc ? 1 : -1];

static int failures;
static int checks;
static const char *who = "";

static void check(bool ok, const char *what)
{
	checks++;
	if (!ok)
	{
		failures++;
		printf("FAIL: %s%s\n", who, what);
	}
}

static void path(char *out, const char *directory, const char *name)
{
	sprintf(out, "%s/%s", directory, name);
}

/* ---- join mode's stand-ins (the head comment says why) ---- */

static bool join_mode;

static void stand_in_memory_stage(void)
{
	function_81780(1);
	printf("%sjoin stand-in: the memory stage function_81780(1), %ld connections with the game's own clients\n",
		who, g_4d87d0);
}

/* the streams' message types: network_stream_allocate 0x82150 stores the
   address of g_528000.collection in each stream it hands out (active).
   Each frame of join mode looks at the active streams; the most active at
   once and the frames that found one naming anything else (the first is
   printed) go to one check at the end of the join */
static long streams_active_most;
static long streams_other_frames;

static void look_at_streams(void)
{
	long active = 0, other = 0;
	for (long i = 0; i < g_4d87d0; i++)
	{
		s_network_stream_header *stream = network_stream_get(i);
		if (!stream->active)
			continue;
		active++;
		if (stream->unknown0c != &g_528000.collection)
		{
			if (!other && !streams_other_frames)
				printf("%sstream %ld names the message types at %p, not g_528000.collection at %p\n",
					who, i, stream->unknown0c, (void *)&g_528000.collection);
			other++;
		}
	}
	if (active > streams_active_most)
		streams_active_most = active;
	if (other)
		streams_other_frames++;
}

static void check_streams(void)
{
	printf("%sthe join's streams: %ld active at most; %ld frame(s) found one naming other message types\n", who,
		streams_active_most, streams_other_frames);
	check(streams_active_most > 0 && streams_other_frames == 0,
		"each stream network_stream_allocate 0x82150 hands out in the join names the message types g_528000.collection by its address");
}

static void start_up(void)
{
	function_12b400();
	XMountSecondaryUtilityDrive();
	_control87(0x9001f, 0xfffff);
	function_120a90();
	function_123b30();
	for (int i = 0; i < 24; i++)
		g_440dd8[i].field_0();
	check(g_transport_globals.initialized && g_transport_globals.started,
		"the transport's start-up (function_8d690 0x8d690, function_8d840 0x8d840) starts the native networking");
	check(g_4d8ba0 && g_510560 != NULL, "the network's start-up (function_8d9f0 0x8d9f0) completes, with its link");
	if (join_mode)
	{
		stand_in_memory_stage();
		check(g_4d87d0 == 15 && g_4d87f8 != NULL,
			"the memory stage (function_81780 0x81780, stage 1) makes 15 link connections and the network heap");
	}
}

static void frame(void)
{
	if (join_mode)
		look_at_streams();
	if (g_4d8ba0)
	{
		g_510548 = true;
		g_51054c = GetTickCount();
		network_link_receive(g_510560);
		g_510548 = false;
		g_51054c = GetTickCount();
	}
	function_8df50();
	function_680f0();
	function_59940();
	function_8dfc0();
}

/* frames, about 60 a second, for milliseconds */
static void frames(unsigned int milliseconds)
{
	unsigned int start = port_link_test_milliseconds();
	while (port_link_test_milliseconds() - start < milliseconds)
	{
		frame();
		port_link_test_sleep(16);
	}
}

static int host(const char *directory)
{
	char file[1024];
	static test_summary summary;
	who = join_mode ? "(host, join) " : "(host) ";
	start_up();
	frames(100);
	check(network_session_manager_host_online(), "network_session_manager_host_online 0x591f0 hosts a session");
	bool ready = false;
	for (int i = 0; i < 120 && !ready; i++)
	{
		frame();
		port_link_test_sleep(16);
		memset(&summary, 0, sizeof(summary));
		ready = network_session_manager_get_hosted_session(NULL) &&
			function_64d70((s_session_browser_summary *)&summary);
	}
	check(ready, "the session is hosted (0x59840) and has a summary (function_64d70 0x64d70)");
	if (!ready)
		return 1;
	check(summary.version == 2 && summary.kind == 0 && summary.type == 1,
		"the summary: version 2, offered (kind 0), a networked session (type 1)");
	path(file, directory, "summary.bin");
	check(port_link_test_write(file, &summary, summary_size) == 0, "the summary is handed to the client");
	printf("host: hosting; the summary's player count is %d\n", summary.player_count);
	/* answer queries (and in join mode take the client in) until the
	   client is done */
	path(file, directory, "done");
	char joining_file[1024];
	path(joining_file, directory, "joining");
	unsigned int start = port_link_test_milliseconds();
	unsigned int joining_at = 0, limit = 60000;
	int period = 16;
	char done[4];
	long most_members = 0, members_seen = 0;
	while (port_link_test_read(file, done, sizeof(done)) < 0 && port_link_test_milliseconds() - start < limit)
	{
		frame();
		if (join_mode && !joining_at && port_link_test_read(joining_file, done, sizeof(done)) >= 0)
		{
			joining_at = port_link_test_milliseconds();
			period = join_frame_ms();
			limit += 30u * (unsigned)period;
			if (period != 16)
				printf("host: the client's join started; a frame every %d ms from now\n", period);
		}
		port_link_test_sleep(period);
		c_class_58d20 *session = NULL;
		if (network_session_manager_get_hosted_session(&session) && session)
		{
			if (session->member_count > most_members)
				most_members = session->member_count;
			if (joining_at && session->member_count != members_seen)
				printf("host: %ld member(s) in the session %u ms into the client's join\n", session->member_count,
					port_link_test_milliseconds() - joining_at);
			members_seen = session->member_count;
		}
	}
	check(port_link_test_read(file, done, sizeof(done)) >= 0, "the client finishes within 60 s (and its join's frames)");
	check(network_session_manager_get_hosted_session(NULL), "the session is still hosted at the end");
	if (join_mode)
	{
		check(most_members == 2, "the client joined: the hosted session had two members");
		check_streams();
	}
	return 0;
}

/* the client's three sessions as a join sees them: the state, and in the
   joining state (1) its data (s_session_state_joining_data in
   src/unknown_059ad0.cpp, at value7420): the join's start at +0x1e8, the
   time the channel to the host connected at +0x1ec (0 until then) and the
   join requests sent at +0x1f0; and whether the host's membership came
   (value4c and update_count set, function_617c0 0x617c0) */
struct join_view
{
	long state, connected_after, requests, members;
	bool membership;
};

static void join_look(join_view *view)
{
	for (int i = 0; i < 3; i++)
	{
		c_class_58d20 *session = g_510574 + i;
		const byte *data = (const byte *)&session->value7420;
		view[i].state = session->state;
		view[i].connected_after = 0;
		view[i].requests = 0;
		if (session->state == 1)
		{
			long began = *(const long *)(data + 0x1e8), connected = *(const long *)(data + 0x1ec);
			view[i].connected_after = connected ? connected - began : 0;
			view[i].requests = *(const long *)(data + 0x1f0);
		}
		view[i].members = session->member_count;
		view[i].membership = session->value4c != NONE && session->update_count != NONE;
	}
}

/* joins the session at the index of the list as the network squad
   browser does, and checks the client ends up in the host's session */
static void join(long index, const test_summary *hosted, const char *directory)
{
	s_session_state_joining_view *joining = (s_session_state_joining_view *)&g_527330.state_joining;
	char file[1024];
	int period = join_frame_ms();
	path(file, directory, "joining");
	port_link_test_write(file, "join", 4);
	function_199c47(index);
	check(joining->unknown68, "the join starts (function_199c47 0x199c47, network_session_manager_join_description)");
	unsigned int start = port_link_test_milliseconds();
	unsigned int limit = 10000u > 30u * (unsigned)period ? 10000u : 30u * (unsigned)period;
	join_view last[3], now[3];
	join_look(last);
	int frames_made = 0;
	if (period != 16)
		printf("client: joining with a frame every %d ms\n", period);
	while (joining->unknown104 == 0 && port_link_test_milliseconds() - start < limit)
	{
		frame();
		frames_made++;
		join_look(now);
		for (int i = 0; i < 3; i++)
		{
			if (memcmp(&now[i], &last[i], sizeof(now[i])) != 0)
				printf("client: frame %d, %u ms into the join: session %d state %ld, channel connected %ld ms after the "
					"join began, %ld join request(s), %ld member(s), membership %s\n", frames_made,
					port_link_test_milliseconds() - start, i, now[i].state, now[i].connected_after, now[i].requests,
					now[i].members, now[i].membership ? "here" : "not yet");
			last[i] = now[i];
		}
		port_link_test_sleep(period);
	}
	long result = joining->unknown104;
	printf("client: the join ended with %ld after %u ms (%d frames)\n", result, port_link_test_milliseconds() - start,
		frames_made);
	check(result == 2, "the join succeeds (the joining state's update 0x6fd10 swaps the joined session in: 2)");
	c_class_58d20 *session = (c_class_58d20 *)g_527330.session_a;
	check(session->state == 3 && memcmp(&session->unknown1c, &hosted->id, sizeof(hosted->id)) == 0,
		"the client's session is the host's (its id) and live (state 3)");
	check(session->member_count == 2 && session->current_member == 1, "with two members, the client the second");
	frames(2000);
	check(session->state == 3 && session->member_count == 2, "and it stays so for 2 s (the link connection holds)");
	check_streams();
}

static int client(const char *directory, bool alone)
{
	char file[1024];
	static test_summary hosted;
	who = alone ? "(client, alone) " : join_mode ? "(client, join) " : "(client) ";
	start_up();
	path(file, directory, "summary.bin");
	int got = -1;
	unsigned int start = port_link_test_milliseconds();
	while (!alone && (got = port_link_test_read(file, &hosted, summary_size)) < 0 &&
		port_link_test_milliseconds() - start < 30000)
		frames(100);
	check(alone || got == summary_size, "the host's summary arrives within 30 s");
	function_1a474c(1);
	function_199b33(false);
	check(g_4d8eb4.active, "the system link list starts (function_199b33 0x199b33, function_b2e30 0xb2e30)");
	long index = NONE;
	start = port_link_test_milliseconds();
	unsigned int limit = alone ? 4000 : 10000;
	while (index == NONE && port_link_test_milliseconds() - start < limit)
	{
		frame();
		port_link_test_sleep(16);
		index = function_199b6a(NONE);
	}
	unsigned int took = port_link_test_milliseconds() - start;
	if (alone)
	{
		check(index == NONE, "with no host in reach, the list stays empty for 4 s (two queries and more)");
		check(g_4d8eb4.unknown01[0] == 0, "and nothing changed it");
	}
	else
	{
		check(index != NONE, "the host's session is in the list within 10 s (function_199b6a 0x199b6a)");
		if (index != NONE)
		{
			printf("client: found the session at index %ld after %u ms\n", index, took);
			byte *description = function_199bbf(index);
			check(description != NULL, "its description is offered (function_199bbf 0x199bbf)");
			if (description)
			{
				check(memcmp(description, &hosted, summary_size) == 0,
					"the description is the host's summary, all 0x714 bytes");
				test_summary found;
				memset(&found, 0, sizeof(found));
				memcpy(&found, description, summary_size);
				check(memcmp(&found.id, &hosted.id, sizeof(found.id)) == 0 && found.version == 2 &&
					found.type == 1, "with the host's session id, version 2 and type 1");
			}
			s_0b35e0_entry *entry = session_search_results_get(index);
			check(entry && entry->used && entry->reply_received,
				"the entry is in use and marked answered (function_0b2fc0 0xb2fc0)");
			check(function_199b6a(index) == NONE, "and it is the only session in the list");
			/* the host answers every query (every 1.5 s, function_b2ea0), and
			   an entry not heard from for 2 s is dropped: it must stay */
			frames(3500);
			check(function_199b6a(NONE) == index, "the session is still listed 3.5 s later (the host keeps answering)");
			if (join_mode)
				join(index, &hosted, directory);
		}
	}
	function_199b45();
	check(!g_4d8eb4.active, "the system link list stops (function_199b45 0x199b45)");
	if (!alone)
	{
		path(file, directory, "done");
		check(port_link_test_write(file, "done", 4) == 0, "the client tells the host it is done");
	}
	return 0;
}

extern "C" int __cdecl system_link_test_main(int argc, char **argv) __asm__("main");

extern "C" int __cdecl system_link_test_main(int argc, char **argv)
{
	const char *usage = "usage: system_link_test host DIR [join], or system_link_test client DIR [alone|join]\n";
	if (argc < 3)
	{
		printf("%s", usage);
		return 2;
	}
	bool as_host = strcmp(argv[1], "host") == 0;
	const char *option = argc > 3 ? argv[3] : "";
	bool alone = !as_host && strcmp(option, "alone") == 0;
	join_mode = strcmp(option, "join") == 0;
	if ((!as_host && strcmp(argv[1], "client") != 0) || (*option && !alone && !join_mode))
	{
		printf("%s", usage);
		return 2;
	}
	if (as_host)
		host(argv[2]);
	else
		client(argv[2], alone);
	printf("%s%d of %d checks pass\n", who, checks - failures, checks);
	fflush(NULL);
	if (join_mode)
		port_link_test_exit(failures != 0);
	return failures != 0;
}

#endif
