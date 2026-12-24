#ifndef HAVOK_REVERSED_COLLECTORS_H
#define HAVOK_REVERSED_COLLECTORS_H
// Havok (third-party physics library): the collectors a pair query uses when
// it runs with its two sides given the other way round: one passes each pair
// on with the sides swapped back (its table is at 0x412980), the other passes
// each hit on as seen from the other side, keeping the nearest distance (its
// table is at 0x412970).

#include "havok_flip_collectors.h"

typedef c_havok_flip_body_pair_collector c_havok_reversed_pair_collector;
typedef c_havok_flip_point_collector c_havok_reversed_point_collector;
#endif
