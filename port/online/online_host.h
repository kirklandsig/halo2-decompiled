/* port: the boundary between the port's native networking and the host's
   sockets. online_native.cpp (built as a game file is built) defines the
   console calls the game makes and translates the console's constants and
   address bytes into the plain forms below; online_host.c (built as host
   code) carries them out on the host's own sockets. Neither side sees the
   other's headers: the console's socket names and the host's are the same
   words with different values, so they cannot share a file.

   Every function here is a plain C call with the cdecl convention written
   out, since the port's compiler gives game files the fastcall default. Only
   ints, bytes and pointers cross the boundary, and the one structure has the
   same layout under the game's ABI and the host's (4-byte fields and byte
   arrays, nothing wider).

   Built only when PORT_ONLINE_NATIVE is defined; without it the port stays
   offline and online_offline.cpp answers every call. */
#ifndef PORT_ONLINE_HOST_H
#define PORT_ONLINE_HOST_H

#ifdef PORT_ONLINE_NATIVE

#define PORT_NET_CALL __attribute__((cdecl))

/* address families */
#define PORT_NET_FAMILY_IPV4 1
#define PORT_NET_FAMILY_IPV6 2

/* socket kinds */
#define PORT_NET_DATAGRAM 1
#define PORT_NET_STREAM 2

/* socket options the game reads or writes as one 4-byte number */
#define PORT_NET_OPTION_REUSE_ADDRESS 1
#define PORT_NET_OPTION_BROADCAST 2
#define PORT_NET_OPTION_SEND_BUFFER 3
#define PORT_NET_OPTION_RECEIVE_BUFFER 4

/* the reasons for a failure that the game tells apart */
#define PORT_NET_ERROR_NONE 0
#define PORT_NET_ERROR_WOULD_BLOCK 1   /* try again later; also a connection still being made */
#define PORT_NET_ERROR_UNREACHABLE 2   /* no route to the peer */
#define PORT_NET_ERROR_OTHER 3

/* what a wait asks of a socket, and what it found */
#define PORT_NET_READ 1
#define PORT_NET_WRITE 2
#define PORT_NET_ERROR 4

/* an address: the port and the address bytes in network byte order (4
   bytes for IPv4, 16 for IPv6), and IPv6's flow and scope words as the
   game stores them */
struct port_net_address
{
	int family;
	unsigned char port[2];
	unsigned char address[16];
	unsigned char unused[2];
	unsigned int flow;
	unsigned int scope;
};

#ifdef __cplusplus
extern "C" {
#endif

/* The calling thread's last failure: its reason (PORT_NET_ERROR_*) and the
   host's own error number for it, which is never 0. A failure the game side
   finds itself (a family or option the host has no counterpart for) is
   recorded with port_net_fail, which returns -1. */
int PORT_NET_CALL port_net_last_reason(void);
int PORT_NET_CALL port_net_last_detail(void);
int PORT_NET_CALL port_net_fail(int reason);

/* Sockets. A socket is a number of 0 or more; -1 is failure. Each call
   returns 0 (or a count) on success and -1 on failure, with the reason
   recorded. */
int PORT_NET_CALL port_net_socket(int family, int kind);
int PORT_NET_CALL port_net_close(int s);
int PORT_NET_CALL port_net_bind(int s, const struct port_net_address *address);
int PORT_NET_CALL port_net_connect(int s, const struct port_net_address *address);
int PORT_NET_CALL port_net_send(int s, const void *buffer, int length);
int PORT_NET_CALL port_net_receive(int s, void *buffer, int length);
int PORT_NET_CALL port_net_send_to(int s, const void *buffer, int length, const struct port_net_address *to);
int PORT_NET_CALL port_net_receive_from(int s, void *buffer, int length, struct port_net_address *from);
int PORT_NET_CALL port_net_set_option(int s, int option, int value);
int PORT_NET_CALL port_net_get_option(int s, int option, int *value);
int PORT_NET_CALL port_net_shutdown(int s);              /* both directions */
int PORT_NET_CALL port_net_set_nonblocking(int s, int on);

/* Waits up to milliseconds (-1: no limit) for any of count sockets to be
   ready as wanted[i] asks (PORT_NET_* bits); ready[i] gets what was found.
   Returns how many sockets are ready, or -1. */
int PORT_NET_CALL port_net_wait(int count, const int *sockets, const unsigned char *wanted,
	unsigned char *ready, int milliseconds);

/* count bytes from the host's random source; 0, or -1 if there is none */
int PORT_NET_CALL port_net_random(void *buffer, unsigned int count);

#ifdef __cplusplus
}
#endif

#endif /* PORT_ONLINE_NATIVE */

#endif
