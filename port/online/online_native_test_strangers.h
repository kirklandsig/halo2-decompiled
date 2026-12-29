/* port: Tests how native networking handles nonmembers, departing peers
   and lost quality-of-service (QoS) probes.
   Start with last_word for a departing peer, outsiders for datagrams from
   other machines, and probes_lost for missing probes and replies.
   broadcast_endpoint opens a socket for the broadcast tests in
   online_native_test.cpp. Only that file includes this one. */
#ifndef PORT_ONLINE_ONLINE_NATIVE_TEST_STRANGERS_H
#define PORT_ONLINE_ONLINE_NATIVE_TEST_STRANGERS_H

/* Sends a datagram from a loopback address with the given sender and key ID.
   The body may be empty and must fit in 64 bytes. */
static void send_forged(DWORD source, unsigned port, int kind, const XNADDR *sender, const XNKID *kid,
	const void *body, int length, int times = 1)
{
	BYTE whole[sizeof(port_net_frame) + 64];
	port_net_frame frame;
	memset(&frame, 0, sizeof(frame));
	memcpy(frame.magic, PORT_NET_MAGIC, 4);
	frame.kind = (unsigned char)kind;
	memcpy(frame.sender, sender, sizeof(frame.sender));
	memcpy(frame.kid, kid, sizeof(frame.kid));
	memcpy(whole, &frame, sizeof(frame));
	for (int i = 0; i < length; i++)
		whole[sizeof(frame) + i] = ((const BYTE *)body)[i];
	port_test_send_from(source, (unsigned short)port, whole, (int)sizeof(frame) + length, times);
}

/* Checks that a departing copy's close message reaches the peer after the session
   key is released and that the old route then expires. The observer can send the
   message after network_session_close releases the key. */
static void last_word(void)
{
	unsigned base = 0, far_base = 0;
	check(port_test_free_base(&base) == 0 && port_test_free_base(&far_base) == 0 && base != far_base, "last word: two bases");
	set_base(far_base);
	long far = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	test_socket_address any = test_ipv4(0, 1001);
	check(far != -1 && bind(far, (const sockaddr *)&any, 0x10) == 0, "last word: the peer's port");
	set_base(base);
	const XNADDR peer = test_console_address(test_loopback, far_base);
	XNKID kid;
	XNKEY key;
	IN_ADDR in;
	check(XNetCreateKey(&kid, &key) == 0 && XNetRegisterKey(&kid, &key) == 0 && XNetXnAddrToInAddr(&peer, &kid, &in) == 0,
		"last word: a session with a peer");
	long s = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP);
	test_socket_address to = test_ipv4(byte_swap(in.s_addr), 1001);
	check(XNetUnregisterKey(&kid) == 0 && XNetGetConnectStatus(in) != 2, "last word: the key released, the peer not connected");
	port_net_frame frame;
	port_net_address from;
	char buffer[64];
	check(sendto(s, "closed", 6, 0, (const sockaddr *)&to, 0x10) == 6 && wait_readable(far, 2000) &&
		port_net_receive_frame((int)far, &frame, buffer, sizeof(buffer), &from) == 6 && memcmp(buffer, "closed", 6) == 0 &&
		frame.kind == PORT_NET_FRAME_SECURE && memcmp(frame.kid, &kid, sizeof(kid)) == 0,
		"last word: it reaches the peer, under the session's key");
	IN_ADDR again;
	check(XNetRegisterKey(&kid, &key) == 0 && XNetXnAddrToInAddr(&peer, &kid, &again) == 0 && again.s_addr != in.s_addr &&
		XNetGetConnectStatus(in) != 2, "last word: joined again, the peer is a new one and the old address stays gone");
	port_test_sleep(2100);
	check(sendto(s, "closed", 6, 0, (const sockaddr *)&to, 0x10) == -1 && WSAGetLastError() == WSAEHOSTUNREACH,
		"last word: 2 seconds later the old address has no route (WSAEHOSTUNREACH)");
	XNetUnregisterKey(&kid);
	closesocket(s);
	closesocket(far);
	set_base(0);
}

/* the next datagram the game gets on s, read as it reads: its size and,
   of a secure one, the sender's secure address; -1 when there is none
   (a datagram sent on the loopback network is there when it is sent) */
static int read_now(long s, char *buffer, int size, IN_ADDR *from)
{
	test_socket_address address;
	int length = sizeof(address);
	memset(buffer, 0, (unsigned)size);
	int read = recvfrom(s, buffer, size, 0, (sockaddr *)&address, &length);
	from->s_addr = read >= 0 ? address.ipv4_address : 0;
	return read;
}

/* whatever still waits on s, read and forgotten, so one check's datagrams
   are not the next one's; frame by frame, with the link polled in each
   (transport_update), since a slow host may not read all of it in one */
static void read_out(long s)
{
	char buffer[64];
	IN_ADDR from;
	int read;
	do
	{
		XNetGetEthernetLinkStatus();
		read = 0;
		while (read_now(s, buffer, sizeof(buffer), &from) >= 0)
			read++;
	}
	while (read);
}

/* whether a secure address still stands for this console address and key */
static bool still_peer(IN_ADDR in, const XNADDR *address, const XNKID *kid)
{
	XNADDR back;
	XNKID back_kid;
	return XNetInAddrToXnAddr(in, &back, &back_kid) == 0 && memcmp(&back, address, sizeof(back)) == 0 &&
		memcmp(&back_kid, kid, sizeof(back_kid)) == 0;
}

static const DWORD here = test_loopback, elsewhere = 0x7f000002UL, third = 0x7f000003UL;

/* the machine the made-up datagrams go to, and what it knows: two sessions'
   keys, a member of the first, and another machine, whose QoS port the test
   itself reads */
static struct
{
	unsigned port, probe_port;
	long s;                                /* its game's port 1000 */
	XNKID kid, second_kid;
	XNKEY key, second_key;
	XNADDR member;
	IN_ADDR member_in;
	unsigned far_base;
	long far_probes;
} victim;

/* Opens both machines' sockets and registers the two session keys. */
static void set_up_victim(void)
{
	unsigned base = 0;
	check(port_test_free_base(&base) == 0 && port_test_free_base(&victim.far_base) == 0 && base != victim.far_base,
		"outsiders: two bases with free ports");
	set_base(victim.far_base);
	victim.far_probes = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP);
	test_socket_address any_probes = test_ipv4(0, 1002);
	check(victim.far_probes != -1 && bind(victim.far_probes, (const sockaddr *)&any_probes, 0x10) == 0, "outsiders: another machine's QoS port");

	/* the QoS port is opened once, so an earlier check's is closed first */
	XNetCleanup();
	set_base(base);
	victim.port = base + 1000u;
	victim.probe_port = base + 1002u;
	victim.s = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP);
	test_socket_address any = test_ipv4(0, 1000);
	check(victim.s != -1 && bind(victim.s, (const sockaddr *)&any, 0x10) == 0, "outsiders: port 1000");
	check(XNetCreateKey(&victim.kid, &victim.key) == 0 && XNetRegisterKey(&victim.kid, &victim.key) == 0 &&
		XNetCreateKey(&victim.second_kid, &victim.second_key) == 0 && XNetRegisterKey(&victim.second_kid, &victim.second_key) == 0,
		"outsiders: two sessions' keys");
	victim.member = test_console_address(here, 60001);
}

/* One recvfrom must skip empty datagrams and return the next payload. */
static void nothing_in_them(void)
{
	char buffer[64];
	IN_ADDR from;
	check(XNetXnAddrToInAddr(&victim.member, &victim.kid, &victim.member_in) == 0, "outsiders: a member the game knows");
	send_forged(here, victim.port, PORT_NET_FRAME_SECURE, &victim.member, &victim.kid, NULL, 0);
	send_forged(here, victim.port, PORT_NET_FRAME_PLAIN, &victim.member, &victim.kid, NULL, 0);
	send_forged(here, victim.port, PORT_NET_FRAME_SECURE, &victim.member, &victim.kid, "real", 4);
	check(read_now(victim.s, buffer, sizeof(buffer), &from) == 4 && memcmp(buffer, "real", 4) == 0 && from.s_addr == victim.member_in.s_addr,
		"outsiders: datagrams with nothing in them are passed over, the next one read");
	read_out(victim.s);
}

/* another machine cannot speak for a member that is there */
static void in_a_members_name(void)
{
	char buffer[64];
	IN_ADDR from;
	send_forged(elsewhere, victim.port, PORT_NET_FRAME_SECURE, &victim.member, &victim.kid, "fake", 4);
	check(read_now(victim.s, buffer, sizeof(buffer), &from) == -1 && WSAGetLastError() == WSAEWOULDBLOCK,
		"outsiders: a member's name on a datagram from another machine: dropped");
	send_forged(here, victim.port, PORT_NET_FRAME_SECURE, &victim.member, &victim.kid, "mine", 4);
	check(read_now(victim.s, buffer, sizeof(buffer), &from) == 4 && memcmp(buffer, "mine", 4) == 0, "outsiders: the member's own still come");
	read_out(victim.s);
}

/* Returns a member's console address with a different host IPv4 address.
   Only the first four bytes change. The game identifies the machine by
   abEnet, which stays the same in both addresses. */
static XNADDR name_at(const XNADDR *member, DWORD host)
{
	const XNADDR there = test_console_address(host, 60001);
	XNADDR address = *member;
	memcpy(&address, &there, 4);
	return address;
}

/* Sends the datagram by which a copy tells that it is there, from the member's own machine. */
static void member_says_hello(const XNADDR *member)
{
	const BYTE answers = 1;
	send_forged(here, victim.probe_port, PORT_NET_FRAME_HELLO, member, &victim.kid, &answers, 1);
	port_test_sleep(20);
	XNetGetEthernetLinkStatus();           /* a frame, in which it is read */
}

/* A second member, which says nothing more after one datagram and one hello. Two
   clients of one host are like that to each other during a game. */
static struct
{
	XNADDR address;
	unsigned hello_time;                   /* the host's clock at its hello */
} quiet;

/* Has that other client join and say its hello. */
static void a_member_goes_quiet(void)
{
	char buffer[64];
	IN_ADDR in, from;
	quiet.address = test_console_address(here, 60003);
	send_forged(here, victim.port, PORT_NET_FRAME_SECURE, &quiet.address, &victim.kid, "mine", 4);
	check(XNetXnAddrToInAddr(&quiet.address, &victim.kid, &in) == 0 && read_now(victim.s, buffer, sizeof(buffer), &from) == 4,
		"outsiders: a member that will be quiet");
	member_says_hello(&quiet.address);
	quiet.hello_time = port_net_milliseconds();
}

/* Returns true if the victim reads a datagram in the quiet member's name from another machine. */
static bool quiet_member_moved(void)
{
	char buffer[64];
	IN_ADDR from;
	const XNADDR other = name_at(&quiet.address, elsewhere);
	send_forged(elsewhere, victim.port, PORT_NET_FRAME_SECURE, &other, &victim.kid, "fake", 4);
	return read_now(victim.s, buffer, sizeof(buffer), &from) == 4;
}

/* Checks that the quiet member keeps its name for 12 seconds after its hello, and no longer. */
static void a_quiet_member_is_gone(void)
{
	const unsigned hello_counts = 12000;   /* milliseconds (port_association_hello) */
	check(port_net_milliseconds() - quiet.hello_time > 2000 && !quiet_member_moved(), "outsiders: in the name of a quiet member: dropped");
	while (port_net_milliseconds() - quiet.hello_time < hello_counts + 100)
		port_test_sleep(100);
	check(quiet_member_moved(), "outsiders: a quiet member whose hello has not come for 12 seconds may be at another address");
	read_out(victim.s);
}

/* Checks that a member's name is taken only from where the member is, unless it has
   stopped answering: then its PC may have another address. A member that says no
   more than its hello because nothing is said to it has not stopped, and one
   datagram long ago does not count either. */
static void with_a_members_name(void)
{
	char buffer[64];
	IN_ADDR from;
	const test_socket_address to_member = test_ipv4(byte_swap(victim.member_in.s_addr), 1000);
	const XNADDR other = name_at(&victim.member, elsewhere), moved = name_at(&victim.member, 0x0a090807UL);
	send_forged(here, victim.port, PORT_NET_FRAME_SECURE, &victim.member, &victim.kid, "mine", 4);
	send_forged(elsewhere, victim.port, PORT_NET_FRAME_SECURE, &other, &victim.kid, "fake", 4);
	send_forged(here, victim.port, PORT_NET_FRAME_SECURE, &moved, &victim.kid, "moved", 5);
	check(read_now(victim.s, buffer, sizeof(buffer), &from) == 4 && memcmp(buffer, "mine", 4) == 0 &&
		read_now(victim.s, buffer, sizeof(buffer), &from) == 5 && memcmp(buffer, "moved", 5) == 0,
		"outsiders: the name of a member that is heard, with another machine's address: dropped; from the member's own machine: read");
	member_says_hello(&victim.member);
	sendto(victim.s, "hello", 5, 0, (const sockaddr *)&to_member, 0x10);
	port_test_sleep(2100);
	sendto(victim.s, "hello", 5, 0, (const sockaddr *)&to_member, 0x10);
	send_forged(elsewhere, victim.port, PORT_NET_FRAME_SECURE, &other, &victim.kid, "fake", 4);
	check(read_now(victim.s, buffer, sizeof(buffer), &from) == -1,
		"outsiders: the same after 2 seconds in which the member said no more than its hello: dropped");
	for (int i = 0; i < 5; i++)
	{
		port_test_sleep(500);
		sendto(victim.s, "hello", 5, 0, (const sockaddr *)&to_member, 0x10);
	}
	send_forged(elsewhere, victim.port, PORT_NET_FRAME_SECURE, &other, &victim.kid, "back", 4);
	check(read_now(victim.s, buffer, sizeof(buffer), &from) == 4 && still_peer(from, &other, &victim.kid),
		"outsiders: a member that has not answered for 2 seconds may be at another address");
	read_out(victim.s);
}

/* Checks that a member that the game has dropped, as when its player goes back to the main menu, is heard at once when it
   comes back with another network card. Once the game connects to the member again, or looks its address up, datagrams in its
   name from another address are dropped again. */
static void after_a_member_left(void)
{
	char buffer[64];
	IN_ADDR from, again;
	const XNADDR returned = name_at(&victim.member, third);
	send_forged(here, victim.port, PORT_NET_FRAME_SECURE, &victim.member, &victim.kid, "mine", 4);
	send_forged(third, victim.port, PORT_NET_FRAME_SECURE, &returned, &victim.kid, "fake", 4);
	check(read_now(victim.s, buffer, sizeof(buffer), &from) == 4 && memcmp(buffer, "mine", 4) == 0 &&
		read_now(victim.s, buffer, sizeof(buffer), &from) == -1,
		"outsiders: a member that is there again: its name from another address is dropped");
	check(XNetUnregisterInAddr(victim.member_in) == 0 && XNetGetConnectStatus(victim.member_in) == 2,
		"outsiders: the game drops the member's address, and the way to it stays");
	send_forged(third, victim.port, PORT_NET_FRAME_SECURE, &returned, &victim.kid, "back", 4);
	check(read_now(victim.s, buffer, sizeof(buffer), &from) == 4 && still_peer(from, &returned, &victim.kid),
		"outsiders: one that left is heard at once when it comes back from another address");
	send_forged(third, victim.port, PORT_NET_FRAME_SECURE, &returned, &victim.kid, "fake", 4);
	check(XNetConnect(victim.member_in) == 0 && read_now(victim.s, buffer, sizeof(buffer), &from) == -1,
		"outsiders: and not any more once the game is connected to the member itself");
	send_forged(third, victim.port, PORT_NET_FRAME_SECURE, &returned, &victim.kid, "fake", 4);
	check(XNetUnregisterInAddr(victim.member_in) == 0 && XNetXnAddrToInAddr(&victim.member, &victim.kid, &again) == 0 &&
		again.s_addr == victim.member_in.s_addr && read_now(victim.s, buffer, sizeof(buffer), &from) == -1,
		"outsiders: nor once the game asks for the member's address again");
	read_out(victim.s);
}

/* a member whose datagrams leave by its machine's other address */
static void from_two_addresses(void)
{
	char buffer[64];
	IN_ADDR from, again;
	const XNADDR two_homes = test_console_address(0x0a090807UL, 60002);
	send_forged(elsewhere, victim.port, PORT_NET_FRAME_SECURE, &two_homes, &victim.kid, "one", 3);
	int first = read_now(victim.s, buffer, sizeof(buffer), &from);
	send_forged(elsewhere, victim.port, PORT_NET_FRAME_SECURE, &two_homes, &victim.kid, "two", 3);
	int next = read_now(victim.s, buffer, sizeof(buffer), &again);
	check(first == 3 && next == 3 && test_secure(from) && again.s_addr == from.s_addr,
		"outsiders: a machine with two addresses is heard from the one it sends from");
	send_forged(third, victim.port, PORT_NET_FRAME_SECURE, &two_homes, &victim.kid, "fake", 4);
	check(read_now(victim.s, buffer, sizeof(buffer), &from) == -1, "outsiders: and from no other");
	read_out(victim.s);
}

/* senders that are no other machine */
static void from_nobody(void)
{
	char buffer[64];
	IN_ADDR from, again;
	XNADDR own;
	XNetGetTitleXnAddr(&own);
	const XNADDR everyone = test_console_address(0xffffffffUL, 60003), group = test_console_address(0xe0000001UL, 60003),
		nobody = test_console_address(0x00000102UL, 60003);
	send_forged(here, victim.port, PORT_NET_FRAME_SECURE, &own, &victim.kid, "self", 4);
	send_forged(here, victim.port, PORT_NET_FRAME_SECURE, &everyone, &victim.kid, "all", 3);
	send_forged(here, victim.port, PORT_NET_FRAME_SECURE, &group, &victim.kid, "group", 5);
	send_forged(here, victim.port, PORT_NET_FRAME_SECURE, &nobody, &victim.kid, "none", 4);
	check(read_now(victim.s, buffer, sizeof(buffer), &from) == -1,
		"outsiders: this machine, a group, everyone or nobody as the sender: dropped");
	check(XNetXnAddrToInAddr(&everyone, &victim.kid, &again) != 0 && again.s_addr == 0 &&
		XNetXnAddrToInAddr(&group, &victim.kid, &again) != 0 &&
		XNetXnAddrToInAddr(&nobody, &victim.kid, &again) != 0,
		"outsiders: and such an address is no peer's");
	read_out(victim.s);
}

/* A member keeps its secure address under a second key. Releasing
   that key leaves the member connected under the first. */
static void under_another_key(void)
{
	char buffer[64];
	IN_ADDR from;
	send_forged(here, victim.port, PORT_NET_FRAME_SECURE, &victim.member, &victim.second_kid, "next", 4);
	check(read_now(victim.s, buffer, sizeof(buffer), &from) == 4 && from.s_addr == victim.member_in.s_addr &&
		still_peer(victim.member_in, &victim.member, &victim.second_kid),
		"outsiders: the member under the second key: the same secure address");
	check(XNetUnregisterKey(&victim.second_kid) == 0 && still_peer(victim.member_in, &victim.member, &victim.kid) &&
		XNetGetConnectStatus(victim.member_in) == 2,
		"outsiders: that key released, the member goes on under the first");
	read_out(victim.s);
}

/* made-up senders do not fill the peers' room */
static void a_crowd(void)
{
	char buffer[64];
	IN_ADDR from, again;
	for (int i = 0; i < 100; i++)
	{
		const XNADDR made_up = test_console_address(0x0a020000UL + (DWORD)i, 60004);
		send_forged(here, victim.port, PORT_NET_FRAME_SECURE, &made_up, &victim.kid, "crowd", 5);
		XNetGetEthernetLinkStatus();       /* a frame for each */
		read_now(victim.s, buffer, sizeof(buffer), &from);
	}
	read_out(victim.s);
	const XNADDR late = test_console_address(here, 60005), invited = test_console_address(0x0a030001UL, 60005);
	send_forged(here, victim.port, PORT_NET_FRAME_SECURE, &late, &victim.kid, "late", 4);
	check(read_now(victim.s, buffer, sizeof(buffer), &from) == 4 && still_peer(from, &late, &victim.kid),
		"outsiders: after 100 made-up senders a new machine is still heard");
	check(XNetXnAddrToInAddr(&invited, &victim.kid, &again) == 0 && test_secure(again), "outsiders: and one the game looks up has room");
	check(still_peer(victim.member_in, &victim.member, &victim.kid), "outsiders: the member the game knows kept its place");
}

/* Checks that the per-frame read limit lets the game's receive loop
   finish even while datagrams keep arriving. network_link_receive
   reads until the socket reports WSAEWOULDBLOCK. The next frame's
   link poll lets the game read the waiting datagrams again. */
static void a_flood(void)
{
	char buffer[64];
	IN_ADDR from;
	port_test_sleep(300);                  /* longer than port_read_rest: the socket may be read again (online_sockets.cpp) */
	int taken = 0;
	bool held = false;
	while (taken < 40000 && !held)
	{
		send_forged(here, victim.port, PORT_NET_FRAME_SECURE, &victim.member, &victim.kid, "flood", 5, 100);
		for (int i = 0; i < 100 && !held; i++)
		{
			held = read_now(victim.s, buffer, sizeof(buffer), &from) < 0;
			taken += !held;
		}
	}
	check(held && WSAGetLastError() == WSAEWOULDBLOCK && taken >= 32,
		"outsiders: a flood does not hold the game's read loop (WSAEWOULDBLOCK while more is there)");
	XNetGetEthernetLinkStatus();           /* the next frame (transport_update) */
	check(read_now(victim.s, buffer, sizeof(buffer), &from) == 5, "outsiders: and the reading goes on a frame later");
	port_test_sleep(300);
	read_out(victim.s);
}

/* The test peer reads and writes the wire format described in online_probes.cpp. */
enum
{
	probe_bytes = 8,
	probe_sequence = 5,
	probe_echo_bytes = 6,
	probe_data_flag = probe_echo_bytes,  /* request in a probe, status in a reply */
	reply_data_length = 12,
	reply_header_bytes = 14
};

/* Sends a reply to a probe, with machine as its sender. question is the probe's
   body. The reply repeats its lookup, target and sequence, by which the asker
   knows the probe. Status 1 supplies the data "true", 0 means no data and 2
   defers the answer. */
static void probe_answer(unsigned port, const XNADDR *machine, const XNKID *kid, const BYTE *question, int status)
{
	BYTE answer[reply_header_bytes + 4] = {0};
	int length = status == 1 ? 4 : 0;
	memcpy(answer, question, probe_echo_bytes);
	answer[probe_data_flag] = (BYTE)status;
	port_write_le16(answer + reply_data_length, length);
	memcpy(answer + reply_header_bytes, "true", 4);
	send_forged(here, port, PORT_NET_FRAME_QOS_REPLY, machine, kid, answer, reply_header_bytes + length);
}

/* answers to a probe count only from a machine that was asked, under the key
   it was asked under */
static void answers_not_asked_for(void)
{
	const XNADDR far_machine = test_console_address(here, victim.far_base);
	const XNADDR *addresses[1] = { &far_machine };
	const XNKID *kids[1] = { &victim.kid };
	const XNKEY *keys[1] = { &victim.key };
	XNQOS *probe = NULL;
	check(XNetQosLookup(1, addresses, kids, keys, 0, 0, 0, 2, 16384, 0, 0, &probe) == 0 && probe && probe->cxnqosPending == 1,
		"outsiders: a lookup of the other machine");
	for (DWORD id = 1; id <= 200; id++)
	{
		BYTE answer[reply_header_bytes + 4] = {0};
		port_write_le32(answer, id);
		answer[probe_data_flag] = 1;
		port_write_le16(answer + reply_data_length, 4);
		memcpy(answer + reply_header_bytes, "fake", 4);
		send_forged(elsewhere, victim.probe_port, PORT_NET_FRAME_QOS_REPLY, &far_machine, &victim.kid, answer, sizeof(answer));
		if (id % 50 == 0)
			XNetGetEthernetLinkStatus();
	}
	check(probe && probe->axnqosinfo[0].cProbesRecv == 0 && !(probe->axnqosinfo[0].bFlags & XNET_XNQOSINFO_DATA_RECEIVED),
		"outsiders: answers with guessed numbers are not taken");
	port_net_frame asked;
	port_net_address asker;
	BYTE question[64];
	memset(question, 0, sizeof(question));
	int size = wait_readable(victim.far_probes, 2000) ?
		port_net_receive_frame((int)victim.far_probes, &asked, question, sizeof(question), &asker) : -1;
	check(size == probe_bytes && asked.kind == PORT_NET_FRAME_QOS_PROBE && question[probe_sequence] == 0,
		"outsiders: the other machine gets the probe");
	probe_answer(victim.probe_port, &far_machine, &victim.second_kid, question, 1);
	XNetGetEthernetLinkStatus();
	check(probe && probe->axnqosinfo[0].cProbesRecv == 0, "outsiders: an answer under another key is not taken");
	probe_answer(victim.probe_port, &far_machine, &victim.kid, question, 1);
	XNetGetEthernetLinkStatus();
	check(probe && probe->axnqosinfo[0].cProbesRecv == 1 && probe->axnqosinfo[0].cbData == 4 &&
		memcmp(probe->axnqosinfo[0].pbData, "true", 4) == 0, "outsiders: the machine's own answer is");
	XNetQosRelease(probe);
}

/* a socket of another machine's, on its port 1000 */
static long port_of(DWORD host, unsigned base)
{
	set_base(base);
	long s = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	test_socket_address at = test_ipv4(host, 1000);
	if (s != -1 && bind(s, (const sockaddr *)&at, 0x10) != 0)
	{
		closesocket(s);
		s = -1;
	}
	return s;
}

/* Reads every datagram that waits on another machine's socket and returns how
   many there were. */
static int came_to(long s)
{
	port_net_frame frame;
	port_net_address from;
	char buffer[64];
	int count = 0;
	while (wait_readable(s, 0) && port_net_receive_frame((int)s, &frame, buffer, sizeof(buffer), &from) >= 0)
		count++;
	return count;
}

/* Checks that the game's datagrams for a member reach it although a stranger
   says hello in its name again and again. A hello is the datagram by which a
   copy of the port tells others where it is (online_probes.cpp). The check
   runs before the game has heard the member, while it hears it and after a
   silence. While the member is heard, the stranger must get nothing.
   The member and the stranger are on a network of this copy's
   (PORT_ONLINE_BROADCAST names both). */
static void hello_in_a_members_name(void)
{
	static const char *const when[3] = { "before it was heard", "while it is heard", "after 3 seconds of silence" };
	const BYTE asks = 0;
	unsigned base = 0, member_base = 0;
	check(port_test_free_base(&base) == 0 && port_test_free_base(&member_base) == 0 && base != member_base, "in a member's name: two bases");
	long member_port = port_of(elsewhere, member_base), strangers_port = port_of(third, member_base);
	check(member_port != -1 && strangers_port != -1, "in a member's name: the member's port, and the stranger's");
	XNetCleanup();
	port_test_setenv("PORT_ONLINE_BROADCAST", "127.0.0.2,127.0.0.3");
	set_base(base);
	const XNADDR member = test_console_address(elsewhere, member_base);
	XNKID kid;
	XNKEY key;
	IN_ADDR in, from;
	long s = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP);
	test_socket_address any = test_ipv4(0, 1000);
	check(s != -1 && bind(s, (const sockaddr *)&any, 0x10) == 0 && XNetCreateKey(&kid, &key) == 0 && XNetRegisterKey(&kid, &key) == 0 &&
		XNetXnAddrToInAddr(&member, &kid, &in) == 0, "in a member's name: a session with the member");
	test_socket_address to = test_ipv4(byte_swap(in.s_addr), 1000);
	for (int i = 0; i < 3; i++)
	{
		char buffer[64], what[96];
		if (i == 1)
		{
			send_forged(elsewhere, base + 1000, PORT_NET_FRAME_SECURE, &member, &kid, "mine", 4);
			check(read_now(s, buffer, sizeof(buffer), &from) == 4 && from.s_addr == in.s_addr, "in a member's name: the member is heard");
		}
		else if (i == 2)
			port_test_sleep(3100);
		port_test_sleep(20);
		send_forged(third, base + 1002, PORT_NET_FRAME_HELLO, &member, &kid, &asks, 1);
		XNetGetEthernetLinkStatus();
		bool sent = sendto(s, "for the member", 14, 0, (const sockaddr *)&to, 0x10) == 14;
		int strangers = came_to(strangers_port);
		sprintf(what, "in a member's name: %s, the member gets what is for it", when[i]);
		check(sent && came_to(member_port) == 1, what);
		if (i == 1)
			check(strangers == 0, "in a member's name: and the stranger gets nothing");
	}
	closesocket(s);
	closesocket(member_port);
	closesocket(strangers_port);
	XNetUnregisterKey(&kid);
	port_test_setenv("PORT_ONLINE_BROADCAST", NULL);
	set_base(0);
}

static void outsiders(void)
{
	set_up_victim();
	nothing_in_them();
	in_a_members_name();
	a_member_goes_quiet();
	with_a_members_name();
	after_a_member_left();
	a_quiet_member_is_gone();
	from_two_addresses();
	from_nobody();
	under_another_key();
	a_crowd();
	a_flood();
	answers_not_asked_for();

	/* Check the elapsed time of a 200 ms wait. On POSIX, repeated
	   signals interrupt the wait, and it ends while they still come. On Windows it runs uninterrupted. */
	int waited = port_test_interrupted_wait((int)victim.s, 200);
	check(waited >= 190, "a wait of 200 ms cut short by signals for a second still takes 200 ms");
	closesocket(victim.s);
	closesocket(victim.far_probes);
	XNetUnregisterKey(&victim.kid);
	set_base(0);
	hello_in_a_members_name();
}

/* Polls the link once and returns the number of probes read from s.
   Sets a bit for each probe in seen and for each that asks for data in wanting.
   Copies the part of the last probe that an answer must echo into question. */
static int probes_come(long s, BYTE *question, unsigned *seen, unsigned *wanting)
{
	int count = 0;
	XNetGetEthernetLinkStatus();
	while (wait_readable(s, 0))
	{
		port_net_frame frame;
		port_net_address from;
		BYTE body[64];
		if (port_net_receive_frame((int)s, &frame, body, sizeof(body), &from) != probe_bytes || frame.kind != PORT_NET_FRAME_QOS_PROBE)
			break;
		memcpy(question, body, probe_echo_bytes);
		*seen |= 1u << body[probe_sequence];
		if (body[probe_data_flag])
			*wanting |= 1u << body[probe_sequence];
		count++;
	}
	return count;
}

/* the copy that asks and the machine that answers, whose QoS port the test
   itself reads */
static struct
{
	unsigned base, port;
	long far_probes;
	XNADDR far_machine;
	XNKID kid;
	XNKEY key;
	const XNADDR *addresses[1];
	const XNKID *kids[1];
	const XNKEY *keys[1];
} lost;

/* 8 probes (network_observer_channel_update_qos_lookup 0x77480); the first two and the
   fifth are lost */
static void three_of_eight_lost(void)
{
	BYTE question[probe_echo_bytes];
	XNQOS *probe = NULL;
	unsigned start = port_net_milliseconds(), first = 0, last = 0, seen = 0, wanting = 0;
	bool early = false, one_by_one = true;
	check(XNetQosLookup(1, lost.addresses, lost.kids, lost.keys, 0, 0, 0, 8, 16384, 0, 0, &probe) == 0 && probe, "lost probes: a lookup of 8");
	const XNQOSINFO *info = probe ? &probe->axnqosinfo[0] : NULL;
	while (info && probe->cxnqosPending && port_net_milliseconds() - start < 4000)
	{
		int count = probes_come(lost.far_probes, question, &seen, &wanting);
		one_by_one = one_by_one && count <= 1;
		if (count)
		{
			last = port_net_milliseconds() - start;
			if (question[probe_sequence] == 0)
				first = last;
			if (question[probe_sequence] > 1 && question[probe_sequence] != 4)
				probe_answer(lost.port, &lost.far_machine, &lost.kid, question, 1);
			if (question[probe_sequence] == 2)
			{
				XNetGetEthernetLinkStatus();
				early = qos_status(probe, 0) == 2 && info->cProbesRecv == 1 && info->cbData == 4 && info->wRttMedInMsecs < 100;
			}
		}
		port_test_sleep(5);
	}
	unsigned took = port_net_milliseconds() - start;
	check(seen == 0xff && one_by_one && last - first >= 600 && last < 1500, "lost probes: the 8 come one at a time, over most of a second");
	check(wanting == 7, "lost probes: each asks for the data until it has come");
	check(early, "lost probes: the first answer's data and round trip are there at once (partial, 2)");
	check(info && qos_status(probe, 0) == 5 && info->cProbesXmit == 8 && info->cProbesRecv == 5 && took >= 1900 && took < 3000,
		"lost probes: 8 sent, 5 answered, complete after 2 seconds");
	check(info && info->wRttMinInMsecs <= info->wRttMedInMsecs && info->wRttMedInMsecs < 100,
		"lost probes: a round trip counts from its own probe, not from the lookup");
	XNetQosRelease(probe);
}

/* Checks that a lookup for session data alone retries after a lost request
   and a deferred reply. The lookup ends when the peer supplies the data or
   says it has none. */
static void the_data_is_lost(void)
{
	BYTE question[probe_echo_bytes];
	for (int none = 0; none < 2; none++)
	{
		XNQOS *data_only = NULL;
		unsigned start = port_net_milliseconds(), seen = 0, wanting = 0;
		check(XNetQosLookup(1, lost.addresses, lost.kids, lost.keys, 0, 0, 0, 0, 4096, 0, 0, &data_only) == 0 && data_only, "lost probes: a lookup of none");
		while (data_only && data_only->cxnqosPending && port_net_milliseconds() - start < 4000)
		{
			if (probes_come(lost.far_probes, question, &seen, &wanting) && question[probe_sequence] > 0)
				probe_answer(lost.port, &lost.far_machine, &lost.kid, question, question[probe_sequence] == 1 ? 2 : !none);
			port_test_sleep(5);
		}
		unsigned took = port_net_milliseconds() - start;
		check(data_only && seen == 7 && wanting == 7 && qos_status(data_only, 0) == 5 && took >= 450 && took < 1500 &&
			data_only->axnqosinfo[0].cbData == (none ? 0 : 4),
			none ? "lost probes: a machine without data says so, and the lookup ends" :
			"lost probes: asked again after a loss and after \"later\", the data comes and the lookup ends");
		XNetQosRelease(data_only);
	}
}

/* Checks lookups over a link that loses 30% of the datagrams each way: eight
   for the data alone, then eight with 8 probes each. In each round at least
   six must get the data. About half the probes should get a reply. */
static void three_in_ten_lost(void)
{
	XNADDR own;
	XNetGetTitleXnAddr(&own);
	lost.addresses[0] = &own;
	check(XNetQosListen(&lost.kid, NULL, 0, 0, XNET_QOS_LISTEN_ENABLE) == 0 &&
		XNetQosListen(&lost.kid, (const BYTE *)test_description, sizeof(test_description), 0, 5) == 0, "lost probes: this copy listens");
	port_test_setenv("PORT_ONLINE_LAG", "0,0,300");
	set_base(lost.base);
	for (int probes = 0; probes <= 8; probes += 8)
	{
		XNQOS *lookups[8];
		int with_data = 0, answered = 0, out = 0;
		bool complete = true;
		for (int i = 0; i < 8; i++)
			XNetQosLookup(1, lost.addresses, lost.kids, lost.keys, 0, 0, 0, (DWORD)probes, 16384, 0, 0, &lookups[i]);
		for (int i = 0; i < 8; i++)
		{
			complete = qos_wait(lookups[i], 4000) && complete;
			if (!lookups[i])
				continue;
			with_data += lookups[i]->axnqosinfo[0].cbData == sizeof(test_description);
			answered += lookups[i]->axnqosinfo[0].cProbesRecv;
			out += lookups[i]->axnqosinfo[0].cProbesXmit;
			XNetQosRelease(lookups[i]);
		}
		check(complete && with_data >= 6, "lost probes: with three datagrams in ten lost, the data still comes");
		if (probes)
			check(out == 64 && answered >= 12 && answered <= 52, "lost probes: and about half of the probes are answered");
	}
	port_test_setenv("PORT_ONLINE_LAG", NULL);
	XNetQosListen(&lost.kid, NULL, 0, 0, XNET_QOS_LISTEN_RELEASE);
}

/* Probes on a network that loses datagrams: another machine whose port the
   test reads leaves out answers of its choice, and then a link that drops
   three datagrams in ten (PORT_ONLINE_LAG) between this copy and itself */
static void probes_lost(void)
{
	unsigned far_base = 0;
	check(port_test_free_base(&lost.base) == 0 && port_test_free_base(&far_base) == 0 && lost.base != far_base, "lost probes: two bases");
	set_base(far_base);
	lost.far_probes = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	test_socket_address any_probes = test_ipv4(0, 1002);
	check(lost.far_probes != -1 && bind(lost.far_probes, (const sockaddr *)&any_probes, 0x10) == 0, "lost probes: the other machine's port");
	XNetCleanup();
	set_base(lost.base);
	lost.port = lost.base + 1002u;
	lost.far_machine = test_console_address(here, far_base);
	check(XNetCreateKey(&lost.kid, &lost.key) == 0 && XNetRegisterKey(&lost.kid, &lost.key) == 0, "lost probes: a session's key");
	lost.addresses[0] = &lost.far_machine;
	lost.kids[0] = &lost.kid;
	lost.keys[0] = &lost.key;
	three_of_eight_lost();
	the_data_is_lost();
	closesocket(lost.far_probes);
	three_in_ten_lost();
	XNetUnregisterKey(&lost.kid);
	set_base(0);
}

/* the link's broadcast endpoint as network_link_open_endpoint 0x92ae0
   opens it (any address, the game's port 1001, no blocking, broadcast on)
   under the base set now; -1 when it cannot be */
static long broadcast_endpoint(bool broadcast)
{
	long s = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	LONG one = 1;
	test_socket_address any = test_ipv4(0, 1001);
	if (s != -1 && ((broadcast && setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char *)&one, sizeof(one)) != 0) ||
		bind(s, (const sockaddr *)&any, 0x10) != 0))
	{
		closesocket(s);
		s = -1;
	}
	return s;
}

#endif
