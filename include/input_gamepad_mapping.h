/* Maps each gamepad's button hold times, trigger pressures and stick positions to player actions. */

#ifndef INPUT_GAMEPAD_MAPPING_H
#define INPUT_GAMEPAD_MAPPING_H

/* Writes each connected pad's actions to g_input_gamepad_globals using its button map and stick layout.
   Flight inversion can add pitch inversion but never cancels general inversion. Suppressed pads share
   a blank sample. A disconnected pad loses its mapped state flag. */
void __fastcall input_apply_layouts(void);

#endif
