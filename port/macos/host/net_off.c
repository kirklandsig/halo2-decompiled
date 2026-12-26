/* port/macos/host/net_off.c: the network and the voice are off on the Mac, whose build has none of port/online's host
   files. Every call of port/online/online_host.h that the game's side makes gets here the answer that header gives for
   a PC with no network and no headset: no address, no socket, nothing heard. The calls that only tests make are left
   out. Built with the second pass (pass/host_bias.cpp), as the game's addresses come in. */
#include <stdlib.h>
#include <string.h>

/* ---- this machine ---- */

/* the game takes its identifiers from here, network or none. 0: they are there */
int port_net_random(void *buffer, unsigned count)
{
    arc4random_buf(buffer, count);
    return 0;
}

/* -1: there is no address, so the game sees a cable that is out and starts no network */
int port_net_title(unsigned char *address, unsigned *base)
{
    if (address)
        memset(address, 0, 4);
    if (base)
        *base = 0;
    return -1;
}

/* the machine's name (6 bytes) and its four other addresses: zeros, as there is no address */
int port_net_own(unsigned char *name, unsigned char *others)
{
    memset(name, 0, 6);
    memset(others, 0, 4 * 4);
    return -1;
}
int port_net_place(void) { return -1; }
int port_net_broadcast(void) { return -1; }
int port_net_base_chosen(void) { return 0; }
int port_net_base_refused(void) { return 0; }
void port_net_base_anew(void) {}
void port_net_reload(void) {}
void port_net_keep(void) {}

/* ---- sockets: every call fails, for no reason that the game tells apart ---- */

int port_net_last_reason(void) { return 0; }
int port_net_last_detail(void) { return 0; }
void port_net_set_last(void) {}
int port_net_fail(void) { return -1; }
int port_net_socket(void) { return -1; }
int port_net_close(void) { return -1; }
int port_net_bind(void) { return -1; }
int port_net_connect(void) { return -1; }
int port_net_send(void) { return -1; }
int port_net_receive(void) { return -1; }
int port_net_send_frame(void) { return -1; }
int port_net_receive_frame(void) { return -1; }
int port_net_set_option(void) { return -1; }
int port_net_get_option(void) { return -1; }
int port_net_shutdown(void) { return -1; }
int port_net_set_nonblocking(void) { return -1; }
int port_net_wait(void) { return -1; }

/* ---- lines for the player and for tests: none ---- */

void port_net_report_bind(void) {}
void port_net_report_heard(void) {}
void port_net_report_other_version(void) {}
void port_net_trace(void) {}
void port_net_trace_packet(void) {}

/* no account for the online service's list */
int port_online_account(int index, char *name)
{
    (void)index, (void)name;
    return 0;
}

/* ---- the voice: no port has a headset ---- */

int port_voice_headset(void) { return 0; }
int port_voice_capture(void) { return 0; }
int port_voice_left(void) { return -1; }
void port_voice_mask(void) {}
void port_voice_play(void) {}
void port_voice_play_mail(void) {}
void port_voice_heard_anew(void) {}
void port_voice_headset_enable(void) {}
void port_voice_headset_anew(void) {}
void port_voice_speakers_route(void) {}
void port_voice_speakers_enable(void) {}
