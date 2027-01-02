/* port: the boundary between the two sides of the port's networking and
   voice. The game's side (online_native.h) is built as a game file is and
   answers the calls that the game makes of its console. On the host's
   side, online_host.c reads the settings. Linux, the Mac and Android
   share online_host_posix.c for sockets. Android adds online_host_android.c
   and Windows uses online_host_windows.c. The headset is in voice_headset.c.
   On the Mac, port/macos/host/voice_off.c supplies the voice calls
   with no headset or voice playback. Without PORT_ONLINE_NATIVE,
   online_offline.cpp answers the network and voice calls and
   online_service_offline.cpp answers the online service calls.

   Start with "failures and sockets" for a network call. For the address
   and ports a copy uses, start with "the settings, and this machine",
   then see "broadcasts". The test settings for delay, loss and tracing
   follow. For voice, start with "the headset (voice)" and then see
   "the speakers".

   What the two sides keep to:
   - Neither includes the other's headers. The console's socket names and the
     host's are the same words with different values, so the game's side
     turns the console's constants and address bytes into the plain forms
     below.
   - Every function is a plain C call with the cdecl convention written out,
     since the port's compiler gives game files the fastcall default. Numbers,
     bytes and pointers cross, and every structure has the same layout on both
     sides: 4-byte fields and byte arrays, nothing wider.
   - The host's side never refers to a C name that the game's side defines
     (the sockets' start-up, clean-up, last error, close and control calls are
     five of them). Windows's socket library exports the same five, and a file
     that imported one would bring the system's function into the link beside
     the port's. So the Windows part looks every call up at run time
     (docs/how_it_works.md, "On Windows"). build_test.py checks this on both hosts. */
#ifndef PORT_ONLINE_HOST_H
#define PORT_ONLINE_HOST_H

#ifdef PORT_ONLINE_NATIVE

#define PORT_NET_CALL __attribute__((cdecl))

/* ---- addresses, kinds and reasons ---- */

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

/* ---- the header of a datagram ---- */

/* The header the port puts in front of every datagram it sends, so that
   the far end (another copy of the port) knows who sent it and under which
   key: the port's own stand-in for the console's secure layer. Bytes only,
   so both sides lay it out the same. A datagram without it, or one too
   short to hold it, is not the port's and is dropped.

   A machine can be reached through several cards. A search can also go
   out through several cards. When the port sends a datagram by more than
   one route, it sets again to 1. All copies carry the same number so the
   receiver can recognize duplicates. The port chooses a random number
   when it can. Otherwise it sets the low bit of the millisecond clock
   value and adds that value to the previous number.
   for_whom is a mark made from the name and base of the
   machine a datagram is for, and zeros in one for everybody: the same private
   address can belong to another PC on another of a machine's networks, and
   that PC has the session's key too. */
#define PORT_NET_FRAME_SIZE 60
#define PORT_NET_FRAME_PLAIN 1     /* sent to a host address or a broadcast */
#define PORT_NET_FRAME_SECURE 2    /* sent to a peer's secure address */
#define PORT_NET_FRAME_QOS_PROBE 3 /* a quality-of-service probe (online_probes.cpp) */
#define PORT_NET_FRAME_QOS_REPLY 4 /* and the answer to one */
#define PORT_NET_FRAME_HELLO 5     /* "a copy is here" (online_probes.cpp), nothing for the game */
#define PORT_NET_FRAME_CLOSE 6     /* the sender closed the channel to this peer */

struct port_net_frame
{
	unsigned char magic[4];        /* PORT_NET_MAGIC */
	unsigned char kind;            /* PORT_NET_FRAME_* */
	unsigned char again;           /* 1: sent more than once, each time with this number */
	unsigned char sequence[2];     /* send order of those that carry a key, low byte first, 1 to 65535 then 1 again. Zero in the others and from older copies */
	unsigned char number[4];       /* zeros in one that is sent once */
	unsigned char for_whom[4];
	unsigned char sender[0x24];    /* the sender's title address, as the game stores it; its other addresses in a secure one only */
	unsigned char kid[8];          /* the key ID of a secure datagram, probe, reply or close */
};

/* the first bytes of a datagram of the port's. The last one is the
   header's own number: a copy built from another state of the port, with
   another header, is told by it and named on the standard error, and its
   datagrams are dropped */
#define PORT_NET_MAGIC "por2"
#define PORT_NET_MAGIC_ANY 3       /* the bytes that every header has had */

/* ---- the port base ---- */

/* Game port p is host port p + base: the game's ports are 1000 to 1006, and a
   POSIX host keeps those below 1024 for its administrator. The usual base
   lies below the ports that a host hands out by itself. A second copy on one
   PC takes the next base, PORT_NET_PORT_BASE_STEP higher, and so on up to
   PORT_NET_PORT_BASES of them */
#define PORT_NET_PORT_FIRST 1000
#define PORT_NET_PROBE_PORT 1002
#define PORT_NET_PORT_LAST 1006
#define PORT_NET_PORT_BASE_DEFAULT 30000
#define PORT_NET_PORT_BASE_STEP 100
#define PORT_NET_PORT_BASES 4
#define PORT_NET_PORT_BASE_MOST (65535 - PORT_NET_PORT_LAST)   /* the game's last port plus this is 65535 */

#ifdef __cplusplus
extern "C" {
#endif

/* ---- failures and sockets ---- */

/* The calling thread's last failure: its reason (PORT_NET_ERROR_*) and the
   host's own error number for it, which is never 0. A failure the game side
   finds itself (a family or option the host has no counterpart for) is
   recorded with port_net_fail, which returns -1. */
int PORT_NET_CALL port_net_last_reason(void);
int PORT_NET_CALL port_net_last_detail(void);
int PORT_NET_CALL port_net_fail(int reason);
/* puts back a failure read with the two calls above */
void PORT_NET_CALL port_net_set_last(int reason, int detail);

/* Sockets. port_net_socket returns a number of 0 or more, or -1 on failure. Each other call
   returns 0 (or a count) on success and -1 on failure, with the reason
   recorded. */
int PORT_NET_CALL port_net_socket(int family, int kind);
int PORT_NET_CALL port_net_close(int s);
int PORT_NET_CALL port_net_bind(int s, const struct port_net_address *address);
/* Says on the standard error that the port could not bind the game's port
   game_port (address: the host's port, the base added), with the host's
   reason, read from the calling thread's last failure, which it leaves as
   it was. The game's side calls it for the game's ports and the port's own
   probe port. The game itself says nothing: it discards the reason for a failed
   bind (transport_endpoint_open_at_local_address 0xb4ed0), and
   network_link_open 0x92bf0 closes the link's other ports and keeps the link
   closed, with nothing on the screen.
   There is one line for as long as the same set of ports is refused for the
   same reason, however often they are tried, and one more once the port, or a
   whole set, is this copy's after all. */
void PORT_NET_CALL port_net_report_bind(unsigned game_port, const struct port_net_address *address);
/* how many such refusals this process has told of (for the tests) */
unsigned long PORT_NET_CALL port_net_bind_reports(void);
int PORT_NET_CALL port_net_connect(int s, const struct port_net_address *address);
int PORT_NET_CALL port_net_send(int s, const void *buffer, int length);
int PORT_NET_CALL port_net_receive(int s, void *buffer, int length);

/* Datagrams, each with the port's header in front. Sending returns the
   bytes of buffer sent; receiving fills frame and from and returns the
   bytes after the header put in buffer (more are cut off). A datagram too
   short for the header comes back with a zero frame and 0 bytes. */
int PORT_NET_CALL port_net_send_frame(int s, const struct port_net_frame *frame, const void *buffer,
	int length, const struct port_net_address *to);
int PORT_NET_CALL port_net_receive_frame(int s, struct port_net_frame *frame, void *buffer,
	int length, struct port_net_address *from);
/* Each of these four returns 0, or -1 on failure. option is one of
   PORT_NET_OPTION_*. port_net_get_option puts its value in *value. */
int PORT_NET_CALL port_net_set_option(int s, int option, int value);
int PORT_NET_CALL port_net_get_option(int s, int option, int *value);
int PORT_NET_CALL port_net_shutdown(int s);              /* both directions */
int PORT_NET_CALL port_net_set_nonblocking(int s, int on);

/* Waits up to milliseconds (-1: no limit) for any of count sockets to be
   ready as wanted[i] asks (PORT_NET_* bits); ready[i] gets what was found.
   Returns how many sockets are ready, or -1. A wait for no socket at all
   needs a limit. */
int PORT_NET_CALL port_net_wait(int count, const int *sockets, const unsigned char *wanted,
	unsigned char *ready, int milliseconds);

/* count bytes from the host's random source; 0, or -1 if there is none */
int PORT_NET_CALL port_net_random(void *buffer, unsigned int count);

/* the host's steady clock, in milliseconds (it wraps) */
unsigned int PORT_NET_CALL port_net_milliseconds(void);

/* ---- the settings, and this machine ---- */

/* port_net_title gives the address (4 bytes, network order) and the port base
   that this copy uses. It returns 0 with an address and -1 without one (the
   base is filled either way). port_net_reload has the settings read again at
   the next call. port_net_keep tells the port whether to hold on to its
   address: 1 while the game has a session, 0 when it has none.

   The port's network settings, from the environment:
   - PORT_ONLINE_ADDRESS: the host's IPv4 address to use, in dotted form,
     or "off" for none. Without it, the address of an interface that is up
     and is not the loopback one, preferring those that can broadcast, then
     the one the system sends to far hosts from (port_net_interface_worth,
     online_host_system.h). With no such interface there is no address.
     Android ignores PORT_ONLINE_ADDRESS and PORT_ONLINE_BROADCAST.
     Only with the app's System Link switch on (PORT_ONLINE_WIFI=1)
     does it choose an address on Wi-Fi or the phone's own hotspot.
   - PORT_ONLINE_PORT_BASE sets the port base (0 to PORT_NET_PORT_BASE_MOST).
     With a valid setting the copy uses that base without reserving it.
     With no setting or an invalid one, it chooses the first of the bases
     above whose ports are free. It holds port 1003 plus that base across
     starts of the transport to reserve the set.

   When the address changes:

   Without PORT_ONLINE_ADDRESS the port checks its choice of address once
   a second. The machine's title address, which other machines know this one
   by, has the host's inside, so that changes only for a reason:
   - With port_net_keep off, the port keeps the address while an interface
     holds it, unless another one comes first in the list now or there is
     a new address to tell the other machines about. If no interface holds
     it, the port waits PORT_NET_ADDRESS_WAIT seconds from the first check
     that misses it before giving it up.
   - While port_net_keep is on, the port keeps its address as long as
     any card is up. This holds even if a better address appears or the
     original card goes down. Other machines can find this one by the
     source of its datagrams. With no card up, the port waits
     PORT_NET_ADDRESS_WAIT_KEPT seconds. The game itself gives up a silent
     machine after 22, so a cable disconnection or a change of wireless
     access point that is over before that does not end the game. The wait
     ends just before the 22 seconds do: only a link that goes down makes the
     game tell its player that the network is gone.
     The game keeps port_net_keep on while it has a session key
     registered, from the time it creates or joins a System Link lobby
     until it returns to the main menu.
   - One that is given up leaves none until the game has stopped its network
     (XNetCleanup), or until the next look after port_net_link has said so.
     Then a new one is taken.

   port_net_link is the game's poll of the link, once a frame: 0 with an
   address, -1 without one, as port_net_title gives them. Its -1 also counts
   as the game having seen the link down, and a new address may be taken after
   it. So only the game's poll calls it (XNetGetEthernetLinkStatus). Every
   other caller asks port_net_title. */
#define PORT_NET_ADDRESS_WAIT 3
#define PORT_NET_ADDRESS_WAIT_KEPT 21
void PORT_NET_CALL port_net_keep(int on);
int PORT_NET_CALL port_net_title(unsigned char *address, unsigned int *base);
int PORT_NET_CALL port_net_link(void);
void PORT_NET_CALL port_net_reload(void);

/* The machine's name and its other addresses, for its title address; both
   are made when the port takes its address.
   - name, PORT_NET_NAME bytes: what the game tells machines apart by, so
     no two copies that meet may have the same. It is made from the
     hardware addresses of the PC's cards and the base. It stays the same
     across runs when these inputs stay the same. Host addresses are not enough, since every PC with
     the same virtual machine program has the same address on that
     program's own network. With PORT_ONLINE_ADDRESS it is that address and
     the base. If the host supplies no hardware addresses or their hashes
     add up to zero, the port uses a random number in their place. If
     that fails, it uses the process ID and the millisecond clock.
   - others, PORT_NET_OTHERS addresses of 4 bytes: this machine's on its
     other cards, first those that can broadcast; zeros for none or with PORT_ONLINE_ADDRESS. When a
     new address enters this list and port_net_keep is off, the port gives
     up its address as it does for a better one.
   0, or -1 (and zeros) without an address. */
#define PORT_NET_NAME 6
#define PORT_NET_OTHERS 4
int PORT_NET_CALL port_net_own(unsigned char *name, unsigned char *others);

/* where an address is */
#define PORT_NET_PLACE_OWN 0       /* one of this machine's own */
#define PORT_NET_PLACE_NEAR 1      /* on the network of one of its cards, or one the system has a way of its own to */
#define PORT_NET_PLACE_NAMED 2     /* one that PORT_ONLINE_BROADCAST names */
#define PORT_NET_PLACE_FAR 3       /* none of these */
#define PORT_NET_PLACE_NOBODY 4    /* A card's broadcast address, or a loopback address when this copy
                                      does not use loopback. A loopback address listed in
                                      PORT_ONLINE_BROADCAST counts as NAMED first. */
int PORT_NET_CALL port_net_place(const unsigned char *address);

/* 1 while the base is the port's own choice, not PORT_ONLINE_PORT_BASE's */
int PORT_NET_CALL port_net_base_chosen(void);
/* 1 while the port chooses its base and every one is taken; it says so as
   port_net_report_bind does, once. The bases are tried again when the
   settings are read again (port_net_reload) */
int PORT_NET_CALL port_net_base_refused(void);
/* gives up the base the port chose and has the settings read again at the
   next call, so that it chooses one whose ports are free then */
void PORT_NET_CALL port_net_base_anew(void);

/* Lines on the standard error for the player, or for who helps the player,
   when the others' games do not show: a copy newly heard at an address,
   where it is and its first host port; and a copy with another header. A few of each
   and no more */
void PORT_NET_CALL port_net_report_heard(const unsigned char *address, unsigned int base);
void PORT_NET_CALL port_net_report_other_version(const unsigned char *address);

/* The accounts on this machine, for the online service's account list
   (online_accounts.cpp's XOnlineGetUsers): PORT_ONLINE_ACCOUNTS
   is a list of gamertags separated by commas, each 1 to 15 characters of
   letters, digits and spaces (the user record holds 16 bytes for it, its
   end included); a name that does not read so is left out, and so is any
   after the first PORT_ONLINE_ACCOUNTS_MAX (the game's callers read the
   list into arrays of 16 users). Without the setting there are none, as
   offline. port_online_account copies the index-th account's gamertag,
   ended, into name (room for PORT_ONLINE_GAMERTAG_ROOM bytes) and returns
   1, or returns 0 when there are not that many. It reads the setting at
   every call. */
#define PORT_ONLINE_ACCOUNTS_MAX 16
#define PORT_ONLINE_GAMERTAG_ROOM 16
int PORT_NET_CALL port_online_account(int index, char *name);

/* ---- broadcasts ---- */

/* Where a broadcast goes. The game broadcasts its system link query and
   the answer to it to 255.255.255.255 on its port 1001 (system_link_search_update
   0xb2ea0 and network_message_answer_search 0x93fa0). Two more settings:
   - PORT_ONLINE_BROADCAST (desktops only) lists up to PORT_NET_NAMED_MAX
     addresses in dotted form, separated by commas. On a network that
     drops broadcasts, list the other PCs' addresses. If the list has
     any valid addresses, port_net_broadcast uses only those.
     Otherwise a desktop broadcasts once per network on each card that
     is up and can broadcast. PORT_ONLINE_ADDRESS selects just the card
     with that address. If no card qualifies, desktops use 255.255.255.255.
     A loopback address (127.x.y.z) keeps broadcasts on this machine.
     They go to 127.255.255.255, or to 127.0.0.1 on the Mac, whose
     loopback network has no broadcast address.
     Android ignores PORT_ONLINE_BROADCAST and uses only the broadcast
     addresses of local Wi-Fi and hotspot networks. It has no fallback.
   - PORT_ONLINE_LINK_BASES: the port bases of other copies of the port a
     broadcast reaches as well, a list of numbers separated by commas.
   Each address gets this copy's own base first, since a console hears
   its own broadcasts. A copy that chose its ports also tries the default
   base and, after any configured bases, the others it passed over.
   port_everybody also lists recently heard copies,
   using their source addresses and the port bases they advertise.
   port_net_broadcast gives each address (4 bytes, network order) with
   each base, this copy's own first, at most room of them; it returns how
   many it gave, or -1 when there is no host address (the link is down). */
#define PORT_NET_LINK_BASES_MAX 16
#define PORT_NET_NAMED_MAX 16
#define PORT_NET_WAYS_MAX 128
struct port_net_way
{
	unsigned char address[4];
	unsigned int base;
};
int PORT_NET_CALL port_net_broadcast(struct port_net_way *ways, int room);

/* ---- for tests: a worse link, and the two traces ---- */

/* A worse link than the host's own. PORT_ONLINE_LAG is
   "DELAY,JITTER,LOSS" (the last one or two may be left out, as 0): this
   copy drops LOSS datagrams per thousand on average. For each one it
   keeps, the delay starts when the port reads it from the host socket.
   The delay is DELAY milliseconds plus a random number from 0 to JITTER
   milliseconds. A datagram can therefore overtake an earlier one. With the same setting on every copy
   the way there and back takes twice the delay. Without it, or with a
   value that does not read whole, nothing is kept back. Stream
   connections are not touched.
   port_net_lag_counts gives what it has done so far in this process. */
struct port_net_lag
{
	unsigned int read;         /* datagrams taken from the host */
	unsigned int dropped;      /* of them dropped */
	unsigned int overtaking;   /* datagrams that overtook an earlier one of their socket */
};
void PORT_NET_CALL port_net_lag_counts(struct port_net_lag *counts);

/* The online service trace, for a run of the whole game through its menus.
   With PORT_ONLINE_TRACE set to 1, one line on the standard error tells of
   each online service call that the stand-ins record (online_service_offline.cpp's
   PORT_CALLED), and of the native calls that show how far a run came: the
   service's start-up and clean-up (online_native.cpp), accounts and sign-in
   (online_accounts.cpp), the session keys and
   a peer's address (online_machines.cpp), and the service's probe
   (online_probes.cpp):

       port online: call NAME from 0xA <- 0xB <- 0xC <- 0xD, call COUNT, at MS ms

   NAME is the console call; A is the return address in the game's code of
   the call itself, and B, C and D those of the calls that led to it, as
   far as the frame pointer chain goes (at most four); the run's image map
   names the game functions. The argument frame is the stand-in's own frame
   (__builtin_frame_address(0)): the game's files are built with frame
   pointers, optimized or not (port/link.py), and each link is taken only
   when it lies above the one before and less than 64 KB from it. COUNT is
   this call's number for that function, and MS the time since either trace
   first ran. A function's first 16 calls each write a line, and after them every
   call whose number is a power of two, so a call the game makes every frame
   does not flood the output. Without the setting nothing is written and the
   chain is never read. */
void PORT_NET_CALL port_net_trace(const char *name, const void *frame, unsigned long count);

/* The datagram trace, for finding where a join or a session's traffic
   stops. With PORT_ONLINE_TRACE_PACKETS set to 1, every datagram the port
   sends or reads through port_net_send_frame and port_net_receive_frame
   writes one line on the standard error, and so does every one that
   port_judge_datagram drops (online_sockets.cpp), and every one
   that the game sends to a secure address that is no peer's:

       port online: packet WHAT s=S KIND LENGTH bytes to|from A.B.C.D:PORT [HEAD] at MS ms seq=N

   - WHAT (a PORT_NET_TRACE_* below) is send, recv, "drop (REASON)" or "not
     sent (no such peer)";
   - S is the host's socket number;
   - KIND is plain, secure, qos-probe, qos-reply, hello or close.
     Unknown kinds appear by number.
   - LENGTH is the count of the game's bytes after the header. A send that
     fails says so after it;
   - PORT is the host's port, or the game port when there is no such peer;
   - HEAD is the first 16 of the game's bytes in hex;
   - MS is the time since either trace first ran. N is the sequence number.
   Without the setting nothing is written. */
#define PORT_NET_TRACE_SEND 0
#define PORT_NET_TRACE_RECEIVE 1
#define PORT_NET_TRACE_DROP_HEADER 2      /* no port header */
#define PORT_NET_TRACE_DROP_KEY 3         /* a secure datagram without a registered key or an IPv4 source */
#define PORT_NET_TRACE_DROP_ROOM 4        /* no room for the sender's association */
#define PORT_NET_TRACE_DROP_KIND 5        /* a kind the receiving call does not take */
#define PORT_NET_TRACE_DROP_EMPTY 6       /* a header with nothing after it */
#define PORT_NET_TRACE_DROP_SENDER 7      /* a secure datagram whose sender is this machine, is no machine, or sends from elsewhere */
#define PORT_NET_TRACE_NO_PEER 8          /* sent to a secure address that is no peer's */
#define PORT_NET_TRACE_DROP_OTHER 9       /* for another machine, by its mark */
#define PORT_NET_TRACE_DROP_AGAIN 10      /* the same datagram came before, another way */
void PORT_NET_CALL port_net_trace_packet(int event, int s, const struct port_net_frame *frame,
	const void *buffer, int length, const struct port_net_address *peer, int result);

/* ---- the headset (voice) ----

   The voice engine (voice_engine.cpp) keeps the talkers and makes the
   game's callbacks; the host side is the headset: whether a controller
   port has one, the frames its microphone gives, and where a remote
   talker's frames and a port's own voice mail go. The game queues and
   sends PORT_VOICE_FRAME_SIZE bytes a frame (voice_channels_add_packet
   0x56130 takes 10 bytes and nothing else; voice_channel_read_entries 0x55e10 hands
   the engine 10 bytes for each frame it reads). The engine keeps the
   first byte for its own running number, which the far end's engine
   puts the frames back in order by; the headset's frame is the other
   PORT_VOICE_HEADSET_SIZE bytes, one for every
   PORT_VOICE_FRAME_MILLISECONDS of talk.

   There are two headsets. The scripted one, the voice's counterpart of
   the runtime's scripted gamepad, captures no sound. While a port
   talks, a frame is due every PORT_VOICE_FRAME_MILLISECONDS; each carries
   a marker with the port, a running number and a check word, so the far
   end can tell how many arrived, how many were lost and whether any came
   changed or out of order. The sound headset (voice_sound.c) has a
   microphone and an earpiece, each the host's own sound or a sound
   file, and packs the sound with the port's own speech codec
   (voice_codec.c). It sends speech with a little sound before and after it. Every copy
   in a game needs the same kind. Settings, read with the network's:
   - PORT_ONLINE_HEADSET: the controller ports with a headset, a list of
     numbers 0 to 3 separated by commas. Without it and the next two no port
     has one. The speakers can still play other players' voices.
   - PORT_ONLINE_HEADSET_MICROPHONE and PORT_ONLINE_HEADSET_EARPIECE:
     either one makes the headset the sound one. "host" is the host's
     own sound, its default microphone or output: the sound server on a
     POSIX host, the wave devices on Windows. The microphone is listened
     to only with this setting. Anything else is a file's name, 16-bit
     samples, one channel, 8,000 a second: the microphone's is spoken, the
     earpiece's is written. The one that is not set is silent, and unless
     PORT_ONLINE_HEADSET_TALK is "on" the copy says so once. The microphone
     and earpiece belong to the lowest port in PORT_ONLINE_HEADSET, or port 0 with none.
   - PORT_ONLINE_HEADSET_TALK: "on" keeps the talk button down on every
     port. Without it the scripted headset talks, and a microphone that is
     a file speaks, only while port_voice_talk says so (a test's push of
     the button). The host's own microphone needs neither.
   - PORT_ONLINE_HEADSET_LIBRARY: the library the host's sound is reached
     through, in place of the usual one; for tests, which name a stand-in
     (voice_sound.h). */
#define PORT_VOICE_PORTS 4
#define PORT_VOICE_FRAME_SIZE 10
#define PORT_VOICE_HEADSET_SIZE 9
#define PORT_VOICE_FRAME_MILLISECONDS 20
/* frames older than this many intervals are dropped, not handed over in
   a burst, when nobody asked for them in time */
#define PORT_VOICE_BACKLOG 4
/* what a port's own voice mail played is heard as: the talker
   PORT_VOICE_MAIL_EAR + the port, beside the game's talkers 0 to 15 */
#define PORT_VOICE_MAIL_EAR 16

/* Records what this copy hears from one remote talker or from one
   controller port's voice mail. For the scripted headset, the frame
   numbers show gaps and changes in order. Unrecognized frames count
   as unknown. For the sound headset, only frames, lost, speakers and
   off apply. There, lost counts frames the engine gives up waiting for. */
struct port_voice_heard
{
	unsigned int frames;       /* scripted frames with a good check word, or all sound frames */
	unsigned int unknown;      /* frames that are not the scripted headset's */
	unsigned int lost;         /* numbers skipped between two frames */
	unsigned int out_of_order; /* frames whose number is not above the highest so far */
	unsigned int first;        /* the first number of the run */
	unsigned int highest_number;  /* and the highest number heard in the run */
	unsigned int port;         /* the sender's controller port, from the last frame */
	unsigned int behind;       /* the most numbers a frame out of order came below the highest so far */
	unsigned int late;         /* the most milliseconds a frame out of order came after the highest so far */
	unsigned int speakers;     /* voice mail: frames played on the speakers, not a headset */
	unsigned int off[PORT_VOICE_PORTS]; /* frames that came while the game had the talker off that port's headset */
};

/* 1 when the settings give the port a headset, 0 when not */
int PORT_NET_CALL port_voice_headset(int port);
/* Presses a port's talk button (on is 1) or lets it go (0). At each new press
   the scripted headset's frame numbers continue from where they stopped. A
   microphone that is a file starts again from its beginning. The host's own
   microphone ignores the button. */
void PORT_NET_CALL port_voice_talk(int port, int on);
/* the next frame of a port that talks, if one is due: 1 with the
   PORT_VOICE_HEADSET_SIZE bytes filled, 0 with none */
int PORT_NET_CALL port_voice_capture(int port, unsigned char *frame);
/* Sets the voice mask of a port's player (the game's SetVoiceMask).
   resonances moves the resonances of the voice, less than 0 leaves them.
   source is what port_voice_source (voice_codec.h) makes of the pitch and
   the whisper, -1 changes neither. The sound headset's microphone speaks
   through the mask, also for voice mail. The scripted headset's numbers
   stay as they are. */
void PORT_NET_CALL port_voice_mask(int port, float resonances, float source);
/* how many frames port_voice_capture has handed over for the port */
unsigned int PORT_NET_CALL port_voice_captured(int port);
/* a remote talker's frame (PORT_VOICE_HEADSET_SIZE bytes), to be played,
   in the talker's order: the talker is the low dword of the id the game
   registered it under (a player's index). frame NULL: the talker's next
   frame is lost, the engine has given it up */
void PORT_NET_CALL port_voice_play(unsigned int talker, const unsigned char *frame);
/* the milliseconds left in a remote talker's talk, on the headset or the
   speakers, whichever runs out first, including the speakers' wait to start;
   0 for a break in a word, -1 when neither has an active talk */
int PORT_NET_CALL port_voice_left(unsigned int talker);
/* a frame of the port's own voice mail, to be played on the port's
   headset, or on the speakers when speakers is 1 */
void PORT_NET_CALL port_voice_play_mail(int port, int speakers, const unsigned char *frame);
/* what was heard from a talker so far (0 to 15, or PORT_VOICE_MAIL_EAR
   and the 3 after it); 0, or -1 for a talker out of range */
int PORT_NET_CALL port_voice_heard_from(unsigned int talker, struct port_voice_heard *heard);
/* the talker's next frame begins a new run: the numbers between it and
   the last one heard are not counted as lost (the talker's game sends a
   listener only the frames meant for it, and none while it is out of
   reach), and "first" is that frame's number */
void PORT_NET_CALL port_voice_heard_anew(unsigned int talker);

/* port_voice_headset_enable turns a talker on or off on one port's headset.
   port_voice_headset_on returns 1 while the talker is on there, 0 when not.
   port_voice_headset_anew turns the talker on again on every headset, which is
   how a newly registered talker begins.
   The game turns a talker on with playback priority 0 and off with -1
   (voice_talker_set_headset_listeners 0x583c0). It updates routes in the
   lobby and before it hands over each incoming frame in a map. Nearby speech
   normally goes to the speakers. The player's output setting can change that.
   The headset stays off for a talker that only another local player hears
   or that the headset's player has muted. The earpiece queues no new frames
   from a talker that is off its port. Frames already queued can still play. */
void PORT_NET_CALL port_voice_headset_enable(unsigned int talker, int port, int on);
int PORT_NET_CALL port_voice_headset_on(unsigned int talker, int port);
void PORT_NET_CALL port_voice_headset_anew(unsigned int talker);

/* ---- the speakers ----

   They are the engine's port 4. The game turns them on for a talker with
   playback priority 0 and off with -1, and gives the talker's mix bins for
   them (voice_talker_apply_routes 0x57eb0, voice_talker_set_speaker_mix
   0x58590, voice_talker_set_headset_listeners). The host side passes both on
   to the sound device's voice source (port/sound/voice_source.h). It feeds
   that every frame of a talker's that carries speech (port_voice_play),
   decoded, and the frames of voice mail played on the speakers, as talker
   PORT_VOICE_MAIL_EAR + the port. A frame of the scripted headset carries no
   speech and is not fed.
   The talker is the game's (0 to 15). bins is the game's mix bin list, a
   count and a pointer to that many pairs of a bin and a volume in hundredths
   of a decibel, or NULL */
#define PORT_VOICE_SPEAKERS 4
void PORT_NET_CALL port_voice_speakers_route(unsigned int talker, const void *bins);
void PORT_NET_CALL port_voice_speakers_enable(unsigned int talker, int on);
/* the frames fed to the speakers for a talker (0 to 15, or
   PORT_VOICE_MAIL_EAR and the 3 after it), for the tests */
unsigned int PORT_NET_CALL port_voice_speakers_fed(unsigned int talker);
/* for the tests: whether the game has a talker (0 to 15) on
   the speakers, by its last word on port 4's priority (a voice mail
   talker is always on), and the samples the voice source holds of the
   talker and has not played yet (sound_voice_held): the mixer takes them,
   and turning the talker off clears them */
int PORT_NET_CALL port_voice_speakers_on(unsigned int talker);
unsigned int PORT_NET_CALL port_voice_speakers_held(unsigned int talker);
/* the last mix bins the game gave a talker (0 to 15) for the speakers:
   how many pairs, and the first PORT_VOICE_SPEAKER_BINS of them (each a
   bin and a volume in hundredths of a decibel); 0 before any */
#define PORT_VOICE_SPEAKER_BINS 8
unsigned int PORT_NET_CALL port_voice_speakers_bins(unsigned int talker, unsigned int *bins, int *volumes);

/* the engine's counts of how a remote talker's frames came */
struct port_voice_order
{
	unsigned int held;         /* frames that came early and waited for an earlier one */
	unsigned int late;         /* frames dropped: their place had gone, or the same number came again */
	unsigned int given_up;     /* missing numbers the engine gave up */
	unsigned int runs;         /* runs begun: the first frame, after a silence, or after a jump */
};

#ifdef __cplusplus
/* defined by the engine (voice_engine.cpp), not by the host side, for
   the tests: a registered talker's counts, 0; -1 for any other */
int PORT_NET_CALL port_voice_order_of(unsigned int talker, struct port_voice_order *order);
#endif

#ifdef __cplusplus
}
#endif

#endif /* PORT_ONLINE_NATIVE */

#endif
