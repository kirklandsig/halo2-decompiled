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

struct handle_pair_316dd0;
struct pair_316110;

class merger_316dd0
{
public:
	void function_316dd0(handle_pair_316dd0 const *pair);
};

class cache_316110
{
public:
	void function_316110(pair_316110 const *pair);
};

// Both operations take the secondary interface at offset 0x1c.
void owner_317280::slot_1(void const *pair)
{
	pair_handler_30dc80 &handler = *this;
	((merger_316dd0 &)handler).function_316dd0((handle_pair_316dd0 const *)pair);
}

void owner_317280::slot_2(void const *pair)
{
	pair_handler_30dc80 &handler = *this;
	((cache_316110 &)handler).function_316110((pair_316110 const *)pair);
}
