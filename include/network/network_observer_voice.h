/* The network observer collects voice chat for the next packet to a party or match member.
   The observer manages the channels to remote machines. */

#ifndef NETWORK_OBSERVER_VOICE_H
#define NETWORK_OBSERVER_VOICE_H

#include "base_definitions.h"

/* Write queued voice for the machine at the other end of the channel. Return the bytes written, or zero if
   voice is disabled, the channel has no member in the active voice session or no queued entry fits.
   Each entry carries 10 bytes of one player's speech. Writing it clears this machine from its recipients.
   A packet with one entry takes 15 bytes direct or 17 to the relay, the machine that passes voice on. Each
   further entry takes 11 or 13, and 2 more if it is the first of another speaker. */
long __stdcall network_observer_channel_write_voice(long channel_index, long capacity, byte *output);

#endif
