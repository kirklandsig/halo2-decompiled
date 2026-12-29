/* port: tests how the native networking (online_native.h) handles network
   changes, strangers and floods of datagrams. Start with the parts table
   in main to find a test by name. receive_frame and transport_frame
   simulate the game's network calls for one frame.

   This file builds like a game file. The cn_ calls below are its host side,
   changing_network_test_host.c. changing_network_test.py runs each
   part separately in a private network.

   It makes the console's calls in the game's order: a receive frame reads the four
   sockets until none gives a packet (network_link_receive 0x92f80), then polls the
   link (transport_update 0x8d7e0), and starts or stops the transport when the
   link's bit changes (transport_start_network_libraries 0x8d840,
   transport_shutdown 0x8d970). */
#include "xhv.h"
#include "changing_network_test_host.h"
#include "network_address_checks.h"
#include "online_native.h"
#include <stdio.h>
#include <string.h>

/* The addresses of the networks made here are ones set aside for documents. */
static const BYTE lan_address[4] = { 203, 0, 113, 5 };
static const BYTE virtual_address[4] = { 203, 0, 113, 129 };   /* a virtual machine's network's */
static const BYTE moved_address[4] = { 203, 0, 113, 70 };
static const BYTE tunnel_address[4] = { 203, 0, 113, 130 };
static const BYTE office_address[4] = { 198, 51, 100, 7 };
static const BYTE this_machine[4] = { 127, 0, 0, 1 };

static int failures;

static void check(bool ok, const char *what)
{
	printf("  %s: %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		failures++;
	cn_flush();
}

/* Return the address in dotted decimal. The last four results remain available. */
static const char *dotted(const void *bytes)
{
	static char text[4][20];
	static int at;
	const BYTE *b = (const BYTE *)bytes;
	at = (at + 1) & 3;
	sprintf(text[at], "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
	return text[at];
}

/* ---- the game's transport, as far as the link goes ---- */

static bool started;                 /* g_transport_globals.started */
static bool own_known;               /* g_transport_and_bandwidth_globals.is_title_address_resolved */
static XNADDR own_kept;              /* g_transport_and_bandwidth_globals.title_xnet_address */
static int starts, stops;
static int without_network, longest_stop;   /* the frames in a row since a stop, and the most there were */

/* The game reads connections first, then both ends of its loopback connection,
   then messages without a connection. Only the last socket can broadcast. */
enum { connection_endpoint, first_loopback_endpoint, second_loopback_endpoint, message_endpoint, endpoint_count };
static long endpoints[endpoint_count] = { -1, -1, -1, -1 };
static const WORD endpoint_ports[endpoint_count] = {
	k_connection_port, k_loopback_first_port, k_loopback_second_port, k_message_gateway_port
};

static const int MAX_SESSION_DATA_BYTES = 0xff * 4;  /* cfgQosDataLimitDiv4 counts groups of four bytes. */
static const DWORD QOS_LISTEN_SET_DATA = 4;
static const int PROBE_PAYLOAD_BYTES = 8;

static void close_ports(void)
{
	for (int i = 0; i < endpoint_count; i++)
	{
		if (endpoints[i] != -1)
			closesocket(endpoints[i]);
		endpoints[i] = -1;
	}
}

/* Write the game's IPv4 socket address with the port in network byte order. */
static void socket_address(BYTE *address, const void *host, WORD port)
{
	memset(address, 0, 16);
	address[0] = AF_INET;
	port_write_be16(address + 2, port);
	memcpy(address + 4, host, 4);
}

/* Opens and binds the game's four ports. When one fails it names that port and
   closes the others: all four or none, as network_link_open 0x92bf0 does. */
static void open_ports(void)
{
	static const BYTE any_address[4] = { 0 };
	for (int i = 0; i < endpoint_count; i++)
	{
		BYTE address[16];
		DWORD on = 1;
		LONG yes = 1;
		socket_address(address, any_address, endpoint_ports[i]);
		endpoints[i] = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
		if (bind(endpoints[i], (const sockaddr *)address, sizeof(address)) || ioctlsocket(endpoints[i], FIONBIO, &on) ||
			(i == message_endpoint && setsockopt(endpoints[i], SOL_SOCKET, SO_BROADCAST, (const char *)&yes, 4)))
		{
			printf("  (port %u could not be opened)\n", endpoint_ports[i]);
			close_ports();
			return;
		}
	}
}

/* Return true when the connection and message sockets are both open. */
static bool game_ports_open(void)
{
	return endpoints[connection_endpoint] != -1 && endpoints[message_endpoint] != -1;
}

/* Asks the port for this machine's address until there is one, then keeps it in
   own_kept, as transport_title_address_update 0x7a9b0 does. */
static void own_address(void)
{
	XNADDR address;
	if (own_known)
		return;
	DWORD flags = XNetGetTitleXnAddr(&address);
	if (flags != XNET_GET_XNADDR_PENDING && flags != XNET_GET_XNADDR_NONE)
	{
		own_kept = address;
		own_known = true;
	}
}

static void transport_frame(void)
{
	bool up = (XNetGetEthernetLinkStatus() & XNET_ETHERNET_LINK_ACTIVE) != 0;
	if (up && !started)
	{
		XNetStartupParams parameters;
		WSADATA data;
		memset(&parameters, 0, sizeof(parameters));
		parameters.cfgKeyRegMax = 8;
		parameters.cfgSecRegMax = 40;
		parameters.cfgQosDataLimitDiv4 = MAX_SESSION_DATA_BYTES / 4;
		XNetStartup(&parameters);
		WSAStartup(0x0002, &data);
		started = true;
		starts++;
		own_address();
		open_ports();
	}
	else if (!up && started)
	{
		close_ports();
		own_known = false;
		started = false;
		stops++;
		WSACleanup();
		XNetCleanup();
	}
	if (up)
		own_address();
	without_network = started || !stops ? 0 : without_network + 1;
	if (without_network > longest_stop)
		longest_stop = without_network;
}

/* Reads the game's sockets until none gives a packet from a nonzero address, as network_link_receive does.
   Passes each such packet to take or discards it if take is NULL. */
static void receive_frame(void (*take)(int endpoint, const BYTE *data, int size, DWORD from))
{
	bool received;
	do
	{
		received = false;
		for (int i = 0; !received && i < endpoint_count; i++)
		{
			static BYTE buffer[0x1000];
			BYTE from[0x1c];
			int from_length = sizeof(from);
			if (endpoints[i] == -1)
				continue;
			int read = recvfrom(endpoints[i], (char *)buffer, sizeof(buffer), 0, (sockaddr *)from, &from_length);
			DWORD address;
			memcpy(&address, from + 4, 4);
			if (read > 0 && address)
			{
				received = true;
				if (take)
					take(i, buffer, read, address);
			}
		}
	}
	while (received);
}

/* Update the transport without reading the four game sockets until the given time has elapsed.
   The port availability test includes the time it spends occupying the ports. */
static void frames(unsigned milliseconds, int pause_ms = 10, unsigned start = port_net_milliseconds())
{
	while (port_net_milliseconds() - start < milliseconds)
	{
		transport_frame();
		cn_sleep(pause_ms);
	}
}

/* Run exactly count updates with a 100 ms pause after each, even if a slow update extends the test. */
static void run_spaced_frames(int count)
{
	for (int i = 0; i < count; i++)
	{
		transport_frame();
		cn_sleep(100);
	}
}

/* Runs frames until the game keeps this address. Returns true when it does, and
   false after a minute. It waits that long because a system whose network
   changes all the time is slow to list its cards. */
static bool keeps(const BYTE *address)
{
	const unsigned start = port_net_milliseconds();
	while (!own_known || memcmp(&own_kept, address, 4))
	{
		if (port_net_milliseconds() - start > 60000)
			return false;
		frames(100);
	}
	return true;
}

/* Makes a session's key and registers it. From then on a session is on. */
static void start_session(XNKID *kid, XNKEY *key)
{
	XNetCreateKey(kid, key);
	XNetRegisterKey(kid, key);
}

/* Writes a datagram header to out and returns its length in bytes.
   It matches a copy of the port with PORT_ONLINE_ADDRESS and a port
   base set. In the sender's XNADDR, the address starts at byte 0 and
   the port base at byte 8. The machine name at byte 10 repeats the
   four address bytes followed by the two port base bytes. */
static int header(BYTE *out, int kind, const BYTE *host, unsigned base, const XNKID *kid)
{
	port_net_frame frame;
	memset(&frame, 0, sizeof(frame));
	memcpy(frame.magic, PORT_NET_MAGIC, 4);
	frame.kind = (unsigned char)kind;
	memcpy(frame.sender, host, 4);
	port_write_be16(frame.sender + 8, base);
	memcpy(frame.sender + 10, host, 4);
	port_write_be16(frame.sender + 14, base);
	if (kid)
		memcpy(frame.kid, kid, 8);
	memcpy(out, &frame, sizeof(frame));
	return PORT_NET_FRAME_SIZE;
}

/* Write a probe and return its total length. Zero in payload byte 6 asks for no session data
   (online_probes.cpp). The first four bytes hold the lookup ID. */
static int probe_without_data(BYTE *out, const BYTE *host, unsigned base, const XNKID *kid)
{
	int length = header(out, PORT_NET_FRAME_QOS_PROBE, host, base, kid);
	memset(out + length, 0, PROBE_PAYLOAD_BYTES);
	return length + PROBE_PAYLOAD_BYTES;
}

static const unsigned test_base = PORT_NET_PORT_BASE_DEFAULT;
static const int probe_port = 1002;    /* Add the copy's base, as in online_probes.cpp. */
static const int asker_port = 40999;   /* The test's own socket uses this port directly. */

/* Keep each network setup in one shell command, including any routes added after the card. */
#define ADD_LAN_CARD "ip link add lan0 type dummy; ip addr add 203.0.113.5/26 brd 203.0.113.63 dev lan0; ip link set lan0 up"
#define ADD_VM_CARD "ip link add vm0 type dummy; ip addr add 203.0.113.129/26 brd 203.0.113.191 dev vm0; ip link set vm0 up"
static const char card_out[] = "ip link set lan0 down";
static const char card_in[] = "ip link set lan0 up; ip addr replace 203.0.113.5/26 brd 203.0.113.63 dev lan0";
static const char address_out[] = "ip addr flush dev lan0";

/* ---- cards: which of several network cards is taken ---- */

static void cards(void)
{
	/* a virtual machine's network came first; the way out is the second */
	cn_system(ADD_VM_CARD ";"
		ADD_LAN_CARD ";"
		"ip route add default via 203.0.113.1");
	transport_frame();
	printf("  the port took %s\n", dotted(&own_kept));
	check(own_known && !memcmp(&own_kept, lan_address, 4), "the card the system sends from is taken, not a virtual machine's");
}

/* ---- tunnel: the system's default route goes through a private network ---- */

static void tunnel(void)
{
	if (cn_tunnel("tun0") < 0)
	{
		printf("  no tunnel on this system: left out\n");
		return;
	}
	cn_system("ip addr add 203.0.113.130/32 dev tun0; ip link set tun0 up; ip route add default dev tun0;"
		ADD_LAN_CARD);
	transport_frame();
	printf("  the port took %s\n", dotted(&own_kept));
	check(own_known && !memcmp(&own_kept, lan_address, 4),
		"the card that can broadcast is taken: a search for a game does not go through a tunnel");
	check(!memcmp((const BYTE *)&own_kept + port_address_others, tunnel_address, 4), "and the others are told of the tunnel's address beside it");
	const unsigned char member[4] = {198, 51, 100, 212}, stranger[4] = {198, 51, 100, 213};
	check(port_net_place(member) == PORT_NET_PLACE_FAR, "through a way that takes everything, everybody is far");
	/* a private network that joins its PCs one by one */
	cn_system("ip route replace default via 203.0.113.1 dev lan0; ip route add 198.51.100.212 dev tun0");
	/* (the port asks for the cards once a second, on a thread of its own) */
	for (int i = 0; i < 600 && port_net_place(member) != PORT_NET_PLACE_NEAR; i++)
		frames(100);
	check(port_net_place(member) == PORT_NET_PLACE_NEAR && port_net_place(stranger) == PORT_NET_PLACE_FAR,
		"a PC that the system has a way of its own to is near, and any other far one is not");
}

/* ---- cable: a second card comes up in the middle of a game ---- */

static void cable(void)
{
	XNKID kid;
	XNKEY key;
	IN_ADDR in;
	cn_system("ip link add wire0 type dummy; ip addr add 203.0.113.6/26 brd 203.0.113.63 dev wire0;"
		"ip link add air0 type dummy; ip addr add 203.0.113.5/26 brd 203.0.113.63 dev air0; ip link set air0 up;"
		"ip route add default via 203.0.113.1 dev air0 metric 600");
	transport_frame();
	start_session(&kid, &key);
	printf("  the game kept %s\n", dotted(&own_kept));
	cn_system("ip link set wire0 up; ip route add default via 203.0.113.1 dev wire0 metric 100");
	run_spaced_frames(30);
	XNADDR now;
	XNetGetTitleXnAddr(&now);
	printf("  three seconds after the cable went in the port's datagrams say %s (starts %d, stops %d)\n", dotted(&now), starts, stops);
	check(starts == 1 && stops == 0 && !memcmp(&now, &own_kept, sizeof(now)), "the address stays while its card is up");
	XNetXnAddrToInAddr(&own_kept, &kid, &in);
	printf("  the game's own address turns into %s\n", dotted(&in));
	check(!memcmp(&in, this_machine, 4), "and is still this machine's own (127.0.0.1)");
}

/* ---- late: in the menus, no session: the real network comes after another ---- */

static void late(void)
{
	cn_system(ADD_VM_CARD ";"
		"ip link add lan0 type dummy");
	transport_frame();
	printf("  the game kept %s\n", dotted(&own_kept));
	cn_system("ip addr add 203.0.113.5/26 brd 203.0.113.63 dev lan0; ip link set lan0 up;"
		"ip route add default via 203.0.113.1");
	const bool taken_over = keeps(lan_address);
	printf("  after the network came the game keeps %s (starts %d, stops %d)\n", dotted(&own_kept), starts, stops);
	check(taken_over, "with no session on, as in the game's menus, the game goes over to the network that came");
}

/* ---- slow-list: the system takes three seconds to list its cards ---- */

/* Checks that the game takes the first network that appears and then
   switches to a better one as each list arrives. The PC starts without
   a network. After the initial list, the game's own thread must never
   ask the system for the cards or their hardware addresses, which
   identify the machine. */
static void slow_list(void)
{
	transport_frame();
	cn_slow_cards(3000);
	cn_system(ADD_VM_CARD);
	const bool first = keeps(virtual_address);
	printf("  the game keeps %s; its own thread asked %d time(s)\n", dotted(&own_kept), cn_asked_by_game());
	check(first && cn_asked_by_game() == 0, "the first network is taken once the list is there, and no frame of the game waits for the system");
	cn_system(ADD_LAN_CARD ";"
		"ip route add default via 203.0.113.1");
	const bool better = keeps(lan_address);
	printf("  the game keeps %s; its own thread asked %d time(s)\n", dotted(&own_kept), cn_asked_by_game());
	check(better && cn_asked_by_game() == 0, "and so is the better one that comes later");
}

/* ---- tunnel-later: a private network is started after the game ---- */

/* whether the machine's address, as the game keeps it, names the tunnel's */
static bool tunnel_is_named(void)
{
	bool named = false;
	for (int i = 0; i < PORT_NET_OTHERS; i++)
		named = named || !memcmp((const BYTE *)&own_kept + port_address_others + 4 * i, tunnel_address, 4);
	return named;
}

static void tunnel_later(void)
{
	static const char tunnel_in[] = "ip addr add 203.0.113.130/32 dev tun0; ip link set tun0 up";
	XNKID kid;
	XNKEY key;
	if (cn_tunnel("tun0") < 0)
	{
		printf("  no tunnel on this system: left out\n");
		return;
	}
	cn_system(ADD_LAN_CARD ";"
		"ip route add default via 203.0.113.1");
	transport_frame();
	start_session(&kid, &key);
	cn_system(tunnel_in);
	frames(3000);
	check(starts == 1 && stops == 0 && !tunnel_is_named(), "a private network that starts with a session on changes nothing in it");
	XNetUnregisterKey(&kid);
	frames(3500);
	printf("  back in the menus the game keeps %s (starts %d, stops %d; %d frame(s) without a network)\n", dotted(&own_kept), starts, stops, longest_stop);
	check(started && starts == 2 && !memcmp(&own_kept, lan_address, 4) && tunnel_is_named(),
		"with none on, as in the game's menus, the others are told of its address too");
	/* a system link list opened without a network stays empty until it is opened again */
	check(longest_stop == 1, "for that the game's network stops for one frame, not until the next second's look");
	cn_system("ip link set tun0 down; ip addr flush dev tun0");
	frames(2500);
	cn_system(tunnel_in);
	frames(2500);
	check(starts == 2 && stops == 1, "one that goes and comes back is no news: the transport goes on");
}

/* ---- others: whom a machine's other addresses are told ---- */

/* Reads from the test socket and skips datagrams too short for the port's header.
   Returns true if it copies a header into frame. */
static bool next_frame(int s, port_net_frame *frame)
{
	BYTE data[2048];
	int read;
	while ((read = cn_socket_read(s, data, sizeof(data))) > 0)
	{
		if (read < PORT_NET_FRAME_SIZE)
			continue;
		memcpy(frame, data, sizeof(*frame));
		return true;
	}
	return false;
}

/* whether a datagram names its sender's other addresses */
static bool names_others(const port_net_frame *frame)
{
	static const BYTE none[PORT_NET_OTHERS * 4] = { 0 };
	return memcmp(frame->sender + port_address_others, none, sizeof(none)) != 0;
}

static const unsigned far_base = 40000;    /* the base of the other machine that the test itself is */

static void others(void)
{
	static const BYTE everybody[4] = { 255, 255, 255, 255 };
	XNKID kid;
	XNKEY key;
	IN_ADDR in;
	XNADDR peer;
	BYTE address[16], probe[80];
	port_net_frame frame;
	cn_system("ip link set lo up; " ADD_LAN_CARD ";"
		"ip link add office0 type dummy; ip addr add 198.51.100.7/24 brd 198.51.100.255 dev office0; ip link set office0 up;"
		"ip route add default via 203.0.113.1");
	cn_setenv("PORT_ONLINE_LINK_BASES", "40000");
	transport_frame();
	start_session(&kid, &key);
	check(started && memcmp((const BYTE *)&own_kept + port_address_others, office_address, 4) == 0, "a PC on two networks names its other address to the game");
	int link = cn_socket("0.0.0.0", k_message_gateway_port + (int)far_base);
	int asker = cn_socket("203.0.113.5", asker_port);
	int member = cn_socket("203.0.113.5", k_connection_port + (int)far_base);
	socket_address(address, everybody, k_message_gateway_port);
	check(sendto(endpoints[message_endpoint], "search", 6, 0, (const sockaddr *)address, sizeof(address)) == 6 &&
		next_frame(link, &frame) && frame.kind == PORT_NET_FRAME_PLAIN && !names_others(&frame), "a search, which everybody hears, does not");
	XNetQosListen(&kid, NULL, 0, 0, XNET_QOS_LISTEN_ENABLE);
	int length = probe_without_data(probe, lan_address, far_base, &kid);
	cn_socket_send(asker, "203.0.113.5", probe_port + (int)test_base, probe, length);
	frames(50);
	check(next_frame(asker, &frame) && frame.kind == PORT_NET_FRAME_QOS_REPLY && !names_others(&frame), "nor does the answer to somebody's probe");
	peer = own_kept;
	port_write_be16((BYTE *)&peer + 8, far_base);
	XNetXnAddrToInAddr(&peer, &kid, &in);
	socket_address(address, &in, k_connection_port);
	check(sendto(endpoints[connection_endpoint], "x", 1, 0, (const sockaddr *)address, sizeof(address)) == 1 &&
		next_frame(member, &frame) && frame.kind == PORT_NET_FRAME_SECURE && names_others(&frame), "what goes to a member of the session does: the game there compares the address whole");
}

/* ---- nobody: a session's description names an address that is no other machine's ---- */

/* Starts a quality-of-service lookup of host and returns the number of
   datagrams read from socket s that are long enough to hold a header.
   The socket listens on the other copy's probe port. */
static int probes_to(const BYTE *host, int s)
{
	XNKID kid;
	XNKEY key;
	XNADDR machine;
	const XNADDR *machines = &machine;
	const XNKID *kids = &kid;
	const XNKEY *keys = &key;
	XNQOS *result = NULL;
	port_net_frame frame;
	int count = 0;
	memset(&key, 0, sizeof(key));
	memset(&kid, 7, sizeof(kid));
	header((BYTE *)&frame, PORT_NET_FRAME_PLAIN, host, far_base, NULL);
	memcpy(&machine, frame.sender, sizeof(machine));
	XNetQosLookup(1, &machines, &kids, &keys, 0, 0, 0, 1, 65536, 0, 0, &result);
	frames(50);
	if (result)
		XNetQosRelease(result);
	while (next_frame(s, &frame))
		count++;
	return count;
}

static void nobody(void)
{
	static const BYTE lan_everybody[4] = { 203, 0, 113, 63 };
	cn_system("ip link set lo up; " ADD_LAN_CARD);
	transport_frame();
	int s = cn_socket("0.0.0.0", probe_port + (int)far_base);
	check(started && s >= 0 && probes_to(lan_address, s) == 1, "a second copy on this PC, at its own ports, is asked");
	check(probes_to(lan_everybody, s) == 0, "a machine whose address is everybody's on the network is not: nobody is asked");
	check(probes_to(this_machine, s) == 0, "nor one whose address is every PC's own: no other program here is sent anything");
}

/* ---- robbed: another program takes one of the copy's ports while the network is away ---- */

static void robbed(void)
{
	unsigned base = 0;
	cn_system(ADD_LAN_CARD);
	transport_frame();
	check(starts == 1 && endpoints[connection_endpoint] != -1, "the copy has its ports");
	cn_system(card_out);
	frames(5000);
	check(stops == 1 && !started, "the network goes, and the game gives them back");
	int other = cn_socket("0.0.0.0", k_connection_port + (int)test_base);
	cn_system(card_in);
	frames(8000);
	port_net_title(NULL, &base);
	printf("  with one of them taken by another program the copy is at %u and on (starts %d, stops %d)\n", k_connection_port + base, starts, stops);
	check(started && game_ports_open() && base == test_base + PORT_NET_PORT_BASE_STEP,
		"it takes another set, and the game has its ports");
	check(starts <= 3, "and System Link does not open and close every second");
	cn_socket_close(other);
}

/* ---- moved: the host's address changes (a new lease, another network) ---- */

static void moved(void)
{
	XNKID kid;
	XNKEY key;
	IN_ADDR in;
	cn_system(ADD_LAN_CARD);
	transport_frame();
	printf("  the game kept %s\n", dotted(&own_kept));
	cn_system("ip addr del 203.0.113.5/26 dev lan0; ip addr add 203.0.113.70/26 brd 203.0.113.127 dev lan0");
	run_spaced_frames(80);
	printf("  eight seconds later the game keeps %s (starts %d, stops %d)\n", dotted(&own_kept), starts, stops);
	check(own_known && !memcmp(&own_kept, moved_address, 4), "the game has the new address");
	start_session(&kid, &key);
	XNetXnAddrToInAddr(&own_kept, &kid, &in);
	printf("  the game's own address turns into %s\n", dotted(&in));
	check(!memcmp(&in, this_machine, 4), "and it is this machine's own (127.0.0.1): it can host");
}

/* ---- gap: the network is away for a moment while a session is on ---- */

static BYTE peer_address[16];

/* frames for this long; true when each found the transport started and no
   send to the peer gave "no route" */
static bool plays_on(int milliseconds)
{
	bool good = true;
	for (int i = 0; i < milliseconds / 100; i++)
	{
		transport_frame();
		if (!started || (sendto(endpoints[connection_endpoint], "x", 1, 0, (const sockaddr *)peer_address, sizeof(peer_address)) < 0 &&
			WSAGetLastError() == WSAEHOSTUNREACH))
			good = false;
		cn_sleep(100);
	}
	return good;
}

static void session_with_a_peer(void)
{
	XNKID kid;
	XNKEY key;
	IN_ADDR in;
	XNADDR peer;
	cn_system(ADD_LAN_CARD);
	transport_frame();
	start_session(&kid, &key);
	/* another machine there: its address ends in 9 (203.0.113.9), and one byte of its name is set to 9 too */
	peer = own_kept;
	((BYTE *)&peer)[3] = 9;
	peer.abEnet[3] = 9;
	XNetXnAddrToInAddr(&peer, &kid, &in);
	socket_address(peer_address, &in, k_connection_port);
}

static void gap(void)
{
	session_with_a_peer();
	bool good = plays_on(500);
	cn_system(card_out);
	good = plays_on(1500) && good;
	cn_system(card_in);
	good = plays_on(1500) && good;
	cn_system(address_out);
	good = plays_on(1500) && good;
	cn_system(card_in);
	good = plays_on(500) && good;
	check(good && starts == 1 && stops == 0,
		"the network away for 1.5 seconds, twice: the transport goes on, and no send says \"no route\", at which the game closes the connection");
}

/* the game's own limits are 10 seconds and more: a wireless network that
   takes 8 to come back ends nothing */
static void long_gap(void)
{
	session_with_a_peer();
	cn_system(address_out);
	bool good = plays_on(8000);
	cn_system(card_in);
	good = plays_on(500) && good;
	check(good && stops == 0, "the network away for 8 seconds with a session on: the transport goes on");
}

/* a game that loads a map does not look for many seconds; a gap that
   begins just then is as long as any other */
static void gap_after_a_wait(void)
{
	session_with_a_peer();
	bool good = plays_on(300);
	cn_sleep(12000);
	cn_system(card_out);
	good = plays_on(1500) && good;
	cn_system(card_in);
	good = plays_on(1000) && good;
	check(good && stops == 0, "the network away for 1.5 seconds after 12 in which the game did not look: the transport goes on");
}

static void gone(void)
{
	session_with_a_peer();
	cn_system(card_out);
	plays_on(13000);
	check(stops == 1 && !started, "the network away for 13 seconds: the link goes down, and the game stops its transport");
	cn_system(card_in);
	plays_on(1500);
	check(starts == 2 && started, "and starts it again when the network is back");
}

/* ---- none, and IPv6 only ---- */

static void none(void)
{
	for (int i = 0; i < 5; i++)
		transport_frame();
	check(!started, "no card: the link is down");
	cn_system("ip link set lo up; ip link add six0 type dummy; ip addr add 2001:db8::5/64 dev six0; ip link set six0 up");
	frames(2500);
	check(!started, "a card with only the newer kind of address: the link is down");
	cn_system("ip addr add 203.0.113.5/26 brd 203.0.113.63 dev six0");
	for (int i = 0; i < 600 && !started; i++)
		frames(100);
	check(started && game_ports_open(), "the older kind comes later: the transport starts and opens its ports");
}

/* ---- flood: somebody sends faster than the game reads ---- */

static const int FLOOD_SEND_SECONDS = 4;
static const int FLOOD_SEND_MS = FLOOD_SEND_SECONDS * 1000;
static const int FLOOD_EXTRA_READ_MS = 100;
static const unsigned FLOOD_READ_US = (FLOOD_SEND_MS + FLOOD_EXTRA_READ_MS) * 1000;

static unsigned got[2], late_most;	/* read from the member, by port, and the longest delay in microseconds */

/* Counts a datagram of the member's and notes the longest delay. Its 12 bytes are
   the word "real", then the number and the time that cn_send writes, 4 bytes each. */
static void take_numbered(int endpoint, const BYTE *data, int size, DWORD from)
{
	(void)from;
	if (size != 12 || memcmp(data, "real", 4))
		return;
	unsigned sent, now = cn_microseconds();
	int which = endpoint == connection_endpoint ? 0 : 1;
	memcpy(&sent, data + 8, 4);
	got[which]++;
	if (now - sent > late_most)
		late_most = now - sent;
}

/* Checks how many of a member's datagrams reach the game and first loopback ports while a stranger sends
   datagrams at the given rate, with or without the port's header. Measures delivery delays and frame times. */
static void flood_at(int rate, bool with_header)
{
	static const BYTE member[4] = { 127, 0, 0, 2 }, stranger[4] = { 127, 0, 0, 3 };
	XNKID kid;
	XNKEY key;
	BYTE real[80], junk[80];
	int length, junk_length, child[3];
	start_session(&kid, &key);
	length = header(real, PORT_NET_FRAME_SECURE, member, test_base, &kid);
	memcpy(real + length, "real", 4);
	junk_length = header(junk, PORT_NET_FRAME_PLAIN, stranger, test_base, NULL);
	memcpy(junk + junk_length, "junk", 4);
	if (!with_header)
		junk[0] = 'x';               /* not the port's at all */
	got[0] = got[1] = late_most = 0;
	receive_frame(NULL);
	const int game_port = k_connection_port + (int)test_base;
	const int loopback_port = k_loopback_first_port + (int)test_base;   /* Called "voice port" in the log. */
	child[0] = cn_send("127.0.0.2", "127.0.0.1", game_port, real, length + 12, length + 4, 60, FLOOD_SEND_MS, 0);
	child[1] = cn_send("127.0.0.2", "127.0.0.1", loopback_port, real, length + 12, length + 4, 60, FLOOD_SEND_MS, 1);
	child[2] = rate ? cn_send("127.0.0.3", "127.0.0.1", game_port, junk, junk_length + 4, -1, rate, FLOOD_SEND_MS, 2) : 0;
	unsigned start = cn_microseconds(), longest = 0, frame_count = 0, busy = cn_processor_microseconds();
	while (cn_microseconds() - start < FLOOD_READ_US)
	{
		unsigned before = cn_microseconds();
		receive_frame(take_numbered);
		transport_frame();
		unsigned took = cn_microseconds() - before;
		if (took > longest)
			longest = took;
		frame_count++;
		cn_sleep(14);
	}
	busy = cn_processor_microseconds() - busy;
	for (int i = 0; i < 3; i++)
		cn_wait(child[i]);
	unsigned sent = cn_sent(0) + cn_sent(1), read = got[0] + got[1];
	printf("  a stranger's %5u a second: the member's datagrams read %u of %u (game port %u, voice port %u), at most %u ms late; "
		"%u frames, %u us of the processor a frame, the longest %u ms\n",
		rate ? cn_sent(2) / FLOOD_SEND_SECONDS : 0, read, sent, got[0], got[1], late_most / 1000,
		frame_count, busy / frame_count, longest / 1000);
	char what[96];
	sprintf(what, "nine of ten of a member's datagrams are read under %d a second %s", rate,
		with_header ? "with the port's header" : "that are not the port's");
	check(read * 10 >= sent * 9 && sent > 100, what);
	XNetUnregisterKey(&kid);
}

static void flood(void)
{
	cn_setenv("PORT_ONLINE_ADDRESS", "127.0.0.1");
	transport_frame();
	flood_at(0, false);
	flood_at(5000, false);
	flood_at(10000, true);
}

/* ---- drown: all four ports at once, each sender tries 150,000 datagrams a second ---- */

static const int DROWN_SEND_MS = 2500;
static const unsigned DROWN_FRAME_LIMIT_US = 60 * 1000;   /* Excludes the wait the scheduler reports. */
static unsigned datagrams_read;

static void take_any(int endpoint, const BYTE *data, int size, DWORD from)
{
	(void)endpoint; (void)data; (void)size; (void)from;
	datagrams_read++;
}

static void drown(void)
{
	static const BYTE stranger[4] = { 127, 0, 0, 3 };
	BYTE junk[80];
	int child[endpoint_count];
	cn_setenv("PORT_ONLINE_ADDRESS", "127.0.0.1");
	transport_frame();
	int length = header(junk, PORT_NET_FRAME_PLAIN, stranger, test_base, NULL);
	memcpy(junk + length, "junk", 4);
	for (int i = 0; i < endpoint_count; i++)
		child[i] = cn_send("127.0.0.3", "127.0.0.1", endpoint_ports[i] + (int)test_base, junk, length + 4, -1, 150000, DROWN_SEND_MS, i);
	/* a frame's time is the clock's, without the time in which a busy PC had no processor for it */
	unsigned start = cn_microseconds(), longest = 0, longest_clock = 0, frame_count = 0;
	while (cn_microseconds() - start < DROWN_SEND_MS * 1000)
	{
		unsigned clock = cn_microseconds(), before = cn_kept_waiting_microseconds();
		receive_frame(take_any);
		transport_frame();
		unsigned waited = cn_kept_waiting_microseconds() - before;
		clock = cn_microseconds() - clock;
		unsigned took = clock > waited ? clock - waited : 0;
		longest = took > longest ? took : longest;
		longest_clock = clock > longest_clock ? clock : longest_clock;
		frame_count++;
		cn_sleep(14);
	}
	unsigned sent = 0;
	for (int i = 0; i < endpoint_count; i++)
	{
		cn_wait(child[i]);
		sent += cn_sent(i);
	}
	printf("  %u sent to the four ports in %.1f s, %u read; %u frames, the longest %u ms (%u ms without its wait for a processor)\n",
		sent, DROWN_SEND_MS / 1000.0, datagrams_read, frame_count, longest_clock / 1000, longest / 1000);
	check(sent > 0 && datagrams_read > 0, "what the four send comes to the game");
	check(longest < DROWN_FRAME_LIMIT_US && frame_count > 2, "a frame always ends, soon");
}

/* ---- probes: one machine asks the quality-of-service port again and again ---- */

static void probes(void)
{
	static const BYTE stranger[4] = { 127, 0, 0, 3 };
	static BYTE data[MAX_SESSION_DATA_BYTES], back[2048];
	XNKID kid;
	XNKEY key;
	BYTE probe[80];
	cn_setenv("PORT_ONLINE_ADDRESS", "127.0.0.1");
	transport_frame();
	start_session(&kid, &key);
	memset(data, 0x55, sizeof(data));
	XNetQosListen(&kid, data, sizeof(data), 65536, XNET_QOS_LISTEN_ENABLE);
	XNetQosListen(&kid, data, sizeof(data), 65536, QOS_LISTEN_SET_DATA);
	int length = probe_without_data(probe, stranger, test_base, &kid);
	/* The answers come back to a socket of the test's. */
	int s = cn_socket("127.0.0.3", asker_port);
	unsigned asked = 0, answered = 0, bytes = 0, longest = 0, frame_count = 0;
	unsigned busy = cn_processor_microseconds(), socket_time = 0;
	unsigned start = cn_microseconds();
	while (cn_microseconds() - start < 3000000)
	{
		unsigned t = cn_processor_microseconds();
		for (int i = 0; i < 160; i++)
		{
			probe[PORT_NET_FRAME_SIZE] = (BYTE)asked;   /* Vary the low byte of the lookup ID. */
			if (cn_socket_send(s, "127.0.0.1", probe_port + (int)test_base, probe, length) > 0)
				asked++;
		}
		socket_time += cn_processor_microseconds() - t;
		unsigned before = cn_microseconds();
		transport_frame();
		unsigned took = cn_microseconds() - before;
		if (took > longest)
			longest = took;
		t = cn_processor_microseconds();
		for (int read; (read = cn_socket_read(s, back, sizeof(back))) > 0;)
		{
			answered++;
			bytes += (unsigned)read;
		}
		socket_time += cn_processor_microseconds() - t;
		frame_count++;
		cn_sleep(14);
	}
	busy = cn_processor_microseconds() - busy - socket_time;
	const unsigned request_bytes = asked * length;
	printf("  asked %u times (%u bytes); answered %u times with %u bytes, %.1f times as many; %u us of the processor a frame, the longest %u ms\n",
		asked, request_bytes, answered, bytes, request_bytes ? (double)bytes / request_bytes : 0.0,
		busy / frame_count, longest / 1000);
	check(answered > 0, "a probe is answered");
	check(bytes < request_bytes * 2, "the answers are not many times what was asked with");
	/* and a real lookup afterwards is answered in full */
	cn_socket_close(s);
	cn_sleep(1500);
	transport_frame();
	XNQOS *result = NULL;
	const XNADDR *address = &own_kept;
	const XNKID *kids = &kid;
	const XNKEY *keys = &key;
	XNetQosLookup(1, &address, &kids, &keys, 0, 0, 0, 8, 65536, 0, 0, &result);
	for (int i = 0; result && result->cxnqosPending && i < 100; i++)
	{
		transport_frame();
		cn_sleep(20);
	}
	check(result && result->axnqosinfo[0].cProbesRecv == 8, "a lookup of a machine that is asked normally gets its 8 answers");
	if (result)
		XNetQosRelease(result);
	XNetQosListen(&kid, NULL, 0, 0, XNET_QOS_LISTEN_RELEASE);
}

/* ---- doubles: repeated datagrams, a datagram for another machine,
   and one with a different protocol signature ---- */

/* Sends one datagram the given number of times to the game's port 1001 and
   returns how many the game then reads. */
static unsigned read_after(int s, const BYTE *data, int length, int times)
{
	datagrams_read = 0;
	for (int i = 0; i < times; i++)
		cn_socket_send(s, "127.0.0.1", k_message_gateway_port + (int)test_base, data, length);
	cn_sleep(50);
	receive_frame(take_any);
	transport_frame();
	return datagrams_read;
}

static void doubles(void)
{
	static const BYTE other[4] = { 127, 0, 0, 3 };
	BYTE data[80];
	port_net_frame frame;
	cn_setenv("PORT_ONLINE_ADDRESS", "127.0.0.1");
	transport_frame();
	int s = cn_socket("127.0.0.3", asker_port), length = header(data, PORT_NET_FRAME_PLAIN, other, test_base, NULL);
	memcpy(data + length, "word", 4);
	length += 4;
	memcpy(&frame, data, sizeof(frame));
	frame.number[0] = 7;
	memcpy(data, &frame, sizeof(frame));
	check(read_after(s, data, length, 2) == 2, "two datagrams that were sent once each are both read");
	frame.again = 1;
	memcpy(data, &frame, sizeof(frame));
	check(read_after(s, data, length, 3) == 1, "one that was sent three ways is read once");
	check(read_after(s, data, length, 1) == 0, "and not when it comes again later");
	frame.number[0] = 8;
	memcpy(data, &frame, sizeof(frame));
	check(read_after(s, data, length, 1) == 1, "the next one is read");
	frame.again = 0;
	frame.for_whom[0] = 1;
	memcpy(data, &frame, sizeof(frame));
	check(read_after(s, data, length, 1) == 0, "one with another machine's mark is not");
	frame.for_whom[0] = 0;
	memcpy(frame.magic, "port", 4);
	memcpy(data, &frame, sizeof(frame));
	check(read_after(s, data, length, 2) == 0, "nor one of another state of the port, which is told of (below)");
	cn_socket_close(s);
}

/* ---- taken: every set of ports is somebody else's (a fifth copy on one PC), until one comes free ---- */

static void taken(void)
{
	const int released = 2;
	int others[PORT_NET_PORT_BASES];
	unsigned before = port_net_milliseconds();
	cn_setenv("PORT_ONLINE_ADDRESS", "127.0.0.1");
	for (int i = 0; i < PORT_NET_PORT_BASES; i++)
		others[i] = cn_socket("0.0.0.0", k_message_gateway_port + (int)test_base + i * PORT_NET_PORT_BASE_STEP);
	frames(3500, 5, before);
	check(starts == 0 && stops == 0, "with every set of ports taken the link is never up, not for one frame, and the game starts nothing");
	check(port_net_bind_reports() == 1, "and the port says so once");
	cn_socket_close(others[released]);
	before = port_net_milliseconds();
	while (!starts && port_net_milliseconds() - before < 5000)
	{
		transport_frame();
		cn_sleep(5);
	}
	unsigned base = 0;
	port_net_title(NULL, &base);
	printf("  %u ms after a set came free the link is up, with the base %u\n", port_net_milliseconds() - before, base);
	check(starts == 1 && base == test_base + released * PORT_NET_PORT_BASE_STEP && game_ports_open(),
		"once one is free the copy takes it, and the game has its ports");
	frames(1500, 5);
	check(starts == 1 && stops == 0 && port_net_bind_reports() == 1, "and keeps it");
	for (int i = 0; i < PORT_NET_PORT_BASES; i++)
		if (i != released)
			cn_socket_close(others[i]);
}

int __cdecl main(int argc, char **argv)
{
	const char *part = argc > 1 ? argv[1] : "";
	static const struct { const char *name; void (*run)(void); } parts[] = {
		{ "cards", cards }, { "tunnel", tunnel }, { "tunnel-later", tunnel_later }, { "others", others },
		{ "nobody", nobody }, { "robbed", robbed }, { "cable", cable }, { "late", late }, { "slow-list", slow_list }, { "moved", moved }, { "gap", gap }, { "long-gap", long_gap },
		{ "gap-after-a-wait", gap_after_a_wait }, { "gone", gone }, { "none", none }, { "taken", taken }, { "doubles", doubles },
		{ "flood", flood }, { "drown", drown }, { "probes", probes } };
	for (unsigned i = 0; i < sizeof(parts) / sizeof(parts[0]); i++)
	{
		if (strcmp(part, parts[i].name))
			continue;
		parts[i].run();
		printf("%s: %s\n", part, failures ? "FAILS" : "passes");
		return failures != 0;
	}
	printf("no such part\n");
	return 2;
}
