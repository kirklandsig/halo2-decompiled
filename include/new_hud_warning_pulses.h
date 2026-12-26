/* Timing and sound for flashing HUD warnings. */

#ifndef NEW_HUD_WARNING_PULSES_H
#define NEW_HUD_WARNING_PULSES_H

/* flash_count includes the first flash. It ends with the first other flashing icon's current flash,
   or half a second later if less than a quarter second remains. Later flashes last half a second.
   A running warning keeps the larger count. Only a fresh start outside a fade plays the sound.
   icon_index and cancelled_icon are e_hud_warning_icon values. Cancellation stops both flashing
   and fading. NONE for cancelled_icon cancels nothing. */
void __fastcall new_hud_flash_warning_icon(
	long user_index, long icon_index, long flash_count, long cancelled_icon);

#endif
