/* port: the networking part of the console's system services header, as
   the game uses it: sockets, the secure network layer (addresses, key
   exchange, connections) and quality-of-service probes. The files named
   in port/online/online_native.h implement the native calls.
   port/online/online_offline.cpp answers them all without the native network.
   xtl.h includes this file at its end.

   Every layout and constant here was read from the game's own code: field
   offsets and widths from the matched functions named beside them (in our
   own build, which is byte-identical to retail for those functions), the
   constants from the values those functions compare against or pass.
   Fields the game never touches are padding named for their offsets.

   Calling convention: at every call site in the game's compiled code the
   arguments are pushed and the caller never takes them off the stack
   again, so every function here is __stdcall. (The few that take no
   arguments look the same either way; they are __stdcall for uniformity.)

   Offline, the port's stand-ins must answer as the notes beside each
   group say; read the callers named there before changing one. The
   native families (built with PORT_ONLINE_NATIVE) have a "Natively" note as well.

   Start at XNetGetEthernetLinkStatus in the note on the secure network
   layer. Its answer decides whether the game starts the transport and so
   reaches most of the other calls. */
#ifndef PORT_XTL_NET_H
#define PORT_XTL_NET_H

#include "xtl.h"

/* ---- sockets ---------------------------------------------------------- */

/* a 32-bit internet address (online_upload_server_describe 0xb3b70 prints s_addr
   as one dword; the game stores and compares it as a dword) */
typedef struct port_in_addr
{
	DWORD s_addr;
} IN_ADDR;

/* the game passes its own socket address structure (family, port,
   address; 0x10 bytes for IPv4, 0x1c for IPv6) cast to this, and never
   reads it through this name */
struct sockaddr;

/* the start-up data: transport_start_network_libraries zeroes 0x190 bytes and reads nothing */
typedef struct port_wsadata
{
	WORD port_unused00;
	BYTE port_unused02[0x190 - 2];
} WSADATA;

/* transport_start_network_libraries pushes 2 for MAKEWORD(2, 0): the first byte is the low one */
#define MAKEWORD(low, high) ((WORD)(((BYTE)(low)) | (((WORD)(BYTE)(high)) << 8)))

/* error codes (transport_endpoint_send_to 0xb5110 compares WSAGetLastError's result) */
#define WSAEWOULDBLOCK 0x2733
#define WSAEHOSTUNREACH 0x2751

/* address family, socket types and protocols (transport_endpoint_open_for_type 0xb53e0,
   transport_address_to_socket_address 0xb5470) */
#define AF_INET 2
#define SOCK_STREAM 1
#define SOCK_DGRAM 2
#define IPPROTO_TCP 6
#define IPPROTO_UDP 0x11
#define IPPROTO_VDP 0xfe       /* the console's voice-and-data datagrams */

/* socket options (transport_endpoint_option_name 0xb4da0, and the level
   transport_endpoint_get_option 0xb4e00 pushes) */
#define SOL_SOCKET 0xffff
#define SO_REUSEADDR 4
#define SO_BROADCAST 0x20
#define SO_LINGER 0x80
#define SO_SNDBUF 0x1001
#define SO_RCVBUF 0x1002

/* the non-blocking request (transport_endpoint_begin_connection 0xb51b0 pushes 0x8004667e) */
#define FIONBIO ((long)0x8004667e)

#ifdef __cplusplus
extern "C" {
#endif
int __stdcall WSAStartup(WORD version, WSADATA *data);
int __stdcall WSACleanup(void);
int __stdcall WSAGetLastError(void);
int __stdcall ioctlsocket(long s, long command, DWORD *argument);
int __stdcall closesocket(long s);
#ifdef __cplusplus
}
#endif

/* The game keeps a socket in a long and compares it with -1 (NONE); every
   call takes it back the same way. On success socket returns the socket,
   the others 0 or a count,
   and -1 on failure, with the reason from WSAGetLastError. These share
   their names with the host C library's own socket calls, so they keep
   C++ linkage: a native implementation then cannot replace the host's.
   Offline: no socket is ever opened, because the transport never starts
   (see XNetGetEthernetLinkStatus below). If asked, socket returns -1
   and transport_endpoint_open_for_type 0xb53e0 returns false.
   Natively: each is the host's socket call, and a socket is the host's
   number for it. WSAStartup returns 0. A non-blocking call with nothing
   to do yet, and a connection still being made, fail with
   WSAEWOULDBLOCK (transport_endpoint_receive, transport_endpoint_receive_from: try again;
   transport_endpoint_begin_connection: wait for the connection); no route gives
   WSAEHOSTUNREACH unless a known peer's datagram counts as lost
   while the machine still has a host address.
   An interruption reported to the game or an exhausted receive budget
   also gives WSAEWOULDBLOCK. On POSIX, select retries an interrupted poll.
   On Windows, a send that runs out of buffer space gives WSAEWOULDBLOCK.
   A down network or host counts as no route. Other failures give a
   host error number. The game's three kinds
   are taken (UDP, the voice-and-data kind as UDP, TCP), four options
   taking one number at SOL_SOCKET, FIONBIO, flags of 0
   and shutdown's 2; SO_LINGER (never used) and option 0x4001 (no host
   equivalent; transport_endpoint_begin_connection ignores the result) fail.
   Every game datagram natively carries the port's own header (the sender's
   console address and, to a peer, the key identifier, port/online/online_host.h).
   Plain headers omit the alternate addresses and mark the run. The port adds
   a base to the game's datagram ports 1000 to 1006, by default the first
   free set starting at base 30000. A datagram without the header is dropped,
   a sender's port is given less its base, and a peer's secure address
   (see XNetXnAddrToInAddr below) is sent to at the peer's host address.
   A datagram to 255.255.255.255 (the system link query, system_link_search_update
   0xb2ea0, and a host's answer, network_message_answer_search 0x93fa0, both on port
   1001 from a socket with SO_BROADCAST set) goes to the broadcast addresses
   and bases chosen by the port or its settings (port/docs/settings.md),
   and to recent neighbors still on record. The far end ignores duplicates
   while it remembers the packet. Broadcasts over the rate limit
   count as sent but are dropped. Streams carry no header and connect to
   ports as they are. */
long __stdcall socket(int family, int type, int protocol);
int __stdcall bind(long s, const struct sockaddr *address, int length);
int __stdcall connect(long s, const struct sockaddr *address, int length);
int __stdcall send(long s, const char *buffer, int length, int flags);
int __stdcall recv(long s, char *buffer, int length, int flags);
int __stdcall sendto(long s, const char *buffer, int length, int flags, const struct sockaddr *to, int to_length);
int __stdcall recvfrom(long s, char *buffer, int length, int flags, struct sockaddr *from, int *from_length);
int __stdcall setsockopt(long s, int level, int name, const char *value, int length);
int __stdcall getsockopt(long s, int level, int name, char *value, int *length);
int __stdcall shutdown(long s, int how);           /* the game passes 2: both directions */

/* byte order (connection setup in http_connection.cpp) */
DWORD __stdcall htonl(DWORD value);
WORD __stdcall htons(WORD value);

/* Waiting on sockets: transport_endpoint_test_connection 0xb52b0 is the
   only user. Its sets are a count followed by 64 sockets (0x104 bytes;
   FD_SET appends a socket that is not already there while the count is
   below 64), its time limit is two zero longs, and it passes 0 for the
   first argument of select, which the console ignores.
   If the host headers already define FD_SET, keep their sets.
   Otherwise use the port's sets, as in the C99 build of layout_test.c.
   The game's call must never reach POSIX select. Its first argument of 0
   tells POSIX to check no sockets, and the POSIX exception set reports
   urgent data where the game expects a failed connection. */
#include <stdlib.h>
#ifndef FD_SET
#define PORT_FD_CAPACITY 64
typedef struct port_fd_set
{
	DWORD port_count;
	long port_sockets[PORT_FD_CAPACITY];
} fd_set;
struct timeval
{
	long port_seconds;
	long port_microseconds;
};
int __stdcall port_fd_isset(long s, fd_set *set);
#define FD_SET(s, set) \
	do { \
		if ((set)->port_count < PORT_FD_CAPACITY && !port_fd_isset((long)(s), (set))) \
			(set)->port_sockets[(set)->port_count++] = (long)(s); \
	} while (0)
#define FD_ISSET(s, set) port_fd_isset((long)(s), (set))
int __stdcall select(int ignored, fd_set *read_set, fd_set *write_set, fd_set *error_set, const struct timeval *timeout);
#endif

/* ---- the secure network layer ----------------------------------------- */

/* a machine's address: 0x24 bytes (s_online_upload_server, whose size the
   game asserts, holds one at +0xa; online_upload_server_describe 0xb3b70 reads
   ina +0, inaOnline +4, wPortOnline +8, abEnet +0xa (6 bytes) and
   abOnline +0x10 (20 bytes)) */
typedef struct port_xnaddr
{
	IN_ADDR ina;
	IN_ADDR inaOnline;
	WORD wPortOnline;
	BYTE abEnet[6];
	BYTE abOnline[20];
} XNADDR;

/* the same 0x24 bytes under the name the address translation takes
   (online_upload_server_register 0xb3a70 casts an XNADDR to it) */
typedef XNADDR TSADDR;

/* a key's identifier, 8 bytes (s_online_upload_server +0x30); its first
   byte's top bit marks an online peer's key */
typedef struct port_xnkid
{
	BYTE ab[8];
} XNKID;

/* a key, 16 bytes (s_online_upload_server +0x3a) */
typedef struct port_xnkey
{
	BYTE ab[16];
} XNKEY;

/* After XNetCreateKey succeeds, transport_security_create_key 0x7a8a0
   keeps the low four bits of the first byte, adding 0x80 for an online
   peer and nothing for system link. */
#define XNET_XNKID_SYSTEM_LINK 0x00
#define XNET_XNKID_ONLINE_PEER 0x80

/* the start-up parameters: 12 bytes, every field one byte, written by
   transport_start_network_libraries 0x8d840 in this order at +0 to +0xb */
typedef struct port_xnet_startup_params
{
	BYTE cfgSizeOfStruct;
	BYTE cfgFlags;
	BYTE cfgPrivatePoolSizeInPages;
	BYTE cfgEnetReceiveQueueLength;
	BYTE cfgIpFragMaxSimultaneous;
	BYTE cfgIpFragMaxPacketDiv256;
	BYTE cfgSockMaxSockets;
	BYTE cfgSockDefaultRecvBufsizeInK;
	BYTE cfgSockDefaultSendBufsizeInK;
	BYTE cfgKeyRegMax;
	BYTE cfgSecRegMax;
	BYTE cfgQosDataLimitDiv4;
} XNetStartupParams;

/* what XNetGetTitleXnAddr returns (transport_title_address_update 0x7a9b0): 0 while the
   address is still pending, 1 when there is none, and otherwise flags of
   how it was obtained. The game tests only the union of the last three
   (test al, 0x1c), so each is declared as that union: the game's one test
   stays exact, and no split is invented. */
#define XNET_GET_XNADDR_PENDING 0x00
#define XNET_GET_XNADDR_NONE 0x01
#define XNET_GET_XNADDR_STATIC 0x1c
#define XNET_GET_XNADDR_DHCP 0x1c
#define XNET_GET_XNADDR_PPPOE 0x1c

/* the link-status bit the transport tests (transport_layer_create 0x8d690) */
#define XNET_ETHERNET_LINK_ACTIVE 0x01

/* Each of these returns 0 on success unless noted; arguments the game
   always passes as 0 are declared DWORD.

   Offline, from the callers:
   - XNetGetEthernetLinkStatus returns 0 (no link). transport_update
     0x8d7e0 polls it every frame and starts the transport (transport_start_network_libraries:
     XNetStartup, WSAStartup, then XOnlineStartup) only when the link bit
     is set, so the start-up, clean-up, address, key, connection, socket and
     QoS calls are never reached, and sign-in never starts (online_logon_add_user
     needs the transport started).
   - XNetRandom does not wait for the transport: transport_get_random_bytes
     0x7ad80 uses it whenever the transport's globals are set up
     (transport_address_cache_initialize sets that flag at start-up, link or not), so
     callers reach it offline too (game ids, for
     example network_session_host_prepare_game when a session starts a game). It must fill
     all count bytes with random data: transport_get_random_identifier 0x7ad50 asks again
     until the 8 bytes are not all zero, so a stand-in that leaves zeros
     never returns. The result is not read; return 0.
   - XNetGetTitleXnAddr returns XNET_GET_XNADDR_NONE if it is ever called
     (only after the transport starts): network_session_host 0x59bd0 then
     refuses every networked mode and keeps the local one (mode 0), which
     makes no key, address or connection call.
   - The key, address and connection calls, if a networked mode is ever
     reached: return nonzero (failure); transport_security_register_key
     0x7a920 and its callers then give up on that session.
     transport_security_create_key 0x7a8a0 tries registration even when
     XNetCreateKey fails, so failure should clear the identifier and key.

   Natively (everything here but XNetTsAddrToInAddr, which stays as it is
   offline: there is no online service; the QoS calls have their own note
   below):
   - XNetGetEthernetLinkStatus returns XNET_ETHERNET_LINK_ACTIVE when the
     port has a host address (its settings: PORT_ONLINE_ADDRESS, or that
     of a running interface that is not the loopback one) and port_is_taken
     reports no conflict, otherwise 0. XNetStartup takes the key and
     peer counts (cfgKeyRegMax 8, cfgSecRegMax 40), reads the settings
     again and returns 0; XNetCleanup drops every key and peer and
     returns 0.
   - XNetGetTitleXnAddr: the machine's console address and
     XNET_GET_XNADDR_STATIC, or NONE without a host address. The address
     is the host address (ina), 0 (inaOnline), the port base in network
     order (wPortOnline), and abEnet, the game's own name for the machine
     (transport_store_hardware_address 0x7ae70), which must differ between copies of the port
     that reach each other: two PCs can have a card with the same address
     (a virtual machine's), so the name is made from the cards' hardware
     addresses and the base, and from the address and the base when a
     setting gives the address. Without that setting the first 16 bytes of
     abOnline hold up to four other addresses for peers that cannot reach
     the first. The game copies and compares them whole and describes them
     (online_upload_server_describe 0xb3b70).
   - The game requires a peer's secure address to start with byte 0
     (transport_address_to_secure_xnet_ip 0x7aec0). Sessions using local addresses
     accept any nonzero IPv4 address. The game treats 127.0.0.1 as its own
     (network_session_join 0x59e50, network_observer_answer_connect_request). XNetXnAddrToInAddr needs a
     registered key. It gives 127.0.0.1 for the machine's own console
     address. For another machine, the first byte of its host address
     must be between 1 and 223. The port gives each peer a secure
     address of its own, 0.x.y.z, under the registered key. The game asks
     for 40 peers. The port allows up to 64. A new peer needs a free or
     reusable slot. XNetInAddrToXnAddr turns a secure address back into the peer's
     console address and key identifier, as transport_security_resolve_address 0x7ab60 needs,
     and fails (clearing both) for anything else. A peer the port has only
     received from is known from the header of its datagrams, when its key
     is registered here.
   - XNetCreateKey fills the identifier and key from the host's random
     source (transport_security_create_key then sets the identifier's top
     bits). XNetRegisterKey keeps up to 8 distinct key identifiers and
     counts registrations of each, since two of the game's entries may hold
     the same one. XNetUnregisterKey releases one registration (the last
     drops peers using no other key) and fails for a key not
     registered (no caller reads it).
   - XNetConnect returns 0 for a known peer. An idle or lost channel
     becomes pending and sends a probe. XNetGetConnectStatus reports
     idle (0), pending (1), connected (2) or lost (3). A matching reply
     or secure game packet can connect unless it predates a close.
     A current close from a known route ends an open channel. While
     pending, only a close without a sequence number can do so.
     The channel is lost after ten seconds without a first answer or
     130 seconds of silence on an open channel. Loopback always
     connects immediately. For an unknown address XNetConnect
     returns 1 and the status is idle.
   - XNetUnregisterInAddr sends a close notice for a pending or connected
     channel, leaves the address idle for other sessions and returns 0.
     It returns 1 if the association is gone, even when a recently
     released key left a route for the close notice. */
#ifdef __cplusplus
extern "C" {
#endif
int __stdcall XNetStartup(const XNetStartupParams *parameters);
int __stdcall XNetCleanup(void);
DWORD __stdcall XNetGetEthernetLinkStatus(void);            /* flags, see above */
DWORD __stdcall XNetGetTitleXnAddr(XNADDR *address);        /* flags, see above */
int __stdcall XNetRandom(BYTE *buffer, DWORD count);
int __stdcall XNetCreateKey(XNKID *kid, XNKEY *key);
int __stdcall XNetRegisterKey(const XNKID *kid, const XNKEY *key);
int __stdcall XNetUnregisterKey(const XNKID *kid);
int __stdcall XNetXnAddrToInAddr(const XNADDR *address, const XNKID *kid, IN_ADDR *result);
int __stdcall XNetInAddrToXnAddr(IN_ADDR address, XNADDR *result, XNKID *kid);
int __stdcall XNetTsAddrToInAddr(const TSADDR *address, DWORD service, const XNKID *kid, IN_ADDR *result);
int __stdcall XNetConnect(IN_ADDR address);
int __stdcall XNetUnregisterInAddr(IN_ADDR address);
/* Gives the state of the connection to a secure address: 0 idle, 1 pending,
   2 connected, 3 lost (transport_security_get_connect_status 0x7acf0 maps
   them to the game's own states). Only 2 lets a peer's connection request
   through (network_observer_answer_connect_request 0x785d0), so offline any
   other value will do. */
DWORD __stdcall XNetGetConnectStatus(IN_ADDR address);
#ifdef __cplusplus
}
#endif

/* ---- quality-of-service probes ---------------------------------------- */

/* one target's result: 0x18 bytes (qos_target_result 0x7b7b0 and
   qos_target_status 0x7b720) */
typedef struct port_xnqosinfo
{
	BYTE bFlags;
	BYTE port_unused01;
	WORD cProbesXmit;
	WORD cProbesRecv;
	WORD cbData;
	BYTE *pbData;
	WORD wRttMinInMsecs;
	WORD wRttMedInMsecs;
	DWORD dwUpBitsPerSec;
	DWORD dwDnBitsPerSec;
} XNQOSINFO;

/* bFlags (the same two functions) */
#define XNET_XNQOSINFO_COMPLETE 0x01
#define XNET_XNQOSINFO_TARGET_CONTACTED 0x02
#define XNET_XNQOSINFO_TARGET_DISABLED 0x04
#define XNET_XNQOSINFO_DATA_RECEIVED 0x08
#define XNET_XNQOSINFO_PARTIAL_COMPLETE 0x10

/* a probe's results: the target count at +0 (read by session_search_lists.cpp),
   the count still pending at +4 (qos_is_complete 0x7b6c0) and one entry
   per target from +8 */
typedef struct port_xnqos
{
	DWORD cxnqos;
	DWORD cxnqosPending;
	XNQOSINFO axnqosinfo[1];
} XNQOS;

/* XNetQosListen's last argument (network_session_set_key 0x5fb00 passes 1,
   network_session_release_key 0x5fb60 passes 0x10; session_listing_update_probe_reply also
   passes 5 and 9: flag 1 with its own k_probe_listen_set_data, 4, or
   k_probe_listen_set_bandwidth, 8) */
#define XNET_QOS_LISTEN_ENABLE 0x01
#define XNET_QOS_LISTEN_RELEASE 0x10

/* The game makes QoS calls only after the transport starts, so it makes
   none offline (see g_transport_and_bandwidth_globals.are_qos_attempts_available,
   network_qos.cpp and network_session_set_key). If
   one is: XNetQosLookup and XNetQosServiceLookup return nonzero, and the
   game then reads no result and keeps its QoS handle at NONE (qos_lookup
   0x7b4c0, qos_service_lookup 0x7b5e0); XNetQosListen fails, so
   session_listing_update_probe_reply leaves listening off. XNetQosRelease returns 0.

   Natively, XNetQosServiceLookup returns 0 with a completed result for
   one target. There is no online service, so the target is not contacted
   and nothing is pending. The call returns 1 if the result pointer is
   missing or the port cannot allocate a result. A nonzero return would leave
   the handle at NONE, and online_logon_update_qos_probe 0x2bb04e would start the probe
   again every frame of a connected sign-in; with this answer the game
   reads it as done, takes no measurement from it (qos_target_result
   0x7b7b0 needs the contacted flag) and releases it. For the others,
   each machine answers probes itself on the game port
   1002 (unused by the game) plus the port base. XNetQosListen keeps a
   listener per key. With a slot available, flag 1 starts it and returns
   0 even if the port is busy, as session_listing_update_probe_reply needs.
   Flag 4 sets the data to answer with, up to 0x3fc bytes (cfgQosDataLimitDiv4 0xff
   times 4, the size of that function's buffer). Flag 8 sets the rate.
   That function adds flag 1 to both, which makes 5 and 9. Flag 0x10 stops
   the listener. XNetQosLookup schedules up to 16
   probes per target over most of a second. network_observer_channel_update_qos_lookup
   0x77480 asks for 8. A request for zero probes asks for data alone
   (session_state_joining_update_lookup 0x6f4b0). The port makes up to eight
   attempts. The first accepted reply other than "later" ends the request.
   After the last attempt, the port waits only for replies to probes it
   sent successfully, up to the time limit.
   If the lookup cannot start, the call returns 1 and clears the result
   pointer if supplied. On success it returns 0 with a result whose
   fields fill in as the answers are read on link polls and during
   lookups and listens. A target completes if its address or key id
   is missing, its address is unusable, the first send fails, the data
   request is settled, all rounds have run and all sent probes have
   answers, or 2 seconds elapse. session_state_joining_update_lookup waits
   for cxnqosPending to reach 0 with no limit of its own. The round trips count from
   a probe's sending to the frame its answer is read in; the rates are the
   lookup's own (up) and the listener's or, if zero, the lookup's (down).
   The port measures no bandwidth. XNetQosRelease frees a result (0), and returns 1
   for one it did not hand out. */
#ifdef __cplusplus
extern "C" {
#endif
int __stdcall XNetQosListen(const XNKID *kid, const BYTE *data, DWORD size, DWORD bits_per_second, DWORD flags);
int __stdcall XNetQosLookup(DWORD count, const XNADDR **addresses, const XNKID **kids, const XNKEY **keys,
	DWORD zero4, DWORD zero5, DWORD zero6, DWORD probes, DWORD bits_per_second, DWORD zero9,
	DWORD zero10, XNQOS **result);
int __stdcall XNetQosServiceLookup(DWORD zero0, DWORD zero1, XNQOS **result);
int __stdcall XNetQosRelease(XNQOS *qos);
#ifdef __cplusplus
}
#endif

#endif
