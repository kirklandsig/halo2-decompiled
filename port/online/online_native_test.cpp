/* port: This file tests the native network, account and voice calls on the
   loopback interface. online_native.h names the files that answer them.
   Start with main for the order of the checks. Some checks are in the
   online_native_test_*.h files included below.

   The test makes the calls as the game does. It checks:
   - start-up, as transport_start_network_libraries 0x8d840 makes it;
   - the accounts, and a sign-in that finds no service;
   - the transport's datagram endpoints (UDP and the voice-and-data kind);
   - a TCP connection made without blocking and watched with select, as
     transport_endpoint_test_connection 0xb52b0 watches it;
   - the reasons WSAGetLastError gives;
   - the key, address and connection calls;
   - quality-of-service probes, in one process and between two, read as
     network_qos.cpp reads them;
   - a peer's datagrams between two processes: a session's host and a client
     joining it, each with its own port base. The host finds the client's
     console address and key identifier as transport_security_resolve_address
     0x7ab60 does;
   - what a stranger on the network can send: made-up senders, answers to
     probes nobody asked it, more than the game can read (outsiders);
   - probes on a network that loses datagrams;
   - broadcasts, and which port bases they reach;
   - the voice engine, driven as network_voice.cpp drives it, with the scripted
     headset and then the sound headset at both ends of one process;
   - a link with delay and loss (PORT_ONLINE_LAG), and the link going down.

   It is built as a game file is built, so every call goes through the
   decorated name a game object uses. online_native_test_host.c plays the far
   end of the TCP connection and sets the port's settings. build_test.py
   --native builds, links and runs the test. The test prints one line per
   failed check and exits nonzero if any counted check fails. On Windows
   the client clears its failure count after startup, so failures in that
   startup appear in the output but do not affect its exit status. */

#ifdef PORT_ONLINE_NATIVE

#include "xhv.h"   /* xonline.h comes with it */
#include "online_bytes.h"
#include "online_host.h"   /* the headset's push to talk and what was heard */
#include "test_checks.h"
#include "voice_speakers_test.h"
#include <stdio.h>
#include <string.h>

extern "C" {
int __attribute__((cdecl)) port_test_free_udp_port(unsigned short *port);
int __attribute__((cdecl)) port_test_listen(unsigned short *port);
int __attribute__((cdecl)) port_test_accept(int listener);
int __attribute__((cdecl)) port_test_echo(int s);
int __attribute__((cdecl)) port_test_close(int s);
int __attribute__((cdecl)) port_test_send_raw(unsigned short port, const void *data, int length);
int __attribute__((cdecl)) port_test_send_from(unsigned int host, unsigned short port, const void *data, int length, int times);
int __attribute__((cdecl)) port_test_interrupted_wait(int s, int milliseconds);
int __attribute__((cdecl)) port_test_codec_recovers(void);
int __attribute__((cdecl)) port_test_setenv(const char *name, const char *value);
int __attribute__((cdecl)) port_test_second(const void *state, int size);
int __attribute__((cdecl)) port_test_is_second(void *state, int size);
int __attribute__((cdecl)) port_test_wait_child(int child, int milliseconds);
void __attribute__((cdecl)) port_test_sleep(int milliseconds);
void __attribute__((cdecl)) port_test_clock(int own);
void __attribute__((cdecl)) port_test_server_clock(int own);
int __attribute__((cdecl)) port_test_server_streams(int streams);
int __attribute__((cdecl)) port_test_free_base(unsigned int *base);
void __attribute__((cdecl)) port_test_exit(int code);
int __attribute__((cdecl)) port_test_speech(const char *name, int rate);
int __attribute__((cdecl)) port_test_heard(const char *spoken, const char *heard, int skip, int word, int *later, int *alike, int *loud);
int __attribute__((cdecl)) port_test_sound_size(const char *name, int skip, int *sounding);
int __attribute__((cdecl)) port_test_pitch(const char *name, int skip);
void __attribute__((cdecl)) port_test_remove(const char *name);
int __attribute__((cdecl)) port_test_thread_stacks(const char *name, unsigned long *recording, unsigned long *playing);
int __attribute__((cdecl)) port_test_overflow_run(void);
}

/* the game's socket address (network_socket.cpp's s_socket_address) */
struct test_socket_address
{
	short family;
	WORD port;
	DWORD ipv4_address;
	WORD ipv6_address[8];
	DWORD scope;
};

/* The game passes only the first 16 bytes for IPv4 and all 28 for IPv6. */
static const int test_ipv4_size = 0x10;
static const int test_ipv6_size = 0x1c;
static const int test_ipv6_family = 0x17;

/* as transport_address_to_socket_address 0xb5470 builds an IPv4 one */
static test_socket_address test_ipv4(DWORD address, WORD port)
{
	test_socket_address result;
	memset(&result, 0, sizeof(result));
	result.family = AF_INET;
	result.port = htons(port);
	result.ipv4_address = htonl(address);
	return result;
}

static const DWORD test_loopback = 0x7f000001UL;

/* Returns true if the last socket error is nonzero and is neither
   WSAEWOULDBLOCK nor WSAEHOSTUNREACH, the two errors the game tests. */
static bool other_reason(void)
{
	int reason = WSAGetLastError();
	return reason != 0 && reason != WSAEWOULDBLOCK && reason != WSAEHOSTUNREACH;
}

/* waits up to about milliseconds for s to be readable; select's first
   argument is 0, as the game passes it */
static bool wait_readable(long s, int milliseconds)
{
	fd_set read_set;
	memset(&read_set, 0, sizeof(read_set));
	FD_SET(s, &read_set);
	timeval timeout = { milliseconds / 1000, (milliseconds % 1000) * 1000 };
	return select(0, &read_set, NULL, NULL, &timeout) == 1 && FD_ISSET(s, &read_set);
}

/* transport_endpoint_test_connection 0xb52b0's test, as it makes it, but
   waiting up to 10 milliseconds at each look: 1 when the connection is
   made, -1 when it failed, 0 when it is still being made */
static int test_connection(long s, int milliseconds)
{
	for (int waited = 0; waited <= milliseconds; waited += 10)
	{
		fd_set write_set;
		fd_set error_set;
		memset(&write_set, 0, sizeof(write_set));
		memset(&error_set, 0, sizeof(error_set));
		timeval timeout = { 0, 10000 };
		FD_SET(s, &write_set);
		FD_SET(s, &error_set);
		if (select(0, NULL, &write_set, &error_set, &timeout) == -1)
			return -1;
		if (FD_ISSET(s, &error_set))
			return -1;
		if (FD_ISSET(s, &write_set))
			return 1;
	}
	return 0;
}

static long nonblocking_socket(int family, int type, int protocol)
{
	long s = socket(family, type, protocol);
	DWORD argument = 1;
	if (s != -1 && ioctlsocket(s, FIONBIO, &argument) != 0)
	{
		closesocket(s);
		s = -1;
	}
	return s;
}

/* Returns true if the socket opened and bound to this game port.
   The caller owns the socket even on bind failure. Some tests keep
   it until cleanup, while the endpoint helpers close it at once. */
static bool bind_game_socket(long s, DWORD host, WORD port)
{
	const test_socket_address address = test_ipv4(host, port);
	return s != -1 && bind(s, (const sockaddr *)&address, test_ipv4_size) == 0;
}

#include "online_native_test_sockets.h"

static void keys(void)
{
	XNKID kid, kid2;
	XNKEY key, key2;
	memset(&kid, 0, sizeof(kid));
	memset(&key, 0, sizeof(key));
	check(XNetCreateKey(&kid, &key) == 0, "XNetCreateKey");
	check(XNetCreateKey(&kid2, &key2) == 0, "XNetCreateKey again");
	check(!all_zero(kid.ab, sizeof(kid.ab)) || !all_zero(key.ab, sizeof(key.ab)), "a key is not all zero");
	check(memcmp(&kid, &kid2, sizeof(kid)) != 0 && memcmp(&key, &key2, sizeof(key)) != 0, "two keys differ");

	/* transport_security_create_key 0x7a8a0 marks a system link key */
	kid.ab[0] = (BYTE)((kid.ab[0] & 0xf) | XNET_XNKID_SYSTEM_LINK);
	check(XNetRegisterKey(&kid, &key) == 0, "XNetRegisterKey");
	check(XNetRegisterKey(&kid, &key) == 0, "the same key twice (two of the game's entries)");
	check(XNetUnregisterKey(&kid) == 0, "XNetUnregisterKey, first");
	check(XNetUnregisterKey(&kid) == 0, "XNetUnregisterKey, second");
	check(XNetUnregisterKey(&kid) != 0, "XNetUnregisterKey of a key not registered");

	/* 8 keys (transport_start_network_libraries's count), not 9 */
	XNKID kids[9];
	XNKEY keys9[9];
	bool all = true;
	for (int i = 0; i < 9; i++)
	{
		memset(&kids[i], i + 1, sizeof(kids[i]));
		memset(&keys9[i], i + 1, sizeof(keys9[i]));
	}
	for (int i = 0; i < 8; i++)
		all = all && XNetRegisterKey(&kids[i], &keys9[i]) == 0;
	check(all, "8 keys registered");
	check(XNetRegisterKey(&kids[8], &keys9[8]) != 0, "a 9th is refused");
	check(XNetUnregisterKey(&kids[3]) == 0 && XNetRegisterKey(&kids[8], &keys9[8]) == 0, "released room is reused");
	all = true;
	for (int i = 0; i < 9; i++)
		if (i != 3)
			all = all && XNetUnregisterKey(&kids[i]) == 0;
	check(all, "every key released");
	check(XNetRegisterKey(NULL, &key) != 0 && XNetUnregisterKey(NULL) != 0 && XNetCreateKey(NULL, NULL) != 0, "no key: fails");
}

static void connections(void)
{
	/* the machine itself connects; an address that is not a peer's secure
	   one does not, and is not "connected" to
	   network_observer_answer_connect_request */
	IN_ADDR in;
	in.s_addr = htonl(test_loopback);
	check(XNetConnect(in) == 0 && XNetGetConnectStatus(in) == 2, "127.0.0.1 (the machine itself): connected");
	in.s_addr = htonl(0xc0000201UL);
	check(XNetConnect(in) != 0 && XNetGetConnectStatus(in) != 2, "a host address: not a peer's, not connected");
	in.s_addr = htonl(0x00010203UL);
	check(XNetConnect(in) != 0 && XNetGetConnectStatus(in) != 2, "an unknown secure address: not connected");
}

/* transport_start_network_libraries 0x8d840's start-up parameters */
static XNetStartupParams test_parameters(void)
{
	XNetStartupParams parameters;
	memset(&parameters, 0, sizeof(parameters));
	parameters.cfgSizeOfStruct = sizeof(parameters);
	parameters.cfgFlags = 0;
	parameters.cfgPrivatePoolSizeInPages = 12;
	parameters.cfgEnetReceiveQueueLength = 8;
	parameters.cfgIpFragMaxSimultaneous = 4;
	parameters.cfgIpFragMaxPacketDiv256 = 8;
	parameters.cfgSockMaxSockets = 24;
	parameters.cfgSockDefaultRecvBufsizeInK = 8;
	parameters.cfgSockDefaultSendBufsizeInK = 8;
	parameters.cfgKeyRegMax = 8;
	parameters.cfgSecRegMax = 40;
	parameters.cfgQosDataLimitDiv4 = 0xff;
	return parameters;
}

/* Starts the secure layer, or starts it anew so that it reads the settings again. Returns XNetStartup's result. */
static int restart_xnet(void)
{
	XNetStartupParams parameters = test_parameters();
	return XNetStartup(&parameters);
}

/* starts the network with this port base; an open QoS socket keeps its old port */
static void set_base(unsigned base)
{
	char text[16];
	sprintf(text, "%u", base);
	port_test_setenv("PORT_ONLINE_PORT_BASE", text);
	restart_xnet();
}

/* the console address the port gives a machine with a set host address (online_machines.cpp,
   port_own_address): its host address, the base in wPortOnline, and the
   two again as abEnet */
static XNADDR test_console_address(DWORD host, unsigned base)
{
	XNADDR address;
	memset(&address, 0, sizeof(address));
	const BYTE parts[6] = { (BYTE)(host >> 24), (BYTE)(host >> 16), (BYTE)(host >> 8), (BYTE)host,
		(BYTE)(base >> 8), (BYTE)base };
	memcpy(&address.ina, parts, sizeof(address.ina));
	memcpy(&address.wPortOnline, parts + sizeof(address.ina), sizeof(address.wPortOnline));
	memcpy(address.abEnet, parts, sizeof(address.abEnet));
	return address;
}

/* the game's byte swap (transport_title_address_update, transport_address_to_secure_xnet_ip) */
static DWORD byte_swap(DWORD v)
{
	return __builtin_bswap32(v);
}

/* transport_address_to_secure_xnet_ip 0x7aec0's test of a secure address, as
   the game holds it (byte-swapped): not 0 (transport_address_is_set), and its
   low byte, once swapped back, 0 */
static bool test_secure(IN_ADDR in)
{
	DWORD held = byte_swap(in.s_addr);
	return held != 0 && (BYTE)byte_swap(held) == 0;
}

static void startup(void)
{
	/* transport_start_network_libraries: link, then the three start-up calls, each 0 */
	check((XNetGetEthernetLinkStatus() & XNET_ETHERNET_LINK_ACTIVE) != 0, "the link is up (PORT_ONLINE_ADDRESS set)");
	check(restart_xnet() == 0, "XNetStartup with transport_start_network_libraries's parameters: 0");
	WSADATA data;
	memset(&data, 0xab, sizeof(data));
	check(WSAStartup(MAKEWORD(2, 0), &data) == 0 && data.port_unused00 == 0, "WSAStartup: 0, data cleared");
	DWORD online_parameters = 0;
	check(XOnlineStartup((XONLINE_STARTUP_PARAMS *)&online_parameters) == S_OK, "XOnlineStartup with a zeroed dword: 0");
	check(XOnlineGetLogonUsers() == NULL, "past its start-up the online service still answers offline");
}

/* the accounts and sign-in: PORT_ONLINE_ACCOUNTS, the account
   list as online_get_users 0x6c800 reads it, and a sign-in task as
   online_logon_add_user 0x6c8b0 starts it and online_logon_task_update 0x6c2a0
   drives it */
static void accounts(void)
{
	port_test_setenv("PORT_ONLINE_ACCOUNTS", NULL);
	static XONLINE_USER users[16];     /* static: accounts' frame stays small */
	memset(users, 0xab, sizeof(users));
	DWORD count = 7;
	check(XOnlineGetUsers(users, &count) == S_OK && count == 0 && users[0].hr == (HRESULT)0xabababab,
		"accounts: none without the setting (S_OK, 0), nothing written");
	static XONLINE_USER four[XONLINE_MAX_LOGON_USERS];
	memset(four, 0, sizeof(four));
	XONLINETASK_HANDLE task = (XONLINETASK_HANDLE)-1;
	check(FAILED(XOnlineLogon(four, NULL, 0, NULL, &task)) && task == NULL, "sign-in with no accounts: a failure, no task");

	/* names that do not read whole are left out: a symbol, an empty one, 16 characters */
	port_test_setenv("PORT_ONLINE_ACCOUNTS", "Player One,bad*name,,Sixteen chars xx,P2");
	memset(users, 0xab, sizeof(users));
	check(XOnlineGetUsers(users, &count) == S_OK && count == 2, "accounts: the two names that read whole");
	check(strcmp(users[0].szGamertag, "Player One") == 0 && strcmp(users[1].szGamertag, "P2") == 0,
		"their gamertags at +0xc, in the setting's order");
	check(users[0].xuid.qwUserID != 0 && users[1].xuid.qwUserID != 0 && users[0].xuid.qwUserID != users[1].xuid.qwUserID,
		"each id is not 0 (xuid_valid) and is its own");
	check((users[0].xuid.dwUserFlags & 3) == 0 && (users[0].dwUserOptions & XONLINE_USER_OPTION_REQUIRE_PASSCODE) == 0 &&
		users[0].hr == S_OK && all_zero(users[0].passcode, sizeof(users[0].passcode)),
		"no guest number, no pass code, S_OK at +0x6c");
	check(users[2].hr == (HRESULT)0xabababab, "nothing written past the accounts");
	static XONLINE_USER again[16];
	DWORD count_again = 0;
	check(XOnlineGetUsers(again, &count_again) == S_OK && count_again == 2 && again[0].xuid.qwUserID == users[0].xuid.qwUserID,
		"an account keeps its id");

	/* a user the machine does not have */
	memcpy(&four[1], &users[0], sizeof(four[1]));
	four[1].xuid.qwUserID ^= 1;
	check(FAILED(XOnlineLogon(four, NULL, 0, NULL, &task)) && task == NULL, "sign-in with a user not on the machine: a failure, no task");

	/* an account at controller 1's place, the others cleared, as online_logon_add_user passes them.
	   The services are two of the identifiers that online_get_service_ids 0x6c7a0 lists;
	   XOnlineLogon does not read them */
	memset(four, 0, sizeof(four));
	memcpy(&four[1], &users[1], sizeof(four[1]));
	DWORD services[2] = { 6, 0x14 };
	check(XOnlineLogon(four, services, 2, NULL, &task) == S_OK && task != NULL, "sign-in with an account: S_OK and a task");
	check(XOnlineTaskContinue(task) == XONLINETASK_S_RUNNING && XOnlineLogonTaskGetResults(task) == XONLINETASK_S_RUNNING,
		"at first the task runs (status 0: the online task screen waits)");
	port_test_sleep(1100);
	check(XOnlineLogonTaskGetResults(task) == XONLINETASK_S_RUNNING, "the results do not end it");
	check(XOnlineTaskContinue(task) == XONLINE_E_LOGON_CANNOT_ACCESS_SERVICE,
		"the first continue after the attempt's second ends it: no service");
	check(XOnlineLogonTaskGetResults(task) == XONLINE_E_LOGON_CANNOT_ACCESS_SERVICE,
		"the results then say the same (online_task_get_logon_status: status 4)");
	check(XOnlineGetLogonUsers() == NULL, "nobody is signed in");
	check(XOnlineTaskClose(task) == S_OK && FAILED(XOnlineTaskContinue(task)) && FAILED(XOnlineLogonTaskGetResults(task)),
		"closed (online_task_close): the task is gone");

	/* the tables' ends: 4 sign-in tasks and 16 accounts */
	XONLINETASK_HANDLE tasks[5];
	bool all = true;
	for (int i = 0; i < 4; i++)
		all = XOnlineLogon(four, services, 2, NULL, &tasks[i]) == S_OK && tasks[i] && all;
	check(all, "4 sign-ins at once");
	check(FAILED(XOnlineLogon(four, services, 2, NULL, &tasks[4])) && tasks[4] == NULL, "a 5th is refused, with no task");
	for (int i = 0; i < 4; i++)
		XOnlineTaskClose(tasks[i]);
	check(XOnlineLogon(four, services, 2, NULL, &task) == S_OK && XOnlineTaskClose(task) == S_OK, "closed, they leave room");
	port_test_setenv("PORT_ONLINE_ACCOUNTS", "a1,a2,a3,a4,a5,a6,a7,a8,a9,b1,b2,b3,b4,b5,b6,b7,b8");
	check(XOnlineGetUsers(users, &count) == S_OK && count == 16 && strcmp(users[15].szGamertag, "b7") == 0,
		"accounts: 16 of 17 names, all the game's list holds");
	port_test_setenv("PORT_ONLINE_ACCOUNTS", NULL);
	check(XOnlineGetUsers(users, &count) == S_OK && count == 0, "the setting removed: no accounts again");
}

/* Checks that a secure address that belongs to no peer cannot be closed or looked up, nor a datagram be sent to it, and that
   the machine's own address is no secure one. connections() tries to connect to such an address. */
static void unknown_addresses(void)
{
	IN_ADDR unknown;
	unknown.s_addr = htonl(0x007f7f7fUL);
	check(XNetUnregisterInAddr(unknown) != 0, "an unknown secure address: no connection to close");
	XNADDR back;
	XNKID back_kid;
	memset(&back, 0xff, sizeof(back));
	memset(&back_kid, 0xff, sizeof(back_kid));
	check(XNetInAddrToXnAddr(unknown, &back, &back_kid) != 0 && all_zero(&back, sizeof(back)) &&
		all_zero(&back_kid, sizeof(back_kid)), "an unknown secure address: fails, clears");
	IN_ADDR loopback;
	loopback.s_addr = htonl(test_loopback);
	check(XNetInAddrToXnAddr(loopback, &back, &back_kid) != 0, "127.0.0.1 is not a secure address (transport_address_to_secure_xnet_ip never asks)");

	/* a datagram to an unknown secure address has no route (transport_endpoint_send_to) */
	long s = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP);
	test_socket_address to_unknown = test_ipv4(byte_swap(unknown.s_addr), 1000);
	check(sendto(s, "x", 1, 0, (const sockaddr *)&to_unknown, test_ipv4_size) == -1 && WSAGetLastError() == WSAEHOSTUNREACH,
		"sendto an unknown secure address: WSAEHOSTUNREACH");
	closesocket(s);
}

static void addresses(void)
{
	/* transport_title_address_update 0x7a9b0 and transport_store_hardware_address 0x7ae70 */
	XNADDR own;
	memset(&own, 0xcc, sizeof(own));
	DWORD flags = XNetGetTitleXnAddr(&own);
	check(flags != XNET_GET_XNADDR_PENDING && flags != XNET_GET_XNADDR_NONE && (flags & XNET_GET_XNADDR_STATIC) != 0,
		"title address: there, with the bits transport_title_address_update tests");
	check(byte_swap(own.ina.s_addr) == test_loopback, "its host address is the one set, byte-swapped as the game keeps it");
	XNADDR expected = test_console_address(test_loopback, 0);
	check(memcmp(&own, &expected, sizeof(own)) == 0, "the rest: no online address, the base (0 here), abEnet from both");
	check(!all_zero(own.abEnet, sizeof(own.abEnet)), "abEnet, the machine's name to the game, is not zero");

	XNKID kid;
	XNKEY key;
	check(XNetCreateKey(&kid, &key) == 0, "a session's key");
	kid.ab[0] = (BYTE)((kid.ab[0] & 0xf) | XNET_XNKID_SYSTEM_LINK);
	check(XNetRegisterKey(&kid, &key) == 0, "registered");

	/* transport_security_get_address 0x7adf0 */
	IN_ADDR in;
	check(XNetXnAddrToInAddr(&own, &kid, &in) == 0 && byte_swap(in.s_addr) == test_loopback,
		"the machine's own console address: 127.0.0.1 (network_session_join joins nothing there)");
	XNKID stranger;
	memset(&stranger, 0x77, sizeof(stranger));
	in.s_addr = 0xffffffffUL;
	check(XNetXnAddrToInAddr(&own, &stranger, &in) != 0 && in.s_addr == 0, "a key not registered: fails, clears");
	XNADDR peer = test_console_address(test_loopback, 1234);
	check(XNetXnAddrToInAddr(&peer, &kid, &in) == 0 && test_secure(in), "a peer: a secure address transport_address_to_secure_xnet_ip takes");
	IN_ADDR again;
	check(XNetXnAddrToInAddr(&peer, &kid, &again) == 0 && again.s_addr == in.s_addr, "the same peer: the same address");
	XNADDR none;
	memset(&none, 0, sizeof(none));
	check(XNetXnAddrToInAddr(&none, &kid, &again) != 0 && again.s_addr == 0, "no host address: fails, clears");

	/* transport_security_resolve_address 0x7ab60 */
	XNADDR back;
	XNKID back_kid;
	check(XNetInAddrToXnAddr(in, &back, &back_kid) == 0 && memcmp(&back, &peer, sizeof(peer)) == 0 &&
		memcmp(&back_kid, &kid, sizeof(kid)) == 0, "back: the peer's console address, whole, and the key");
	check(XNetGetConnectStatus(in) == 0 && XNetConnect(in) == 0 && XNetGetConnectStatus(in) == 1,
		"a peer's secure address is idle until asked, then pending");
	IN_ADDR kept;
	check(XNetUnregisterInAddr(in) == 0 && XNetInAddrToXnAddr(in, &back, &back_kid) == 0 && XNetGetConnectStatus(in) == 0 &&
		XNetXnAddrToInAddr(&peer, &kid, &kept) == 0 && kept.s_addr == in.s_addr,
		"closing the connection to a peer: its address stays idle under the same key");
	XNKID other_kid;
	XNKEY other_key;
	check(XNetCreateKey(&other_kid, &other_key) == 0, "another session's key");
	other_kid.ab[0] = (BYTE)((other_kid.ab[0] & 0xf) | XNET_XNKID_SYSTEM_LINK);
	check(XNetRegisterKey(&other_kid, &other_key) == 0 && XNetXnAddrToInAddr(&peer, &other_kid, &kept) == 0 &&
		kept.s_addr == in.s_addr && XNetUnregisterInAddr(in) == 0 && XNetGetConnectStatus(kept) == 0,
		"another session with the same peer gets the same address, and closing leaves it idle");
	check(XNetUnregisterKey(&other_kid) == 0 && XNetInAddrToXnAddr(in, &back, &back_kid) == 0 &&
		!memcmp(&back_kid, &kid, sizeof(kid)), "the first session keeps the address when the other ends");
	unknown_addresses();

	/* 40 peers (cfgSecRegMax), not 41. The one above is asked for again: dropped, it would give its place away */
	int made = XNetXnAddrToInAddr(&peer, &kid, &kept) == 0;
	IN_ADDR last = kept, result;
	for (int i = 0; i < 64; i++)
	{
		XNADDR other = test_console_address(0x0a010000UL + (DWORD)i, 1234);
		if (XNetXnAddrToInAddr(&other, &kid, &result) == 0)
		{
			made++;
			last = result;
		}
	}
	check(made == 40, "40 peers (transport_start_network_libraries's cfgSecRegMax), not 41");
	const XNADDR late = test_console_address(0x0a020000UL, 1234);
	check(XNetUnregisterInAddr(last) == 0 && XNetXnAddrToInAddr(&late, &kid, &result) == 0 &&
		XNetInAddrToXnAddr(last, &back, &back_kid) != 0 && XNetConnect(last) != 0,
		"the new peer replaces the closed peer and its old address no longer works");

	/* releasing the key drops its peers */
	check(XNetUnregisterKey(&kid) == 0, "the key released");
	check(XNetInAddrToXnAddr(in, &back, &back_kid) != 0 && XNetGetConnectStatus(in) != 2 && XNetConnect(in) != 0,
		"its peers go with it");
	check(XNetRegisterKey(&kid, &key) == 0 && XNetCleanup() == 0 && XNetUnregisterKey(&kid) != 0,
		"XNetCleanup drops every key");
	restart_xnet();
}

#include "online_native_test_probes.h"

/* waits for a datagram on s and reads it (the port drops one that is not
   its own and goes on); its size, or -1 */
static int receive_one(long s, char *buffer, int size, test_socket_address *from)
{
	for (int waited = 0; waited < 60000; waited += 20)
	{
		XNetGetEthernetLinkStatus();           /* transport_update polls it every frame */
		if (!wait_readable(s, 20))
			continue;
		int from_length = sizeof(*from);
		int read = recvfrom(s, buffer, size, 0, (sockaddr *)from, &from_length);
		if (read >= 0)
			return from_length == test_ipv4_size ? read : -1;
		if (WSAGetLastError() != WSAEWOULDBLOCK)
			return -1;
	}
	return -1;
}

/* The client needs the session host's address, the session key and its
   identifier, and the client's own port base. A forked client inherits
   them. On Windows, online_native_test_host.c passes this structure to
   a new copy of the program. */
struct test_second
{
	XNADDR host;
	XNKID kid;
	XNKEY key;
	unsigned base;
};

/* the client: resolves the host as network_session_join 0x59e50 does,
   sends once under a key the host never registered (dropped there), then
   under the session's; reads the answer, probes the host and exits */
static void client(const XNADDR *host, const XNKID *kid, const XNKEY *key, unsigned base)
{
	failures = 0;
	who = "(client) ";
	XNetCleanup();
	set_base(base);
	XNADDR own;
	check(XNetGetTitleXnAddr(&own) != XNET_GET_XNADDR_NONE && memcmp(&own, host, sizeof(own)) != 0,
		"a console address of its own");
	XNKID other;
	XNKEY other_key;
	check(XNetCreateKey(&other, &other_key) == 0 && XNetRegisterKey(&other, &other_key) == 0 &&
		XNetRegisterKey(kid, key) == 0, "the session's key, and another the host lacks");
	long c = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP);
	check(bind_game_socket(c, 0, 1000), "port 1000 on any address");
	IN_ADDR to_host, again;
	check(XNetXnAddrToInAddr(host, &other, &to_host) == 0 && test_secure(to_host), "the host's secure address");
	test_socket_address to = test_ipv4(byte_swap(to_host.s_addr), 1000);
	check(sendto(c, "lost", 4, 0, (const sockaddr *)&to, test_ipv4_size) == 4, "a datagram under the other key");
	check(XNetXnAddrToInAddr(host, kid, &again) == 0 && again.s_addr == to_host.s_addr, "the same address, now under the session's key");
	check(XNetConnect(to_host) == 0, "start connecting to the host");
	for (int waited = 0; waited < 8000 && XNetGetConnectStatus(to_host) == 1; waited += 10)
	{
		XNetGetEthernetLinkStatus();
		port_test_sleep(10);
	}
	check(XNetGetConnectStatus(to_host) == 2, "the host answered before the join request");
	char join[4 + 16] = { 'j', 'o', 'i', 'n' };
	check(XNetRandom((BYTE *)join + 4, 16) == 0 &&
		sendto(c, join, sizeof(join), 0, (const sockaddr *)&to, test_ipv4_size) == (int)sizeof(join),
		"the join, with 16 random bytes");
	char buffer[32];
	test_socket_address from;
	memset(buffer, 0, sizeof(buffer));
	int read = receive_one(c, buffer, sizeof(buffer), &from);
	check(read == 7 && memcmp(buffer, "welcome", 7) == 0, "the host's answer");
	check(from.family == AF_INET && from.ipv4_address == to_host.s_addr && from.port == htons(1000),
		"from the host's secure address and port 1000");

	/* network_observer_channel_update_qos_lookup: the host, under the session's key */
	const XNADDR *addresses[1] = { host };
	const XNKID *kids[1] = { kid };
	const XNKEY *keys[1] = { key };
	XNQOS *probe = NULL;
	check(XNetQosLookup(1, addresses, kids, keys, 0, 0, 0, 8, 16384, 0, 0, &probe) == 0 && qos_wait(probe, 4000),
		"a QoS lookup of the host completes");
	check(probe && qos_status(probe, 0) == 5 && probe->axnqosinfo[0].cProbesRecv == 8, "the host answers all 8 probes");
	check(probe && probe->axnqosinfo[0].cbData == sizeof(test_description) && probe->axnqosinfo[0].pbData &&
		memcmp(probe->axnqosinfo[0].pbData, test_description, sizeof(test_description)) == 0, "with its session's data");
	check(XNetQosRelease(probe) == 0, "released");
	closesocket(c);
	port_test_exit(failures ? 1 : 0);
}

/* with the host's port 1000 bound: ports that another socket holds */
static void ports_are_taken(void)
{
	test_socket_address any = test_ipv4(0, 1000);
	/* a port another socket holds: the bind fails with the host's own
	   reason, which transport_endpoint_open_at_local_address 0xb4ed0 reads and
	   drops, and the port prints one error line for it */
	long taken = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP);
	unsigned long reports = port_net_bind_reports();
	check(taken != -1 && bind(taken, (const sockaddr *)&any, test_ipv4_size) == -1 && other_reason(),
		"port 1000 again: the bind fails, with the host's reason");
	check(port_net_bind_reports() == reports + 1, "and one error line is printed for it");
	check(bind(taken, (const sockaddr *)&any, test_ipv4_size) == -1 && port_net_bind_reports() == reports + 1,
		"and none when it fails again");
	closesocket(taken);

	/* while a port is taken the link reads as down, so that the game tells
	   its player, after one look that says up (the game stops only what it
	   has seen up); and up again once the port is free */
	taken = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP);
	long again = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP);
	test_socket_address last = test_ipv4(0, 1006);
	check(bind(taken, (const sockaddr *)&last, test_ipv4_size) == 0 && bind(again, (const sockaddr *)&last, test_ipv4_size) == -1,
		"port 1006 twice: the second bind fails");
	bool seen_up = (XNetGetEthernetLinkStatus() & XNET_ETHERNET_LINK_ACTIVE) != 0, stayed_down = true;
	for (int i = 0; i < 12; i++)
	{
		stayed_down = stayed_down && XNetGetEthernetLinkStatus() == 0;
		port_test_sleep(100);
	}
	check(seen_up && stayed_down, "the link is up for one look, then down while the port is taken");
	check(port_net_bind_reports() == reports + 1, "another port of the same set, refused for the same reason, is no new line");
	closesocket(taken);
	bool up_again = false;
	for (int i = 0; i < 20 && !up_again; i++)
	{
		port_test_sleep(100);
		up_again = XNetGetEthernetLinkStatus() == XNET_ETHERNET_LINK_ACTIVE;
	}
	check(up_again && bind(again, (const sockaddr *)&last, test_ipv4_size) == 0, "and up once it is free, for the game to take");

	/* the game needs seconds from its bind to its first look, and the other program ends meanwhile. The game retries
	   opening its ports when the transport restarts after the link goes down and comes back up. The sleep is longer
	   than port_taken_again (online_sockets.cpp), so that the third look tries the port again */
	const long others = again, games = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP);
	check(bind(games, (const sockaddr *)&last, test_ipv4_size) == -1, "port 1006 is taken at a slow start");
	closesocket(others);
	port_test_sleep(1100);
	seen_up = XNetGetEthernetLinkStatus() == XNET_ETHERNET_LINK_ACTIVE;
	bool seen_down = XNetGetEthernetLinkStatus() == 0;
	up_again = XNetGetEthernetLinkStatus() == XNET_ETHERNET_LINK_ACTIVE;
	check(seen_up && seen_down && up_again && bind(games, (const sockaddr *)&last, test_ipv4_size) == 0,
		"free again before the first look: the game still sees the link go down once, and then has its port");
	closesocket(games);
}

/* a datagram without the port's header is not the port's */
static void stray_datagram(long s, unsigned short host_port)
{
	char buffer[32];
	test_socket_address from;
	int from_length = test_ipv4_size;
	check(port_test_send_raw(host_port, "stray", 5) == 0, "a datagram that is not the port's");
	bool dropped = wait_readable(s, 2000);
	dropped = dropped && recvfrom(s, buffer, sizeof(buffer), 0, (sockaddr *)&from, &from_length) == -1 &&
		WSAGetLastError() == WSAEWOULDBLOCK;
	check(dropped, "it is dropped: WSAEWOULDBLOCK");
}

/* the client's join, and the answer to it */
static void client_joins(long s, const XNKID *kid, unsigned client_base)
{
	char buffer[32];
	BYTE random[16];
	test_socket_address from;
	memset(buffer, 0, sizeof(buffer));
	int read = receive_one(s, buffer, sizeof(buffer), &from);
	check(read == 20 && memcmp(buffer, "join", 4) == 0, "the join (the datagram under a key not registered here was dropped)");
	check(XNetRandom(random, sizeof(random)) == 0 && memcmp(buffer + 4, random, sizeof(random)) != 0,
		"the two copies' next random bytes differ (session identifiers are made from them)");
	IN_ADDR in;
	in.s_addr = from.ipv4_address;
	check(from.family == AF_INET && test_secure(in) && from.port == htons(1000),
		"from a secure address, and the client's own game port 1000");

	/* transport_security_resolve_address */
	XNADDR remote;
	XNKID remote_kid;
	XNADDR expected = test_console_address(test_loopback, client_base);
	check(XNetInAddrToXnAddr(in, &remote, &remote_kid) == 0, "transport_security_resolve_address: the address goes back");
	check(memcmp(&remote, &expected, sizeof(remote)) == 0, "to the client's console address, whole (as its channel holds it)");
	check(memcmp(&remote_kid, kid, sizeof(*kid)) == 0, "and the session's key (in the game's registry)");
	check(XNetGetConnectStatus(in) == 2 && XNetConnect(in) == 0, "connected: network_observer_answer_connect_request lets the request through");
	check(sendto(s, "welcome", 7, 0, (const sockaddr *)&from, test_ipv4_size) == 7, "the answer, to the client's secure address");
}

/* The host answers probes each frame until the client exits. Return the
   client's exit status, or -1 on failure. After about 60 seconds, stop
   the client and return -1. A status of -2 means that the client still
   runs (port_test_wait_child). */
static int serve_until_done(int child)
{
	int status = child > 0 ? -2 : -1;
	for (int waited = 0; status == -2 && waited < 60000; waited += 10)
	{
		XNetGetEthernetLinkStatus();
		status = port_test_wait_child(child, 10);
	}
	return status == -2 ? port_test_wait_child(child, -1) : status;
}

static void peers(void)
{
	/* each process's game ports 1000 and 1002 land on free host ports */
	unsigned host_base = 0, client_base = 0;
	check(port_test_free_base(&host_base) == 0 && port_test_free_base(&client_base) == 0 &&
		host_base != client_base && (host_base > client_base ? host_base - client_base : client_base - host_base) > 2,
		"two bases with free ports");
	/* Release the preceding check's port before starting the host. */
	XNetCleanup();
	set_base(host_base);
	test_second second;
	memset(&second, 0, sizeof(second));
	second.base = client_base;
	XNetGetTitleXnAddr(&second.host);
	check(XNetCreateKey(&second.kid, &second.key) == 0 && XNetRegisterKey(&second.kid, &second.key) == 0, "the host's session key");
	check(XNetQosListen(&second.kid, NULL, 0, 0, XNET_QOS_LISTEN_ENABLE) == 0 &&
		XNetQosListen(&second.kid, (const BYTE *)test_description, sizeof(test_description), 0, qos_with_data) == 0,
		"the host listens for QoS probes, with its session's data");
	long s = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP);
	check(bind_game_socket(s, 0, 1000), "the host's port 1000");

	ports_are_taken();
	stray_datagram(s, (unsigned short)(host_base + 1000u));

	/* some drawn before there are two processes, as in a program that ran
	   for a while */
	BYTE random[16];
	check(XNetRandom(random, sizeof(random)) == 0 && !all_zero(random, sizeof(random)), "16 random bytes");
	int child = port_test_second(&second, sizeof(second));
	if (child == 0)
	{
		closesocket(s);
		client(&second.host, &second.kid, &second.key, client_base);
	}
	check(child > 0, "the client's process");
	client_joins(s, &second.kid, client_base);
	check(serve_until_done(child) == 0, "every check in the client passes");
	XNetQosListen(&second.kid, NULL, 0, 0, XNET_QOS_LISTEN_RELEASE);
	closesocket(s);
	XNetUnregisterKey(&second.kid);
	set_base(0);
}

#include "online_native_test_strangers.h"

/* Opens a nonblocking broadcast socket on game port 1001 at the current
   base, or returns -1 on failure. The test enables broadcasts before
   binding to any address. network_link_open_endpoint 0x92ae0 sets the
   option after binding. */
static long broadcast_endpoint(void)
{
	long s = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	LONG one = 1;
	if (s != -1 && (setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char *)&one, sizeof(one)) != 0 ||
		!bind_game_socket(s, 0, 1001)))
	{
		closesocket(s);
		s = -1;
	}
	return s;
}

/* a base whose game port 1001 is free on this machine */
static bool free_link_base(unsigned *base)
{
	unsigned short port = 0;
	for (int tries = 0; tries < 20; tries++)
		if (port_test_free_udp_port(&port) == 0 && port > 1001)
		{
			*base = port - 1001u;
			return true;
		}
	return false;
}

/* Send 16 broadcasts and compare each number after the first with the
   previous one. Check that it falls outside the range from 256 below
   the previous number to 255 above it. The range wraps at the ends of
   an unsigned 32-bit number. If a search goes over several routes,
   someone who predicts its number and copies the sender's mark can
   send a frame marked for multiple routes first. The receiving socket
   then drops the matching search as a duplicate. */
static void check_broadcast_number_spacing(long s, long reader)
{
	const test_socket_address everyone = test_ipv4(0xffffffffUL, 1001);
	DWORD last = 0;
	bool too_close = false;
	int count = 0;
	for (; count < 16; count++)
	{
		port_net_frame frame;
		port_net_address from;
		char buffer[8];
		sendto(s, "x", 1, 0, (const sockaddr *)&everyone, test_ipv4_size);
		if (!wait_readable(reader, 2000) || port_net_receive_frame((int)reader, &frame, buffer, sizeof(buffer), &from) != 1 || !frame.again)
			break;
		DWORD number = port_read_le32(frame.number);
		too_close = too_close || (count && number - last + 256 < 512);
		last = number;
	}
	check(count == 16 && !too_close, "broadcasts: the number of each is far from the one before");
}

static const char session_query[] = "session query";

/* Return the byte count or socket error from broadcasting the session query. */
static int send_query(long s, const test_socket_address &everyone)
{
	return sendto(s, session_query, sizeof(session_query), 0, (const sockaddr *)&everyone, test_ipv4_size);
}

/* Send a search and check that the listed copy and the sender both receive its full length. */
static bool query_reaches_both(long own, long listed, const test_socket_address &everyone)
{
	char buffer[64];
	test_socket_address from;
	return send_query(own, everyone) == (int)sizeof(session_query) &&
		receive_one(listed, buffer, sizeof(buffer), &from) == (int)sizeof(session_query) &&
		receive_one(own, buffer, sizeof(buffer), &from) == (int)sizeof(session_query);
}

/* Checks that a system link broadcast reaches this copy's base, reaches a base
   listed twice in PORT_ONLINE_LINK_BASES once and skips an unlisted base.
   system_link_search_update 0xb2ea0 sends the query and network_message_answer_search
   0x93fa0 the answer to 255.255.255.255 on game port 1001. The port uses the host
   network's broadcast address (127.255.255.255 for 127.0.0.1) at each base.
   The three endpoints share a process. system_link_test.py runs three copies
   of the game for discovery and two for joining. */
static void broadcasts(void)
{
	unsigned own = 0, listed = 0, unlisted = 0;
	check(free_link_base(&own) && free_link_base(&listed) && free_link_base(&unlisted) &&
		own != listed && own != unlisted && listed != unlisted, "broadcasts: three bases with port 1001 free");
	set_base(listed);
	long s_listed = broadcast_endpoint();
	set_base(unlisted);
	long s_unlisted = broadcast_endpoint();
	char list[64];
	sprintf(list, "x,%u,70000,%u", listed, listed);
	port_test_setenv("PORT_ONLINE_LINK_BASES", list);
	set_base(own);
	long s_own = broadcast_endpoint();
	check(s_own != -1 && s_listed != -1 && s_unlisted != -1, "broadcasts: three endpoints on port 1001, one per base");

	test_socket_address everyone = test_ipv4(0xffffffffUL, 1001);
	check(send_query(s_own, everyone) == (int)sizeof(session_query),
		"sendto 255.255.255.255:1001: all the bytes");
	char buffer[64];
	test_socket_address from;
	memset(buffer, 0, sizeof(buffer));
	check(receive_one(s_listed, buffer, sizeof(buffer), &from) == (int)sizeof(session_query) &&
		memcmp(buffer, session_query, sizeof(session_query)) == 0,
		"a listed copy's base gets it (PORT_ONLINE_LINK_BASES; junk entries skipped)");
	check(from.port == htons(1001) && from.ipv4_address == htonl(test_loopback),
		"from the sender's game port 1001 (less the sender's base) at 127.0.0.1");
	check(receive_one(s_own, buffer, sizeof(buffer), &from) == (int)sizeof(session_query),
		"this copy's own base gets it too, as a console hears its own broadcast");
	check(!wait_readable(s_listed, 50), "the listed base gets it once (a base listed twice is sent once)");
	check(!wait_readable(s_unlisted, 300), "a base not listed does not get it");
	check_broadcast_number_spacing(s_own, s_listed);
	read_out(s_own);

	/* PORT_ONLINE_BROADCAST names the address; one that does not read is
	   left out */
	port_test_setenv("PORT_ONLINE_BROADCAST", "127.0.0.1");
	set_base(own);
	check(query_reaches_both(s_own, s_listed, everyone),
		"PORT_ONLINE_BROADCAST=127.0.0.1: sent there, to both bases");
	port_test_setenv("PORT_ONLINE_BROADCAST", "next door");
	set_base(own);
	check(query_reaches_both(s_own, s_listed, everyone),
		"an unreadable PORT_ONLINE_BROADCAST is left out (127.255.255.255 again)");
	port_test_setenv("PORT_ONLINE_BROADCAST", NULL);

	/* without the broadcast option the host refuses (the game always sets
	   it, 0x92ae0) */
	port_test_setenv("PORT_ONLINE_LINK_BASES", NULL);
	set_base(own);
	long quiet = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	check(bind_game_socket(quiet, 0, 0) &&
		send_query(quiet, everyone) == -1 && other_reason(),
		"without SO_BROADCAST a broadcast fails with the host's own reason");
	closesocket(quiet);

	/* with the link down there is nowhere to send it */
	port_test_setenv("PORT_ONLINE_ADDRESS", "off");
	set_base(own);
	check(send_query(s_own, everyone) == -1 &&
		WSAGetLastError() == WSAEHOSTUNREACH, "with the link down a broadcast has no route (WSAEHOSTUNREACH)");
	port_test_setenv("PORT_ONLINE_ADDRESS", "127.0.0.1");
	closesocket(s_own);
	closesocket(s_listed);
	closesocket(s_unlisted);
	set_base(0);
}

#include "online_native_test_voice.h"

#include "online_native_test_sound.h"

#include "online_native_test_lag.h"

static void link_down(void)
{
	XNADDR address;
	port_test_setenv("PORT_ONLINE_ADDRESS", "off");
	restart_xnet();
	check(XNetGetEthernetLinkStatus() == 0, "PORT_ONLINE_ADDRESS=off: the link is down (the game stays offline)");
	memset(&address, 0xff, sizeof(address));
	check(XNetGetTitleXnAddr(&address) == XNET_GET_XNADDR_NONE && all_zero(&address, sizeof(address)), "and there is no title address");
	port_test_setenv("PORT_ONLINE_ADDRESS", NULL);
	restart_xnet();
	bool up = (XNetGetEthernetLinkStatus() & XNET_ETHERNET_LINK_ACTIVE) != 0;
	DWORD flags = XNetGetTitleXnAddr(&address);
	check(up == (flags != XNET_GET_XNADDR_NONE), "from the host's interfaces: the link is up exactly when there is a title address");
	printf("note: the host %s a running interface other than the loopback one\n", up ? "has" : "has no");
}

/* Try to overflow the stack of the headset's recording or playback
   thread. build_test.py sets PORT_TEST_SERVER_OVERFLOW so the stand-in
   sound server exhausts the thread's stack on its first block.
   The script checks that the runtime reports the fault and that the
   fault ends the process. If this function returns, the test fails. */
static void voice_overflow(void)
{
	static const char spoken[] = "voice-overflow-spoken.wav", played[] = "voice-overflow-played.raw";
	XUID five = test_talker(5);
	port_test_speech(spoken, PORT_VOICE_CODEC_RATE);
	port_test_setenv("PORT_TEST_SERVER_SPOKEN", spoken);
	port_test_setenv("PORT_TEST_SERVER_HEARD", played);
	sound_settings(NULL, "host", "host");
	XHVEngine *engine = test_voice_create(15);
	if (engine)
	{
		engine->RegisterRemoteTalker(five);
		sound_run(engine, five, 3000, 0, 0, 0);
		sound_settings(engine, NULL, NULL);
		engine->Release();
	}
	port_test_remove(spoken);
	port_test_remove(played);
	printf("the stack overflow did not end the run%s\n", engine ? "" : " (no voice engine)");
}

/* Runs one part of the test with the clock that only port_test_sleep moves, and
   then lets the clock go on with the PC's. So no time passes for the part while a
   busy PC holds the process up. The part must have one process and use
   port_test_sleep to advance the test clock. It can also wait for sockets.
   With simulated lag, poll with a zero timeout because the wait itself
   does not advance the test clock. */
static void by_the_tests_clock(void (*part)(void))
{
	port_test_clock(1);
	part();
	port_test_clock(0);
}

/* Start the test on this machine's loopback address with no port offset. */
static void start_on_loopback(void)
{
	port_test_setenv("PORT_ONLINE_ADDRESS", "127.0.0.1");
	port_test_setenv("PORT_ONLINE_PORT_BASE", "0");
	startup();
}

int __cdecl main(void)
{
	test_second second;
	if (port_test_overflow_run())
	{
		start_on_loopback();
		voice_overflow();
		return 2;
	}
	if (port_test_is_second(&second, sizeof(second)))
	{
		/* the client's process, on a host that starts the program again
		   for it: the start-up the first process had done, then its part
		   (the settings came with the environment) */
		who = "(client) ";
		startup();
		client(&second.host, &second.kid, &second.key, second.base);
	}
	start_on_loopback();
	by_the_tests_clock(accounts);
	datagrams();
	streams();
	keys();
	connections();
	addresses();
	by_the_tests_clock(qos);
	qos_port_taken();
	peers();
	by_the_tests_clock(last_word);
	outsiders();
	by_the_tests_clock(probes_lost);
	broadcasts();
	port_test_clock(1);                    /* what is said and heard goes by the test's own clock */
	voice();
	voice_sound();                         /* and at its end by the PC's again */
	lag();
	link_down();
	check(XOnlineCleanup() == S_OK && WSACleanup() == 0 && XNetCleanup() == 0, "the three clean-up calls (transport_shutdown 0x8d970)");
	printf("%d of %d checks pass\n", checks - failures, checks);
	return failures != 0;
}

#endif
