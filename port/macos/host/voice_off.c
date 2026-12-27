/* port/macos/host/voice_off.c supplies the game's voice calls with no headset on the Mac: the Mac build omits
   port/online's voice_*.c files, so the game never asks for the microphone. build_host.py matches these functions to
   the game's calls by name. The network itself is port/online's own (online_host*.c). */
#define PORT_ONLINE_NATIVE
#include "../../online/online_host.h"

/* online_host.c reads the headset's settings with the network's */
void port_voice_read_settings(void) {}

int port_voice_headset(int port) { return 0; }
int port_voice_capture(int port, unsigned char *frame) { return 0; }
/* -1: this talker is not talking (0 would be a pause within a word) */
int port_voice_left(unsigned int talker) { return -1; }
void port_voice_mask(int port, float pitch, float whisper) {}
void port_voice_play(unsigned int talker, const unsigned char *frame) {}
void port_voice_play_mail(int port, int speakers, const unsigned char *frame) {}
void port_voice_heard_anew(unsigned int talker) {}
void port_voice_headset_enable(unsigned int talker, int port, int on) {}
void port_voice_headset_anew(unsigned int talker) {}
void port_voice_speakers_route(unsigned int talker, const void *bins) {}
void port_voice_speakers_enable(unsigned int talker, int on) {}
