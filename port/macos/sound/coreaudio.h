/* port/macos/sound/coreaudio.h: the macOS output's calls, as host_output.h has the other outputs'. */
#ifndef PORT_MACOS_SOUND_COREAUDIO_H
#define PORT_MACOS_SOUND_COREAUDIO_H
#include "../../sound/host_output.h"
extern const struct sound_host sound_coreaudio_host;
int sound_coreaudio_open(void);
unsigned sound_coreaudio_speakers(void);
#endif
