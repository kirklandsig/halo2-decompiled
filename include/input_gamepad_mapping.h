/* Maps each gamepad's button hold times, trigger pressures and stick positions to player actions. */

#ifndef INPUT_GAMEPAD_MAPPING_H
#define INPUT_GAMEPAD_MAPPING_H

/* Each connected pad maps its buttons and sticks to actions using the layout for its slot. While input is
   suppressed, all connected pads use the same blank sample. */
void __fastcall input_apply_layouts(void);

#endif
