/* Starts the flashing of the HUD's warning icons, with the sound that belongs to each. */

#ifndef NEW_HUD_WARNING_PULSES_H
#define NEW_HUD_WARNING_PULSES_H

/* Makes a warning icon (e_hud_warning_icon) flash a number of times, in step with the other icons.
   cancelled_icon names an icon to stop or is NONE. */
void __fastcall new_hud_flash_warning_icon(
	long user_index, long icon_index, long flash_count, long cancelled_icon);

#endif
