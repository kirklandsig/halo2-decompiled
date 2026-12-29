/* Timing and sound for flashing HUD warnings. */

#ifndef NEW_HUD_WARNING_PULSES_H
#define NEW_HUD_WARNING_PULSES_H

/* Makes a warning icon flash and, if asked, stops another icon.
   flash_count includes the first flash. Each flash normally lasts half a second. If another icon is
   flashing, the first flash ends with the current flash of the first such icon, or half a second
   later if less than a quarter second remains of it.
   A running warning keeps the larger count. Only a fresh start outside a fade plays the sound.
   icon_index and cancelled_icon are e_hud_warning_icon values. Cancellation stops both flashing
   and fading. NONE for cancelled_icon cancels nothing. */
void __fastcall new_hud_flash_warning_icon(
	long user_index, long icon_index, long flash_count, long cancelled_icon);

#endif
