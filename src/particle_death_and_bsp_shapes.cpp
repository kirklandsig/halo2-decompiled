// @flags /O2 /Gr
// What happens when a particle dies, and the building of the physics shapes of a collision BSP in the memory
// that its tag keeps for them.

#include "base_definitions.h"
#include "effects.h"
#include "havok_reference.h"
#include "counted_shape_collection.h"
#include "havok_bsp_rigid_body.h"
#include "tag_shape_tree.h"
#include <new>

struct s_particle_impact;
struct s_particle_velocity_view;
void particle_trigger_effect(s_particle_velocity_view const *particle, long definition_index, dword group, long tag_index,
	s_particle_impact const *impact);

// The particle's tag interface as far as it is needed here: v2 gives the group and v3 the index of the tag
// that is started when the particle dies.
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

// Starts the particle's death effect if its tag has one, clears its link to the next particle and lowers the
// emitter's count. The caller unlinks and releases the particle.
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

typedef s_count_owner s_havok_bsp_shape_source;

/* The three shapes that collision_bsp_construct_shapes builds: the collection of the BSP's surfaces, the
   search tree over that collection, and a wrapper around the tree. Each starts with a reference count of
   0x80. Constructing the wrapper raises the tree's count to 0x81. */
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

/* Builds the shapes of a collision BSP if it has any surfaces. unknown is the address of the 0x70 bytes of
   storage, with the collection at 0, the wrapper at 0x40, the tree at 0x50 and the address of the tree's code
   at 0x68; block is the BSP. */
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
