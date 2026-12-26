/* If copying a map or the fonts fails, the game centers a built-in disc error message
   on the screen. The player can leave for the dashboard. */

#ifndef DISC_ERROR_OVERLAY_H
#define DISC_ERROR_OVERLAY_H

#include "base_definitions.h"

extern bool g_disc_error_active;

/* While the error is active, puts the image in the middle of the 640 by 480 screen, or clears the overlay
   if there is no image. screen_overlay_draw multiplies each pixel by 0x55 to get its brightness. */
void __fastcall disc_error_set_overlay(void);

/* Only runs during a disc error. Keeps the language from the first active update.
   If its image is missing from the cache, retries memory requests until one succeeds.
   A failed unpack waits until the next update. A or Start opens the dashboard even without an image. */
void __fastcall disc_error_update(void);

#endif
