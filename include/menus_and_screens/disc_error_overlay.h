/* If copying a map or the fonts fails, the game centers a built-in disc error message
   on the screen. The player can leave for the dashboard. */

#ifndef DISC_ERROR_OVERLAY_H
#define DISC_ERROR_OVERLAY_H

#include "base_definitions.h"

/* True once copying the fonts fails or a map being loaded has three failed copies on record.
   fonts_initialize and main_load_from_options set it. Nothing clears it. */
extern bool g_disc_error_active;

/* Centers the disc error image on the 640 by 480 screen or clears the overlay if there is no image.
   Does nothing when the error is inactive.
   screen_overlay_draw multiplies each pixel by 0x55 to get its brightness. */
void __fastcall disc_error_set_overlay(void);

/* Unpacks the disc error image if needed and checks for A or Start to open the dashboard.
   Does not return after opening the dashboard.
   Does nothing when the error is inactive. Keeps the language from the first active update.
   The unpacked image is in memory borrowed from the texture cache, which can reclaim it between updates.
   If there is no unpacked image, retries memory requests until one succeeds.
   A failed unpack waits until the next update.
   The player can still open the dashboard without an image. */
void __fastcall disc_error_update(void);

#endif
