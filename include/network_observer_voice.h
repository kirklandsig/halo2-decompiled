/* The observer collects voice chat for the next packet to a party or match member. */

#ifndef NETWORK_OBSERVER_VOICE_H
#define NETWORK_OBSERVER_VOICE_H

#include "base_definitions.h"

/* Return the bytes written, or zero if voice is disabled, the channel has no member in the active
   voice session or no queued entry fits. One entry needs 15 bytes direct or 17 through the relay. */
long __stdcall network_observer_channel_write_voice(long channel_index, long capacity, byte *output);

#endif
