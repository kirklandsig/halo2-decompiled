/* Test XNet probes, retries, keepalives, timeouts across clock wrap,
   incoming joins, closes before and after key release, and a program that
   was started again. Start at main.
   connection_test_search.h tries all orders on two machines up to a
   chosen depth (pass the number of steps as the first argument).
   It also checks a peer shared between sessions under two keys.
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
/* Count both the private lookup and the result handed to the game.
   Removing the table entry alone would leave both allocations behind. */
static int live_blocks;
static void *allocate_probe(size_t count, size_t size)
{
	void *block = calloc(count, size);
	live_blocks += block != NULL;
	return block;
}

/* A null pointer releases no storage. */
static void release_probe(void *block)
{
	live_blocks -= block != NULL;
	free(block);
}

#define calloc allocate_probe
#define free release_probe
#include "online_probes.cpp"              /* check which lookups are still live */
#undef free
#undef calloc
#include "test_checks.h"
#include <stddef.h>
#include <initializer_list>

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
static int hellos, reloads, closes, binds, new_bases, kept;
static int reason, detail, send_error, bound_port, nonblocking;
static bool bind_fails, random_fails;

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
	if (send_error)
	{
		port_net_set_last(send_error, 42);
		return -1;
	}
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
	if (random_fails)
		return -1;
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
void port_net_base_anew(void) { new_bases++; }
void port_net_keep(int on) { kept = on; }
void port_net_reload(void) { reloads++; }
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
int port_net_socket(int, int kind) { return kind == PORT_NET_DATAGRAM ? probe_socket : -1; }
int port_net_set_nonblocking(int, int on) { nonblocking = on; return 0; }
int port_net_set_option(int, int, int) { return 0; }
int port_net_bind(int, const port_net_address *to)
{
	binds++;
	bound_port = port_read_be16(to->port);
	return bind_fails ? port_net_fail(PORT_NET_ERROR_OTHER) : 0;
}
int port_net_close(int) { closes++; return 0; }
int port_net_fail(int why) { port_net_set_last(why, 42); return -1; }
int port_net_last_reason(void) { return reason; }
int port_net_last_detail(void) { return detail; }
void port_net_set_last(int why, int number) { reason = why; detail = number; }

/* Only the game socket can be read. A write on the probe socket failed. */
int port_net_wait(int count, const int *sockets, const BYTE *wanted, BYTE *ready, int ms)
{
	if (count != 2 || ms != 1)
		return -1;
	for (int i = 0; i < count; i++)
		ready[i] = wanted[i] & (sockets[i] == game_socket ? PORT_NET_READ : PORT_NET_ERROR);
	return 2;
}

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
	check(from[0] == AF_INET && length == ipv4_size, "the join reports a complete IPv4 address");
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
	now += 1999;
	check(send_game(address, "bye") == 3 &&
		outgoing.frame.kind == PORT_NET_FRAME_SECURE, "the final game message can still leave");
	XNetUnregisterInAddr(address);
	check(outgoing.frame.kind == PORT_NET_FRAME_CLOSE && !memcmp(outgoing.frame.kid, &kid, sizeof(kid)) &&
		port_read_le32(outgoing.frame.for_whom) == port_mark_of(&peer), "the close follows it under the released key");
	now++;
	check(send_game(address, "bye") == -1 && WSAGetLastError() == WSAEHOSTUNREACH,
		"two seconds after key release the old address is unreachable");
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
	check(routes[0].frame.again && destination.address[0] == 198,
		"the second copy goes to the other card and both carry a duplicate number");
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

/* Use different limits for keys and peers. Neither a full table nor a
   failed request for random bytes may leave a usable result behind. */
static void address_limits()
{
	XNetStartupParams limits = {};
	limits.cfgKeyRegMax = 1;
	limits.cfgSecRegMax = 2;
	XNetStartup(&limits);
	XNKEY key = {};
	XNKID other = {};
	memset(&other, 1, sizeof(other));
	random_fails = true;
	memset(&key, 1, sizeof(key));
	check(XNetCreateKey(&other, &key) && all_zero(&other, sizeof(other)) && all_zero(&key, sizeof(key)),
		"no random source leaves a blank key and identifier");
	random_fails = false;
	check(!XNetCreateKey(&other, &key) && !all_zero(&other, sizeof(other)) && !all_zero(&key, sizeof(key)),
		"both parts of a new key come from the host");
	check(!XNetRegisterKey(&kid, &key) && XNetRegisterKey(&other, &key), "room for just one distinct key");
	IN_ADDR id = {};
	check(!XNetXnAddrToInAddr(&own, &kid, &id) && id.s_addr == port_loopback() &&
		!XNetConnect(id) && XNetGetConnectStatus(id) == port_connected, "loopback connects without a table entry");
	port_net_address ways[port_way_room];
	check(port_ways(&own, 1000, ways) == 1 && port_stored_address(ways) == port_loopback(),
		"our own traffic stays on this PC");
	XNADDR next = peer;
	check(!XNetXnAddrToInAddr(&peer, &kid, &id), "the first peer fits");
	next.abEnet[5]++;
	check(!XNetXnAddrToInAddr(&next, &kid, &id), "so does a second peer");
	next.abEnet[5]++;
	now += 59999;
	check(XNetXnAddrToInAddr(&next, &kid, &id) && !id.s_addr, "no room yet, and no stale address");
	now++;
	check(!XNetXnAddrToInAddr(&next, &kid, &id), "one minute idle makes room");
	((BYTE *)&next)[0] = 224;
	check(!port_is_machine(&next), "a multicast group cannot name a peer");
	XNetCleanup();
}

/* A quiet peer can move to another card. After three seconds the port
   tries all its cards again, including the last one it advertised. */
static void route_changes()
{
	XNetStartup(NULL);
	XNKEY key = {};
	XNetRegisterKey(&kid, &key);
	port_net_address ways[port_everybody_room];
	XNADDR far = peer;
	((BYTE *)&far)[0] = 198;
	check(port_ways(&far, 1000, ways) == 1 && !memcmp(ways->address, &far, 4), "try the far address as a last resort");
	XNetXnAddrToInAddr(&peer, &kid, &address);
	char buffer[8];
	IN_ADDR client = {};
	machine = 2;
	XNetXnAddrToInAddr(&own, &kid, &client);
	send_game(client, "play");
	machine = 1;
	incoming = outgoing;
	check(recvfrom(game_socket, buffer, sizeof(buffer), 0, NULL, NULL) == 4, "the first card delivers a game message");
	BYTE moved[] = {192, 0, 2, 17};
	XNADDR another = peer;
	another.abEnet[5]++;
	now += 1999;
	check(!port_source_fits(&peer, moved) && port_source_fits(&another, moved),
		"only the peer with the same six-byte name is held to the old route");
	now++;
	check(port_source_fits(&peer, moved), "a silent peer may change routes after two seconds");
	two_routes = true;
	now += 999;
	check(port_ways(&peer, 1000, ways) == 1, "use the recent route alone");
	now++;
	check(port_ways(&peer, 1000, ways) == 2, "try both cards again after three seconds");
	two_routes = false;
	memcpy(another.abOnline + 12, moved, 4);
	check(port_names_host(&another, moved), "the fourth alternate card counts too");
	XNetUnregisterInAddr(address);
	send_error = PORT_NET_ERROR_UNREACHABLE;
	check(send_game(address, "play") == 4, "a lost route alone must not end a match");
	send_error = PORT_NET_ERROR_OTHER;
	port_net_set_last(PORT_NET_ERROR_WOULD_BLOCK, 23);
	XNetConnect(address);
	check(reason == PORT_NET_ERROR_WOULD_BLOCK && detail == 23, "a failed probe preserves the game's error");
	check(send_game(address, "play") < 0 && WSAGetLastError() == 42, "a different send failure reaches the game");
	send_error = 0;
	XNetCleanup();
}

/* Keep track of hosts that advertise through several cards or share
   the same address. A late hello belongs to the run that sent it. */
static void neighbor_changes()
{
	XNKEY key = {};
	port_net_address ways[port_everybody_room];
	XNetStartup(NULL);
	XNetRegisterKey(&kid, &key);
	everybody_near = true;
	XNetGetEthernetLinkStatus();
	int first = hellos;
	now += 5000;
	XNetGetEthernetLinkStatus();
	check(hellos == first + 1, "a host advertises every five seconds");
	everybody_near = false;
	BYTE source[] = {192, 0, 2, 2};
	/* A second card may first tell of the old run after the
	   first card has already announced the new one. */
	deliver(hello_from(source, 1));
	deliver(hello_from(source, 2));
	XNetXnAddrToInAddr(&peer, &kid, &address);
	XNetConnect(address);
	deliver(old_reply(outgoing, peer, own));
	deliver(hello_from(source, 1));
	check(XNetGetConnectStatus(address) == port_connected, "the old run on the first card ends nothing");
	two_routes = true;
	deliver(hello_from(peer.abOnline, 1));
	check(XNetGetConnectStatus(address) == port_connected, "nor does the old run on another card");
	two_routes = false;
	XNetCleanup();
	XNetStartup(NULL);
	packet hello = hello_from(source, 1);
	hello.body[0] = 0;
	int before = hellos;
	deliver(hello);
	check(hellos == before + 1, "a new neighbor hears from us");
	for (int i = 1; i <= 4; i++)
	{
		now++;
		hello.frame.sender[machine_name_offset]++;
		deliver(hello);
	}
	check(port_everybody(1001, ways) == 4, "keep at most four copies per host");
	now += 600000;
	check(!port_everybody(1001, ways), "the last neighbor expires at ten minutes");
	XNetCleanup();
}

/* Give one frame a continuous stream. After 64 reads at a millisecond
   each there must be time to play, even if the host has more waiting. */
static void busy_socket()
{
	packet plain = hello_from((const BYTE *)&peer, 1);
	plain.frame.kind = PORT_NET_FRAME_PLAIN;
	plain.frame.again = 1;
	char byte;
	port_allowance burst = {};
	for (int i = 0; i < 32; i++)
		port_allowed(&burst, 32, 50);
	check(!port_allowed(&burst, 32, 50), "stop after the last broadcast in a burst");
	port_read_anew();
	read_delay = 1;
	bool accepted = true;
	for (unsigned i = 1; i <= 256; i++)
	{
		if (i % 64 == 1 && i != 1)
		{
			now += 39;
			check(recvfrom(game_socket, &byte, 1, 0, NULL, NULL) < 0 && incoming.size,
				"39 ms is too early to resume reading");
			now++;
		}
		port_write_le32(plain.frame.number, 0x80000000u + i);
		incoming = plain;
		accepted &= recvfrom(game_socket, &byte, 1, 0, NULL, NULL) == 1;
		if (!(i % 64))
		{
			incoming = plain;
			accepted &= recvfrom(game_socket, &byte, 1, 0, NULL, NULL) == -1 &&
				incoming.size && WSAGetLastError() == WSAEWOULDBLOCK;
		}
	}
	check(accepted, "64 reads each time, then the game must wait");
	incoming.size = 0;
	XNetGetEthernetLinkStatus();
	port_write_le32(plain.frame.number, 0x80000001u);
	incoming = plain;
	check(recvfrom(game_socket, &byte, 1, 0, NULL, NULL) == -1 && !incoming.size,
		"the next frame resumes reading and remembers all 256 duplicates");
	read_delay = 0;
}

/* The game's bind fails after the probe port opened. Keep the link
   down for the second poll, then retry the port or choose a new base. */
static void socket_calls()
{
	fd_set read = {1, {game_socket}}, write = {1, {game_socket}}, errors = {1, {probe_socket}};
	timeval interval = {0, 1};
	check(select(0, &read, &write, &errors, &interval) == 2 && read.port_count &&
		!write.port_count && errors.port_count, "round up a short wait and keep each kind of readiness separate");
	check(socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP) >= 0, "the game can open a voice and data socket");
	BYTE local[ipv4_size] = {AF_INET};
	sockaddr *to = (sockaddr *)local;
	port_write_be16(local + ipv4_port_offset, 65535 - base_of(1));
	check(!bind(game_socket, to, sizeof(local)) && bound_port == 65535, "the last host port is usable");
	port_write_be16(local + ipv4_port_offset, 65536 - base_of(1));
	check(bind(game_socket, to, sizeof(local)) == -1 && reason == PORT_NET_ERROR_OTHER, "reject a port past the end");
	port_write_be16(local + ipv4_port_offset, 1000);
	check(sendto(game_socket, "x", 1, 1, to, sizeof(local)) < 0 && reason == PORT_NET_ERROR_OTHER, "send flags are not supported");
	for (int automatic = 0; automatic < 2; automatic++)
	{
		list_of_games_test = automatic;
		XNetStartup(NULL);
		bind_fails = true;
		check(bind(game_socket, to, sizeof(local)) < 0 && XNetGetEthernetLinkStatus() &&
			!XNetGetEthernetLinkStatus(), "a refused port brings the link down on the second poll");
		now += 999;
		int tried = binds, closed = closes;
		check(!XNetGetEthernetLinkStatus() && tried == binds, "no early retry");
		now++;
		port_net_set_last(PORT_NET_ERROR_WOULD_BLOCK, 17);
		if (!automatic)
		{
			check(!XNetGetEthernetLinkStatus() && binds == tried + 1 && closes == closed + 1 &&
				reason == PORT_NET_ERROR_WOULD_BLOCK && detail == 17, "retry once, close and restore the error");
			now += 1000;
		}
		bind_fails = false;
		check(XNetGetEthernetLinkStatus() && new_bases == automatic, "a free port restores the link");
		XNetCleanup();
	}
	list_of_games_test = false;
	bind_fails = true;
	bind(game_socket, to, sizeof(local));
	bind_fails = false;
	XNetStartup(NULL);
	check(XNetGetEthernetLinkStatus() && XNetGetEthernetLinkStatus(), "a restart forgets the old bind failure");
	card_down = true;
	check(!XNetGetEthernetLinkStatus(), "losing the card lowers the link");
	card_down = false;
	busy_socket();
	XNetCleanup();
}

/* Each table must accept its last entry. A target that cannot be
   reached is complete immediately, without holding up the others. */
static void probe_limits()
{
	XNetStartup(NULL);
	XNKID ids[9] = {};
	for (int i = 0; i < 9; i++)
	{
		ids[i].ab[0] = i;
		int status = XNetQosListen(&ids[i], NULL, 0, 0, XNET_QOS_LISTEN_ENABLE);
		check((status == 0) == (i < 8), "eight listeners fit");
	}
	XNQOS *jobs[33] = {};
	for (int i = 0; i < 33; i++)
	{
		int status = XNetQosServiceLookup(0, 0, &jobs[i]);
		check((status == 0) == (i < 32), "32 simultaneous lookups fit");
	}
	for (XNQOS *job : jobs)
		if (job)
			XNetQosRelease(job);
	const XNADDR *targets[64] = {&peer};
	const XNKID *sessions[64] = {&kid};
	XNQOS *result = NULL;
	check(!XNetQosLookup(64, targets, sessions, NULL, 0, 0, 0, 2, 0, 0, 0, &result) &&
		result && result->cxnqosPending == 1, "only the target with an address is pending");
	XNetQosRelease(result);
	send_error = PORT_NET_ERROR_OTHER;
	check(!XNetQosLookup(64, targets, sessions, NULL, 0, 0, 0, 1, 0, 0, 0, &result) &&
		result && !result->cxnqosPending, "an unsent probe and 63 missing targets finish at once");
	send_error = 0;
	XNetQosRelease(result);
	XNetQosLookup(1, targets, sessions, NULL, 0, 0, 0, 17, 0, 0, 0, &result);
	for (int i = 0; i < 16; i++)
	{
		now += 100;
		XNetGetEthernetLinkStatus();
	}
	check(result && result->axnqosinfo[0].cProbesXmit == 16, "at most sixteen probes per target");
	XNetQosRelease(result);
	XNetCleanup();
	check(!live_blocks, "release returns all probe memory");
	/* Shut down before the first hello. */
	XNetStartup(NULL);
	XNetCleanup();
	int before = binds;
	XNetGetEthernetLinkStatus();
	check(binds == before, "polling a stopped transport does not reopen the probe port");
}

/* One listener supplies a description and a rate. The observer asks for
   measurements too, so only its first probe needs the description. */
static void listener_data()
{
	XNetStartupParams limits = {};
	limits.cfgQosDataLimitDiv4 = 1;
	const XNADDR *target = &peer;
	const XNKID *session = &kid;
	XNQOS *result = NULL;
	reloads = closes = nonblocking = 0;
	bind_fails = true;
	XNetStartup(&limits);
	check(reloads == 1 && closes == 1 && bound_port == (int)probe_port && nonblocking,
		"start rereads settings and closes a refused nonblocking probe socket");
	const int start_binds = binds;
	check(XNetGetEthernetLinkStatus() == XNET_ETHERNET_LINK_ACTIVE &&
		XNetGetEthernetLinkStatus() == XNET_ETHERNET_LINK_ACTIVE && binds == start_binds + 2,
		"the link stays up and each hello retries the busy probe port");
	check(XNetQosLookup(1, &target, &session, NULL, 0, 0, 0, 1, 0, 0, 0, &result) && !result,
		"no measurement can start while the probe port is taken");
	bind_fails = false;
	BYTE data[] = {1, 2, 3, 4, 5};
	const DWORD describe = XNET_QOS_LISTEN_ENABLE | port_qos_listen_data;
	check(!XNetQosListen(&kid, data, 4, 8192, describe | port_qos_listen_rate) &&
		XNetQosListen(&kid, data, 5, 0, describe),
		"the listener accepts exactly four bytes and rejects five");
	for (int size : {1, 4})
	{
		XNetQosListen(&kid, data, size, 0, describe);
		check(!XNetQosLookup(1, &target, &session, NULL, 0, 0, 0, size == 1 ? 0 : 2, 4096, 0, 0, &result),
			"the lookup starts after the port is free");
		if (!result)
			break;
		machine = 2;
		deliver(outgoing);
		machine = 1;
		deliver(outgoing);
		XNQOSINFO &info = result->axnqosinfo[0];
		check(info.cbData == size && info.pbData && !memcmp(info.pbData, data, size) &&
			info.dwDnBitsPerSec == 8192 && info.dwUpBitsPerSec == 4096, "session data and both rates arrive intact");
		if (size == 1)
			check(!result->cxnqosPending, "one answer completes the data-only lookup");
		else
		{
			now += 400;
			XNetGetEthernetLinkStatus();
			check(outgoing.frame.kind == PORT_NET_FRAME_QOS_PROBE && !outgoing.body[place_of_data_mark],
				"the next measurement does not ask again for data");
		}
		XNetQosRelease(result);
	}
	XNQOS *pending = NULL;
	XNetQosLookup(1, &target, &session, NULL, 0, 0, 0, 1, 0, 0, 0, &pending);
	int before = closes;
	XNetCleanup();
	check(pending && !pending->cxnqosPending, "shutdown finishes a pending measurement");
	XNetQosRelease(pending);
	check(closes == before + 1 && reloads == 2 && XNetQosListen(&kid, NULL, 0, 0, XNET_QOS_LISTEN_RELEASE),
		"cleanup drops the listener, closes its socket and refreshes settings");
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
	check(!XNetStartup(&parameters) && !WSAStartup(2, NULL) && !XOnlineStartup(NULL), "the network libraries start");
	XNetRegisterKey(&kid, &key);
	check(XNetGetTitleXnAddr(&own) == XNET_GET_XNADDR_STATIC, "this copy has an address");
	machine = 2;
	XNetGetTitleXnAddr(&peer);
	machine = 1;

	/* A peer at base 30000 with six bytes of value 2. Keep the wire
	   value independent of the routine used by both simulated copies. */
	check(port_mark_of(&peer) == 0x1027dd04u, "an older copy recognizes the destination mark");
	late_listener_and_silence();
	join_and_close();
	game_traffic();
	close_after_key_release();
	XOnlineCleanup();
	WSACleanup();
	XNetCleanup();
	machine = 1;
	XNetStartup(&parameters);
	XNetRegisterKey(&kid, &key);
	deadlines();
	send_order();
	started_again();
	XNetCleanup();
	hello_at_the_start(&parameters);
	registrations();
	address_limits();
	route_changes();
	neighbor_changes();
	socket_calls();
	listener_data();
	probe_limits();
	orders::search(argc > 1 ? atoi(argv[1]) : 6);
	browser::search();
	printf("%d of %d connection checks passed\n", checks - failures, checks);
	return failures != 0;
}
