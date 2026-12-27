/* Aiming by tilting the phone: what pads.c calls in tilt.c. The game asks for the turn through port_gamepad_tilt
   (port/runtime/host_input.h). */
#ifndef PORT_ANDROID_TILT_H
#define PORT_ANDROID_TILT_H
/* Reads the player's settings, once at the game's start. */
void port_android_tilt_settings(void);
/* Takes what the phone was turned by since the game's last read, for the picture that this read is for. */
void port_android_tilt_read(void);
#endif
