// @flags /O2 /arch:SSE /Gr
/* Joins the rigid bodies of an object's physics model into the bodies that are simulated: which links between
   nodes still hold after damage, which bodies they connect, the shape and mass of each connected group, and
   the layer it collides in. */

#include "base_definitions.h"
#include "simulation_objects.h"
#include "globals.h"
#include "havok_components.h"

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
	byte unknown00[8];
	long section_count;
	s_physics_entry_section *sections;
	byte unknown10[0x18 - 0x10];
};

/* a rigid body of the physics model; flag 8 picks another collision layer for vehicles and machines */
struct s_physics_rigid_body
{
	byte unknown00[0x18];
	byte flags;
	byte unknown19[0x90 - 0x19];
};

struct s_physics_model
{
	byte unknown00[0x30];
	long entry_count;
	s_physics_entry *entries;
	byte unknown38[4];
	s_physics_rigid_body *rigid_bodies;
};

/* the object's models and node matrices, gathered while its bodies are built */
struct s_physics_model_owner
{
	byte unknown00[0x48];
	s_physics_model *model;
};

struct s_physics_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	byte *object;
};

bool damage_constraint_is_loosened(long object_index, long key_a, long key_b);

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

				if ((section->flags & 1) && !havok_component_is_constraint_loosened(component, section))
				{
					mask[i >> 5] |= 1 << (i & 31);
					break;
				}
			}
		}
	}
}

/* The collision layer of one of the object's rigid bodies, by object type (0 biped, 1 vehicle, 7 machine,
   11 crate; no other type may be passed). kind is the body's motion: 6 is keyframed, 7 is fixed. level is the
   highest level (+0x1e) among the bodies of the group and matters only for crates. */
// @retail 0x1d69d0
long havok_component_select_collision_layer(s_havok_component *component, long kind, s_physics_model_owner *owner, long level, long rigid_body_index)
{
	long object_index = component->object_index;
	long type = ((s_physics_object_header *)g_object_headers->data)[object_index & 0xffff].type;
	s_physics_rigid_body *rigid_body = &owner->model->rigid_bodies[rigid_body_index];
	long result;

	if (kind == 7)
	{
		switch (type)
		{
		case 1:
			return 0xc;
		}
		return 1;
	}
	switch (type)
	{
	case 11:
		if (level <= 1)
		{
			result = 4;
		}
		else
		{
			result = level >= 5 ? 5 : 3;
		}
		break;
	case 1:
		if (rigid_body->flags & 8)
			result = 14;
		else
			result = 12;
		break;
	case 0:
		/* a biped whose body is depleted has its own layer; the object is looked up again to match the original */
		result = TEST_FIELD_BIT(((s_object_view *)havok_object_get(component->object_index))->is_body_depleted) ? 11 : 9;
		break;
	case 7:
		if (kind == 6)
		{
			result = 8;
		}
		else
		{
			if (owner->model->rigid_bodies[rigid_body_index].flags & 8)
				result = 7;
			else
				result = 6;
		}
		break;
	default:
		__assume(0);
	}
	return result;
}

/* The same rigid body, link and model records as above, with the fields that following the links needs. With
   flag 0x20 the body can be replaced by the body whose index is in replacement. */
struct s_physics_graph_body
{
    byte unknown00[0x18];
    byte flags;
    byte unknown19[3];
    short replacement;
    byte unknown1e[0x90 - 0x1e];
};

/* groups are the two nodes the link joins; NONE stands for no node */
struct s_physics_graph_entry
{
    byte unknown00[4];
    short groups[2];
    long section_count;
    s_physics_entry_section *sections;
    byte unknown10[8];
};

struct s_physics_graph_model
{
    byte unknown00[0x30];
    long entry_count;
    s_physics_graph_entry *entries;
    long body_count;
    s_physics_graph_body *bodies;
};

/* the rigid bodies of one node, or in the last group (256) those without a node */
struct s_physics_body_group
{
    char bodies[64];
    long count;
};

struct s_physics_body_groups
{
    long unknown00;
    s_physics_body_group groups[257];
};

bool damage_constraint_is_broken(long object_index, long key_a, long key_b);

/* physics_model_collect_linked_bodies is a member function to match the original's code. */
struct s_physics_component_walk : s_havok_component
{
    void physics_model_collect_linked_bodies(s_physics_model_owner *owner, char const *kinds,
        dword const *entry_mask, s_physics_body_groups *groups, void *context, long parent, long current,
        char *output, long *output_count, void *other_context, dword *visited, bool *active);
};

static __forceinline long component_object_index(s_havok_component *component)
{
    return component->object_index;
}

/* whether at least one constraint of the link is neither loosened nor broken by damage */
static __forceinline bool entry_section_open(s_havok_component *component, s_physics_graph_entry *entry)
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

// Collects the bodies of a node and, through the links that still hold, those of the nodes joined to it, and
// marks the visited nodes. A current node of NONE means the bodies without a node. Bodies that have a
// replacement are swapped for it unless the component's flag 0x2000 is set; flag 0x80000 then records that a
// replacement exists and 0x100000 that one is in use. Links to a node whose first body is keyframed (kind 6)
// are not followed, and a link without constraints does not join a fixed body (kind 7). active is set when a
// holding link leads to no node, which makes the whole body fixed. context and other_context are only passed
// on, and parent is not read.
// @retail 0x1d6630
void s_physics_component_walk::physics_model_collect_linked_bodies(s_physics_model_owner *owner, char const *kinds,
    dword const *entry_mask, s_physics_body_groups *groups, void *context, long parent, long current,
    char *output, long *output_count, void *other_context, dword *visited, bool *active)
{
    s_havok_component *component = this;
    bool replace = !(bool)((component->flags >> 13) & 1);
    if ((current == NONE ? groups->groups[256].count : groups->groups[current].count) > 0)
    {
        for (long i = 0; i < (current == NONE ? groups->groups[256].count : groups->groups[current].count); ++i)
        {
            long body_index = (current == NONE ? groups->groups[256].bodies[i] : groups->groups[current].bodies[i]);
            s_physics_graph_model *model = (s_physics_graph_model *)owner->model;
            s_physics_graph_body *body = &model->bodies[body_index];
            long output_index = body_index;
            bool available = false;
            bool replaced = false;
            if (body->flags & 0x20)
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
                component->flags |= 0x100000;
            if (available)
                component->flags |= 0x80000;
        }
        if (current != NONE)
            visited[current >> 5] |= 1 << (current & 31);
        for (long entry_index = 0; entry_index < owner->model->entry_count; ++entry_index)
        {
            s_physics_graph_entry *entry = &((s_physics_graph_model *)owner->model)->entries[entry_index];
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
            if (first_body != NONE && (kinds[first_body] == 6 || (visited[next >> 5] & (1 << (next & 31)))))
                continue;
            bool open = true;
            if (next == NONE)
                open = entry_section_open(component, entry);
            else if (groups->groups[next].count > 0)
            {
                if (entry->section_count == 0)
                {
                    long this_body = (current == NONE ? groups->groups[256].bodies[0] : groups->groups[current].bodies[0]);
                    char next_body = groups->groups[next].bodies[0];
                    __assume(this_body != NONE);
                    open = kinds[this_body] != 7 && kinds[next_body] != 7;
                }
                else
                    open = entry_section_open(component, entry);
            }
            if (open)
            {
                if (next == NONE)
                    *active = true;
                else if (first_body != NONE)
                    static_cast<s_physics_component_walk *>(component)->physics_model_collect_linked_bodies(owner, kinds, entry_mask, groups, context, current, next,
                        output, output_count, other_context, visited, active);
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
    virtual void *allocate(long bytes, long category) { return NULL; }
    virtual void release(void *data, long bytes, long category) {}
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

long __cdecl havok_parts_sum_mass_and_inertia(s_physics_mass_array const *array, s_physics_mass *result);
void matrix4x3_invert(transform4x3f const *in, transform4x3f *out);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *out);
extern transform4x3f *g_real_math_identity_matrix4x3;

/* Converts a matrix to the physics library's transform; the scale is dropped. */
PRIVATE __forceinline void physics_mass_frame(transform4x3f const *matrix, hkTransform *out)
{
    real *columns = (real *)out;
    columns[0] = matrix->forward.i; columns[1] = matrix->forward.j; columns[2] = matrix->forward.k; columns[3] = 0;
    columns[4] = matrix->left.i; columns[5] = matrix->left.j; columns[6] = matrix->left.k; columns[7] = 0;
    columns[8] = matrix->up.i; columns[9] = matrix->up.j; columns[10] = matrix->up.k; columns[11] = 0;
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

/* Copies the mass (+0x3c), center (+0x40) and inertia (+0x50) of a rigid body into the array. */
PRIVATE __forceinline void physics_mass_copy(byte const *body, s_physics_mass_array *array, long i)
{
    array->data[i].mass.volume = 0;
    array->data[i].mass.mass = *(real const *)(body + 0x3c);
    array->data[i].mass.center = *(hkVector4 const *)(body + 0x40);
    array->data[i].mass.inertia = *(hkRotation const *)(body + 0x50);
}

// Builds the shape and mass of the body that the group of a node and everything linked to it form. Returns
// null when the group has no bodies. A single body lends its own shape; several get a list of their shapes,
// each moved from its own node into the frame of the first body's node when the nodes differ.
// The trees over shape lists (shape type 0x13) are kept only for keyframed and fixed bodies (kinds 6 and 7).
// maximum receives the highest level (+0x1e) of the bodies, mixed whether any of them lacks flag 4, and
// special is set when one of them has bit 0 of +0x8e.
// @retail 0x1d5ec0
c_havok_reference_counted *__stdcall physics_model_build_group_shape(s_havok_component *component,
    s_physics_model_owner *owner, char const *kinds, char *output, long *output_count,
    s_physics_body_groups *groups, long current, dword *visited, real *mass,
    hkVector4 *center, hkRotation *inertia, bool *active, long *maximum,
    bool *mixed, bool *special)
{
    dword entry_mask[128];
    *output_count = 0;
    *active = false;
    *mixed = false;
    physics_model_build_link_mask(component, owner, entry_mask);
    static_cast<s_physics_component_walk *>(component)->physics_model_collect_linked_bodies(owner, kinds, entry_mask, groups, (void *)current, NONE,
        current, output, output_count, (void *)64, visited, active);
    long count = *output_count;
    if (count > 0)
    {
        long first_index = output[0];
        bool preserve_wrapper = kinds[first_index] == 7 || kinds[first_index] == 6;
        c_havok_reference_counted *result;
        long flagged;
        if (count == 1)
        {
            byte *first = (byte *)owner->model->rigid_bodies + first_index * 0x90;
            *mass = *(real *)(first + 0x3c);
            *center = *(hkVector4 *)(first + 0x40);
            *inertia = *(hkRotation *)(first + 0x50);
            *maximum = *(short *)(first + 0x1e);
            flagged = ((dword)first[0x18] >> 2) & 1;
            result = *(c_havok_reference_counted **)(first + 0x38);
            result->reference_count++;
            if (first[0x8e] & 1)
                *special = true;
        }
        else
        {
            byte *first = (byte *)owner->model->rigid_bodies + first_index * 0x90;
            byte *model = *(byte **)((byte *)owner + 0x44);
            byte *render = g_tag_instances[*(long *)(model + 4) & 0xffff].bytes;
            transform4x3f const *root = *(short *)first != NONE ?
                (transform4x3f *)(*(byte **)(render + 0x4c) + *(short *)first * 0x60 + 0x28) : g_real_math_identity_matrix4x3;
            c_havok_reference_counted *shapes[64];
            shapes[0] = *(c_havok_reference_counted **)(first + 0x38);
            if (!preserve_wrapper && ((c_physics_shape_view *)shapes[0])->type() == 0x13)
                shapes[0] = *(c_havok_reference_counted **)((byte *)shapes[0] + 0xc);
            shapes[0]->reference_count++;
            if (first[0x8e] & 1)
                *special = true;
            c_physics_allocation_view *allocator = (c_physics_allocation_view *)g_havok_memory_allocator;
            s_physics_mass_array array;
            long entries = *output_count;
            array.data = (s_physics_mass_entry *)allocator->allocate(entries * 0x90, 0x12);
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
            *maximum = *(short *)(first + 0x1e);
            flagged = ((dword)first[0x18] >> 2) & 1;
            for (long i = 1; i < *output_count; i++)
            {
                byte *body = (byte *)owner->model->rigid_bodies + output[i] * 0x90;
                c_physics_shape_view *child = *(c_physics_shape_view **)(body + 0x38);
                bool transformed = *(short *)first != *(short *)body;
                hkTransform transform;
                if (transformed)
                {
                    transform4x3f inverse, relative;
                    matrix4x3_invert((transform4x3f *)(*(byte **)(render + 0x4c) + *(short *)body * 0x60 + 0x28), &inverse);
                    matrix4x3_concatenate(root, &inverse, &relative);
                    physics_mass_frame(&relative, &transform);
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
                    void *storage = ((c_physics_allocation_view *)g_havok_memory_allocator)->allocate(0x50, 0x22);
                    c_child_transform *wrapper = storage ? new (storage) c_child_transform(child) : NULL;
                    wrapper->transform = transform;
                    child = (c_physics_shape_view *)wrapper;
                }
                else
                    child->reference_count++;
                if (body[0x8e] & 1)
                    *special = true;
                shapes[i] = child;
                array.data[i].transform = transform;
                physics_mass_copy(body, &array, i);
                long value = *(short *)(body + 0x1e);
                *maximum = *maximum > value ? *maximum : value;
                flagged += ((dword)body[0x18] >> 2) & 1;
            }
            havok_parts_sum_mass_and_inertia(&array, &aggregate);
            *mass = aggregate.mass;
            *center = aggregate.center;
            c_physics_allocation_view *list_allocator = (c_physics_allocation_view *)g_havok_memory_allocator;
            *inertia = aggregate.inertia;
            void *storage = list_allocator->allocate(0x38, 0x22);
            *(word *)((byte *)storage + 4) = 0x38;
            result = (c_havok_reference_counted *)new (storage) c_physics_shape_list(shapes, *output_count);
            for (long i = 0; i < *output_count; i++)
                havok_reference_remove(shapes[i]);
            if (!(array.capacity & 0x80000000))
                ((c_physics_allocation_view *)g_havok_memory_allocator)->release(array.data, (array.capacity & 0x7fffffff) * 0x90, 0x12);
        }
        *mixed = flagged != *output_count;
        return result;
    }
    return NULL;
}
