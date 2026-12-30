/* port: the steps shared by online_host_posix.c and online_host_android.c,
   and the choices each makes for its own sockets and interfaces. */
#ifndef PORT_ONLINE_HOST_POSIX_H
#define PORT_ONLINE_HOST_POSIX_H

#include <ifaddrs.h>
#include <sys/socket.h>
#include "online_host_system.h"

/* online_host_posix.c records errno, sends a prepared message and counts
   the payload bytes, and walks the host's list of IPv4 interfaces. */
int port_net_fail_with_errno(void);
int port_net_send_payload(int s, const struct msghdr *message, int flags);
int port_net_posix_cards(struct port_net_card *cards, int room);
void port_net_copy_card(const struct ifaddrs *entry, const unsigned char *own, struct port_net_card *card);

/* The desktop and the phone each decide which errors mean a lost source,
   how to send a datagram, which senders to accept and which cards to keep.
   port_net_take_interface fills in card and returns 1, or returns 0 to skip it. */
int port_net_source_lost(int detail);
int port_net_send_message(int s, struct msghdr *message, const struct port_net_address *to);
int port_net_accept_sender(const struct sockaddr *sender);
int port_net_take_interface(const struct ifaddrs *entry, const unsigned char *own, struct port_net_card *card);

#endif
