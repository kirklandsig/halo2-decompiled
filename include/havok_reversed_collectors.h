/* During a reversed query the pair collector swaps each pair back without copying the receiver's stop flag.
   The point collector moves the contact to the other body, reverses the normal and adopts the receiver's
   distance limit after forwarding each hit. */

#ifndef HAVOK_REVERSED_COLLECTORS_H
#define HAVOK_REVERSED_COLLECTORS_H

#include "havok_flip_collectors.h"

typedef c_havok_flip_body_pair_collector c_havok_reversed_pair_collector;
typedef c_havok_flip_point_collector c_havok_reversed_point_collector;

#endif
