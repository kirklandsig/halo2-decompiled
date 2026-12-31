/* port: what is between the files of the native networking's game side
   (docs/how_it_works.md):
   - online_native.cpp: start-up, clean-up and the link;
   - online_machines.cpp: the session keys, this machine's address, the
     others' and the ways to them;
   - online_sockets.cpp: the socket calls, and the header of a datagram;
   - online_probes.cpp: the quality-of-service probes, and the word that a
     copy is here.
   online_accounts.cpp also needs online_service_offline.cpp's port_online_note_call,
   and voice_engine.cpp needs online_bytes.h and port_allowed.

   They are built as game files, so each definition has the declaration and
   decorated name the game's objects use (port/platform/xtl_net.h, xonline.h,
   xhv.h). The host's sockets, clock and settings are reached through
   online_host.h. All callers run on the game's main loop. */
#ifndef PORT_ONLINE_NATIVE_H
#define PORT_ONLINE_NATIVE_H

#ifdef PORT_ONLINE_NATIVE

#include "xhv.h"       /* xonline.h, xtl_net.h and xtl.h come with it */
#include "online_bytes.h"
#include "online_host.h"
#include <stdlib.h>
#include <string.h>

/* ---- the machines: online_machines.cpp ---- */

/* a session's key, for as long as it has uses */
struct port_key
{
	DWORD uses;
	XNKID kid;
};

const int port_key_room = 8;               /* at most 8: port_association keeps a bit for each */
port_key *port_find_key(const XNKID *kid);
bool port_key_in_use(void);                /* true if any key is registered */

/* how many keys and peers the game asks for, 0 for the usual number; and
   everything forgotten */
void port_machines_start(DWORD keys, DWORD peers);
void port_machines_end(void);

/* Fills this machine's console address and returns true if the port has
   selected a host address. Otherwise it clears the address and returns false. */
bool port_own_address(XNADDR *address);

unsigned port_address_base(const XNADDR *address);
bool port_is_machine(const XNADDR *address);
bool port_same_machine(const XNADDR *a, const XNADDR *b);
DWORD port_mark_of(const XNADDR *address);
DWORD port_loopback(void);
const int port_address_others = 0x10;      /* abOnline: where a console address names the machine's other cards */
/* the four bytes after those, which no address uses: in the header of a search, its answer
   or a hello the mark of the sender's run (port_run_of_program), zeros from an older copy */
const int port_run_place = port_address_others + 4 * PORT_NET_OTHERS;

/* Adds the base to the port in place and returns true. Port 0 stays 0.
   If the sum exceeds 65535, returns false and leaves the port unchanged. */
bool port_add_base(port_net_address *plain, unsigned base);

/* transport_security_get_connect_status passes these four values through. */
enum port_connection_status
{
	port_idle = 0,
	port_pending = 1,
	port_connected = 2,
	port_lost = 3
};

/* one of a peer's datagrams: its number in the header and when it came */
struct port_send_mark
{
	unsigned number, time;
};

/* a peer: a machine that the game sends to by a secure address of the port's */
struct port_association
{
	DWORD secure;                          /* 0 when the entry is free */
	XNADDR address;
	XNKID kid;                             /* the key in use, another if the last was released */
	BYTE keys;                             /* those still registered that it was used under: a bit for each place in port_keys */
	bool asked;                            /* the game asked for it, not only a datagram, and has not dropped it */
	port_connection_status status;
	port_send_mark last_message, last_close;       /* an answer that opened the channel counts as a message */
	unsigned contact_time;                 /* first request while pending, last answer once connected */
	unsigned probe_time;                   /* last connection probe, including retries */
	DWORD probe_id;                        /* echoed by the peer, zero when no reply is due */
	bool heard;                            /* source and heard_time are set */
	unsigned char source[4];               /* the host address its last datagram came from */
	unsigned heard_time;                   /* the host's clock then */
	unsigned used_time;                    /* and at the last use of any kind */
	bool unanswered;                       /* any send attempt since the last accepted secure datagram from this peer */
	unsigned unanswered_from;              /* when the unanswered attempts began after the last long pause (port_sent_to) */
	unsigned unanswered_to;                /* and when this copy last tried to send */
};

/* Keeps a peer's address and key identifier briefly after the game
   releases its last key. The game still needs to send its closing
   message to that peer. */
struct port_parting
{
	DWORD secure;                          /* 0 when there is none */
	XNADDR address;
	XNKID kid;
	unsigned time;                         /* the host's clock when it went */
};

DWORD port_stored_address(const port_net_address *plain);
port_association *port_find_secure(DWORD address);
const port_parting *port_find_parting(DWORD address);
port_association *port_associate(const XNADDR *address, const port_key *key);
bool port_sent_before(const port_send_mark *mark, const port_net_frame *frame);
void port_mark_newest(port_send_mark *mark, const port_net_frame *frame);
bool port_source_fits(const XNADDR *sender, const unsigned char *source);
void port_sent_to(port_association *entry);
void port_connected_to(port_association *entry);
void port_update_connections(void);
void port_connection_message(const port_net_frame *frame, const port_net_address *from, DWORD probe_id);

/* a datagram of another copy came from this host address: true when the copy is new at this address */
bool port_heard(const XNADDR *sender, const port_net_address *from);

/* the host addresses a datagram goes to: for one machine, and for everybody */
const int port_way_room = 8;               /* the five a machine names, and some it was heard from */
const int port_neighbor_room = 32;
const int port_everybody_room = PORT_NET_WAYS_MAX + port_neighbor_room;
int port_ways(const XNADDR *address, unsigned game_port, port_net_address *ways);
int port_everybody(unsigned game_port, port_net_address *ways);

/* ---- the datagrams: online_sockets.cpp ---- */

void port_frame_start(port_net_frame *frame, int kind, const XNKID *kid, const XNADDR *for_whom);
bool port_frame_ours(const port_net_frame *frame, const port_net_address *from);
bool port_frame_for_another(const port_net_frame *frame);
bool port_came_before(long s, const port_net_frame *frame);
int port_send_ways(int s, port_net_frame *frame, const char *buffer, int length, const port_net_address *ways, int count);

/* how long a socket is read at a time: so many milliseconds, and so many datagrams at least */
const unsigned port_read_time = 8;
const unsigned port_read_least = 64;
void port_read_anew(void);                 /* a new frame: every socket may be read again */

/* Limits how often other machines can make this one send or play
   something. port_allowed returns true and spends one unit if any
   remain. Otherwise it returns false. The parameter capacity sets the
   capacity in units. The parameter refill_ms sets the number of milliseconds
   it takes to regain one unit. */
struct port_allowance
{
	unsigned used;
	unsigned since;                        /* the host's clock when the last one came back */
};

bool port_allowed(port_allowance *allowance, unsigned capacity, unsigned refill_ms);
const unsigned port_broadcast_most = 32;
const unsigned port_broadcast_time = 50;

/* port_is_taken returns true when a port conflict should keep the link
   down. It counts its calls, so only the game's poll of the link may call
   it. After a bind failure on a configured base, the first call still
   returns false so the game sees the link up before it tries to stop it.
   The second returns true even if the port is free by then.
   port_ports_anew clears the recorded bind failure for a fresh start. */
bool port_is_taken(void);
void port_ports_anew(void);

/* ---- the probes: online_probes.cpp ---- */

/* Ask a peer for a reply, or notify it that the local channel closed. */
void port_probe_connection(port_association *entry);
void port_send_close(const XNADDR *address, const XNKID *kid);

/* the most data an answer may carry, 0 for the usual size; and every probe ended */
void port_probes_start(DWORD data_limit);
void port_probes_end(void);

/* port_probes_run reads waiting datagrams, completes targets and sends
   probes that are due. The game polls the link every frame. A listen
   update or a new lookup also runs this work.
   port_hello sends this copy's announcement when due. The link poll
   calls it while the transport is on. */
void port_probes_run(void);
void port_hello(void);

#endif /* PORT_ONLINE_NATIVE */

#endif
