// @flags /O2 /Ob1 /Gr
/* Answers questions about an object: the matrix of a node, whether the object or a parent is hidden,
   and the location and velocities of its topmost parent. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "object_queries.h"

struct s_object_query_view
{
	byte unknown00[4];
	byte flags;
	byte unknown05[0x14 - 0x5];
	long parent_index;
	byte unknown18[0x28 - 0x18];
	s_location location;
	byte unknown30[0x88 - 0x30];
	vector3f linear_velocity;
	vector3f angular_velocity;
	byte unknowna0[0xb4 - 0xa0];
	long havok_component_index;
	byte unknownb8[0xc1 - 0xb8];
	byte stationary : 1;
	byte unknownc1 : 7;
	byte unknownc2[0x116 - 0xc2];
	short node_matrices_offset;
};

struct s_object_query_header
{
	byte unknown00[2];
	byte flags;
	byte type;
	byte unknown04[4];
	s_object_query_view *object;
};

static inline s_object_query_header *object_query_header(long object_index)
{
	return (s_object_query_header *)g_object_headers->data + (object_index & 0xffff);
}

// Returns the matrix of one node of an object.
// @retail 0xb8bd0
transform4x3f *object_node_transform(long object_index, short node_index)
{
	s_object_query_view *object = object_query_header(object_index)->object;
	return (transform4x3f *)((byte *)object + object->node_matrices_offset) + node_index;
}

// Tells whether an object or any of its parents is hidden, by the object's own flag or by its table entry's.
// @retail 0xb9ce0
bool object_or_parent_hidden(long object_index)
{
	do
	{
		s_object_query_header *header = object_query_header(object_index);
		s_object_query_view *object = header->object;
		if ((header->flags & 0x10) || (object->flags & 1))
		{
			return true;
		}
		object_index = object->parent_index;
	} while (object_index != NONE);

	return false;
}

// Copies the location of an object's topmost parent. It returns the pointer it was given to match the
// original's code.
// @retail 0xba300
s_location *object_get_root_location(long object_index, s_location *location)
{
	long root_index = NONE;

	while (object_index != NONE)
	{
		root_index = object_index;
		object_index = object_query_header(object_index)->object->parent_index;
	}
	*location = object_query_header(root_index)->object->location;
	return location;
}

/* The parts of a physics component, an entry of g_havok_components, read here. */
struct s_object_query_havok_component
{
	byte unknown00[0x18];
	char rigid_body_index;
	byte unknown19[0x74 - 0x19];
	long rigid_body_count;
	byte unknown78[0xa0 - 0x78];
};

struct s_havok_component;
void havok_component_rigid_body_linear_velocity_get(s_havok_component *component, long rigid_body_index, vector3f *velocity);
void havok_component_rigid_body_angular_velocity_get(s_havok_component *component, long rigid_body_index, vector3f *velocity);

// Reads the linear and angular velocity of an object's topmost parent, from its physics body if it has one.
// Either output may be null. An object marked as stationary has no velocity.
// @retail 0xba1d0
void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity)
{
	long root_index = NONE;

	while (object_index != NONE)
	{
		root_index = object_index;
		object_index = object_query_header(object_index)->object->parent_index;
	}

	s_object_query_view *object = object_query_header(root_index)->object;
	if (object->havok_component_index != NONE)
	{
		s_object_query_havok_component *component = &((s_object_query_havok_component *)g_havok_components->data)[object->havok_component_index & 0xffff];
		long rigid_body_index = component->rigid_body_index >= 0 && component->rigid_body_index < component->rigid_body_count ? (short)component->rigid_body_index : (short)NONE;

		if (rigid_body_index != NONE)
		{
			bool stationary = TEST_FIELD_BIT(object->stationary);

			if (linear_velocity)
			{
				if (stationary)
				{
					*linear_velocity = *g_real_math_zero_vector3d;
				}
				else
				{
					havok_component_rigid_body_linear_velocity_get((s_havok_component *)component, rigid_body_index, linear_velocity);
				}
			}
			if (angular_velocity)
			{
				if (stationary)
				{
					*angular_velocity = *g_real_math_zero_vector3d;
				}
				else
				{
					havok_component_rigid_body_angular_velocity_get((s_havok_component *)component, rigid_body_index, angular_velocity);
				}
			}
			return;
		}
	}

	if (linear_velocity)
	{
		*linear_velocity = object->linear_velocity;
	}
	if (angular_velocity)
	{
		*angular_velocity = object->angular_velocity;
	}
}
