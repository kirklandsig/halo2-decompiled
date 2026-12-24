// @flags /O2 /Ob1 /GL-
// Havok (third-party physics library): the destructor of a class with a
// vtable (0x41387c) and nothing to release, which gives its 4 bytes back to
// the allocator with tag 0x1c.
#include "havok_volume_notifications.h"

// Tells each query volume about the other collidable when a pair starts or ends.
// @retail 0x30c610 deleting c_havok_volume_pair_notifier

// Tells each query volume about the other collidable when a pair starts or ends.
// @retail 0x30c640
c_havok_volume_pair_notifier::~c_havok_volume_pair_notifier()
{
}
