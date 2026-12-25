/* port: what is between the files of the native networking's host side. The
   shared part (online_host.c) keeps the port's settings and the worse link;
   one part for each kind of host (online_host_posix.c,
   online_host_windows.c) carries the socket calls out and knows the host's
   error numbers, its interfaces and its random source; the headset is
   voice_headset.c. Host code; nothing but those files includes this.

   Every socket call of online_host.h that is not named here is defined
   by the host's part directly (open, connect, send and receive on a
   stream, the options, shutdown, blocking or not, random bytes).

   What the game's callers need from a host's part (they are named in
   online_sockets.cpp):
   - a socket that is waiting (a non-blocking read with nothing there, or a
     connection still being made) fails with the reason WOULD_BLOCK; the
     game then tries again later or waits for the connection;
   - no route to the peer is UNREACHABLE; every other failure is OTHER;
   - a connection attempt that failed shows in a wait's error set, and one
     that worked in its write set;
   - writing to a connection the peer has closed fails; it never stops the
     program (the host would otherwise send a signal). */
#ifndef PORT_ONLINE_HOST_SYSTEM_H
#define PORT_ONLINE_HOST_SYSTEM_H

#ifdef PORT_ONLINE_NATIVE

#include "online_host.h"

/* ---- the shared part, for the host's ---- */

/* records the calling thread's failure and returns -1; a detail of 0
   becomes the host's number for a wrong argument */
int port_net_record(int reason, int detail);

/* ---- the settings, for the shared part and the headset ---- */

/* sees to it that the settings are read (online_host.c), the headset's among
   them, which voice_headset.c reads */
void port_net_know_settings(void);
void port_voice_read_settings(void);

/* ---- the host's part, for the shared one ---- */

/* the calling thread's last failure, kept for each thread */
void port_net_host_set_last(int reason, int detail);
int port_net_host_last_reason(void);
int port_net_host_last_detail(void);

/* the host's error numbers for a wrong argument and for a call that
   would have to wait */
int port_net_host_invalid(void);
int port_net_host_would_wait(void);

/* one of the host's error numbers in words, for a message (at most size
   bytes, the zero included) */
void port_net_host_error_text(int detail, char *text, int size);

/* closes the host's socket: 0, or -1 with the failure recorded */
int port_net_host_close(int s);

/* A fresh socket used to choose a base must have the port to itself. */
int port_net_host_bind(int s, const struct port_net_address *address, int choosing);

/* a datagram with the port's header in front (online_host.h's
   port_net_send_frame and port_net_receive_frame, the arguments already
   checked but for the address). With no_wait the read never waits,
   whatever the socket's own way: nothing there is a failure with the
   reason WOULD_BLOCK. */
int port_net_host_send_frame(int s, const struct port_net_frame *frame, const void *buffer,
	int length, const struct port_net_address *to);
int port_net_host_read_frame(int s, struct port_net_frame *frame, void *buffer,
	int length, struct port_net_address *from, int no_wait);

/* online_host.h's port_net_wait on the host's sockets alone */
int port_net_host_wait(int count, const int *sockets, const unsigned char *wanted,
	unsigned char *ready, int milliseconds);

/* 1 for a datagram socket, 0 for any other; 1 for a socket that does not
   wait, 0 for one that does */
int port_net_host_is_datagram(int s);
int port_net_host_is_nonblocking(int s);

/* What an interface is worth as the first of the machine's addresses, from
   its own address, whether it can broadcast, and whether it is the one the
   system sends to far hosts from; the first of the best is taken. (A
   search for games goes out on all of them, and the machine's others are
   told beside this one, so another machine finds it by any.) One that
   cannot broadcast (a private network's
   tunnel) comes last, though the system may send everything through it;
   then the way out, which is not a virtual machine's network; then an
   address that was given, before one an interface gave itself
   (169.254.x.y) */
static __inline int port_net_interface_worth(const unsigned char *own, int broadcasts, int way_out)
{
	return 1 + !(own[0] == 169 && own[1] == 254) + 2 * way_out + 4 * broadcasts;
}
/* A network card with an IPv4 address that is up (on a POSIX host: and
   running) and is not the loopback one. The broadcast address is worked
   out from the mask, and is zeros for one that cannot broadcast or whose
   network has no room for one */
struct port_net_card
{
	unsigned char address[4];
	unsigned char mask[4];
	unsigned char broadcast[4];
};
#define PORT_NET_CARDS_MAX 32

/* ---- the host's part ---- */
/* the cards, at most room of them: how many, or -1 when the host does not
   say */
int port_net_host_cards(struct port_net_card *cards, int room);
/* the address the system would send from to another one: 0 with it, or -1
   when there is no way there */
int port_net_host_way_to(const unsigned char *to, unsigned char *from);
/* the hardware addresses of the cards that have an IPv4 address, 6 bytes
   each, at most room of them: how many (0 when the host does not say) */
int port_net_host_hardware(unsigned char *addresses, int room);

/* ---- the shared part, over those ---- */
/* fills in a card's broadcast address from its other two and whether it
   can broadcast */
void port_net_card_broadcast(struct port_net_card *card, int broadcasts);
/* the address of the best card. 0 with it (4 bytes, network order), -1
   with none */
int port_net_host_scan(unsigned char *address);
/* 1 while a card holds address */
int port_net_host_holds(const unsigned char *address);
/* the broadcast address of the card that holds address, or
   255.255.255.255 when no card does or it has none */
void port_net_host_broadcast_of(const unsigned char *address, unsigned char *broadcast);

/* an IPv4 address in dotted form: 1 with the 4 bytes (network order)
   when the text is one, whole; 0 when not */
int port_net_host_ipv4(const char *text, unsigned char *address);

/* a number of this process, for the seed of the worse link's dice */
unsigned int port_net_host_process(void);
/* a pause of about a millisecond */
void port_net_host_pause(void);

#ifdef _WIN32
/* for tests (online_windows_test.c): one of the socket library's calls this
   host's part makes, by the library's name for it, handed to a stand-in of
   the test's from now on; the pointer it had goes to was (when given). 1
   when the call is one of them */
int port_net_host_stand_in(const char *name, void *call, void *was);
#endif

#endif /* PORT_ONLINE_NATIVE */

#endif
