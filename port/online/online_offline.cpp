/* port: offline stand-ins for the console's networking, online service and
   voice libraries (declared in port/platform/xtl_net.h, xonline.h and
   xhv.h). Each function answers as the note beside its declaration says,
   so that the game carries on with no network, no sign-in and no headset:
   the link is down, so the transport, sign-in and every task never start;
   the few calls the game makes regardless get the answer its callers
   expect.

   Start with XNetGetEthernetLinkStatus to see why the transport stays
   off. XNetRandom shows what still runs offline. The online service
   section explains which tasks the game can start and how the tests
   find out which calls it makes.

   Each library function here is one the game's compiled objects need and
   the image lacks, with the calling convention the game calls it with
   (__stdcall on x86: the callers push the arguments and never take them back), so
   each has the same decorated name as the game's reference. Built as a
   game file is built (port/probe.py's command uses clang with Microsoft's
   layout and defaults to __fastcall on x86). ARM has one calling convention. It uses only
   the host's C library (the clock, for the random seed) and opens no host
   socket: the port starts offline. online_offline_test.cpp checks the
   answers; build_test.py builds and runs it. online_service_test.cpp
   checks the online service's answers through the game's own code, from
   the record the online service stand-ins keep (below).

   With PORT_ONLINE_NATIVE defined, the families that are native
   (online_native.h names their files: start-up and the link, the title address,
   the socket calls, the secure layer's keys, addresses and connections, the QoS
   probes, the online service's start-up, clean-up, accounts and sign-in,
   and the voice engine) are left out here. Both builds use the same byte-order calls
   and port_fd_isset. XNetRandom stays here and asks the host for its bytes
   in a native build. Every other call still answers offline. */

#include "xhv.h"   /* xonline.h, xtl_net.h and xtl.h come with it */
#include <time.h>
#ifdef PORT_ONLINE_NATIVE
#include "online_host.h"   /* port_net_random, and port_net_trace for the online service trace */
#endif

/* ---- private helpers -------------------------------------------------- */

namespace
{

/* a negative HRESULT tells the game the call failed. E_FAIL is
   the one the game itself uses */
const HRESULT port_offline_failure = E_FAIL;

#ifndef PORT_ONLINE_NATIVE
/* the BSD-style calls' failure result (the game compares with -1) */
const int port_socket_error = -1;
#endif

void port_clear(void *data, DWORD size)
{
	BYTE *bytes = (BYTE *)data;
	if (!bytes)
		return;
	for (DWORD i = 0; i < size; i++)
		bytes[i] = 0;
}

/* a generator of its own, so the game's rand() sequence is left alone:
   xorshift64*, seeded once from the clock and an address */
unsigned long long port_random_state __attribute__((aligned(8)));

BYTE port_random_byte(unsigned long long &state)
{
	if (state == 0)
	{
		unsigned long long seed = (unsigned long long)(unsigned long)time(NULL);
		seed = seed * 0x9e3779b97f4a7c15ULL ^ (unsigned long long)(unsigned long)&port_random_state;
		state = seed ? seed : 0x2545f4914f6cdd1dULL;
	}
	unsigned long long x = state;
	x ^= x >> 12;
	x ^= x << 25;
	x ^= x >> 27;
	state = x;
	return (BYTE)((x * 0x2545f4914f6cdd1dULL) >> 56);
}

}

/* ---- sockets: never opened offline (the transport never starts) -------- */

#ifndef PORT_ONLINE_NATIVE

int __stdcall WSAStartup(WORD version, WSADATA *data)
{
	(void)version;
	port_clear(data, sizeof(*data));
	return 1;                          /* nonzero: not started */
}

int __stdcall WSACleanup(void) { return 0; }

/* the game only compares the reason with WSAEWOULDBLOCK (try again later)
   and WSAEHOSTUNREACH; offline every socket call fails for good */
int __stdcall WSAGetLastError(void) { return WSAEHOSTUNREACH; }

int __stdcall ioctlsocket(long s, long command, DWORD *argument)
{
	(void)s; (void)command; (void)argument;
	return port_socket_error;
}

int __stdcall closesocket(long s) { (void)s; return port_socket_error; }

long __stdcall socket(int family, int type, int protocol)
{
	(void)family; (void)type; (void)protocol;
	return -1;                         /* NONE: the game drops the endpoint */
}

int __stdcall bind(long s, const struct sockaddr *address, int length)
{
	(void)s; (void)address; (void)length;
	return port_socket_error;
}

int __stdcall connect(long s, const struct sockaddr *address, int length)
{
	(void)s; (void)address; (void)length;
	return port_socket_error;
}

int __stdcall send(long s, const char *buffer, int length, int flags)
{
	(void)s; (void)buffer; (void)length; (void)flags;
	return port_socket_error;
}

int __stdcall recv(long s, char *buffer, int length, int flags)
{
	(void)s; (void)buffer; (void)length; (void)flags;
	return port_socket_error;
}

int __stdcall sendto(long s, const char *buffer, int length, int flags, const struct sockaddr *to, int to_length)
{
	(void)s; (void)buffer; (void)length; (void)flags; (void)to; (void)to_length;
	return port_socket_error;
}

int __stdcall recvfrom(long s, char *buffer, int length, int flags, struct sockaddr *from, int *from_length)
{
	(void)s; (void)buffer; (void)length; (void)flags; (void)from; (void)from_length;
	return port_socket_error;
}

int __stdcall setsockopt(long s, int level, int name, const char *value, int length)
{
	(void)s; (void)level; (void)name; (void)value; (void)length;
	return port_socket_error;
}

int __stdcall getsockopt(long s, int level, int name, char *value, int *length)
{
	(void)s; (void)level; (void)name; (void)value; (void)length;
	return port_socket_error;
}

int __stdcall shutdown(long s, int how) { (void)s; (void)how; return port_socket_error; }
#endif

/* byte order: the console and the port's hosts are little-endian, the
   network big-endian; these are pure functions, done for real */
DWORD __stdcall htonl(DWORD value)
{
	return ((value & 0xffUL) << 24) | ((value & 0xff00UL) << 8) |
		((value >> 8) & 0xff00UL) | ((value >> 24) & 0xffUL);
}

WORD __stdcall htons(WORD value)
{
	return (WORD)(((value & 0xff) << 8) | ((value >> 8) & 0xff));
}

/* Returns 1 if the socket belongs to the console's set (xtl_net.h),
   or 0 if it does not. */
int __stdcall port_fd_isset(long s, fd_set *set)
{
	for (DWORD i = 0; i < set->port_count; i++)
		if (set->port_sockets[i] == s)
			return 1;
	return 0;
}

#ifndef PORT_ONLINE_NATIVE
int __stdcall select(int ignored, fd_set *read_set, fd_set *write_set, fd_set *error_set, const struct timeval *timeout)
{
	(void)ignored; (void)read_set; (void)write_set; (void)error_set; (void)timeout;
	return port_socket_error;
}
#endif

/* ---- the secure network layer ----------------------------------------- */

#ifndef PORT_ONLINE_NATIVE
int __stdcall XNetStartup(const XNetStartupParams *parameters) { (void)parameters; return 1; }
int __stdcall XNetCleanup(void) { return 0; }

/* no link: transport_update never starts the transport */
DWORD __stdcall XNetGetEthernetLinkStatus(void) { return 0; }

DWORD __stdcall XNetGetTitleXnAddr(XNADDR *address)
{
	port_clear(address, sizeof(*address));
	return XNET_GET_XNADDR_NONE;       /* network_session_host refuses network games */
}
#endif

/* Fills the buffer with random bytes and returns 0. The offline build uses
   the local generator. The native build asks the host first and uses the
   generator if that fails.
   transport_get_random_bytes calls this even offline.
   transport_get_random_identifier asks again while all 8 bytes are zero.
   The game uses these bytes for game IDs, search IDs and join requests. The host
   supplies them when possible because two copies of the local generator
   give the same sequence if their states have the same address and both
   copies first ask in the same second. */
int __stdcall XNetRandom(BYTE *buffer, DWORD count)
{
#ifdef PORT_ONLINE_NATIVE
	if (port_net_random(buffer, count) == 0)
		return 0;
#endif
	/* Advance the generator once per byte and save the new state once
	   per request. If another caller saves its state first, generate
	   the whole buffer again starting from that state. */
	unsigned long long before = __atomic_load_n(&port_random_state, __ATOMIC_RELAXED), after;
	do
	{
		after = before;
		for (DWORD i = 0; i < count; i++)
			buffer[i] = port_random_byte(after);
	} while (!__atomic_compare_exchange_n(&port_random_state, &before, after, false,
		__ATOMIC_RELAXED, __ATOMIC_RELAXED));
	return 0;
}

#ifndef PORT_ONLINE_NATIVE
int __stdcall XNetCreateKey(XNKID *kid, XNKEY *key)
{
	port_clear(kid, sizeof(*kid));     /* the game tries to register the key even on failure */
	port_clear(key, sizeof(*key));
	return 1;
}

int __stdcall XNetRegisterKey(const XNKID *kid, const XNKEY *key) { (void)kid; (void)key; return 1; }
int __stdcall XNetUnregisterKey(const XNKID *kid) { (void)kid; return 1; }

int __stdcall XNetXnAddrToInAddr(const XNADDR *address, const XNKID *kid, IN_ADDR *result)
{
	(void)address; (void)kid;
	port_clear(result, sizeof(*result));
	return 1;
}

int __stdcall XNetInAddrToXnAddr(IN_ADDR address, XNADDR *result, XNKID *kid)
{
	(void)address;
	port_clear(result, sizeof(*result));
	port_clear(kid, sizeof(*kid));
	return 1;
}
#endif

/* Fails and clears the address: there is no server of the online service to
   reach. There is none natively either, so both builds use this function. */
int __stdcall XNetTsAddrToInAddr(const TSADDR *address, DWORD service, const XNKID *kid, IN_ADDR *result)
{
	(void)address; (void)service; (void)kid;
	port_clear(result, sizeof(*result));
	return 1;
}

#ifndef PORT_ONLINE_NATIVE
int __stdcall XNetConnect(IN_ADDR address) { (void)address; return 1; }

/* no connection to close */
int __stdcall XNetUnregisterInAddr(IN_ADDR address) { (void)address; return 1; }

/* anything but 2 is "not connected" to network_observer_answer_connect_request */
DWORD __stdcall XNetGetConnectStatus(IN_ADDR address) { (void)address; return 0; }
#endif

/* ---- quality-of-service probes ---------------------------------------- */

#ifndef PORT_ONLINE_NATIVE
int __stdcall XNetQosListen(const XNKID *kid, const BYTE *data, DWORD size, DWORD bits_per_second, DWORD flags)
{
	(void)kid; (void)data; (void)size; (void)bits_per_second; (void)flags;
	return 1;
}

int __stdcall XNetQosLookup(DWORD count, const XNADDR **addresses, const XNKID **kids, const XNKEY **keys,
	DWORD zero4, DWORD zero5, DWORD zero6, DWORD probes, DWORD bits_per_second, DWORD zero9,
	DWORD zero10, XNQOS **result)
{
	(void)count; (void)addresses; (void)kids; (void)keys; (void)zero4; (void)zero5; (void)zero6;
	(void)probes; (void)bits_per_second; (void)zero9; (void)zero10;
	if (result)
		*result = NULL;
	return 1;                          /* the handle stays NONE */
}

int __stdcall XNetQosRelease(XNQOS *qos) { (void)qos; return 0; }
#endif

/* the online service's probe: offline the transport never starts, so
   qos_service_lookup 0x7b5e0 does not call it; if it is called, it fails.
   The native one (online_probes.cpp) answers with a probe that reached no
   one, so the game does not start a new probe every frame */
#ifndef PORT_ONLINE_NATIVE
int __stdcall XNetQosServiceLookup(DWORD zero0, DWORD zero1, XNQOS **result)
{
	(void)zero0; (void)zero1;
	if (result)
		*result = NULL;
	return 1;
}
#endif

/* ---- the online service ------------------------------------------------

   These stand-ins give the answers the game gets when it cannot reach
   the online service. This holds in both builds. The notes identify
   callers and the conditions that let them reach each call. The task
   failure rule below applies wherever a stand-in uses PORT_NO_TASK.
   With PORT_ONLINE_NATIVE on and the link up, XOnlineStartup succeeds
   (online_native.cpp) and the transport starts. Without an account sign-in fails at once (online_logon_add_user)
   and g_online_logon_task_index stays NONE. With an account the sign-in
   task starts but ends without a service (online_accounts.cpp).
   online_logon_connected() (the sign-in test, include/network/online/online_tasks.h)
   stays false either way. Almost every other call is behind that test
   (online_task_new_if_logged_on 0x6b730, or the test itself), so it is never
   reached. A task-starting call here fails and hands back no task, and
   the game usually frees the slot it took (online_task_close 0x6b640).

   The record: each stand-in past start-up and clean-up notes itself the
   first time it is called and counts every call (PORT_CALLED), so a test of the whole game
   can list the calls the game made and check each answer
   (online_service_test.cpp). It keeps each function's address, which the
   test compares with the addresses of the functions it knows, so no name
   is needed in the record. port_online_offline_calls copies the record
   out; it is a C name, called with the host's convention.

   With PORT_ONLINE_NATIVE on, each recorded call also goes to the online service
   trace (port_net_trace, online_host.h). With PORT_ONLINE_TRACE on, a
   whole-game run writes the call's name, up to four return addresses and
   its count on the standard error for each function's first 16 calls
   and then at powers of two, so a run through the menus shows which
   calls the game makes and from where. */

namespace
{
struct port_call_record
{
	const void *function;
	unsigned long count;
};
const int port_call_record_size = 128;
port_call_record port_call_records[port_call_record_size];
int port_call_record_count;
unsigned char port_call_record_busy;

/* Takes the lock on the call record table. The caller releases it
   after reading or changing the table. Release it before writing the
   trace because the host may make the writer wait for output. */
void port_call_record_take(void)
{
	while (__atomic_test_and_set(&port_call_record_busy, __ATOMIC_ACQUIRE))
		__builtin_ia32_pause();
}

void port_note_call(const void *function, const char *name, const void *frame)
{
	unsigned long count = 1;
	int i;
	port_call_record_take();
	for (i = 0; i < port_call_record_count; i++)
	{
		if (port_call_records[i].function == function)
		{
			count = ++port_call_records[i].count;
			break;
		}
	}
	if (i == port_call_record_count && port_call_record_count < port_call_record_size)
	{
		port_call_records[port_call_record_count].function = function;
		port_call_records[port_call_record_count].count = 1;
		port_call_record_count++;
	}
	__atomic_clear(&port_call_record_busy, __ATOMIC_RELEASE);
#ifdef PORT_ONLINE_NATIVE
	port_net_trace(name, frame, count);
#else
	(void)name; (void)frame; (void)count;
#endif
}
}

/* Records one call of the stand-in that uses it, and traces the call in a
   native build. It must stand in the stand-in's own body, so that the trace's
   frame chain starts with the caller's place in the game's code. */
#define PORT_CALLED(function) port_note_call((const void *)&function, #function, __builtin_frame_address(0))

#ifdef PORT_ONLINE_NATIVE
/* Records and traces an online service call that online_accounts.cpp answers
   natively, as PORT_CALLED does for a stand-in. frame is the frame address of
   the function that answers. This is a C name, called with the host's
   convention. */
extern "C" void __cdecl port_online_note_call(const void *function, const char *name, const void *frame)
{
	port_note_call(function, name, frame);
}
#endif

/* copies up to maximum entries of the record (the functions and their
   counts), in the order of the first calls, and returns how many there
   are in all; with reset nonzero it then empties the record */
extern "C" int __cdecl port_online_offline_calls(const void **functions, unsigned long *counts, int maximum, int reset)
{
	port_call_record_take();
	int count = port_call_record_count;
	for (int i = 0; i < count && i < maximum; i++)
	{
		if (functions)
			functions[i] = port_call_records[i].function;
		if (counts)
			counts[i] = port_call_records[i].count;
	}
	if (reset)
		port_call_record_count = 0;
	__atomic_clear(&port_call_record_busy, __ATOMIC_RELEASE);
	return count;
}

/* Clears *task, unless task is null, and returns the failure from the
   stand-in that uses it. Each task-starting call here ends with it. The game
   then usually frees its slot (online_task_close). */
#define PORT_NO_TASK(task) do { if (task) *(task) = NULL; return port_offline_failure; } while (0)

/* start-up and sign-in. XOnlineStartup and XOnlineCleanup are
   online_native.cpp's with PORT_ONLINE_NATIVE on. */
#ifndef PORT_ONLINE_NATIVE
HRESULT __stdcall XOnlineStartup(const XONLINE_STARTUP_PARAMS *parameters) { (void)parameters; return port_offline_failure; }
HRESULT __stdcall XOnlineCleanup(void) { return S_OK; }
#endif

/* The accounts and sign-in (XOnlineLogon, XOnlineLogonTaskGetResults,
   XOnlineGetUsers, XOnlineTaskContinue and XOnlineTaskClose) are
   online_accounts.cpp's with PORT_ONLINE_NATIVE on: the same answers
   while the port has no accounts, and a sign-in task that ends without a
   service for an account it has. */
#ifndef PORT_ONLINE_NATIVE
/* Refuses sign-in and returns no task. Nobody is signed in.
   The game asks only after the transport starts, so it reaches the
   implementation in online_accounts.cpp with PORT_ONLINE_NATIVE on.
   With no account that implementation gives the same answer as this one.
   The slot profile's sign_in_live 0x24b824 calls online_logon_add_user
   0x6c8b0. On this failure online_logon_add_user frees its task slot
   (online_task_close), sets g_online_logon_task_index back to NONE and
   returns NONE. sign_in_live then runs sign_in_failed 0x24ba33, which
   tries to restart the voice engine and passes false to the screen's
   callback if one is set. */
HRESULT __stdcall XOnlineLogon(const XONLINE_USER *users, const DWORD *services, DWORD service_count, HANDLE event, PXONLINETASK_HANDLE task)
{
	PORT_CALLED(XOnlineLogon);
	(void)users; (void)services; (void)service_count; (void)event;
	PORT_NO_TASK(task);
}

/* Returns E_FAIL for a sign-in task. The game maps this failure to
   its default status, 10, in online_task_get_logon_status 0x6cd50.
   It asks only for a task with a handle. No such task exists offline. */
HRESULT __stdcall XOnlineLogonTaskGetResults(XONLINETASK_HANDLE task) { PORT_CALLED(XOnlineLogonTaskGetResults); (void)task; return port_offline_failure; }
#endif

/* nobody signed in: online_get_logon_users 0x6ced0 (from the screens and
   player_slot_remember_gamertag's paths) leaves its four users cleared, and
   bungienet_user_settings_request_all 0x8c660 copies none; online_logon_finish
   0x6bff0 reads it only after a sign-in succeeds */
XONLINE_USER *__stdcall XOnlineGetLogonUsers(void) { PORT_CALLED(XOnlineGetLogonUsers); return NULL; }

#ifndef PORT_ONLINE_NATIVE
/* no accounts on this machine: online_get_users 0x6c800 (the gamertag
   select list, 0x24af1a) returns the count, 0. A failure would also give
   0. Its callers' arrays hold 16 users; nothing is written. */
HRESULT __stdcall XOnlineGetUsers(XONLINE_USER *users, DWORD *count)
{
	PORT_CALLED(XOnlineGetUsers);
	(void)users;
	if (count)
		*count = 0;
	return S_OK;
}
#endif

/* Refuses to change the signed-in users and returns no task. The game asks
   only while a sign-in task exists and the service is connected. On failure
   it frees the slot and returns NONE. */
HRESULT __stdcall XOnlineChangeLogonUsers(const XONLINE_USER *users, HANDLE event, PXONLINETASK_HANDLE task)
{
	PORT_CALLED(XOnlineChangeLogonUsers);
	(void)users; (void)event;
	PORT_NO_TASK(task);
}

/* online_task_get_change_logon_status 0x6c750, only for a task
   XOnlineChangeLogonUsers started */
HRESULT __stdcall XOnlineChangeLogonUsersTaskGetResults(XONLINETASK_HANDLE task, HRESULT *results)
{
	PORT_CALLED(XOnlineChangeLogonUsersTaskGetResults);
	(void)task; (void)results;
	return port_offline_failure;
}

/* xbox_launch_content_downloader 0x22387b, as it starts the downloader: on a
   failure it hands over no saved sign-in (the launch data's sign-in stays zero) */
HRESULT __stdcall XOnlineSaveLogonState(XONLINE_LOGON_STATE *state) { PORT_CALLED(XOnlineSaveLogonState); (void)state; return port_offline_failure; }

/* Fails and clears the record, if there is one: no service has an address here.
   online_logon_finish 0x6bff0 asks after a sign-in.
   online_disconnect_from_service_20 0x6d220 asks only for a service that is
   marked as found in g_online_logon_service_table. None is, so it closes no
   connection (no XNetUnregisterInAddr) */
HRESULT __stdcall XOnlineGetServiceInfo(DWORD service, XONLINE_SERVICE_INFO *info)
{
	PORT_CALLED(XOnlineGetServiceInfo);
	(void)service;
	port_clear(info, sizeof(*info));
	return port_offline_failure;
}

/* online_get_nat_type 0x6b550, behind the sign-in test: 0 is none of the
   three kinds, so the game's own answer is 0 as well */
DWORD __stdcall XOnlineGetNatType(void) { PORT_CALLED(XOnlineGetNatType); return 0; }

/* Returns FALSE for every title ID in both builds. The flags then leave
   out "this game". A native service would compare the supplied title ID
   with the game's own ID.
   online_friend_state_get_flags 0x8cf00, online_presence_get_flags 0x8c280 and
   online_title_is_this_title 0x8c540 ask about a friend's, a presence record's
   or a message's title. None of those records exists offline. */
BOOL __stdcall XOnlineTitleIdIsSameTitle(DWORD title_id) { PORT_CALLED(XOnlineTitleIdIsSameTitle); (void)title_id; return FALSE; }

/* Returns FALSE for every title ID in both builds. The upper half of a title ID
   is its publisher. online_friend_get_presence_status 0x8d230 asks about the
   game of a friend who is online, and there is no such friend here. */
BOOL __stdcall XOnlineTitleIdIsSamePublisher(DWORD title_id) { PORT_CALLED(XOnlineTitleIdIsSamePublisher); (void)title_id; return FALSE; }

/* Fails, because there is no update to fetch. dialog_callback_update_title
   0x236926 calls this when the player agrees to the update that the service
   demands. After the failure the game leaves its sessions and goes to the main
   menu. */
HRESULT __stdcall XOnlineTitleUpdate(DWORD context) { PORT_CALLED(XOnlineTitleUpdate); (void)context; return port_offline_failure; }

/* The address of the online library's client object.
   transport_endpoint_begin_connection 0xb51b0 hands it to the socket library
   to ask for a connection without protection. No caller of the game asks for
   one, so it can stay null. */
class CXo;
CXo *g_pXo = NULL;

/* Tasks. None ever starts offline. With PORT_ONLINE_NATIVE on, only a
   sign-in task can start, and online_accounts.cpp has these two calls. */

#ifndef PORT_ONLINE_NATIVE
/* online_task_continue 0x6c670, only for a task with a handle. Sign-in
   needs only the transport, other tasks need a connection. A failure marks
   the task failed and finished in online_task_update 0x6c450. Sign-in
   ignores this result and checks the logon status instead. Changes of users
   have their own update function. */
HRESULT __stdcall XOnlineTaskContinue(XONLINETASK_HANDLE task) { PORT_CALLED(XOnlineTaskContinue); (void)task; return port_offline_failure; }

/* online_task_close 0x6b640, only for a task with a handle */
HRESULT __stdcall XOnlineTaskClose(XONLINETASK_HANDLE task) { PORT_CALLED(XOnlineTaskClose); (void)task; return S_OK; }
#endif

/* friends and invitations */

/* online_friends_startup 0x8cc40, behind the sign-in test */
HRESULT __stdcall XOnlineFriendsStartup(HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineFriendsStartup); (void)event; PORT_NO_TASK(task); }

/* online_friends_enumerate 0x8cce0, behind the sign-in test */
HRESULT __stdcall XOnlineFriendsEnumerate(DWORD user, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineFriendsEnumerate); (void)user; (void)event; PORT_NO_TASK(task); }

/* online_task_close 0x6b640, for a friends task with a handle (none starts) */
HRESULT __stdcall XOnlineFriendsEnumerateFinish(XONLINETASK_HANDLE task) { PORT_CALLED(XOnlineFriendsEnumerateFinish); (void)task; return port_offline_failure; }

/* online_friends_get_latest 0x8cd60, behind the sign-in test: no friends */
DWORD __stdcall XOnlineFriendsGetLatest(DWORD user, DWORD maximum, XONLINE_FRIEND *friends) { PORT_CALLED(XOnlineFriendsGetLatest); (void)user; (void)maximum; (void)friends; return 0; }

/* online_friends_remove 0x8cdf0, behind the sign-in test; the result is not read */
HRESULT __stdcall XOnlineFriendsRemove(DWORD user, const XONLINE_FRIEND *friend_) { PORT_CALLED(XOnlineFriendsRemove); (void)user; (void)friend_; return port_offline_failure; }

/* online_friends_answer_request 0x8ce40, behind the sign-in test; the result is not read */
HRESULT __stdcall XOnlineFriendsAnswerRequest(DWORD user, const XONLINE_FRIEND *friend_, XONLINE_REQUEST_ANSWER_TYPE answer) { PORT_CALLED(XOnlineFriendsAnswerRequest); (void)user; (void)friend_; (void)answer; return port_offline_failure; }

/* Fails to take back an invitation. online_friends_cancel_game_invite 0x8cfe0
   calls this only while signed in and does not read the result. */
HRESULT __stdcall XOnlineFriendsRevokeGameInvite(DWORD user, XNKID session, DWORD count, const XONLINE_FRIEND *friends) { PORT_CALLED(XOnlineFriendsRevokeGameInvite); (void)user; (void)session; (void)count; (void)friends; return port_offline_failure; }

/* online_friends_answer_game_invite 0x8d050, behind the sign-in test; the result is not read */
HRESULT __stdcall XOnlineFriendsAnswerGameInvite(DWORD user, const XONLINE_FRIEND *friend_, XONLINE_GAMEINVITE_ANSWER_TYPE answer) { PORT_CALLED(XOnlineFriendsAnswerGameInvite); (void)user; (void)friend_; (void)answer; return port_offline_failure; }

/* online_friend_join_game 0x2395dc, for a friend from the signed-in friends list;
   the result is not read */
HRESULT __stdcall XOnlineFriendsJoinGame(DWORD user, const XONLINE_FRIEND *friend_) { PORT_CALLED(XOnlineFriendsJoinGame); (void)user; (void)friend_; return port_offline_failure; }

/* online_get_title_name 0x6b590 (a message's or a friend's game, from the
   screens) shows "?" on a failure; online_friend_get_title_name 0x8d1a0 is
   behind the sign-in test */
HRESULT __stdcall XOnlineFriendsGetTitleName(DWORD title_id, DWORD language, DWORD length, WCHAR *name)
{
	PORT_CALLED(XOnlineFriendsGetTitleName);
	(void)title_id; (void)language; (void)length; (void)name;
	return port_offline_failure;
}

/* online_message_block_send_friend_request 0x8f6e0, behind the sign-in test and a message XOnlineMessageCreate made */
HRESULT __stdcall XOnlineFriendsRequestEx(DWORD user, XUID xuid, XONLINE_MSG_HANDLE message, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineFriendsRequestEx); (void)user; (void)xuid; (void)message; (void)event; PORT_NO_TASK(task); }

/* the same caller as XOnlineFriendsRequestEx */
HRESULT __stdcall XOnlineFriendsRequestByNameEx(DWORD user, const char *gamertag, XONLINE_MSG_HANDLE message, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineFriendsRequestByNameEx); (void)user; (void)gamertag; (void)message; (void)event; PORT_NO_TASK(task); }

/* online_get_accepted_game_invite 0x6d210, from the start prompt screen
   (handle_start 0x22f3b5): a failure is "no invitation was accepted", and
   the game starts as it does without one */
HRESULT __stdcall XOnlineFriendsGetAcceptedGameInvite(XONLINE_ACCEPTED_GAMEINVITE *invite) { PORT_CALLED(XOnlineFriendsGetAcceptedGameInvite); (void)invite; return port_offline_failure; }

/* online_game_invite_answer 0x8d0b0, behind the sign-in test */
HRESULT __stdcall XOnlineGameInviteAnswer(DWORD user, const XONLINE_GAMEINVITE_ANSWER_INFO *info, XONLINE_PEER_ANSWER_TYPE answer, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineGameInviteAnswer); (void)user; (void)info; (void)answer; (void)event; PORT_NO_TASK(task); }

/* online_message_block_send_game_invite 0x8f7e0, behind the sign-in test and a message */
HRESULT __stdcall XOnlineGameInviteSend(DWORD user, WORD count, const XUID *recipients, XNKID session, DWORD zero, XONLINE_MSG_HANDLE message, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineGameInviteSend); (void)user; (void)count; (void)recipients; (void)session; (void)zero; (void)message; (void)event; PORT_NO_TASK(task); }

/* mute lists */

/* online_mutelist_startup 0x58a90, behind the sign-in test */
HRESULT __stdcall XOnlineMutelistStartup(HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineMutelistStartup); (void)event; PORT_NO_TASK(task); }

/* online_mutelist_get 0x58b70, behind the sign-in test: no task and no users */
HRESULT __stdcall XOnlineMutelistGet(DWORD user, DWORD maximum, HANDLE event, PXONLINETASK_HANDLE task, XONLINE_MUTELISTUSER *users, DWORD *count)
{
	PORT_CALLED(XOnlineMutelistGet);
	(void)user; (void)maximum; (void)event; (void)users;
	if (count)
		*count = 0;
	PORT_NO_TASK(task);
}

/* online_mutelist_add 0x58c10, behind the sign-in test */
HRESULT __stdcall XOnlineMutelistAdd(DWORD user, XUID xuid) { PORT_CALLED(XOnlineMutelistAdd); (void)user; (void)xuid; return port_offline_failure; }

/* online_mutelist_remove 0x58c60, behind the sign-in test */
HRESULT __stdcall XOnlineMutelistRemove(DWORD user, XUID xuid) { PORT_CALLED(XOnlineMutelistRemove); (void)user; (void)xuid; return port_offline_failure; }

/* presence and notifications */

/* online_presence_task_new 0x8c320, behind the sign-in test */
HRESULT __stdcall XOnlinePresenceInit(DWORD user, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlinePresenceInit); (void)user; (void)event; PORT_NO_TASK(task); }

/* online_presence_add 0x8c3a0, for a presence task (none starts) */
HRESULT __stdcall XOnlinePresenceAdd(XONLINETASK_HANDLE task, DWORD group, DWORD count, const XUID *users) { PORT_CALLED(XOnlinePresenceAdd); (void)task; (void)group; (void)count; (void)users; return port_offline_failure; }

/* online_presence_submit 0x8c410, for a presence task */
HRESULT __stdcall XOnlinePresenceSubmit(XONLINETASK_HANDLE task) { PORT_CALLED(XOnlinePresenceSubmit); (void)task; return port_offline_failure; }

/* online_presence_get_latest 0x8c470, for a presence task */
HRESULT __stdcall XOnlinePresenceGetLatest(XONLINETASK_HANDLE task, DWORD group, DWORD count, XONLINE_PRESENCE *presences) { PORT_CALLED(XOnlinePresenceGetLatest); (void)task; (void)group; (void)count; (void)presences; return port_offline_failure; }

/* online_presence_task_clear 0x8c550, from online_task_close for a presence task */
HRESULT __stdcall XOnlinePresenceClear(XONLINETASK_HANDLE task) { PORT_CALLED(XOnlinePresenceClear); (void)task; return port_offline_failure; }

/* online_set_notification_state 0x6d040 and online_presence_clear 0x6c1d0,
   each behind the sign-in test; the result is not read */
HRESULT __stdcall XOnlineNotificationSetState(DWORD user, DWORD flags, XNKID session, DWORD size, const BYTE *data) { PORT_CALLED(XOnlineNotificationSetState); (void)user; (void)flags; (void)session; (void)size; (void)data; return port_offline_failure; }

/* online_notification_receive 0x6d080, behind the sign-in test: FALSE, no
   notification waiting */
BOOL __stdcall XOnlineGetNotificationEx(DWORD user, XONLINE_NOTIFICATION_EX_INFO *info, DWORD *state_flags) { PORT_CALLED(XOnlineGetNotificationEx); (void)user; (void)info; (void)state_flags; return FALSE; }

/* messages */

/* online_messages_enumerate 0x8e750, behind the sign-in test: no messages
   (the game's count is 0 either way) */
HRESULT __stdcall XOnlineMessageEnumerate(DWORD user, XONLINE_MSG_SUMMARY *summaries, DWORD *count)
{
	PORT_CALLED(XOnlineMessageEnumerate);
	(void)user; (void)summaries;
	if (count)
		*count = 0;
	return port_offline_failure;
}

/* online_message_delete 0x8e920, behind the sign-in test */
HRESULT __stdcall XOnlineMessageDelete(DWORD user, DWORD message_id, BOOL block_sender) { PORT_CALLED(XOnlineMessageDelete); (void)user; (void)message_id; (void)block_sender; return port_offline_failure; }

/* online_message_details 0x8e950, behind the sign-in test */
HRESULT __stdcall XOnlineMessageDetails(DWORD user, DWORD message_id, DWORD flags, DWORD zero, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineMessageDetails); (void)user; (void)message_id; (void)flags; (void)zero; (void)event; PORT_NO_TASK(task); }

/* online_message_details_get_property 0x8e9e0, for a details task */
HRESULT __stdcall XOnlineMessageDetailsGetResultsProperty(XONLINETASK_HANDLE task, WORD property, DWORD size, void *buffer, DWORD *required_size, const void *null) { PORT_CALLED(XOnlineMessageDetailsGetResultsProperty); (void)task; (void)property; (void)size; (void)buffer; (void)required_size; (void)null; return port_offline_failure; }

/* online_message_download_attachment 0x8eab0, for a details task */
HRESULT __stdcall XOnlineMessageDownloadAttachmentToMemory(XONLINETASK_HANDLE details, WORD property, BYTE *buffer, DWORD size, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineMessageDownloadAttachmentToMemory); (void)details; (void)property; (void)buffer; (void)size; (void)event; PORT_NO_TASK(task); }

/* online_message_download_get_results 0x8eb50, for a download task */
HRESULT __stdcall XOnlineMessageDownloadAttachmentToMemoryGetResults(XONLINETASK_HANDLE task, BYTE **data, DWORD *received_size, DWORD *total_size) { PORT_CALLED(XOnlineMessageDownloadAttachmentToMemoryGetResults); (void)task; (void)data; (void)received_size; (void)total_size; return port_offline_failure; }

/* online_message_block_create 0x8f070, behind the sign-in test: a failure
   leaves the block without a message, so online_message_block_reset
   0x8eee0 has nothing to destroy */
HRESULT __stdcall XOnlineMessageCreate(BYTE type, WORD property_count, DWORD zero, ULONGLONG context, DWORD flags, WORD expire_minutes, XONLINE_MSG_HANDLE *message)
{
	PORT_CALLED(XOnlineMessageCreate);
	(void)type; (void)property_count; (void)zero; (void)context; (void)flags; (void)expire_minutes;
	if (message)
		*message = NULL;
	return port_offline_failure;
}

/* online_message_block_set_property 0x8f4b0, for a message XOnlineMessageCreate made */
HRESULT __stdcall XOnlineMessageSetProperty(XONLINE_MSG_HANDLE message, WORD tag, DWORD size, const void *value, DWORD zero) { PORT_CALLED(XOnlineMessageSetProperty); (void)message; (void)tag; (void)size; (void)value; (void)zero; return port_offline_failure; }

/* online_message_block_send_message 0x8f8b0, for a message */
HRESULT __stdcall XOnlineMessageSend(DWORD user, XONLINE_MSG_HANDLE message, DWORD count, const XUID *recipients, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineMessageSend); (void)user; (void)message; (void)count; (void)recipients; (void)event; PORT_NO_TASK(task); }

/* online_message_block_reset 0x8eee0, only for a message XOnlineMessageCreate made */
HRESULT __stdcall XOnlineMessageDestroy(XONLINE_MSG_HANDLE message) { PORT_CALLED(XOnlineMessageDestroy); (void)message; return S_OK; }

/* clans */

/* online_team_create 0xabe60, behind the sign-in test */
HRESULT __stdcall XOnlineTeamCreate(DWORD user, const XONLINE_TEAM_PROPERTIES *properties, const XONLINE_TEAM_MEMBER_PROPERTIES *creator, DWORD maximum_members, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineTeamCreate); (void)user; (void)properties; (void)creator; (void)maximum_members; (void)event; PORT_NO_TASK(task); }

/* online_team_delete 0xabf10, behind the sign-in test */
HRESULT __stdcall XOnlineTeamDelete(DWORD user, XUID team, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineTeamDelete); (void)user; (void)team; (void)event; PORT_NO_TASK(task); }

/* online_teams_enumerate 0xabc70, behind the sign-in test */
HRESULT __stdcall XOnlineTeamEnumerateByUserXUID(DWORD user, XUID xuid, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineTeamEnumerateByUserXUID); (void)user; (void)xuid; (void)event; PORT_NO_TASK(task); }

/* online_teams_enumerate_get_results 0xabd00, behind the sign-in test: no clans */
HRESULT __stdcall XOnlineTeamEnumerateGetResults(XONLINETASK_HANDLE task, DWORD *count, XUID *teams)
{
	PORT_CALLED(XOnlineTeamEnumerateGetResults);
	(void)task; (void)teams;
	if (count)
		*count = 0;
	return port_offline_failure;
}

/* online_team_get_details 0xabdb0, behind the sign-in test */
HRESULT __stdcall XOnlineTeamGetDetails(XONLINETASK_HANDLE task, XUID team, XONLINE_TEAM *details) { PORT_CALLED(XOnlineTeamGetDetails); (void)task; (void)team; (void)details; return port_offline_failure; }

/* online_team_members_enumerate 0xac110, behind the sign-in test */
HRESULT __stdcall XOnlineTeamMembersEnumerate(DWORD user, XUID team, DWORD flags, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineTeamMembersEnumerate); (void)user; (void)team; (void)flags; (void)event; PORT_NO_TASK(task); }

/* online_team_members_enumerate_get_results 0xac1b0, behind the sign-in test: no members */
HRESULT __stdcall XOnlineTeamMembersEnumerateGetResults(XONLINETASK_HANDLE task, DWORD *count, XUID *members)
{
	PORT_CALLED(XOnlineTeamMembersEnumerateGetResults);
	(void)task; (void)members;
	if (count)
		*count = 0;
	return port_offline_failure;
}

/* online_team_member_get_details 0xac250, behind the sign-in test */
HRESULT __stdcall XOnlineTeamMemberGetDetails(XONLINETASK_HANDLE task, XUID member, XONLINE_TEAM_MEMBER *details) { PORT_CALLED(XOnlineTeamMemberGetDetails); (void)task; (void)member; (void)details; return port_offline_failure; }

/* online_team_member_set_rank 0xac360, behind the sign-in test */
HRESULT __stdcall XOnlineTeamMemberSetProperties(DWORD user, XUID team, XUID member, const XONLINE_TEAM_MEMBER_PROPERTIES *properties, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineTeamMemberSetProperties); (void)user; (void)team; (void)member; (void)properties; (void)event; PORT_NO_TASK(task); }

/* online_team_member_remove 0xac050, behind the sign-in test */
HRESULT __stdcall XOnlineTeamMemberRemove(DWORD user, XUID team, XUID member, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineTeamMemberRemove); (void)user; (void)team; (void)member; (void)event; PORT_NO_TASK(task); }

/* online_message_block_send_team_recruit 0x8f500, behind the sign-in test and a message */
HRESULT __stdcall XOnlineTeamMemberRecruit(DWORD user, XUID team, XUID member, const XONLINE_TEAM_MEMBER_PROPERTIES *properties, XONLINE_MSG_HANDLE message, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineTeamMemberRecruit); (void)user; (void)team; (void)member; (void)properties; (void)message; (void)event; PORT_NO_TASK(task); }

/* the same caller as XOnlineTeamMemberRecruit */
HRESULT __stdcall XOnlineTeamMemberRecruitByName(DWORD user, XUID team, const char *gamertag, const XONLINE_TEAM_MEMBER_PROPERTIES *properties, XONLINE_MSG_HANDLE message, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineTeamMemberRecruitByName); (void)user; (void)team; (void)gamertag; (void)properties; (void)message; (void)event; PORT_NO_TASK(task); }

/* online_team_answer_recruit 0xabfa0, behind the sign-in test */
HRESULT __stdcall XOnlineTeamMemberAnswerRecruit(DWORD user, XUID team, XONLINE_PEER_ANSWER_TYPE answer, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineTeamMemberAnswerRecruit); (void)user; (void)team; (void)answer; (void)event; PORT_NO_TASK(task); }

/* matchmaking */

/* Returns zero for the size of the search results buffer.
   online_match_search 0x8fa80 passes the size only to XOnlineMatchSearch,
   which always fails here. */
DWORD __stdcall XOnlineMatchSearchResultsLen(DWORD maximum_results, DWORD attribute_count, const XONLINE_ATTRIBUTE_SPEC *specs)
{
	PORT_CALLED(XOnlineMatchSearchResultsLen);
	(void)maximum_results; (void)attribute_count; (void)specs;
	return 0;
}

/* online_match_search 0x8fa80, behind the sign-in test */
HRESULT __stdcall XOnlineMatchSearch(DWORD procedure, DWORD maximum_results, DWORD attribute_count, const PXONLINE_ATTRIBUTE attributes, DWORD results_size, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineMatchSearch); (void)procedure; (void)maximum_results; (void)attribute_count; (void)attributes; (void)results_size; (void)event; PORT_NO_TASK(task); }

/* online_match_search_get_results 0x8fb30 and online_match_get_found_session 0x90160, for a search task: no results */
HRESULT __stdcall XOnlineMatchSearchGetResults(XONLINETASK_HANDLE task, PXONLINE_MATCH_SEARCHRESULT **results, DWORD *count)
{
	PORT_CALLED(XOnlineMatchSearchGetResults);
	(void)task;
	if (results)
		*results = NULL;
	if (count)
		*count = 0;
	return port_offline_failure;
}

/* the same callers, for a result */
HRESULT __stdcall XOnlineMatchSearchParse(PXONLINE_MATCH_SEARCHRESULT result, DWORD attribute_count, const XONLINE_ATTRIBUTE_SPEC *specs, void *values) { PORT_CALLED(XOnlineMatchSearchParse); (void)result; (void)attribute_count; (void)specs; (void)values; return port_offline_failure; }

/* online_match_session_create 0x8fcc0, behind the sign-in test */
HRESULT __stdcall XOnlineMatchSessionCreate(DWORD public_filled, DWORD public_open, DWORD private_filled, DWORD private_open, DWORD attribute_count, const PXONLINE_ATTRIBUTE attributes, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineMatchSessionCreate); (void)public_filled; (void)public_open; (void)private_filled; (void)private_open; (void)attribute_count; (void)attributes; (void)event; PORT_NO_TASK(task); }

/* online_match_session_update 0x8fe20, behind the sign-in test */
HRESULT __stdcall XOnlineMatchSessionUpdate(XNKID session, DWORD public_filled, DWORD public_open, DWORD private_filled, DWORD private_open, DWORD attribute_count, const PXONLINE_ATTRIBUTE attributes, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineMatchSessionUpdate); (void)session; (void)public_filled; (void)public_open; (void)private_filled; (void)private_open; (void)attribute_count; (void)attributes; (void)event; PORT_NO_TASK(task); }

/* online_match_session_get_info 0x8fd90, for a session task */
HRESULT __stdcall XOnlineMatchSessionGetInfo(XONLINETASK_HANDLE task, XNKID *session, XNKEY *key)
{
	PORT_CALLED(XOnlineMatchSessionGetInfo);
	(void)task;
	port_clear(session, sizeof(*session));
	port_clear(key, sizeof(*key));
	return port_offline_failure;
}

/* online_match_session_delete 0x90020, behind the sign-in test */
HRESULT __stdcall XOnlineMatchSessionDelete(XNKID session, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineMatchSessionDelete); (void)session; (void)event; PORT_NO_TASK(task); }

/* online_match_session_find 0x900e0, behind the sign-in test */
HRESULT __stdcall XOnlineMatchSessionFindFromID(XNKID session, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineMatchSessionFindFromID); (void)session; (void)event; PORT_NO_TASK(task); }

/* statistics and arbitration */

/* online_stats_read 0x92220, behind online_task_allocate_if_logged_on's own sign-in test: no task */
HRESULT __stdcall XOnlineStatRead(DWORD count, XONLINE_STAT_SPEC *specs, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineStatRead); (void)count; (void)specs; (void)event; PORT_NO_TASK(task); }

/* online_stats_read_result 0x92330, for a read task */
HRESULT __stdcall XOnlineStatReadGetResult(XONLINETASK_HANDLE task, DWORD count, XONLINE_STAT_SPEC *specs, DWORD extra_size, BYTE *extra) { PORT_CALLED(XOnlineStatReadGetResult); (void)task; (void)count; (void)specs; (void)extra_size; (void)extra; return port_offline_failure; }

/* online_stats_write 0x923c0, behind online_task_new_if_logged_on's sign-in test: no task */
HRESULT __stdcall XOnlineStatWrite(DWORD count, const XONLINE_STAT_SPEC *specs, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineStatWrite); (void)count; (void)specs; (void)event; PORT_NO_TASK(task); }

/* online_stats_write_succeeded 0x92450, for a write task */
HRESULT __stdcall XOnlineStatWriteGetResult(XONLINETASK_HANDLE task, HANDLE *result, PXONLINE_STAT_ATTACHMENT_REFERENCE *references, DWORD *count) { PORT_CALLED(XOnlineStatWriteGetResult); (void)task; (void)result; (void)references; (void)count; return port_offline_failure; }

/* online_round_create_id 0x73ae0, behind its own sign-in status test: a failure
   and round 0. online_round_create_id returns false. The matchmaking host
   ignores that result and can still try to register round 0.
   Registration fails separately. */
HRESULT __stdcall XOnlineArbitrationCreateRoundID(ULONGLONG *round)
{
	PORT_CALLED(XOnlineArbitrationCreateRoundID);
	if (round)
		*round = 0;
	return port_offline_failure;
}

/* online_round_register 0x924e0, behind the sign-in test */
HRESULT __stdcall XOnlineArbitrationRegister(const XONLINE_ARB_ID *id, DWORD seconds, DWORD flags, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineArbitrationRegister); (void)id; (void)seconds; (void)flags; (void)event; PORT_NO_TASK(task); }

/* online_round_extend 0x927b0, behind the sign-in test */
HRESULT __stdcall XOnlineArbitrationExtendRound(const XONLINE_ARB_ID *id, DWORD seconds, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineArbitrationExtendRound); (void)id; (void)seconds; (void)event; PORT_NO_TASK(task); }

/* online_round_report 0x925c0, behind the sign-in test */
HRESULT __stdcall XOnlineArbitrationReport(const XONLINE_ARB_ID *id, DWORD count, const XONLINE_STAT_PROC *procedures, const void *null, DWORD flags, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineArbitrationReport); (void)id; (void)count; (void)procedures; (void)null; (void)flags; (void)event; PORT_NO_TASK(task); }

/* storage */

/* Fails to build a server path and leaves the path and its size unchanged.
   The storage helpers call online_storage_build_server_path 0xb4120
   before they check sign-in. This failure makes each helper return
   error 1 without starting a task. The callers are
   online_storage_download_to_memory, online_storage_download_to_file,
   online_storage_upload_from_file and online_storage_upload_from_memory. */
HRESULT __stdcall XOnlineStorageCreateServerPath(DWORD facility, ULONGLONG user, ULONGLONG team, const WCHAR *name, WCHAR *path, DWORD *path_size)
{
	PORT_CALLED(XOnlineStorageCreateServerPath);
	(void)facility; (void)user; (void)team; (void)name; (void)path; (void)path_size;
	return port_offline_failure;
}

/* online_storage_download_to_file 0xb4810, behind online_storage_build_server_path and the sign-in test */
HRESULT __stdcall XOnlineStorageDownload(DWORD facility, DWORD user, const WCHAR *path, const char *directory, DWORD zero4, DWORD zero5, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineStorageDownload); (void)facility; (void)user; (void)path; (void)directory; (void)zero4; (void)zero5; PORT_NO_TASK(task); }

/* online_storage_download_to_memory 0xb4450, behind online_storage_build_server_path and the sign-in test */
HRESULT __stdcall XOnlineStorageDownloadToMemory(DWORD facility, DWORD user, const WCHAR *path, BYTE *buffer, DWORD size, DWORD zero5, DWORD zero6, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineStorageDownloadToMemory); (void)facility; (void)user; (void)path; (void)buffer; (void)size; (void)zero5; (void)zero6; PORT_NO_TASK(task); }

/* online_storage_get_download_sizes 0xb45f0, for a download task */
HRESULT __stdcall XOnlineStorageDownloadToMemoryGetResults(XONLINETASK_HANDLE task, BYTE **data, DWORD *received_size, DWORD *total_size, ULONGLONG *owner, FILETIME *created) { PORT_CALLED(XOnlineStorageDownloadToMemoryGetResults); (void)task; (void)data; (void)received_size; (void)total_size; (void)owner; (void)created; return port_offline_failure; }

/* online_storage_upload_from_file 0xb4670, behind online_storage_build_server_path and the sign-in test */
HRESULT __stdcall XOnlineStorageUploadByServerPath(DWORD facility, DWORD user, const WCHAR *path, FILETIME expiration, const char *directory, DWORD zero5, DWORD zero6, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineStorageUploadByServerPath); (void)facility; (void)user; (void)path; (void)expiration; (void)directory; (void)zero5; (void)zero6; PORT_NO_TASK(task); }

/* online_storage_upload_from_memory 0xb42b0, behind online_storage_build_server_path and the sign-in test */
HRESULT __stdcall XOnlineStorageUploadFromMemory(DWORD facility, DWORD user, const WCHAR *path, FILETIME expiration, const BYTE *buffer, DWORD size, DWORD zero6, DWORD zero7, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineStorageUploadFromMemory); (void)facility; (void)user; (void)path; (void)expiration; (void)buffer; (void)size; (void)zero6; (void)zero7; PORT_NO_TASK(task); }

/* online_task_transfer_get_fraction_done 0xb49a0, for a storage task: 0 done */
HRESULT __stdcall XOnlineStorageGetProgress(XONLINETASK_HANDLE task, DWORD *hundredths, const void *null2, const void *null3)
{
	PORT_CALLED(XOnlineStorageGetProgress);
	(void)task; (void)null2; (void)null3;
	if (hundredths)
		*hundredths = 0;
	return port_offline_failure;
}

/* feedback and downloadable content */

/* online_feedback_send 0x8d3d0, behind the sign-in test */
HRESULT __stdcall XOnlineFeedbackSend(DWORD user, XUID target, XONLINE_FEEDBACK_TYPE type, const XONLINE_FEEDBACK_PARAMS *parameters, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineFeedbackSend); (void)user; (void)target; (void)type; (void)parameters; (void)event; PORT_NO_TASK(task); }

/* online_offering_check_new_content 0x8d4d0, behind the sign-in test */
HRESULT __stdcall XOnlineOfferingIsNewContentAvailable(DWORD categories, HANDLE event, PXONLINETASK_HANDLE task) { PORT_CALLED(XOnlineOfferingIsNewContentAvailable); (void)categories; (void)event; PORT_NO_TASK(task); }

/* the server list query */

/* the server list query, which online_result_cache.cpp declares itself (ten
   arguments, the task last): online_result_query_start 0xb37f0, behind
   online_task_new_if_logged_on's sign-in test */
extern "C" HRESULT __stdcall XOnlineQuerySearch(DWORD procedure, DWORD query,
	DWORD flags, DWORD maximum_results, DWORD attribute_count,
	const void *attributes, DWORD parameter_count, const void *parameters,
	void *event, void **task)
{
	PORT_CALLED(XOnlineQuerySearch);
	(void)procedure; (void)query; (void)flags; (void)maximum_results; (void)attribute_count;
	(void)attributes; (void)parameter_count; (void)parameters; (void)event;
	PORT_NO_TASK(task);
}

/* online_result_query_finish 0xb3970, for a query task: none */
extern "C" HRESULT __stdcall XOnlineQuerySearchGetResults(void *task,
	DWORD *returned_size, DWORD *count, DWORD *buffer_size, void *buffer)
{
	PORT_CALLED(XOnlineQuerySearchGetResults);
	(void)task; (void)buffer_size; (void)buffer;
	if (returned_size)
		*returned_size = 0;
	if (count)
		*count = 0;
	return port_offline_failure;
}

#undef PORT_NO_TASK

/* ---- voice ------------------------------------------------------------- */

#ifndef PORT_ONLINE_NATIVE   /* voice_engine.cpp has the engine */

/* The engine the game drives: any non-NULL object (the game calls its
   methods directly and keeps only the pointer). No headset is ever
   reported, so the game sends and plays no voice. */
namespace
{
XHVEngine port_offline_engine;
}

HRESULT __stdcall XHVEngineCreate(XHV_RUNTIME_PARAMS *parameters, XHVEngine **engine)
{
	(void)parameters;
	*engine = &port_offline_engine;
	return S_OK;
}

HRESULT __stdcall XHVEngine::EnableProcessingMode(XHV_PROCESSING_MODE mode) { (void)mode; return S_OK; }
HRESULT __stdcall XHVEngine::SetCallbackInterface(ITitleXHV *callback) { (void)callback; return S_OK; }
HRESULT __stdcall XHVEngine::SetMaxPlaybackStreamsCount(DWORD count) { (void)count; return S_OK; }
HRESULT __stdcall XHVEngine::RegisterLocalTalker(DWORD port) { (void)port; return S_OK; }
HRESULT __stdcall XHVEngine::UnregisterLocalTalker(DWORD port) { (void)port; return S_OK; }
HRESULT __stdcall XHVEngine::SetProcessingMode(DWORD port, XHV_PROCESSING_MODE mode) { (void)port; (void)mode; return S_OK; }

HRESULT __stdcall XHVEngine::GetLocalTalkerStatus(DWORD port, XHV_LOCAL_TALKER_STATUS *status)
{
	(void)port;
	status->communicatorStatus = XHV_VOICE_COMMUNICATOR_STATUS_REMOVED;
	return S_OK;
}

HRESULT __stdcall XHVEngine::GetRemoteTalkers(DWORD *count, XUID *talkers)
{
	(void)talkers;
	*count = 0;
	return S_OK;
}

HRESULT __stdcall XHVEngine::RegisterRemoteTalker(XUID xuid) { (void)xuid; return S_OK; }
HRESULT __stdcall XHVEngine::UnregisterRemoteTalker(XUID xuid) { (void)xuid; return S_OK; }
BOOL __stdcall XHVEngine::IsTalking(XUID xuid) { (void)xuid; return FALSE; }
HRESULT __stdcall XHVEngine::SetVoiceMask(DWORD port, const XHV_VOICE_MASK *mask) { (void)port; (void)mask; return S_OK; }
HRESULT __stdcall XHVEngine::SetMixBinMapping(XUID xuid, DWORD port, const void *bins) { (void)xuid; (void)port; (void)bins; return S_OK; }
HRESULT __stdcall XHVEngine::SetPlaybackPriority(XUID xuid, DWORD port, XHV_PLAYBACK_PRIORITY priority) { (void)xuid; (void)port; (void)priority; return S_OK; }
HRESULT __stdcall XHVEngine::SubmitIncomingVoicePacket(XUID xuid, void *data, DWORD size) { (void)xuid; (void)data; (void)size; return S_OK; }

/* these two fail: success would set voice_mail_active, and this stand-in
   never makes the callbacks that clear it when voice mail ends */
HRESULT __stdcall XHVEngine::VoiceMailPlay(DWORD port, DWORD size, const BYTE *data, BOOL force) { (void)port; (void)size; (void)data; (void)force; return E_FAIL; }
HRESULT __stdcall XHVEngine::VoiceMailRecord(DWORD port, DWORD maximum_time, DWORD buffer_size, BYTE *buffer) { (void)port; (void)maximum_time; (void)buffer_size; (void)buffer; return E_FAIL; }

HRESULT __stdcall XHVEngine::VoiceMailStop(DWORD port) { (void)port; return S_OK; }
HRESULT __stdcall XHVEngine::DoWork(void) { return S_OK; }
unsigned long __stdcall XHVEngine::Release(void) { return 0; }

#endif /* PORT_ONLINE_NATIVE */
