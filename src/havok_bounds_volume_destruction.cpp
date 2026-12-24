// @flags /O2 /GL- /GX
// Havok (third-party physics library): destroys the axis-aligned box volume that contact queries add to the
// physics world. The list of bodies goes first; then the base class tells the listeners.
#include "havok_bounds_volume.h"

// @retail 0x30b510
c_contact_query_bounds_volume::~c_contact_query_bounds_volume()
{
}

// @retail 0x30b5c0 deleting c_contact_query_bounds_volume
