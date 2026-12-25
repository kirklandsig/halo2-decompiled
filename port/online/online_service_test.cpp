/* port: the online service past start-up, checked through the game's own
   code. One copy of the whole game (port/link.py --online-native, the
   switch on) starts up with a host address, so its link is up and its
   transport starts natively; then it makes every sign-in, presence and
   service call it makes after start-up, the way its screens and its frame
   make them, and the test checks that each answer sends the game down its
   offline path cleanly: nobody is signed in, no online task is left in
   the task pool, the transport stays up, and the game's own results are
   the ones it gives when the service cannot be reached.

   The offline stand-ins record each online service call they answer
   (online_offline.cpp's PORT_CALLED; online_service_calls.h names them),
   so each step also checks which calls the game made: an unexpected call,
   or one missing, fails the step. Every check names the game function
   that reads the answer.

   The start-up and the frame are the system link test's
   (system_link_test.cpp): physical memory (physical_memory_reserve_game_range), the async
   worker (async_queue_start), the game state (game_state_allocate_storage), then the
   subsystem table g_game_subsystem_callback_table's first 24 entries (the transport, the
   network, ..., the simulation world); a frame is the network part of
   main_loop_run_frame 0x12b450, whose network update (network_update_services 0x8df50)
   runs the online tasks' update (online_tasks_update 0x6b4a0) every frame.

   Usage (online_service_test.py runs it): online_service_test. It prints
   each step's record and one line per failed check, and ends 0 when all
   pass. The settings (PORT_ONLINE_ADDRESS, PORT_ONLINE_PORT_BASE,
   HALO2_PORT_ROOT) come from the script. */

#ifdef PORT_ONLINE_NATIVE

#include "base_definitions.h"
#include "globals.h"
#include "game_subsystem_callbacks.h"
#include "online_tasks.h"
#include "online_message_entries.h"
#include "window_channels.h"
#include <xtl.h>
#include <xonline.h>
#include <float.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "online_service_calls.h"

class c_packet_link;

/* the game's functions, declared as their files define them */
void physical_memory_reserve_game_range(void);
void async_queue_start(void);
void game_state_allocate_storage(void);
void network_link_receive(c_packet_link *link);
void network_update_services(void);
void simulation_update(void);
void network_session_manager_update(void);
void network_send_frame_updates(void);
extern c_packet_link *g_network_packet_transport;
extern bool g_network_subsystems_running;

long online_logon_add_user(long controller, XONLINE_USER *user);
long __stdcall online_logon_remove_user(long controller);
bool online_get_logon_status(long *status);
bool online_is_logged_on();
DWORD online_get_users(XONLINE_USER *users);
void online_get_logon_users(XONLINE_USER *users);
bool online_get_accepted_game_invite(XONLINE_ACCEPTED_GAMEINVITE *invite);
void online_get_title_name(DWORD title_id, WCHAR *name, long name_length);
bool online_title_is_this_title(DWORD title_id);
dword online_presence_get_flags(DWORD state, DWORD title_id);
dword online_friend_state_get_flags(DWORD state, DWORD title_id);
long online_get_nat_type(void);
bool online_notification_receive(long controller, s_channel_message *result);
void online_set_notification_state(const XNKID *session_id, DWORD user_index, BYTE *state_data, DWORD state_flags);
void online_presence_clear(XONLINE_USER *users);
long online_presence_task_new(DWORD controller_index);
long online_friends_startup(void);
long online_friends_enumerate(DWORD controller_index);
void __stdcall online_messages_enumerate(DWORD controller_index, s_online_message_entry *entries, long *count);
void online_mutelist_startup(long controller_index);
void online_feedback_send(const XUID *xuid, DWORD controller_index, long kind);
long online_offering_check_new_content(void);
long online_stats_read(word count, XONLINE_STAT_SPEC *specs);
bool online_round_create_id(unsigned __int64 *created_id);
long online_result_query_start(void);
bool online_storage_build_server_path(long kind, struct _XUID owner, wchar_t const *filename, wchar_t *arg_d4faef, dword *path_size);
long online_storage_download_to_memory(long kind, long controller, struct _XUID owner, wchar_t const *filename, byte *buffer, dword size, long *task_out);
void online_connect_to_service_20(void);
void online_tasks_update(void);

extern "C" {
void __attribute__((cdecl)) port_link_test_sleep(int milliseconds);
unsigned int __attribute__((cdecl)) port_link_test_milliseconds(void);
}

static int failures;
static int checks;

static void check(bool ok, const char *what)
{
	checks++;
	if (!ok)
	{
		failures++;
		printf("FAIL: %s\n", what);
	}
}

/* ---- the record ---- */

struct expected_call
{
	const void *function;
	unsigned long count;
};

/* prints the record since the last step, checks that it holds exactly the
   calls expected (each with its count), and empties it */
static void check_record(const char *step, const expected_call *expected, int expected_count)
{
	const void *functions[128];
	unsigned long counts[128];
	int count = port_online_offline_calls(functions, counts, 128, 1);
	printf("%s: ", step);
	if (count == 0)
		printf("no online service call");
	for (int i = 0; i < count && i < 128; i++)
	{
		const char *name = port_online_service_call_name(functions[i]);
		printf("%s%s x%lu", i ? ", " : "", name ? name : "(not an online service stand-in)", counts[i]);
	}
	printf("\n");
	bool same = count == expected_count;
	for (int i = 0; same && i < expected_count; i++)
	{
		bool found = false;
		for (int j = 0; j < count && j < 128; j++)
			found = found || (functions[j] == expected[i].function && counts[j] == expected[i].count);
		same = found;
	}
	char what[256];
	sprintf(what, "%s: the online service calls are the ones expected", step);
	check(same, what);
}

#define CALL(function, count) { (const void *)&function, count }
#define NO_CALLS(step) check_record(step, NULL, 0)

/* ---- the game's state ---- */

/* the online tasks in use (the task pool g_online_tasks, online_tasks.cpp) */
static long tasks_in_use(void)
{
	return g_online_tasks ? g_online_tasks->actual_count : -1;
}

/* nobody is signed in and no task is left: the state every step must
   leave */
static void check_offline(const char *step)
{
	char what[256];
	long status = -1;
	bool valid = online_get_logon_status(&status);
	sprintf(what, "%s: no sign-in task (g_online_logon_task_index NONE; online_get_logon_status 0x6c7c0 "
		"false with status 10), signed out (online_is_logged_on 0x6c7e0)", step);
	check(g_online_logon_task_index == NONE && !valid && status == 10 && !online_is_logged_on(), what);
	sprintf(what, "%s: no online task in use (the task pool g_online_tasks)", step);
	check(tasks_in_use() == 0, what);
	sprintf(what, "%s: the transport is still up", step);
	check(g_transport_globals.initialized && g_transport_globals.started, what);
}

/* ---- start-up and frames ---- */

static void start_up(void)
{
	physical_memory_reserve_game_range();
	XMountSecondaryUtilityDrive();
	_control87(0x9001f, 0xfffff);
	async_queue_start();
	game_state_allocate_storage();
	for (int i = 0; i < 24; i++)
		g_game_subsystem_callback_table[i].initialize();
}

static void frame(void)
{
	if (g_network_subsystems_running)
	{
		g_network_time_is_fixed = true;
		g_network_time_fixed_value = GetTickCount();
		network_link_receive(g_network_packet_transport);
		g_network_time_is_fixed = false;
		g_network_time_fixed_value = GetTickCount();
	}
	network_update_services();
	simulation_update();
	network_session_manager_update();
	network_send_frame_updates();
}

static void frames(unsigned int milliseconds)
{
	unsigned int start = port_link_test_milliseconds();
	while (port_link_test_milliseconds() - start < milliseconds)
	{
		frame();
		port_link_test_sleep(16);
	}
}

/* ---- the steps ---- */

static void sign_in(void)
{
	/* the slot profile's sign_in_live 0x24b824 passes its controller and
	   its user record (a local account: no id yet), and on NONE runs
	   sign_in_failed 0x24ba33. sign_in_live itself is not called here: it
	   stops and restarts the voice engine, which reads the game state
	   (g_current_game_options) that this start-up leaves out. */
	XONLINE_USER user;
	memset(&user, 0, sizeof(user));
	strcpy(user.szGamertag, "Player");
	long task = online_logon_add_user(0, &user);
	check(task == NONE, "sign-in: online_logon_add_user 0x6c8b0 returns NONE (XOnlineLogon fails), so sign_in_live "
		"0x24b824 runs sign_in_failed 0x24ba33");
	expected_call logon[] = { CALL(XOnlineLogon, 1) };
	check_record("sign-in", logon, 1);
	check_offline("sign-in");

	/* again, as a player who presses the button again: nothing piles up */
	for (int i = 0; i < 3; i++)
		check(online_logon_add_user(i, &user) == NONE, "sign-in again (controllers 0 to 2): NONE each time");
	expected_call logon3[] = { CALL(XOnlineLogon, 3) };
	check_record("sign-in again", logon3, 1);
	check_offline("sign-in again");

	/* sign-out (online_logon_remove_user 0x6cc10, from the slot profile's sign_out
	   0x24b779) needs a sign-in task: none, so no call */
	check(online_logon_remove_user(0) == NONE, "sign-out: online_logon_remove_user 0x6cc10 returns NONE without a sign-in task");
	NO_CALLS("sign-out");
	check_offline("sign-out");
}

static void accounts(void)
{
	/* the gamertag select screen (0x24ae45) lists the machine's accounts */
	XONLINE_USER users[16];
	memset(users, 0xab, sizeof(users));
	check(online_get_users(users) == 0, "accounts: online_get_users 0x6c800 finds none (XOnlineGetUsers: S_OK, 0)");
	check(users[0].hr == (HRESULT)0xabababab, "accounts: and nothing is written to the screen's array");
	expected_call get_users[] = { CALL(XOnlineGetUsers, 1) };
	check_record("accounts", get_users, 1);

	/* the signed-in users, as the screens read them */
	XONLINE_USER logon_users[XONLINE_MAX_LOGON_USERS];
	memset(logon_users, 0xab, sizeof(logon_users));
	online_get_logon_users(logon_users);
	bool cleared = true;
	for (unsigned i = 0; i < sizeof(logon_users); i++)
		cleared = cleared && ((const BYTE *)logon_users)[i] == 0;
	check(cleared, "signed-in users: online_get_logon_users 0x6ced0 leaves all four cleared (XOnlineGetLogonUsers: NULL)");
	expected_call get_logon_users[] = { CALL(XOnlineGetLogonUsers, 1) };
	check_record("signed-in users", get_logon_users, 1);

	/* an invitation accepted outside the game (the start prompt screen,
	   handle_start 0x22f3b5) */
	XONLINE_ACCEPTED_GAMEINVITE invite;
	memset(&invite, 0, sizeof(invite));
	check(!online_get_accepted_game_invite(&invite),
		"accepted invitation: online_get_accepted_game_invite 0x6d210 finds none (XOnlineFriendsGetAcceptedGameInvite fails)");
	expected_call accepted[] = { CALL(XOnlineFriendsGetAcceptedGameInvite, 1) };
	check_record("accepted invitation", accepted, 1);
	check_offline("accounts");
}

static void presence(void)
{
	/* a game's name, as the friends and messages screens show it */
	WCHAR name[32];
	memset(name, 0x55, sizeof(name));
	online_get_title_name(0x4d530064, name, 32);
	check(name[0] == L'?' && name[1] == 0, "title name: online_get_title_name 0x6b590 shows \"?\" (XOnlineFriendsGetTitleName fails)");
	expected_call title_name[] = { CALL(XOnlineFriendsGetTitleName, 1) };
	check_record("title name", title_name, 1);

	/* whether a friend's, a presence record's or a message's game is this
	   one: never, offline */
	check(!online_title_is_this_title(0x4d530064), "this game: online_title_is_this_title 0x8c540 says no");
	DWORD invite_state = XONLINE_PRESENCE_FLAG_ONLINE | XONLINE_PRESENCE_FLAG_RECEIVEDINVITE;
	check(online_presence_get_flags(invite_state, 0x4d530064) == 0x81,
		"presence flags: online_presence_get_flags 0x8c280 gives online and invited (0x81), not to this game (0x40)");
	DWORD friend_state = XONLINE_FRIENDSTATE_FLAG_ONLINE | XONLINE_FRIENDSTATE_FLAG_RECEIVEDINVITE;
	check(online_friend_state_get_flags(friend_state, 0x4d530064) == 0x81,
		"friend flags: online_friend_state_get_flags 0x8cf00 gives online and invited (0x81), not to this game (0x40)");
	expected_call same_title[] = { CALL(XOnlineTitleIdIsSameTitle, 3) };
	check_record("this game", same_title, 1);

	/* the calls behind the sign-in test: none is made */
	BYTE state_data[4] = { 0, 0, 0, 0 };
	online_set_notification_state(NULL, 0, state_data, 1);
	XONLINE_USER users[XONLINE_MAX_LOGON_USERS];
	memset(users, 0, sizeof(users));
	online_presence_clear(users);
	check(online_presence_task_new(0) == NONE, "presence: online_presence_task_new 0x8c320 starts no task");
	s_channel_message message;
	memset(&message, 0, sizeof(message));
	check(!online_notification_receive(0, &message), "notifications: online_notification_receive 0x6d080 finds none");
	NO_CALLS("presence (behind the sign-in test)");
	check_offline("presence");
}

static void services(void)
{
	check(online_get_nat_type() == 0, "address translation: online_get_nat_type 0x6b550 gives 0");
	online_connect_to_service_20();
	check(online_friends_startup() == NONE, "friends: online_friends_startup 0x8cc40 starts no task");
	check(online_friends_enumerate(0) == NONE, "friends: online_friends_enumerate 0x8cce0 starts no task");
	static s_online_message_entry entries[125];
	long count = 125;
	online_messages_enumerate(0, entries, &count);
	check(count == 0, "messages: online_messages_enumerate 0x8e750 gives none");
	online_mutelist_startup(0);
	XUID nobody;
	memset(&nobody, 0, sizeof(nobody));
	online_feedback_send(&nobody, 0, 1);
	check(online_offering_check_new_content() == NONE, "new content: online_offering_check_new_content 0x8d4d0 starts no task");
	XONLINE_STAT_SPEC spec;
	memset(&spec, 0, sizeof(spec));
	check(online_stats_read(1, &spec) == NONE, "statistics: online_stats_read 0x92220 starts no task");
	unsigned __int64 round = 0;
	check(!online_round_create_id(&round), "arbitration: online_round_create_id 0x73ae0 makes no round");
	check(online_result_query_start() == NONE, "server list: online_result_query_start 0xb37f0 starts no task");
	NO_CALLS("services (behind the sign-in test)");

	/* storage: the server path comes before the sign-in test */
	XUID owner;
	memset(&owner, 0, sizeof(owner));
	wchar_t path[0x100];
	dword path_size = 0x100;
	check(!online_storage_build_server_path(0, owner, L"file", path, &path_size),
		"storage: online_storage_build_server_path 0xb4120 has no server path (XOnlineStorageCreateServerPath fails)");
	byte buffer[16];
	long task = 0;
	check(online_storage_download_to_memory(0, 0, owner, L"file", buffer, sizeof(buffer), &task) == 1 && task == NONE,
		"storage: online_storage_download_to_memory 0xb4450 returns its error 1 and no task");
	expected_call storage[] = { CALL(XOnlineStorageCreateServerPath, 2) };
	check_record("storage", storage, 1);
	check_offline("services");
}

extern "C" int __cdecl online_service_test_main(int argc, char **argv) __asm__("main");

extern "C" int __cdecl online_service_test_main(int argc, char **argv)
{
	(void)argc; (void)argv;
	port_online_offline_calls(NULL, NULL, 0, 1);
	start_up();
	check(g_transport_globals.initialized && g_transport_globals.started,
		"start-up: the transport starts (transport_start_network_libraries 0x8d840: XOnlineStartup succeeds natively)");
	check(g_network_subsystems_running && g_network_packet_transport != NULL, "start-up: the network starts (network_create_subsystems 0x8d9f0), with its link");
	check(g_online_tasks != NULL && g_online_tasks->maximum_count > 0, "start-up: the online task pool exists (online_tasks_initialize)");
	NO_CALLS("start-up");
	check_offline("start-up");

	/* the frame: online_tasks_update updates the online tasks only with a sign-in task */
	frames(2000);
	NO_CALLS("frames, 2 s");
	sign_in();
	accounts();
	presence();
	services();
	frames(1000);
	NO_CALLS("frames, 1 s more");
	check_offline("the end");

	printf("%d of %d checks pass\n", checks - failures, checks);
	fflush(NULL);
	return failures != 0;
}

#endif
