/* port: the stand-in for the console's system services header, which the
   game's files include. It declares the types, constants and calls the game
   uses, each written from the game's own uses: base types, status and error
   codes, threads, waits, the clock, memory, files, input devices, settings
   and launching, save signatures (all made in port/runtime), the sound
   device (port/sound), the graphics device (port/graphics) and, at the end,
   the network (port/online). */
#ifndef PORT_XTL_H
#define PORT_XTL_H

/* Some game files use memset without including string.h themselves. */
#include <string.h>

#include "system_types.h"
#include "system_threads.h"
#include "system_memory.h"
#include "system_files.h"
#include "system_input.h"
#include "system_settings.h"
#include "sound_device.h"
#include "graphics_device.h"
#include "xtl_net.h"

#endif
