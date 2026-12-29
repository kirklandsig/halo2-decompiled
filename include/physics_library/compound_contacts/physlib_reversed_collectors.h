/* During a reversed query the pair collector swaps each pair back without copying the receiver's stop flag.
   The point collector moves the contact to the other body, reverses the normal and adopts the receiver's
   distance limit after forwarding each hit. */

#ifndef PHYSLIB_REVERSED_COLLECTORS_H
#define PHYSLIB_REVERSED_COLLECTORS_H

#include "physlib_flip_collectors.h"

typedef c_physlib_flip_body_pair_collector c_physlib_reversed_pair_collector;
typedef c_physlib_flip_point_collector c_physlib_reversed_point_collector;

#endif
