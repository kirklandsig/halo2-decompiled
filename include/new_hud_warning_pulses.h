/* Timing and sound for flashing HUD warnings. */

#ifndef NEW_HUD_WARNING_PULSES_H
#define NEW_HUD_WARNING_PULSES_H

/* Starts half-second flashes in step with the first other warning. The first flash lasts at least
   a quarter second. A running warning keeps the larger count.
   Only a fresh start outside a fade plays the sound. Both indices are e_hud_warning_icon.
   Cancellation stops flashing and clears the fading flag. NONE cancels nothing. */
void __fastcall new_hud_flash_warning_icon(
	long user_index, long icon_index, long flash_count, long cancelled_icon);

#endif
