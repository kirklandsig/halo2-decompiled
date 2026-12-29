// @flags /O2 /GL- /GX
// Destroys the collision dispatcher and gives back the references in its table of response objects.
// A response object is a contact factory. The table has one for each pair of collision response types, which decide
// what the contacts of two bodies do. The dispatcher holds one reference for each occupied slot.

#include "physlib_agent_table.h"

enum
{
	k_physlib_response_type_count = 8
};

// Releases all response objects in the dispatcher's table and deletes any whose reference count reaches zero.
// Each occupied slot releases one reference, even when several slots share an object.
// @retail 0x2e6160 deleting
// @retail 0x2e6080
s_physlib_collision_dispatcher::~s_physlib_collision_dispatcher()
{
	for (int i = 0; i < k_physlib_response_type_count; i++)
	{
		for (int j = 0; j < k_physlib_response_type_count; j++)
		{
			c_sized_reference_base *object = response_objects[i][j];
			if (object)
			{
				object->reference_count--;
				if (object->reference_count == 0)
				{
					delete object;
				}
			}
		}
	}
}
