// @flags /O2 /arch:SSE /Gr
/* Joins the rigid bodies of an object's physics model into the bodies that are simulated: which links between
   nodes still hold after damage, which bodies they connect, the shape and mass of each connected group, and
   the layer it collides in. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "model_tag.h"
#include "simulation_objects.h"
#include "globals.h"
#include "havok_components.h"
#include "physics_model_body_assembly.h"
#include "damage.h"
#include "havok_mass_and_inertia.h"
#include "matrix4x3.h"
#include "matrix_products.h"
#include "character_physics_walking.h"

enum
{
	_havok_motion_keyframed = 6,
	_havok_motion_fixed = 7
};

enum
{
	k_maximum_bodies_per_group = 64,
	k_physics_unlisted_body_group = 256,
	k_physics_body_group_count = 257
};

#define k_physics_entry_section_holds_body_flag 1
#define k_rigid_body_no_level_collision_flag 8
#define k_rigid_body_has_replacement_flag 0x20
#define k_havok_component_phantoms_active_bit 13
#define k_havok_component_replacement_available_flag 0x80000
#define k_havok_component_replacement_active_flag 0x100000

/* a constraint of a link, named by its type (key_a) and its index in that type's block (key_b); flag 1 lets
   it hold the link's nodes together in one body */
struct s_physics_entry_section
{
	short key_a;
	short key_b;
	byte flags;
	byte unknown05[0xc - 5];
};

/* a link between two nodes of the physics model, with the constraints that make it up */
struct s_physics_entry
{
	byte unknown00[4];
	short groups[2];
	long section_count;
	s_physics_entry_section *sections;
	byte unknown10[8];
};

/* A view of s_physics_node_matrices from object_model_transforms.cpp. The model tag is at
   0x44 and the physics model, called model here, is at 0x48. */
struct s_physics_model_owner
{
	byte unknown00[0x48];
	s_shape_block_table *model;
};

struct s_physics_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	byte *object;
};

/* The volatile read is written this way to match the original's code. */
PRIVATE __forceinline bool havok_component_is_constraint_loosened(s_havok_component const *component, s_physics_entry_section const *section)
{
	long owning_object_index = *(volatile long const *)&component->object_index;
	return damage_constraint_is_loosened(owning_object_index, section->key_a, section->key_b);
}

// Sets the bit of each link that holds its nodes together as one body: a link without constraints, or with at
// least one flagged constraint that damage has not loosened. Clears the bits of the others.
// @retail 0x1d6560
void __stdcall physics_model_build_link_mask(s_havok_component *component, s_physics_model_owner *owner, dword *mask)
{
	long i;

	for (i = 0; i < owner->model->entry_count; i++)
	{
		s_physics_entry *entry = &owner->model->entries[i];

		mask[i >> 5] &= ~(1 << (i & 31));
		if (entry->section_count == 0)
		{
			mask[i >> 5] |= 1 << (i & 31);
		}
		else
		{
			long j;

			for (j = 0; j < entry->section_count; j++)
			{
				s_physics_entry_section *section = &entry->sections[j];

				if ((section->flags & k_physics_entry_section_holds_body_flag) && !havok_component_is_constraint_loosened(component, section))
				{
					mask[i >> 5] |= 1 << (i & 31);
					break;
				}
			}
		}
	}
}

/* Fixed bodies use the vehicle layer for vehicles and the fixed layer for all other objects.
   Other motion kinds support bipeds, vehicles, machines and crates. Only crates use level,
   the highest body level in the group. */
// @retail 0x1d69d0
long havok_component_select_collision_layer(s_havok_component *component, long motion_kind, s_physics_model_owner *owner, long level, long rigid_body_index)
{
	long object_index = component->object_index;
	long type = ((s_physics_object_header *)g_object_headers->data)[object_index & 0xffff].type;
	s_physics_rigid_body *rigid_body = &owner->model->rigid_bodies[rigid_body_index];
	long result;

	if (motion_kind == _havok_motion_fixed)
	{
		switch (type)
		{
		case _object_kind_vehicle:
			return _collision_layer_vehicle;
		}
		return _collision_layer_fixed;
	}
	switch (type)
	{
	case _object_kind_crate:
		if (level <= 1)
		{
			result = _collision_layer_crate_low_level;
		}
		else
		{
			result = level >= 5 ? _collision_layer_crate_high_level : _collision_layer_crate_mid_level;
		}
		break;
	case _object_kind_vehicle:
		if (rigid_body->flags & k_rigid_body_no_level_collision_flag)
			result = _collision_layer_vehicle_no_level;
		else
			result = _collision_layer_vehicle;
		break;
	case _object_kind_biped:
		/* The repeated lookup matches the original's code. */
		result = TEST_FIELD_BIT(((s_object_view *)havok_object_get(component->object_index))->body_depleted) ?
			_collision_layer_biped_depleted : _collision_layer_biped;
		break;
	case _object_kind_machine:
		if (motion_kind == _havok_motion_keyframed)
		{
			result = _collision_layer_machine_keyframed;
		}
		else
		{
			if (owner->model->rigid_bodies[rigid_body_index].flags & k_rigid_body_no_level_collision_flag)
				result = _collision_layer_machine_no_level;
			else
				result = _collision_layer_machine;
		}
		break;
	default:
		__assume(0);
	}
	return result;
}

/* the rigid bodies of one node, or in the last group (256) those without a node */
struct s_physics_body_group
{
	char bodies[k_maximum_bodies_per_group];
	long count;
};

struct s_physics_body_groups
{
	long unknown00;
	s_physics_body_group groups[k_physics_body_group_count];
};

/* physics_model_collect_linked_bodies is a member function to match the original's code. */
struct s_physics_component_walk : s_havok_component
{
	void physics_model_collect_linked_bodies(s_physics_model_owner *owner, char const *motion_kinds,
		dword const *entry_mask, s_physics_body_groups *groups, void *context, long parent, long current,
		char *output, long *output_count, void *other_context, dword *visited, bool *anchored_to_world);
};

static __forceinline long component_object_index(s_havok_component *component)
{
	return component->object_index;
}

/* whether at least one constraint of the link is neither loosened nor broken by damage */
static __forceinline bool entry_section_open(s_havok_component *component, s_physics_entry *entry)
{
	for (long j = 0; j < entry->section_count; ++j)
	{
		s_physics_entry_section *section = &entry->sections[j];
		bool section_open = !damage_constraint_is_loosened(component_object_index(component), section->key_a, section->key_b) &&
			!damage_constraint_is_broken(component_object_index(component), section->key_a, section->key_b);
		if (section_open)
			return true;
	}
	return false;
}

// Collects bodies along masked links and marks visited nodes. NONE selects bodies without a node.
// A link to NONE with an intact constraint sets anchored_to_world so the caller fixes the whole group.
// The walk passes context and other_context through unchanged and ignores parent.
// @retail 0x1d6630
void s_physics_component_walk::physics_model_collect_linked_bodies(s_physics_model_owner *owner, char const *motion_kinds,
	dword const *entry_mask, s_physics_body_groups *groups, void *context, long parent, long current,
	char *output, long *output_count, void *other_context, dword *visited, bool *anchored_to_world)
{
	s_havok_component *component = this;
	// Active phantoms disable replacement. Component flags record whether a replacement was available or used.
	bool replace = !(bool)((component->flags >> k_havok_component_phantoms_active_bit) & 1);
	if ((current == NONE ? groups->groups[k_physics_unlisted_body_group].count : groups->groups[current].count) > 0)
	{
		// Gather every rigid body in this group, substituting its replacement body when allowed.
		for (long i = 0; i < (current == NONE ?
			groups->groups[k_physics_unlisted_body_group].count : groups->groups[current].count); ++i)
		{
			long body_index = (current == NONE ?
				groups->groups[k_physics_unlisted_body_group].bodies[i] : groups->groups[current].bodies[i]);
			s_shape_block_table *model = owner->model;
			s_physics_rigid_body *body = &model->rigid_bodies[body_index];
			long output_index = body_index;
			bool available = false;
			bool replaced = false;
			if (body->flags & k_rigid_body_has_replacement_flag)
			{
				short replacement = body->replacement;
				long bounded = replacement < 0 ? 0 : replacement > model->body_count - 1 ? model->body_count - 1 : replacement;
				if (bounded == replacement)
				{
					available = true;
					if (replace)
					{
						replaced = true;
						output_index = replacement;
					}
				}
			}
			output[(*output_count)++] = (char)output_index;
			if (replaced)
				component->flags |= k_havok_component_replacement_active_flag;
			if (available)
				component->flags |= k_havok_component_replacement_available_flag;
		}
		if (current != NONE)
			visited[current >> 5] |= 1 << (current & 31);

		// Follow each masked link from this group to unvisited non-keyframed neighbors or the world.
		for (long entry_index = 0; entry_index < owner->model->entry_count; ++entry_index)
		{
			s_physics_entry *entry = &owner->model->entries[entry_index];
			if (!(entry_mask[entry_index >> 5] & (1 << (entry_index & 31))))
				continue;
			short next_group = entry->groups[0];
			if (next_group != current && entry->groups[1] != current)
				continue;
			long next = next_group == current ? entry->groups[1] : next_group;
			long first_body;
			if (next != NONE && groups->groups[next].count > 0)
				first_body = groups->groups[next].bodies[0];
			else
				first_body = NONE;
			// The first body determines whether the destination node is keyframed.
			if (first_body != NONE && (motion_kinds[first_body] == _havok_motion_keyframed || (visited[next >> 5] & (1 << (next & 31)))))
				continue;
			// A constrained link also needs a constraint that is neither loosened nor broken.
			// It need not be the flagged constraint that put the link in the mask.
			bool open = true;
			if (next == NONE)
				open = entry_section_open(component, entry);
			else if (groups->groups[next].count > 0)
			{
				if (entry->section_count == 0)
				{
					long this_body = (current == NONE ? groups->groups[k_physics_unlisted_body_group].bodies[0] : groups->groups[current].bodies[0]);
					char next_body = groups->groups[next].bodies[0];
					__assume(this_body != NONE);
					// An unconstrained link cannot join groups if either first body is fixed.
					open = motion_kinds[this_body] != _havok_motion_fixed && motion_kinds[next_body] != _havok_motion_fixed;
				}
				else
					open = entry_section_open(component, entry);
			}
			if (open)
			{
				if (next == NONE)
					*anchored_to_world = true;
				else if (first_body != NONE)
					static_cast<s_physics_component_walk *>(component)->physics_model_collect_linked_bodies(
						owner, motion_kinds, entry_mask, groups, context, current, next,
						output, output_count, other_context, visited, anchored_to_world);
			}
		}
	}
}


#include "havok_reference.h"
#include <new>

/* the volume, mass, center of mass and inertia of one part, or of several together */
struct s_physics_mass
{
	real volume;
	real mass;
	byte unknown08[8];
	hkVector4 center;
	hkRotation inertia;
};

/* one part's mass and its placement in the frame of the group's first body */
struct s_physics_mass_entry
{
	s_physics_mass mass;
	hkTransform transform;
};

struct s_physics_mass_array
{
	s_physics_mass_entry *data;
	long size;
	long capacity;
};

/* the physics memory allocator, as called here */
class c_physics_allocation_view
{
public:
	virtual void slot0() {}
	virtual void slot1() {}
	virtual void slot2() {}
	virtual void slot3() {}
	virtual void *allocate_block(long bytes, long category) { return NULL; }
	virtual void release_block(void *data, long bytes, long category) {}
};

class c_physics_shape_view : public c_havok_reference_counted
{
public:
	virtual void slot1() {}
	virtual void slot2() {}
	virtual void slot3() {}
	virtual void slot4() {}
	virtual long type() { return 0; }
};

struct c_child_transform : c_havok_reference_counted
{
	dword user;
	long field_c;
	hkTransform transform;
	c_child_transform(c_havok_reference_counted *child);
};

class c_physics_shape_list
{
public:
	c_physics_shape_list(c_havok_reference_counted **shapes, long count);
};

/* Converts a matrix to the physics library's transform; the scale is dropped. */
PRIVATE __forceinline void physics_mass_frame(transform4x3f const *matrix, hkTransform *out)
{
	real *columns = (real *)out;
	columns[0] = matrix->forward.i;
	columns[1] = matrix->forward.j;
	columns[2] = matrix->forward.k;
	columns[3] = 0;
	columns[4] = matrix->left.i;
	columns[5] = matrix->left.j;
	columns[6] = matrix->left.k;
	columns[7] = 0;
	columns[8] = matrix->up.i;
	columns[9] = matrix->up.j;
	columns[10] = matrix->up.k;
	columns[11] = 0;
	hkVector4 translation;
	translation.set(matrix->position.x, matrix->position.y, matrix->position.z);
	out->m_translation = translation;
}

PRIVATE inline void physics_mass_identity(hkTransform *out)
{
	__m128 zero = _mm_setzero_ps();
	hkVector4 *column0 = &out->m_rotation.m_col0;
	hkVector4 *column1 = &out->m_rotation.m_col1;
	hkVector4 *column2 = &out->m_rotation.m_col2;
	column0->m_quad = zero;
	column1->m_quad = zero;
	column2->m_quad = zero;
	((real *)column0)[0] = 1.0f;
	((real *)column1)[1] = 1.0f;
	((real *)column2)[2] = 1.0f;
	out->m_translation.m_quad = zero;
}

/* Copies the mass, center and inertia of a rigid body into the array. */
PRIVATE __forceinline void physics_mass_copy(s_physics_rigid_body const *body, s_physics_mass_array *array, long i)
{
	array->data[i].mass.volume = 0;
	array->data[i].mass.mass = body->mass;
	array->data[i].mass.center = body->center;
	array->data[i].mass.inertia = body->inertia;
}

// Returns NULL for an empty group or the original shape for a single body. For several bodies,
// builds a shape list and combines mass and inertia in the frame of the first body's node.
// highest_level receives the highest body level, and has_phantom is set if any body has a phantom.
// @retail 0x1d5ec0
c_havok_reference_counted *__stdcall physics_model_build_group_shape(s_havok_component *component,
    s_physics_model_owner *owner, char const *motion_kinds, char *body_indices, long *body_count,
    s_physics_body_groups *groups, long node_index, dword *visited_nodes, real *mass,
    hkVector4 *center, hkRotation *inertia, bool *anchored_to_world, long *highest_level,
    bool *can_record_impacts, bool *has_phantom)
{
    dword entry_mask[128];
    *body_count = 0;
    *anchored_to_world = false;
    *can_record_impacts = false;
    physics_model_build_link_mask(component, owner, entry_mask);
    static_cast<s_physics_component_walk *>(component)->physics_model_collect_linked_bodies(
        owner, motion_kinds, entry_mask, groups, (void *)node_index, NONE,
        node_index, body_indices, body_count, (void *)64, visited_nodes, anchored_to_world);
    long count = *body_count;
    if (count > 0)
    {
        long first_index = body_indices[0];
        // When building a list, keep shape trees (0x13) only if the first body is fixed or keyframed.
        bool preserve_wrapper = motion_kinds[first_index] == _havok_motion_fixed || motion_kinds[first_index] == _havok_motion_keyframed;
        c_havok_reference_counted *result;
        long bodies_with_impact_flag_disabled;
        if (count == 1)
        {
            s_physics_rigid_body *first = (s_physics_rigid_body *)((byte *)owner->model->rigid_bodies + first_index * 0x90);
            *mass = first->mass;
            *center = first->center;
            *inertia = first->inertia;
            *highest_level = first->level;
            bodies_with_impact_flag_disabled = ((dword)((byte *)first)[0x18] >> 2) & 1;
            result = (c_havok_reference_counted *)first->shape;
            result->reference_count++;
            if (first->phantom_flags & 1)
                *has_phantom = true;
        }
        else
        {
            s_physics_rigid_body *first = (s_physics_rigid_body *)((byte *)owner->model->rigid_bodies + first_index * 0x90);
            s_model_tag_view *model = *(s_model_tag_view **)((byte *)owner + 0x44);
            byte *render = g_tag_instances[model->render_model_index & 0xffff].bytes;
            transform4x3f const *root = first->node_index != NONE ?
                (transform4x3f *)(*(byte **)(render + 0x4c) + first->node_index * 0x60 + 0x28) : g_real_math_identity_matrix4x3;
            c_havok_reference_counted *shapes[k_maximum_bodies_per_group];
            shapes[0] = (c_havok_reference_counted *)first->shape;
            if (!preserve_wrapper && ((c_physics_shape_view *)shapes[0])->type() == 0x13)
                shapes[0] = *(c_havok_reference_counted **)((byte *)shapes[0] + 0xc);
            shapes[0]->reference_count++;
            if (first->phantom_flags & 1)
                *has_phantom = true;
            c_physics_allocation_view *allocator = (c_physics_allocation_view *)g_havok_memory_allocator;
            s_physics_mass_array array;
            long entries = *body_count;
            array.data = (s_physics_mass_entry *)allocator->allocate_block(entries * 0x90, 0x12);
            array.size = entries;
            array.capacity = entries;
            s_physics_mass aggregate;
            aggregate.volume = 0;
            aggregate.mass = 0;
            aggregate.center.m_quad = _mm_setzero_ps();
            aggregate.inertia.m_col0.m_quad = _mm_setzero_ps();
            aggregate.inertia.m_col1.m_quad = _mm_setzero_ps();
            aggregate.inertia.m_col2.m_quad = _mm_setzero_ps();
            physics_mass_identity(&array.data[0].transform);
            physics_mass_copy(first, &array, 0);
            *highest_level = first->level;
            bodies_with_impact_flag_disabled = ((dword)((byte *)first)[0x18] >> 2) & 1;
            for (long i = 1; i < *body_count; i++)
            {
                s_physics_rigid_body *body = (s_physics_rigid_body *)((byte *)owner->model->rigid_bodies + body_indices[i] * 0x90);
                c_physics_shape_view *child = (c_physics_shape_view *)body->shape;
                bool transformed = first->node_index != body->node_index;
                hkTransform transform;
                if (transformed)
                {
                    transform4x3f inverse, relative;
                    matrix4x3_invert((transform4x3f *)(*(byte **)(render + 0x4c) + body->node_index * 0x60 + 0x28), &inverse);
                    matrix4x3_concatenate(root, &inverse, &relative);
                    physics_mass_frame(&relative, &transform);
                    // Fold the child's existing transform into the change of node frame.
                    // The new wrapper and the mass calculation will use the combined transform.
                    if (child->type() == 0x15)
                    {
                        transform.transform_compose_in_place(*(hkTransform *)((byte *)child + 0x10));
                        child = *(c_physics_shape_view **)((byte *)child + 0xc);
                    }
                }
                else
                    physics_mass_identity(&transform);
                if (!preserve_wrapper && child->type() == 0x13)
                    child = *(c_physics_shape_view **)((byte *)child + 0xc);
                if (transformed)
                {
                    void *storage = ((c_physics_allocation_view *)g_havok_memory_allocator)->allocate_block(0x50, 0x22);
                    c_child_transform *wrapper = storage ? new (storage) c_child_transform(child) : NULL;
                    wrapper->transform = transform;
                    child = (c_physics_shape_view *)wrapper;
                }
                else
                    child->reference_count++;
                if (body->phantom_flags & 1)
                    *has_phantom = true;
                shapes[i] = child;
                array.data[i].transform = transform;
                physics_mass_copy(body, &array, i);
                long value = body->level;
                *highest_level = *highest_level > value ? *highest_level : value;
                bodies_with_impact_flag_disabled += ((dword)((byte *)body)[0x18] >> 2) & 1;
            }

            // A nonpositive total mass leaves the zeroed aggregate unchanged.
            havok_parts_sum_mass_and_inertia(&array, &aggregate);
            *mass = aggregate.mass;
            *center = aggregate.center;
            c_physics_allocation_view *list_allocator = (c_physics_allocation_view *)g_havok_memory_allocator;
            *inertia = aggregate.inertia;
            void *storage = list_allocator->allocate_block(0x38, 0x22);
            *(word *)((byte *)storage + 4) = 0x38;
            // The list takes its own references, so the temporary references can now be released.
            result = (c_havok_reference_counted *)new (storage) c_physics_shape_list(shapes, *body_count);
            for (long i = 0; i < *body_count; i++)
                havok_reference_remove(shapes[i]);
            if (!(array.capacity & 0x80000000))
                ((c_physics_allocation_view *)g_havok_memory_allocator)->release_block(
                    array.data, (array.capacity & 0x7fffffff) * 0x90, 0x12);
        }
        // The group can record impacts if any body lacks flag 4.
        *can_record_impacts = bodies_with_impact_flag_disabled != *body_count;
        return result;
    }
    return NULL;
}
