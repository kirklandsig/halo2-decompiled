/* The observer collects voice chat for the next packet to a party or match member. */

#ifndef NETWORK_OBSERVER_VOICE_H
#define NETWORK_OBSERVER_VOICE_H

#include "base_definitions.h"

/* Return the byte count written for this member. Disabled voice, no matching member in the active
   voice session or less than 15 bytes of space gives zero. */
long __stdcall network_observer_channel_write_voice(long channel_index, long capacity, byte *output);

#endif
