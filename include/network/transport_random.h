/* Random bytes for identifiers of games and sessions. */

#ifndef TRANSPORT_RANDOM_H
#define TRANSPORT_RANDOM_H

#include "base_definitions.h"

/* Fills a buffer with count random bytes. The network library supplies them once the address cache is
   ready. Until then the generator mixes a random value with the tick count and the current time for its
   seed. */
void __fastcall transport_get_random_bytes(long count, byte *buffer);

#endif
