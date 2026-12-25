/* port/macos/host/net_off.c: the network and voice are off. port/online/online_host.c is made for Linux's packet
   interfaces and does not build here: every socket call fails, and nothing is heard. Built with the second pass, as
   the game's addresses come in. */
#include <stdlib.h>
#include <string.h>

/* random numbers are real: the game takes identifiers from here. 0 is success */
int port_net_random(void *buffer, unsigned count)
{
    arc4random_buf(buffer, count);
    return 0;
}
int port_net_last_reason(void) { return 0; }
int port_net_last_detail(void) { return 0; }
int port_net_report_bind(void) { return 0; }
int port_net_set_last(void) { return 0; }
int port_net_reload(void) { return 0; }
int port_net_base_anew(void) { return 0; }
int port_net_keep(void) { return 0; }
int port_net_report_heard(void) { return 0; }
int port_net_report_other_version(void) { return 0; }
int port_net_trace(void) { return 0; }
int port_net_trace_packet(void) { return 0; }
int port_net_lag_counts(void) { return 0; }
int port_net_base_chosen(void) { return 0; }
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
int port_net_place(void) { return -1; }
int port_net_broadcast(void) { return -1; }
/* this machine: no address, no base chosen */
int port_net_title(unsigned char *address, unsigned *base)
{
    if (address)
        memset(address, 0, 4);
    if (base)
        *base = 0;
    return 0;
}
int port_net_own(unsigned char *name, unsigned char *others)
{
    (void)name, (void)others;
    return 0;
}
int port_voice_headset(void) { return 0; }
int port_voice_talk(void) { return 0; }
int port_voice_capture(void) { return 0; }
int port_voice_mask(void) { return 0; }
int port_voice_captured(void) { return 0; }
int port_voice_play(void) { return 0; }
int port_voice_left(void) { return 0; }
int port_voice_play_mail(void) { return 0; }
int port_voice_heard_from(void) { return 0; }
int port_voice_heard_anew(void) { return 0; }
int port_voice_speakers_route(void) { return 0; }
int port_voice_speakers_enable(void) { return 0; }
int port_voice_speakers_fed(void) { return 0; }
int port_voice_speakers_on(void) { return 0; }
int port_voice_speakers_held(void) { return 0; }
int port_voice_speakers_bins(void) { return 0; }
int port_voice_order_of(void) { return 0; }

/* offline: no accounts */
int port_online_account(int index, char *name)
{
    (void)index, (void)name;
    return 0;
}

/* newer calls of port/online/online_host.h: no network and no headsets here */
int port_net_base_refused(void) { return 0; }
void port_voice_headset_enable(unsigned int talker, int port, int on) { (void)talker, (void)port, (void)on; }
void port_voice_headset_anew(unsigned int talker) { (void)talker; }
