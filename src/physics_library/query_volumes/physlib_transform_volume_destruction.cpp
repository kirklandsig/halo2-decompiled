// @flags /O2 /GL- /GX
// The transform query volume frees its list of overlapping bodies before the base class
// notifies the remaining destruction listeners in reverse order.
#include "physlib_transform_query_volume.h"

// @retail 0x30bb90
c_contact_query_transform_volume::~c_contact_query_transform_volume()
{
}
