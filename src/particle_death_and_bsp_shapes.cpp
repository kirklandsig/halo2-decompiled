#include "base_definitions.h"
#include "effects.h"
#include "havok_reference.h"
#include "counted_shape_collection.h"
#include "havok_bsp_rigid_body.h"
#include "tag_shape_tree.h"
#include <new>

// @flags /O2 /Gr

struct s_particle_impact;
struct s_particle_velocity_view;
void particle_trigger_effect(s_particle_velocity_view const *particle, long definition_index, dword group, long tag_index,
	s_particle_impact const *impact);

class c_particle_death_effect_view
{
public:
	virtual void v0() = 0;
	virtual void v1() = 0;
	virtual dword v2() = 0;
	virtual long v3() = 0;
};

struct s_particle_emitter_count
{
	short field_00;
	short particle_count;
};

// Triggers the death effect if present, clears the particle link and decreases the live count.
// @retail 0x248340
void particle_on_death(s_particle_system_datum *system, s_particle_velocity_view *particle,
	s_particle_emitter_count *emitter)
{
	c_particle_death_effect_view *definition = (c_particle_death_effect_view *)particle_get_tag_interface(system->particle_system_lookup_source_block()->tag_index);
	if (definition->v3() != NONE)
	{
		long definition_index = system->particle_system_lookup_source_block()->tag_index;
		particle_trigger_effect(particle, definition_index, definition->v2(), definition->v3(), 0);
	}
	*(long *)((byte *)particle + 4) = NONE;
	--emitter->particle_count;
}

/* the block whose count collision_bsp_construct_shapes tests (+0x28) */
typedef s_count_owner s_havok_bsp_shape_source;

/* the three reference-counted objects collision_bsp_construct_shapes builds in place: each base
   starts its count at 1, and each object ends up flagged 0x80 */
typedef c_count_interface c_object_246c60_a;

typedef c_physics_model_shape_tree c_object_246c60_b;

class c_collision_bsp_tree_wrapper : public c_havok_child_shape_wrapper
{
public:
	c_collision_bsp_tree_wrapper(c_object_246c60_b *child) : c_havok_child_shape_wrapper((c_havok_reference_counted *)child)
	{
		reference_count = 0x80;
	}
};

__declspec(noinline) void collision_bsp_construct_shapes(long unknown, void *block);

/* builds the three objects of a 0x70-byte storage block when the block has
   entries */
// @retail 0x246c60
void collision_bsp_construct_shapes(long unknown, void *block)
{
	s_havok_bsp_shape_source *source = (s_havok_bsp_shape_source *)block;
	byte *storage = (byte *)unknown;

	if (source->count > 0)
	{
		void *data = *(void **)(storage + 0x68);

		new (storage) c_object_246c60_a(source);
		new (storage + 0x50) c_object_246c60_b(storage, data);
		new (storage + 0x40) c_collision_bsp_tree_wrapper((c_object_246c60_b *)(storage + 0x50));
	}
}
