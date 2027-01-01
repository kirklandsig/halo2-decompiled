/* Test XNet probes, retries, keepalives, timeouts across clock wrap,
   incoming joins, closes before and after key release, and a program that
   was started again. Start at main.
   connection_test_search.h tries all orders on two machines up to a
   chosen depth (pass the number of steps as the first argument).
   online_native_test_search.h tries the list of games and the observer's
   measurements on three machines. Pass "list" for just those searches.
   The simulated machines need no sockets or game files.

   On 64-bit Linux use the platform headers' four-byte ARM game words.
   clang++ -O2 -std=c++11 -U_GNU_SOURCE -D__aarch64__ -fms-extensions -Wno-ignored-attributes \
       -DPORT_ONLINE_NATIVE -Iport/platform -ffunction-sections -Wl,--gc-sections \
       port/online/connection_test.cpp port/online/online_native.cpp \
       -o build/connection_test && build/connection_test */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include "online_native.h"
#include "online_sockets.cpp"             /* switch the sender's counter along with the machine */
#include "online_machines.cpp"            /* switch the list of neighbors too */
#include "online_probes.cpp"              /* check which lookups are still live */
#include "test_checks.h"
#include <stddef.h>

enum { probe_socket = 1, game_socket = 2 };
enum { ipv4_port_offset = 2, ipv4_address_offset = 4, ipv4_size = 16 };
const unsigned machine_name_offset = offsetof(XNADDR, abEnet);

/* The wire format an older listener expects (online_probes.cpp). */
const unsigned probe_port = PORT_NET_PORT_BASE_DEFAULT + 1002;
const int probe_size = 8, reply_size = 14;
const int echo_bytes = 6, place_of_data_mark = echo_bytes;

static unsigned now = 0xffff0000u;   /* the clock wraps while the peer is silent */
static BYTE machine = 1;              /* the last byte of the current machine's address */
static int sent;
static unsigned destination_port;

struct packet
{
	port_net_frame frame;
	port_net_address from;
	BYTE body[64];
	int size;
};

static packet outgoing, incoming;
static void (*hold)(const packet &);
static unsigned next_id;
static bool two_routes, everybody_near;
static int hellos;

/* In the list test copy 3 runs beside copy 1. Each has its own ports. */
static bool list_of_games_test, card_down;
static unsigned read_delay;
static port_net_address destination;
static unsigned base_of(BYTE copy)
{
	return PORT_NET_PORT_BASE_DEFAULT + (list_of_games_test && copy == 3 ? PORT_NET_PORT_BASE_STEP : 0);
}

static BYTE pc_of(BYTE copy) { return list_of_games_test && copy == 3 ? 1 : copy; }

unsigned port_net_milliseconds(void) { return now; }
int port_net_title(BYTE *address, unsigned *base)
{
	if (card_down && machine == 1)
		return -1;
	const BYTE host[] = { 192, 0, 2, pc_of(machine) };
	if (address)
		memcpy(address, host, 4);
	if (base)
		*base = base_of(machine);
	return 0;
}

int port_net_own(BYTE *name, BYTE *others)
{
	memset(name, machine, PORT_NET_NAME);
	memset(others, 0, 4 * PORT_NET_OTHERS);
	if (machine == 2)
	{
		const BYTE other_card[] = { 198, 51, 100, 2 };
		memcpy(others, other_card, 4);
	}
	return 0;
}

int port_net_send_frame(int, const port_net_frame *frame, const void *data, int size, const port_net_address *to)
{
	if (frame->kind == PORT_NET_FRAME_HELLO)
	{
		hellos++;
		if (!list_of_games_test)
			return size;
	}
	if (size <= 0 || size > (int)sizeof(outgoing.body))
		return -1;
	sent++;
	outgoing.frame = *frame;
	memcpy(outgoing.body, data, size);
	outgoing.size = size;
	destination_port = port_read_be16(to->port);
	destination = *to;
	outgoing.from = *to;
	if (list_of_games_test)
	{
		unsigned port = frame->kind == PORT_NET_FRAME_PLAIN ? 1001 :
			frame->kind == PORT_NET_FRAME_SECURE ? 1000 : 1002;
		port_write_be16(outgoing.from.port, base_of(machine) + port);
	}
	port_net_title(outgoing.from.address, NULL);
	if (hold)
		hold(outgoing);
	return size;
}

int port_net_receive_frame(int, port_net_frame *frame, void *data, int room, port_net_address *from)
{
	if (!incoming.size || incoming.size > room)
		return -1;
	now += read_delay;
	*frame = incoming.frame;
	*from = incoming.from;
	memcpy(data, incoming.body, incoming.size);
	int size = incoming.size;
	incoming.size = 0;
	return size;
}

int port_net_random(void *bytes, unsigned size)
{
	if (list_of_games_test && size == 4)
		port_write_le32((BYTE *)bytes, ++next_id);  /* unique across replays in port_came_before */
	else
		memset(bytes, ++next_id, size);
	return 0;
}

int port_net_place(const BYTE *ip)
{
	if (list_of_games_test && ip[0] == 192 && ip[3] == pc_of(machine))
		return PORT_NET_PLACE_OWN;
	return two_routes || ip[0] == 192 ? PORT_NET_PLACE_NEAR : PORT_NET_PLACE_FAR;
}
int port_net_link(void) { return card_down && machine == 1 ? -1 : 0; }
int port_net_base_refused(void) { return 0; }
int port_net_base_chosen(void) { return list_of_games_test; }
void port_net_base_anew(void) {}
void port_net_keep(int) {}
void port_net_reload(void) {}
void port_net_trace(const char *, const void *, unsigned long) {}
void port_net_trace_packet(int, int, const port_net_frame *, const void *, int, const port_net_address *, int) {}
void port_net_report_heard(const BYTE *, unsigned) {}
void port_net_report_bind(unsigned, const port_net_address *) {}
void port_net_report_other_version(const BYTE *) {}
int port_net_broadcast(port_net_way *ways, int)
{
	const BYTE everybody[] = { 192, 0, 2, 255 };
	memcpy(ways[0].address, everybody, 4);
	ways[0].base = PORT_NET_PORT_BASE_DEFAULT;
	if (list_of_games_test && machine == 3)
	{
		ways[1] = ways[0];
		ways[1].base = base_of(3);
		return 2;
	}
	return list_of_games_test || everybody_near;
}
int port_net_socket(int, int) { return probe_socket; }
int port_net_set_nonblocking(int, int) { return 0; }
int port_net_set_option(int, int, int) { return 0; }
int port_net_bind(int, const port_net_address *) { return 0; }
int port_net_close(int) { return 0; }
int port_net_fail(int) { return -1; }
int port_net_last_reason(void) { return 0; }
int port_net_last_detail(void) { return 0; }
void port_net_set_last(int, int) {}

static void deliver(const packet &p)
{
	incoming = p;
	XNetGetEthernetLinkStatus();
}

/* Build an older listener's reply from peer to own. It echoes six bytes,
   omits the other cards and sends no session data for this probe. */
static packet old_reply(const packet &probe, const XNADDR &peer, const XNADDR &own)
{
	packet reply = probe;
	reply.frame.kind = PORT_NET_FRAME_QOS_REPLY;
	port_write_le16(reply.frame.sequence, 0);
	memcpy(reply.frame.sender, &peer, port_address_others);
	memcpy(reply.from.address, &peer, 4);
	port_write_le32(reply.frame.for_whom, port_mark_of(&own));
	memset(reply.body + echo_bytes, 0, reply_size - echo_bytes);
	reply.size = reply_size;
	return reply;
}

/* Machine 1 calls machine 2. Each has a separate address in the
   association table. Switching machines changes the sending address. */
static XNADDR own, peer;
static XNKID kid;
static IN_ADDR address;

static int send_game(IN_ADDR to, const char *message)
{
	BYTE destination[ipv4_size] = { AF_INET };
	port_write_be16(destination + ipv4_port_offset, PORT_NET_PORT_FIRST);
	memcpy(destination + ipv4_address_offset, &to.s_addr, sizeof(to.s_addr));
	return sendto(game_socket, message, (int)strlen(message), 0, (const sockaddr *)destination, sizeof(destination));
}

static void late_listener_and_silence(void)
{
	check(XNetXnAddrToInAddr(&peer, &kid, &address) == 0 && XNetGetConnectStatus(address) == port_idle,
		"looking up a peer leaves its channel idle");
	check(XNetConnect(address) == 0 && XNetGetConnectStatus(address) == port_pending,
		"pending until an answer comes");
	for (int i = 0; i < 120; i++)
	{
		now += 16;
		XNetGetEthernetLinkStatus();
		XNetGetConnectStatus(address);
	}
	check(sent >= 3 && sent < 20 && XNetGetConnectStatus(address) == port_pending,
		"the first packets are lost while the listener starts, retries are spaced out");
	check(outgoing.frame.kind == PORT_NET_FRAME_QOS_PROBE && outgoing.size == probe_size &&
		!outgoing.body[place_of_data_mark] && destination_port == probe_port &&
		!memcmp(outgoing.frame.kid, &kid, sizeof(kid)) &&
		port_read_le32(outgoing.frame.for_whom) == port_mark_of(&peer), "an older build can answer the probe");
	packet reply = old_reply(outgoing, peer, own);
	now += 500;                        /* an answer can arrive after the next retry */
	XNetGetEthernetLinkStatus();
	packet wrong = reply;
	wrong.frame.kid[0]++;
	deliver(wrong);
	wrong = reply;
	wrong.frame.sender[machine_name_offset]++;
	deliver(wrong);
	wrong = reply;
	wrong.body[0]++;
	deliver(wrong);
	check(XNetGetConnectStatus(address) == port_pending, "a different key, machine or probe cannot answer");
	deliver(reply);
	check(XNetGetConnectStatus(address) == port_connected && XNetConnect(address) == 0 &&
		XNetGetConnectStatus(address) == port_connected,
		"an older build answered, and asking again keeps the connection");

	int before = sent;
	now += 129000;
	XNetGetEthernetLinkStatus();
	check(sent == before + 1 && outgoing.frame.kind == PORT_NET_FRAME_QOS_PROBE,
		"a quiet channel gets a probe even if the game has nothing to send");
	check(XNetGetConnectStatus(address) == port_connected, "still connected after 129 seconds across clock wrap");
	now += 1000;
	check(XNetGetConnectStatus(address) == port_lost, "lost at 130 seconds despite outgoing traffic");
	now += 1000;
	check(XNetGetConnectStatus(address) == port_lost, "still lost at 131 seconds");
	check(XNetConnect(address) == 0 && XNetGetConnectStatus(address) == port_pending,
		"ask again after silence");
	deliver(reply);
	check(XNetGetConnectStatus(address) == port_pending, "the answer to the old request no longer counts");
}

/* Have this build answer the retry in outgoing. The join must open the
   channel before the listener looks up the sender. Check local close,
   rejection of false closes, remote close and reconnection. */
static void join_and_close(void)
{
	machine = 2;
	XNetQosListen(&kid, NULL, 0, 0, XNET_QOS_LISTEN_ENABLE);
	deliver(outgoing);
	machine = 1;
	deliver(outgoing);
	check(XNetGetConnectStatus(address) == port_connected, "the new listener's reply also connects");
	send_game(address, "join");
	machine = 2;
	incoming = outgoing;
	char buffer[8];
	BYTE from[ipv4_size] = {};
	int length = sizeof(from);
	check(recvfrom(game_socket, buffer, sizeof(buffer), 0, (sockaddr *)from, &length) == 4,
		"the peer receives the join");
	IN_ADDR client;
	memcpy(&client.s_addr, from + ipv4_address_offset, sizeof(client.s_addr));
	check(XNetGetConnectStatus(client) == port_connected, "the incoming channel is ready before the game checks the request");
	XNetUnregisterInAddr(client);
	check(XNetGetConnectStatus(client) == port_idle, "the local channel is idle after closing");
	machine = 1;
	packet close = outgoing;
	check(close.frame.kind == PORT_NET_FRAME_CLOSE && destination_port == probe_port,
		"a close goes to the peer's probe port");
	packet wrong = close;
	wrong.frame.kid[0]++;
	deliver(wrong);
	check(XNetGetConnectStatus(address) == port_connected, "a close under the wrong key changes nothing");
	wrong = close;
	wrong.frame.sender[machine_name_offset]++;
	deliver(wrong);
	check(XNetGetConnectStatus(address) == port_connected, "another machine cannot close the peer's channel");
	wrong = close;
	wrong.from.address[3]++;
	deliver(wrong);
	check(XNetGetConnectStatus(address) == port_connected, "a close from an unrelated host address is ignored");
	deliver(close);
	check(XNetGetConnectStatus(address) == port_lost, "the remote close takes effect on receipt");
	check(XNetConnect(address) == 0 && XNetGetConnectStatus(address) == port_pending,
		"ask again after a remote close");
	deliver(old_reply(outgoing, peer, own));
	check(XNetGetConnectStatus(address) == port_connected, "the same machine can join again");
}

/* A first send starts a channel. Receiving a game packet restarts the
   130-second timeout. Sending one buys no extra time. A late probe reply
   cannot revive an expired request. */
static void game_traffic(void)
{
	IN_ADDR client;
	char buffer[8];
	now += 120000;
	machine = 2;
	XNetXnAddrToInAddr(&own, &kid, &client);
	send_game(client, "play");
	check(XNetGetConnectStatus(client) == port_pending, "a first send without XNetConnect also starts a channel");
	machine = 1;
	incoming = outgoing;
	check(recvfrom(game_socket, buffer, sizeof(buffer), 0, NULL, NULL) == 4, "game traffic reaches the client");
	now += 129000;
	send_game(address, "play");
	check(XNetGetConnectStatus(address) == port_connected, "129 seconds since the last game packet");
	now += 2000;
	check(XNetGetConnectStatus(address) == port_lost, "a send cannot extend the receive timeout");
	XNetConnect(address);
	packet late = old_reply(outgoing, peer, own);
	now += 131000;
	deliver(late);
	check(XNetGetConnectStatus(address) == port_lost, "a reply after the request expired cannot revive it");
}

/* Check that the final game packet and close still go out under the old
   key. network_session_close can release it before the observer flushes
   the channel and unregisters the address. */
static void close_after_key_release(void)
{
	XNetConnect(address);
	deliver(old_reply(outgoing, peer, own));
	XNetUnregisterKey(&kid);
	check(send_game(address, "bye") == 3 &&
		outgoing.frame.kind == PORT_NET_FRAME_SECURE, "the final game message can still leave");
	XNetUnregisterInAddr(address);
	check(outgoing.frame.kind == PORT_NET_FRAME_CLOSE && !memcmp(outgoing.frame.kid, &kid, sizeof(kid)) &&
		port_read_le32(outgoing.frame.for_whom) == port_mark_of(&peer), "the close follows it under the released key");
}

static void deadlines()
{
	now = 0xfffff000u;
	XNetXnAddrToInAddr(&peer, &kid, &address);
	XNetConnect(address);
	packet first = outgoing;
	now += 9999;
	XNetConnect(address);
	XNetGetEthernetLinkStatus();
	check(XNetGetConnectStatus(address) == port_pending, "still asking at 9.999 seconds");
	now++;
	deliver(old_reply(first, peer, own));
	check(XNetGetConnectStatus(address) == port_lost, "the first answer at ten seconds is too late");
	XNetConnect(address);
	check(XNetGetConnectStatus(address) == port_pending && memcmp(first.body, outgoing.body, 4),
		"another attempt has its own probe ID");
	deliver(old_reply(outgoing, peer, own));
	check(XNetGetConnectStatus(address) == port_connected, "an older peer can answer the next call");
	XNetUnregisterInAddr(address);
}

static packet routes[2];
static int copies;
static void save_route(const packet &p)
{
	if (copies < 2)
		routes[copies] = p;
	copies++;
}

static void send_order()
{
	port_sequence = 65534;
	two_routes = true;
	hold = save_route;
	XNetConnect(address);
	hold = NULL;
	two_routes = false;
	check(copies == 2 && port_read_le16(routes[0].frame.sequence) == 65535 &&
		!memcmp(&routes[0].frame, &routes[1].frame, PORT_NET_FRAME_SIZE), "one number on two routes");
	send_game(address, "play");
	check(port_read_le16(outgoing.frame.sequence) == 1, "a game packet after a probe skips zero");
	XNetUnregisterInAddr(address);
	check(port_read_le16(outgoing.frame.sequence) == 2 && outgoing.size == 1 && !outgoing.body[0],
		"the close follows in order and an old peer can read it");

	port_send_mark mark = {};
	now = 0xfffffc00u;
	port_net_frame frame = routes[0].frame;
	check(!port_sent_before(&mark, &frame), "65535 can be first");
	port_mark_newest(&mark, &frame);
	port_write_le16(frame.sequence, 1);
	check(!port_sent_before(&mark, &frame), "1 follows 65535");
	port_mark_newest(&mark, &frame);
	check(!port_sent_before(&mark, &frame), "a second copy is not an earlier one");
	port_write_le16(frame.sequence, 32769);
	check(port_sent_before(&mark, &frame), "32768 ahead is nearer behind");
	port_mark_newest(&mark, &frame);
	check(mark.number == 1, "an earlier one does not become the mark");
	port_write_le16(frame.sequence, 32768);
	check(!port_sent_before(&mark, &frame), "32767 ahead is newer");
	port_mark_newest(&mark, &frame);
	port_write_le16(frame.sequence, 1);
	now += 2999;
	check(port_sent_before(&mark, &frame), "a mark counts just before three seconds");
	now++;
	check(!port_sent_before(&mark, &frame), "three seconds allow a restart even across clock wrap");
}

/* The peer's hello as it comes from one of its cards, or from elsewhere, in a run of its program. */
static packet hello_from(const BYTE *host, DWORD run)
{
	packet hello = {};
	machine = 2;
	port_frame_start(&hello.frame, PORT_NET_FRAME_HELLO, NULL, NULL);
	machine = 1;
	port_write_le32(hello.frame.sender + port_run_place, run);
	hello.body[0] = 1;                   /* it asks for no answer */
	hello.size = 1;
	hello.from.family = PORT_NET_FAMILY_IPV4;
	memcpy(hello.from.address, host, 4);
	return hello;
}

/* A new run of the peer's program ends the open channel once, though the peer
   is heard through both of its cards. */
static void started_again()
{
	const BYTE first[] = { 192, 0, 2, 2 }, second[] = { 198, 51, 100, 2 }, elsewhere[] = { 192, 0, 2, 77 };
	char buffer[8];
	IN_ADDR client;
	two_routes = true;                   /* both cards are near */
	deliver(hello_from(first, 1));
	deliver(hello_from(elsewhere, 1));
	machine = 2;
	XNetXnAddrToInAddr(&own, &kid, &client);
	send_game(client, "play");
	machine = 1;
	XNetXnAddrToInAddr(&peer, &kid, &address);
	incoming = outgoing;
	recvfrom(game_socket, buffer, sizeof(buffer), 0, NULL, NULL);
	deliver(hello_from(first, 1));
	check(XNetGetConnectStatus(address) == port_connected, "another hello of the same run ends nothing");
	deliver(hello_from(elsewhere, 2));
	check(XNetGetConnectStatus(address) == port_connected, "nor does one from an address that is not the member's");
	deliver(hello_from(second, 3));
	check(XNetGetConnectStatus(address) == port_lost, "a new run ends the channel to the last one, though a card tells of it that was not heard before");
	XNetConnect(address);
	deliver(old_reply(outgoing, peer, own));
	deliver(hello_from(first, 3));
	check(XNetGetConnectStatus(address) == port_connected, "the new channel stays when the first card tells of the same run");
	deliver(hello_from(first, 1));
	check(XNetGetConnectStatus(address) == port_connected, "and when a word of the run before comes late");
	deliver(hello_from(first, 4));
	check(XNetGetConnectStatus(address) == port_lost, "the next run ends it again");
	XNetConnect(address);
	deliver(old_reply(outgoing, peer, own));
	send_game(address, "play");
	check(!port_read_le32(outgoing.frame.sender + port_run_place), "a session's datagram has no mark, which an older copy would not know");
	two_routes = false;
}

/* Without a session a copy says hello as its network starts, and not again. */
static void hello_at_the_start(const XNetStartupParams *parameters)
{
	everybody_near = true;
	hellos = 0;
	XNetStartup(parameters);
	XNetGetEthernetLinkStatus();
	check(hellos == 1, "a copy says hello once its network has started");
	now += 60000;
	XNetGetEthernetLinkStatus();
	check(hellos == 1, "and is silent after that while it has no session");
	everybody_near = false;
	XNetCleanup();
}

#include "connection_test_search.h"
#include "online_native_test_search.h"

int main(int argc, char **argv)
{
	if (argc > 1 && !strcmp(argv[1], "list"))
	{
		browser::search();
		return failures != 0;
	}
	XNKEY key = {};
	kid.ab[0] = 37;
	XNetStartupParams parameters = {};
	parameters.cfgSizeOfStruct = sizeof(parameters);
	parameters.cfgSecRegMax = 40;
	parameters.cfgKeyRegMax = 8;
	parameters.cfgQosDataLimitDiv4 = 255;
	XNetStartup(&parameters);
	XNetRegisterKey(&kid, &key);
	XNetGetTitleXnAddr(&own);
	machine = 2;
	XNetGetTitleXnAddr(&peer);
	machine = 1;

	late_listener_and_silence();
	join_and_close();
	game_traffic();
	close_after_key_release();
	XNetCleanup();
	machine = 1;
	XNetStartup(&parameters);
	XNetRegisterKey(&kid, &key);
	deadlines();
	send_order();
	started_again();
	XNetCleanup();
	hello_at_the_start(&parameters);
	orders::search(argc > 1 ? atoi(argv[1]) : 6);
	browser::search();
	printf("%d of %d connection checks passed\n", checks - failures, checks);
	return failures != 0;
}
