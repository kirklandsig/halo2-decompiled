/* port: offline stand-ins for the console's networking, online service and
   voice libraries (declared in port/platform/xtl_net.h, xonline.h and
   xhv.h). Each function answers as the note beside its declaration says,
   so that the game carries on with no network, no sign-in and no headset:
   the link is down, so the transport, sign-in and every task never start;
   the few calls the game makes regardless get the answer its callers
   expect.

   Every name defined here is one the game's compiled objects need and the
   image lacks, with the calling convention the game calls it with
   (__stdcall: the callers push the arguments and never take them back), so
   each has the same decorated name as the game's reference. Built as a
   game file is built (port/probe.py's command; the port's compiler is
   clang with Microsoft's layout and the __fastcall default). It uses only
   the host's C library (the clock, for the random seed) and opens no host
   socket: the port starts offline. online_offline_test.cpp checks the
   answers; build_test.py builds and runs it.

   With PORT_ONLINE_NATIVE defined, the families online_native.cpp does
   natively (start-up and the link, the title address, the socket calls,
   the secure layer's keys, addresses and connections, the QoS probes
   between machines, and the online service's start-up and clean-up) are
   left out here; the byte-order calls
   and XNetRandom stay, being the same either way. Every other call still
   answers offline. */

#include "xhv.h"   /* xonline.h, xtl_net.h and xtl.h come with it */
#include <time.h>

/* ---- private helpers -------------------------------------------------- */

namespace
{

/* any negative HRESULT tells the game the service is not there; E_FAIL is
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
unsigned long long port_random_state;

BYTE port_random_byte(void)
{
	if (port_random_state == 0)
	{
		unsigned long long seed = (unsigned long long)(unsigned long)time(NULL);
		seed = seed * 0x9e3779b97f4a7c15ULL ^ (unsigned long long)(unsigned long)&port_random_state;
		port_random_state = seed ? seed : 0x2545f4914f6cdd1dULL;
	}
	unsigned long long x = port_random_state;
	x ^= x >> 12;
	x ^= x << 25;
	x ^= x >> 27;
	port_random_state = x;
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

#if defined(PORT_CONSOLE_SELECT) && !defined(PORT_ONLINE_NATIVE)
/* the console's set: a count and the sockets */
int __stdcall port_fd_isset(long s, fd_set *set)
{
	for (DWORD i = 0; i < set->port_count; i++)
		if (set->port_sockets[i] == s)
			return 1;
	return 0;
}

int __stdcall select(int ignored, fd_set *read_set, fd_set *write_set, fd_set *error_set, const struct timeval *timeout)
{
	(void)ignored; (void)read_set; (void)write_set; (void)error_set; (void)timeout;
	return port_socket_error;
}
#endif

#if defined(PORT_HOST_SELECT) && !defined(PORT_ONLINE_NATIVE)
/* the host's sets: the game's select comes here (xtl_net.h) and fails */
int __stdcall port_select(int ignored, fd_set *read_set, fd_set *write_set, fd_set *error_set, const struct timeval *timeout)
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
	return XNET_GET_XNADDR_NONE;       /* network_session_host keeps mode 0 */
}
#endif

/* reached offline (transport_get_random_bytes): every byte random, since
   function_07ad50 asks again while its 8 bytes are all zero */
int __stdcall XNetRandom(BYTE *buffer, DWORD count)
{
	for (DWORD i = 0; i < count; i++)
		buffer[i] = port_random_byte();
	return 0;
}

#ifndef PORT_ONLINE_NATIVE
int __stdcall XNetCreateKey(XNKID *kid, XNKEY *key)
{
	port_clear(kid, sizeof(*kid));     /* the result is not tested */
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

/* the online service's server addresses: no online service natively
   either, so this stays as it is offline */
int __stdcall XNetTsAddrToInAddr(const TSADDR *address, DWORD service, const XNKID *kid, IN_ADDR *result)
{
	(void)address; (void)service; (void)kid;
	port_clear(result, sizeof(*result));
	return 1;
}

#ifndef PORT_ONLINE_NATIVE
int __stdcall XNetConnect(IN_ADDR address) { (void)address; return 1; }

/* anything but 2 is "not connected" to function_0785d0 */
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

/* the online service's probe: no online service natively either */
int __stdcall XNetQosServiceLookup(DWORD zero0, DWORD zero1, XNQOS **result)
{
	(void)zero0; (void)zero1;
	if (result)
		*result = NULL;
	return 1;
}

/* ---- the online service ------------------------------------------------ */

/* start-up and sign-in: sign-in never starts */
#ifndef PORT_ONLINE_NATIVE
HRESULT __stdcall XOnlineStartup(const XONLINE_STARTUP_PARAMS *parameters) { (void)parameters; return port_offline_failure; }
HRESULT __stdcall XOnlineCleanup(void) { return S_OK; }
#endif

HRESULT __stdcall XOnlineLogon(const XONLINE_USER *users, const DWORD *services, DWORD service_count, HANDLE event, PXONLINETASK_HANDLE task)
{
	(void)users; (void)services; (void)service_count; (void)event;
	if (task)
		*task = NULL;
	return port_offline_failure;
}

HRESULT __stdcall XOnlineLogonTaskGetResults(XONLINETASK_HANDLE task) { (void)task; return port_offline_failure; }

/* reached offline: no signed-in users (online_get_logon_users leaves its
   four cleared) */
XONLINE_USER *__stdcall XOnlineGetLogonUsers(void) { return NULL; }

/* reached offline (online_get_users, the gamertag select screens): no
   accounts on this machine */
HRESULT __stdcall XOnlineGetUsers(XONLINE_USER *users, DWORD *count)
{
	(void)users;
	if (count)
		*count = 0;
	return S_OK;
}

HRESULT __stdcall XOnlineChangeLogonUsers(const XONLINE_USER *users, HANDLE event, PXONLINETASK_HANDLE task)
{
	(void)users; (void)event;
	if (task)
		*task = NULL;
	return port_offline_failure;
}

HRESULT __stdcall XOnlineChangeLogonUsersTaskGetResults(XONLINETASK_HANDLE task, HRESULT *results)
{
	(void)task; (void)results;
	return port_offline_failure;
}

/* reached offline (function_22387b): no saved sign-in to hand over */
HRESULT __stdcall XOnlineSaveLogonState(XONLINE_LOGON_STATE *state) { (void)state; return port_offline_failure; }

HRESULT __stdcall XOnlineGetServiceInfo(DWORD service, XONLINE_SERVICE_INFO *info)
{
	(void)service;
	port_clear(info, sizeof(*info));
	return port_offline_failure;
}

DWORD __stdcall XOnlineGetNatType(void) { return 0; }

/* every caller asks about a friend's, a presence record's or a message's
   title, none of which exists offline; the native service will compare
   with the image's own title */
BOOL __stdcall XOnlineTitleIdIsSameTitle(DWORD title_id) { (void)title_id; return FALSE; }

/* tasks: none ever starts */
HRESULT __stdcall XOnlineTaskContinue(XONLINETASK_HANDLE task) { (void)task; return port_offline_failure; }
HRESULT __stdcall XOnlineTaskClose(XONLINETASK_HANDLE task) { (void)task; return S_OK; }

/* the task-starting calls: each fails and hands back no task, and the game
   frees its slot (function_6b640) */
#define PORT_NO_TASK(task) do { if (task) *(task) = NULL; return port_offline_failure; } while (0)

/* friends and invitations */
HRESULT __stdcall XOnlineFriendsStartup(HANDLE event, PXONLINETASK_HANDLE task) { (void)event; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineFriendsEnumerate(DWORD user, HANDLE event, PXONLINETASK_HANDLE task) { (void)user; (void)event; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineFriendsEnumerateFinish(XONLINETASK_HANDLE task) { (void)task; return port_offline_failure; }
DWORD __stdcall XOnlineFriendsGetLatest(DWORD user, DWORD maximum, XONLINE_FRIEND *friends) { (void)user; (void)maximum; (void)friends; return 0; }
HRESULT __stdcall XOnlineFriendsRemove(DWORD user, const XONLINE_FRIEND *friend_) { (void)user; (void)friend_; return port_offline_failure; }
HRESULT __stdcall XOnlineFriendsAnswerRequest(DWORD user, const XONLINE_FRIEND *friend_, XONLINE_REQUEST_ANSWER_TYPE answer) { (void)user; (void)friend_; (void)answer; return port_offline_failure; }
HRESULT __stdcall XOnlineFriendsGameInvite(DWORD user, XNKID session, DWORD count, const XONLINE_FRIEND *friends) { (void)user; (void)session; (void)count; (void)friends; return port_offline_failure; }
HRESULT __stdcall XOnlineFriendsAnswerGameInvite(DWORD user, const XONLINE_FRIEND *friend_, XONLINE_GAMEINVITE_ANSWER_TYPE answer) { (void)user; (void)friend_; (void)answer; return port_offline_failure; }
HRESULT __stdcall XOnlineFriendsJoinGame(DWORD user, const XONLINE_FRIEND *friend_) { (void)user; (void)friend_; return port_offline_failure; }

/* reached offline (online_get_title_name): the game shows "?" */
HRESULT __stdcall XOnlineFriendsGetTitleName(DWORD title_id, DWORD language, DWORD length, WCHAR *name)
{
	(void)title_id; (void)language; (void)length; (void)name;
	return port_offline_failure;
}

HRESULT __stdcall XOnlineFriendsRequestEx(DWORD user, XUID xuid, XONLINE_MSG_HANDLE message, HANDLE event, PXONLINETASK_HANDLE task) { (void)user; (void)xuid; (void)message; (void)event; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineFriendsRequestByNameEx(DWORD user, const char *gamertag, XONLINE_MSG_HANDLE message, HANDLE event, PXONLINETASK_HANDLE task) { (void)user; (void)gamertag; (void)message; (void)event; PORT_NO_TASK(task); }

/* reached offline (handle_start): no invitation was accepted */
HRESULT __stdcall XOnlineFriendsGetAcceptedGameInvite(XONLINE_ACCEPTED_GAMEINVITE *invite) { (void)invite; return port_offline_failure; }

HRESULT __stdcall XOnlineGameInviteAnswer(DWORD user, const XONLINE_GAMEINVITE_ANSWER_INFO *info, XONLINE_PEER_ANSWER_TYPE answer, HANDLE event, PXONLINETASK_HANDLE task) { (void)user; (void)info; (void)answer; (void)event; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineGameInviteSend(DWORD user, WORD count, const XUID *recipients, XNKID session, DWORD zero, XONLINE_MSG_HANDLE message, HANDLE event, PXONLINETASK_HANDLE task) { (void)user; (void)count; (void)recipients; (void)session; (void)zero; (void)message; (void)event; PORT_NO_TASK(task); }

/* mute lists */
HRESULT __stdcall XOnlineMutelistStartup(HANDLE event, PXONLINETASK_HANDLE task) { (void)event; PORT_NO_TASK(task); }

HRESULT __stdcall XOnlineMutelistGet(DWORD user, DWORD maximum, HANDLE event, PXONLINETASK_HANDLE task, XONLINE_MUTELISTUSER *users, DWORD *count)
{
	(void)user; (void)maximum; (void)event; (void)users;
	if (count)
		*count = 0;
	PORT_NO_TASK(task);
}

HRESULT __stdcall XOnlineMutelistAdd(DWORD user, XUID xuid) { (void)user; (void)xuid; return port_offline_failure; }
HRESULT __stdcall XOnlineMutelistRemove(DWORD user, XUID xuid) { (void)user; (void)xuid; return port_offline_failure; }

/* presence and notifications */
HRESULT __stdcall XOnlinePresenceInit(DWORD user, HANDLE event, PXONLINETASK_HANDLE task) { (void)user; (void)event; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlinePresenceAdd(XONLINETASK_HANDLE task, DWORD group, DWORD count, const XUID *users) { (void)task; (void)group; (void)count; (void)users; return port_offline_failure; }
HRESULT __stdcall XOnlinePresenceSubmit(XONLINETASK_HANDLE task) { (void)task; return port_offline_failure; }
HRESULT __stdcall XOnlinePresenceGetLatest(XONLINETASK_HANDLE task, DWORD group, DWORD count, XONLINE_PRESENCE *presences) { (void)task; (void)group; (void)count; (void)presences; return port_offline_failure; }
HRESULT __stdcall XOnlinePresenceClear(XONLINETASK_HANDLE task) { (void)task; return port_offline_failure; }
HRESULT __stdcall XOnlineNotificationSetState(DWORD user, DWORD flags, XNKID session, DWORD size, const BYTE *data) { (void)user; (void)flags; (void)session; (void)size; (void)data; return port_offline_failure; }
BOOL __stdcall XOnlineGetNotificationEx(DWORD user, XONLINE_NOTIFICATION_EX_INFO *info, DWORD *state_flags) { (void)user; (void)info; (void)state_flags; return FALSE; }

/* messages */
HRESULT __stdcall XOnlineMessageEnumerate(DWORD user, XONLINE_MSG_SUMMARY *summaries, DWORD *count)
{
	(void)user; (void)summaries;
	if (count)
		*count = 0;
	return port_offline_failure;
}

HRESULT __stdcall XOnlineMessageDelete(DWORD user, DWORD message_id, BOOL block_sender) { (void)user; (void)message_id; (void)block_sender; return port_offline_failure; }
HRESULT __stdcall XOnlineMessageDetails(DWORD user, DWORD message_id, DWORD flags, DWORD zero, HANDLE event, PXONLINETASK_HANDLE task) { (void)user; (void)message_id; (void)flags; (void)zero; (void)event; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineMessageDetailsGetResultsProperty(XONLINETASK_HANDLE task, WORD property, DWORD size, void *buffer, DWORD *required_size, const void *null) { (void)task; (void)property; (void)size; (void)buffer; (void)required_size; (void)null; return port_offline_failure; }
HRESULT __stdcall XOnlineMessageDownloadAttachmentToMemory(XONLINETASK_HANDLE details, WORD property, BYTE *buffer, DWORD size, HANDLE event, PXONLINETASK_HANDLE task) { (void)details; (void)property; (void)buffer; (void)size; (void)event; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineMessageDownloadAttachmentToMemoryGetResults(XONLINETASK_HANDLE task, BYTE **data, DWORD *received_size, DWORD *total_size) { (void)task; (void)data; (void)received_size; (void)total_size; return port_offline_failure; }

/* a failing create leaves nothing for XOnlineMessageDestroy */
HRESULT __stdcall XOnlineMessageCreate(BYTE type, WORD property_count, DWORD zero, ULONGLONG context, DWORD flags, WORD expire_minutes, XONLINE_MSG_HANDLE *message)
{
	(void)type; (void)property_count; (void)zero; (void)context; (void)flags; (void)expire_minutes;
	if (message)
		*message = NULL;
	return port_offline_failure;
}

HRESULT __stdcall XOnlineMessageSetProperty(XONLINE_MSG_HANDLE message, WORD tag, DWORD size, const void *value, DWORD zero) { (void)message; (void)tag; (void)size; (void)value; (void)zero; return port_offline_failure; }
HRESULT __stdcall XOnlineMessageSend(DWORD user, XONLINE_MSG_HANDLE message, DWORD count, const XUID *recipients, HANDLE event, PXONLINETASK_HANDLE task) { (void)user; (void)message; (void)count; (void)recipients; (void)event; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineMessageDestroy(XONLINE_MSG_HANDLE message) { (void)message; return S_OK; }

/* clans */
HRESULT __stdcall XOnlineTeamCreate(DWORD user, const XONLINE_TEAM_PROPERTIES *properties, const XONLINE_TEAM_MEMBER_PROPERTIES *creator, DWORD maximum_members, HANDLE event, PXONLINETASK_HANDLE task) { (void)user; (void)properties; (void)creator; (void)maximum_members; (void)event; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineTeamDelete(DWORD user, XUID team, HANDLE event, PXONLINETASK_HANDLE task) { (void)user; (void)team; (void)event; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineTeamEnumerateByUserXUID(DWORD user, XUID xuid, HANDLE event, PXONLINETASK_HANDLE task) { (void)user; (void)xuid; (void)event; PORT_NO_TASK(task); }

HRESULT __stdcall XOnlineTeamEnumerateGetResults(XONLINETASK_HANDLE task, DWORD *count, XUID *teams)
{
	(void)task; (void)teams;
	if (count)
		*count = 0;
	return port_offline_failure;
}

HRESULT __stdcall XOnlineTeamGetDetails(XONLINETASK_HANDLE task, XUID team, XONLINE_TEAM *details) { (void)task; (void)team; (void)details; return port_offline_failure; }
HRESULT __stdcall XOnlineTeamMembersEnumerate(DWORD user, XUID team, DWORD flags, HANDLE event, PXONLINETASK_HANDLE task) { (void)user; (void)team; (void)flags; (void)event; PORT_NO_TASK(task); }

HRESULT __stdcall XOnlineTeamMembersEnumerateGetResults(XONLINETASK_HANDLE task, DWORD *count, XUID *members)
{
	(void)task; (void)members;
	if (count)
		*count = 0;
	return port_offline_failure;
}

HRESULT __stdcall XOnlineTeamMemberGetDetails(XONLINETASK_HANDLE task, XUID member, XONLINE_TEAM_MEMBER *details) { (void)task; (void)member; (void)details; return port_offline_failure; }
HRESULT __stdcall XOnlineTeamMemberSetProperties(DWORD user, XUID team, XUID member, const XONLINE_TEAM_MEMBER_PROPERTIES *properties, HANDLE event, PXONLINETASK_HANDLE task) { (void)user; (void)team; (void)member; (void)properties; (void)event; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineTeamMemberRemove(DWORD user, XUID team, XUID member, HANDLE event, PXONLINETASK_HANDLE task) { (void)user; (void)team; (void)member; (void)event; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineTeamMemberRecruit(DWORD user, XUID team, XUID member, const XONLINE_TEAM_MEMBER_PROPERTIES *properties, XONLINE_MSG_HANDLE message, HANDLE event, PXONLINETASK_HANDLE task) { (void)user; (void)team; (void)member; (void)properties; (void)message; (void)event; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineTeamMemberRecruitByName(DWORD user, XUID team, const char *gamertag, const XONLINE_TEAM_MEMBER_PROPERTIES *properties, XONLINE_MSG_HANDLE message, HANDLE event, PXONLINETASK_HANDLE task) { (void)user; (void)team; (void)gamertag; (void)properties; (void)message; (void)event; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineTeamMemberAnswerRecruit(DWORD user, XUID team, XONLINE_PEER_ANSWER_TYPE answer, HANDLE event, PXONLINETASK_HANDLE task) { (void)user; (void)team; (void)answer; (void)event; PORT_NO_TASK(task); }

/* matchmaking. The game passes the results size only to XOnlineMatchSearch
   (online_matchmaking.cpp), which fails, so it may be 0. */
DWORD __stdcall XOnlineMatchSearchResultsLen(DWORD maximum_results, DWORD attribute_count, const XONLINE_ATTRIBUTE_SPEC *specs)
{
	(void)maximum_results; (void)attribute_count; (void)specs;
	return 0;
}

HRESULT __stdcall XOnlineMatchSearch(DWORD procedure, DWORD maximum_results, DWORD attribute_count, const PXONLINE_ATTRIBUTE attributes, DWORD results_size, HANDLE event, PXONLINETASK_HANDLE task) { (void)procedure; (void)maximum_results; (void)attribute_count; (void)attributes; (void)results_size; (void)event; PORT_NO_TASK(task); }

HRESULT __stdcall XOnlineMatchSearchGetResults(XONLINETASK_HANDLE task, PXONLINE_MATCH_SEARCHRESULT **results, DWORD *count)
{
	(void)task;
	if (results)
		*results = NULL;
	if (count)
		*count = 0;
	return port_offline_failure;
}

HRESULT __stdcall XOnlineMatchSearchParse(PXONLINE_MATCH_SEARCHRESULT result, DWORD attribute_count, const XONLINE_ATTRIBUTE_SPEC *specs, void *values) { (void)result; (void)attribute_count; (void)specs; (void)values; return port_offline_failure; }
HRESULT __stdcall XOnlineMatchSessionCreate(DWORD public_filled, DWORD public_open, DWORD private_filled, DWORD private_open, DWORD attribute_count, const PXONLINE_ATTRIBUTE attributes, HANDLE event, PXONLINETASK_HANDLE task) { (void)public_filled; (void)public_open; (void)private_filled; (void)private_open; (void)attribute_count; (void)attributes; (void)event; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineMatchSessionUpdate(XNKID session, DWORD public_filled, DWORD public_open, DWORD private_filled, DWORD private_open, DWORD attribute_count, const PXONLINE_ATTRIBUTE attributes, HANDLE event, PXONLINETASK_HANDLE task) { (void)session; (void)public_filled; (void)public_open; (void)private_filled; (void)private_open; (void)attribute_count; (void)attributes; (void)event; PORT_NO_TASK(task); }

HRESULT __stdcall XOnlineMatchSessionGetInfo(XONLINETASK_HANDLE task, XNKID *session, XNKEY *key)
{
	(void)task;
	port_clear(session, sizeof(*session));
	port_clear(key, sizeof(*key));
	return port_offline_failure;
}

HRESULT __stdcall XOnlineMatchSessionDelete(XNKID session, HANDLE event, PXONLINETASK_HANDLE task) { (void)session; (void)event; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineMatchSessionFindFromID(XNKID session, HANDLE event, PXONLINETASK_HANDLE task) { (void)session; (void)event; PORT_NO_TASK(task); }

/* statistics and arbitration */
HRESULT __stdcall XOnlineStatRead(DWORD count, XONLINE_STAT_SPEC *specs, HANDLE event, PXONLINETASK_HANDLE task) { (void)count; (void)specs; (void)event; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineStatReadGetResult(XONLINETASK_HANDLE task, DWORD count, XONLINE_STAT_SPEC *specs, DWORD extra_size, BYTE *extra) { (void)task; (void)count; (void)specs; (void)extra_size; (void)extra; return port_offline_failure; }
HRESULT __stdcall XOnlineStatWrite(DWORD count, const XONLINE_STAT_SPEC *specs, HANDLE event, PXONLINETASK_HANDLE task) { (void)count; (void)specs; (void)event; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineStatWriteGetResult(XONLINETASK_HANDLE task, HANDLE *result, PXONLINE_STAT_ATTACHMENT_REFERENCE *references, DWORD *count) { (void)task; (void)result; (void)references; (void)count; return port_offline_failure; }

HRESULT __stdcall XOnlineArbitrationCreateRoundID(ULONGLONG *round)
{
	if (round)
		*round = 0;
	return port_offline_failure;
}

HRESULT __stdcall XOnlineArbitrationRegister(const XONLINE_ARB_ID *id, DWORD seconds, DWORD flags, HANDLE event, PXONLINETASK_HANDLE task) { (void)id; (void)seconds; (void)flags; (void)event; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineArbitrationExtendRound(const XONLINE_ARB_ID *id, DWORD seconds, HANDLE event, PXONLINETASK_HANDLE task) { (void)id; (void)seconds; (void)event; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineArbitrationReport(const XONLINE_ARB_ID *id, DWORD count, const XONLINE_STAT_PROC *procedures, const void *null, DWORD flags, HANDLE event, PXONLINETASK_HANDLE task) { (void)id; (void)count; (void)procedures; (void)null; (void)flags; (void)event; PORT_NO_TASK(task); }

/* storage. Reached offline: XOnlineStorageCreateServerPath, before the
   sign-in test (function_b4120); its failure makes the helper return its
   error 1 without starting a task */
HRESULT __stdcall XOnlineStorageCreateServerPath(DWORD facility, ULONGLONG user, ULONGLONG team, const WCHAR *name, WCHAR *path, DWORD *path_size)
{
	(void)facility; (void)user; (void)team; (void)name; (void)path; (void)path_size;
	return port_offline_failure;
}

HRESULT __stdcall XOnlineStorageDownload(DWORD facility, DWORD user, const WCHAR *path, const char *directory, DWORD zero4, DWORD zero5, PXONLINETASK_HANDLE task) { (void)facility; (void)user; (void)path; (void)directory; (void)zero4; (void)zero5; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineStorageDownloadToMemory(DWORD facility, DWORD user, const WCHAR *path, BYTE *buffer, DWORD size, DWORD zero5, DWORD zero6, PXONLINETASK_HANDLE task) { (void)facility; (void)user; (void)path; (void)buffer; (void)size; (void)zero5; (void)zero6; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineStorageDownloadToMemoryGetResults(XONLINETASK_HANDLE task, BYTE **data, DWORD *received_size, DWORD *total_size, ULONGLONG *owner, FILETIME *created) { (void)task; (void)data; (void)received_size; (void)total_size; (void)owner; (void)created; return port_offline_failure; }
HRESULT __stdcall XOnlineStorageUploadByServerPath(DWORD facility, DWORD user, const WCHAR *path, FILETIME expiration, const char *directory, DWORD zero5, DWORD zero6, PXONLINETASK_HANDLE task) { (void)facility; (void)user; (void)path; (void)expiration; (void)directory; (void)zero5; (void)zero6; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineStorageUploadFromMemory(DWORD facility, DWORD user, const WCHAR *path, FILETIME expiration, const BYTE *buffer, DWORD size, DWORD zero6, DWORD zero7, PXONLINETASK_HANDLE task) { (void)facility; (void)user; (void)path; (void)expiration; (void)buffer; (void)size; (void)zero6; (void)zero7; PORT_NO_TASK(task); }

HRESULT __stdcall XOnlineStorageGetProgress(XONLINETASK_HANDLE task, DWORD *hundredths, const void *null2, const void *null3)
{
	(void)task; (void)null2; (void)null3;
	if (hundredths)
		*hundredths = 0;
	return port_offline_failure;
}

/* feedback and downloadable content */
HRESULT __stdcall XOnlineFeedbackSend(DWORD user, XUID target, XONLINE_FEEDBACK_TYPE type, const XONLINE_FEEDBACK_PARAMS *parameters, HANDLE event, PXONLINETASK_HANDLE task) { (void)user; (void)target; (void)type; (void)parameters; (void)event; PORT_NO_TASK(task); }
HRESULT __stdcall XOnlineOfferingIsNewContentAvailable(DWORD categories, HANDLE event, PXONLINETASK_HANDLE task) { (void)categories; (void)event; PORT_NO_TASK(task); }

/* the server list query, which online_result_cache.cpp declares itself
   (ten arguments, the task last) */
extern "C" HRESULT __stdcall XOnlineQuerySearch(DWORD procedure, DWORD query,
	DWORD flags, DWORD maximum_results, DWORD attribute_count,
	const void *attributes, DWORD parameter_count, const void *parameters,
	void *event, void **task)
{
	(void)procedure; (void)query; (void)flags; (void)maximum_results; (void)attribute_count;
	(void)attributes; (void)parameter_count; (void)parameters; (void)event;
	if (task)
		*task = NULL;
	return port_offline_failure;
}

extern "C" HRESULT __stdcall XOnlineQuerySearchGetResults(void *task,
	DWORD *returned_size, DWORD *count, DWORD *buffer_size, void *buffer)
{
	(void)task; (void)buffer_size; (void)buffer;
	if (returned_size)
		*returned_size = 0;
	if (count)
		*count = 0;
	return port_offline_failure;
}

#undef PORT_NO_TASK

/* ---- voice ------------------------------------------------------------- */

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

/* these two fail: success would set voice_mail_active, which only the
   callbacks this stand-in never makes would clear */
HRESULT __stdcall XHVEngine::VoiceMailPlay(DWORD port, DWORD size, const BYTE *data, BOOL force) { (void)port; (void)size; (void)data; (void)force; return E_FAIL; }
HRESULT __stdcall XHVEngine::VoiceMailRecord(DWORD port, DWORD maximum_time, DWORD buffer_size, BYTE *buffer) { (void)port; (void)maximum_time; (void)buffer_size; (void)buffer; return E_FAIL; }

HRESULT __stdcall XHVEngine::VoiceMailStop(DWORD port) { (void)port; return S_OK; }
HRESULT __stdcall XHVEngine::DoWork(void) { return S_OK; }
unsigned long __stdcall XHVEngine::Release(void) { return 0; }
