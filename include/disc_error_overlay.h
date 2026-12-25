/* The cache files, the copies of maps on the hard disk: opening them when the game starts, reads from them
   by location, and the header of a map file. */

#ifndef DISC_ERROR_OVERLAY_H
#define DISC_ERROR_OVERLAY_H

#include "base_definitions.h"

/* Queues a read from the cache file that the top two bits of the location name. The other 30 bits are the
   offset in that file. type is the category of the task, and the result is its number. */
long __fastcall cache_file_queue_location_read(
	dword location, long size, void *buffer, dword *bytes_read, bool *done, long type, long priority);

/* While the error is active, puts the image in the middle of the 640 by 480 screen, or clears the overlay
   if there is no image. screen_overlay_draw multiplies each pixel by 0x55 to get its brightness. */
void __fastcall disc_error_set_overlay(void);

/* Opens six cache slots and deletes slots 6 through 19. */
void __fastcall cache_files_open_slots(void);

/* Saves the language on the first active update. If the image is missing, retries the memory request until
   it succeeds, then unpacks the image. Button 0 or 12 on any gamepad opens the dashboard. */
void __fastcall disc_error_update(void);

extern bool g_disc_error_active;

#endif
