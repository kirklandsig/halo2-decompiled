/* Native networking keeps track of session keys, this machine's address,
   nearby copies, peer addresses, connections and routes (docs/how_it_works.md).

   Start at XNetXnAddrToInAddr for a peer's secure address and port_associate
   for the table behind it. XNetConnect starts a connection.
   port_update_connections checks it and port_connection_message handles
   replies and close notices.
   port_ways chooses routes to one peer and port_everybody lists broadcast routes.

   How the game uses keys and addresses
   - it registers a key for each session (transport_security_create_key
     0x7a8a0, transport_security_register_key 0x7a920);
   - it turns a peer's console address and key into the address it sends to
     (transport_security_get_address 0x7adf0), and asks for a connection to
     that address before using it (transport_security_connect 0x7acc0);
   - it turns the address a packet came from back into the peer's console
     address and key (transport_security_resolve_address 0x7ab60);
   - it takes only an address whose first byte is 0 as a peer's
     (transport_address_to_secure_xnet_ip 0x7aec0), and 127.0.0.1 as its own
     (network_session_join 0x59e50 joins nothing there;
     network_observer_answer_connect_request 0x785d0 refuses a request from
     it).

   The port gives each peer it knows a secure address of its own, 0.x.y.z.
   An "association" links that address to the peer's console address and
   the identifier of the last key used with it. When the game releases the
   last registration of that key, the association switches to another key
   it still has, if any.
   Every secure datagram carries
   the sender's console address and the key identifier in its header
   (online_host.h). The receiver checks that the identifier is registered,
   finds or creates the sender's association and gives the game its secure
   address as the sender's address. */

#ifdef PORT_ONLINE_NATIVE

#include "online_native.h"

/* The key registry. transport_start_network_libraries 0x8d840 asks the
   console's library for 8 keys (cfgKeyRegMax), and the game's own registry
   (g_transport_and_bandwidth_globals.key_registry) has 8 entries, each released
   (XNetUnregisterKey) before it is reused or cleared. Two of the game's entries
   may hold the same key identifier (a session's and a helper's), so a key is
   counted: it stays until each registration of it is released. A key's
   identifier goes in the header of every datagram sent to a peer's secure
   address, and a secure datagram whose key is not registered here is dropped. All
   callers run on the game's main loop. */
const int port_key_default = 8;            /* transport_start_network_libraries's cfgKeyRegMax */
static int port_key_capacity = port_key_default;

static port_key port_keys[port_key_room];

/* Returns true if at least one session key is registered.
   The game registers a key when it makes a system link lobby or tries
   to join one. It releases the key if the attempt fails or the session closes.
   The game calls transport_security_register_key 0x7a920 when it hosts
   a network session (network_session_host 0x59bd0), joins one or plays
   an online match. A local session (mode 0) needs no key.
   While a key is registered, port_net_keep keeps this machine's address
   unless the port sees no network cards for 21 seconds. */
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

/* ---- ports: game port p is host port p + base (online_host.h) ---- */

/* Adds the base to the game port in place. Returns true on success.
   Port 0 (any port) stays 0. If the sum exceeds 65535, the port stays
   unchanged and the function returns false. */
bool port_add_base(port_net_address *plain, unsigned base)
{
	unsigned port = port_read_be16(plain->port);
	if (!port)
		return true;
	port += base;
	if (port > 0xffff)
		return false;
	port_write_be16(plain->port, port);
	return true;
}

/* ---- console addresses ---- */

/* XNADDR is 0x24 bytes (xtl_net.h); the code below reads it by offset */
typedef char port_xnaddr_size[sizeof(XNADDR) == 0x24 ? 1 : -1];

/* port_own_address, below, fills in this machine's console address from the
   port's settings (online_host.h). Returns true on success. Returns false and
   clears the address when the port has no host address.
   The fields are:
   - ina (+0): the host address;
   - inaOnline (+4): 0, since there is no online service;
   - wPortOnline (+8): the port base in network order, so that a peer reaches
     the game's ports at the right host ports;
   - abEnet (+0xa): the machine's name (port_net_own);
   - abOnline (+0x10): first the machine's addresses on its other cards, up
     to four, zeros for none.
   abEnet is the game's own name for the machine
   (transport_store_hardware_address 0x7ae70 keeps it; the game builds
   identifiers from it and finds itself in session lists by it), so it must
   differ between any two copies of the port that can reach each other. */
const int port_address_name = 0xa;         /* abEnet */

/* wPortOnline and abEnet, which follow each other: the base and the name,
   which together tell a copy from every other */
const int port_address_copy = 8;
const int port_address_copy_size = 2 + PORT_NET_NAME;

bool port_own_address(XNADDR *address)
{
	unsigned char host[4];
	unsigned base = 0;
	bool none = port_net_title(host, &base) != 0;
	BYTE *bytes = (BYTE *)address;
	memset(address, 0, sizeof(*address));
	if (none)
		return false;
	memcpy(bytes, host, 4);
	port_write_be16(bytes + port_address_copy, base);
	port_net_own(bytes + port_address_name, bytes + port_address_others);
	return true;
}

/* whether two console addresses have the same name in them, by which the
   game takes them for one machine */
static bool port_same_name(const XNADDR *a, const XNADDR *b)
{
	return memcmp((const BYTE *)a + port_address_name, (const BYTE *)b + port_address_name, PORT_NET_NAME) == 0;
}

unsigned port_address_base(const XNADDR *address) { return port_read_be16((const BYTE *)address + port_address_copy); }

/* the mark of the machine a datagram is for (online_host.h): made from
   the name and the base in its console address; never 0, which says
   nothing */
DWORD port_mark_of(const XNADDR *address)
{
	const BYTE *bytes = (const BYTE *)address + port_address_copy;
	const DWORD fnv_offset_basis = 2166136261UL;
	const DWORD fnv_prime = 16777619UL;
	DWORD mark = fnv_offset_basis;
	for (int i = 0; i < port_address_copy_size; i++)
		mark = (mark ^ bytes[i]) * fnv_prime;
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
   comes back to an old one only after 16 million others.
   transport_start_network_libraries asks the console's library for 40
   (cfgSecRegMax). An association goes when the last registered key it was used
   under is released, or at XNetCleanup.

   Any machine that knows a session's key identifier can send datagrams
   with that identifier and any console address as the sender's. The
   identifier travels in the header. The port therefore limits how much
   it trusts an incoming datagram.
   - When the table fills, reuse the least recently used entry among peers
     the game never asked for or has since dropped (XNetUnregisterInAddr).
     Otherwise a peer can give up its place only after a minute without
     use (port_association_idle). Looking up its secure address, asking
     for a connection, sending a game packet or accepting a secure packet
     or connection reply resets that clock. If no entry qualifies, the
     new peer cannot be reached.
   - After a peer's first secure datagram, its secure datagrams come from
     one of the host addresses its console address names, or from the one
     its last came from. One from anywhere else is dropped while the peer is
     still there (port_is_there). Later its way here may have changed (a cable
     out and the wireless network in its place).
   - A peer is there for port_association_silence after its last datagram. Two
     clients of one host say nothing to each other during a game, so that alone
     would not do. One that the game asked for, and has not closed the
     connection to since, is there as long as its plain datagrams or hellos
     (online_probes.cpp) come from the same address, unless this copy has been sending to it for
     port_association_silence without an answer.
   - The game knows a machine that comes back with another address by its name.
     So the same holds for a datagram under the name of a peer that the game
     asked for, whatever else its sender's console address says. It ends when
     the game drops the peer's address: a player who has left may come back from
     another network card.

   When an association loses its last key, the port keeps its address
   for outgoing datagrams for up to port_association_parting milliseconds.
   If another association in the same slot loses its last key, its record
   replaces the first one. Only port_find_parting finds these records.
   A copy that leaves a session releases the key first
   (network_session_close 0x5a520). The observer can close the connection
   in the same frame, either as it winds down the channel or when it finds
   the peer disconnected. It flushes the closing message when it forgets
   the address (0x76f50, 0x784a0). Were the word refused, a host
   still waiting for an answer to its last datagram would keep the dead
   connection (0x77580 closes one at once only when nothing is unanswered) and
   hand it to the same machine when it joins again (0x76aa0), and that join
   would end without an answer. */
const int port_association_room = 64;
const int port_association_default = 40;   /* transport_start_network_libraries's cfgSecRegMax */
const unsigned port_association_idle = 60000;     /* milliseconds */
const unsigned port_association_silence = 2000;   /* milliseconds */
const unsigned port_association_hello = 12000;    /* one hello of port_hello_time may be lost */
const unsigned port_association_parting = 2000;   /* milliseconds */
static int port_association_capacity = port_association_default;

static port_association port_associations[port_association_room];
static DWORD port_last_secure;

/* the associations that went with their key (above), each in its old place */
static port_parting port_partings[port_association_room];

/* an IPv4 address as the game stores one */
DWORD port_stored_address(const port_net_address *plain)
{
	DWORD address;
	memcpy(&address, plain->address, 4);
	return address;
}

/* whether an address (as the game stores it) is one of the port's secure
   ones: first byte 0, not all zero (transport_address_to_secure_xnet_ip's and
   transport_address_is_set 0x7af40's tests) */
static bool port_is_secure(DWORD address)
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

static port_association *port_find_peer(const XNADDR *address)
{
	for (int i = 0; i < port_association_room; i++)
		if (port_associations[i].secure &&
			memcmp(&port_associations[i].address, address, sizeof(*address)) == 0)
			return &port_associations[i];
	return NULL;
}

/* A machine's IPv4 address must start below the group addresses at 224.
   Otherwise a session could direct datagrams to everyone. The port
   reserves 0.x.y.z for secure addresses. */
static bool port_can_name_machine(BYTE first)
{
	return first != 0 && first < 224;
}

bool port_is_machine(const XNADDR *address)
{
	return port_can_name_machine(((const BYTE *)address)[0]);
}

/* the association a new peer may take when there is no free one (above) */
static port_association *port_association_to_reuse(unsigned now)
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

/* the peer's association, made if there is none; key must point into
   port_keys. NULL when there is no room */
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
static const BYTE *port_address_at(const XNADDR *address, int index)
{
	const BYTE *bytes = (const BYTE *)address;
	return index == 0 ? bytes : index <= PORT_NET_OTHERS ? bytes + port_address_others + 4 * (index - 1) : NULL;
}

/* whether a console address names this host address */
static bool port_names_host(const XNADDR *address, const unsigned char *host)
{
	const BYTE *named;
	for (int i = 0; (named = port_address_at(address, i)) != NULL; i++)
		if (memcmp(host, named, 4) == 0)
			return true;
	return false;
}

/* Notes that a datagram goes to the peer. port_does_not_answer measures how long
   this copy has been sending without an answer. After a pause in the sending of
   port_association_silence that time begins anew, since the peer had no reason
   to say anything in the pause. */
void port_sent_to(port_association *entry)
{
	unsigned now = port_net_milliseconds();
	entry->used_time = now;
	if (entry->status == port_idle)
	{
		entry->status = port_pending;
		entry->contact_time = entry->probe_time = now;
	}
	if (!entry->unanswered || now - entry->unanswered_to >= port_association_silence)
		entry->unanswered_from = now;
	entry->unanswered = true;
	entry->unanswered_to = now;
}

/* ---- the copies heard ----
   Every copy of the port that a plain datagram or a hello came from (a hello
   is the port's own word that a copy is here, online_probes.cpp):
   its console address and where it came from. A search or an answer
   goes to each of them as well, on its own, since many a home's router, a
   wireless one above all, hands a broadcast on one way only, or not at
   all, and a second copy on one PC has ports of its own that a broadcast
   does not reach. They get broadcasts for port_neighbor_time after they
   are last heard. The oldest gives way to a new one.
   Nothing proves who sent such a datagram. So a machine heard from a second
   address is one more entry and leaves the first as it is: a stranger that
   says hello in another's name takes nothing from it. */
struct port_neighbor
{
	bool used;
	XNADDR address;
	unsigned char source[4];
	unsigned time;                         /* the host's clock at the last datagram */
	DWORD run, last_run;                   /* the marks of its run now and of the one before it (port_run_place) */
};

const unsigned port_neighbor_time = 600000;       /* milliseconds */
static port_neighbor port_neighbors[port_neighbor_room];

bool port_same_machine(const XNADDR *a, const XNADDR *b)
{
	return memcmp((const BYTE *)a + port_address_copy, (const BYTE *)b + port_address_copy, port_address_copy_size) == 0;
}

/* the machine as it is heard from this host address */
static port_neighbor *port_find_neighbor(const XNADDR *address, const unsigned char *source)
{
	for (int i = 0; i < port_neighbor_room; i++)
		if (port_neighbors[i].used && port_same_machine(&port_neighbors[i].address, address) &&
			memcmp(port_neighbors[i].source, source, 4) == 0)
			return &port_neighbors[i];
	return NULL;
}

/* whether an address is this PC's, near it, or one the settings name */
static bool port_is_here(int place)
{
	return place == PORT_NET_PLACE_OWN || place == PORT_NET_PLACE_NEAR || place == PORT_NET_PLACE_NAMED;
}

static void port_lose_connection(port_association *entry);

/* Notes in which run of its program a machine is, as a datagram from PLACE says.
   With a mark that none of the machine's places has told of its program was started
   again. A channel that is still open belongs to a run that ended without a word. It is
   lost then, so that the game lets the old player go at once and the machine can join
   again. The new run counts its datagrams from 1, so the counts of the old one go too.
   A datagram of the run before may still come behind the first of the new one, since the
   two sockets are read one after the other. It says nothing. */
static void port_note_run(port_neighbor *place, bool is_new, const XNADDR *sender)
{
	const DWORD run = port_read_le32((const BYTE *)sender + port_run_place);
	bool had_another = !is_new;
	if (!is_new && (run == place->run || run == place->last_run))
		return;
	place->last_run = is_new ? run : place->run;
	place->run = run;
	for (int i = 0; i < port_neighbor_room; i++)
	{
		const port_neighbor *other = &port_neighbors[i];
		if (other == place || !other->used || !port_same_machine(&other->address, sender))
			continue;
		if (other->run == run || other->last_run == run)
			return;
		had_another = true;
	}
	for (int i = 0; i < port_association_room && had_another; i++)
	{
		port_association *entry = &port_associations[i];
		if (!port_same_machine(&entry->address, sender) || !port_source_fits(&entry->address, place->source))
			continue;
		entry->last_message = entry->last_close = port_send_mark();
		if (entry->status == port_connected)
			port_lose_connection(entry);
	}
}

/* Records another copy at the IPv4 address its datagram comes from.
   Returns true only when it adds an entry. It updates the time on an
   existing entry and returns false. It also returns false if this machine
   has no address, the sender names no machine or names this copy, or the
   source address is neither local, nearby nor listed in the settings.
   Replies go to the source address. Each address gets as many entries
   as a PC can have copies that choose their own ports. Otherwise someone
   could have each answer sent to the same address 32 times. */
bool port_heard(const XNADDR *sender, const port_net_address *from)
{
	XNADDR own;
	if (from->family != PORT_NET_FAMILY_IPV4 || !port_is_machine(sender) || !port_own_address(&own) ||
		port_same_machine(sender, &own) || !port_is_here(port_net_place(from->address)))
		return false;
	unsigned now = port_net_milliseconds();
	port_neighbor *entry = port_find_neighbor(sender, from->address);
	bool is_new = !entry;
	if (is_new)
	{
		/* a free place, or that of the copy silent for longest: among those
		   heard from this address when it has all its places */
		port_neighbor *oldest = NULL;
		int there = 0;
		entry = &port_neighbors[0];
		for (int i = 0; i < port_neighbor_room; i++)
		{
			port_neighbor *other = &port_neighbors[i];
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
		entry->address = *sender;
		memcpy(entry->source, from->address, 4);
		port_net_report_heard(from->address, port_address_base(sender));
	}
	entry->time = now;
	port_note_run(entry, is_new, sender);
	return is_new;
}

/* Returns true if this copy has kept sending for port_association_silence and the peer has not answered. */
static bool port_does_not_answer(const port_association *entry)
{
	return entry->unanswered && entry->unanswered_to - entry->unanswered_from >= port_association_silence;
}

/* Returns true if the peer is still where its last datagram came from. Either that
   datagram is recent, or the game needs the peer, the peer has not stopped
   answering, and its plain datagrams or hellos still come from there. */
static bool port_is_there(const port_association *entry)
{
	unsigned now = port_net_milliseconds();
	if (!entry->secure || !entry->heard)
		return false;
	if (now - entry->heard_time < port_association_silence)
		return true;
	if (!entry->asked || port_does_not_answer(entry))
		return false;
	const port_neighbor *copy = port_find_neighbor(&entry->address, entry->source);
	return copy && now - copy->time < port_association_hello;
}

/* Returns true if the source address passes the check of every peer that is there.
   Such a peer checks the sender if their console addresses match, or if the game
   asks for that peer and their names match. The source must be the peer's last
   source address or one of the host addresses in the peer's console address. */
bool port_source_fits(const XNADDR *sender, const unsigned char *source)
{
	for (int i = 0; i < port_association_room; i++)
	{
		const port_association *entry = &port_associations[i];
		bool itself = memcmp(&entry->address, sender, sizeof(*sender)) == 0;
		/* (port_is_there comes last, since it asks for the time) */
		if ((itself || (entry->asked && port_same_name(&entry->address, sender))) && memcmp(source, entry->source, 4) != 0 &&
			!port_names_host(&entry->address, source) && port_is_there(entry))
			return false;
	}
	return true;
}

/* ---- the ways to a machine ----
   port_ways, below, lists the host addresses, each with the port, that a
   datagram for a machine's game port goes to. It returns how many there are,
   at most port_way_room, which is the room that ways must have. It returns 0
   when there are none, or when the port plus the machine's base is past 65535.
   While the machine is heard under a session's key, the only way is the
   address its datagrams come from. Before that, or when it has been silent
   for port_way_fresh, the ways are each address it may have here:
   the last it was heard from, those its console address names that are
   here, near this PC or named in the settings, and those a plain datagram
   or hello in its name came from.
   Which of them is the right one is not known then: a virtual machine's
   network has the same addresses on every PC, and the mark (port_mark_of)
   keeps a datagram that comes to the wrong one from being taken. With none
   of those, the first address of all, if it is another network's, and the
   system finds the way or does not. This machine itself is sent to over the
   loopback interface alone */
const unsigned port_way_fresh = 3000;             /* milliseconds */

/* whether the machine may have an address that it names: one of this PC's
   own is another's only when that is a second copy here, with other ports */
static bool port_may_be_at(const XNADDR *address, const BYTE *named)
{
	if (!port_can_name_machine(named[0]))
		return false;
	unsigned own_base = 0;
	int place = port_net_place(named);
	port_net_title(NULL, &own_base);
	return port_is_here(place) && (place != PORT_NET_PLACE_OWN || port_address_base(address) != own_base);
}

/* one more way, unless it is there already or there is no room; how many there are now */
static int port_add_way(port_net_address *ways, int count, const void *host)
{
	for (int i = 0; i < count; i++)
		if (memcmp(ways[i].address, host, 4) == 0)
			return count;
	if (count == port_way_room)
		return count;
	memset(&ways[count], 0, sizeof(ways[count]));
	ways[count].family = PORT_NET_FAMILY_IPV4;
	memcpy(ways[count].address, host, 4);
	return count + 1;
}

int port_ways(const XNADDR *address, unsigned game_port, port_net_address *ways)
{
	const port_association *entry = port_find_peer(address);
	bool heard = entry && entry->heard, sure = heard && port_net_milliseconds() - entry->heard_time < port_way_fresh;
	const BYTE *named;
	XNADDR own;
	int count = 0;
	if (port_own_address(&own) && memcmp(address, &own, sizeof(own)) == 0)
	{
		DWORD loopback = port_loopback();
		count = port_add_way(ways, count, &loopback);
		sure = true;
	}
	if (heard)
		count = port_add_way(ways, count, entry->source);
	for (int i = 0; !sure && (named = port_address_at(address, i)) != NULL; i++)
		if (port_may_be_at(address, named))
			count = port_add_way(ways, count, named);
	for (int i = 0; !sure && i < port_neighbor_room; i++)
		if (port_neighbors[i].used && port_same_machine(&port_neighbors[i].address, address))
			count = port_add_way(ways, count, port_neighbors[i].source);
	if (!count && port_net_place((const BYTE *)address) == PORT_NET_PLACE_FAR)
		count = port_add_way(ways, count, address);
	for (int i = 0; i < count; i++)
	{
		port_write_be16(ways[i].port, game_port);
		if (!port_add_base(&ways[i], port_address_base(address)))
			return 0;
	}
	return count;
}

/* a key is released: each association used under it goes on under
   another key it was used under, and goes when there is none */
static void port_forget_key(const port_key *key)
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

/* Write one IPv4 destination and return true if the game port plus
   the base fits. As for a single peer, port zero stays zero. */
static bool port_write_broadcast_way(port_net_address *way, const unsigned char *host, unsigned game_port, unsigned base)
{
	memset(way, 0, sizeof(*way));
	way->family = PORT_NET_FAMILY_IPV4;
	memcpy(way->address, host, 4);
	port_write_be16(way->port, game_port);
	return port_add_base(way, base);
}

/* Everywhere a datagram for everybody goes: to each address and base of
   port_net_broadcast, and to each copy heard lately where it was heard,
   at the game's port plus the base. How many ways, or -1 without a host
   address */
int port_everybody(unsigned game_port, port_net_address *ways)
{
	static port_net_way broadcasts[PORT_NET_WAYS_MAX];
	int count = port_net_broadcast(broadcasts, PORT_NET_WAYS_MAX), kept = 0;
	unsigned now = port_net_milliseconds();
	if (count < 0)
		return -1;
	for (int i = 0; i < count; i++)
		if (port_write_broadcast_way(&ways[kept], broadcasts[i].address, game_port, broadcasts[i].base))
			kept++;
	for (int i = 0; i < port_neighbor_room; i++)
	{
		const port_neighbor *entry = &port_neighbors[i];
		if (!entry->used || now - entry->time >= port_neighbor_time)
			continue;
		if (port_write_broadcast_way(&ways[kept], entry->source, game_port, port_address_base(&entry->address)))
			kept++;
	}
	return kept;
}

/* ---- start-up and clean-up (online_native.cpp) ---- */

/* the smaller of the number the game asks for and the room there is; 0 asks for the usual number */
static int port_capacity(DWORD asked, int usual, int room)
{
	return !asked ? usual : asked < (DWORD)room ? (int)asked : room;
}

void port_machines_start(DWORD keys, DWORD peers)
{
	port_key_capacity = port_capacity(keys, port_key_default, port_key_room);
	port_association_capacity = port_capacity(peers, port_association_default, port_association_room);
}

void port_machines_end(void)
{
	memset(port_keys, 0, sizeof(port_keys));
	port_net_keep(0);
	memset(port_associations, 0, sizeof(port_associations));
	memset(port_partings, 0, sizeof(port_partings));
	memset(port_neighbors, 0, sizeof(port_neighbors));
}

/* ---- keys ---------------------------------------------------------------
   transport_security_create_key 0x7a8a0 creates a key for a session it
   hosts. On success it sets the identifier's top four bits itself.
   It tries to register the identifier and key even if creation fails,
   so XNetCreateKey clears both if it cannot get random bytes.
   If either pointer is null, XNetCreateKey fails without writing either.
   transport_security_register_key
   0x7a920 registers it, or a peer's, and keeps it only on 0;
   online_upload_server_register 0xb3a70 does the same. No caller reads
   XNetUnregisterKey's result. The three go to the online service trace
   (online_host.h, PORT_ONLINE_TRACE): a key created is a session this
   copy hosts, so a run through the menus tells a game made from a game
   joined. */

static unsigned long port_keys_created;
static unsigned long port_keys_registered;
static unsigned long port_keys_unregistered;
static unsigned long port_peer_addresses;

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
		return 1;                      /* as many as the game asked for are in use */
	entry->uses = 1;
	entry->kid = *kid;
	port_net_keep(1);
	return 0;
}

/* Releases one registration of the key. Returns 0 on success or 1 if
   the identifier is missing or unregistered. The last release also
   drops associations that use no other registered key. */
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
   The game waits for a connected address before sending its join request.
   Ask first with a probe that older copies answer too (online_probes.cpp).
   The game's 12-byte XNetStartupParams carries no timeout override.
   Measure silence from the first request or the last answer. Looking up
   the address, sending again and hearing a broadcast do not buy more time. */
const unsigned port_connection_timeout = 130000;  /* milliseconds */
const unsigned port_first_answer = 10000;         /* for a peer that has not answered yet, as on the console */
const unsigned port_connection_retry = 250;
const unsigned port_connection_keepalive = 30000;

static void port_lose_connection(port_association *entry)
{
	entry->status = port_lost;
	entry->probe_id = 0;
}

static void port_check_timeout(port_association *entry, unsigned now)
{
	if ((entry->status == port_pending || entry->status == port_connected) &&
		now - entry->contact_time >= (entry->status == port_pending ? port_first_answer : port_connection_timeout))
		port_lose_connection(entry);
}

/* On each link poll, check requested connections for timeouts, retry
   pending requests and probe quiet peers. Two clients can play for
   minutes without sending each other game packets. */
void port_update_connections(void)
{
	unsigned now = port_net_milliseconds();
	for (int i = 0; i < port_association_room; i++)
	{
		port_association *entry = &port_associations[i];
		if (!entry->asked)
			continue;
		port_check_timeout(entry, now);
		if (entry->status == port_pending && now - entry->probe_time >= port_connection_retry)
			port_probe_connection(entry);
		else if (entry->status == port_connected && now - entry->contact_time >= port_connection_keepalive &&
			now - entry->probe_time >= port_connection_keepalive)
			port_probe_connection(entry);
	}
}

/* Mark the peer connected, record the contact time and cancel any probe.
   Even if the first packet arrives before the game asks for this peer,
   network_observer_answer_connect_request needs port_connected (2). */
void port_connected_to(port_association *entry)
{
	entry->status = port_connected;
	entry->contact_time = entry->used_time;
	entry->probe_id = 0;
}

/* A peer's game messages and its closes come in on two sockets, so the later
   one can be read first. A message sent before the last close must not open
   the channel again, and a close sent before the last message belongs to a
   visit that is over. The association keeps the send order of both.

   Tells whether a datagram was sent before the marked one. The numbers go
   round from 65535 to 1, so the shorter way decides. A mark counts for three
   seconds: after that the peer may have been started again. */
const unsigned port_mark_time = 3000;             /* milliseconds */

bool port_sent_before(const port_send_mark *mark, const port_net_frame *frame)
{
	unsigned number = port_read_le16(frame->sequence);
	unsigned ahead = (number + 65535 - mark->number) % 65535;
	return number && mark->number && ahead > 32767 && port_net_milliseconds() - mark->time < port_mark_time;
}

void port_mark_newest(port_send_mark *mark, const port_net_frame *frame)
{
	unsigned number = port_read_le16(frame->sequence);
	if (!number || port_sent_before(mark, frame))
		return;
	mark->number = number;
	mark->time = port_net_milliseconds();
}

/* Probe headers omit the other cards, so match the main address,
   port base and machine name, then check the source against the full address. */
void port_connection_message(const port_net_frame *frame, const port_net_address *from, DWORD probe_id)
{
	if (from->family != PORT_NET_FAMILY_IPV4 || !port_read_le32(frame->for_whom))
		return;
	for (int i = 0; i < port_association_room; i++)
	{
		port_association *entry = &port_associations[i];
		if (!entry->secure || memcmp(&entry->address, frame->sender, port_address_others) ||
			memcmp(&entry->kid, frame->kid, sizeof(entry->kid)) ||
			!port_source_fits(&entry->address, from->address))
			continue;
		if (frame->kind == PORT_NET_FRAME_CLOSE)
		{
			/* A close echoes no probe ID. Only take it from a known route. */
			bool legacy_pending = entry->status == port_pending && !port_read_le16(frame->sequence);
			bool known = port_names_host(&entry->address, from->address) ||
				(entry->heard && !memcmp(entry->source, from->address, 4)) ||
				port_find_neighbor(&entry->address, from->address);
			if (!known)
				continue;
			port_mark_newest(&entry->last_close, frame);
			if (!port_sent_before(&entry->last_message, frame) && (entry->status == port_connected || legacy_pending))
				port_lose_connection(entry);
			continue;
		}
		unsigned now = port_net_milliseconds();
		port_check_timeout(entry, now);
		if (probe_id && probe_id == entry->probe_id && !port_sent_before(&entry->last_close, frame))
		{
			if (entry->status == port_pending)
				port_mark_newest(&entry->last_message, frame);     /* it opens the channel as a message does */
			entry->used_time = now;
			port_connected_to(entry);
		}
	}
}

int __stdcall XNetConnect(IN_ADDR address)
{
	port_association *entry = port_find_secure(address.s_addr);
	if (!entry)
		return address.s_addr == port_loopback() ? 0 : 1;
	entry->asked = true;
	entry->used_time = port_net_milliseconds();
	port_check_timeout(entry, entry->used_time);
	if (entry->status == port_idle || entry->status == port_lost)
	{
		entry->status = port_pending;
		entry->contact_time = entry->used_time;
	}
	if (entry->status == port_pending && !entry->probe_id)
		port_probe_connection(entry);
	return 0;
}

/* Send a close to a pending or connected peer, stop probing and leave the address
   idle for other owners. Return 0 if the association exists, 1 otherwise.
   The observer can flush its last message after releasing the key. The
   saved route then lets us send a close even though we return 1. */
int __stdcall XNetUnregisterInAddr(IN_ADDR address)
{
	port_association *entry = port_find_secure(address.s_addr);
	if (!entry)
	{
		const port_parting *parting = port_find_parting(address.s_addr);
		if (parting)
			port_send_close(&parting->address, &parting->kid);
		return 1;
	}
	if (entry->status == port_pending || entry->status == port_connected)
		port_send_close(&entry->address, &entry->kid);
	entry->asked = false;
	entry->status = port_idle;
	entry->probe_id = 0;
	return 0;
}

DWORD __stdcall XNetGetConnectStatus(IN_ADDR address)
{
	port_association *entry = port_find_secure(address.s_addr);
	if (!entry)
		return address.s_addr == port_loopback() ? port_connected : port_idle;
	port_check_timeout(entry, port_net_milliseconds());
	return entry->status;
}

/* ---- addresses ----------------------------------------------------------
   - transport_title_address_update 0x7a9b0 asks for the title address until it
     gets one (0 is "pending", 1 "none"), keeps it whole
     (g_transport_and_bandwidth_globals.title_xnet_address) and, when the result
     has any of the bits 0x1c, keeps its host address byte-swapped as the
     transport's own address; transport_store_hardware_address 0x7ae70 keeps
     abEnet. The port's title address is its own console address
     (port_own_address) with XNET_GET_XNADDR_STATIC (0x1c, the union the game
     tests), or none.
   - transport_security_get_address 0x7adf0 turns a peer's console address
     and a registered key into the address it sends to, and network_session_join
     0x59e50 takes 127.0.0.1 from it as its own session: the machine's own
     console address gives 127.0.0.1, any other gives the peer's secure
     address (its association, made if there is none, now under this key).
     It fails for a key not registered, an address that names no one
     machine (port_is_machine), and when there is no room for another peer.
   - transport_security_resolve_address 0x7ab60 turns a sender's secure address
     back into the association's console address and key identifier, then looks
     for that key in the game's registry. network_observer_answer_connect_request
     compares the whole address with the channel's. XNetInAddrToXnAddr fails, clearing both, for
     any address that is not a known secure one. */

DWORD __stdcall XNetGetTitleXnAddr(XNADDR *address)
{
	XNADDR own;
	bool found = port_own_address(&own);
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
	if (port_own_address(&own) && memcmp(&own, address, sizeof(own)) == 0)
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

#endif
