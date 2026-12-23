/* port: what the host side of the native networking (online_host.c) asks
   of the host's system, one part for each kind of host: POSIX's is in
   online_host.c itself, Windows's in online_host_windows.c. The shared
   part keeps the port's settings, the worse link and the headset; a
   host's part carries the socket calls out and knows the host's error
   numbers, its interfaces and its random source. Host code; nothing but
   those two files includes this.

   Every socket call of online_host.h that is not named here is defined
   by the host's part directly (open, bind, connect, send and receive on a
   stream, the options, shutdown, blocking or not, random bytes). */
#ifndef PORT_ONLINE_HOST_SYSTEM_H
#define PORT_ONLINE_HOST_SYSTEM_H

#ifdef PORT_ONLINE_NATIVE

#include "online_host.h"

/* ---- the shared part, for the host's ---- */

/* records the calling thread's failure and returns -1; a detail of 0
   becomes the host's number for a wrong argument */
int port_net_record(int reason, int detail);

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

/* What an interface is worth to the port, from its own address, whether it
   can broadcast, and whether it is the one the system sends to far hosts
   from; the first of the best is taken. The search for system link games
   and its answers are broadcasts, so one that cannot (a private network's
   tunnel) comes last, though the system may send everything through it;
   then the way out, which is not a virtual machine's network; then an
   address that was given, before one an interface gave itself
   (169.254.x.y) */
static __inline int port_net_interface_worth(const unsigned char *own, int broadcasts, int way_out)
{
	return 1 + !(own[0] == 169 && own[1] == 254) + 2 * way_out + 4 * broadcasts;
}
/* the address of the best IPv4 interface that is up (on a POSIX host: and
   running) and is not the loopback one. 0 with it (4 bytes, network
   order), -1 with none */
int port_net_host_scan(unsigned char *address);
/* 1 while an interface that port_net_host_scan could take holds address */
int port_net_host_holds(const unsigned char *address);
/* the broadcast address of the interface that holds address, or
   255.255.255.255 when no interface does or it has none */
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
