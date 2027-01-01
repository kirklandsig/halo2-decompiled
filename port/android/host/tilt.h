/* Aiming by tilting the phone: what pads.c calls in tilt.c. The game asks for the turn through port_gamepad_tilt
   (port/runtime/host_input.h). */
#ifndef PORT_ANDROID_TILT_H
#define PORT_ANDROID_TILT_H
/* Read the tilt settings when the Android gamepads start. */
void port_android_tilt_settings(void);
/* With tilting on, take the turn since the previous read. Call at each read of the first player's pad.
   The game can take the turn once before the next read replaces it. After a long gap between reads,
   this call drops the turn. */
void port_android_tilt_read(void);
#endif
