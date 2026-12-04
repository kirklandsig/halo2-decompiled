// @flags /O2 /GL- /GX
// Havok (third-party physics library): destroying the axis-aligned box
// volume that contact queries add to the world (0x30b480 builds it): its
// list of bodies found goes, then the listened object under it.
#include "contact_query_bounds_30b480.h"

// @retail 0x30b510
c_contact_query_bounds_volume::~c_contact_query_bounds_volume()
{
}

// @retail 0x30b5c0 deleting c_contact_query_bounds_volume
