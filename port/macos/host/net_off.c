/* port/macos/host/net_off.c supplies the game's network and voice calls when both are off on the Mac.
   The Mac build omits port/online's host files. build_host.py matches these functions to the game's calls
   by name. The game gets no address, no socket, no last error and no incoming voice. It still gets
   random bytes for identifiers.
   The clock is in stubs.c. Calls used only by tests are left out.
   The second compiler pass (pass/host_bias.cpp) handles the game's addresses in the calls that use them. */
#include <stdlib.h>
#include <string.h>

#define PORT_ONLINE_NATIVE
#include "../../online/online_host.h"

enum { IPV4_BYTES = 4 };

/* ---- this machine ---- */

/* Fills the buffer with random bytes for the game's identifiers, even with the network off. */
int port_net_random(void *buffer, unsigned count)
{
    arc4random_buf(buffer, count);
    return 0;
}

/* Reports that this machine has no network address or chosen base. The game sees an unplugged cable
   and starts no network. */
int port_net_title(unsigned char *address, unsigned *base)
{
    if (address)
        memset(address, 0, IPV4_BYTES);
    if (base)
        *base = 0;
    return -1;
}

/* Clear the machine name and other addresses and report that this Mac has no address. */
int port_net_own(unsigned char *name, unsigned char *others)
{
    memset(name, 0, PORT_NET_NAME);
    memset(others, 0, PORT_NET_OTHERS * IPV4_BYTES);
    return -1;
}
int port_net_place(const unsigned char *address) { return -1; }
int port_net_broadcast(struct port_net_way *ways, int room) { return -1; }
int port_net_base_chosen(void) { return 0; }
int port_net_base_refused(void) { return 0; }
void port_net_base_anew(void) {}
void port_net_reload(void) {}
void port_net_keep(int on) {}

/* ---- sockets: every call fails, for no reason that the game tells apart ---- */

int port_net_last_reason(void) { return 0; }
int port_net_last_detail(void) { return 0; }
void port_net_set_last(int reason, int detail) {}
int port_net_fail(int reason) { return -1; }
int port_net_socket(int family, int kind) { return -1; }
int port_net_close(int s) { return -1; }
int port_net_bind(int s, const struct port_net_address *address) { return -1; }
int port_net_connect(int s, const struct port_net_address *address) { return -1; }
int port_net_send(int s, const void *buffer, int length) { return -1; }
int port_net_receive(int s, void *buffer, int length) { return -1; }
int port_net_send_frame(int s, const struct port_net_frame *frame, const void *buffer,
    int length, const struct port_net_address *to) { return -1; }
int port_net_receive_frame(int s, struct port_net_frame *frame, void *buffer,
    int length, struct port_net_address *from) { return -1; }
int port_net_set_option(int s, int option, int value) { return -1; }
int port_net_get_option(int s, int option, int *value) { return -1; }
int port_net_shutdown(int s) { return -1; }
int port_net_set_nonblocking(int s, int on) { return -1; }
int port_net_wait(int count, const int *sockets, const unsigned char *wanted,
    unsigned char *ready, int milliseconds) { return -1; }

/* ---- lines for the player and for tests: none ---- */

void port_net_report_bind(unsigned game_port, const struct port_net_address *address) {}
void port_net_report_heard(const unsigned char *address, unsigned int base) {}
void port_net_report_other_version(const unsigned char *address) {}
void port_net_trace(const char *name, const void *frame, unsigned long count) {}
void port_net_trace_packet(int what, int s, const struct port_net_frame *frame,
    const void *buffer, int length, const struct port_net_address *peer, int result) {}

/* no account for the online service's list */
int port_online_account(int index, char *name)
{
    (void)index, (void)name;
    return 0;
}

/* ---- the voice: no port has a headset ---- */

int port_voice_headset(int port) { return 0; }
int port_voice_capture(int port, unsigned char *frame) { return 0; }
int port_voice_left(unsigned int talker) { return -1; }
void port_voice_mask(int port, float pitch, float whisper) {}
void port_voice_play(unsigned int talker, const unsigned char *frame) {}
void port_voice_play_mail(int port, int speakers, const unsigned char *frame) {}
void port_voice_heard_anew(unsigned int talker) {}
void port_voice_headset_enable(unsigned int talker, int port, int on) {}
void port_voice_headset_anew(unsigned int talker) {}
void port_voice_speakers_route(unsigned int talker, const void *bins) {}
void port_voice_speakers_enable(unsigned int talker, int on) {}
