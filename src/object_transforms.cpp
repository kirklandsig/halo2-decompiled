// @flags /O2 /Ob1 /arch:SSE /Gr
/* Where an object is and how its nodes stand: its matrix in the world, its velocities, the clusters of the
   map it is in, searches for objects near a point, and the step from an animation pose to the node matrices.
   Also the defaults for placing a new object, and the two scripted lights. */

#include "object_lifecycle.h"
#include "object_tag_definitions.h"
#include "base_definitions.h"
#include "bit_vector.h"
#include "globals.h"
#include "real_math_types.h"
#include "effects.h"
#include "placement_identifier.h"
#include <string.h>
#include <xmmintrin.h>

#include "object_masks_storage.h"
#include "slot_handler.h"
#include "sample_mask_storage.h"
#include "matrices_storage.h"
#include "orientations_storage.h"
#include "partition_colliding_storage.h"
#include "partition_noncolliding_storage.h"

/* An object as this file reads it. The object ends in blocks of varying size, reached through offsets from
   its start, NONE when it has no such block: at +0x10e the orientations it blends from, at +0x112 its node
   orientations, at +0x116 its node matrices and at +0x12a its animation state. Bits of the flags at +0x04:
   9: it is among the collidable objects of a cluster; 10: it is mirrored; 29: its node orientations are left
   alone instead of being animated; 30: some of its nodes were skipped when it was last animated. */
struct s_object_transform_view
{
	long definition_index;
	byte unknown004[0x14 - 4];
	long parent_index;
	char parent_node;
	byte unknown019[0x64 - 0x19];
	point3f position;
	vector3f forward;
	vector3f up;
	byte unknown088[0x116 - 0x88];
	short node_matrices_offset;
};

struct s_object_transform_header
{
	byte unknown00[8];
	s_object_transform_view *object;
};

__declspec(noinline) void matrix4x3_from_position_and_axes(transform4x3f *out, point3f const *position,
	vector3f const *forward, vector3f const *up);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b,
	transform4x3f *result);

inline transform4x3f *object_compute_world_transform(long object_index, transform4x3f *matrix);

// Builds an object's matrix in the world from its position and axes and the parent node it is on. The
// object's scale and mirroring are not in it; object_build_root_matrix handles those.
// @retail 0xba160
transform4x3f *object_compute_world_transform(long object_index, transform4x3f *matrix)
{
	transform4x3f *const *matrix_reference = &matrix;
	s_record_pool *objects = g_object_headers;
	s_object_transform_view *object = ((s_object_transform_header *)objects->data)[object_index & 0xffff].object;

	matrix4x3_from_position_and_axes(*matrix_reference, &object->position, &object->forward, &object->up);
	if (object->parent_index != NONE)
	{
		s_object_transform_view *parent = ((s_object_transform_header *)objects->data)[object->parent_index & 0xffff].object;
		transform4x3f *nodes = (transform4x3f *)((byte *)parent + parent->node_matrices_offset);

		matrix4x3_concatenate(&nodes[object->parent_node], matrix, matrix);
	}
	return matrix;
}

struct s_velocity_object
{
	byte unknown000[0x88];
	vector3f linear_velocity;
	vector3f angular_velocity;
	byte unknown0a0[0xd4 - 0xa0];
	long synchronization_index;
};

struct s_velocity_object_header
{
	byte unknown00[8];
	s_velocity_object *object;
};

void simulation_entity_mark_changed(long index, dword mask);

// Stores the velocities that are given and returns the update flags for them: 0x10 linear, 0x20 angular.
static __forceinline dword object_velocity_write(s_velocity_object *object, vector3f const *linear, vector3f const *angular)
{
    dword mask = 0;
    if (linear)
    {
        object->linear_velocity = *linear;
        mask |= 0x10;
    }
    if (angular)
    {
        object->angular_velocity = *angular;
        mask |= 0x20;
    }
    return mask;
}

// Stores an object's linear and angular velocity, either of which may be NULL to stay as it is, and marks
// them for sending over the network unless skip_update is set.
// @retail 0xb7740
void object_store_velocities(long object_index, vector3f const *linear_velocity,
	vector3f const *angular_velocity, bool skip_update)
{
	object_index &= 0xffff;
	s_velocity_object *object = ((s_velocity_object_header *)g_object_headers->data)[object_index].object;
	dword update_mask = object_velocity_write(object, linear_velocity, angular_velocity);
	if (!skip_update && update_mask)
	{
		long index = ((s_velocity_object_header *)g_object_headers->data)[object_index].object->synchronization_index;
		if (index != NONE)
			simulation_entity_mark_changed(index, update_mask);
	}
}

struct s_object_list;
extern s_object_list *g_object_globals;

// Checks whether the object globals exist and objects are at present connected to the map.
// @retail 0xb8820
long objects_are_connected_to_map()
{
	if (g_object_globals && *(byte *)g_object_globals)
		return 1;
	return 0;
}

struct s_havok_component;
void havok_component_remove_from_world(s_havok_component *component);
void havok_component_add_to_world(s_havok_component *component);

// Takes an object's Havok component out of the physics world and clears its physics flag.
// @retail 0xb8840
void object_physics_remove_from_world(long object_index)
{
	byte *object = (byte *)((s_object_transform_header *)g_object_headers->data)[object_index & 0xffff].object;
	long component_index = *(long *)(object + 0xb4);
	if (component_index != NONE)
	{
		s_havok_component *component = (s_havok_component *)(g_havok_components->data + (component_index & 0xffff) * 0xa0);
		havok_component_remove_from_world(component);
	}
	object[0xc0] &= ~0x40;
}

// Puts an object's Havok component into the physics world and sets its physics flag.
// @retail 0xb8890
void __stdcall object_physics_add_to_world(long object_index)
{
	long const *index_reference = &object_index;
	byte *object = (byte *)((s_object_transform_header *)g_object_headers->data)[*index_reference & 0xffff].object;
	long component_index = *(long *)(object + 0xb4);
	if (component_index != NONE)
	{
		s_havok_component *component = (s_havok_component *)(g_havok_components->data + (component_index & 0xffff) * 0xa0);
		havok_component_add_to_world(component);
	}
	object[0xc0] |= 0x40;
}

/* an attachment in an object's definition; value is its marker name */
struct s_object_named_value
{
	byte unknown00[8];
	long value;
	byte unknown0c[0x18 - 0xc];
};

/* the attachments block of an object's definition */
struct s_object_named_values
{
	byte unknown00[0x94];
	long count;
	s_object_named_value *entries;
};

// Returns the marker name of one attachment in an object's definition, or -1.
// @retail 0xb8c40
long object_definition_attachment_marker(long object_index, short entry_index)
{
	long result = NONE;
	s_object_transform_view *object = ((s_object_transform_header *)g_object_headers->data)[object_index & 0xffff].object;
	s_object_named_values *definition = (s_object_named_values *)g_tag_instances[object->definition_index & 0xffff].bytes;
	if (entry_index >= 0 && entry_index < definition->count)
		result = definition->entries[entry_index].value;
	return result;
}

struct s_object_link_owner
{
	byte unknown00[8];
	s_record_pool *references;
};

struct s_object_link_iterator
{
	s_object_link_owner *owner;
	long index;
};

struct s_object_link_entry
{
	byte unknown00[4];
	short value;
	byte unknown06[2];
	long next;
};

// Returns the next cluster of a walk over the clusters an object is in, or -1. Like the other
// walks here, it loads the following entry into the cache ahead of time.
// @retail 0xb8b20
short object_cluster_walk_advance(s_object_link_iterator *iterator)
{
	short result;
	s_record_pool *references = iterator->owner->references;
	if (iterator->index != NONE)
	{
		long size = references->size;
		byte *data = references->data;
		s_object_link_entry *entry = (s_object_link_entry *)(data + (iterator->index & 0xffff) * size);
		long next = entry->next;
		if (next != NONE)
			_mm_prefetch((char const *)(data + (next & 0xffff) * size), _MM_HINT_T0);
		iterator->index = next;
		result = entry->value;
	}
	else
	{
		result = NONE;
	}
	return result;
}

struct s_object_partition_record_ab
{
	short type;
	word flags;
	point3f centre;
	real radius;
};

struct s_object_partition_view_ab
{
	long tag_index;
	dword flags;
	byte unknown08[0x40 - 8];
	point3f centre;
	real radius;
	byte unknown50[0xaa - 0x50];
	char type;
};

struct s_object_partition_header_ab
{
	byte unknown00[8];
	s_object_partition_view_ab *object;
};

word collision_object_flags(long object_index);

// Fills the type, collision flags and bounding sphere kept for an object in each cluster it is in.
// @retail 0xb88e0
void object_build_cluster_record(long object_index, s_object_partition_record_ab *record)
{
	s_object_partition_view_ab *object = ((s_object_partition_header_ab *)g_object_headers->data)[object_index & 0xffff].object;
	word flags = 0;
	if ((bool)((object->flags >> 9) & 1))
		flags = collision_object_flags(object_index);
	record->type = object->type;
	record->flags = flags;
	record->centre = object->centre;
	record->radius = object->radius;
}

void cluster_partition_update_payload(s_cluster_partition *partition, long reference_index, long data_index, long payload_size, void const *payload);

inline void object_refresh_cluster_record(long object_index);

// Rebuilds the record of a collidable object in the clusters it is in.
// @retail 0xb8b70
void object_refresh_cluster_record(long object_index)
{
    s_object_partition_header_ab *header = &((s_object_partition_header_ab *)g_object_headers->data)[object_index & 0xffff];
    s_object_partition_view_ab *object = header->object;
    if ((*((byte *)header + 2) & 0x40) && (bool)((object->flags >> 9) & 1))
    {
        s_object_partition_record_ab record;
        object_build_cluster_record(object_index, &record);
        cluster_partition_update_payload((s_cluster_partition *)&g_partition_colliding_storage,
            *(long *)((byte *)object + 0x60), object_index, sizeof(record), &record);
    }
}

/* one object in the list of a cluster, with the record kept for it there */
struct s_partition_object_link_ab
{
	long salt;
	long object_index;
	long next;
	s_object_partition_record_ab record;
};

/* the record of an object in a cluster (s_object_partition_record_ab) as the walks return it */
struct s_object_cluster_reference
{
	byte type;
	byte unknown01;
	word flags;
	point3f center;
	real radius;
};

struct s_object_cluster_iterator
{
	long next;
};

// Returns the object a walk over the objects of a cluster is at, with its record, and moves the walk on.
static __forceinline long object_cluster_next_ab(s_record_pool *array, s_object_cluster_iterator *iterator, s_object_cluster_reference **record)
{
	long result;
	if (iterator->next != NONE)
	{
		long *size = &array->size;
		byte **data = &array->data;
		s_partition_object_link_ab *link = (s_partition_object_link_ab *)(*data + (iterator->next & 0xffff) * *size);
		long next = link->next;
		*record = (s_object_cluster_reference *)&link->record;
		if (next != NONE)
			_mm_prefetch((char const *)(*data + (next & 0xffff) * *size), _MM_HINT_T0);
		iterator->next = next;
		result = link->object_index;
	}
	else
	{
		result = NONE;
	}
	return result;
}

// Starts a walk over the collidable objects in a cluster and returns the first, or -1.
// @retail 0xb8940
long cluster_first_collidable_object(long cluster_index, s_object_cluster_reference **record, s_object_cluster_iterator *iterator)
{
	iterator->next = ((long *)g_partition_colliding_storage.cluster_first_data_references)[(short)cluster_index];
	return object_cluster_next_ab((s_record_pool *)g_partition_colliding_storage.data_references, iterator, record);
}

// Returns the next collidable object of a cluster walk and its record, or -1.
// @retail 0xb89b0
long cluster_next_collidable_object(s_object_cluster_reference **record, s_object_cluster_iterator *iterator)
{
    return object_cluster_next_ab((s_record_pool *)g_partition_colliding_storage.data_references, iterator, record);
}

// Starts a walk over the objects without collision in a cluster and returns the first, or -1.
// @retail 0xb8a10
long cluster_first_noncollidable_object(long cluster_index, s_object_cluster_reference **record, s_object_cluster_iterator *iterator)
{
	iterator->next = ((long *)g_partition_noncolliding_storage.cluster_first_data_references)[(short)cluster_index];
	return object_cluster_next_ab((s_record_pool *)g_partition_noncolliding_storage.data_references, iterator, record);
}

/* the data an object is created from (0xc4 bytes) */
struct s_placement_defaults_ab
{
	long tag_index;
	s_scenario_identifier_ab identifier;
	long model_variant_override;
	long scenario_index;
	byte bsp_policy;
	byte unknown15[3];
	dword flags;
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear_velocity;
	vector3f angular_velocity;
	real scale;
	long player_index;
	long object_index;
	long team;
	s_effect_owner owner;
	long change_color_mask;
	byte unknown78[0xb4 - 0x78];
	short creature_ai_type;
	byte unknownb6[2];
	byte has_location;
	byte unknownb9[0xc4 - 0xb9];
};

struct s_placement_source_ab
{
	byte unknown00[0xaa];
	byte type;
	byte unknownab[0xc0 - 0xab];
	word physics_and_script_flags;
	byte unknownc2[0x138 - 0xc2];
	short team;
	byte unknown13a[2];
	long player_index;
};

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);

#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

// Fills the data for creating an object with defaults. object_index is the object that creates it, or NONE: a
// biped or vehicle passes on its team and player. Without an owner the owner fields are NONE.
// @retail 0xb7930
void object_placement_set_defaults(void *data, long tag_index, long object_index, s_effect_owner const *owner)
{
	s_placement_defaults_ab *placement = (s_placement_defaults_ab *)data;
	memset(placement, 0, sizeof(*placement));
	placement->tag_index = tag_index;
	placement->model_variant_override = 0;
	memset(&placement->flags, 0, sizeof(placement->flags));
	placement->forward = *g_real_math_forward3d;
	placement->up = *g_real_math_up3d;
	placement->scale = 1.0f;
	placement->change_color_mask = 0;
	short *unknown_b4 = &placement->creature_ai_type;
	*unknown_b4 = NONE;
	placement->bsp_policy = 0;
	s_placement_source_ab *object = (s_placement_source_ab *)object_try_get(object_index, NONE);
	placement->team = NONE;
	placement->player_index = NONE;
	if (object)
	{
		placement->object_index = object_index;
		SET_FLAG(placement->flags, 5, (bool)((object->physics_and_script_flags >> 2) & 1));
		if ((1 << object->type) & 3)
		{
			placement->player_index = object->player_index;
			placement->team = object->team;
		}
	}
	else
		placement->object_index = NONE;
	if (owner)
		placement->owner = *owner;
	else
	{
		placement->owner.object_index = NONE;
		placement->owner.player_index = NONE;
		placement->owner.team = NONE;
	}
	s_scenario_identifier_ab *identifier = &placement->identifier;
	identifier->type = NONE;
	identifier->source = NONE;
	identifier->origin_bsp = NONE;
	identifier->unique_id = NONE;
	placement->scenario_index = NONE;
	placement->has_location = 0;
}

/* an object type definition: where the scenario keeps the placements of the type (offsets into g_scenario) */
struct s_scenario_type_ab
{
	byte unknown00[0xa];
	short block_offset;
	short palette_offset;
	short element_size;
};

struct s_scenario_block_ab
{
	long count;
	byte *elements;
};

#define SCENARIO_TYPE_AB(type) ((s_scenario_type_ab *)g_object_type_definition_table[type])

// Finds the scenario's placement entry that an identifier names, and its index, or NULL. Only identifiers of
// source 0 and 1 name a placement.
// @retail 0xb7a40
void *__stdcall scenario_find_placed_object(s_scenario_identifier_ab const *identifier, long *index_out)
{
	char source = identifier->source;
	void *result = NULL;
	long source_kind = source;
	if (source_kind == 1 || source_kind == 0)
	{
		char type = identifier->type;
		if (SCENARIO_TYPE_AB(type)->block_offset != NONE)
		{
			long size = SCENARIO_TYPE_AB(type)->element_size;
			s_scenario_block_ab *block = (s_scenario_block_ab *)((byte *)g_scenario + SCENARIO_TYPE_AB(type)->block_offset);
			for (long i = 0; i < block->count; i++)
			{
				byte *element = block->elements + i * size;
				s_scenario_identifier_ab *current = (s_scenario_identifier_ab *)(element + 0x28);
				if (placement_identifier_equal(current, identifier))
				{
					if (index_out)
						*index_out = i;
					result = element;
					break;
				}
			}
		}
	}
	return result;
}

static inline void identity_transform_ab(transform4x3f *matrix)
{
    matrix->scale = 1.0f;
    matrix->forward.i = 1.0f;
    matrix->forward.j = 0.0f;
    matrix->forward.k = 0.0f;
    matrix->left.i = 0.0f;
    matrix->left.j = 1.0f;
    matrix->left.k = 0.0f;
    matrix->up.i = 0.0f;
    matrix->up.j = 0.0f;
    matrix->up.k = 1.0f;
    matrix->position.x = 0.0f;
    matrix->position.y = 0.0f;
    matrix->position.z = 0.0f;
}

// Builds a matrix from position, axes, scale and mirroring, below a parent matrix if there is one. The
// parent's scale only moves the object: its size and mirroring do not pass to the object.
// @retail 0xbdc40
void object_build_root_matrix(point3f const *position, vector3f const *forward, vector3f const *up, real scale, bool mirrored, transform4x3f const *parent, bool parent_mirrored, transform4x3f *out)
{
    transform4x3f translation;
    transform4x3f rotation;
    transform4x3f temporary;
    identity_transform_ab(&translation);
    translation.position = *position;
    rotation.scale = 1.0f;
    rotation.forward = *forward;
    vector3f const *f = forward; /* Written this way to match the original's code. */
    rotation.left.i = up->j * f->k - f->j * up->k;
    rotation.left.j = forward->i * up->k - up->i * forward->k;
    rotation.left.k = forward->j * up->i - forward->i * up->j;
    rotation.up = *up;
    rotation.position.x = 0.0f;
    rotation.position.y = 0.0f;
    rotation.position.z = 0.0f;
    if (mirrored)
    {
        rotation.left.i = 0.0f - rotation.left.i;
        rotation.left.j = 0.0f - rotation.left.j;
        rotation.left.k = 0.0f - rotation.left.k;
    }
    if (scale != 1.0f)
    {
        temporary.scale = scale;
        temporary.forward.i = 1.0f;
        temporary.forward.j = 0.0f;
        temporary.forward.k = 0.0f;
        temporary.left.i = 0.0f;
        temporary.left.j = 1.0f;
        temporary.left.k = 0.0f;
        temporary.up.i = 0.0f;
        temporary.up.j = 0.0f;
        temporary.up.k = 1.0f;
        temporary.position.x = 0.0f;
        temporary.position.y = 0.0f;
        temporary.position.z = 0.0f;
        matrix4x3_concatenate(&rotation, &temporary, &rotation);
    }
    if (parent)
    {
        if (parent->scale != 1.0f || parent_mirrored)
        {
            temporary = *parent;
            if (temporary.scale != 1.0f)
            {
                translation.position.x *= temporary.scale;
                translation.position.y *= temporary.scale;
                translation.position.z *= temporary.scale;
                temporary.scale = 1.0f;
            }
            if (parent_mirrored)
            {
                temporary.left.i = 0.0f - temporary.left.i;
                temporary.left.j = 0.0f - temporary.left.j;
                temporary.left.k = 0.0f - temporary.left.k;
            }
            parent = &temporary;
        }
        matrix4x3_concatenate(parent, &translation, out);
        matrix4x3_concatenate(out, &rotation, out);
    }
    else
        matrix4x3_concatenate(&translation, &rotation, out);
}

#include "cluster_marks_storage.h"
short __stdcall structure_flood_from_sphere(short cluster_index, point3f const *point, real radius, short maximum_count, short *clusters);

/* Collects the objects whose bounding spheres meet the sphere at position, each once, and returns their
   number; it stops when maximum_count are found. Bit 0 of mask asks for the collidable objects and bit 1 for
   the others; type_mask has one bit for each object type; 0 means all in both. Only the clusters the sphere
   reaches from the one in location are searched, at most 512, and with a radius of 0 only that one. */
// @retail 0xbb050
short __stdcall objects_search_by_radius(long mask, dword type_mask, void const *location, point3f const *position, real radius, long *objects, short maximum_count)
{
    short count = 0;
    if (!type_mask) type_mask = 0xffffffff;
    if (!mask) mask = NONE;
    short cluster = *(short *)((byte const *)location + 4);
    short cluster_count = 0;
    short clusters[0x200];
    if (cluster != NONE)
    {
        if (radius > 0.0f)
        {
            ++g_cluster_marks_storage.current_cluster_stamp;
            g_cluster_marks_storage.is_cluster_walk_active = true;
            cluster_count = structure_flood_from_sphere(cluster, position, radius, 0x200, clusters);
            g_cluster_marks_storage.is_cluster_walk_active = false;
        }
        else
        {
            cluster_count = 1;
            clusters[0] = cluster;
        }
    }
    if (cluster_count > 0x200) cluster_count = 0x200;
    ++g_object_masks_storage.stamp;
    g_object_masks_storage.active = true;
    for (short i = 0; i < cluster_count; ++i)
    {
        short cluster = clusters[i];
        s_object_cluster_iterator colliding_iterator;
        s_object_cluster_iterator noncolliding_iterator;
        if (mask & 1)
        {
            s_object_cluster_reference *record = 0;
            for (long object = cluster_first_collidable_object(cluster, &record, &colliding_iterator); object != NONE;
                 object = object_cluster_next_ab((s_record_pool *)g_partition_colliding_storage.data_references, &colliding_iterator, &record))
            {
                if (!(type_mask & (1 << record->type))) continue;
                long index = object & 0xffff;
                if (g_object_masks_storage.marks[index] == g_object_masks_storage.stamp) continue;
                g_object_masks_storage.marks[index] = g_object_masks_storage.stamp;
                real combined = record->radius + radius;
                real dx = record->center.x - position->x;
                real dy = record->center.y - position->y;
                real dz = record->center.z - position->z;
                if (dz * dz + dy * dy + dx * dx <= combined * combined)
                {
                    if (count >= maximum_count)
                    {
                        g_object_masks_storage.active = false;
                        return count;
                    }
                    objects[count] = object;
                    ++count;
                }
            }
        }
        if (mask & 2)
        {
            s_object_cluster_reference *record = 0;
            for (long object = cluster_first_noncollidable_object(cluster, &record, &noncolliding_iterator); object != NONE;
                 object = object_cluster_next_ab((s_record_pool *)g_partition_noncolliding_storage.data_references, &noncolliding_iterator, &record))
            {
                if (!(type_mask & (1 << record->type))) continue;
                long index = object & 0xffff;
                if (g_object_masks_storage.marks[index] == g_object_masks_storage.stamp) continue;
                g_object_masks_storage.marks[index] = g_object_masks_storage.stamp;
                real combined = record->radius + radius;
                vector3f delta;
                vector3d_from_points3d(position, &record->center, &delta);
                if (length_sq3f(&delta) <= combined * combined)
                {
                    if (count >= maximum_count)
                    {
                        g_object_masks_storage.active = false;
                        return count;
                    }
                    objects[count] = object;
                    ++count;
                }
            }
        }
    }
    g_object_masks_storage.active = false;
    return count;
}

#include "animation_state.h"
#include "channel_start_out_of_line.h"
#include <math.h>
struct s_render_model_default_nodes;
bool __stdcall object_find_named_value(long object_index, long name, real *value);

/* a walk over the function animations of an animation graph: the current animation, the name of the object
   value that drives it, and how (kind 0: the value picks the frame; kind 1: the value is the weight) */
struct s_graph_iterator44
{
	c_animation_in_graph animation_id;
	long value_name;
	short kind;
	short index;
	short next_index;
};

/* Adds to the orientations the animations of the graph that a named value of the object drives. The value
   either picks the frame (0 the first, 1 the last), or is the weight of an animation that repeats by the game
   time; the object index is added to that time, so objects of one kind do not move in step. */
// @retail 0xbd970 standard
void __stdcall object_apply_function_animations(long object_index, s_render_model_default_nodes *render_model, s_animation_state *state, long node_mask, long node_count, byte *orientations)
{
    s_graph_iterator44 iterator;
    iterator.next_index = NONE;
    c_animation_channel channel;
    for (;;)
    {
        s_graph_tag *graph = graph_tag_get(state->graph_tag_index);
        short index = iterator.next_index + 1;
        if (index >= graph->unknown44_count)
            break;
        iterator.next_index = index;
        s_graph_element44 *entry = &graph->function_animations[index];
        iterator.animation_id = entry->animation_id;
        iterator.value_name = *(long *)(entry->function_binding + 4);
        iterator.kind = *(short *)(entry->function_binding + 2);
        if (iterator.animation_id.index != NONE)
            animation_graph_request_variants(graph, iterator.animation_id);
        if (iterator.value_name && state->graph_tag_index != NONE &&
            channel_start_out_of_line(state, &channel, iterator.animation_id, NONE, NONE, NONE, NONE, 0x7f))
        {
            s_animation *animation = 0;
            if (channel.animation_id.index != NONE)
                animation = animation_graph_resolve_and_request(graph_tag_get(channel.graph_tag_index), channel.animation_id);
            real value;
            object_find_named_value(object_index, iterator.value_name, &value);
            if (iterator.kind == 0)
            {
                channel.set_frame_position((animation->frame_count - 1) * value);
                channel.sample(render_model, 1.0f, (dword const *)node_mask, node_count, (real_quaternion_transform *)orientations, 0, object_index);
            }
            else if (iterator.kind == 1)
            {
                real frame = fmod((real)(dword)(g_game_time_globals->game_time + object_index) * g_game_time_globals->rate * 0.03333333507180214f, (real)animation->frame_count);
                channel.set_frame_position(frame);
                channel.sample(render_model, value, (dword const *)node_mask, node_count, (real_quaternion_transform *)orientations, 0, object_index);
            }
        }
    }
}


transform4x3f *object_node_transform(long object_index, short node_index);
void matrix4x3_invert(transform4x3f const *in, transform4x3f *out);
quaternionf *quaternion_from_matrix3x3(matrix3x3 const *matrix, quaternionf *out);
void orientation_from_matrix4x3(transform4x3f const *matrix, rigid_transform_scaled *out);

// Turns an object's node matrices back into orientations relative to each node's parent, so that an animation
// can go on from where physics left the nodes. node_mask is a bit vector of the nodes to do; 0 means all.
// @retail 0xbfa40
void object_orientations_from_matrices(long object_index, long node_mask)
{
    byte *object = (byte *)((s_object_transform_header *)g_object_headers->data)[object_index & 0xffff].object;
    if (*(short *)((byte *)((s_object_transform_header *)g_object_headers->data)[object_index & 0xffff].object + 0x112) == NONE)
        return;
    byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
    long model_index = *(long *)(definition + 0x38);
    if (model_index == NONE)
        return;
    byte *model = g_tag_instances[model_index & 0xffff].bytes;
    if (*(long *)(model + 4) == NONE)
        return;
    transform4x3f *parent = 0;
    bool parent_mirrored = false;
    transform4x3f *matrices = (transform4x3f *)(object + *(short *)(object + 0x116));
    rigid_transform_scaled *orientations = (rigid_transform_scaled *)(object + *(short *)(object + 0x112));
    long count = (dword)(long)*(short *)(object + 0x110) / sizeof(rigid_transform_scaled);
    long parent_index = *(long *)(object + 0x14);
    if (parent_index != NONE)
    {
        parent = object_node_transform(parent_index, *(char *)(object + 0x18));
        byte *attachment_parent = (byte *)((s_object_transform_header *)g_object_headers->data)[parent_index & 0xffff].object;
        parent_mirrored = (*(dword *)(attachment_parent + 4) >> 10) & 1;
    }
    transform4x3f relative, root, inverse_parent, inverse_root;
    object_build_root_matrix((point3f *)(object + 0x64), (vector3f *)(object + 0x70), (vector3f *)(object + 0x7c),
        *(real *)(object + 0xa0), (*(dword *)(object + 4) >> 10) & 1, parent, parent_mirrored, &root);
    matrix4x3_invert(&root, &inverse_root);
    for (long i = 0; i < count; ++i)
    {
        if (!node_mask || (((dword *)node_mask)[i >> 5] & (1 << (i & 31))))
        {
            short node_parent = *(short *)(*(byte **)(model + 0x7c) + i * 0x5c + 4);
            if ((dword)(long)node_parent != (dword)NONE)
            {
                matrix4x3_invert(&matrices[node_parent], &inverse_parent);
                matrix4x3_concatenate(&inverse_parent, &matrices[i], &relative);
                quaternion_from_matrix3x3(&relative.rotation, &orientations[i].rotation);
                orientations[i].position = relative.position;
                orientations[i].scale = relative.scale;
            }
            else
            {
                matrix4x3_concatenate(&inverse_root, &matrices[i], &relative);
                orientation_from_matrix4x3(&relative, &orientations[i]);
            }
        }
    }
}

long bit_vector_highest_set_bit(dword const *bits, long bit_count);
void object_dispatch_adjust_node_orientations(long object_index, long a, long b, long c);
struct s_blend_counter;
void animation_blend_node_orientations(s_blend_counter const *p, long count, dword const *mask, s_blend_orientation const *targets,
    s_blend_orientation *orientations);

// Samples an object's animation and function animations into node orientations, lets its types adjust them,
// and blends from the last pose while a blend is on. node_mask is a bit vector of nodes; 0 means all.
// @retail 0xbdb60
void object_sample_animation_pose(long object_index, s_render_model_default_nodes *render_model, s_animation_state *state,
    long node_mask, long node_count, byte *orientations)
{
    if (node_mask)
    {
        long highest = bit_vector_highest_set_bit((dword const *)node_mask, node_count);
        if (highest >= 0 && highest + 1 < node_count)
            node_count = highest + 1;
    }
    if (node_count)
    {
        c_animation_channel *channel = &state->channels[0];
        if (state->graph_tag_index != NONE && channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
        {
            animation_graph_resolve_and_request(graph_tag_get(channel->graph_tag_index), channel->animation_id);
            state->sample((long)render_model, 1.0f, (dword const *)node_mask,
                (real_quaternion_transform *)orientations, 0, object_index, node_count);
        }
        object_apply_function_animations(object_index, render_model, state, node_mask, node_count, orientations);
        object_dispatch_adjust_node_orientations(object_index, node_mask, node_count, (long)orientations);
        if (state->pose_blend.count && !(state->pose_blend.state_bits & 2))
        {
            byte *object = (byte *)((s_object_transform_header *)g_object_headers->data)[object_index & 0xffff].object;
            s_blend_orientation *targets = (s_blend_orientation *)(object + *(short *)(object + 0x10e));
            animation_blend_node_orientations((s_blend_counter const *)&state->pose_blend, (short)node_count, (dword const *)node_mask, targets,
                (s_blend_orientation *)orientations);
        }
    }
}


bool __stdcall havok_object_apply_impulse(long object_index, long node_index, point3f const *point,
    vector3f const *change_a, vector3f const *change_b, long *result_object,
    vector3f *linear, vector3f *angular);
void object_wake_with_parents(long object_index);
void object_request_late_update(long object_index);

// Applies an impulse at a point of an object, wakes it and stores the velocities that result. The object that
// moves and is woken is the root of the objects the hit one is attached to.
// @retail 0xb7880
void __stdcall object_apply_impulse(long object_index, long node_index, point3f const *point,
    vector3f const *impulse, vector3f const *angular_impulse)
{
    long result_object;
    vector3f linear, angular;
    if (havok_object_apply_impulse(object_index, node_index, point, impulse, angular_impulse,
        &result_object, &linear, &angular))
    {
        s_velocity_object *object = ((s_velocity_object_header *)g_object_headers->data)[result_object & 0xffff].object;
        *((byte *)object + 0xc1) &= ~1;
        object_wake_with_parents(result_object);
        object_request_late_update(result_object);
        object->linear_velocity = linear;
        object->angular_velocity = angular;
    }
}


struct s_location;
void object_dispatch_moved(long object_index, long position, long forward, long up);
bool __stdcall object_set_placement(long object_index, point3f const *position, vector3f const *forward, vector3f const *up,
    s_location const *location, bool a, bool b, bool c, bool d);
void __stdcall object_request_deletion(long object_index);
void object_wake_with_parents(long object_index);

// Moves an object to a position, forward and up, each of which may be NULL to stay as it is, and deletes it
// when it cannot be placed there. A network client (mode 4) keeps its copies of the host's objects.
// @retail 0xb75a0
inline void object_set_position_and_axes(long object_index, point3f const *point, vector3f const *forward, vector3f const *up,
    s_location const *location, bool unknown)
{
    point3f saved_point;
    vector3f saved_forward, saved_up;
    point3f *position_copy = 0;
    vector3f *forward_copy = 0;
    vector3f *up_copy = 0;
    if (point)
    {
        saved_point = *point;
        position_copy = &saved_point;
    }
    if (forward)
    {
        saved_forward = *forward;
        forward_copy = &saved_forward;
    }
    if (up)
    {
        saved_up = *up;
        up_copy = &saved_up;
    }
    object_dispatch_moved(object_index, (long)position_copy, (long)forward_copy, (long)up_copy);
    if (!object_set_placement(object_index, position_copy, forward_copy, up_copy, location, true, true, unknown, false))
    {
        bool attached = false;
        if (g_current_game_options->mode == 4)
        {
            byte *object = (byte *)((s_object_transform_header *)g_object_headers->data)[object_index & 0xffff].object;
            attached = *(long *)(object + 0xd4) != NONE;
        }
        if (!attached)
            object_request_deletion(object_index);
    }
    object_wake_with_parents(object_index);
}


bool bit_vector_has_bit(dword const *mask, long node);
bool unit_animation_periodic_layer_active(long object_index);
bool unit_animation_channel_blend_active(long object_index);
void unit_animation_channel_blend_sample(long object_index, s_animation_state *state, long unused,
	dword const *node_mask, long count, real_quaternion_transform *orientations, byte *mask);
void unit_animation_periodic_layer_sample(long object_index, s_animation_state *state, long unused,
	dword const *node_mask, long count, real_quaternion_transform *orientations, byte *mask);
void unit_eyes_look_at_target(long object_index, dword const *node_mask, long count, transform4x3f *matrices);
void __stdcall matrix4x3_to(transform4x3f *out, rigid_transform_scaled const *orientation);


bool object_is_settling_after_creation(long object_index);
void dword_flag_set(dword *flags, long bit, bool value);
// Returns the node matrices to draw an object with. When a model section about to be drawn needs nodes that
// object_nodes_build_from_pose skipped, they are sampled now, into input_matrices. A unit's overlay
// animations are added to a copy in g_matrices_storage, so they show on screen only. The nodes parameter
// holds the section drawn for each region of the model, 0xff for none.
// The object is read again through its header in places to match the original's code.
// @retail 0xbd610
transform4x3f const *__stdcall object_nodes_complete_for_rendering(long object_index, byte const *nodes,
	transform4x3f const *input_matrices)
{
	transform4x3f const *result = input_matrices;
	s_object_transform_header *header = &((s_object_transform_header *)g_object_headers->data)[object_index & 0xffff];
	if (*(short *)((byte *)header->object + 0x112) != NONE && !object_is_settling_after_creation(object_index))
	{
		byte *object = (byte *)object_get(object_index);
		s_object_definition *definition = (s_object_definition *)g_tag_instances[*(long *)object & 0xffff].bytes;
		long model_index = definition->model_tag_index;
		if (model_index != NONE)
		{
			byte *model = g_tag_instances[model_index & 0xffff].bytes;
			s_animation_state *state = (s_animation_state *)(object + *(short *)(object + 0x12a));
			long node_count = *(short *)(object + 0x110) / sizeof(rigid_transform_scaled);
			byte *render_model = g_tag_instances[*(long *)(model + 4) & 0xffff].bytes;
			rigid_transform_scaled *object_orientations = (rigid_transform_scaled *)(object + *(short *)(object + 0x112));
			bool sample = false;
			dword mask[8];
			memcpy(mask, model + 0xa4, sizeof(mask));
			transform4x3f const *final_matrices = input_matrices;
			transform4x3f *matrices = 0;
			rigid_transform_scaled *orientations = 0;
			if ((bool)((*(dword *)(object + 4) >> 30) & 1) &&
				!((bool)((*(dword *)((byte *)header->object + 4) >> 29) & 1)) &&
				(!((1 << definition->object_type) & 1) || !((byte *)header->object)[0x34b]))
			{
				for (long node = 0; !sample && node < *(long *)(render_model + 0x1c); ++node)
				{
					byte index = nodes[node];
					if (index != 0xff && bit_vector_has_bit((dword const *)(model + 0xc4), index))
						sample = true;
				}
				if (sample)
				{
					dword_flag_set((dword *)(object + 4), 30, false);
					object_sample_animation_pose(object_index, (s_render_model_default_nodes *)render_model, state,
						(long)(model + 0xa4), node_count, (byte *)object_orientations);
					orientations = object_orientations;
					matrices = (transform4x3f *)input_matrices;
					final_matrices = input_matrices;
				}
			}
			if (((1 << ((byte *)header)[3]) & 3) &&
				(unit_animation_periodic_layer_active(object_index) || unit_animation_channel_blend_active(object_index)))
			{
				memcpy(g_orientations_storage.orientations, object_orientations, node_count * sizeof(rigid_transform_scaled));
				memcpy(g_matrices_storage.matrices, input_matrices, node_count * sizeof(transform4x3f));
				unit_animation_channel_blend_sample(object_index, state, (long)render_model, 0,
					node_count, (real_quaternion_transform *)g_orientations_storage.orientations, (byte *)mask);
				unit_animation_periodic_layer_sample(object_index, state, (long)render_model, 0,
					node_count, (real_quaternion_transform *)g_orientations_storage.orientations, (byte *)mask);
				matrices = g_matrices_storage.matrices;
				final_matrices = g_matrices_storage.matrices;
				orientations = g_orientations_storage.orientations;
			}
			if (matrices && orientations)
			{
				for (long node = 1; node < node_count; ++node)
				{
					if (bit_vector_test(mask, node))
					{
						byte *render_node = *(byte **)(render_model + 0x4c) + node * 0x60;
						matrix4x3_to(&matrices[node], &orientations[node]);
						matrix4x3_concatenate(&matrices[*(short *)(render_node + 4)], &matrices[node], &matrices[node]);
					}
				}
				result = matrices;
			}
			if (final_matrices && ((1 << ((byte *)header)[3]) & 3))
				unit_eyes_look_at_target(object_index, (dword const *)(model + 0xa4), node_count, (transform4x3f *)final_matrices);
		}
	}
	return result;
}

#include <math.h>
/* The scripted lights are part of the object globals: at +0x1c lies the lighting that all objects set to use
   scripted lighting are drawn with. This view shows the secondary light in it. */
struct s_scripted_secondary_light
{
	byte unknown00[0x54];
	point3f point;
	vector3f direction;
};

PRIVATE __forceinline void vector3f_negate(vector3f const *vector, vector3f *result)
{
	result->i = 0.0f - vector->i;
	result->j = 0.0f - vector->j;
	result->k = 0.0f - vector->k;
}

/* Sets the secondary scripted light. a and b are a pitch and a yaw in degrees, and the reverse of the
   direction they give is stored; c, d and e are the light's color, kept in the field called point. */
// @retail 0xbc070
void __stdcall scripted_lighting_set_secondary_light(real a, real b, real c, real d, real e)
{
    s_scripted_secondary_light *state = (s_scripted_secondary_light *)g_object_globals;
    real vertical = a * 0.01745329238474369f;
    real horizontal = b * 0.01745329238474369f;
    state->direction.i = (real)(cos(horizontal) * cos(vertical));
    state->direction.j = (real)(sin(horizontal) * cos(vertical));
    state->direction.k = (real)sin(vertical);
    vector3f_negate(&state->direction, &state->direction);
    real_point3d_set(&state->point, c, d, e);
}


/* the primary scripted light in the same lighting; its color, too, is in the field called point */
struct s_scripted_primary_light
{
	byte unknown00[0x28];
	vector3f direction_copy;
	real direction_length;
	real shadow_intensity;
	point3f point;
	vector3f direction;
	byte unknown54[0x6c - 0x54];
	short unknown6c;
};

/* Sets the primary scripted light from the same values. Its direction is also the one kept in direction_copy,
   with a length and a shadow intensity of 0.8. */
// @retail 0xbbfc0
void __stdcall scripted_lighting_set_primary_light(real a, real b, real c, real d, real e)
{
    s_scripted_primary_light *state = (s_scripted_primary_light *)g_object_globals;
    real vertical = a * 0.01745329238474369f;
    real horizontal = b * 0.01745329238474369f;
    state->direction.i = (real)(cos(horizontal) * cos(vertical));
    state->direction.j = (real)(sin(horizontal) * cos(vertical));
    state->direction.k = (real)sin(vertical);
    vector3f_negate(&state->direction, &state->direction);
    real_point3d_set(&state->point, c, d, e);
    state->direction_copy = state->direction;
    state->direction_length = 0.8f;
    state->shadow_intensity = 0.8f;
    state->unknown6c = NONE;
}

void havok_object_set_velocity(long object_index, void *linear, void *angular, bool force);
void __stdcall object_set_physics_at_rest(long object_index, bool disabled);
void __stdcall object_change_velocities_and_wake(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity);

#if 1
#include "animation_state.h"
#include "quaternion_and_segment_math.h"

// Bit 0 is set when g_sample_mask_storage is first needed.
dword g_object_animation_sample_mask_initialized;
extern real_quaternion_transform *g_real_math_identity_transform;
void __stdcall havok_component_update_node_matrices(byte *component, dword *mask, real amount);
real biped_ragdoll_get_node_offset(long object_index);
struct s_render_model_definition;
void render_model_get_default_orientations(s_render_model_definition const *definition, rigid_transform_scaled *orientations);
bool object_has_animation_state(long object_index);
struct s_bit_vector
{
    dword bits[8];
    void invert_all_bits();
    void clear_bits_from(long node_count);
    bool is_empty() const;
};
struct s_index_triple;
bool animation_state_has_animation(s_index_triple const *triple);

void object_dispatch_adjust_root_matrix(long object_index, long matrices);

void __stdcall matrix4x3_to(transform4x3f *out, rigid_transform_scaled const *orientation);
bool simulation_object_get_smoothed_position(long index, vector3f *position);
bool simulation_object_get_smoothed_orientation(long index, vector3f *up, vector3f *forward);

// Computes an object's node matrices from its animation pose, placement and parent. Nodes that physics moves
// get their matrices from the physics bodies instead, and a biped whose ragdoll has come to rest (2 at
// +0x34b) keeps all its matrices. Nodes in the model's mask at +0xa4 are not animated here; flag 30 of the
// object notes that, and object_nodes_complete_for_rendering samples them when they are drawn.
// @retail 0xbd090
void __stdcall object_nodes_build_from_pose(long object_index)
{
    s_object_transform_header *header = &((s_object_transform_header *)g_object_headers->data)[object_index & 0xffff];
    byte *object = (byte *)header->object;
    byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
    long node_count = (dword)*(short *)(object + 0x114) / sizeof(transform4x3f);
    transform4x3f *matrices = (transform4x3f *)(object + *(short *)(object + 0x116));
    dword_flag_set((dword *)(object + 4), 30, false);
    bool stored = true;
    if (((1 << definition[0]) & 1) && ((byte *)((s_object_transform_header *)g_object_headers->data)[object_index & 0xffff].object)[0x34b] == 2) return;
    dword mask[8];
    memset(mask, 0, ((node_count + 31) >> 5) * sizeof(dword));
    long component_index = *(long *)(object + 0xb4);
    if (component_index != NONE && (bool)((*(word *)(object + 0xc0) >> 6) & 1))
    {
        byte *component = g_havok_components->data + (component_index & 0xffff) * 0xa0;
        real amount = ((1 << definition[0]) & 1) ? biped_ragdoll_get_node_offset(object_index) : 0.0f;
        havok_component_update_node_matrices(component, mask, amount);
    }
    byte *current = (byte *)((s_object_transform_header *)g_object_headers->data)[object_index & 0xffff].object;
    rigid_transform_scaled *orientations;
    if (*(short *)(current + 0x112) != NONE)
        orientations = (rigid_transform_scaled *)(object + *(short *)(object + 0x112));
    else
    {
        orientations = g_orientations_storage.orientations;
        stored = false;
    }
    long model_index = *(long *)(definition + 0x38);
    byte *model = 0;
    long render_index = NONE;
    if (model_index != NONE)
    {
        model = g_tag_instances[model_index & 0xffff].bytes;
        render_index = *(long *)(model + 4);
    }
    if (render_index != NONE)
    {
        byte *render_model = g_tag_instances[render_index & 0xffff].bytes;
        transform4x3f const *parent = 0;
        bool parent_mirrored = false;
        bool root_absolute = false;
        long parent_index = *(long *)(object + 0x14);
        if (parent_index != NONE)
        {
            parent = object_node_transform(parent_index, *(signed char *)(object + 0x18));
            parent_mirrored = (bool)((*(dword *)((byte *)object_get(parent_index) + 4) >> 10) & 1);
        }
        if (!((bool)((*(dword *)(current + 4) >> 29) & 1))
            && (!((1 << definition[0]) & 1) || !current[0x34b]))
        {
            render_model_get_default_orientations((s_render_model_definition const *)render_model, orientations);
            if (object_has_animation_state(object_index) && !object_is_settling_after_creation(object_index))
            {
                s_animation_state *state = (s_animation_state *)(object + *(short *)(object + 0x12a));
                if (*(long *)((byte *)state + 0x68) != NONE)
                {
                    if (!(g_object_animation_sample_mask_initialized & 1)) g_object_animation_sample_mask_initialized |= 1;
                    dword *sample_mask = 0;
                    if (stored && !((s_bit_vector const *)(model + 0xa4))->is_empty())
                    {
                        memcpy(g_sample_mask_storage.mask, model + 0xa4, sizeof(g_sample_mask_storage.mask));
                        ((s_bit_vector *)g_sample_mask_storage.mask)->invert_all_bits();
                        ((s_bit_vector *)g_sample_mask_storage.mask)->clear_bits_from(node_count);
                        sample_mask = g_sample_mask_storage.mask;
                    }
                    object_sample_animation_pose(object_index, (s_render_model_default_nodes *)render_model, state,
                        (long)sample_mask, node_count, (byte *)orientations);
                    dword_flag_set((dword *)(object + 4), 30, sample_mask != 0);
                    if (*(long *)((byte *)state + 0x68) != NONE && animation_state_has_animation((s_index_triple const *)state))
                        root_absolute = (bool)((*(byte *)((byte *)state->channels[0].animation_channel_get_clip() + 0x16) >> 1) & 1);
                }
            }
        }
        if (!*(long *)(render_model + 0x48)) orientations[0] = *(rigid_transform_scaled *)g_real_math_identity_transform;
        if (!bit_vector_test(mask, 0))
        {
            if (root_absolute)
                matrix4x3_to(matrices, &orientations[0]);
            else
            {
                point3f position = *(point3f *)(object + 0x64);
                vector3f forward = *(vector3f *)(object + 0x70);
                vector3f up = *(vector3f *)(object + 0x7c);
                if (*(long *)(object + 0xd4) != NONE && (object[0xd8] & 1))
                {
                    point3f position_result;
                    if (simulation_object_get_smoothed_position(object_index, (vector3f *)&position_result)) position = position_result;
                    vector3f forward_result, up_result;
                    // The function calls its first result up and its second forward, but the first is used as
                    // the forward axis here.
                    if (simulation_object_get_smoothed_orientation(object_index, &forward_result, &up_result))
                    {
                        forward = forward_result;
                        up = up_result;
                    }
                }
                transform4x3f base, root;
                object_build_root_matrix(&position, &forward, &up, *(real *)(object + 0xa0),
                    (bool)((*(dword *)(object + 4) >> 10) & 1), parent, parent_mirrored, &base);
                matrix4x3_to(&root, &orientations[0]);
                matrix4x3_concatenate(&base, &root, matrices);
            }
            object_dispatch_adjust_root_matrix(object_index, (long)matrices);
        }
        if (*(long *)(render_model + 0x48) > 0)
        {
            for (long node = 1; node < *(long *)(render_model + 0x48); node++)
            {
                byte *render_node = *(byte **)(render_model + 0x4c) + node * 0x60;
                if (!bit_vector_test(mask, node))
                {
                    matrix4x3_to(&matrices[node], &orientations[node]);
                    matrix4x3_concatenate(&matrices[*(short *)(render_node + 4)], &matrices[node], &matrices[node]);
                }
            }
        }
    }
    else
    {
        transform4x3f const *parent = 0;
        bool parent_mirrored = false;
        if (*(long *)(object + 0x14) != NONE)
        {
            parent = object_node_matrix(object_get(*(long *)(object + 0x14)), *(signed char *)(object + 0x18));
            parent_mirrored = (bool)((*(dword *)((byte *)object_get(*(long *)(object + 0x14)) + 4) >> 10) & 1);
        }
        object_build_root_matrix((point3f *)(object + 0x64), (vector3f *)(object + 0x70), (vector3f *)(object + 0x7c),
            *(real *)(object + 0xa0), (bool)((*(dword *)(object + 4) >> 10) & 1), parent, parent_mirrored, matrices);
    }
}
#endif

__declspec(align(16)) s_orientations_storage g_orientations_storage;

s_matrices_storage g_matrices_storage;

s_sample_mask_storage g_sample_mask_storage;
