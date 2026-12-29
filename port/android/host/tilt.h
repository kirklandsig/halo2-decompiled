/* Aiming by tilting the phone: what pads.c calls in tilt.c. The game asks for the turn through port_gamepad_tilt
   (port/runtime/host_input.h). */
#ifndef PORT_ANDROID_TILT_H
#define PORT_ANDROID_TILT_H
/* Reads the player's settings, once at the game's start. */
void port_android_tilt_settings(void);
/* Takes how far the phone was turned since the read before, and keeps it until the game asks for it. Call it at each
   read of the first player's pad. After a long time without a read the turn is dropped. */
void port_android_tilt_read(void);
#endif
