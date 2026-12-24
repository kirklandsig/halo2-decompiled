// @flags /O2 /arch:SSE /Gr
/* SIMULATION_OBJECT_CORRECTION_CHOICE.CPP: the destructor of a reference object (vtable 0x452c1c)
   whose enable/disable virtual is the library's c_a::v2 (0x2d7240), over a
   base (vtable 0x452c30) that frees itself to the allocator at g_havok_memory_allocator with
   the size it keeps in its first word; and simulation_object_choose_correction, which selects how an
   object updates toward a target position */

#include "base_definitions.h"
#include "bit_vector.h"
#include "globals.h"
#include "havok_bsp_surface_keys.h"
#include "counted_reference_objects.h"

// Provides naming and type information for objects that carry an allocation size and reference count.
// @retail 0xa9f20 deleting c_reference_object

// Provides naming and type information for objects that carry an allocation size and reference count.
// @retail 0xdc370
c_reference_object::~c_reference_object()
{
    if (flags & 0x8000)
    {
        flags &= 0x7fff;
        /* the same object as the library's c_a, whose virtual retail calls directly */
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

struct s_corrected_object_view
{
	byte unknown000[0xb4];
	long havok_component_index;
	byte unknown0b8[0x134 - 0xb8];
	dword unit_flags;
};

struct s_biped_shapes_definition_view
{
	byte unknown000[0x264];
	s_part_table part_table;
};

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

/* picks how object_index moves to position (0 = ignore, 1 = snap, 2 = physics) */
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
