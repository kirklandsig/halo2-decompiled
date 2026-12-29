// @flags /O2 /Ob1 /GL-
// The notifier for overlaps involving query volumes owns no resources.
// Its deleting destructor returns four bytes to the allocator under tag 0x1c.

#include "physlib_volume_notifications.h"

// @retail 0x30c610 deleting c_physlib_volume_pair_notifier

// @retail 0x30c640
c_physlib_volume_pair_notifier::~c_physlib_volume_pair_notifier()
{
}
