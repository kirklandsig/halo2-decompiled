#ifndef SIDE_SWAP_COLLECTORS_2EB1D0_H
#define SIDE_SWAP_COLLECTORS_2EB1D0_H
// Havok (third-party physics library): the collectors a pair query uses when
// it runs with its two sides given the other way round: one passes each pair
// on with the sides swapped back (its table is at 0x412980), the other passes
// each hit on as seen from the other side, keeping the nearest distance (its
// table is at 0x412970).

#include "lane_b_flip_collectors.h"

typedef c_havok_flip_body_pair_collector swapped_collector_2eb1d0;
typedef c_havok_flip_point_collector flipped_collector_2ed110;
#endif
