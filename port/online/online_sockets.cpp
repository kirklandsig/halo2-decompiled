/* port: the native networking's sockets (README.md, "The native families"):
   the console's socket addresses and the host's, the header in front of
   every datagram, how much is read at once, what goes to everybody, and the
   game's socket calls. */

#ifdef PORT_ONLINE_NATIVE

#include "online_native.h"

/* The console's socket addresses, as the game builds them
   (transport_address_to_socket_address 0xb5470) and reads them
   (socket_address_to_transport_address 0xb5560): a 2-byte family, the port
   in network order at +2, then for IPv4 the address at +4 (0x10 bytes in
   all), and for IPv6 a dword at +4, the address at +8 and a dword at +0x18
   (0x1c bytes). The game writes AF_INET for IPv4 and 0x17 for IPv6, and
   never fills IPv6's two dwords, so they go to the host as zero. */
const int port_console_ipv6 = 0x17;
const int port_console_ipv4_size = 0x10;
const int port_console_ipv6_size = 0x1c;

/* the host's form of an address the game gave; false for one that is neither */
static bool port_address_from_console(const struct sockaddr *address, int length, port_net_address *plain)
{
	const BYTE *bytes = (const BYTE *)address;
	memset(plain, 0, sizeof(*plain));
	if (!bytes)
		return false;
	int family = (int)port_read_le16(bytes);
	if (family == AF_INET && length >= port_console_ipv4_size)
	{
		plain->family = PORT_NET_FAMILY_IPV4;
		memcpy(plain->port, bytes + 2, 2);
		memcpy(plain->address, bytes + 4, 4);
		return true;
	}
	if (family == port_console_ipv6 && length >= port_console_ipv6_size)
	{
		plain->family = PORT_NET_FAMILY_IPV6;
		memcpy(plain->port, bytes + 2, 2);
		memcpy(plain->address, bytes + 8, 16);
		return true;
	}
	return false;
}

/* the console's form of an address the host gave, in room bytes; its
   size, or 0 when it does not fit */
static int port_address_to_console(const port_net_address *plain, struct sockaddr *address, int room)
{
	BYTE *bytes = (BYTE *)address;
	if (plain->family == PORT_NET_FAMILY_IPV4 && room >= port_console_ipv4_size)
	{
		memset(bytes, 0, port_console_ipv4_size);
		bytes[0] = AF_INET;
		memcpy(bytes + 2, plain->port, 2);
		memcpy(bytes + 4, plain->address, 4);
		return port_console_ipv4_size;
	}
	if (plain->family == PORT_NET_FAMILY_IPV6 && room >= port_console_ipv6_size)
	{
		memset(bytes, 0, port_console_ipv6_size);
		bytes[0] = (BYTE)port_console_ipv6;
		memcpy(bytes + 2, plain->port, 2);
		memcpy(bytes + 4, &plain->flow, 4);
		memcpy(bytes + 8, plain->address, 16);
		memcpy(bytes + 0x18, &plain->scope, 4);
		return port_console_ipv6_size;
	}
	return 0;
}

/* the socket options the game names (transport_endpoint_option_name
   0xb4da0), always at SOL_SOCKET and as one 4-byte number; 0 for the two
   the host is not asked for: SO_LINGER, which no caller sets or reads, and
   0x4001, which has no host counterpart and whose one caller
   (transport_endpoint_begin_connection 0xb51b0) ignores the result */
static int port_option(int level, int name)
{
	if (level != SOL_SOCKET)
		return 0;
	switch (name)
	{
	case SO_REUSEADDR: return PORT_NET_OPTION_REUSE_ADDRESS;
	case SO_BROADCAST: return PORT_NET_OPTION_BROADCAST;
	case SO_SNDBUF: return PORT_NET_OPTION_SEND_BUFFER;
	case SO_RCVBUF: return PORT_NET_OPTION_RECEIVE_BUFFER;
	default: return 0;
	}
}

/* ---- the datagram header ---- */

const unsigned char port_frame_magic[4] = { PORT_NET_MAGIC[0], PORT_NET_MAGIC[1], PORT_NET_MAGIC[2], PORT_NET_MAGIC[3] };

/* A header of this machine's; for_whom NULL: for everybody. The machine's
   other addresses are for the members of its session, who have them from
   the game and compare the whole address; nobody else is told of the PC's
   other networks */
void port_frame_start(port_net_frame *frame, int kind, const XNKID *kid, const XNADDR *for_whom)
{
	XNADDR own;
	memset(frame, 0, sizeof(*frame));
	memcpy(frame->magic, port_frame_magic, sizeof(frame->magic));
	frame->kind = (unsigned char)kind;
	if (for_whom)
		port_write_le32(frame->for_whom, port_mark_of(for_whom));
	port_own_address(&own, NULL);
	memcpy(frame->sender, &own, sizeof(frame->sender));
	if (kind != PORT_NET_FRAME_SECURE)
		memset(frame->sender + port_address_others, 0, PORT_NET_OTHERS * 4);
	if (kid)
		memcpy(frame->kid, kid, sizeof(frame->kid));
}

/* whether a datagram begins with the port's header. One of another state
   of the port, with another header, is told of */
bool port_frame_ours(const port_net_frame *frame, const port_net_address *from)
{
	if (memcmp(frame->magic, port_frame_magic, sizeof(frame->magic)) == 0)
		return true;
	if (memcmp(frame->magic, port_frame_magic, PORT_NET_MAGIC_ANY) == 0 && from->family == PORT_NET_FAMILY_IPV4)
		port_net_report_other_version(from->address);
	return false;
}

/* a datagram for another machine that came here all the same */
bool port_frame_for_another(const port_net_frame *frame)
{
	XNADDR own;
	DWORD mark = port_read_le32(frame->for_whom);
	return mark && port_own_address(&own, NULL) && mark != port_mark_of(&own);
}

/* A datagram that was sent more than one way comes more than once, all of
   them within the network's delay and at the same socket: the last
   port_seen_room of that kind are kept, and true is one that came before */
const int port_seen_room = 256;

bool port_came_before(long s, const port_net_frame *frame)
{
	static struct { DWORD sender, number; long s; } seen[port_seen_room];
	static int next;
	if (!frame->again)
		return false;
	XNADDR address;
	memcpy(&address, frame->sender, sizeof(address));
	DWORD sender = port_mark_of(&address), number = port_read_le32(frame->number);
	for (int i = 0; i < port_seen_room; i++)
		if (seen[i].sender == sender && seen[i].number == number && seen[i].s == s)
			return true;
	seen[next].sender = sender;
	seen[next].number = number;
	seen[next].s = s;
	next = (next + 1) % port_seen_room;
	return false;
}

/* Sends one datagram each of the ways: the byte count when one is sent, or
   the last failure; with no way at all, no route. The number of one that goes
   several ways is random: whoever could tell the next one would send a
   datagram with it first, and this machine's own would be dropped as one that
   came before */
int port_send_ways(int s, port_net_frame *frame, const char *buffer, int length, const port_net_address *ways, int count)
{
	int sent = -1, reason = PORT_NET_ERROR_UNREACHABLE, detail = 0;
	frame->again = count > 1;
	if (frame->again)
	{
		static DWORD number;
		if (port_net_random(&number, sizeof(number)))
			number += port_net_milliseconds() | 1;
		port_write_le32(frame->number, number);
	}
	for (int i = 0; i < count; i++)
	{
		int result = port_net_send_frame(s, frame, buffer, length, &ways[i]);
		if (result >= 0)
			sent = result;
		else
		{
			reason = port_net_last_reason();
			detail = port_net_last_detail();
		}
	}
	if (sent < 0)
	{
		if (detail)
			port_net_set_last(reason, detail);
		else
			port_net_fail(reason);
	}
	return sent;
}

/* ---- how much is read at once ----
   network_link_receive 0x92f80 reads its four sockets until all are empty,
   and recvfrom below goes on past each datagram it drops. A sender faster
   than the game reads would keep both from ever ending. So a socket that
   was read for port_read_time milliseconds without once being empty, and
   at least port_read_least datagrams (the host may have held this copy up
   in the middle), reads as empty until the game polls the link, once a
   frame (transport_update 0x8d7e0), or for port_read_rest milliseconds,
   for a game that reads without polling: longer than the other three
   sockets take, or the loop would never end. The limit is a time and not
   a number of datagrams a second: everything that has come is read as long
   as the host is able to, so a sender of nothing but noise does not take
   the room of the players' own datagrams. Each socket has its own, so one
   that is flooded leaves the others theirs. */
const unsigned port_read_rest = 40;
const int port_read_budget_room = 8;       /* the game reads four sockets */

struct port_read_budget
{
	long s;
	unsigned start;                        /* the host's clock at the first of the reads, or when it was enough */
	unsigned reads;                        /* since the socket was empty */
	bool enough;
};

static port_read_budget port_read_budgets[port_read_budget_room];
static int port_read_budget_count;

/* the socket's, or NULL when it was read enough for now */
static port_read_budget *port_read_budget_of(long s)
{
	unsigned now = port_net_milliseconds();
	int i = 0;
	while (i < port_read_budget_count && port_read_budgets[i].s != s)
		i++;
	if (i == port_read_budget_room)
		i--;                               /* the last place is shared */
	else if (i == port_read_budget_count)
	{
		memset(&port_read_budgets[i], 0, sizeof(port_read_budgets[i]));
		port_read_budgets[i].s = s;
		port_read_budget_count++;
	}
	port_read_budget *budget = &port_read_budgets[i];
	if (budget->enough && now - budget->start < port_read_rest)
		return NULL;
	if (budget->enough || !budget->reads)
	{
		budget->enough = false;
		budget->reads = 0;
		budget->start = now;
	}
	if (budget->reads < port_read_least || now - budget->start < port_read_time)
		return budget;
	budget->enough = true;
	budget->start = now;
	return NULL;
}

void port_read_anew(void) { port_read_budget_count = 0; }

/* ---- broadcasts ---- */

/* the game's broadcast address, 255.255.255.255: system_link_search_update 0xb2ea0
   writes 0xffffffff and network_message_handler_answer_search 0x93fa0 NONE, the
   same bytes */
static bool port_is_broadcast(const port_net_address *plain)
{
	static const unsigned char all[4] = { 0xff, 0xff, 0xff, 0xff };
	return plain->family == PORT_NET_FAMILY_IPV4 && memcmp(plain->address, all, 4) == 0;
}

bool port_allowed(port_allowance *allowance, unsigned most, unsigned time)
{
	unsigned now = port_net_milliseconds(), back = (now - allowance->since) / time;
	if (back >= allowance->used)
	{
		allowance->used = 0;
		allowance->since = now;
	}
	else
	{
		allowance->used -= back;
		allowance->since += back * time;
	}
	if (allowance->used >= most)
		return false;
	allowance->used++;
	return true;
}

/* The host broadcasts an answer of about 1 KB to every search it reads
   (network_message_handler_answer_search 0x93fa0), and one datagram has room
   for 99 searches, so a stranger could fill the whole network with answers. A
   searching machine asks every 1.5 seconds (system_link_search_update 0xb2ea0):
   20 answers a second are enough for twice as many as a session holds. */
static port_allowance port_broadcasts;

/* sends one plain datagram to everybody: the byte count when one is sent,
   or the last failure. Without a host address there is no route. */
static int port_send_broadcast(int s, port_net_frame *frame, const char *buffer, int length, const port_net_address *to)
{
	static port_net_address ways[port_everybody_room];
	int count = port_everybody(port_read_be16(to->port), ways);
	if (count < 0)
		return port_net_fail(PORT_NET_ERROR_UNREACHABLE);
	if (!port_allowed(&port_broadcasts, port_broadcast_most, port_broadcast_time))
		return length;                     /* lost, as any datagram may be */
	return port_send_ways(s, frame, buffer, length, ways, count);
}

/* ---- sockets ------------------------------------------------------------
   The callers (network_socket.cpp, transport.cpp, include/network_socket.h):
   - transport_start_network_libraries 0x8d840 starts the sockets with
     WSAStartup(2.0) and goes on only on 0; it reads nothing back.
   - transport_endpoint_open_for_type 0xb53e0 asks for three kinds: datagrams
     over UDP, datagrams over the console's voice-and-data protocol (plain UDP
     here), and TCP streams, for IPv4 (AF_INET) or IPv6 (0x17); it keeps -1 as
     "no socket".
   - Every call fails with -1 (send and receive calls too) and the reason
     comes from WSAGetLastError: WSAEWOULDBLOCK means try again
     (transport_endpoint_receive, transport_endpoint_receive_from: -2), and also
     a connection still being made (transport_endpoint_begin_connection then
     waits for it); WSAEHOSTUNREACH means no route (transport_endpoint_send,
     transport_endpoint_send_to: -1); anything else is -3. The other reasons are
     the host's own error numbers, which can equal neither.
   - transport_endpoint_set_nonblocking (include/network_socket.h) passes
     FIONBIO and 1; network_link_open_endpoint 0x92ae0 needs SO_BROADCAST
     to be set; transport_endpoint_open_for_type reads SO_RCVBUF and only tests
     it for 0.
   - The flags of every send and receive are 0, and shutdown's argument is
     2 (both directions); nothing else is asked, so nothing else is taken.
   - transport_endpoint_test_connection 0xb52b0 looks without waiting
     (a time limit of {0, 0}) at one socket in the write and error sets: in
     the error set the connection failed, in the write set it is made. */

int __stdcall WSAStartup(WORD version, WSADATA *data)
{
	(void)version;
	if (data)
		memset(data, 0, sizeof(*data));
	return 0;
}

int __stdcall WSACleanup(void) { return 0; }

int __stdcall WSAGetLastError(void)
{
	switch (port_net_last_reason())
	{
	case PORT_NET_ERROR_NONE: return 0;
	case PORT_NET_ERROR_WOULD_BLOCK: return WSAEWOULDBLOCK;
	case PORT_NET_ERROR_UNREACHABLE: return WSAEHOSTUNREACH;
	default: return port_net_last_detail();
	}
}

int __stdcall ioctlsocket(long s, long command, DWORD *argument)
{
	if (command != FIONBIO || !argument)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	return port_net_set_nonblocking((int)s, *argument != 0);
}

int __stdcall closesocket(long s) { return port_net_close((int)s); }

long __stdcall socket(int family, int type, int protocol)
{
	int plain_family = family == AF_INET ? PORT_NET_FAMILY_IPV4 :
		family == port_console_ipv6 ? PORT_NET_FAMILY_IPV6 : 0;
	int kind = 0;
	if (type == SOCK_DGRAM && (protocol == IPPROTO_UDP || protocol == IPPROTO_VDP))
		kind = PORT_NET_DATAGRAM;
	else if (type == SOCK_STREAM && protocol == IPPROTO_TCP)
		kind = PORT_NET_STREAM;
	if (!plain_family || !kind)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	return port_net_socket(plain_family, kind);
}

/* ---- a port that is taken ----
   A port of the game's that the host will not give (another copy with the
   same base has it, or another program): network_link_open 0x92bf0 closes
   the ports it had and leaves the link closed until the transport starts
   anew (network_link_on_transport_startup 0x8e090), and the game shows nothing
   but an empty list. So the link reads as down while the port is taken, as with
   no cable: the game says so in its menus, and starts its transport, and with
   it the link, once the port is free. The port is tried again every
   port_taken_again milliseconds. The first look after the failure still says
   up: the game may have started its transport before its first look
   (transport_layer_create 0x8d690), and it stops only what it has seen up. When
   the port chooses its base and none is free, the link is down from the first
   look on and never up for a moment: a player who chose System Link in such a
   moment got into its screens and had a lobby that nobody finds. */
const unsigned port_taken_again = 1000;
static port_net_address port_taken;               /* family 0: none is */
static bool port_taken_shown;
static unsigned port_taken_time;                  /* the host's clock when it was tried last */

void port_ports_anew(void) { port_taken.family = 0; }

/* whether the port of the setting's own base is still taken */
static bool port_still_taken(void)
{
	int reason = port_net_last_reason(), detail = port_net_last_detail();
	int s = port_net_socket(port_taken.family, PORT_NET_DATAGRAM);
	if (s >= 0 && port_net_bind(s, &port_taken) == 0)
		port_taken.family = 0;
	if (s >= 0)
		port_net_close(s);
	port_net_set_last(reason, detail);
	return port_taken.family != 0;
}

bool port_is_taken(void)
{
	unsigned now = port_net_milliseconds();
	bool again = now - port_taken_time >= port_taken_again;
	if (!port_net_base_refused())
	{
		if (!port_taken.family)
			return false;
		if (!port_taken_shown)
		{
			port_taken_shown = true;
			return false;
		}
	}
	if (!again)
		return true;
	port_taken_time = now;
	if (!port_net_base_chosen())
		return port_still_taken();
	/* the port chooses its base: a set that is free now, since another
	   program may keep the port it has */
	port_taken.family = 0;
	port_net_base_anew();
	port_net_title(NULL, NULL);
	return port_net_base_refused() != 0;
}

/* the game binds its datagram ports on any address
   (network_link_open_endpoint 0x92ae0: ports 1000, 1001, 1005 and 1006);
   the host port is the game's plus the base. A port the host will not
   give fails as the host says, and the port says so once
   (port_net_report_bind): the game reads no reason
   (transport_endpoint_open_at_local_address 0xb4ed0). */
int __stdcall bind(long s, const struct sockaddr *address, int length)
{
	port_net_address plain;
	unsigned base = 0;
	if (!port_address_from_console(address, length, &plain))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	unsigned game_port = port_read_be16(plain.port);
	port_net_title(NULL, &base);
	if (!port_add_base(&plain, base))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	if (port_net_bind((int)s, &plain) == 0)
		return 0;
	port_net_report_bind(game_port, &plain);
	port_taken = plain;
	port_taken_shown = false;
	port_taken_time = port_net_milliseconds();
	return -1;
}

/* streams (transport_endpoint_begin_connection 0xb51b0) carry no header and
   take the port as it is; a peer's secure address goes to the peer's host
   address, and an unknown one has no route */
int __stdcall connect(long s, const struct sockaddr *address, int length)
{
	port_net_address plain;
	if (!port_address_from_console(address, length, &plain))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	if (plain.family == PORT_NET_FAMILY_IPV4 && plain.address[0] == 0)
	{
		port_association *entry = port_find_secure(port_stored_address(&plain));
		port_net_address ways[port_way_room];
		if (!entry || !port_ways(&entry->address, 0, ways))
			return port_net_fail(PORT_NET_ERROR_UNREACHABLE);
		memcpy(plain.address, ways[0].address, 4);
	}
	return port_net_connect((int)s, &plain);
}

int __stdcall send(long s, const char *buffer, int length, int flags)
{
	if (flags)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	return port_net_send((int)s, buffer, length);
}

int __stdcall recv(long s, char *buffer, int length, int flags)
{
	if (flags)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	return port_net_receive((int)s, buffer, length);
}

/* One datagram to a peer's secure address: each of the ways to the peer
   (port_ways), at the peer's own ports, under the association's key. An
   address that is no peer's has no route (WSAEHOSTUNREACH:
   transport_endpoint_send_to 0xb5110 gives -1). A peer's always counts as
   sent while the port has an address of its own: the game ends the
   connection at the first "no route" (network_link_update_connections
   0x93090), but then the way there is only gone for a moment (a cable, a
   wireless network that changes its station). The datagram is lost, as any
   may be, and the connection's own time limit decides. */
static int port_send_to_peer(int s, const char *buffer, int length, const port_net_address *to)
{
	port_net_frame frame;
	port_association *entry = port_find_secure(port_stored_address(to));
	const port_parting *parting = entry ? NULL : port_find_parting(port_stored_address(to));
	if (!entry && !parting)
	{
		port_frame_start(&frame, PORT_NET_FRAME_SECURE, NULL, NULL);
		port_net_trace_packet(PORT_NET_TRACE_NO_PEER, s, &frame, buffer, length, to, length);
		return port_net_fail(PORT_NET_ERROR_UNREACHABLE);
	}
	if (entry)
		entry->used_time = port_net_milliseconds();
	const XNADDR *address = entry ? &entry->address : &parting->address;
	port_net_address ways[port_way_room];
	int count = port_ways(address, port_read_be16(to->port), ways);
	port_frame_start(&frame, PORT_NET_FRAME_SECURE, entry ? &entry->kid : &parting->kid, address);
	int sent = port_send_ways(s, &frame, buffer, length, ways, count);
	bool lost = sent < 0 && port_net_last_reason() == PORT_NET_ERROR_UNREACHABLE && port_net_title(NULL, NULL) == 0;
	return lost ? length : sent;
}

/* Every datagram goes with the port's header, which names this machine's
   console address. To a peer's secure address (first byte 0):
   port_send_to_peer. To the broadcast address 255.255.255.255 (the system
   link query of system_link_search_update 0xb2ea0 and the answer of
   network_message_handler_answer_search 0x93fa0, both on the game's port
   1001): to everybody (port_everybody), marked plain; it succeeds when one of
   them is sent. To any other address (a host address or 127.0.0.1): as it is,
   with this machine's base, marked plain. */
int __stdcall sendto(long s, const char *buffer, int length, int flags, const struct sockaddr *to, int to_length)
{
	port_net_address plain;
	if (flags || !port_address_from_console(to, to_length, &plain))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	if (plain.family == PORT_NET_FAMILY_IPV4 && plain.address[0] == 0)
		return port_send_to_peer((int)s, buffer, length, &plain);
	port_net_frame frame;
	port_frame_start(&frame, PORT_NET_FRAME_PLAIN, NULL, NULL);
	if (port_is_broadcast(&plain))
		return port_send_broadcast((int)s, &frame, buffer, length, &plain);
	unsigned base = 0;
	port_net_title(NULL, &base);
	if (!port_add_base(&plain, base))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	return port_net_send_frame((int)s, &frame, buffer, length, &plain);
}

/* Whether a datagram that came is for the game: PORT_NET_TRACE_RECEIVE, with
   its sender as the game is to see it, or why it is dropped (a
   PORT_NET_TRACE_DROP_*). The game sends no empty one (network_link_send_packet
   0x932f0), and one read as 0 bytes would end network_link_receive's look at
   that socket for the frame. The sender's port is given less the sender's
   base. A plain one's sender is given by its host address, a secure one's by
   its secure address here, made if there was none
   (transport_security_resolve_address 0x7ab60 then finds its console address
   and key). */
static int port_judge_datagram(long s, const port_net_frame *frame, int size, const port_net_address *came, port_net_address *shown)
{
	if (!port_frame_ours(frame, came))
		return PORT_NET_TRACE_DROP_HEADER;
	if (size == 0)
		return PORT_NET_TRACE_DROP_EMPTY;
	if (port_frame_for_another(frame))
		return PORT_NET_TRACE_DROP_OTHER;
	XNADDR sender, own;
	memcpy(&sender, frame->sender, sizeof(sender));
	*shown = *came;
	port_write_be16(shown->port, (port_read_be16(came->port) - port_address_base(&sender)) & 0xffff);
	if (frame->kind == PORT_NET_FRAME_PLAIN)
	{
		port_heard(&sender, came);
		return port_came_before(s, frame) ? PORT_NET_TRACE_DROP_AGAIN : PORT_NET_TRACE_RECEIVE;
	}
	if (frame->kind != PORT_NET_FRAME_SECURE)
		return PORT_NET_TRACE_DROP_KIND;
	XNKID kid;
	memcpy(&kid, frame->kid, sizeof(kid));
	const port_key *key = port_find_key(&kid);
	if (came->family != PORT_NET_FAMILY_IPV4 || !key)
		return PORT_NET_TRACE_DROP_KEY;
	if (!port_is_machine(&sender) || (port_own_address(&own, NULL) && port_same_machine(&own, &sender)) ||
		!port_source_fits(&sender, came->address))
		return PORT_NET_TRACE_DROP_SENDER;
	if (port_came_before(s, frame))
		return PORT_NET_TRACE_DROP_AGAIN;
	port_association *entry = port_associate(&sender, key);
	if (!entry)
		return PORT_NET_TRACE_DROP_ROOM;
	entry->heard = true;
	memcpy(entry->source, came->address, 4);
	entry->heard_time = entry->used_time;
	memcpy(shown->address, &entry->secure, 4);
	return PORT_NET_TRACE_RECEIVE;
}

/* The next datagram that is for the game (port_judge_datagram); on the game's
   non-blocking sockets WSAEWOULDBLOCK when there is none, or when enough was
   read at once (port_read_budget_of). transport_endpoint_receive_from 0xb5060
   passes a 0x1c-byte buffer for the sender and its size, and reads the size
   back to tell IPv4 (0x10) from IPv6 (0x1c). */
int __stdcall recvfrom(long s, char *buffer, int length, int flags, struct sockaddr *from, int *from_length)
{
	if (flags || (from && !from_length))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	port_net_frame frame;
	port_net_address came, sender;
	int read, verdict;
	do
	{
		port_read_budget *budget = port_read_budget_of(s);
		if (!budget)
			return port_net_fail(PORT_NET_ERROR_WOULD_BLOCK);
		read = port_net_receive_frame((int)s, &frame, buffer, length, &came);
		if (read < 0)
		{
			budget->reads = 0;
			return read;
		}
		budget->reads++;
		verdict = port_judge_datagram(s, &frame, read, &came, &sender);
		if (verdict != PORT_NET_TRACE_RECEIVE)
			port_net_trace_packet(verdict, (int)s, &frame, buffer, read, &came, read);
	}
	while (verdict != PORT_NET_TRACE_RECEIVE);
	if (!from)
		return read;
	int size = port_address_to_console(&sender, from, *from_length);
	if (!size)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	*from_length = size;
	return read;
}

int __stdcall setsockopt(long s, int level, int name, const char *value, int length)
{
	int option = port_option(level, name);
	LONG number;
	if (!option || !value || length < (int)sizeof(number))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	memcpy(&number, value, sizeof(number));
	return port_net_set_option((int)s, option, (int)number);
}

int __stdcall getsockopt(long s, int level, int name, char *value, int *length)
{
	int option = port_option(level, name);
	int number = 0;
	LONG result;
	if (!option || !value || !length || *length < (int)sizeof(result))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	if (port_net_get_option((int)s, option, &number))
		return -1;
	result = number;
	memcpy(value, &result, sizeof(result));
	*length = sizeof(result);
	return 0;
}

int __stdcall shutdown(long s, int how)
{
	if (how != 2)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	return port_net_shutdown((int)s);
}

/* the milliseconds a wait may take: -1 for no limit, or the time limit
   rounded up; -2 for a limit that is not one */
static int port_milliseconds(long seconds, long microseconds)
{
	if (seconds < 0 || microseconds < 0)
		return -2;
	if (seconds > 2000000)
		return 2000000000;
	return (int)(seconds * 1000 + (microseconds + 999) / 1000);
}

const BYTE port_set_bits[3] = { PORT_NET_READ, PORT_NET_WRITE, PORT_NET_ERROR };

#ifdef PORT_CONSOLE_SELECT
/* the console's sets (xtl_net.h) */
int __stdcall port_fd_isset(long s, fd_set *set)
{
	for (DWORD i = 0; i < set->port_count; i++)
		if (set->port_sockets[i] == s)
			return 1;
	return 0;
}

/* each set keeps only its ready sockets; the result is how many are left
   in all three, or -1 */
int __stdcall select(int ignored, fd_set *read_set, fd_set *write_set, fd_set *error_set, const struct timeval *timeout)
{
	(void)ignored;
	fd_set *sets[3] = { read_set, write_set, error_set };
	const BYTE *bits = port_set_bits;
	int sockets[3 * 64];
	BYTE wanted[3 * 64];
	BYTE ready[3 * 64];
	int count = 0;
	for (int k = 0; k < 3; k++)
	{
		if (!sets[k])
			continue;
		DWORD members = sets[k]->port_count < 64 ? sets[k]->port_count : 64;
		for (DWORD i = 0; i < members; i++)
		{
			int s = (int)sets[k]->port_sockets[i];
			int j = 0;
			while (j < count && sockets[j] != s)
				j++;
			if (j == count)
			{
				sockets[count] = s;
				wanted[count++] = 0;
			}
			wanted[j] |= bits[k];
		}
	}
	int milliseconds = timeout ? port_milliseconds(timeout->port_seconds, timeout->port_microseconds) : -1;
	if (milliseconds == -2)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	if (port_net_wait(count, sockets, wanted, ready, milliseconds) < 0)
		return -1;
	int total = 0;
	for (int k = 0; k < 3; k++)
	{
		if (!sets[k])
			continue;
		DWORD members = sets[k]->port_count < 64 ? sets[k]->port_count : 64;
		DWORD kept = 0;
		for (DWORD i = 0; i < members; i++)
		{
			int s = (int)sets[k]->port_sockets[i];
			int j = 0;
			while (sockets[j] != s)
				j++;
			if (ready[j] & bits[k])
				sets[k]->port_sockets[kept++] = s;
		}
		sets[k]->port_count = kept;
		total += (int)kept;
	}
	return total;
}
#endif

#ifdef PORT_HOST_SELECT
/* The host's sets (a compiler layer whose C headers are the host's): the
   game's call comes here (xtl_net.h). The sockets are found by testing
   every number a set can hold, since the game's first argument is 0; at
   most as many as the console's three sets hold (3 x 64). Each set then
   keeps only its ready sockets, and the result is how many are left in
   all three, or -1. */
int __stdcall port_select(int ignored, fd_set *read_set, fd_set *write_set, fd_set *error_set, const struct timeval *timeout)
{
	(void)ignored;
	fd_set *sets[3] = { read_set, write_set, error_set };
	int sockets[3 * 64];
	BYTE wanted[3 * 64];
	BYTE ready[3 * 64];
	int count = 0;
	for (int s = 0; s < FD_SETSIZE; s++)
	{
		BYTE want = 0;
		for (int k = 0; k < 3; k++)
			if (sets[k] && FD_ISSET(s, sets[k]))
				want |= port_set_bits[k];
		if (!want)
			continue;
		if (count == 3 * 64)
			return port_net_fail(PORT_NET_ERROR_OTHER);
		sockets[count] = s;
		wanted[count++] = want;
	}
	int milliseconds = timeout ? port_milliseconds(timeout->tv_sec, timeout->tv_usec) : -1;
	if (milliseconds == -2)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	if (port_net_wait(count, sockets, wanted, ready, milliseconds) < 0)
		return -1;
	int total = 0;
	for (int k = 0; k < 3; k++)
		if (sets[k])
			FD_ZERO(sets[k]);
	for (int j = 0; j < count; j++)
	{
		for (int k = 0; k < 3; k++)
		{
			if (sets[k] && (ready[j] & port_set_bits[k]))
			{
				FD_SET(sockets[j], sets[k]);
				total++;
			}
		}
	}
	return total;
}
#endif

#endif
