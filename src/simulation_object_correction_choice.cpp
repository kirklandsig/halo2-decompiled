// @flags /O2 /arch:SSE /Gr
/* How an object is brought to a position that came over the network: at once, by its physics, or not at all.
   The file also has the destructor of the counted objects that the physics shapes are built on, one of which
   is needed here for a single test. */

#include "base_definitions.h"
#include "bit_vector.h"
#include "globals.h"
#include "havok_bsp_surface_keys.h"
#include "counted_reference_objects.h"

// @retail 0xa9f20 deleting c_reference_object

// Takes the object out of the registry of names if it has a name (bit 15 of the flags).
// @retail 0xdc370
c_reference_object::~c_reference_object()
{
    if (flags & 0x8000)
    {
        flags &= 0x7fff;
        // c_a is the same class under another name. The direct call matches the original's code.
        ((c_a *)(void *)this)->c_a::v2(false);
    }
}

c_z_capsule_temp::~c_z_capsule_temp()
{
}

#include "simulation_objects.h"

#ifndef MAX
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif

bool biped_is_moving_freely(long index);
point3f *object_get_world_position(long object_index, point3f *result);
inline transform4x3f *object_compute_world_transform(long object_index, transform4x3f *matrix);
bool havok_shape_has_contact(transform4x3f const *matrix, void *shape, long excluded_component, long filter);

class c_part;
struct s_pair_element;
struct s_single_element;
/* the lists of physics shapes of a definition; get_shape finds one of them by its place */
struct s_part_table
{
	byte unknown00[0x20];
	long pair_a_count;
	s_pair_element *pairs_a;
	long single_count;
	s_single_element *singles;
	long pair_b_count;
	s_pair_element *pairs_b;
	void construct_shapes();
	c_part *get_shape(long index);
};

/* the object fields read here; bit 27 of unit_flags is set when damage has flung a biped */
struct s_corrected_object_view
{
	byte unknown000[0xb4];
	long havok_component_index;
	byte unknown0b8[0x134 - 0xb8];
	dword unit_flags;
};

/* the definition of a biped, with its physics shapes */
struct s_biped_shapes_definition_view
{
	byte unknown000[0x264];
	s_part_table part_table;
};

/* a physics shape; v5 returns its kind, which is 7 for a capsule */
class c_z_shape_view
{
public:
	virtual void v0() = 0;
	virtual void v1() = 0;
	virtual void v2() = 0;
	virtual void v3() = 0;
	virtual void v4() = 0;
	virtual long v5() = 0;
};

extern real g_havok_contact_margin;

/* Chooses how an object takes a received position: 0 not at all, 1 at once, 2 through its physics. mode says
   where the position comes from:
   0  the host's state of an object
   1  the same for a unit that a player of this client controls: only a large error is corrected, at once
   2  the motion that a player's machine sends for its own unit or vehicle: a large error is ignored
   An error is large above 2 units, or 3 in mode 1; for a vehicle these are 5 and 8. In modes 0 and 2 an error
   above 0.2, or 0.8 for a biped that moves freely and 1.5 for one that damage has flung, is corrected at
   once. A smaller one is corrected through the physics if the object is a biped, a vehicle or a crate, and
   else at once as well. An object that is attached to another one stays where it is. Except on a client, a
   biped that would touch something at the new position goes there through its physics. */
// @retail 0xa9f70
long __stdcall simulation_object_choose_correction(long object_index, long mode, point3f const *position)
{
	s_object_view *object = ((s_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	bool is_far = false;
	bool is_near = false;
	point3f current;
	object_get_world_position(object_index, &current);
	bool type_one = (bool)(((dword)(1 << object->type) >> 1) & 1);
	if (position)
	{
		real near_distance = 0.2f;
		if (biped_is_moving_freely(object_index))
		{
			s_corrected_object_view *active = (s_corrected_object_view *)((s_object_header *)g_object_headers->data)[object_index & 0xffff].object;
			near_distance = field_bit_test(active->unit_flags, 27) ? 1.5f : 0.8f;
		}
		real far_distance;
		if (mode == 1)
		{
			far_distance = type_one ? 8.0f : 3.0f;
		}
		else
		{
			far_distance = type_one ? 5.0f : 2.0f;
		}
		vector3f delta;
		vector3d_from_points3d(&current, position, &delta);
		is_far = delta.i * delta.i + delta.j * delta.j + delta.k * delta.k > far_distance * far_distance;
		vector3d_from_points3d(&current, position, &delta);
		is_near = delta.i * delta.i + delta.j * delta.j + delta.k * delta.k > near_distance * near_distance;
	}
	long selection;
	bool check_mask = false;
	if (object->parent_index == NONE)
	{
		switch (mode)
		{
		case 0:
			if (!is_near)
			{
				check_mask = true;
			}
			else
			{
				selection = 1;
			}
			break;
		case 1:
			selection = is_far ? 1 : 0;
			break;
		case 2:
			if (is_far)
			{
				selection = 0;
			}
			else if (!is_near)
			{
				check_mask = true;
			}
			else
			{
				selection = 1;
			}
			break;
		default:
			__assume(0);
		}
	}
	else
	{
		selection = 0;
	}
	if (check_mask)
	{
		s_object_header *header = &((s_object_header *)g_object_headers->data)[object_index & 0xffff];
		dword mask = 1 << header->type_and_cluster[0];
		selection = 2;
		if (!((mask & 0x3) || (mask & 0x800)))
		{
			selection = 1;
		}
	}
	if (g_current_game_options->mode != 4 && position)
	{
		if (((s_object_header *)g_object_headers->data)[object_index & 0xffff].type_and_cluster[0] == 0 && selection == 1)
		{
			s_object_view *biped = ((s_object_header *)g_object_headers->data)[object_index & 0xffff].object;
			s_biped_shapes_definition_view *definition = (s_biped_shapes_definition_view *)g_tag_instances[biped->definition_index & 0xffff].bytes;
			c_z_shape_view *shape = (c_z_shape_view *)definition->part_table.get_shape(0);
			if (shape->v5() == 7)
			{
				c_z_capsule_temp const *capsule_shape = (c_z_capsule_temp const *)shape;
				real margin = g_havok_contact_margin + 0.001f;
				bool hit;
				{
					c_z_capsule_temp capsule(&capsule_shape->first_point, &capsule_shape->second_point, MAX(g_havok_contact_margin, capsule_shape->radius - margin));
					transform4x3f matrix;
					object_compute_world_transform(object_index, &matrix);
					matrix.position = *position;
					hit = havok_shape_has_contact(&matrix, &capsule, ((s_corrected_object_view *)biped)->havok_component_index, 9);
				}
				if (hit)
				{
					selection = 2;
				}
			}
		}
	}
	return selection;
}
