/* port: checks that the stand-ins in online_offline.cpp and
   online_service_offline.cpp answer as the notes in port/platform/xtl_net.h,
   xonline.h and xhv.h say. Built as a game file is built (port/probe.py's
   command with the __fastcall default), so every call below goes through the same
   decorated name a game object uses. build_test.py builds, links and runs
   it; it prints one line per failed check and exits nonzero on any.
   Built with PORT_ONLINE_NATIVE, it leaves out most checks of the native
   families (online_native_test.cpp checks those) and checks that sign-in
   without accounts and the remaining stand-ins still answer offline. It also
   checks the stand-ins' record of online service calls, which
   online_service_test.cpp reads (online_service_calls.h names them).
   Start at main() for the order of the tests. sign_in() resets the record.
   The service tests add to it until whole_record() checks it and clears it. */

#include "xhv.h"
#include <stdio.h>
#include <string.h>

#include "online_service_calls.h"
#include "test_checks.h"

/* how often the record says the function was called (0: not in it) */
static unsigned long recorded(const void *function)
{
	const void *functions[RECORD_CAPACITY];
	unsigned long counts[RECORD_CAPACITY];
	int count = port_online_offline_calls(functions, counts, RECORD_CAPACITY, 0);
	for (int i = 0; i < count && i < RECORD_CAPACITY; i++)
		if (functions[i] == function)
			return counts[i];
	return 0;
}

#if defined(__ELF__) && !defined(PORT_ONLINE_NATIVE)
extern "C" int __cdecl pthread_create(unsigned long *, const void *, void *(__cdecl *)(void *), void *);
extern "C" int __cdecl pthread_join(unsigned long, void **);

static void *__cdecl record_calls(void *)
{
	BYTE bytes[8];
	for (int i = 0; i < 50000; i++)
	{
		XOnlineGetNatType();
		XNetRandom(bytes, sizeof(bytes));
	}
	return NULL;
}

static void two_callers(void)
{
	unsigned long thread;
	bool started = pthread_create(&thread, NULL, record_calls, NULL) == 0;
	record_calls(NULL);
	check(started && pthread_join(thread, NULL) == 0 &&
		recorded((const void *)&XOnlineGetNatType) == 100000, "two callers leave one exact count");
	port_online_offline_calls(NULL, NULL, 0, 1);
}
#endif

/* random bytes: never 8 zero bytes, and they change */
static void random_bytes(void)
{
	BYTE previous[8], buffer[8];
	memset(previous, 0, sizeof(previous));
	int zero_buffers = 0, repeats = 0;
	for (int i = 0; i < 100000; i++)
	{
		memset(buffer, 0, sizeof(buffer));
		XNetRandom(buffer, sizeof(buffer));
		zero_buffers += all_zero(buffer, sizeof(buffer));
		repeats += memcmp(buffer, previous, sizeof(buffer)) == 0;
		memcpy(previous, buffer, sizeof(buffer));
	}
	check(zero_buffers == 0, "XNetRandom never all zero");
	check(repeats == 0, "XNetRandom changes");
	/* exactly count bytes: the one after them is left alone */
	BYTE odd[4] = { 0, 0, 0, 0x5a };
	XNetRandom(odd, 3);
	check(odd[3] == 0x5a, "XNetRandom writes count bytes only");
}

#ifndef PORT_ONLINE_NATIVE
static const DWORD LOOPBACK_NETWORK_ORDER = 0x0100007f;
enum { XNET_CONNECTED = 2, IPV4_SOCKET_ADDRESS_BYTES = 16, SHUTDOWN_BOTH = 2 };

/* no address, no key and no connection, and nothing starts */
static void secure_layer(void)
{
	XNADDR address;
	memset(&address, 0xff, sizeof(address));
	DWORD flags = XNetGetTitleXnAddr(&address);
	check(flags == XNET_GET_XNADDR_NONE, "no title address");
	XNKID kid;
	XNKEY key;
	memset(&kid, 0xff, sizeof(kid));
	memset(&key, 0xff, sizeof(key));
	int result = XNetCreateKey(&kid, &key);
	check(result != 0 && all_zero(&kid, sizeof(kid)) && all_zero(&key, sizeof(key)),
		"XNetCreateKey fails and clears");
	IN_ADDR in;
	in.s_addr = LOOPBACK_NETWORK_ORDER;
	check(XNetConnect(in) != 0, "XNetConnect fails");
	check(XNetUnregisterInAddr(in) != 0, "no connection to close");
	check(XNetGetConnectStatus(in) != XNET_CONNECTED, "not connected");
	check(XNetStartup(NULL) != 0, "XNetStartup fails");
	/* The offline service lookup fails and returns no result.
	   The native lookup returns a completed probe that contacted no
	   target. online_native_test.cpp checks that case. */
	XNQOS *qos = (XNQOS *)1;
	check(XNetQosServiceLookup(0, 0, &qos) != 0 && qos == NULL, "QoS lookup fails");
	check(XNetQosRelease(NULL) == 0, "QoS release");
}

/* Checks that sockets never start: start-up fails, clean-up succeeds and the
   socket calls below fail with -1. They pass 5 as any socket number. The
   stand-ins ignore it. */
static void socket_calls(void)
{
	WSADATA data;
	memset(&data, 0xab, sizeof(data));
	check(WSAStartup(MAKEWORD(2, 0), &data) != 0 && data.port_unused00 == 0, "WSAStartup fails and clears");
	check(WSACleanup() == 0, "WSACleanup");
	DWORD argument = 1;
	char bytes[4] = { 0, 0, 0, 0 };
	int length = (int)sizeof(bytes);
	check(ioctlsocket(5, FIONBIO, &argument) == -1, "ioctlsocket fails");
	check(bind(5, NULL, IPV4_SOCKET_ADDRESS_BYTES) == -1, "bind fails");
	check(connect(5, NULL, IPV4_SOCKET_ADDRESS_BYTES) == -1, "connect fails");
	check(send(5, bytes, 4, 0) == -1, "send fails");
	check(recv(5, bytes, 4, 0) == -1, "recv fails");
	check(sendto(5, bytes, 4, 0, NULL, IPV4_SOCKET_ADDRESS_BYTES) == -1, "sendto fails");
	check(recvfrom(5, bytes, 4, 0, NULL, &length) == -1, "recvfrom fails");
	check(setsockopt(5, SOL_SOCKET, SO_BROADCAST, bytes, 4) == -1, "setsockopt fails");
	check(getsockopt(5, SOL_SOCKET, SO_RCVBUF, bytes, &length) == -1, "getsockopt fails");
	check(shutdown(5, SHUTDOWN_BOTH) == -1, "shutdown fails");
	check(closesocket(5) == -1, "closesocket fails");
}

/* Check the reason for a failed socket creation before any other socket call. */
static void check_socket_creation(void)
{
	check(socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP) == -1, "socket fails");
	check(WSAGetLastError() != WSAEWOULDBLOCK, "not would-block");
}
#endif

static void byte_order_and_sets(void)
{
	check(htonl(0x01020304UL) == 0x04030201UL, "htonl");
	check(htons(0x1234) == 0x3412, "htons");
#ifndef PORT_ONLINE_NATIVE
	fd_set write_set;
	fd_set error_set;
	memset(&write_set, 0, sizeof(write_set));
	memset(&error_set, 0, sizeof(error_set));
	timeval timeout = {0, 0};
	FD_SET(7, &write_set);
	FD_SET(7, &write_set);
	FD_SET(9, &error_set);
	check(write_set.port_count == 1 && FD_ISSET(7, &write_set) && !FD_ISSET(9, &write_set), "console FD_SET");
	check(select(0, NULL, &write_set, &error_set, &timeout) == -1, "select fails");
	fd_set full = {};
	for (long i = 0; i <= PORT_FD_CAPACITY; ++i)
		FD_SET(i, &full);
	const int last = PORT_FD_CAPACITY - 1;
	check(full.port_count == 64 && full.port_sockets[last] == last, "console FD_SET stops at 64 sockets");
#endif
}

/* Checks the rest of the secure network layer. Clean-up succeeds. Key
   registration and release fail. The address calls fail and clear what they
   hand back. The QoS lookup fails with no result, and QoS listening fails.
   secure_layer() checks XNetCreateKey and the connection calls. A native
   build checks only XNetTsAddrToInAddr here. */
static void secure_layer_clears(void)
{
	XNKID kid;
	XNADDR address;
	IN_ADDR in;
	memset(&kid, 0, sizeof(kid));
	memset(&address, 0, sizeof(address));
#ifndef PORT_ONLINE_NATIVE
	XNKEY key = {};
	check(XNetCleanup() == 0, "XNetCleanup");
	check(XNetRegisterKey(&kid, &key) != 0, "XNetRegisterKey fails");
	check(XNetUnregisterKey(&kid) != 0, "XNetUnregisterKey fails");
	in.s_addr = 0xffffffffUL;
	check(XNetXnAddrToInAddr(&address, &kid, &in) != 0 && in.s_addr == 0, "XNetXnAddrToInAddr fails and clears");
	XNADDR back;
	XNKID back_kid;
	memset(&back, 0xff, sizeof(back));
	memset(&back_kid, 0xff, sizeof(back_kid));
	in.s_addr = LOOPBACK_NETWORK_ORDER;
	int result = XNetInAddrToXnAddr(in, &back, &back_kid);
	check(result != 0 && all_zero(&back, sizeof(back)) && all_zero(&back_kid, sizeof(back_kid)),
		"XNetInAddrToXnAddr fails and clears");
#endif
	in.s_addr = 0xffffffffUL;
	check(XNetTsAddrToInAddr(&address, 0, &kid, &in) != 0 && in.s_addr == 0, "XNetTsAddrToInAddr fails and clears");
#ifndef PORT_ONLINE_NATIVE
	const XNADDR *addresses[1] = { &address };
	const XNKID *kids[1] = { &kid };
	const XNKEY *keys[1] = { &key };
	XNQOS *qos = (XNQOS *)1;
	check(XNetQosLookup(1, addresses, kids, keys, 0, 0, 0, 8, 0, 0, 0, &qos) != 0 && qos == NULL, "QoS lookup fails, no result");
	check(XNetQosListen(&kid, NULL, 0, 0, XNET_QOS_LISTEN_RELEASE) != 0, "QoS listen fails");
#endif
}

/* Checks that a task-starting call fails and clears the task handle.
   The call must pass &task_, the handle that the macro declares. It starts
   as -1, so a call that leaves it untouched fails the check. */
#define CHECK_NO_TASK(call, what) \
	do { XONLINETASK_HANDLE task_ = (XONLINETASK_HANDLE)-1; HRESULT result_ = (call); \
		check(FAILED(result_) && task_ == NULL, what); } while (0)

/* sign-in, and the record of the calls: empty after a reset, and each call counted
   under its own name, in the order of the first calls */
static void sign_in(void)
{
	port_online_offline_calls(NULL, NULL, 0, 1);
	check(port_online_offline_calls(NULL, NULL, 0, 0) == 0, "the record is empty after a reset");
	XONLINE_USER users[16];
	memset(users, 0xab, sizeof(users));
	DWORD count = 123;
	check(XOnlineGetUsers(users, &count) == S_OK && count == 0, "XOnlineGetUsers: S_OK, 0");
	check(users[0].hr == (HRESULT)0xabababab, "XOnlineGetUsers writes no user");
	check(XOnlineGetLogonUsers() == NULL, "no logon users");
#ifndef PORT_ONLINE_NATIVE
	check(FAILED(XOnlineStartup(NULL)), "XOnlineStartup fails");
#endif
	CHECK_NO_TASK(XOnlineLogon(users, NULL, 0, NULL, &task_), "logon fails, no task");
	CHECK_NO_TASK(XOnlineLogon(users, NULL, 0, NULL, &task_), "logon fails again, no task");
	{
		const void *first[3];
		unsigned long counts[3];
		check(port_online_offline_calls(first, counts, 3, 0) == 3 && first[0] == (const void *)&XOnlineGetUsers &&
			counts[0] == 1 && first[1] == (const void *)&XOnlineGetLogonUsers &&
			first[2] == (const void *)&XOnlineLogon && counts[2] == 2,
			"the record: XOnlineGetUsers, XOnlineGetLogonUsers, then XOnlineLogon twice");
	}
}

/* Checks some calls of several services: each fails or answers "none".
   The order of these calls is not checked. The functions below check the
   remaining calls, grouped by service. */
static void first_service_calls(void)
{
	CHECK_NO_TASK(XOnlineFriendsStartup(NULL, &task_), "friends start-up fails, no task");
	XUID nobody;
	memset(&nobody, 0, sizeof(nobody));
	CHECK_NO_TASK(XOnlineFeedbackSend(0, nobody, XONLINE_FEEDBACK_POS_SESSION, NULL, NULL, &task_), "feedback fails, no task");
	CHECK_NO_TASK(XOnlineMatchSearch(1, 50, 0, NULL, XOnlineMatchSearchResultsLen(50, 7, NULL), NULL, &task_), "search fails, no task");
	void *query_task = (void *)-1;
	check(XOnlineQuerySearch(0xaaaa, 1, 0, 8, 4, NULL, 0, NULL, NULL, &query_task) < 0 && query_task == NULL, "query search fails, no task");
	WCHAR path[64];
	DWORD path_size = 64;
	check(XOnlineStorageCreateServerPath(0, 0, 0, NULL, path, &path_size) < 0, "storage path fails");
	WCHAR name[32];
	check(FAILED(XOnlineFriendsGetTitleName(0, 0, 32, name)), "title name fails");
	XONLINE_LOGON_STATE state;
	check(FAILED(XOnlineSaveLogonState(&state)), "no saved logon");
	XONLINE_ACCEPTED_GAMEINVITE invite;
	check(FAILED(XOnlineFriendsGetAcceptedGameInvite(&invite)), "no accepted invitation");
	XONLINE_NOTIFICATION_EX_INFO info;
	DWORD state_flags;
	check(!XOnlineGetNotificationEx(0, &info, &state_flags), "no notification");
	check(XOnlineGetNatType() == 0, "NAT type 0");
	XONLINE_MSG_HANDLE message = (XONLINE_MSG_HANDLE)-1;
	check(FAILED(XOnlineMessageCreate(0, 0, 0, 0, 0, 0, &message)) && message == NULL, "message create fails");
	ULONGLONG round = 5;
	check(FAILED(XOnlineArbitrationCreateRoundID(&round)) && round == 0, "round id fails");
}

/* In the service groups below, clean-up, task close and message destroy
   succeed. The other calls fail or answer "none". */

/* sign-in and tasks */
static void tasks(void)
{
	XONLINETASK_HANDLE none = NULL;
#ifndef PORT_ONLINE_NATIVE
	check(XOnlineCleanup() == S_OK, "XOnlineCleanup");
#endif
	check(FAILED(XOnlineLogonTaskGetResults(none)), "logon results fail");
	CHECK_NO_TASK(XOnlineChangeLogonUsers(NULL, NULL, &task_), "change logon users: no task");
	HRESULT results[4];
	check(FAILED(XOnlineChangeLogonUsersTaskGetResults(none, results)), "change logon results fail");
	XONLINE_SERVICE_INFO info;
	memset(&info, 0xff, sizeof(info));
	check(FAILED(XOnlineGetServiceInfo(0, &info)) && info.serviceIP.s_addr == 0, "service info fails and clears");
	check(!XOnlineTitleIdIsSameTitle(0), "never this title");
	check(!XOnlineTitleIdIsSamePublisher(0), "never this publisher");
	check(FAILED(XOnlineTitleUpdate(0)), "a title update fails and comes back");
	check(FAILED(XOnlineTaskContinue(none)), "task continue fails");
	check(XOnlineTaskClose(none) == S_OK, "task close");
}

/* friends and invitations */
static void friends(void)
{
	XUID xuid;
	XNKID session;
	XONLINE_FRIEND friend_;
	XONLINETASK_HANDLE none = NULL;
	XONLINE_MSG_HANDLE no_message = NULL;
	memset(&xuid, 0, sizeof(xuid));
	memset(&session, 0, sizeof(session));
	memset(&friend_, 0, sizeof(friend_));
	CHECK_NO_TASK(XOnlineFriendsEnumerate(0, NULL, &task_), "friends enumerate: no task");
	check(FAILED(XOnlineFriendsEnumerateFinish(none)), "friends enumerate finish fails");
	check(XOnlineFriendsGetLatest(0, 100, &friend_) == 0, "no friends");
	check(FAILED(XOnlineFriendsRemove(0, &friend_)), "friend remove fails");
	check(FAILED(XOnlineFriendsAnswerRequest(0, &friend_, (XONLINE_REQUEST_ANSWER_TYPE)0)), "friend answer fails");
	check(FAILED(XOnlineFriendsRevokeGameInvite(0, session, 1, &friend_)), "taking back a friend's invitation fails");
	check(FAILED(XOnlineFriendsAnswerGameInvite(0, &friend_, (XONLINE_GAMEINVITE_ANSWER_TYPE)0)), "friend invite answer fails");
	check(FAILED(XOnlineFriendsJoinGame(0, &friend_)), "friend join fails");
	CHECK_NO_TASK(XOnlineFriendsRequestEx(0, xuid, no_message, NULL, &task_), "friend request: no task");
	CHECK_NO_TASK(XOnlineFriendsRequestByNameEx(0, "", no_message, NULL, &task_), "friend request by name: no task");
	CHECK_NO_TASK(XOnlineGameInviteAnswer(0, NULL, (XONLINE_PEER_ANSWER_TYPE)0, NULL, &task_), "invite answer: no task");
	CHECK_NO_TASK(XOnlineGameInviteSend(0, 1, &xuid, session, 0, no_message, NULL, &task_), "invite send: no task");
}

static void mute_lists(void)
{
	XUID xuid;
	DWORD count = 7;
	memset(&xuid, 0, sizeof(xuid));
	CHECK_NO_TASK(XOnlineMutelistStartup(NULL, &task_), "mute list start-up: no task");
	CHECK_NO_TASK(XOnlineMutelistGet(0, 250, NULL, &task_, NULL, &count), "mute list get: no task");
	check(count == 0, "mute list empty");
	check(FAILED(XOnlineMutelistAdd(0, xuid)), "mute add fails");
	check(FAILED(XOnlineMutelistRemove(0, xuid)), "mute remove fails");
}

/* presence and notifications */
static void presence(void)
{
	XUID xuid;
	XNKID session;
	XONLINETASK_HANDLE none = NULL;
	memset(&xuid, 0, sizeof(xuid));
	memset(&session, 0, sizeof(session));
	CHECK_NO_TASK(XOnlinePresenceInit(0, NULL, &task_), "presence init: no task");
	check(FAILED(XOnlinePresenceAdd(none, 0, 1, &xuid)), "presence add fails");
	check(FAILED(XOnlinePresenceSubmit(none)), "presence submit fails");
	check(FAILED(XOnlinePresenceGetLatest(none, 0, 0, NULL)), "presence latest fails");
	check(FAILED(XOnlinePresenceClear(none)), "presence clear fails");
	check(FAILED(XOnlineNotificationSetState(0, 0, session, 0, NULL)), "notification state fails");
}

static void messages(void)
{
	XUID xuid;
	XONLINETASK_HANDLE none = NULL;
	XONLINE_MSG_HANDLE no_message = NULL;
	DWORD count = 7;
	BYTE bytes[16];
	memset(&xuid, 0, sizeof(xuid));
	check(FAILED(XOnlineMessageEnumerate(0, NULL, &count)) && count == 0, "no messages");
	check(FAILED(XOnlineMessageDelete(0, 1, FALSE)), "message delete fails");
	CHECK_NO_TASK(XOnlineMessageDetails(0, 1, 0, 0, NULL, &task_), "message details: no task");
	DWORD size = 0;
	check(FAILED(XOnlineMessageDetailsGetResultsProperty(none, 0, sizeof(bytes), bytes, &size, NULL)), "message property fails");
	CHECK_NO_TASK(XOnlineMessageDownloadAttachmentToMemory(none, 0, bytes, sizeof(bytes), NULL, &task_), "attachment download: no task");
	check(FAILED(XOnlineMessageDownloadAttachmentToMemoryGetResults(none, NULL, NULL, NULL)), "attachment results fail");
	check(FAILED(XOnlineMessageSetProperty(no_message, 0, 0, NULL, 0)), "message property set fails");
	CHECK_NO_TASK(XOnlineMessageSend(0, no_message, 1, &xuid, NULL, &task_), "message send: no task");
	check(XOnlineMessageDestroy(no_message) == S_OK, "message destroy");
}

static void clans(void)
{
	XUID xuid;
	XONLINETASK_HANDLE none = NULL;
	XONLINE_MSG_HANDLE no_message = NULL;
	DWORD count = 7;
	memset(&xuid, 0, sizeof(xuid));
	CHECK_NO_TASK(XOnlineTeamCreate(0, NULL, NULL, 50, NULL, &task_), "clan create: no task");
	CHECK_NO_TASK(XOnlineTeamDelete(0, xuid, NULL, &task_), "clan delete: no task");
	CHECK_NO_TASK(XOnlineTeamEnumerateByUserXUID(0, xuid, NULL, &task_), "clan enumerate: no task");
	check(FAILED(XOnlineTeamEnumerateGetResults(none, &count, NULL)) && count == 0, "no clans");
	check(FAILED(XOnlineTeamGetDetails(none, xuid, NULL)), "clan details fail");
	CHECK_NO_TASK(XOnlineTeamMembersEnumerate(0, xuid, 0, NULL, &task_), "clan members: no task");
	count = 7;
	check(FAILED(XOnlineTeamMembersEnumerateGetResults(none, &count, NULL)) && count == 0, "no clan members");
	check(FAILED(XOnlineTeamMemberGetDetails(none, xuid, NULL)), "clan member details fail");
	CHECK_NO_TASK(XOnlineTeamMemberSetProperties(0, xuid, xuid, NULL, NULL, &task_), "clan member set: no task");
	CHECK_NO_TASK(XOnlineTeamMemberRemove(0, xuid, xuid, NULL, &task_), "clan member remove: no task");
	CHECK_NO_TASK(XOnlineTeamMemberRecruit(0, xuid, xuid, NULL, no_message, NULL, &task_), "clan recruit: no task");
	CHECK_NO_TASK(XOnlineTeamMemberRecruitByName(0, xuid, "", NULL, no_message, NULL, &task_), "clan recruit by name: no task");
	CHECK_NO_TASK(XOnlineTeamMemberAnswerRecruit(0, xuid, (XONLINE_PEER_ANSWER_TYPE)0, NULL, &task_), "clan recruit answer: no task");
}

static void matchmaking(void)
{
	XNKID session;
	XNKEY key;
	XONLINETASK_HANDLE none = NULL;
	DWORD count = 7;
	memset(&session, 0, sizeof(session));
	memset(&key, 0xff, sizeof(key));
	check(XOnlineMatchSearchResultsLen(50, 7, NULL) == 0, "search results size 0");
	PXONLINE_MATCH_SEARCHRESULT *found = (PXONLINE_MATCH_SEARCHRESULT *)1;
	check(FAILED(XOnlineMatchSearchGetResults(none, &found, &count)) && found == NULL && count == 0, "no search results");
	check(FAILED(XOnlineMatchSearchParse(NULL, 0, NULL, NULL)), "search parse fails");
	CHECK_NO_TASK(XOnlineMatchSessionCreate(0, 8, 0, 0, 0, NULL, NULL, &task_), "session create: no task");
	CHECK_NO_TASK(XOnlineMatchSessionUpdate(session, 0, 8, 0, 0, 0, NULL, NULL, &task_), "session update: no task");
	XNKID got_session;
	memset(&got_session, 0xff, sizeof(got_session));
	check(FAILED(XOnlineMatchSessionGetInfo(none, &got_session, &key)) && got_session.ab[0] == 0 && key.ab[15] == 0, "session info fails and clears");
	CHECK_NO_TASK(XOnlineMatchSessionDelete(session, NULL, &task_), "session delete: no task");
	CHECK_NO_TASK(XOnlineMatchSessionFindFromID(session, NULL, &task_), "session find: no task");
}

/* statistics and arbitration */
static void statistics(void)
{
	XONLINETASK_HANDLE none = NULL;
	CHECK_NO_TASK(XOnlineStatRead(0, NULL, NULL, &task_), "stat read: no task");
	check(FAILED(XOnlineStatReadGetResult(none, 0, NULL, 0, NULL)), "stat read results fail");
	CHECK_NO_TASK(XOnlineStatWrite(0, NULL, NULL, &task_), "stat write: no task");
	check(FAILED(XOnlineStatWriteGetResult(none, NULL, NULL, NULL)), "stat write results fail");
	CHECK_NO_TASK(XOnlineArbitrationRegister(NULL, 60, 0, NULL, &task_), "arbitration register: no task");
	CHECK_NO_TASK(XOnlineArbitrationExtendRound(NULL, 60, NULL, &task_), "arbitration extend: no task");
	CHECK_NO_TASK(XOnlineArbitrationReport(NULL, 0, NULL, NULL, 0, NULL, &task_), "arbitration report: no task");
}

/* storage, feedback and downloadable content */
static void storage(void)
{
	FILETIME when;
	XONLINETASK_HANDLE none = NULL;
	BYTE bytes[16];
	memset(&when, 0, sizeof(when));
	WCHAR path[8] = { 0 };
	CHECK_NO_TASK(XOnlineStorageDownload(0, 0, path, "", 0, 0, &task_), "storage download: no task");
	CHECK_NO_TASK(XOnlineStorageDownloadToMemory(0, 0, path, bytes, sizeof(bytes), 0, 0, &task_), "storage download to memory: no task");
	check(FAILED(XOnlineStorageDownloadToMemoryGetResults(none, NULL, NULL, NULL, NULL, NULL)), "storage download results fail");
	CHECK_NO_TASK(XOnlineStorageUploadByServerPath(0, 0, path, when, "", 0, 0, &task_), "storage upload: no task");
	CHECK_NO_TASK(XOnlineStorageUploadFromMemory(0, 0, path, when, bytes, sizeof(bytes), 0, 0, &task_), "storage upload from memory: no task");
	DWORD hundredths = 7;
	check(FAILED(XOnlineStorageGetProgress(none, &hundredths, NULL, NULL)) && hundredths == 0, "storage progress fails at 0");
	CHECK_NO_TASK(XOnlineOfferingIsNewContentAvailable(0, NULL, &task_), "new content: no task");
}

/* the server list query's results */
static void server_list(void)
{
	DWORD count = 7;
	BYTE bytes[16];
	DWORD returned_size = 7, buffer_size = sizeof(bytes);
	check(XOnlineQuerySearchGetResults(NULL, &returned_size, &count, &buffer_size, bytes) < 0 && returned_size == 0 && count == 0, "query results fail, none");
}

#undef CHECK_NO_TASK

/* Checks that every online service stand-in is called at least once (the
   start-up and clean-up are not recorded), each under its own name. The 91
   is the number of rows in the table of online_service_calls.h. Change it
   when a recorded stand-in is added or removed. */
static void whole_record(void)
{
	const void *functions[RECORD_CAPACITY];
	int recorded_count = port_online_offline_calls(functions, NULL, RECORD_CAPACITY, 0);
	bool known = recorded_count <= RECORD_CAPACITY;
	for (int i = 0; i < recorded_count && i < RECORD_CAPACITY; i++)
		known = known && port_online_service_call_name(functions[i]) != NULL;
	check(recorded_count == port_online_service_call_count && port_online_service_call_count == 91 && known,
		"the record holds every online service stand-in, each once");
	check(recorded((const void *)&XOnlineLogon) == 2 && recorded((const void *)&XOnlineTaskClose) == 1 &&
		recorded((const void *)&XOnlineGetLogonUsers) == 1,
		"the record counts each call (XOnlineLogon twice)");
	check(port_online_offline_calls(NULL, NULL, 0, 1) == recorded_count && port_online_offline_calls(NULL, NULL, 0, 0) == 0,
		"a reset empties the record");
}

#ifndef PORT_ONLINE_NATIVE
/* Create the offline engine with zeroed parameters and report whether it succeeded. */
static bool create_offline_engine(XHVEngine **engine)
{
	XHV_RUNTIME_PARAMS parameters;
	memset(&parameters, 0, sizeof(parameters));
	*engine = NULL;
	return SUCCEEDED(XHVEngineCreate(&parameters, engine)) && *engine != NULL;
}

/* Checks that the offline voice engine starts, reports no headset or
   remote talkers, and refuses voice mail. With PORT_ONLINE_NATIVE,
   online_native_test.cpp checks the native engine. */
static void voice(void)
{
	XHVEngine *engine;
	check(create_offline_engine(&engine), "engine created");
	if (engine)
	{
		check(SUCCEEDED(engine->EnableProcessingMode(NULL)), "EnableProcessingMode");
		check(SUCCEEDED(engine->SetCallbackInterface(NULL)), "SetCallbackInterface");
		XHV_LOCAL_TALKER_STATUS status;
		status.communicatorStatus = XHV_VOICE_COMMUNICATOR_STATUS_INSERTED;
		engine->GetLocalTalkerStatus(0, &status);
		check(status.communicatorStatus == XHV_VOICE_COMMUNICATOR_STATUS_REMOVED, "no headset");
		DWORD count = 30;
		XUID talkers[30];
		check(SUCCEEDED(engine->GetRemoteTalkers(&count, talkers)) && count == 0, "no remote talkers");
		XUID nobody = {};
		check(!engine->IsTalking(nobody), "nobody talking");
		BYTE wave[32];
		check(FAILED(engine->VoiceMailPlay(0, sizeof(wave), wave, TRUE)), "voice mail play fails");
		check(FAILED(engine->VoiceMailRecord(0, 1000, sizeof(wave), wave)), "voice mail record fails");
		engine->DoWork();
		check(engine->Release() == 0, "release");
	}
}

/* every other engine method succeeds and does nothing */
static void voice_does_nothing(void)
{
	XHVEngine *engine;
	create_offline_engine(&engine);  /* voice() checks that this succeeds */
	if (engine)
	{
		XUID talker;
		XHV_VOICE_MASK mask;
		BYTE packet[16];
		memset(&talker, 0, sizeof(talker));
		memset(&mask, 0, sizeof(mask));
		memset(packet, 0, sizeof(packet));
		check(engine->SetMaxPlaybackStreamsCount(4) == S_OK, "SetMaxPlaybackStreamsCount");
		check(engine->RegisterLocalTalker(0) == S_OK, "RegisterLocalTalker");
		check(engine->SetProcessingMode(0, NULL) == S_OK, "SetProcessingMode");
		check(engine->SetVoiceMask(0, &mask) == S_OK, "SetVoiceMask");
		check(engine->RegisterRemoteTalker(talker) == S_OK, "RegisterRemoteTalker");
		check(engine->SetMixBinMapping(talker, 0, NULL) == S_OK, "SetMixBinMapping");
		check(engine->SetPlaybackPriority(talker, 0, 0) == S_OK, "SetPlaybackPriority");
		check(engine->SubmitIncomingVoicePacket(talker, packet, sizeof(packet)) == S_OK, "SubmitIncomingVoicePacket");
		check(engine->UnregisterRemoteTalker(talker) == S_OK, "UnregisterRemoteTalker");
		check(engine->VoiceMailStop(0) == S_OK, "VoiceMailStop");
		check(engine->UnregisterLocalTalker(0) == S_OK, "UnregisterLocalTalker");
		check(engine->DoWork() == S_OK, "DoWork");
	}
}
#endif

int __cdecl main(void)
{
#if defined(__ELF__) && !defined(PORT_ONLINE_NATIVE)
	two_callers();
#endif
	random_bytes();
#ifndef PORT_ONLINE_NATIVE
	check_socket_creation();
#endif
	byte_order_and_sets();
	secure_layer_clears();
#ifndef PORT_ONLINE_NATIVE
	check((XNetGetEthernetLinkStatus() & XNET_ETHERNET_LINK_ACTIVE) == 0, "no link");
	secure_layer();
	socket_calls();
	voice();
	voice_does_nothing();
#endif
	sign_in();
	first_service_calls();
	tasks();
	friends();
	mute_lists();
	presence();
	messages();
	clans();
	matchmaking();
	statistics();
	storage();
	server_list();
	whole_record();
	printf("%d of %d checks pass\n", checks - failures, checks);
	return failures != 0;
}
