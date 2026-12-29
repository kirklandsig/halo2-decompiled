/* port: copies of the game find each other on a network as two consoles do, and
   join. One hosts a session, the other opens the system link list, sends its
   question to everybody and lists the host's answer. Every step is the game's own
   code: this file only calls the game's functions in the game's order and reads
   what they leave. No map is loaded.

   Start at system_link_test_main. It runs host or client. In join mode the
   client's find_the_host calls join after it checks the host's entry in the list.

   Usage (system_link_test.py runs it and gives the settings):
     system_link_test host DIR [join]
     system_link_test client DIR [alone|join]
   The copies share DIR. Once the host has a session, it writes summary.bin
   there and waits up to 60 seconds for the client to write "done". When
   the host sees "joining", it adds 30 join frame intervals to the limit.
   The client waits for the summary, searches and checks what it finds
   against the summary. With "alone" it skips the wait and must find
   nothing because its broadcasts reach no host. Each copy prints a line
   for each check that fails and ends with 0 when all pass.

   The start-up is the game's (start_the_network in system_link_test_network.h)
   but for what finding does not need. That is the first steps of program_run
   0x12190 and program_initialize 0x12000, without the graphics device, the
   preferences and sound, and then the first 24 of the subsystems that
   game_start_subsystems 0x137c20 starts: the transport, the network with its link
   and its sessions, and the rest up to the simulation world, which the network's
   frame reads. A frame is the network part of the game's own
   (main_loop_run_frame 0x12b450).

   The host hosts as the game does for a system link game
   (network_session_manager_host_system_link 0x591f0). The client starts the list
   as the system link screen does (session_search_menu_open 0x199b33). Every 1.5 s
   the game then sends the question (system_link_search_update 0xb2ea0), the host
   answers it with its summary (network_message_answer_search 0x93fa0), and the
   client keeps the answer (system_link_search_store_reply 0xb2fc0).

   With "join" the client then joins the session it found, as the network squad
   browser does (session_search_menu_join 0x199c47). A join needs one thing that
   the game makes when it loads a map, and this test makes it alone: the link's
   connections, their message streams and the network's heap
   (network_memory_initialize 0x81780 with stage 1). The process then ends without
   the functions a program runs at its end, as the console never ran the game's:
   they would close the connection after the network is gone.
   PORT_ONLINE_TEST_JOIN_FRAME_MS makes the join's frames slow (join_frame_ms). */

#ifdef PORT_ONLINE_NATIVE

#include "system_link_test_network.h"
#include "session_search_results.h"
#include "network_session_records.h"
#include "party_and_match_sessions.h"
#include "system_link_test_streams.h"
#include "system_link_globals.h"
#include "test_checks.h"
#include <string.h>

class c_network_game_session;
struct s_session_description;

/* the game's functions, declared as their files define them */
bool network_session_manager_host_system_link(void);
bool network_session_manager_get_hosted_session(c_network_game_session **session);
bool __stdcall network_session_build_browser_summary(s_session_description *output);
void __stdcall user_interface_memory_pool_create(long stage);
void session_search_menu_open(bool flag);
void session_search_menu_close(void);
long session_search_menu_next(long start);
byte *session_search_menu_get_description(long index);
void session_search_menu_join(long index);
void __stdcall network_memory_initialize(long stage);
extern c_network_game_session *g_network_game_sessions;     /* the three sessions (network_session_initialize's) */

/* How many milliseconds a frame of the join takes on both copies, from the moment
   the client begins it (it writes "joining" in the shared folder):
   PORT_ONLINE_TEST_JOIN_FRAME_MS, as in a copy of the whole game that draws
   slowly. The session's own limits for a join, 8 s for the channel to the host
   and 8 s more for the membership (network_tuning_defaults.cpp), go by the clock
   and not by the frames */
static int join_frame_ms(void)
{
	int ms = port_link_test_setting_number("PORT_ONLINE_TEST_JOIN_FRAME_MS", FRAME_MS);
	return ms < 1 ? 1 : ms > 10000 ? 10000 : ms;
}

/* The host answers a search with the game's 0x714-byte s_session_description
   (network_session_description.h). The test writes, reads and compares those
   0x714 bytes. Its local test_summary has four extra bytes at the end, for a
   total of 0x718. Only the fields the test reads have names. */
const int summary_size = 0x714;
#pragma pack(push, 1)
struct test_summary
{
	short version;
	short unlisted;        /* 0: the game's list shows the session */
	byte unknown04[0x10 - 0x4];
	short network_type;    /* an e_network_session_type */
	byte unknown12[0x58 - 0x12];
	s_session_id id;
	byte unknown60[0xbc - 0x60];
	short player_count;
	byte unknownbe[0x718 - 0xbe];
};
#pragma pack(pop)
typedef char test_summary_size[sizeof(test_summary) == 0x718 ? 1 : -1];
typedef char test_summary_count[offsetof(test_summary, player_count) == 0xbc ? 1 : -1];

enum { LINK_TEST_PATH_SIZE = 1024 };

/* Builds the path to a shared file. The directory, slash, name and
   terminating zero must fit in the caller's 1,024-byte buffer. */
static void path(char *out, const char *directory, const char *name)
{
	sprintf(out, "%s/%s", directory, name);
}

static bool join_mode;

/* what a join needs and a map's load makes in the game (the head comment) */
static void stand_in_memory_stage(void)
{
	network_memory_initialize(1);
	printf("%sjoin stand-in: the memory stage network_memory_initialize(1), %ld connections with the game's own clients\n",
		who, g_link_connection_capacity);
}

static void start_up(void)
{
	start_the_network();
	check(g_transport_globals.initialized && g_transport_globals.started,
		"the transport's start-up (transport_layer_create 0x8d690, transport_start_network_libraries 0x8d840) starts the native networking");
	check(g_network_subsystems_running && g_network_packet_transport != NULL, "the network's start-up (network_create_subsystems 0x8d9f0) completes, with its link");
	if (join_mode)
	{
		stand_in_memory_stage();
		check(g_link_connection_capacity == 15 && g_network_heap.allocator != NULL,
			"the memory stage (network_memory_initialize 0x81780, stage 1) makes 15 link connections and the network heap");
	}
}

static void frame(void)
{
	if (join_mode)
		look_at_streams();
	network_frame();
}

static void frames(unsigned int milliseconds) { network_frames(milliseconds, frame); }

/* the copy that hosts, to its end */
static void host(const char *directory)
{
	char file[LINK_TEST_PATH_SIZE];
	static test_summary summary;
	who = join_mode ? "(host, join) " : "(host) ";
	start_up();
	frames(100);
	check(network_session_manager_host_system_link(), "network_session_manager_host_system_link 0x591f0 hosts a session");

	/* the session, within 120 frames, and its summary for the client */
	bool ready = false;
	for (int i = 0; i < 120 && !ready; i++)
	{
		frame();
		port_link_test_sleep(FRAME_MS);
		memset(&summary, 0, sizeof(summary));
		ready = network_session_manager_get_hosted_session(NULL) &&
			network_session_build_browser_summary((s_session_description *)&summary);
	}
	check(ready, "the session is hosted (0x59840) and has a summary (network_session_build_browser_summary 0x64d70)");
	if (!ready)
		return;
	check(summary.version == k_session_description_version && summary.unlisted == 0 && summary.network_type == _network_session_type_system_link,
		"the summary: version 2, listed, a networked session (type 1)");
	path(file, directory, "summary.bin");
	check(port_link_test_write(file, &summary, summary_size) == 0, "the summary is handed to the client");
	printf("host: hosting; the summary's player count is %d\n", summary.player_count);

	/* it answers the client, and with "join" takes it in, until the client is done */
	path(file, directory, "done");
	char joining_file[LINK_TEST_PATH_SIZE];
	path(joining_file, directory, "joining");
	unsigned int start = port_link_test_milliseconds();
	unsigned int joining_at = 0, limit = 60000;
	int period = FRAME_MS;
	char done[4];
	long most_members = 0, members_seen = 0;
	while (port_link_test_read(file, done, sizeof(done)) < 0 && port_link_test_milliseconds() - start < limit)
	{
		frame();
		if (join_mode && !joining_at && port_link_test_read(joining_file, done, sizeof(done)) >= 0)
		{
			joining_at = port_link_test_milliseconds();
			period = join_frame_ms();
			limit += 30u * (unsigned)period;	/* give the host 30 more frame intervals for the join */
			if (period != FRAME_MS)
				printf("host: the client's join started; a frame every %d ms from now\n", period);
		}
		port_link_test_sleep(period);
		c_network_game_session *session = NULL;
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
}

/* how far one of the client's three sessions is with a join */
struct join_view
{
	long state;		/* an e_network_session_state */
	long connected_after;	/* milliseconds from the join's begin to the channel to the host, or 0 */
	long requests;		/* the join requests sent */
	long members;
	long membership;	/* 1: the host's list of the members and its settings have come.
				   network_session_update_joining (0x617c0) requires both before
				   it establishes the session. */
};
/* join compares two of these byte by byte, so there must be no gap between the fields */
typedef char join_view_has_no_gap[__has_unique_object_representations(join_view) ? 1 : -1];

static void join_look(join_view *view)
{
	for (int i = 0; i < 3; i++)
	{
		c_network_game_session *session = g_network_game_sessions + i;
		view[i].state = session->state;
		view[i].connected_after = 0;
		view[i].requests = 0;
		if (session->state == _network_session_state_joining)
		{
			long began = session->joining.start_time, connected = session->joining.channel_connected_time;
			view[i].connected_after = connected ? connected - began : 0;
			view[i].requests = session->joining.request_count;
		}
		view[i].members = session->member_count;
		view[i].membership = session->membership_version != NONE && session->parameters_version != NONE;
	}
}

/* joins the session at that place of the list, says how far the join is with each
   change, and checks that the client ends up in the host's session */
static void join(long index, const test_summary *hosted, const char *directory)
{
	s_session_state_joining_view *joining = (s_session_state_joining_view *)&g_session_lifecycle_state.state_joining;
	char file[LINK_TEST_PATH_SIZE];
	int period = join_frame_ms();
	path(file, directory, "joining");
	check(port_link_test_write(file, "join", 4) == 0, "the client tells the host that its join begins");
	session_search_menu_join(index);
	check(joining->has_target_parameters, "the join starts (session_search_menu_join 0x199c47, network_session_manager_join_description)");
	unsigned int start = port_link_test_milliseconds();
	/* Allow ten seconds or 30 frame intervals, whichever is longer.
	   Stop as soon as the join has a result. */
	unsigned int limit = 10000u > 30u * (unsigned)period ? 10000u : 30u * (unsigned)period;
	join_view last[3], now[3];
	join_look(last);
	int frames_made = 0;
	if (period != FRAME_MS)
		printf("client: joining with a frame every %d ms\n", period);
	while (joining->join_result == _session_join_result_pending && port_link_test_milliseconds() - start < limit)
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
	long result = joining->join_result;
	printf("client: the join ended with %ld after %u ms (%d frames)\n", result, port_link_test_milliseconds() - start,
		frames_made);
	check(result == _session_join_result_joined, "the join succeeds (the joining state's update 0x6fd10 swaps the joined session in: 2)");
	c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.party_session;
	check(session->state == _network_session_state_established && memcmp(&session->session_id_low, &hosted->id, sizeof(hosted->id)) == 0,
		"the client's session is the host's (its id) and live (state 3)");
	check(session->member_count == 2 && session->local_member_index == 1, "with two members, the client the second");
	frames(2000);
	check(session->state == _network_session_state_established && session->member_count == 2, "and it stays so for 2 s (the link connection holds)");
	check_streams();
}

/* Runs frames until the host's summary is in the shared folder, for up to 30 s, and
   reads it into hosted. The summary says what the client is to find. */
static void read_the_summary(const char *directory, test_summary *hosted)
{
	char file[LINK_TEST_PATH_SIZE];
	path(file, directory, "summary.bin");
	int got = -1;
	unsigned int start = port_link_test_milliseconds();
	while ((got = port_link_test_read(file, hosted, summary_size)) < 0 && port_link_test_milliseconds() - start < 30000)
		frames(100);
	check(got == summary_size, "the host's summary arrives within 30 s");
}

/* Opens the system link list and returns the index of its first session, or NONE if
   none comes within limit milliseconds. The list stays open: client closes it. */
static long search(unsigned int limit)
{
	user_interface_memory_pool_create(1);
	session_search_menu_open(false);
	check(g_network_link_globals.system_link.active, "the system link list starts (session_search_menu_open 0x199b33, system_link_search_start 0xb2e30)");
	long index = NONE;
	unsigned int start = port_link_test_milliseconds();
	while (index == NONE && port_link_test_milliseconds() - start < limit)
	{
		frame();
		port_link_test_sleep(FRAME_MS);
		index = session_search_menu_next(NONE);
	}
	if (index != NONE)
		printf("client: found the session at index %ld after %u ms\n", index, port_link_test_milliseconds() - start);
	return index;
}

/* Checks that the listed session is the host's, is the only one and stays. */
static void check_the_session(long index, const test_summary *hosted)
{
	byte *description = session_search_menu_get_description(index);
	check(description != NULL, "its description is offered (session_search_menu_get_description 0x199bbf)");
	if (description)
	{
		check(memcmp(description, hosted, summary_size) == 0,
			"the description is the host's summary, all 0x714 bytes");
		test_summary found;
		memset(&found, 0, sizeof(found));
		memcpy(&found, description, summary_size);
		check(memcmp(&found.id, &hosted->id, sizeof(found.id)) == 0 && found.version == k_session_description_version &&
			found.network_type == _network_session_type_system_link, "with the host's session id, version 2 and type 1");
	}
	s_session_search_result *entry = session_search_results_get(index);
	check(entry && entry->used && entry->reply_received,
		"the entry is in use and marked answered (system_link_search_store_reply 0xb2fc0)");
	check(session_search_menu_next(index) == NONE, "and it is the only session in the list");
	/* the game drops a session it has not heard from for 2 s, so the host
	   must go on answering for this one to stay */
	frames(3500);
	check(session_search_menu_next(NONE) == index, "the session is still listed 3.5 s later (the host keeps answering)");
}

/* Finds the session of the client's host and, in join mode, joins it. */
static void find_the_host(const char *directory)
{
	static test_summary hosted;
	read_the_summary(directory, &hosted);
	long index = search(10000);
	check(index != NONE, "the host's session is in the list within 10 s (session_search_menu_next 0x199b6a)");
	if (index == NONE)
		return;
	check_the_session(index, &hosted);
	/* as the menu does (c_squad_browser_list::handle_item): a session is joined only while it offers its description */
	if (join_mode && session_search_menu_get_description(index))
		join(index, &hosted, directory);
	else if (join_mode)
		check(false, "its description is still offered as the join begins");
}

/* Checks that a client with no host in reach finds nothing. */
static void find_nobody(void)
{
	check(search(4000) == NONE, "with no host in reach, the list stays empty for 4 s (two queries and more)");
	check(g_network_link_globals.system_link.has_list_changed == false, "and nothing changed it");
}

/* the copy that searches, to its end */
static void client(const char *directory, bool alone)
{
	who = alone ? "(client, alone) " : join_mode ? "(client, join) " : "(client) ";
	start_up();
	if (alone)
		find_nobody();
	else
		find_the_host(directory);
	session_search_menu_close();
	check(!g_network_link_globals.system_link.active, "the system link list stops (session_search_menu_close 0x199b45)");
	if (!alone)
	{
		char file[LINK_TEST_PATH_SIZE];
		path(file, directory, "done");
		check(port_link_test_write(file, "done", 4) == 0, "the client tells the host it is done");
	}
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
