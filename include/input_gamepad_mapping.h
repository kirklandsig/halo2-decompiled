/* Maps each gamepad's button hold times, trigger pressures and stick positions to player actions. */

#ifndef INPUT_GAMEPAD_MAPPING_H
#define INPUT_GAMEPAD_MAPPING_H

/* Applies each slot's button map, stick layout and pitch settings. Suppressed pads share a blank sample.
   A disconnected pad loses its mapped state flag. */
void __fastcall input_apply_layouts(void);

#endif
