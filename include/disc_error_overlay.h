/* The disc error message covers the screen until the player returns to the dashboard. */

#ifndef DISC_ERROR_OVERLAY_H
#define DISC_ERROR_OVERLAY_H

#include "base_definitions.h"

/* While the error is active, puts the image in the middle of the 640 by 480 screen, or clears the overlay
   if there is no image. screen_overlay_draw multiplies each pixel by 0x55 to get its brightness. */
void __fastcall disc_error_set_overlay(void);

/* Saves the language on the first active update. If the image is missing, retries the memory request until
   it succeeds, then unpacks the image. Button 0 or 12 on any gamepad opens the dashboard. */
void __fastcall disc_error_update(void);

extern bool g_disc_error_active;

#endif
