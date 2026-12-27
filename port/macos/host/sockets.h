/* port/macos/host/sockets.h: the bit that compat.h gives the port's files as SOCK_CLOEXEC and that port_mac_socket
   (compat.c, which is built without compat.h) takes out of the kind again. The Mac's socket() has none. */
#ifndef PORT_MACOS_SOCKETS_H
#define PORT_MACOS_SOCKETS_H

#define PORT_MAC_SOCK_CLOEXEC 0x10000000

#endif
