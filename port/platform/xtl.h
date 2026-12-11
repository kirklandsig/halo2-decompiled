/* port: the stand-in for the console's system services header that 232
   game files include. It declares the types, constants and calls the game
   uses (base types, status and error codes, threads, waits, the clock,
   memory, files, input devices, settings and launching, save signatures),
   each written from the game's own uses. Declarations only: the native
   implementations come later. The graphics and sound devices have their
   own headers; the networking part (another lane's) joins at the end. */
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

#endif

#if __has_include("xtl_net.h")
#include "xtl_net.h"
#endif
