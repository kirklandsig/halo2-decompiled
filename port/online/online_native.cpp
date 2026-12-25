/* port: native networking for the families done so far: start-up and the
   link, the title address, the socket calls, the secure network layer's
   keys, addresses and connections, and the quality-of-service probes
   between machines, plus the online service's start-up, the accounts
   and sign-in, and the voice engine with its voice mail (at
   the end of the file). The game side of
   the port's own networking: built as a game file is built, so each
   definition has the declaration and decorated name the game's objects
   use (port/platform/xtl_net.h, xonline.h); the host's sockets and
   settings are reached through online_host.h, carried out by
   online_host.c.

   Built only when PORT_ONLINE_NATIVE is defined. online_offline.cpp then
   leaves these families out and still answers every other call (the
   online service past its start-up, including its own probe) the
   offline way. With the switch on, the link is up whenever the host
   has an address, so the game starts its transport and system link play
   reaches this code; without it, the port starts offline. The test
   (online_native_test.cpp) drives these calls the way the game's callers
   do, on the loopback interface, between two processes.

   The secure layer natively. The game registers a key for each session
   (transport_security_create_key 0x7a8a0, transport_security_register_key
   0x7a920), turns a peer's console address and key into the address it
   sends to (transport_security_get_address 0x7adf0), asks for a connection
   to that address before using it (transport_security_connect 0x7acc0), and turns the
   address a packet came from back into the peer's console address and key
   (transport_security_resolve_address 0x7ab60). The game takes only an address whose first
   byte is 0 as a peer's (transport_address_to_secure_xnet_ip 0x7aec0), and treats 127.0.0.1
   as its own (network_session_join 0x59e50 joins nothing there; network_observer_answer_connect_request
   0x785d0 refuses a request from it). So the port hands out its own
   secure addresses, 0.x.y.z, one for each peer it knows (an
   "association": the peer's console address and the key it was made
   under), and sends every datagram with a header (online_host.h) that
   names the sender's console address and that key. The far end checks the
   key is registered there, makes its own association for the sender, and
   hands the game that association's address as the sender's. A machine's
   console address natively is its host addresses with the port base and a
   name: see port_own_address below. Which of the addresses a datagram goes
   to is port_ways' business. */

#ifdef PORT_ONLINE_NATIVE

#include "xhv.h"       /* xonline.h, xtl_net.h and xtl.h come with it */
#include "online_host.h"
#include <stdlib.h>
#include <string.h>

namespace
{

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

bool port_address_in(const struct sockaddr *address, int length, port_net_address *plain)
{
	const BYTE *bytes = (const BYTE *)address;
	memset(plain, 0, sizeof(*plain));
	if (!bytes)
		return false;
	int family = bytes[0] | (bytes[1] << 8);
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
int port_address_out(const port_net_address *plain, struct sockaddr *address, int room)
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
int port_option(int level, int name)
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

/* The key registry. transport_start_network_libraries 0x8d840 asks the console's library for
   8 keys (cfgKeyRegMax), and the game's own registry (g_transport_and_bandwidth_globals.key_registry) has 8
   entries, each released (XNetUnregisterKey) before it is reused or
   cleared. Two of the game's entries may hold the same key identifier
   (a session's and a helper's), so a key is counted: it stays until each
   registration of it is released. A key's identifier goes in the header
   of every datagram sent to a peer's secure address, and a datagram whose
   key is not registered here is dropped. All callers run on the game's
   main loop. */
const int port_key_room = 8;            /* at most 8: port_association keeps a bit for each */
const int port_key_default = 8;            /* transport_start_network_libraries's cfgKeyRegMax */
int port_key_capacity = port_key_default;

struct port_key
{
	DWORD uses;
	XNKID kid;
};

port_key port_keys[port_key_room];

/* The game has a key registered from the moment it makes or joins a system
   link lobby until it is back in the main menu, and none in its menus:
   transport_security_register_key 0x7a920 is called for network_session_host 0x59bd0 (not
   for a session of this machine alone, mode 0), for a join and for an
   online match. This machine's address then stays (port_net_keep) */
bool port_key_in_use(void)
{
	for (int i = 0; i < port_key_room; i++)
		if (port_keys[i].uses)
			return true;
	return false;
}

port_key *port_find_key(const XNKID *kid)
{
	for (int i = 0; i < port_key_room; i++)
		if (port_keys[i].uses && memcmp(&port_keys[i].kid, kid, sizeof(*kid)) == 0)
			return &port_keys[i];
	return NULL;
}

/* the state that lets a peer's request through (network_observer_answer_connect_request 0x785d0;
   transport_security_get_connect_status 0x7acf0 hands the game 0 to 3 as they come); any other
   value is "not connected" to it */
const DWORD port_connected = 2;
const DWORD port_not_connected = 0;

/* ---- ports: game port p is host port p + base (online_host.h) ---- */

unsigned port_port_get(const unsigned char *bytes) { return (unsigned)((bytes[0] << 8) | bytes[1]); }

void port_port_set(unsigned char *bytes, unsigned port)
{
	bytes[0] = (unsigned char)(port >> 8);
	bytes[1] = (unsigned char)port;
}

/* port 0 (any port) stays 0; false when the sum is not a port */
bool port_add_base(port_net_address *plain, unsigned base)
{
	unsigned port = port_port_get(plain->port);
	if (!port)
		return true;
	port += base;
	if (port > 0xffff)
		return false;
	port_port_set(plain->port, port);
	return true;
}

/* ---- console addresses ---- */

/* XNADDR is 0x24 bytes (xtl_net.h); the code below reads it by offset */
typedef char port_xnaddr_size[sizeof(XNADDR) == 0x24 ? 1 : -1];

/* A machine's console address natively, filled from the port's settings
   (online_host.h): ina (+0) is the host address, inaOnline (+4) is 0 (no
   online service), wPortOnline (+8) is the port base in network order,
   so that a peer reaches the game's ports at the right host ports, abEnet
   (+0xa) is the machine's name (port_net_own), and abOnline (+0x10) begins
   with the machine's addresses on its other cards, up to four, zeros for
   none. abEnet is the game's own name for the machine (transport_store_hardware_address
   0x7ae70 keeps it; the game builds identifiers from it and finds itself
   in session lists by it), so it must differ between any two copies of
   the port that can reach each other. Returns false (and a zero address)
   when the port has no host address; base_out gets the base either way. */
const int port_address_name = 0xa;         /* abEnet */
const int port_address_others = 0x10;      /* abOnline */

bool port_own_address(XNADDR *address, unsigned *base_out)
{
	unsigned char host[4];
	unsigned base = 0;
	int found = port_net_title(host, &base);
	BYTE *bytes = (BYTE *)address;
	memset(address, 0, sizeof(*address));
	if (base_out)
		*base_out = base;
	if (found)
		return false;
	memcpy(bytes, host, 4);
	port_port_set(bytes + 8, base);
	port_net_own(bytes + port_address_name, bytes + port_address_others);
	return true;
}

unsigned port_address_base(const XNADDR *address) { return port_port_get((const BYTE *)address + 8); }

/* the mark of the machine a datagram is for (online_host.h): made from
   the name and the base in its console address; never 0, which says
   nothing */
DWORD port_mark_of(const XNADDR *address)
{
	const BYTE *bytes = (const BYTE *)address + 8;
	DWORD mark = 2166136261UL;
	for (int i = 0; i < 2 + PORT_NET_NAME; i++)
		mark = (mark ^ bytes[i]) * 16777619UL;
	return mark ? mark : 1;
}

/* 127.0.0.1, the address the game treats as its own (see the top) */
DWORD port_loopback(void)
{
	const BYTE bytes[4] = { 127, 0, 0, 1 };
	DWORD address;
	memcpy(&address, bytes, 4);
	return address;
}

/* ---- associations: the port's secure addresses ----
   One for each peer the port knows: the peer's console address, the key
   it was last used with, and the secure address the game sees for it,
   0.x.y.z with x.y.z a counter that never hands out 0 or one in use, and
   comes back to an old one only after 16 million others. transport_start_network_libraries asks the console's library for 40
   (cfgSecRegMax). An association goes when the last registered key it was
   used under is released, or at XNetCleanup.

   Any machine that has read a session's key off the network can send
   datagrams under it with any console address as the sender's, so what a
   datagram says is not believed further than this:
   - With 40 associations a new peer takes the place of the one unused
     longest among those only a datagram made, which the game never asked
     for (by its console address, or by connecting to it). One the game
     asked for gives way only after port_association_idle without a
     datagram to it or from it, so a flood of made-up senders never takes a
     live peer's place, and a host open for hours does not run out. With
     neither, there is no room, and the peer cannot be reached.
   - A peer's datagrams come from one of the host addresses its console
     address names, or from the one its last datagram came from. One from
     anywhere else is dropped, unless the
     peer has been silent for port_association_silence: then its way here
     has changed (a cable out and the wireless network in its place).

   An association that went with its key still takes what the game sends to
   it for port_association_parting milliseconds, and does nothing else: no
   call finds it. A copy that leaves a session releases the key first
   (network_session_close 0x5a520), and only in its next frame does the
   observer see that the peer is no longer connected, close the connection
   with a word to the peer and flush that word (0x76f50, 0x784a0). Were it
   refused, a host still waiting for an answer to its last datagram would
   keep the dead connection (0x77580 closes one at once only when nothing
   is unanswered), hand it to the same machine when it joins again
   (0x76aa0), and the join would end without an answer. */
const int port_association_room = 64;
const int port_association_default = 40;   /* transport_start_network_libraries's cfgSecRegMax */
const unsigned port_association_idle = 60000;     /* milliseconds */
const unsigned port_association_silence = 2000;   /* milliseconds */
const unsigned port_association_parting = 2000;   /* milliseconds */
int port_association_capacity = port_association_default;

struct port_association
{
	DWORD secure;                          /* 0 when the entry is free */
	XNADDR address;
	XNKID kid;                             /* the key it was last used under */
	BYTE keys;                             /* every one it was used under: a bit for each place in port_keys */
	bool asked;                            /* the game asked for it, not only a datagram */
	bool heard;                            /* source and heard_time are set */
	unsigned char source[4];               /* the host address its last datagram came from */
	unsigned heard_time;                   /* the host's clock then */
	unsigned used_time;                    /* and at the last use of any kind */
};

port_association port_associations[port_association_room];
DWORD port_last_secure;

/* the associations that went with their key (above), each in its old place */
struct port_parting
{
	DWORD secure;                          /* 0 when there is none */
	XNADDR address;
	XNKID kid;
	unsigned time;                         /* the host's clock when it went */
};

port_parting port_partings[port_association_room];

/* whether an address (as the game stores it) is one of the port's secure
   ones: first byte 0, not all zero (transport_address_to_secure_xnet_ip's and transport_address_is_set
   0x7af40's tests) */
bool port_is_secure(DWORD address)
{
	return address != 0 && ((const BYTE *)&address)[0] == 0;
}

port_association *port_find_secure(DWORD address)
{
	if (!port_is_secure(address))
		return NULL;
	for (int i = 0; i < port_association_room; i++)
		if (port_associations[i].secure == address)
			return &port_associations[i];
	return NULL;
}

const port_parting *port_find_parting(DWORD address)
{
	if (!port_is_secure(address))
		return NULL;
	for (int i = 0; i < port_association_room; i++)
		if (port_partings[i].secure == address && port_net_milliseconds() - port_partings[i].time < port_association_parting)
			return &port_partings[i];
	return NULL;
}

port_association *port_find_peer(const XNADDR *address)
{
	for (int i = 0; i < port_association_room; i++)
		if (port_associations[i].secure &&
			memcmp(&port_associations[i].address, address, sizeof(*address)) == 0)
			return &port_associations[i];
	return NULL;
}

/* whether a console address names one machine: not 0.x.y.z, and not the
   group and broadcast addresses from 224.0.0.0 up, which a session's
   description from the network could name to have this copy's datagrams
   sent to everyone */
bool port_is_machine(const XNADDR *address)
{
	BYTE first = ((const BYTE *)address)[0];
	return first != 0 && first < 224;
}

/* the association a new peer may take when there is no free one (above) */
port_association *port_association_to_reuse(unsigned now)
{
	port_association *oldest = NULL;
	for (int i = 0; i < port_association_room; i++)
	{
		port_association *entry = &port_associations[i];
		if (!entry->secure || (entry->asked && now - entry->used_time < port_association_idle))
			continue;
		if (!oldest || (oldest->asked && !entry->asked) ||
			(oldest->asked == entry->asked && now - entry->used_time > now - oldest->used_time))
			oldest = entry;
	}
	return oldest;
}

/* the peer's association, made if there is none, with a registered key;
   NULL when there is no room */
port_association *port_associate(const XNADDR *address, const port_key *key)
{
	unsigned now = port_net_milliseconds();
	BYTE bit = (BYTE)(1 << (key - port_keys));
	port_association *entry = port_find_peer(address);
	if (entry)
	{
		entry->kid = key->kid;
		entry->keys |= bit;
		entry->used_time = now;
		return entry;
	}
	int used = 0;
	for (int i = 0; i < port_association_room; i++)
	{
		if (port_associations[i].secure)
			used++;
		else if (!entry)
			entry = &port_associations[i];
	}
	if (!entry || used >= port_association_capacity)
		entry = port_association_to_reuse(now);
	if (!entry)
		return NULL;
	DWORD secure;
	do
	{
		port_last_secure = (port_last_secure + 1) & 0xffffff;
		const BYTE bytes[4] = { 0, (BYTE)(port_last_secure >> 16), (BYTE)(port_last_secure >> 8),
			(BYTE)port_last_secure };
		memcpy(&secure, bytes, 4);
	}
	while (!port_last_secure || port_find_secure(secure));
	memset(entry, 0, sizeof(*entry));
	entry->secure = secure;
	entry->address = *address;
	entry->kid = key->kid;
	entry->keys = bit;
	entry->used_time = now;
	return entry;
}

/* one of the addresses a console address names: the first one, then the
   others; NULL past the last */
const BYTE *port_address_at(const XNADDR *address, int index)
{
	const BYTE *bytes = (const BYTE *)address;
	return index == 0 ? bytes : index <= PORT_NET_OTHERS ? bytes + port_address_others + 4 * (index - 1) : NULL;
}

/* whether a peer's datagram may come from this host address (above) */
bool port_source_fits(const XNADDR *sender, const unsigned char *source)
{
	const port_association *entry = port_find_peer(sender);
	const BYTE *named;
	for (int i = 0; (named = port_address_at(sender, i)) != NULL; i++)
		if (memcmp(source, named, 4) == 0)
			return true;
	return !entry || !entry->heard || memcmp(source, entry->source, 4) == 0 ||
		port_net_milliseconds() - entry->heard_time >= port_association_silence;
}

/* ---- the copies heard ----
   Every copy of the port a datagram for everybody, a probe or a hello came
   from: its console address and where it came from. A search or an answer
   goes to each of them as well, on its own, since many a home's router, a
   wireless one above all, hands a broadcast on one way only, or not at
   all, and a second copy on one PC has ports of its own that a broadcast
   does not reach. They are kept for port_neighbour_time, which is longer
   than a player looks for a game or waits in a lobby. The oldest gives way
   to a new one. */
struct port_neighbour
{
	bool used;
	XNADDR address;
	unsigned char source[4];
	unsigned time;                         /* the host's clock at the last datagram */
};

const int port_neighbour_room = 32;
const unsigned port_neighbour_time = 600000;      /* milliseconds */
port_neighbour port_neighbours[port_neighbour_room];

bool port_same_machine(const XNADDR *a, const XNADDR *b)
{
	return memcmp((const BYTE *)a + 8, (const BYTE *)b + 8, 2 + PORT_NET_NAME) == 0;
}

port_neighbour *port_find_neighbour(const XNADDR *address)
{
	for (int i = 0; i < port_neighbour_room; i++)
		if (port_neighbours[i].used && port_same_machine(&port_neighbours[i].address, address))
			return &port_neighbours[i];
	return NULL;
}

/* A datagram of another copy came from this host address: true when the
   copy is a new one. The way it came last stays its way as long as it is
   in use, so that a machine heard over two of its cards does not change
   from one to the other all the time. Only a machine of this network, or
   one the settings name, is kept: what is sent to one goes to the address
   the datagram said it came from. One address has as many places as a PC
   can have copies with ports of their own choice, or somebody could have
   each answer sent to it 32 times */
bool port_heard(const XNADDR *sender, const port_net_address *from)
{
	XNADDR own;
	if (from->family != PORT_NET_FAMILY_IPV4 || !port_is_machine(sender) || !port_own_address(&own, NULL) ||
		port_same_machine(sender, &own) || port_net_place(from->address) == PORT_NET_PLACE_FAR)
		return false;
	unsigned now = port_net_milliseconds();
	port_neighbour *entry = port_find_neighbour(sender);
	bool is_new = !entry;
	if (is_new)
	{
		port_neighbour *oldest = NULL;
		int there = 0;
		entry = &port_neighbours[0];
		for (int i = 0; i < port_neighbour_room; i++)
		{
			port_neighbour *other = &port_neighbours[i];
			if (entry->used && (!other->used || now - other->time > now - entry->time))
				entry = other;
			if (!other->used || memcmp(other->source, from->address, 4) != 0)
				continue;
			there++;
			if (!oldest || now - other->time > now - oldest->time)
				oldest = other;
		}
		if (there >= PORT_NET_PORT_BASES)
			entry = oldest;
		entry->used = true;
		port_net_report_heard(from->address, port_address_base(sender));
	}
	else if (memcmp(entry->source, from->address, 4) != 0 && now - entry->time < port_association_silence)
		return false;
	entry->address = *sender;
	memcpy(entry->source, from->address, 4);
	entry->time = now;
	return is_new;
}

/* ---- the ways to a machine ----
   The host addresses, each with the port, that a datagram for a machine's
   game port goes to; how many there are, at least one and at most
   port_way_room. While the machine is heard, the one its datagrams come
   from. Before that, or when it has fallen silent, each address it may
   have here: the last it was heard from, and those its console address
   names that are on a network of this machine's cards. Which of them is
   the right one is not known then: a virtual machine's network has the
   same addresses on every PC, and the mark (port_mark_of) keeps a
   datagram that comes to the wrong one from being taken. With none of
   those, the first address of all, and the system finds the way or does
   not */
const int port_way_room = 2 + PORT_NET_OTHERS;
const unsigned port_way_fresh = 3000;             /* milliseconds */

int port_ways(const XNADDR *address, unsigned game_port, port_net_address *ways)
{
	const port_association *entry = port_find_peer(address);
	const port_neighbour *neighbour = port_find_neighbour(address);
	unsigned now = port_net_milliseconds(), base = port_address_base(address), own_base = 0;
	const BYTE *source = NULL;
	unsigned silent = 0;
	int count = 0;
	if (entry && entry->heard)
	{
		source = entry->source;
		silent = now - entry->heard_time;
	}
	if (neighbour && (!source || now - neighbour->time < silent))
	{
		source = neighbour->source;
		silent = now - neighbour->time;
	}
	port_net_title(NULL, &own_base);
	const BYTE *candidates[port_way_room] = { source };
	int most = source && silent < port_way_fresh ? 1 : port_way_room;
	for (int i = 1; i < most; i++)
		candidates[i] = port_address_at(address, i - 1);
	for (int i = 0; i < most; i++)
	{
		const BYTE *candidate = candidates[i];
		static const BYTE none[4] = { 0, 0, 0, 0 };
		bool there = false;
		if (!candidate || memcmp(candidate, none, 4) == 0 || candidate[0] >= 224)
			continue;
		for (int j = 0; j < count; j++)
			there = there || memcmp(ways[j].address, candidate, 4) == 0;
		int place = candidate == source ? PORT_NET_PLACE_NEAR : port_net_place(candidate);
		/* an address of this machine's own is the other's only when it is a
		   second copy here */
		if (there || place == PORT_NET_PLACE_FAR || (place == PORT_NET_PLACE_OWN && base == own_base))
			continue;
		memset(&ways[count], 0, sizeof(ways[count]));
		ways[count].family = PORT_NET_FAMILY_IPV4;
		memcpy(ways[count].address, candidate, 4);
		count++;
	}
	if (!count)
	{
		memset(&ways[0], 0, sizeof(ways[0]));
		ways[0].family = PORT_NET_FAMILY_IPV4;
		memcpy(ways[0].address, address, 4);
		count = 1;
	}
	for (int i = 0; i < count; i++)
	{
		port_port_set(ways[i].port, game_port);
		if (!port_add_base(&ways[i], base))
			return 0;
	}
	return count;
}

/* a key is released: each association used under it goes on under
   another key it was used under, and goes when there is none */
void port_forget_key(const port_key *key)
{
	int place = (int)(key - port_keys);
	for (int i = 0; i < port_association_room; i++)
	{
		port_association *entry = &port_associations[i];
		if (!entry->secure || !(entry->keys & (1 << place)))
			continue;
		entry->keys = (BYTE)(entry->keys & ~(1 << place));
		if (!entry->keys)
		{
			port_partings[i].secure = entry->secure;
			port_partings[i].address = entry->address;
			port_partings[i].kid = key->kid;
			port_partings[i].time = port_net_milliseconds();
			memset(entry, 0, sizeof(*entry));
			continue;
		}
		if (memcmp(&entry->kid, &key->kid, sizeof(entry->kid)) == 0)
		{
			int other = 0;
			while (!(entry->keys & (1 << other)))
				other++;
			entry->kid = port_keys[other].kid;
		}
	}
}

/* ---- the datagram header ---- */

const unsigned char port_frame_magic[4] = { PORT_NET_MAGIC[0], PORT_NET_MAGIC[1], PORT_NET_MAGIC[2], PORT_NET_MAGIC[3] };

void port_put32(BYTE *bytes, DWORD value)
{
	bytes[0] = (BYTE)value;
	bytes[1] = (BYTE)(value >> 8);
	bytes[2] = (BYTE)(value >> 16);
	bytes[3] = (BYTE)(value >> 24);
}

DWORD port_get32(const BYTE *bytes)
{
	return (DWORD)bytes[0] | ((DWORD)bytes[1] << 8) | ((DWORD)bytes[2] << 16) | ((DWORD)bytes[3] << 24);
}

/* a header of this machine's, with the next running number; for_whom NULL:
   for everybody */
void port_frame_start(port_net_frame *frame, int kind, const XNKID *kid, const XNADDR *for_whom)
{
	static DWORD number;
	XNADDR own;
	if (!number && port_net_random(&number, sizeof(number)))
		number = port_net_milliseconds();
	memset(frame, 0, sizeof(*frame));
	memcpy(frame->magic, port_frame_magic, sizeof(frame->magic));
	frame->kind = (unsigned char)kind;
	port_put32(frame->number, ++number);
	if (for_whom)
		port_put32(frame->for_whom, port_mark_of(for_whom));
	port_own_address(&own, NULL);
	memcpy(frame->sender, &own, sizeof(frame->sender));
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
	DWORD mark = port_get32(frame->for_whom);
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
	DWORD sender = port_mark_of(&address), number = port_get32(frame->number);
	for (int i = 0; i < port_seen_room; i++)
		if (seen[i].sender == sender && seen[i].number == number && seen[i].s == s)
			return true;
	seen[next].sender = sender;
	seen[next].number = number;
	seen[next].s = s;
	next = (next + 1) % port_seen_room;
	return false;
}

/* sends one datagram each of the ways: the byte count when one is sent, or
   the last failure */
int port_send_ways(int s, port_net_frame *frame, const char *buffer, int length, const port_net_address *ways, int count)
{
	int sent = -1, reason = PORT_NET_ERROR_OTHER, detail = 0;
	frame->again = count > 1;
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
const unsigned port_read_time = 8;
const unsigned port_read_least = 64;
const unsigned port_read_rest = 40;
const int port_look_room = 8;              /* the game reads four sockets */

struct port_look
{
	long s;
	unsigned start;                        /* the host's clock at the first of the reads, or when it was enough */
	unsigned reads;                        /* since the socket was empty */
	bool enough;
};

port_look port_looks[port_look_room];
int port_look_count;

/* the socket's place, or NULL when it was read enough for now */
port_look *port_look_at(long s)
{
	unsigned now = port_net_milliseconds();
	int i = 0;
	while (i < port_look_count && port_looks[i].s != s)
		i++;
	if (i == port_look_room)
		i--;                               /* the last place is shared */
	else if (i == port_look_count)
	{
		memset(&port_looks[i], 0, sizeof(port_looks[i]));
		port_looks[i].s = s;
		port_look_count++;
	}
	port_look *look = &port_looks[i];
	if (look->enough && now - look->start < port_read_rest)
		return NULL;
	if (look->enough || !look->reads)
	{
		look->enough = false;
		look->reads = 0;
		look->start = now;
	}
	if (look->reads < port_read_least || now - look->start < port_read_time)
		return look;
	look->enough = true;
	look->start = now;
	return NULL;
}

/* ---- broadcasts ---- */

/* the game's broadcast address, 255.255.255.255: system_link_search_update 0xb2ea0
   writes 0xffffffff and network_message_handler_answer_search 0x93fa0 NONE, the same bytes */
bool port_is_broadcast(const port_net_address *plain)
{
	static const unsigned char all[4] = { 0xff, 0xff, 0xff, 0xff };
	return plain->family == PORT_NET_FAMILY_IPV4 && memcmp(plain->address, all, 4) == 0;
}

/* what a stranger can make this machine send is limited: most at once,
   and one more for every time milliseconds */
struct port_allowance
{
	unsigned used;
	unsigned since;                        /* the host's clock when the last one came back */
};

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
   (network_message_handler_answer_search 0x93fa0), and one datagram has room for 99 searches,
   so a stranger could fill the whole network with answers. A searching
   machine asks every 1.5 seconds (system_link_search_update 0xb2ea0): 20 answers a
   second are enough for twice as many as a session holds. */
const unsigned port_broadcast_most = 32;
const unsigned port_broadcast_time = 50;
port_allowance port_broadcasts;

/* Everywhere a datagram for everybody goes: to each address and base of
   port_net_broadcast, and to each copy heard lately where it was heard,
   at the game's port plus the base. How many ways, or -1 without a host
   address */
const int port_everybody_room = PORT_NET_WAYS_MAX + port_neighbour_room;

int port_everybody(unsigned game_port, port_net_address *ways)
{
	static port_net_way broadcasts[PORT_NET_WAYS_MAX];
	int count = port_net_broadcast(broadcasts, PORT_NET_WAYS_MAX), kept = 0;
	unsigned now = port_net_milliseconds();
	if (count < 0)
		return -1;
	for (int i = 0; i < count + port_neighbour_room; i++)
	{
		const port_neighbour *entry = i < count ? NULL : &port_neighbours[i - count];
		if (entry && (!entry->used || now - entry->time >= port_neighbour_time))
			continue;
		port_net_address *way = &ways[kept];
		memset(way, 0, sizeof(*way));
		way->family = PORT_NET_FAMILY_IPV4;
		memcpy(way->address, entry ? entry->source : broadcasts[i].address, 4);
		port_port_set(way->port, game_port);
		if (port_add_base(way, entry ? port_address_base(&entry->address) : broadcasts[i].base))
			kept++;
	}
	return kept;
}

/* sends one plain datagram to everybody: the byte count when one is sent,
   or the last failure. Without a host address there is no route. */
int port_send_broadcast(int s, port_net_frame *frame, const char *buffer, int length, const port_net_address *to)
{
	static port_net_address ways[port_everybody_room];
	int count = port_everybody(port_port_get(to->port), ways);
	if (count < 0)
		return port_net_fail(PORT_NET_ERROR_UNREACHABLE);
	if (!port_allowed(&port_broadcasts, port_broadcast_most, port_broadcast_time))
		return length;                     /* lost, as any datagram may be */
	return port_send_ways(s, frame, buffer, length, ways, count);
}

}

/* ---- sockets ------------------------------------------------------------
   The callers (network_socket.cpp, transport.cpp, include/network_socket.h):
   - transport_start_network_libraries 0x8d840 starts the sockets with WSAStartup(2.0) and
     goes on only on 0; it reads nothing back.
   - transport_endpoint_open_for_type 0xb53e0 asks for three kinds: datagrams over UDP,
     datagrams over the console's voice-and-data protocol (plain UDP here),
     and TCP streams, for IPv4 (AF_INET) or IPv6 (0x17); it keeps -1 as
     "no socket".
   - Every call fails with -1 (send and receive calls too) and the reason
     comes from WSAGetLastError: WSAEWOULDBLOCK means try again
     (transport_endpoint_receive, transport_endpoint_receive_from: -2), and also a connection still
     being made (transport_endpoint_begin_connection then waits for it); WSAEHOSTUNREACH means
     no route (transport_endpoint_send, transport_endpoint_send_to: -1); anything else is -3.
     The other reasons are the host's own error numbers, which can equal
     neither.
   - transport_endpoint_set_nonblocking (include/network_socket.h) passes
     FIONBIO and 1; network_link_open_endpoint 0x92ae0 needs SO_BROADCAST
     to be set; transport_endpoint_open_for_type reads SO_RCVBUF and only tests it for 0.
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

namespace
{
/* ---- a port that is taken ----
   A port of the game's that the host will not give (another copy with the
   same base has it, or another program): network_link_open 0x92bf0 closes
   the ports it had and leaves the link closed until the transport starts
   anew (network_link_on_transport_startup 0x8e090), and the game shows nothing but an empty
   list. So the link reads as down while the port is taken, as with no
   cable: the game says so in its menus, and starts its transport, and
   with it the link, once the port is free. The port is tried again every
   port_taken_again milliseconds. The first look after the failure still
   says up: the game may have started its transport before its first look
   (transport_layer_create 0x8d690), and it stops only what it has seen up.
   When the port chooses its base and none is free, the link is down from the
   first look on and never up for a moment: a player who chose System Link in
   such a moment got into its screens and had a lobby that nobody finds. */
const unsigned port_taken_again = 1000;
port_net_address port_taken;               /* family 0: none is */
bool port_taken_shown;
unsigned port_taken_time;                  /* the host's clock when it was tried last */

bool port_is_taken(void)
{
	unsigned now = port_net_milliseconds();
	if (port_net_base_refused())
	{
		if (now - port_taken_time >= port_taken_again)
		{
			port_taken_time = now;
			port_net_reload();
			port_net_title(NULL, NULL);        /* it tries the bases */
		}
		return port_net_base_refused() != 0;
	}
	if (!port_taken.family)
		return false;
	if (!port_taken_shown)
	{
		port_taken_shown = true;
		return false;
	}
	if (now - port_taken_time >= port_taken_again && port_net_base_chosen())
	{
		/* another program took a port of this copy's set after the choice:
		   the game asks again, with the same base */
		port_net_reload();
		port_taken.family = 0;
	}
	else if (now - port_taken_time >= port_taken_again)
	{
		int reason = port_net_last_reason(), detail = port_net_last_detail();
		int s = port_net_socket(port_taken.family, PORT_NET_DATAGRAM);
		if (s >= 0 && port_net_bind(s, &port_taken) == 0)
			port_taken.family = 0;
		if (s >= 0)
			port_net_close(s);
		port_net_set_last(reason, detail);
		port_taken_time = now;
	}
	return port_taken.family != 0;
}
}

/* the game binds its datagram ports on any address
   (network_link_open_endpoint 0x92ae0: ports 1000, 1001, 1005 and 1006);
   the host port is the game's plus the base. A port the host will not
   give fails as the host says, and the port says so once
   (port_net_report_bind): the game reads no reason (transport_endpoint_open_at_local_address
   0xb4ed0). */
int __stdcall bind(long s, const struct sockaddr *address, int length)
{
	port_net_address plain;
	unsigned base = 0;
	if (!port_address_in(address, length, &plain))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	unsigned game_port = (unsigned)plain.port[0] << 8 | plain.port[1];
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

/* streams (transport_endpoint_begin_connection 0xb51b0) carry no header and take the port as
   it is; a peer's secure address goes to the peer's host address, and an
   unknown one has no route */
int __stdcall connect(long s, const struct sockaddr *address, int length)
{
	port_net_address plain;
	if (!port_address_in(address, length, &plain))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	if (plain.family == PORT_NET_FAMILY_IPV4 && plain.address[0] == 0)
	{
		DWORD secure;
		memcpy(&secure, plain.address, 4);
		port_association *entry = port_find_secure(secure);
		if (!entry)
			return port_net_fail(PORT_NET_ERROR_UNREACHABLE);
		port_net_address ways[port_way_room];
		if (!port_ways(&entry->address, 0, ways))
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

/* Every datagram goes with the port's header, which names this machine's
   console address. To a peer's secure address (first byte 0): the ways to
   the peer (port_ways) and its ports, the header marked secure with the
   association's key; an unknown secure address has no route
   (WSAEHOSTUNREACH: transport_endpoint_send_to 0xb5110 gives -1). To the broadcast
   address 255.255.255.255 (the system link query of system_link_search_update
   0xb2ea0 and the answer of network_message_handler_answer_search 0x93fa0, both on the game's
   port 1001): to everybody (port_everybody), marked plain; it succeeds
   when one of them is sent. To any other address (a host address
   or 127.0.0.1): as it is, with this machine's base, marked plain. */
int __stdcall sendto(long s, const char *buffer, int length, int flags, const struct sockaddr *to, int to_length)
{
	port_net_address plain;
	if (flags || !port_address_in(to, to_length, &plain))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	port_net_frame frame;
	int sent;
	bool secure_one = plain.family == PORT_NET_FAMILY_IPV4 && plain.address[0] == 0;
	if (secure_one)
	{
		DWORD secure;
		memcpy(&secure, plain.address, 4);
		port_association *entry = port_find_secure(secure);
		const port_parting *parting = entry ? NULL : port_find_parting(secure);
		if (!entry && !parting)
		{
			port_frame_start(&frame, PORT_NET_FRAME_SECURE, NULL, NULL);
			port_net_trace_packet(PORT_NET_TRACE_NO_PEER, (int)s, &frame, buffer, length, &plain, length);
			return port_net_fail(PORT_NET_ERROR_UNREACHABLE);
		}
		if (entry)
			entry->used_time = port_net_milliseconds();
		const XNADDR *address = entry ? &entry->address : &parting->address;
		port_net_address ways[port_way_room];
		int count = port_ways(address, port_port_get(plain.port), ways);
		port_frame_start(&frame, PORT_NET_FRAME_SECURE, entry ? &entry->kid : &parting->kid, address);
		sent = port_send_ways((int)s, &frame, buffer, length, ways, count);
	}
	else
	{
		unsigned base = 0;
		port_frame_start(&frame, PORT_NET_FRAME_PLAIN, NULL, NULL);
		if (port_is_broadcast(&plain))
			return port_send_broadcast((int)s, &frame, buffer, length, &plain);
		port_net_title(NULL, &base);
		if (!port_add_base(&plain, base))
			return port_net_fail(PORT_NET_ERROR_OTHER);
		sent = port_net_send_frame((int)s, &frame, buffer, length, &plain);
	}
	/* the game ends a peer's connection at the first "no route"
	   (network_link_update_connections 0x93090). While the port has an
	   address the way to a peer is only gone for a moment (a cable, a
	   wireless network that changes its station): the datagram is lost, as
	   any may be, and the connection's own time limit decides */
	if (sent < 0 && secure_one && port_net_last_reason() == PORT_NET_ERROR_UNREACHABLE &&
		port_net_title(NULL, NULL) == 0)
		return length;
	return sent;
}

/* transport_endpoint_receive_from 0xb5060 passes a 0x1c-byte buffer and its size, and
   reads the size back to tell IPv4 (0x10) from IPv6 (0x1c). Dropped are:
   a datagram without the port's header; one with nothing after it (the
   game sends none, network_link_send_packet 0x932f0, and one read as 0
   bytes would end network_link_receive's look at that socket for the
   frame); one that is for another machine (port_frame_for_another); a
   secure one whose key is not registered here, whose sender is
   this machine or no machine (port_is_machine), that does not come from
   where its sender does (port_source_fits), or for whose sender there is
   no room; and one that came before another way (port_came_before). The
   call then goes on to the next datagram (on the game's
   non-blocking sockets, WSAEWOULDBLOCK when there is none, or when
   port_look_at says enough was read at once). The sender's port is
   given less the sender's base. A secure datagram's sender is given as
   the sender's secure address here, made if there was none
   (transport_security_resolve_address 0x7ab60 then finds its console address and key); a
   plain one's as its host address. */
int __stdcall recvfrom(long s, char *buffer, int length, int flags, struct sockaddr *from, int *from_length)
{
	if (flags || (from && !from_length))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	for (;;)
	{
		port_net_frame frame;
		port_net_address plain;
		port_look *look = port_look_at(s);
		if (!look)
			return port_net_fail(PORT_NET_ERROR_WOULD_BLOCK);
		int read = port_net_receive_frame((int)s, &frame, buffer, length, &plain);
		if (read < 0)
		{
			look->reads = 0;
			return read;
		}
		look->reads++;
		if (!port_frame_ours(&frame, &plain))
		{
			port_net_trace_packet(PORT_NET_TRACE_DROP_HEADER, (int)s, &frame, buffer, read, &plain, read);
			continue;
		}
		if (read == 0)
		{
			port_net_trace_packet(PORT_NET_TRACE_DROP_EMPTY, (int)s, &frame, buffer, read, &plain, read);
			continue;
		}
		if (port_frame_for_another(&frame))
		{
			port_net_trace_packet(PORT_NET_TRACE_DROP_OTHER, (int)s, &frame, buffer, read, &plain, read);
			continue;
		}
		XNADDR sender;
		memcpy(&sender, frame.sender, sizeof(sender));
		port_net_address seen = plain;    /* as it came, for the datagram trace */
		port_port_set(plain.port, (port_port_get(plain.port) - port_address_base(&sender)) & 0xffff);
		if (frame.kind == PORT_NET_FRAME_SECURE)
		{
			XNKID kid;
			memcpy(&kid, frame.kid, sizeof(kid));
			const port_key *key = port_find_key(&kid);
			if (plain.family != PORT_NET_FAMILY_IPV4 || !key)
			{
				port_net_trace_packet(PORT_NET_TRACE_DROP_KEY, (int)s, &frame, buffer, read, &seen, read);
				continue;
			}
			XNADDR own;
			if (!port_is_machine(&sender) || (port_own_address(&own, NULL) && port_same_machine(&own, &sender)) ||
				!port_source_fits(&sender, seen.address))
			{
				port_net_trace_packet(PORT_NET_TRACE_DROP_SENDER, (int)s, &frame, buffer, read, &seen, read);
				continue;
			}
			if (port_came_before(s, &frame))
			{
				port_net_trace_packet(PORT_NET_TRACE_DROP_AGAIN, (int)s, &frame, buffer, read, &seen, read);
				continue;
			}
			port_association *entry = port_associate(&sender, key);
			if (!entry)
			{
				port_net_trace_packet(PORT_NET_TRACE_DROP_ROOM, (int)s, &frame, buffer, read, &seen, read);
				continue;
			}
			entry->heard = true;
			memcpy(entry->source, seen.address, 4);
			entry->heard_time = entry->used_time;
			memcpy(plain.address, &entry->secure, 4);
		}
		else if (frame.kind != PORT_NET_FRAME_PLAIN)
		{
			port_net_trace_packet(PORT_NET_TRACE_DROP_KIND, (int)s, &frame, buffer, read, &seen, read);
			continue;
		}
		else
		{
			port_heard(&sender, &seen);
			if (port_came_before(s, &frame))
			{
				port_net_trace_packet(PORT_NET_TRACE_DROP_AGAIN, (int)s, &frame, buffer, read, &seen, read);
				continue;
			}
		}
		if (!from)
			return read;
		int size = port_address_out(&plain, from, *from_length);
		if (!size)
			return port_net_fail(PORT_NET_ERROR_OTHER);
		*from_length = size;
		return read;
	}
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

namespace
{

/* the milliseconds a wait may take: -1 for no limit, or the time limit
   rounded up; -2 for a limit that is not one */
int port_milliseconds(long seconds, long microseconds)
{
	if (seconds < 0 || microseconds < 0)
		return -2;
	if (seconds > 2000000)
		return 2000000000;
	return (int)(seconds * 1000 + (microseconds + 999) / 1000);
}

const BYTE port_set_bits[3] = { PORT_NET_READ, PORT_NET_WRITE, PORT_NET_ERROR };

}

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

/* ---- keys ---------------------------------------------------------------
   transport_security_create_key 0x7a8a0 creates a key for a session it
   hosts (not testing the result, so a failure clears both) and sets the
   identifier's top four bits itself; transport_security_register_key
   0x7a920 registers it, or a peer's, and keeps it only on 0;
   online_result_register 0xb3a70 does the same. No caller reads
   XNetUnregisterKey's result. The three go to the online service trace
   (online_host.h, PORT_ONLINE_TRACE): a key created is a session this
   copy hosts, so a run through the menus tells a game made from a game
   joined. */

namespace
{
unsigned long port_keys_created;
unsigned long port_keys_registered;
unsigned long port_keys_unregistered;
unsigned long port_peer_addresses;
}

int __stdcall XNetCreateKey(XNKID *kid, XNKEY *key)
{
	port_net_trace("XNetCreateKey", __builtin_frame_address(0), ++port_keys_created);
	if (!kid || !key)
		return 1;
	if (port_net_random(kid, sizeof(*kid)) == 0 && port_net_random(key, sizeof(*key)) == 0)
		return 0;
	memset(kid, 0, sizeof(*kid));
	memset(key, 0, sizeof(*key));
	return 1;
}

int __stdcall XNetRegisterKey(const XNKID *kid, const XNKEY *key)
{
	port_net_trace("XNetRegisterKey", __builtin_frame_address(0), ++port_keys_registered);
	if (!kid || !key)
		return 1;
	port_key *entry = port_find_key(kid);
	if (entry)
	{
		entry->uses++;
		return 0;
	}
	int used = 0;
	for (int i = 0; i < port_key_room; i++)
	{
		if (port_keys[i].uses)
			used++;
		else if (!entry)
			entry = &port_keys[i];
	}
	if (!entry || used >= port_key_capacity)
		return 1;                      /* all 8 in use */
	entry->uses = 1;
	entry->kid = *kid;
	port_net_keep(1);
	return 0;
}

/* the last release of a key also drops the associations used under no other */
int __stdcall XNetUnregisterKey(const XNKID *kid)
{
	port_net_trace("XNetUnregisterKey", __builtin_frame_address(0), ++port_keys_unregistered);
	port_key *entry = kid ? port_find_key(kid) : NULL;
	if (!entry)
		return 1;
	if (--entry->uses == 0)
	{
		port_forget_key(entry);
		memset(entry, 0, sizeof(*entry));
		port_net_keep(port_key_in_use());
	}
	return 0;
}

/* ---- connections --------------------------------------------------------
   transport_security_connect 0x7acc0 asks for a connection to a peer's secure address
   and goes on only on 0; network_observer_channel_forget_address 0x784a0
   makes the same call when it forgets an address and ignores the result.
   The port's associations need nothing set up: a peer's secure address is
   connected as long as its association is there, and so is 127.0.0.1, the
   machine itself. Any other address cannot be connected, and its status
   is 0 (network_observer_answer_connect_request 0x785d0 lets a request through only on 2). */

namespace
{
bool port_connectable(IN_ADDR address)
{
	return address.s_addr == port_loopback() || port_find_secure(address.s_addr) != NULL;
}
}

int __stdcall XNetConnect(IN_ADDR address)
{
	port_association *entry = port_find_secure(address.s_addr);
	if (entry)
	{
		entry->asked = true;
		entry->used_time = port_net_milliseconds();
	}
	return port_connectable(address) ? 0 : 1;
}

DWORD __stdcall XNetGetConnectStatus(IN_ADDR address)
{
	return port_connectable(address) ? port_connected : port_not_connected;
}

/* ---- quality-of-service probes ------------------------------------------
   The callers (network_qos.cpp, and the users named in xtl_net.h):
   - network_session_set_key 0x5fb00 starts listening under a session's key
     (flag 1) and network_session_release_key 0x5fb60 stops (0x10), reading
     neither result. session_listing_update_probe_reply 0x731d0 starts (1, and goes on only on
     0), then hands over the data to answer with (5: up to 0x3fc bytes, its
     buffer, which is also transport_start_network_libraries's cfgQosDataLimitDiv4 of 0xff
     times 4) and the rate (9), so 4 marks the data and 8 the rate.
   - qos_lookup 0x7b4c0 probes up to 64 machines (console address, key
     identifier, key): 8 probes each for a channel's machine
     (network_observer_channel_probe 0x77480), none for a session's data
     (session_state_joining_update_lookup 0x6f4b0); it keeps the result only on 0. The game then
     reads the result itself, with no call: the count still pending
     (qos_is_complete 0x7b6c0), then each target's flags, probe counts,
     round trips, rates and data (qos_target_status 0x7b720,
     qos_target_result 0x7b7b0). It never waits for one without a limit of
     its own except session_state_joining_update_lookup, which waits for the pending count to
     reach 0, so every target must complete. qos_release 0x7b650 releases
     a result and forgets it on 0.
   Natively the port answers probes itself: one host socket per process,
   on the game port 1002 (one the game does not use) plus the base, both
   sends the probes and answers them, with the port's header (kinds
   QOS_PROBE and QOS_REPLY; the key identifier says whose listener is
   asked). A machine answers a probe when it listens under that key, with
   the data and rate it was given. All of it happens whenever the game
   polls the link (transport_update 0x8d7e0 does so every frame) or starts
   a probe.
   A lookup's probes to a target go out over port_qos_send_time
   milliseconds, not at once: sent together they would all meet the same
   moment of the network, and one short gap in it would lose them all.
   Each asks for the session's data until it has come. A lookup of no
   probes wants the data alone (the invitation fails without it, and a
   search drops the session): it asks every port_qos_ask_time milliseconds
   until the machine has answered with it, or that it has none. A target
   completes when every probe is answered, or port_qos_wait after the
   lookup, contacted or not, and its result is right as far as it goes
   before that: online_search_update 0xb3200 reads one at the first answer and
   again at the end. A probe's round trip is from its own sending to the
   frame its answer is read in, so it includes up to a frame at each end
   (the one user of the median, network_session_get_member_latency 0x64480, clamps it to 50 to 2000
   ms). The port measures no bandwidth: a result gives the
   lookup's own rate upstream and the rate the target set downstream (the
   game only shows them, parse_qos 0x22d85f). XNetQosServiceLookup, the
   online service's probe, reaches no one: its result is complete at once,
   with its one target not contacted (see the function). */

namespace
{

const unsigned port_qos_game_port = 1002;
const DWORD port_qos_data_room = 0xff * 4;     /* the most cfgQosDataLimitDiv4 can ask for */
DWORD port_qos_data_limit = 0xff * 4;          /* transport_start_network_libraries's 0xff, times 4 */
const unsigned port_qos_wait = 2000;           /* milliseconds a target has to answer */
const unsigned port_qos_send_time = 800;       /* over which a lookup's probes go out */
const unsigned port_qos_ask_time = 250;        /* from one question for the data alone to the next */
const DWORD port_qos_listen_data = 4;
const DWORD port_qos_listen_rate = 8;
const int port_qos_probe_room = 16;
const int port_qos_reads = 1024;               /* datagrams read in one look */
const int port_qos_target_room = 64;           /* qos_lookup's most */
const int port_qos_lookup_room = 32;           /* the game's handle pool (qos_attempts_initialize 0x7b3e0) */

struct port_listener
{
	bool used;
	XNKID kid;
	DWORD rate;
	DWORD size;
	BYTE data[port_qos_data_room];
};

port_listener port_listeners[port_key_room];

struct port_lookup
{
	DWORD id;
	XNQOS *qos;
	BYTE *data;                                /* count slots of limit bytes */
	DWORD limit;                               /* the data limit when it was made */
	int count;
	int sends;                                 /* the probes each target is to get */
	int sent;                                  /* and those whose time has come */
	unsigned gap;                              /* milliseconds from one to the next */
	bool data_only;                            /* no probes were asked for, only the data */
	DWORD rate;
	unsigned start;
	unsigned times[port_qos_probe_room];       /* the host's clock when each probe went out */
	XNADDR to[port_qos_target_room];
	XNKID kids[port_qos_target_room];          /* the key each target is asked under */
	bool done[port_qos_target_room];
	BYTE answered[port_qos_target_room][port_qos_probe_room];
	unsigned short trips[port_qos_target_room][port_qos_probe_room];
};

port_lookup *port_lookups[port_qos_lookup_room];
DWORD port_last_lookup;                    /* for a host without a random source */
int port_qos_socket = -1;
unsigned long port_service_probes;   /* XNetQosServiceLookup's calls, for the trace */

/* a probe: the lookup (4 bytes), the target, the probe, and whether it
   asks for the data; an answer has the first six again, then what it says
   of the data (a port_qos_data_*), the rate (4) and the data's size (2) */
const int port_probe_size = 8;
const int port_reply_size = 14;
const BYTE port_qos_data_none = 0;             /* the machine has none, or was not asked */
const BYTE port_qos_data_here = 1;             /* it follows */
const BYTE port_qos_data_later = 2;            /* not this time (port_qos_data_allowed) */

port_listener *port_find_listener(const XNKID *kid)
{
	for (int i = 0; i < port_key_room; i++)
		if (port_listeners[i].used && memcmp(&port_listeners[i].kid, kid, sizeof(*kid)) == 0)
			return &port_listeners[i];
	return NULL;
}

/* the QoS socket, opened when first needed; false when it cannot be */
bool port_qos_open(void)
{
	if (port_qos_socket >= 0)
		return true;
	unsigned base = 0;
	port_net_title(NULL, &base);
	port_net_address any;
	memset(&any, 0, sizeof(any));
	any.family = PORT_NET_FAMILY_IPV4;
	port_port_set(any.port, port_qos_game_port);
	if (!port_add_base(&any, base))
		return false;
	int s = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
	if (s < 0)
		return false;
	if (port_net_set_nonblocking(s, 1) == 0 && port_net_set_option(s, PORT_NET_OPTION_BROADCAST, 1) == 0)
	{
		if (port_net_bind(s, &any) == 0)
		{
			port_qos_socket = s;
			return true;
		}
		port_net_report_bind(port_qos_game_port, &any);        /* the next probe or listen tries the port again */
	}
	port_net_close(s);
	return false;
}

/* An answer with the session's data is 18 times as long as the probe that
   asks for it, and a probe's sender can be made up, so somebody could have
   this machine flood another. A machine gets the data at most
   port_qos_data_most times in a row and then once in port_qos_data_time
   milliseconds, and all machines together port_qos_all_most and one in
   port_qos_all_time; an answer past that says "later". */
const unsigned port_qos_data_most = 16;
const unsigned port_qos_data_time = 100;
const unsigned port_qos_all_most = 256;
const unsigned port_qos_all_time = 4;
const int port_qos_asker_room = 32;

struct port_asker
{
	unsigned char address[4];
	unsigned time;                             /* the host's clock when it asked last */
	port_allowance data;
};

port_asker port_askers[port_qos_asker_room];
port_allowance port_qos_all;

bool port_qos_data_allowed(const port_net_address *from)
{
	unsigned now = port_net_milliseconds();
	port_asker *asker = &port_askers[0];
	for (int i = 0; i < port_qos_asker_room; i++)
	{
		if (memcmp(port_askers[i].address, from->address, 4) == 0)
		{
			asker = &port_askers[i];
			break;
		}
		if (now - port_askers[i].time > now - asker->time)
			asker = &port_askers[i];
	}
	if (memcmp(asker->address, from->address, 4) != 0)
	{
		memset(asker, 0, sizeof(*asker));
		memcpy(asker->address, from->address, 4);
	}
	asker->time = now;
	return port_allowed(&asker->data, port_qos_data_most, port_qos_data_time) &&
		port_allowed(&port_qos_all, port_qos_all_most, port_qos_all_time);
}

/* answers a probe when this machine listens under its key */
void port_qos_answer(const port_net_frame *probe, const BYTE *body, const port_net_address *from)
{
	XNKID kid;
	memcpy(&kid, probe->kid, sizeof(kid));
	port_listener *listener = port_find_listener(&kid);
	if (!listener)
		return;
	static BYTE reply[port_reply_size + port_qos_data_room];
	BYTE data = port_qos_data_none;
	if (body[6] && listener->size > 0)
		data = port_qos_data_allowed(from) ? port_qos_data_here : port_qos_data_later;
	memcpy(reply, body, 6);
	reply[6] = data;
	reply[7] = 0;
	port_put32(reply + 8, listener->rate);
	DWORD size = data == port_qos_data_here ? listener->size : 0;
	reply[12] = (BYTE)size;
	reply[13] = (BYTE)(size >> 8);
	memmove(reply + port_reply_size, listener->data, size);
	port_net_frame frame;
	XNADDR sender;
	memcpy(&sender, probe->sender, sizeof(sender));
	port_frame_start(&frame, PORT_NET_FRAME_QOS_REPLY, &kid, &sender);
	port_net_send_frame(port_qos_socket, &frame, reply, port_reply_size + (int)size, from);
}

port_lookup *port_find_lookup(DWORD id)
{
	for (int i = 0; i < port_qos_lookup_room; i++)
		if (port_lookups[i] && port_lookups[i]->id == id)
			return port_lookups[i];
	return NULL;
}

/* A lookup's id, which its probes carry and the answers bring back: random,
   so only a machine that was asked can answer. (A count from 1 could be
   guessed by anyone, who could then answer for a session's host.) */
DWORD port_new_lookup_id(void)
{
	DWORD id;
	do
	{
		if (port_net_random(&id, sizeof(id)))
			id = ++port_last_lookup;
	}
	while (!id || port_find_lookup(id));
	return id;
}

/* a target's round trips so far: the shortest and the middle one */
void port_qos_measure(port_lookup *lookup, int target)
{
	XNQOSINFO *info = &lookup->qos->axnqosinfo[target];
	unsigned short trips[port_qos_probe_room];
	int count = 0;
	for (int probe = 0; probe < lookup->sent; probe++)
		if (lookup->answered[target][probe])
			trips[count++] = lookup->trips[target][probe];
	for (int i = 1; i < count; i++)
		for (int j = i; j > 0 && trips[j - 1] > trips[j]; j--)
		{
			unsigned short swap = trips[j];
			trips[j] = trips[j - 1];
			trips[j - 1] = swap;
		}
	if (count)
	{
		info->wRttMinInMsecs = trips[0];
		info->wRttMedInMsecs = trips[(count - 1) / 2];
	}
}

/* a target is done: one fewer pending */
void port_qos_finish(port_lookup *lookup, int target)
{
	XNQOSINFO *info = &lookup->qos->axnqosinfo[target];
	info->bFlags = (BYTE)((info->bFlags & ~XNET_XNQOSINFO_PARTIAL_COMPLETE) | XNET_XNQOSINFO_COMPLETE);
	lookup->done[target] = true;
	lookup->qos->cxnqosPending--;
}

/* an answer counts only under the key its target was asked under */
void port_qos_record(const port_net_frame *frame, const BYTE *body, int size, unsigned now)
{
	port_lookup *lookup = port_find_lookup(port_get32(body));
	int target = body[4], probe = body[5];
	if (!lookup || target >= lookup->count || probe >= lookup->sent || lookup->done[target] ||
		lookup->answered[target][probe] || memcmp(&lookup->kids[target], frame->kid, sizeof(XNKID)) != 0)
		return;
	XNQOSINFO *info = &lookup->qos->axnqosinfo[target];
	unsigned trip = now - lookup->times[probe];
	lookup->answered[target][probe] = 1;
	lookup->trips[target][probe] = (unsigned short)(trip > 0xffff ? 0xffff : trip);
	info->cProbesRecv++;
	info->bFlags |= XNET_XNQOSINFO_TARGET_CONTACTED | XNET_XNQOSINFO_PARTIAL_COMPLETE;
	port_qos_measure(lookup, target);
	DWORD rate = port_get32(body + 8);
	info->dwDnBitsPerSec = rate ? rate : lookup->rate;
	DWORD data_size = body[12] | (body[13] << 8);
	if (body[6] == port_qos_data_here && data_size <= lookup->limit && (int)(port_reply_size + data_size) <= size &&
		!(info->bFlags & XNET_XNQOSINFO_DATA_RECEIVED))
	{
		BYTE *slot = lookup->data + (DWORD)target * lookup->limit;
		memmove(slot, body + port_reply_size, data_size);
		info->pbData = slot;
		info->cbData = (WORD)data_size;
		info->bFlags |= XNET_XNQOSINFO_DATA_RECEIVED;
	}
	if (lookup->data_only && body[6] != port_qos_data_later)
		port_qos_finish(lookup, target);
}

/* sends a lookup's next probe to every target when its time has come. The
   probes keep their distance when a frame took long: two at once would
   measure the same moment. A target the host cannot send the first probe
   to is done at once, so a lookup without a network does not wait; a later
   one that cannot go out is a lost one */
void port_qos_send(port_lookup *lookup)
{
	unsigned now = port_net_milliseconds();
	if (lookup->sent == lookup->sends || (lookup->sent && now - lookup->times[lookup->sent - 1] < lookup->gap))
		return;
	int probe = lookup->sent++;
	lookup->times[probe] = now;
	for (int target = 0; target < lookup->count; target++)
	{
		if (lookup->done[target])
			continue;
		XNQOSINFO *info = &lookup->qos->axnqosinfo[target];
		BYTE body[port_probe_size];
		port_net_frame frame;
		port_put32(body, lookup->id);
		body[4] = (BYTE)target;
		body[5] = (BYTE)probe;
		body[6] = !(info->bFlags & XNET_XNQOSINFO_DATA_RECEIVED);
		body[7] = 0;
		port_net_address ways[port_way_room];
		int count = port_ways(&lookup->to[target], port_qos_game_port, ways);
		port_frame_start(&frame, PORT_NET_FRAME_QOS_PROBE, &lookup->kids[target], &lookup->to[target]);
		if (port_send_ways(port_qos_socket, &frame, (const char *)body, sizeof(body), ways, count) >= 0)
			info->cProbesXmit++;
		else if (!probe)
			port_qos_finish(lookup, target);
	}
}

/* ---- "a copy is here" ----
   The game says nothing on its own while its session waits for others: it
   answers a search, and a search is a broadcast on the port base of the
   copy that asks. So a session on a second copy of one PC would not be
   found by any other PC, nor one behind a router that hands no broadcast
   on to it. A copy with a session, or with a base that is not the default
   one, therefore sends a hello to everybody every port_hello_time (one
   byte after the header): whoever reads it knows where that copy is, and
   sends its searches there too. A hello is answered once, by one to its
   sender alone, so that both know each other. A copy in the menus or in a
   campaign on the default base sends none. */
const unsigned port_hello_time = 5000;            /* milliseconds */
const BYTE port_hello_asks = 0, port_hello_answers = 1;
unsigned port_hello_sent;                         /* the host's clock at the last; 0: none yet */
port_allowance port_hello_answered;

void port_hello(void)
{
	static port_net_address ways[port_everybody_room];
	unsigned now = port_net_milliseconds(), base = 0;
	if (port_net_title(NULL, &base) || (port_hello_sent && now - port_hello_sent < port_hello_time) ||
		!(port_key_in_use() || (port_net_base_chosen() && base != PORT_NET_PORT_BASE_DEFAULT)) || !port_qos_open())
		return;
	port_net_frame frame;
	port_frame_start(&frame, PORT_NET_FRAME_HELLO, NULL, NULL);
	port_send_ways(port_qos_socket, &frame, (const char *)&port_hello_asks, 1, ways, port_everybody(port_qos_game_port, ways));
	port_hello_sent = now | 1;
}

void port_hello_heard(const port_net_frame *frame, const BYTE *body, int size, const port_net_address *from)
{
	XNADDR sender;
	memcpy(&sender, frame->sender, sizeof(sender));
	if (!port_heard(&sender, from) || size < 1 || body[0] != port_hello_asks ||
		!port_allowed(&port_hello_answered, port_broadcast_most, port_broadcast_time))
		return;
	port_net_frame answer;
	port_frame_start(&answer, PORT_NET_FRAME_HELLO, NULL, &sender);
	port_net_send_frame(port_qos_socket, &answer, &port_hello_answers, 1, from);
}

/* reads every waiting probe and answer, completes the targets whose
   probes are all answered or whose time is up, and sends the probes that
   are due; the calling thread's last socket error is left as it was. At
   most port_qos_reads datagrams in one call, more than any lookup has
   answers (64 targets, 8 probes each), and no more once port_read_time
   milliseconds went by: the rest wait for the next, so a flood of probes
   cannot hold the frame */
void port_qos_pump(void)
{
	if (port_qos_socket < 0)
		return;
	int reason = port_net_last_reason(), detail = port_net_last_detail();
	unsigned now = port_net_milliseconds();
	static BYTE body[port_reply_size + port_qos_data_room];
	for (int reads = 0; reads < port_qos_reads; reads++)
	{
		if (reads >= (int)port_read_least && port_net_milliseconds() - now >= port_read_time)
			break;
		port_net_frame frame;
		port_net_address from;
		int read = port_net_receive_frame(port_qos_socket, &frame, body, sizeof(body), &from);
		if (read < 0)
			break;
		if (!port_frame_ours(&frame, &from) || port_frame_for_another(&frame) ||
			port_came_before(port_qos_socket, &frame))
			continue;
		if (frame.kind == PORT_NET_FRAME_HELLO)
			port_hello_heard(&frame, body, read, &from);
		else if (frame.kind == PORT_NET_FRAME_QOS_PROBE && read >= port_probe_size)
			port_qos_answer(&frame, body, &from);
		else if (frame.kind == PORT_NET_FRAME_QOS_REPLY && read >= port_reply_size)
			port_qos_record(&frame, body, read, now);
	}
	for (int i = 0; i < port_qos_lookup_room; i++)
	{
		port_lookup *lookup = port_lookups[i];
		if (!lookup)
			continue;
		for (int target = 0; target < lookup->count; target++)
		{
			if (lookup->done[target])
				continue;
			const XNQOSINFO *info = &lookup->qos->axnqosinfo[target];
			if ((lookup->sent == lookup->sends && info->cProbesRecv >= info->cProbesXmit) || now - lookup->start >= port_qos_wait)
				port_qos_finish(lookup, target);
		}
		port_qos_send(lookup);
	}
	port_net_set_last(reason, detail);
}

/* every pending target completes now, uncontacted if unanswered */
void port_qos_finish_all(void)
{
	for (int i = 0; i < port_qos_lookup_room; i++)
		if (port_lookups[i])
			for (int target = 0; target < port_lookups[i]->count; target++)
				if (!port_lookups[i]->done[target])
					port_qos_finish(port_lookups[i], target);
}

}

int __stdcall XNetQosListen(const XNKID *kid, const BYTE *data, DWORD size, DWORD bits_per_second, DWORD flags)
{
	if (!kid)
		return 1;
	port_listener *listener = port_find_listener(kid);
	if (flags & XNET_QOS_LISTEN_RELEASE)
	{
		if (!listener)
			return 1;
		memset(listener, 0, sizeof(*listener));
		return 0;
	}
	if ((flags & port_qos_listen_data) && (size > port_qos_data_limit || (size && !data)))
		return 1;
	if (!listener && (flags & XNET_QOS_LISTEN_ENABLE))
	{
		if (!port_qos_open())
			return 1;
		for (int i = 0; i < port_key_room && !listener; i++)
			if (!port_listeners[i].used)
				listener = &port_listeners[i];
		if (!listener)
			return 1;
		listener->used = true;
		listener->kid = *kid;
	}
	if (!listener)
		return 1;
	if (flags & port_qos_listen_data)
	{
		if (size)
			memmove(listener->data, data, size);
		listener->size = size;
	}
	if (flags & port_qos_listen_rate)
		listener->rate = bits_per_second;
	port_qos_pump();
	return 0;
}

int __stdcall XNetQosLookup(DWORD count, const XNADDR **addresses, const XNKID **kids, const XNKEY **keys,
	DWORD zero4, DWORD zero5, DWORD zero6, DWORD probes, DWORD bits_per_second, DWORD zero9,
	DWORD zero10, XNQOS **result)
{
	(void)keys; (void)zero4; (void)zero5; (void)zero6; (void)zero9; (void)zero10;
	if (result)
		*result = NULL;
	if (!result || !count || count > (DWORD)port_qos_target_room || !addresses || !kids || !port_qos_open())
		return 1;
	int slot = 0;
	while (slot < port_qos_lookup_room && port_lookups[slot])
		slot++;
	if (slot == port_qos_lookup_room)
		return 1;
	port_lookup *lookup = (port_lookup *)calloc(1, sizeof(port_lookup));
	XNQOS *qos = (XNQOS *)calloc(1, sizeof(XNQOS) + (count - 1) * sizeof(XNQOSINFO) + count * port_qos_data_limit);
	if (!lookup || !qos)
	{
		free(lookup);
		free(qos);
		return 1;
	}
	lookup->id = port_new_lookup_id();
	lookup->qos = qos;
	lookup->data = (BYTE *)&qos->axnqosinfo[count];
	lookup->limit = port_qos_data_limit;
	lookup->count = (int)count;
	lookup->data_only = probes == 0;
	lookup->sends = lookup->data_only ? (int)(port_qos_wait / port_qos_ask_time) :
		probes > (DWORD)port_qos_probe_room ? port_qos_probe_room : (int)probes;
	lookup->gap = lookup->data_only ? port_qos_ask_time : port_qos_send_time / (unsigned)lookup->sends;
	lookup->rate = bits_per_second;
	lookup->start = port_net_milliseconds();
	qos->cxnqos = count;
	qos->cxnqosPending = count;
	port_lookups[slot] = lookup;
	XNADDR own;
	bool have_own = port_own_address(&own, NULL);
	for (int target = 0; target < lookup->count; target++)
	{
		XNQOSINFO *info = &qos->axnqosinfo[target];
		info->dwUpBitsPerSec = bits_per_second;
		const XNADDR *address = addresses[target];
		bool sendable = address && kids[target] && port_is_machine(address) &&
			port_qos_game_port + port_address_base(address) <= 0xffff;
		if (sendable)
		{
			lookup->kids[target] = *kids[target];
			lookup->to[target] = *address;
			if (have_own && memcmp(address, &own, sizeof(own)) == 0)
			{
				/* this machine itself, over the loopback interface alone */
				DWORD loopback = port_loopback();
				memcpy(&lookup->to[target], &loopback, 4);
				memset((BYTE *)&lookup->to[target] + port_address_others, 0, PORT_NET_OTHERS * 4);
			}
		}
		else
			port_qos_finish(lookup, target);
	}
	*result = qos;
	port_qos_pump();
	return 0;
}

/* The online service's probe. qos_service_lookup 0x7b5e0 is its one
   caller, and online_logon_update_qos_probe 0x2bb04e is that one's: while a Live
   sign-in task's status is 1 (connected) and the game's handle (g_online_logon_qos_probe)
   is NONE, it starts the probe, and it reports the task as still running
   until the probe has no target pending (qos_is_complete 0x7b6c0). The
   port has no online service, so nothing can answer the probe. A failed
   call would leave the handle at NONE, and online_logon_update_qos_probe would start
   the probe again the next frame, every frame: nothing in the game counts
   the tries or limits their time, so the sign-in screen would wait for
   good. So the port answers the way a probe that
   reached no one ends: a result for one target, complete and not
   contacted, nothing pending. The game then counts the probe as done,
   finds no measurement in it (qos_target_result 0x7b7b0 needs the
   contacted flag, so online_logon_finish_qos_probe 0x2bb0e9 passes nothing on and asks
   for no NAT type) and releases it (XNetQosRelease below); the sign-in
   task's own status and users decide the rest (player_slot_on_logon_update
   0x24b869). One call a sign-in. No sign-in in the port reaches status 1
   today (the sign-in task below ends in status 4; offline none starts),
   so the game does not call this yet; online_native_test.cpp checks the
   answer, and a build with a made-up sign-in that reaches status 1 showed
   the game going on with it.
   Without a free result slot the call fails (1), as XNetQosLookup's
   does. */
int __stdcall XNetQosServiceLookup(DWORD zero0, DWORD zero1, XNQOS **result)
{
	(void)zero0; (void)zero1;
	port_net_trace("XNetQosServiceLookup", __builtin_frame_address(0), ++port_service_probes);
	if (!result)
		return 1;
	*result = NULL;
	int slot = 0;
	while (slot < port_qos_lookup_room && port_lookups[slot])
		slot++;
	if (slot == port_qos_lookup_room)
		return 1;
	port_lookup *lookup = (port_lookup *)calloc(1, sizeof(port_lookup));
	XNQOS *qos = (XNQOS *)calloc(1, sizeof(XNQOS));
	if (!lookup || !qos)
	{
		free(lookup);
		free(qos);
		return 1;
	}
	lookup->id = port_new_lookup_id();
	lookup->qos = qos;
	lookup->count = 1;
	lookup->start = port_net_milliseconds();
	lookup->done[0] = true;                         /* no probe goes out, and none is waited for */
	qos->cxnqos = 1;
	qos->cxnqosPending = 0;
	qos->axnqosinfo[0].bFlags = XNET_XNQOSINFO_COMPLETE;
	port_lookups[slot] = lookup;
	*result = qos;
	return 0;
}

/* frees a result; 1 for one the port did not hand out */
int __stdcall XNetQosRelease(XNQOS *qos)
{
	for (int i = 0; i < port_qos_lookup_room; i++)
	{
		if (port_lookups[i] && port_lookups[i]->qos == qos)
		{
			free(port_lookups[i]->qos);
			free(port_lookups[i]);
			port_lookups[i] = NULL;
			return 0;
		}
	}
	return 1;
}

/* ---- start-up and the link ----------------------------------------------
   The callers (transport.cpp):
   - transport_update 0x8d7e0 (and transport_layer_create 0x8d690 at start-up)
     polls XNetGetEthernetLinkStatus every frame and tests only bit 0
     (XNET_ETHERNET_LINK_ACTIVE). When it comes on, transport_start_network_libraries 0x8d840
     calls XNetStartup with its parameters (12 bytes), WSAStartup(2.0) and
     XOnlineStartup with a zeroed dword, in that order, and starts the
     transport only when all three return 0; it cleans up what started
     when one fails. When the bit goes off, transport_shutdown 0x8d970
     releases the game's keys and calls XOnlineCleanup, WSACleanup and
     XNetCleanup; no caller reads their results.
   Natively the link is up whenever the port has a host address (its
   settings, online_host.h) and the game's ports are not taken
   (port_is_taken): with no address (no running interface, or
   PORT_ONLINE_ADDRESS=off) it is down, and the game stays offline as the
   stand-ins leave it. XNetStartup takes the two counts the port keeps
   (cfgKeyRegMax keys and cfgSecRegMax associations; 0 keeps the game's 8
   and 40) and the QoS data limit (cfgQosDataLimitDiv4, times 4), reads
   the settings again and returns 0. XNetCleanup drops every key and
   association. */

namespace
{
bool port_transport_on;                    /* between XNetStartup and XNetCleanup */
}

int __stdcall XNetStartup(const XNetStartupParams *parameters)
{
	port_transport_on = true;
	port_key_capacity = port_key_default;
	port_association_capacity = port_association_default;
	port_qos_data_limit = port_qos_data_room;
	if (parameters)
	{
		if (parameters->cfgQosDataLimitDiv4)
			port_qos_data_limit = parameters->cfgQosDataLimitDiv4 * 4u;
		if (parameters->cfgKeyRegMax)
			port_key_capacity = parameters->cfgKeyRegMax < port_key_room ? parameters->cfgKeyRegMax : port_key_room;
		if (parameters->cfgSecRegMax)
			port_association_capacity = parameters->cfgSecRegMax < port_association_room ?
				parameters->cfgSecRegMax : port_association_room;
	}
	port_taken.family = 0;                 /* the game asks for its ports afresh, with the settings read again */
	port_net_reload();
	port_hello_sent = 0;
	port_qos_open();                       /* what other copies say is heard from now on */
	return 0;
}

/* XNetCleanup also completes every QoS result still pending (the game has
   released them all by then, qos_attempts_release_all 0x7b430) and closes the QoS
   socket */
int __stdcall XNetCleanup(void)
{
	port_transport_on = false;
	memset(port_keys, 0, sizeof(port_keys));
	port_net_keep(0);
	memset(port_associations, 0, sizeof(port_associations));
	memset(port_partings, 0, sizeof(port_partings));
	memset(port_listeners, 0, sizeof(port_listeners));
	memset(port_neighbours, 0, sizeof(port_neighbours));
	port_qos_finish_all();
	if (port_qos_socket >= 0)
		port_net_close(port_qos_socket);
	port_qos_socket = -1;
	return 0;
}

/* polled every frame: it also reads the QoS probes, answers and hellos
   waiting, and sends this copy's hello */
DWORD __stdcall XNetGetEthernetLinkStatus(void)
{
	port_look_count = 0;                   /* a new frame: every socket is read again */
	if (port_transport_on)
		port_hello();
	port_qos_pump();
	return port_net_title(NULL, NULL) == 0 && !port_is_taken() ? XNET_ETHERNET_LINK_ACTIVE : 0;
}

/* The online service's start-up and clean-up (xonline.h): the service has
   nothing to start natively, so XOnlineStartup returns S_OK and
   transport_start_network_libraries can start the transport. Every call past it still
   answers offline (online_offline.cpp): sign-in fails, and the game frees
   the sign-in task (online_logon_add_user 0x6c8b0). Both go to the online
   service trace (online_host.h, PORT_ONLINE_TRACE) as the stand-ins'
   recorded calls do. */
namespace
{
unsigned long port_online_startups;
unsigned long port_online_cleanups;
}

HRESULT __stdcall XOnlineStartup(const XONLINE_STARTUP_PARAMS *parameters)
{
	(void)parameters;
	port_net_trace("XOnlineStartup", __builtin_frame_address(0), ++port_online_startups);
	return S_OK;
}

HRESULT __stdcall XOnlineCleanup(void)
{
	port_net_trace("XOnlineCleanup", __builtin_frame_address(0), ++port_online_cleanups);
	return S_OK;
}

/* ---- accounts and sign-in -----------------------------------
   The machine's accounts are the port's setting (PORT_ONLINE_ACCOUNTS,
   online_host.h); without it there are none and every answer here is the
   offline one (online_offline.cpp's, which leaves these five out with the
   switch on). There is no service behind them: a sign-in with one of the
   accounts starts a task that ends as an attempt to reach a service that
   does not answer ends, and nobody is ever signed in.
   - XOnlineGetUsers (online_get_users 0x6c800, from the gamertag select
     screen 0x24ae45 and online_find_automatic_signin_user 0x24ab0c, each with an array of 16
     users): S_OK and the accounts, each a user record with its gamertag at
     +0xc, an id that is not 0 (xuid_valid, src/player_slot_sign_in.cpp: the
     slot profile signs in to the service only with one), no guest number
     and no options (no pass code: online_user_requires_passcode 0x6c830)
     and S_OK at +0x6c. The id is the gamertag's own hash, so an account
     keeps its id from run to run. With no accounts: S_OK and 0.
   - XOnlineLogon (online_logon_add_user 0x6c8b0, from the slot profile's
     sign_in_live 0x24b824, with four users, the signing-in one at its
     controller's place): when one of the four is an account of this
     machine's (its id and gamertag), S_OK and a sign-in task, which
     online_logon_add_user keeps as g_online_logon_task_index (type 0) and the online task screen
     (online_task_screen_open 0x1487c3) waits for. Otherwise (no accounts, or a
     user the machine does not have) the offline answer: a failure and no
     task, so sign_in_live runs sign_in_failed 0x24ba33 at once.
   - The task, each frame (online_tasks_update 0x6b4a0 -> online_task_update_by_type ->
     online_logon_task_update 0x6c2a0): XOnlineTaskContinue (online_task_continue
     0x6c670; its result is not read for a sign-in task), then
     XOnlineLogonTaskGetResults (online_task_get_logon_status 0x6cd50).
     For PORT_LOGON_ATTEMPT_MS after XOnlineLogon the task runs: both give
     XONLINETASK_S_RUNNING (0, which online_task_get_logon_status maps to
     status 0: still going, and the screen keeps waiting). The first
     XOnlineTaskContinue after that ends it with
     XONLINE_E_LOGON_CANNOT_ACCESS_SERVICE, which both then give: status 4.
     online_logon_task_update marks the task finished and failed with that status
     (online_task_logon_failed), the screen's wait ends
     (online_logon_update_qos_probe 0x2bb04e: not status 1, so no service lookup), and
     its callback player_slot_on_logon_update 0x24b869 runs sign_in_failed: the profile
     stays off the service. A status of 1 (connected) is never given, so
     the service lookup, XOnlineGetLogonUsers' users and everything behind
     online_logon_connected() stay as they are offline.
   - XOnlineTaskClose (online_task_close 0x6b640, as the game frees the task
     slot): frees the sign-in task. Any other handle (none ever starts)
     gets S_OK and XOnlineTaskContinue's offline failure. */

/* the online service record and trace (online_offline.cpp), so these calls
   show in both as the stand-ins' do */
extern "C" void __cdecl port_online_note_call(const void *function, const char *name, const void *frame);
#define PORT_NATIVE_CALLED(function) \
	port_online_note_call((const void *)&function, #function, __builtin_frame_address(0))

/* a sign-in task (XONLINETASK_HANDLE points at one) */
struct port_xonlinetask
{
	bool used;
	bool ended;
	unsigned started;          /* port_net_milliseconds at XOnlineLogon */
	HRESULT result;            /* once ended */
};

namespace
{
/* long enough for the online task screen to show the attempt */
const unsigned PORT_LOGON_ATTEMPT_MS = 1000;
const int port_logon_task_room = 4;
port_xonlinetask port_logon_tasks[port_logon_task_room];

port_xonlinetask *port_logon_task(XONLINETASK_HANDLE task)
{
	for (int i = 0; i < port_logon_task_room; i++)
		if (task == &port_logon_tasks[i] && port_logon_tasks[i].used)
			return &port_logon_tasks[i];
	return NULL;
}

/* FNV-1a over the gamertag; never 0 */
ULONGLONG port_account_id(const char *name)
{
	ULONGLONG hash = 0xcbf29ce484222325ull;
	for (; *name; name++)
		hash = (hash ^ (unsigned char)*name) * 0x100000001b3ull;
	return hash ? hash : 1;
}

/* the index-th account's user record; false when there are not that many */
bool port_account_user(int index, XONLINE_USER *user)
{
	char name[PORT_ONLINE_GAMERTAG_ROOM];
	memset(name, 0, sizeof(name));
	if (!port_online_account(index, name))
		return false;
	memset(user, 0, sizeof(*user));
	user->xuid.qwUserID = port_account_id(name);
	user->xuid.dwUserFlags = 0;
	memcpy(user->szGamertag, name, sizeof(user->szGamertag));
	user->dwUserOptions = 0;
	user->hr = S_OK;
	return true;
}

/* whether the user is one of this machine's accounts */
bool port_is_account(const XONLINE_USER *user)
{
	XONLINE_USER account;
	if (!user->xuid.qwUserID)
		return false;
	for (int i = 0; port_account_user(i, &account); i++)
		if (account.xuid.qwUserID == user->xuid.qwUserID &&
			strncmp(account.szGamertag, user->szGamertag, XONLINE_GAMERTAG_SIZE) == 0)
			return true;
	return false;
}
}

HRESULT __stdcall XOnlineGetUsers(XONLINE_USER *users, DWORD *count)
{
	PORT_NATIVE_CALLED(XOnlineGetUsers);
	DWORD found = 0;
	XONLINE_USER user;
	while (found < PORT_ONLINE_ACCOUNTS_MAX && port_account_user((int)found, &user))
	{
		if (users)
			memcpy(&users[found], &user, sizeof(user));   /* a constant size: no library call */
		found++;
	}
	if (count)
		*count = found;
	return S_OK;
}

HRESULT __stdcall XOnlineLogon(const XONLINE_USER *users, const DWORD *services, DWORD service_count, HANDLE event, PXONLINETASK_HANDLE task)
{
	PORT_NATIVE_CALLED(XOnlineLogon);
	(void)services; (void)service_count; (void)event;
	if (task)
		*task = NULL;
	bool known = false;
	for (int i = 0; users && i < XONLINE_MAX_LOGON_USERS; i++)
		known = known || port_is_account(&users[i]);
	if (!known || !task)
		return E_FAIL;
	for (int i = 0; i < port_logon_task_room; i++)
	{
		port_xonlinetask *entry = &port_logon_tasks[i];
		if (!entry->used)
		{
			entry->used = true;
			entry->ended = false;
			entry->started = port_net_milliseconds();
			entry->result = XONLINETASK_S_RUNNING;
			*task = entry;
			return S_OK;
		}
	}
	return E_FAIL;
}

HRESULT __stdcall XOnlineTaskContinue(XONLINETASK_HANDLE task)
{
	PORT_NATIVE_CALLED(XOnlineTaskContinue);
	port_xonlinetask *entry = port_logon_task(task);
	if (!entry)
		return E_FAIL;
	if (!entry->ended && port_net_milliseconds() - entry->started >= PORT_LOGON_ATTEMPT_MS)
	{
		entry->ended = true;
		entry->result = XONLINE_E_LOGON_CANNOT_ACCESS_SERVICE;
	}
	return entry->result;
}

HRESULT __stdcall XOnlineLogonTaskGetResults(XONLINETASK_HANDLE task)
{
	PORT_NATIVE_CALLED(XOnlineLogonTaskGetResults);
	port_xonlinetask *entry = port_logon_task(task);
	return entry ? entry->result : E_FAIL;
}

HRESULT __stdcall XOnlineTaskClose(XONLINETASK_HANDLE task)
{
	PORT_NATIVE_CALLED(XOnlineTaskClose);
	port_xonlinetask *entry = port_logon_task(task);
	if (entry)
		memset(entry, 0, sizeof(*entry));
	return S_OK;
}

/* ---- addresses ----------------------------------------------------------
   - transport_title_address_update 0x7a9b0 asks for the title address until it gets one
     (0 is "pending", 1 "none"), keeps it whole (g_transport_and_bandwidth_globals.title_xnet_address) and, when the
     result has any of the bits 0x1c, keeps its host address byte-swapped
     as the transport's own address; transport_store_hardware_address 0x7ae70 keeps abEnet.
     The port's title address is its own console address (port_own_address)
     with XNET_GET_XNADDR_STATIC (0x1c, the union the game tests), or none.
   - transport_security_get_address 0x7adf0 turns a peer's console address
     and a registered key into the address it sends to, and network_session_join
     0x59e50 takes 127.0.0.1 from it as its own session: the machine's own
     console address gives 127.0.0.1, any other gives the peer's secure
     address (its association, made if there is none, now under this key).
     It fails for a key not registered, an address that names no one
     machine (port_is_machine), and when there is no room for another peer.
   - transport_security_resolve_address 0x7ab60 turns a sender's secure address back into the
     console address and key identifier (then looks for that key in the
     game's registry, and compares the console address whole with the one
     the peer's channel holds): the association's. It fails, clearing
     both, for any address that is not a known secure one. */

DWORD __stdcall XNetGetTitleXnAddr(XNADDR *address)
{
	XNADDR own;
	bool found = port_own_address(&own, NULL);
	if (address)
		*address = own;
	return found ? XNET_GET_XNADDR_STATIC : XNET_GET_XNADDR_NONE;
}

int __stdcall XNetXnAddrToInAddr(const XNADDR *address, const XNKID *kid, IN_ADDR *result)
{
	if (result)
		result->s_addr = 0;
	const port_key *key = kid ? port_find_key(kid) : NULL;
	if (!address || !key || !result)
		return 1;
	XNADDR own;
	if (port_own_address(&own, NULL) && memcmp(&own, address, sizeof(own)) == 0)
	{
		result->s_addr = port_loopback();
		return 0;
	}
	if (!port_is_machine(address))
		return 1;
	/* only another console's address goes to the trace (a peer's, as a
	   joined game's host is) */
	port_net_trace("XNetXnAddrToInAddr", __builtin_frame_address(0), ++port_peer_addresses);
	port_association *entry = port_associate(address, key);
	if (!entry)
		return 1;
	entry->asked = true;
	result->s_addr = entry->secure;
	return 0;
}

int __stdcall XNetInAddrToXnAddr(IN_ADDR address, XNADDR *result, XNKID *kid)
{
	port_association *entry = port_find_secure(address.s_addr);
	if (result)
	{
		if (entry)
			*result = entry->address;
		else
			memset(result, 0, sizeof(*result));
	}
	if (kid)
	{
		if (entry)
			*kid = entry->kid;
		else
			memset(kid, 0, sizeof(*kid));
	}
	return entry ? 0 : 1;
}

/* ---- voice: the engine ------------------------------------------------

   The game creates one engine (voice_xhv_create 0x55810) once the sound
   layer has its effects image, and from then on runs it every frame
   (voice_do_work 0x53580, from the voice update voice_run_frame 0x53610).
   Natively the engine keeps what the game tells it and makes the game's
   callbacks; the headset itself is the host side's (online_host.h). What
   the callers named here need, and get:

   - A port with a headset reports "inserted" (voice_xhv_create reads it
     once into communicator_present; a later change comes through the
     game's CommunicatorStatusUpdate callback, 0x555b0, made from DoWork).
     The game then marks its player as one that can talk
     (voice_port_can_talk 0x536b0, voice_update_local_talker 0x541a0) and publishes
     that with the player's properties; without a headset nothing below
     happens, as offline.
   - Every other machine then registers that player as a remote talker
     (voice_update_remote_talker 0x54410, by the player's index as the id)
     after asking for the list (voice_xhv_has_remote_talker 0x55130: up to
     30 ids, compared with XOnlineAreUsersIdentical). The list is what was
     registered, whole ids. Registering fails when the list is full (the
     count the game gave at creation, 15, or 30); unregistering never
     fails.
   - DoWork hands the game each frame the headset has ready, one call of
     LocalChatDataReady (0x555f0) a frame, 10 bytes each: the game takes no
     other size (voice_channels_add_packet 0x56130). The game routes it to
     the members its player talks to and queues it on the player's channel
     (voice_send_local_chat_data 0x53a20); its own network sends it. At most
     port_voice_frames_a_call frames go in one DoWork, since the game's
     queue for a channel holds 15 between two sends and empties itself at
     the 16th (voice_channel_add_packet 0x55b40).
   - The 10 bytes are the engine's own: the game copies them whole and
     sends nothing with them that counts (a packet holds, for each frame,
     one byte of the game's, a two-byte mask on the way to the host, and
     the 10 bytes: voice_channel_write_entries 0x55c40). The first byte is the engine's
     running number for the port (it wraps at 256); the other nine are the
     headset's (PORT_VOICE_HEADSET_SIZE).
   - The far end's game hands each frame to SubmitIncomingVoicePacket
     (voice_xhv_submit_packet 0x553b0, from voice_channel_read_entries 0x55e10), only
     for a registered talker. The engine passes the headset's nine bytes
     on in the talker's order and succeeds; for an unknown talker or
     another size it fails, which the game only notes.
   - The order. With three machines or more the game sends some members'
     frames itself and leaves others to the host to relay, and a few of a
     talker's frames come after later ones (measured with three and four
     machines: up to 7 numbers and 84 ms behind, the time of one of the
     game's sends, about 12 a second). So the engine keeps, for each remote
     talker, the number the headset plays next. A frame that comes early
     waits, at most port_voice_hold - 1 of them (room for a whole queue of
     the game's), until the ones before it have come, or until one of them
     has waited port_voice_wait_milliseconds (about two sends) or the
     headset has less than port_voice_left_least milliseconds of the talk
     left to play; then the missing numbers are given up, and the headset
     is told of each. Frames that come in order never wait.
     A frame whose place has gone is dropped. The first frame, the first
     after port_voice_silence_milliseconds without one, and a frame the
     game's out-of-sync distance or more away from the expected number
     (dwOutOfSyncThreshold, 32 from voice_xhv_get_runtime_parameters
     0x55780; the port's reading of it) begin a new run: a talker's game
     sends a listener only the frames meant for it, in a game only while
     the listener is in reach, so the numbers jump.
   - IsTalking (voice_xhv_is_talking 0x551c0, behind the game's talker
     marks, voice_player_is_speaking 0x53750) is true while a talker's last frame
     came no more than port_voice_talking_milliseconds ago.
   - The speakers are port 4: the game turns a talker on them
     with playback priority 0 and off with -1, and gives the talker's mix
     bins for them (voice_talker_apply_routes 0x57eb0, voice_talker_set_speaker_mix 0x58590). The
     engine passes both to the host side (port_voice_speakers_enable,
     port_voice_speakers_route), which feeds every frame of speech it is
     handed (port_voice_play) to the sound device's voice source; that
     plays a talker only while it is on. The headsets are ports 0 to 3,
     turned on and off in the same way (voice_talker_set_headset_listeners
     0x583c0, port_voice_headset_enable): in a map a talker near by comes from
     the speakers alone, and one by radio from the headset alone.
   - The processing modes are the game's own table (g_voice_processing_mode_table), four
     pointers the engine only gets back. The console's library has an
     object of its own behind each; a build from source fills the table
     with four that only stand for them (src/view_limits.cpp). So the
     engine reads nothing behind a mode: it keeps every one as given,
     succeeds, and leaves the decision to the game, which drops a port's
     frames itself when the port is off or not allowed (voice_send_local_chat_data
     tests the player's flags before it routes).
   - Voice mail, for the voice message screen (record 0x2c9532,
     stop_recording 0x2c95ac, play 0x2c961d). VoiceMailRecord takes the
     port's headset frames into the game's buffer (0x499a bytes, the
     message's) in place of chat, up to the longest time the game gives
     (15000 ms) of frames or the buffer's end, or until that time and
     port_voice_mail_grace_milliseconds more have gone by (a headset that
     gives nothing while nobody talks). Then, or at VoiceMailStop, it writes
     the buffer's header and makes VoiceMailDataReady (0x55640) with the
     time recorded in milliseconds (the screen's bar is that time over
     15000, update_progress 0x2c9482) and the size; that clears
     voice_mail_active. The game sets the pointers that callback writes
     through only after VoiceMailRecord returns
     (voice_xhv_record_voice_mail 0x55520), so the callback never comes
     from VoiceMailRecord itself. At a stop the game clears the flag
     itself before it waits (voice_mail_stop_if_present 0x539e0) and then
     plays the size the callback wrote, so that callback comes from
     within VoiceMailStop.
     The buffer is a RIFF file, since the game checks "RIFF", "WAVE" and
     "fmt " at 0, 8 and 12 before it plays or sends one
     (voice_data_is_wave 0x53db0, voice_xhv_play_voice_mail 0x554c0): a
     fmt chunk that names the port's own frame format, then a data chunk
     of the headset's nine-byte frames, one for every 20 ms.
     VoiceMailPlay hands such a buffer's frames to the host side, one for
     every 20 ms from DoWork, on the port's headset or, when the game
     forces it (a port that cannot talk, voice_play_voice_mail 0x538e0),
     on the speakers, and makes VoiceMailStopped (0x55680) at the end or
     at VoiceMailStop. A buffer in any other format (a message made
     elsewhere) fails, as offline, and the game then never marks the port
     as playing. */

namespace
{

const int port_voice_remote_room = 30;
const unsigned int port_voice_talking_milliseconds = 250;
const int port_voice_frames_a_call = 8;
const int port_voice_hold = 16;
const unsigned int port_voice_wait_milliseconds = 200;
const int port_voice_left_least = 60;
const unsigned int port_voice_silence_milliseconds = 500;
const int port_voice_sync_default = 32;
/* a talker's frames are 20 ms apart, but a datagram holds about 46 of them
   and each costs the host's decoder its time, so a talker gets no more
   played than one for each 20 ms that went by, with this many saved up (a
   little over 10 seconds: a long stop of the game loses nothing the
   headset would still play) */
const int port_voice_burst = 512;

/* the voice mail buffer: a RIFF file of PORT_VOICE_HEADSET_SIZE-byte
   frames, one for every PORT_VOICE_FRAME_MILLISECONDS; the format word
   is the port's own and names that frame format */
const unsigned int port_voice_mail_format = 0x7076;
const DWORD port_voice_mail_header = 44;
/* a recording also ends when its longest time and this much more have
   gone by, with what it has: a headset gives frames only while someone
   talks */
const unsigned int port_voice_mail_grace_milliseconds = 250;

enum port_voice_mail_state
{
	port_voice_mail_none,
	port_voice_mail_recording,
	port_voice_mail_playing
};

struct port_voice_mail
{
	port_voice_mail_state state;
	BYTE *buffer;              /* recording: the game's buffer */
	DWORD limit;               /* recording: the most frames it may take */
	DWORD timeout;             /* recording time with grace, in milliseconds */
	const BYTE *frames;        /* playing: the first frame of the buffer */
	DWORD count;               /* frames recorded, or frames to play */
	DWORD played;
	unsigned int start;        /* the host's clock when it began */
	int speakers;
};

struct port_voice_local
{
	bool registered;
	bool headset;              /* what the game was last told */
	unsigned char number;      /* the running number of the port's next frame */
	port_voice_mail mail;
};

struct port_voice_remote
{
	bool used;
	bool heard;                /* a frame has come since it was registered */
	bool running;              /* next is the number the headset plays next */
	unsigned char next;
	XUID xuid;
	unsigned int last_frame;   /* the host's clock at its last frame */
	int credit;                /* frames it may still have played now (port_voice_burst) */
	unsigned int credit_time;  /* the host's clock up to which they are counted */
	int held;                  /* frames that wait for an earlier one */
	bool waiting[port_voice_hold];   /* by number, modulo port_voice_hold */
	unsigned char number[port_voice_hold];
	unsigned int since[port_voice_hold];
	unsigned char frame[port_voice_hold][PORT_VOICE_HEADSET_SIZE];
	port_voice_order order;
};

struct port_voice_state
{
	ITitleXHV *callback;
	DWORD remote_room;
	int sync;
	port_voice_local local[PORT_VOICE_PORTS];
	port_voice_remote remote[port_voice_remote_room];
};

port_voice_state port_voice;
XHVEngine port_voice_engine;

port_voice_remote *port_voice_find(const XUID *xuid)
{
	for (int i = 0; i < port_voice_remote_room; i++)
	{
		if (port_voice.remote[i].used && XOnlineAreUsersIdentical(&port_voice.remote[i].xuid, xuid))
			return &port_voice.remote[i];
	}
	return NULL;
}

/* whether a talker's next frame may be played (port_voice_burst) */
bool port_voice_credit(port_voice_remote *entry, unsigned int now)
{
	unsigned int earned = (now - entry->credit_time) / PORT_VOICE_FRAME_MILLISECONDS;
	if (earned >= (unsigned int)(port_voice_burst - entry->credit))
	{
		entry->credit = port_voice_burst;
		entry->credit_time = now;
	}
	else
	{
		entry->credit += (int)earned;
		entry->credit_time += earned * PORT_VOICE_FRAME_MILLISECONDS;
	}
	if (entry->credit <= 0)
		return false;
	entry->credit--;
	return true;
}

/* ---- the order of a remote talker's frames ---- */

/* frame NULL: the number was given up */
void port_voice_out(port_voice_remote *entry, const unsigned char *frame)
{
	port_voice_play((unsigned int)entry->xuid.qwUserID, frame);
}

/* the frames that wait from the next number on go out while they follow
   each other */
void port_voice_follow(port_voice_remote *entry)
{
	for (;;)
	{
		int slot = entry->next % port_voice_hold;
		if (!entry->waiting[slot] || entry->number[slot] != entry->next)
			return;
		entry->waiting[slot] = false;
		entry->held--;
		port_voice_out(entry, entry->frame[slot]);
		entry->next++;
	}
}

/* the numbers missing before the first frame that waits are given up, and
   the frames from there go out while they follow each other */
void port_voice_skip(port_voice_remote *entry)
{
	for (int i = 0; entry->held > 0 && i < port_voice_hold; i++)
	{
		int slot = entry->next % port_voice_hold;
		if (entry->waiting[slot] && entry->number[slot] == entry->next)
			break;
		entry->order.given_up++;
		port_voice_out(entry, NULL);
		entry->next++;
	}
	port_voice_follow(entry);
}

/* everything that waits goes out in order (before a new run) */
void port_voice_drain(port_voice_remote *entry)
{
	for (int i = 0; entry->held > 0 && i < port_voice_hold; i++)
		port_voice_skip(entry);
}

/* frames that have waited long enough for a missing one stop waiting: when
   the headset is about to run out of the talk's sound, so a lost frame
   makes no pause, or, when it plays none, after the fixed time */
void port_voice_wait_out(port_voice_remote *entry, unsigned int now)
{
	while (entry->held > 0)
	{
		int left = port_voice_left((unsigned int)entry->xuid.qwUserID);
		if (left >= 0 && left < port_voice_left_least)
		{
			port_voice_skip(entry);
			continue;
		}
		unsigned int longest = 0;
		for (int slot = 0; slot < port_voice_hold; slot++)
		{
			if (entry->waiting[slot] && now - entry->since[slot] > longest)
				longest = now - entry->since[slot];
		}
		if (longest < port_voice_wait_milliseconds)
			return;
		port_voice_skip(entry);
	}
}

void port_voice_take(port_voice_remote *entry, unsigned char number, const unsigned char *frame, unsigned int now)
{
	int distance = (signed char)(unsigned char)(number - entry->next);
	if (!entry->running || now - entry->last_frame > port_voice_silence_milliseconds ||
		distance >= port_voice.sync || -distance >= port_voice.sync)
	{
		port_voice_drain(entry);
		entry->running = true;
		entry->next = number;
		entry->order.runs++;
		distance = 0;
	}
	if (distance < 0)
	{
		/* its place has gone */
		entry->order.late++;
		return;
	}
	while (distance >= port_voice_hold)
	{
		/* too early to wait: the oldest place goes, played or given up */
		int slot = entry->next % port_voice_hold;
		if (entry->waiting[slot] && entry->number[slot] == entry->next)
		{
			entry->waiting[slot] = false;
			entry->held--;
			port_voice_out(entry, entry->frame[slot]);
		}
		else
		{
			entry->order.given_up++;
			port_voice_out(entry, NULL);
		}
		entry->next++;
		distance--;
	}
	if (distance == 0)
	{
		port_voice_out(entry, frame);
		entry->next++;
		port_voice_follow(entry);
		return;
	}
	int slot = number % port_voice_hold;
	if (entry->waiting[slot])
	{
		/* the same number again */
		entry->order.late++;
		return;
	}
	entry->waiting[slot] = true;
	entry->number[slot] = number;
	entry->since[slot] = now;
	memcpy(entry->frame[slot], frame, PORT_VOICE_HEADSET_SIZE);
	entry->held++;
	entry->order.held++;
	port_voice_follow(entry);
}

/* ---- voice mail ---- */

void port_voice_put16(BYTE *out, unsigned int value)
{
	out[0] = (BYTE)value;
	out[1] = (BYTE)(value >> 8);
}

void port_voice_put32(BYTE *out, unsigned int value)
{
	port_voice_put16(out, value);
	port_voice_put16(out + 2, value >> 16);
}

unsigned int port_voice_get16(const BYTE *in)
{
	return in[0] | (unsigned int)in[1] << 8;
}

unsigned int port_voice_get32(const BYTE *in)
{
	return port_voice_get16(in) | port_voice_get16(in + 2) << 16;
}

/* the recording ends: the header goes in and the game hears how long and
   how big it is */
void port_voice_mail_finish(DWORD port)
{
	port_voice_mail *mail = &port_voice.local[port].mail;
	BYTE *out = mail->buffer;
	DWORD data = mail->count * PORT_VOICE_HEADSET_SIZE;
	memcpy(out, "RIFF", 4);
	port_voice_put32(out + 4, port_voice_mail_header - 8 + data);
	memcpy(out + 8, "WAVE", 4);
	memcpy(out + 12, "fmt ", 4);
	port_voice_put32(out + 16, 16);
	port_voice_put16(out + 20, port_voice_mail_format);
	port_voice_put16(out + 22, 1);
	port_voice_put32(out + 24, 1000 / PORT_VOICE_FRAME_MILLISECONDS);
	port_voice_put32(out + 28, PORT_VOICE_HEADSET_SIZE * (1000 / PORT_VOICE_FRAME_MILLISECONDS));
	port_voice_put16(out + 32, PORT_VOICE_HEADSET_SIZE);
	port_voice_put16(out + 34, 0);
	memcpy(out + 36, "data", 4);
	port_voice_put32(out + 40, data);
	DWORD count = mail->count;
	memset(mail, 0, sizeof(*mail));
	if (port_voice.callback)
		port_voice.callback->VoiceMailDataReady(port, count * PORT_VOICE_FRAME_MILLISECONDS, port_voice_mail_header + data);
}

/* the frames of a buffer in the port's own format: false for any other */
bool port_voice_mail_read(const BYTE *data, DWORD size, const BYTE **frames, DWORD *count)
{
	if (size < port_voice_mail_header || memcmp(data, "RIFF", 4) || memcmp(data + 8, "WAVE", 4) || memcmp(data + 12, "fmt ", 4))
		return false;
	DWORD format_size = port_voice_get32(data + 16);
	if (format_size < 16 || format_size > size - 20 ||
		port_voice_get16(data + 20) != port_voice_mail_format || port_voice_get16(data + 32) != PORT_VOICE_HEADSET_SIZE)
		return false;
	DWORD at = 20 + format_size + (format_size & 1);
	while (at <= size - 8 && size >= 8)
	{
		DWORD chunk = port_voice_get32(data + at + 4);
		if (!memcmp(data + at, "data", 4))
		{
			if (chunk > size - at - 8)
				chunk = size - at - 8;
			*frames = data + at + 8;
			*count = chunk / PORT_VOICE_HEADSET_SIZE;
			return true;
		}
		if (chunk > size - at - 8)
			return false;
		at += 8 + chunk + (chunk & 1);
	}
	return false;
}

/* the frames of a playback that are due go out; at the end the game hears
   that it stopped */
void port_voice_mail_play(DWORD port, unsigned int now)
{
	port_voice_mail *mail = &port_voice.local[port].mail;
	unsigned int elapsed = now - mail->start;
	while (mail->played < mail->count && elapsed >= mail->played * PORT_VOICE_FRAME_MILLISECONDS)
	{
		port_voice_play_mail((int)port, mail->speakers, mail->frames + mail->played * PORT_VOICE_HEADSET_SIZE);
		mail->played++;
	}
	if (mail->played >= mail->count && elapsed >= mail->count * PORT_VOICE_FRAME_MILLISECONDS)
	{
		memset(mail, 0, sizeof(*mail));
		if (port_voice.callback)
			port_voice.callback->VoiceMailStopped(port);
	}
}

}

extern "C" int PORT_NET_CALL port_voice_order_of(unsigned int talker, port_voice_order *order)
{
	XUID xuid;
	memset(&xuid, 0, sizeof(xuid));
	xuid.qwUserID = talker;
	port_voice_remote *entry = port_voice_find(&xuid);
	if (!entry)
		return -1;
	*order = entry->order;
	return 0;
}

HRESULT __stdcall XHVEngineCreate(XHV_RUNTIME_PARAMS *parameters, XHVEngine **engine)
{
	memset(&port_voice, 0, sizeof(port_voice));
	port_voice.sync = port_voice_sync_default;
	for (int port = 0; port < PORT_VOICE_PORTS; port++)
		port_voice_mask(port, XHV_VOICE_MASK_PARAM_DISABLED, XHV_VOICE_MASK_PARAM_DISABLED);
	if (parameters)
	{
		port_voice.remote_room = parameters->dwMaxRemoteTalkers;
		if (parameters->dwOutOfSyncThreshold >= (DWORD)port_voice_hold && parameters->dwOutOfSyncThreshold <= 128)
			port_voice.sync = (int)parameters->dwOutOfSyncThreshold;
	}
	if (port_voice.remote_room > (DWORD)port_voice_remote_room)
		port_voice.remote_room = port_voice_remote_room;
	*engine = &port_voice_engine;
	return S_OK;
}

HRESULT __stdcall XHVEngine::EnableProcessingMode(XHV_PROCESSING_MODE mode) { (void)mode; return S_OK; }

HRESULT __stdcall XHVEngine::SetCallbackInterface(ITitleXHV *callback)
{
	port_voice.callback = callback;
	return S_OK;
}

HRESULT __stdcall XHVEngine::SetMaxPlaybackStreamsCount(DWORD count)
{
	(void)count;
	return S_OK;
}

HRESULT __stdcall XHVEngine::RegisterLocalTalker(DWORD port)
{
	if (port >= PORT_VOICE_PORTS)
		return E_FAIL;
	port_voice.local[port].registered = true;
	port_voice.local[port].headset = port_voice_headset((int)port) != 0;
	return S_OK;
}

HRESULT __stdcall XHVEngine::UnregisterLocalTalker(DWORD port)
{
	if (port >= PORT_VOICE_PORTS)
		return E_FAIL;
	port_voice.local[port].registered = false;
	return S_OK;
}

HRESULT __stdcall XHVEngine::SetProcessingMode(DWORD port, XHV_PROCESSING_MODE mode)
{
	if (port >= PORT_VOICE_PORTS)
		return E_FAIL;
	(void)mode;
	return S_OK;
}

HRESULT __stdcall XHVEngine::GetLocalTalkerStatus(DWORD port, XHV_LOCAL_TALKER_STATUS *status)
{
	bool headset = port < PORT_VOICE_PORTS && port_voice_headset((int)port) != 0;
	if (port < PORT_VOICE_PORTS)
		port_voice.local[port].headset = headset;
	status->communicatorStatus = headset ? XHV_VOICE_COMMUNICATOR_STATUS_INSERTED : XHV_VOICE_COMMUNICATOR_STATUS_REMOVED;
	return S_OK;
}

HRESULT __stdcall XHVEngine::GetRemoteTalkers(DWORD *count, XUID *talkers)
{
	DWORD found = 0;
	for (int i = 0; i < port_voice_remote_room; i++)
	{
		if (port_voice.remote[i].used)
			talkers[found++] = port_voice.remote[i].xuid;
	}
	*count = found;
	return S_OK;
}

HRESULT __stdcall XHVEngine::RegisterRemoteTalker(XUID xuid)
{
	if (port_voice_find(&xuid))
		return S_OK;
	DWORD used = 0;
	port_voice_remote *free_entry = NULL;
	for (int i = 0; i < port_voice_remote_room; i++)
	{
		if (port_voice.remote[i].used)
			used++;
		else if (!free_entry)
			free_entry = &port_voice.remote[i];
	}
	if (!free_entry || used >= port_voice.remote_room)
		return E_FAIL;
	memset(free_entry, 0, sizeof(*free_entry));
	free_entry->used = true;
	free_entry->xuid = xuid;
	free_entry->credit = port_voice_burst;
	free_entry->credit_time = port_net_milliseconds();
	port_voice_headset_anew((unsigned int)xuid.qwUserID);
	return S_OK;
}

HRESULT __stdcall XHVEngine::UnregisterRemoteTalker(XUID xuid)
{
	/* what still waits is not played */
	port_voice_remote *entry = port_voice_find(&xuid);
	if (entry)
		entry->used = false;
	return S_OK;
}

BOOL __stdcall XHVEngine::IsTalking(XUID xuid)
{
	port_voice_remote *entry = port_voice_find(&xuid);
	return entry && entry->heard &&
		port_net_milliseconds() - entry->last_frame <= port_voice_talking_milliseconds;
}

HRESULT __stdcall XHVEngine::SetVoiceMask(DWORD port, const XHV_VOICE_MASK *mask)
{
	if (port >= PORT_VOICE_PORTS || !mask)
		return E_FAIL;
	port_voice_mask((int)port, mask->fPitchScale, mask->fWhisperValue);
	return S_OK;
}

/* the speakers are port 4 (PORT_VOICE_SPEAKERS): the game gives a
   talker's mix bins for them (voice_talker_apply_routes 0x57eb0, voice_talker_set_speaker_mix
   0x58590, voice_talker_set_headset_listeners), and the host side passes them on to the
   sound device's voice source; a headset's port has no bins of its own.
   The talker is the id's low dword, the player's index (voice_xuid) */
HRESULT __stdcall XHVEngine::SetMixBinMapping(XUID xuid, DWORD port, const void *bins)
{
	if (port == PORT_VOICE_SPEAKERS)
		port_voice_speakers_route((unsigned int)xuid.qwUserID, bins);
	return S_OK;
}

/* the game turns a talker on with priority 0 and off with -1, on a
   headset's port or on the speakers (port 4); the speakers' word goes to
   the sound device's voice source, and a headset's to the earpiece: each
   plays the talker only while it is on there */
HRESULT __stdcall XHVEngine::SetPlaybackPriority(XUID xuid, DWORD port, XHV_PLAYBACK_PRIORITY priority)
{
	bool on = priority != (XHV_PLAYBACK_PRIORITY)-1;
	if (port == PORT_VOICE_SPEAKERS)
		port_voice_speakers_enable((unsigned int)xuid.qwUserID, on);
	else
		port_voice_headset_enable((unsigned int)xuid.qwUserID, (int)port, on);
	return S_OK;
}

HRESULT __stdcall XHVEngine::SubmitIncomingVoicePacket(XUID xuid, void *data, DWORD size)
{
	port_voice_remote *entry = port_voice_find(&xuid);
	if (!entry || !data || size != PORT_VOICE_FRAME_SIZE)
		return E_FAIL;
	unsigned int now = port_net_milliseconds();
	const unsigned char *frame = (const unsigned char *)data;
	if (!port_voice_credit(entry, now))
		return S_OK;                       /* taken, and not played */
	port_voice_wait_out(entry, now);
	port_voice_take(entry, frame[0], frame + 1, now);
	entry->heard = true;
	entry->last_frame = now;
	return S_OK;
}

HRESULT __stdcall XHVEngine::VoiceMailPlay(DWORD port, DWORD size, const BYTE *data, BOOL force)
{
	const BYTE *frames;
	DWORD count;
	if (port >= PORT_VOICE_PORTS || !data || (!force && !port_voice_headset((int)port)) ||
		!port_voice_mail_read(data, size, &frames, &count))
		return E_FAIL;
	port_voice_mail *mail = &port_voice.local[port].mail;
	if (mail->state == port_voice_mail_recording)
		return E_FAIL;
	if (mail->state == port_voice_mail_playing)
	{
		/* a new playback ends the one under way */
		memset(mail, 0, sizeof(*mail));
		if (port_voice.callback)
			port_voice.callback->VoiceMailStopped(port);
	}
	mail->state = port_voice_mail_playing;
	mail->frames = frames;
	mail->count = count;
	mail->played = 0;
	mail->start = port_net_milliseconds();
	mail->speakers = force != FALSE;
	return S_OK;
}

HRESULT __stdcall XHVEngine::VoiceMailRecord(DWORD port, DWORD maximum_time, DWORD buffer_size, BYTE *buffer)
{
	if (port >= PORT_VOICE_PORTS || !buffer || buffer_size < port_voice_mail_header + PORT_VOICE_HEADSET_SIZE ||
		!port_voice_headset((int)port) || port_voice.local[port].mail.state != port_voice_mail_none)
		return E_FAIL;
	port_voice_mail *mail = &port_voice.local[port].mail;
	DWORD room = (buffer_size - port_voice_mail_header) / PORT_VOICE_HEADSET_SIZE;
	memset(mail, 0, sizeof(*mail));
	mail->state = port_voice_mail_recording;
	mail->buffer = buffer;
	mail->limit = maximum_time / PORT_VOICE_FRAME_MILLISECONDS;
	if (mail->limit > room)
		mail->limit = room;
	mail->timeout = maximum_time;
	if (maximum_time <= 0xffffffffu - port_voice_mail_grace_milliseconds)
		mail->timeout += port_voice_mail_grace_milliseconds;
	mail->start = port_net_milliseconds();
	return S_OK;
}

HRESULT __stdcall XHVEngine::VoiceMailStop(DWORD port)
{
	if (port >= PORT_VOICE_PORTS)
		return S_OK;
	port_voice_mail *mail = &port_voice.local[port].mail;
	if (mail->state == port_voice_mail_recording)
		port_voice_mail_finish(port);
	else if (mail->state == port_voice_mail_playing)
	{
		memset(mail, 0, sizeof(*mail));
		if (port_voice.callback)
			port_voice.callback->VoiceMailStopped(port);
	}
	return S_OK;
}

HRESULT __stdcall XHVEngine::DoWork(void)
{
	unsigned int now = port_net_milliseconds();
	for (int port = 0; port < PORT_VOICE_PORTS; port++)
	{
		port_voice_local *local = &port_voice.local[port];
		if (local->registered)
		{
			bool headset = port_voice_headset(port) != 0;
			if (headset != local->headset)
			{
				local->headset = headset;
				if (port_voice.callback)
					port_voice.callback->CommunicatorStatusUpdate(port, headset ?
						XHV_VOICE_COMMUNICATOR_STATUS_INSERTED : XHV_VOICE_COMMUNICATOR_STATUS_REMOVED);
			}
			unsigned char frame[PORT_VOICE_FRAME_SIZE];
			for (int i = 0; headset && i < port_voice_frames_a_call && port_voice_capture(port, frame + 1); i++)
			{
				port_voice_mail *mail = &local->mail;
				if (mail->state == port_voice_mail_recording)
				{
					if (mail->count >= mail->limit)
						break;
					memcpy(mail->buffer + port_voice_mail_header + mail->count * PORT_VOICE_HEADSET_SIZE, frame + 1, PORT_VOICE_HEADSET_SIZE);
					mail->count++;
					if (mail->count >= mail->limit)
						port_voice_mail_finish((DWORD)port);
					continue;
				}
				frame[0] = local->number++;
				if (port_voice.callback)
					port_voice.callback->LocalChatDataReady(port, PORT_VOICE_FRAME_SIZE, frame);
			}
		}
		if (local->mail.state == port_voice_mail_recording && (local->mail.count >= local->mail.limit ||
			now - local->mail.start >= local->mail.timeout))
			port_voice_mail_finish((DWORD)port);
		if (local->mail.state == port_voice_mail_playing)
			port_voice_mail_play((DWORD)port, now);
	}
	for (int i = 0; i < port_voice_remote_room; i++)
	{
		if (port_voice.remote[i].used)
			port_voice_wait_out(&port_voice.remote[i], now);
	}
	return S_OK;
}

unsigned long __stdcall XHVEngine::Release(void)
{
	memset(&port_voice, 0, sizeof(port_voice));
	return 0;
}

#endif
