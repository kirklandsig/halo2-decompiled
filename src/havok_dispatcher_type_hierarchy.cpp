// @flags /O2 /GL- /GX
// The dispatcher groups shape types that can share collision handlers.
// It also holds a reference to each response object in its table.

#include "havok_agent_table.h"
#include "havok_dispatcher_type_hierarchy.h"

// Each occupied slot releases one reference, even when several slots share an object.
// @retail 0x2e6160 deleting
// @retail 0x2e6080
s_havok_collision_dispatcher::~s_havok_collision_dispatcher()
{
	for (int i = 0; i < 8; i++)
	{
		for (int j = 0; j < 8; j++)
		{
			c_sized_reference_base *object = response_objects[i][j];
			if (object)
			{
				object->reference_count--;
				if (object->reference_count == 0)
					delete object;
			}
		}
	}
}

// The default alternatives include convex shapes, collections, trees and height fields.
// @retail 0x2e6190
void __cdecl havok_register_default_alternate_types(s_havok_collision_dispatcher *table)
{
	table->havok_dispatcher_add_alternate_type(4, 1);
	table->havok_dispatcher_add_alternate_type(5, 1);
	table->havok_dispatcher_add_alternate_type(6, 1);
	table->havok_dispatcher_add_alternate_type(7, 1);
	table->havok_dispatcher_add_alternate_type(8, 1);
	table->havok_dispatcher_add_alternate_type(0x17, 1);
	table->havok_dispatcher_add_alternate_type(0xb, 2);
	table->havok_dispatcher_add_alternate_type(0xa, 2);
	table->havok_dispatcher_add_alternate_type(0x13, 3);
	table->havok_dispatcher_add_alternate_type(1, 0x10);
	table->havok_dispatcher_add_alternate_type(0x12, 0xd);
	table->havok_dispatcher_add_alternate_type(0xe, 0xd);
}
