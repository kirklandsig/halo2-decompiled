/* port/macos/sound/hostwidth.h: lets build.py's sound tests store game pointers
   at the Mac's own pointer width so they can run without a game image.
   The game's build never includes this. */
#define PORT_MACOS_HOSTWIDTH
#define PORT_ADDRESS(type) type
#define PORT_STORE(pointer) (pointer)
#define PORT_LOAD(type, address) (address)
typedef unsigned char *port_game_address;

/* stream.c, decoder.c and state.h choose the 4-byte method tables by
   __aarch64__ itself: take the host-pointer branch there too. Everything that
   needs the macro to be itself is read first (DWORD and LONG stay 4 bytes). */
#include "system_types.h"
#include <dirent.h>
#include <dlfcn.h>
#include <float.h>
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>
#undef __aarch64__
