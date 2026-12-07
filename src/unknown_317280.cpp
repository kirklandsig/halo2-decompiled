// @flags /O2 /GL- /GX
// Havok (third-party physics library): the destructor of an object built on
// two interfaces that owns seven arrays (of 4-, 16- and 8-byte elements),
// each giving its storage back to the allocator unless it does not own it.
#include "owner_317280.h"

// @retail 0x317280
owner_317280::~owner_317280()
{
}

// @retail 0x317fe0 deleting owner_317280
// the deleting destructor reached through the second interface, at 0x1c
// @retail 0x317270 adjustor owner_317280 0x1c
