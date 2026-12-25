/* The observer collects voice chat for the next packet to a party or match member. */

#ifndef NETWORK_OBSERVER_VOICE_H
#define NETWORK_OBSERVER_VOICE_H

#include "base_definitions.h"

/* The active voice session determines which member the channel reaches. The result is the number of bytes
   written. The voice packet writer needs at least 15 bytes of space. */
long __stdcall network_observer_channel_write_voice(long channel_index, long capacity, byte *output);

#endif
