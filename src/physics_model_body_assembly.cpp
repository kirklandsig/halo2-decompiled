// @flags /O2 /arch:SSE /Gr
/* Joins the rigid bodies of an object's physics model into the bodies that are simulated: which links between
   nodes still hold after damage, which bodies they connect, the shape and mass of each connected group, and
   the collision layer that determines what the group can hit. A node is a moving part of the model.
   Start at physics_model_build_group_shape, at the end, which does all of this for one group but the last
   step. The caller then asks havok_component_select_collision_layer for the group's layer. */

#include "physics_model_body_groups.h"
#include "havok_component_body_creation.h"
#include "bit_vector.h"
#include "havok_shape_type_names.h"
#include "object_kinds.h"
#include "object_datum.h"
#include "base_definitions.h"
#include "model_tag.h"
#include "render_model_tag.h"
#include "simulation_objects.h"
#include "globals.h"
#include "havok_components.h"
#include "physics_model_body_assembly.h"
#include "damage.h"
#include "havok_mass_and_inertia.h"
#include "matrix4x3.h"
#include "matrix_products.h"
#include "character_physics_walking.h"

enum { k_physics_link_mask_words = 128 };

#define k_physics_entry_section_holds_body_flag 1
/* s_physics_rigid_body::flags and phantom_flags */
#define k_rigid_body_without_impacts_bit 2
#define k_rigid_body_no_level_collision_flag 8
#define k_rigid_body_has_replacement_flag 0x20
#define k_rigid_body_has_phantom_flag 1
#define k_havok_component_replacement_available_flag 0x80000
#define k_havok_component_replacement_active_flag 0x100000

/* A constraint (joint) of a link, named by its type and its index in the block for that type.
   k_physics_entry_section_holds_body_flag lets it hold the link's nodes together in one body.
   Joint creation reads the same record as s_component_joint_override. The last four bytes
   hold the strength that can override the joint's friction. */
struct s_physics_entry_section
{
	short constraint_type;
	short constraint_index;
	byte flags;
	byte unknown05[3];
	real strength;
};
CHECK_SIZE(s_physics_entry_section, 0xc);
CHECK_OFFSET(s_physics_entry_section, strength, 8);

/* A link between two nodes or a node and the world, with the constraints that make it up. */
struct s_physics_entry
{
	byte unknown00[4];
	short nodes[2]; /* NONE for the world */
	long section_count;
	s_physics_entry_section *sections;
	byte unknown10[8];
};

/* Body assembly reads the body and link tables of s_physics_node_matrices::physics_model_data.
   havok_component_constraints.cpp reads its joint tables and the preceding model pointer. */
struct s_physics_model_owner
{
	byte unknown00[0x44];
	s_model_tag_view *model;
	s_shape_block_table *physics_model_data;
};
CHECK_OFFSET(s_physics_model_owner, model, 0x44);

/* Returns true if damage has loosened this constraint on the component's object.
   A loosened constraint no longer makes one body of the nodes that it joins.
   The volatile read is written this way to match the original's code. */
PRIVATE __forceinline bool havok_component_is_constraint_loosened(s_havok_component const *component, s_physics_entry_section const *section)
{
	long owning_object_index = *(volatile long const *)&component->object_index;
	return damage_constraint_is_loosened(owning_object_index, section->constraint_type, section->constraint_index);
}

// Marks the links that the body walk should consider, with one bit per link.
// A link without constraints qualifies here. The walk checks motion later.
// A constrained link needs a constraint flagged to hold the nodes together that damage has
// not loosened. The walk also needs a constraint that is neither loose nor broken.
// The two constraints can differ.
// @retail 0x1d6560
void __stdcall physics_model_build_link_mask(s_havok_component *component, s_physics_model_owner *owner, dword *mask)
{
	long i;

	for (i = 0; i < owner->physics_model_data->entry_count; i++)
	{
		s_physics_entry *entry = &owner->physics_model_data->entries[i];

		mask[i >> k_bit_vector_dword_shift] &= ~(1 << (i & k_bit_vector_dword_mask));
		if (entry->section_count == 0)
		{
			mask[i >> k_bit_vector_dword_shift] |= 1 << (i & k_bit_vector_dword_mask);
		}
		else
		{
			long j;

			for (j = 0; j < entry->section_count; j++)
			{
				s_physics_entry_section *section = &entry->sections[j];

				if ((section->flags & k_physics_entry_section_holds_body_flag) && !havok_component_is_constraint_loosened(component, section))
				{
					mask[i >> k_bit_vector_dword_shift] |= 1 << (i & k_bit_vector_dword_mask);
					break;
				}
			}
		}
	}
}

/* Selects the collision layer for a group of rigid bodies. Fixed bodies use the vehicle layer for
   vehicles and the fixed layer otherwise. Other motion kinds support bipeds, vehicles, machines
   and crates. Only crates use level, the highest body level in the group. */
// @retail 0x1d69d0
long havok_component_select_collision_layer(s_havok_component *component, long motion_kind, s_physics_model_owner *owner, long level, long rigid_body_index)
{
	long object_index = component->object_index;
	long type = ((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask].type;
	s_physics_rigid_body *rigid_body = &owner->physics_model_data->rigid_bodies[rigid_body_index];
	long result;

	if (motion_kind == _havok_motion_kind_fixed)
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
		if (level <= k_maximum_low_body_level)
		{
			result = _collision_layer_crate_low_level;
		}
		else
		{
			result = level >= k_minimum_high_body_level ? _collision_layer_crate_high_level : _collision_layer_crate_mid_level;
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
		if (motion_kind == _havok_motion_kind_keyframed)
		{
			result = _collision_layer_machine_keyframed;
		}
		else
		{
			if (owner->physics_model_data->rigid_bodies[rigid_body_index].flags & k_rigid_body_no_level_collision_flag)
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

/* The walk finds the bodies that still move as a group after damage.
   physics_model_collect_linked_bodies is a member function to match the original's code. */
struct s_physics_component_walk : s_havok_component
{
	void physics_model_collect_linked_bodies(s_physics_model_owner *owner, char const *motion_kinds,
		dword const *entry_mask, s_physics_body_groups *groups, void *start_node_index, long parent, long current,
		char *output, long *output_count, void *body_capacity, dword *visited, bool *anchored_to_world);
};

// Returns the index of the object whose damage state determines which constraints still hold.
static __forceinline long component_object_index(s_havok_component *component)
{
	return component->object_index;
}

/* Returns true if the link has at least one constraint that damage has neither loosened nor broken. */
static __forceinline bool link_has_intact_constraint(s_havok_component *component, s_physics_entry *entry)
{
	for (long j = 0; j < entry->section_count; ++j)
	{
		s_physics_entry_section *section = &entry->sections[j];
		bool intact = !damage_constraint_is_loosened(component_object_index(component), section->constraint_type, section->constraint_index) &&
			!damage_constraint_is_broken(component_object_index(component), section->constraint_type, section->constraint_index);
		if (intact)
			return true;
	}
	return false;
}

// Collects the bodies that move together, starting at current, and marks the nodes it visits.
// NONE selects the bodies without a node. The walk follows masked links to unvisited nodes
// with bodies unless animation drives the first body there (keyframed). A link with constraints needs an intact
// constraint. A link without constraints requires that neither node's first body is fixed.
// A masked link to the world with an intact constraint sets anchored_to_world so the caller fixes the group.
// The first call puts the starting node index in both start_node_index and current.
// The walk uses current. It forwards start_node_index and body_capacity unchanged and ignores parent.
// Both integers travel as pointers to match the original code. Nothing checks that output has room.
// @retail 0x1d6630
void s_physics_component_walk::physics_model_collect_linked_bodies(s_physics_model_owner *owner, char const *motion_kinds,
	dword const *entry_mask, s_physics_body_groups *groups, void *start_node_index, long parent, long current,
	char *output, long *output_count, void *body_capacity, dword *visited, bool *anchored_to_world)
{
	s_havok_component *component = this;
	// Active phantoms, volumes that track what overlaps them, disable replacement.
	// Component flags record whether a replacement was available or used.
	bool replace = !(bool)((component->flags >> k_havok_component_phantoms_active_bit) & 1);
	if ((current == NONE ? groups->lists[k_physics_unlisted_body_group].count : groups->lists[current].count) > 0)
	{
		// Gather every rigid body in this group, substituting its replacement body when allowed.
		for (long i = 0; i < (current == NONE ?
			groups->lists[k_physics_unlisted_body_group].count : groups->lists[current].count); ++i)
		{
			long body_index = (current == NONE ?
				groups->lists[k_physics_unlisted_body_group].body_indices[i] : groups->lists[current].body_indices[i]);
			s_shape_block_table *model = owner->physics_model_data;
			s_physics_rigid_body *body = &model->rigid_bodies[body_index];
			long selected_body_index = body_index;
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
						selected_body_index = replacement;
					}
				}
			}
			output[(*output_count)++] = (char)selected_body_index;
			if (replaced)
				component->flags |= k_havok_component_replacement_active_flag;
			if (available)
				component->flags |= k_havok_component_replacement_available_flag;
		}
		if (current != NONE)
			visited[current >> k_bit_vector_dword_shift] |= 1 << (current & k_bit_vector_dword_mask);

		// Follow each masked link from this group to unvisited non-keyframed neighbors or the world.
		for (long entry_index = 0; entry_index < owner->physics_model_data->entry_count; ++entry_index)
		{
			s_physics_entry *entry = &owner->physics_model_data->entries[entry_index];
			if (!(entry_mask[entry_index >> k_bit_vector_dword_shift] & (1 << (entry_index & k_bit_vector_dword_mask))))
				continue;
			short first_node = entry->nodes[0];
			if (first_node != current && entry->nodes[1] != current)
				continue;
			long next = first_node == current ? entry->nodes[1] : first_node;
			long first_body;
			if (next != NONE && groups->lists[next].count > 0)
				first_body = groups->lists[next].body_indices[0];
			else
				first_body = NONE;
			// The first body determines whether the destination node is keyframed.
			if (first_body != NONE && (motion_kinds[first_body] == _havok_motion_kind_keyframed ||
				(visited[next >> k_bit_vector_dword_shift] & (1 << (next & k_bit_vector_dword_mask)))))
				continue;
			// A constrained link also needs a constraint that is neither loosened nor broken.
			// It need not be the flagged constraint that put the link in the mask.
			bool joined = true;
			if (next == NONE)
				joined = link_has_intact_constraint(component, entry);
			else if (groups->lists[next].count > 0)
			{
				if (entry->section_count == 0)
				{
					long this_body = (current == NONE ? groups->lists[k_physics_unlisted_body_group].body_indices[0] : groups->lists[current].body_indices[0]);
					char next_body = groups->lists[next].body_indices[0];
					__assume(this_body != NONE);
					// An unconstrained link cannot join groups if either first body is fixed.
					joined = motion_kinds[this_body] != _havok_motion_kind_fixed && motion_kinds[next_body] != _havok_motion_kind_fixed;
				}
				else
					joined = link_has_intact_constraint(component, entry);
			}
			if (joined)
			{
				if (next == NONE)
					*anchored_to_world = true;
				else if (first_body != NONE)
					static_cast<s_physics_component_walk *>(component)->physics_model_collect_linked_bodies(
						owner, motion_kinds, entry_mask, groups, start_node_index, current, next,
						output, output_count, body_capacity, visited, anchored_to_world);
			}
		}
	}
}


#include "havok_reference.h"
#include "havok_tree_shape.h"
#include "child_transform_placement.h"
#include <new>

/* The physics memory allocator, as called here. The first four functions only keep the others in their places. */
class c_physics_allocation_view
{
public:
	virtual void allocate_slot() {}
	virtual void deallocate_slot() {}
	virtual void allocate_aligned_slot() {}
	virtual void deallocate_aligned_slot() {}
	virtual void *allocate_block(long bytes, long category) { return NULL; }
	virtual void release_block(void *data, long bytes, long category) {}
};

/* A shape, as asked here for its kind, an e_havok_shape_type. The four functions before shape_kind only keep it
   in its place. */
class c_physics_shape_view : public c_havok_reference_counted
{
public:
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual long shape_kind() { return 0; }
};

/* Converts a matrix to the physics library's transform; the scale is dropped. */
PRIVATE __forceinline void physics_mass_frame(transform4x3f const *matrix, hkTransform *out)
{
	// Separate component stores match the original calculation. Calling set changes the caller's code.
	out->m_rotation.m_col0(0) = matrix->forward.i;
	out->m_rotation.m_col0(1) = matrix->forward.j;
	out->m_rotation.m_col0(2) = matrix->forward.k;
	out->m_rotation.m_col0(3) = 0;
	out->m_rotation.m_col1(0) = matrix->left.i;
	out->m_rotation.m_col1(1) = matrix->left.j;
	out->m_rotation.m_col1(2) = matrix->left.k;
	out->m_rotation.m_col1(3) = 0;
	out->m_rotation.m_col2(0) = matrix->up.i;
	out->m_rotation.m_col2(1) = matrix->up.j;
	out->m_rotation.m_col2(2) = matrix->up.k;
	out->m_rotation.m_col2(3) = 0;
	hkVector4 translation;
	translation.set(matrix->position.x, matrix->position.y, matrix->position.z);
	out->m_translation = translation;
}

/* Sets a transform that neither turns nor moves. */
PRIVATE inline void physics_mass_identity(hkTransform *out)
{
	__m128 zero = _mm_setzero_ps();
	hkVector4 *column0 = &out->m_rotation.m_col0;
	hkVector4 *column1 = &out->m_rotation.m_col1;
	hkVector4 *column2 = &out->m_rotation.m_col2;
	column0->m_quad = zero;
	column1->m_quad = zero;
	column2->m_quad = zero;
	(*column0)(0) = 1.0f;
	(*column1)(1) = 1.0f;
	(*column2)(2) = 1.0f;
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

// Collects linked bodies and builds their common shape, mass and inertia in the frame of the first body's node.
// Returns NULL for an empty group, a reference to the original shape for one body or a shape list for several.
// highest_level receives the highest body level. The caller clears has_phantom before any body with a phantom sets it.
// @retail 0x1d5ec0
c_havok_reference_counted *__stdcall physics_model_build_group_shape(s_havok_component *component,
    s_physics_model_owner *owner, char const *motion_kinds, char *body_indices, long *body_count,
    s_physics_body_groups *groups, long node_index, dword *visited_nodes, real *mass,
    hkVector4 *center, hkRotation *inertia, bool *anchored_to_world, long *highest_level,
    bool *can_record_impacts, bool *has_phantom)
{
    dword entry_mask[k_physics_link_mask_words]; // One bit for each link.
    *body_count = 0;
    *anchored_to_world = false;
    *can_record_impacts = false;
    // Damage can separate bodies that normally move together.
    physics_model_build_link_mask(component, owner, entry_mask);
    // The walk never checks the limit of 64 bodies, the room that the caller has in body_indices
    // (k_maximum_model_rigid_bodies).
    static_cast<s_physics_component_walk *>(component)->physics_model_collect_linked_bodies(
        owner, motion_kinds, entry_mask, groups, (void *)node_index, NONE,
        node_index, body_indices, body_count, (void *)k_maximum_model_rigid_bodies, visited_nodes, anchored_to_world);
    long count = *body_count;
    if (count > 0)
    {
        long first_index = body_indices[0];
        // A list keeps its shape trees only if the first body is fixed or keyframed.
        bool preserve_shape_trees = motion_kinds[first_index] == _havok_motion_kind_fixed ||
            motion_kinds[first_index] == _havok_motion_kind_keyframed;
        c_havok_reference_counted *result;
        // Direct indexing changes the generated code at each of the three body lookups below.
        // The flags are read as a byte at their offset below to match the original's code.
        long bodies_without_impacts;
        // A lone body keeps its shape and mass properties.
        if (count == 1)
        {
            s_physics_rigid_body *first = (s_physics_rigid_body *)(
                (byte *)owner->physics_model_data->rigid_bodies + first_index * (long)sizeof(s_physics_rigid_body));
            *mass = first->mass;
            *center = first->center;
            *inertia = first->inertia;
            *highest_level = first->level;
            bodies_without_impacts = ((dword)((byte *)first)[(long)offsetof(s_physics_rigid_body, flags)] >> k_rigid_body_without_impacts_bit) & 1;
            result = (c_havok_reference_counted *)first->shape;
            result->reference_count++;
            if (first->phantom_flags & k_rigid_body_has_phantom_flag)
                *has_phantom = true;
        }
        else
        {
            s_physics_rigid_body *first = (s_physics_rigid_body *)(
                (byte *)owner->physics_model_data->rigid_bodies + first_index * (long)sizeof(s_physics_rigid_body));
            // The first body's node sets the frame for the group.
            s_model_tag_view *model = owner->model;
            s_render_model_tag_view *render = (s_render_model_tag_view *)
                g_tag_instances[model->render_model_index & k_tag_index_mask].bytes;
            transform4x3f const *root = first->node_index != NONE ?
                &render->nodes[first->node_index].inverse : g_real_math_identity_matrix4x3;
            c_havok_reference_counted *shapes[k_maximum_bodies_per_node];
            shapes[0] = (c_havok_reference_counted *)first->shape;
            // If the first body moves freely, use the child inside the collision tree (MOPP).
            // Fixed and keyframed bodies keep the tree. The caller applies any anchor to the world
            // after this choice.
            if (!preserve_shape_trees && ((c_physics_shape_view *)shapes[0])->shape_kind() == _havok_shape_type_mopp)
                shapes[0] = ((c_shape_reference *)shapes[0])->child;
            shapes[0]->reference_count++;
            if (first->phantom_flags & k_rigid_body_has_phantom_flag)
                *has_phantom = true;
            c_physics_allocation_view *allocator = (c_physics_allocation_view *)g_havok_memory_allocator;
            s_physics_mass_array array;
            long entries = *body_count;
            array.data = (s_physics_mass_entry *)allocator->allocate_block(entries * (long)sizeof(s_physics_mass_entry), k_havok_array_block_tag);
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
            bodies_without_impacts = ((dword)((byte *)first)[(long)offsetof(s_physics_rigid_body, flags)] >> k_rigid_body_without_impacts_bit) & 1;
            // Each remaining shape and its mass share the same transform.
            for (long i = 1; i < *body_count; i++)
            {
                s_physics_rigid_body *body = (s_physics_rigid_body *)(
                    (byte *)owner->physics_model_data->rigid_bodies + body_indices[i] * (long)sizeof(s_physics_rigid_body));
                c_physics_shape_view *child = (c_physics_shape_view *)body->shape;
                bool transformed = first->node_index != body->node_index;
                hkTransform transform;
                if (transformed)
                {
                    // The stored inverse takes model coordinates into the node. root does that for the first body.
                    transform4x3f node_to_model, relative;
                    matrix4x3_invert(&render->nodes[body->node_index].inverse, &node_to_model);
                    matrix4x3_concatenate(root, &node_to_model, &relative);
                    physics_mass_frame(&relative, &transform);
                    // The new wrapper and the mass calculation both use the child's transform in the new frame.
                    if (child->shape_kind() == _havok_shape_type_transform)
                    {
                        transform.transform_compose_in_place(((c_child_transform *)child)->transform);
                        child = (c_physics_shape_view *)((c_child_transform *)child)->child;
                    }
                }
                else
                    physics_mass_identity(&transform);
                if (!preserve_shape_trees && child->shape_kind() == _havok_shape_type_mopp)
                    child = (c_physics_shape_view *)((c_shape_reference *)child)->child;
                if (transformed)
                {
                    void *storage = ((c_physics_allocation_view *)g_havok_memory_allocator)->allocate_block(
                        k_child_transform_block_size, k_child_transform_allocation_tag);
                    c_child_transform *wrapper = storage ? new (storage) c_child_transform(child) : NULL;
                    wrapper->transform = transform;
                    child = (c_physics_shape_view *)wrapper;
                }
                else
                    child->reference_count++;
                if (body->phantom_flags & k_rigid_body_has_phantom_flag)
                    *has_phantom = true;
                shapes[i] = child;
                array.data[i].transform = transform;
                physics_mass_copy(body, &array, i);
                long body_level = body->level;
                *highest_level = *highest_level > body_level ? *highest_level : body_level;
                bodies_without_impacts += ((dword)((byte *)body)[(long)offsetof(s_physics_rigid_body, flags)] >> k_rigid_body_without_impacts_bit) & 1;
            }

            // A nonpositive total mass leaves the zeroed aggregate unchanged.
            havok_parts_sum_mass_and_inertia(&array, &aggregate);
            *mass = aggregate.mass;
            *center = aggregate.center;
            c_physics_allocation_view *list_allocator = (c_physics_allocation_view *)g_havok_memory_allocator;
            *inertia = aggregate.inertia;
            void *storage = list_allocator->allocate_block(k_physics_shape_list_size, k_shape_list_allocation_tag);
            ((c_havok_reference_counted *)storage)->allocation_size = k_physics_shape_list_size;
            // The list takes its own references, so the temporary references can now be released.
            result = (c_havok_reference_counted *)new (storage) c_physics_shape_list(shapes, *body_count);
            for (long i = 0; i < *body_count; i++)
                havok_reference_remove(shapes[i]);
            if (!(array.capacity & k_havok_array_unowned_flag))
                ((c_physics_allocation_view *)g_havok_memory_allocator)->release_block(
                    array.data, (array.capacity & k_havok_array_capacity_mask) * (long)sizeof(s_physics_mass_entry), k_havok_array_block_tag);
        }
        // The group can record impacts if any body lacks k_rigid_body_without_impacts_bit.
        *can_record_impacts = bodies_without_impacts != *body_count;
        return result;
    }
    return NULL;
}
