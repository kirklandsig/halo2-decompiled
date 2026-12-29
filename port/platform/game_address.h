/* A pointer in a record that the game and the port share. The game's addresses
   have 4 bytes; in 64-bit code the host's have 8. So such a field is declared as
   PORT_ADDRESS(type), written with PORT_STORE and read with PORT_LOAD. A pointer
   that is passed by value, or that only the port keeps, has the host's own type.
   In 64-bit code PORT_STORE keeps the low 4 bytes, so store only a pointer into
   memory that the game can address. The app checks this and ends the program
   for any other (port_app_word, port/compat/not_x86/app_image.c).
   Where both have 4 bytes the three change nothing. */
#ifndef PORT_GAME_ADDRESS_H
#define PORT_GAME_ADDRESS_H

#if defined(__aarch64__)
#define PORT_ADDRESS(type) unsigned int
#ifdef PORT_APP
#define PORT_STORE(pointer) PORT_APP_WORD(pointer)
#else
#define PORT_STORE(pointer) ((unsigned int)(__UINTPTR_TYPE__)(pointer))
#endif
#if defined(__APPLE__)
/* The Mac keeps the game's memory at a base above 4 GB (port/macos/pass). The
   host's own pointers into it carry the base, so a loaded address must too, or
   comparing the two fails. Values below 0x10000 (null, small handles) stay. */
#include "../macos/pass/guest_bias.h"
static inline __UINTPTR_TYPE__ port_address_load(unsigned int address)
{
	return address < 0x10000u ? address : GUEST_BIAS | address;
}
#define PORT_LOAD(type, address) ((type)port_address_load((unsigned int)(__UINTPTR_TYPE__)(address)))
#else
#define PORT_LOAD(type, address) ((type)(__UINTPTR_TYPE__)(address))
#endif
#else
#define PORT_ADDRESS(type) type
#define PORT_STORE(pointer) (pointer)
#define PORT_LOAD(type, address) (address)
#endif

/* a pointer of the game's whose own type the port does not need */
typedef PORT_ADDRESS(unsigned char *) port_game_address;

#endif
