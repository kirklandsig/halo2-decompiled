/* Starts the flashing of the HUD's warning icons, with the sound that belongs to each. */

#ifndef NEW_HUD_WARNING_PULSES_H
#define NEW_HUD_WARNING_PULSES_H

/* Starts a half-second flash or matches the first other flashing icon's timer, adding half a second if
   less than a quarter second remains. */
void __fastcall new_hud_flash_warning_icon(
	long user_index, long icon_index, long flash_count, long cancelled_icon);

#endif
