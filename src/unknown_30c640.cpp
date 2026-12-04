// @flags /O2 /Ob1 /GL-
// Havok (third-party physics library): the destructor of a class with a
// vtable (0x41387c) and nothing to release, which gives its 4 bytes back to
// the allocator with tag 0x1c.
#include "pair_notifications_315e70.h"

// @retail 0x30c610 deleting dispatcher_315e70

// @retail 0x30c640
dispatcher_315e70::~dispatcher_315e70()
{
}
