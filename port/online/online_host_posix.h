/* port: the steps shared by online_host_posix.c and online_host_android.c,
   and the choices each makes for its own sockets and interfaces. */
#ifndef PORT_ONLINE_HOST_POSIX_H
#define PORT_ONLINE_HOST_POSIX_H

#include <ifaddrs.h>
#include <sys/socket.h>
#include "online_host_system.h"

/* Record the failure from errno and return -1. */
int port_net_fail_with_errno(void);

/* Send a prepared message and return the bytes sent after the header, or -1 on failure. */
int port_net_send_payload(int s, const struct msghdr *message, int flags);

/* List up to room IPv4 interfaces and return the count or -1 if the lookup fails. */
int port_net_posix_cards(struct port_net_card *cards, int room);

/* Fill card with the interface's four-byte IPv4 address (own), any mask
   in entry and the broadcast address computed from them. */
void port_net_copy_card(const struct ifaddrs *entry, const unsigned char *own, struct port_net_card *card);

/* Return 1 if this system treats the error as loss of the sending address or interface, else 0. */
int port_net_source_lost(int detail);

/* Send to the destination under this system's rules and return the payload byte count or -1 on failure. */
int port_net_send_message(int s, struct msghdr *message, const struct port_net_address *to);

/* Return 1 to accept the datagram from this sender or 0 to drop it. */
int port_net_accept_sender(const struct sockaddr *sender);

/* Fill card and return 1 for an accepted interface, or return 0 to skip it. */
int port_net_take_interface(const struct ifaddrs *entry, const unsigned char *own, struct port_net_card *card);

#endif
