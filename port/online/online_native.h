/* port: what is between the files of the native networking's game side
   (README.md, "The native families"):
   - online_native.cpp: start-up, clean-up and the link;
   - online_machines.cpp: the session keys, this machine's address, the
     others' and the ways to them;
   - online_sockets.cpp: the socket calls, and the header of a datagram;
   - online_probes.cpp: the quality-of-service probes, and the word that a
     copy is here.
   online_accounts.cpp and voice_engine.cpp need the host's clock and the
   two number helpers alone.

   They are built as game files, so each definition has the declaration and
   decorated name the game's objects use (port/platform/xtl_net.h, xonline.h,
   xhv.h). The host's sockets, clock and settings are reached through
   online_host.h. All callers run on the game's main loop. */
#ifndef PORT_ONLINE_NATIVE_H
#define PORT_ONLINE_NATIVE_H

#ifdef PORT_ONLINE_NATIVE

#include "xhv.h"       /* xonline.h, xtl_net.h and xtl.h come with it */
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
bool port_key_in_use(void);

/* how many keys and peers the game asks for, 0 for the usual number; and
   everything forgotten */
void port_machines_start(DWORD keys, DWORD peers);
void port_machines_end(void);

/* this machine's console address and port base; false (and a zero address)
   when the port has no host address */
bool port_own_address(XNADDR *address, unsigned *base_out);

unsigned port_address_base(const XNADDR *address);
bool port_is_machine(const XNADDR *address);
bool port_same_machine(const XNADDR *a, const XNADDR *b);
DWORD port_mark_of(const XNADDR *address);
DWORD port_loopback(void);
const int port_address_others = 0x10;      /* abOnline: where a console address names the machine's other cards */

/* a port in network order; and the port base added to an address's port */
unsigned port_port_get(const unsigned char *bytes);
void port_port_set(unsigned char *bytes, unsigned port);
bool port_add_base(port_net_address *plain, unsigned base);

/* a peer: a machine that the game sends to by a secure address of the port's */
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

/* one that went with its key, and still takes what the game sends to it for a moment */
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
bool port_source_fits(const XNADDR *sender, const unsigned char *source);

/* a datagram of another copy came from this host address: true when the copy is a new one */
bool port_heard(const XNADDR *sender, const port_net_address *from);

/* the host addresses a datagram goes to: for one machine, and for everybody */
const int port_way_room = 2 + PORT_NET_OTHERS;
const int port_neighbour_room = 32;
const int port_everybody_room = PORT_NET_WAYS_MAX + port_neighbour_room;
int port_ways(const XNADDR *address, unsigned game_port, port_net_address *ways);
int port_everybody(unsigned game_port, port_net_address *ways);

/* ---- the datagrams: online_sockets.cpp ---- */

/* a number of 4 bytes in a datagram or a file, the lowest first */
void port_put32(BYTE *bytes, DWORD value);
DWORD port_get32(const BYTE *bytes);

void port_frame_start(port_net_frame *frame, int kind, const XNKID *kid, const XNADDR *for_whom);
bool port_frame_ours(const port_net_frame *frame, const port_net_address *from);
bool port_frame_for_another(const port_net_frame *frame);
bool port_came_before(long s, const port_net_frame *frame);
int port_send_ways(int s, port_net_frame *frame, const char *buffer, int length, const port_net_address *ways, int count);

/* how long a socket is read at a time: so many milliseconds, and so many datagrams at least */
const unsigned port_read_time = 8;
const unsigned port_read_least = 64;
void port_read_anew(void);                 /* a new frame: every socket is read again */

/* what a stranger can make this machine send is limited: most at once,
   and one more for every time milliseconds */
struct port_allowance
{
	unsigned used;
	unsigned since;                        /* the host's clock when the last one came back */
};

bool port_allowed(port_allowance *allowance, unsigned most, unsigned time);
const unsigned port_broadcast_most = 32;
const unsigned port_broadcast_time = 50;

/* whether another program has one of the game's ports; and the ports asked for afresh */
bool port_is_taken(void);
void port_ports_anew(void);

/* ---- the probes: online_probes.cpp ---- */

/* the most data an answer may carry, 0 for the usual size; and every probe ended */
void port_probes_start(DWORD data_limit);
void port_probes_end(void);

/* once a frame: what waits is read, and what is due is sent */
void port_probes_run(void);
void port_hello(void);

#endif /* PORT_ONLINE_NATIVE */

#endif
