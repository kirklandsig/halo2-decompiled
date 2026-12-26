/* port/macos/sound/hostwidth.h: FOR TESTS ONLY (build.py). The game's stored
   pointers at the host's own width, so that the sound's test programs, which
   have no game image, run on a Mac. The game's build never includes this. */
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
