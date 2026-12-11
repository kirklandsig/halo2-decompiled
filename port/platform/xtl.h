/* port: the stand-in for the console's system services header that 232
   game files include. It declares the types, constants and calls the game
   uses (base types, status and error codes, threads, waits, the clock,
   memory, files, input devices, settings and launching, save signatures),
   each written from the game's own uses, the sound device
   (sound_device.h) and the graphics device (graphics_device.h, which
   brings in graphics_setup.h and graphics_push.h).
   Declarations only: the native implementations come
   later. The networking part (another lane's) joins at the end. */
#ifndef PORT_XTL_H
#define PORT_XTL_H

/* game files that include only this header call memset */
#include <string.h>

#include "system_types.h"
#include "system_threads.h"
#include "system_memory.h"
#include "system_files.h"
#include "system_input.h"
#include "system_settings.h"
#include "sound_device.h"
#include "graphics_device.h"

#endif

#if __has_include("xtl_net.h")
#include "xtl_net.h"
#endif
