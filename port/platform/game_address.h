/* Shared storage alone has the game's pointer width. A pointer passed
   by value, or kept privately by the host, has the host's own type. */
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

typedef PORT_ADDRESS(unsigned char *) port_game_address;

#endif
