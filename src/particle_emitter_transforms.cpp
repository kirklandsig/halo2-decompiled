#include "base_definitions.h"
#include "effects.h"

// @flags /O2 /Ob1 /arch:SSE /Gr

struct s_particle_emitter_offsets;
struct s_particle_emitter_frame;

void particle_emitter_set_transform(s_particle_emitter_offsets *object, s_particle_emitter_frame *frame, transform4x3f const *source);

struct s_particle_location_frame_view
{
	short salt;
	byte flags;
	byte random;
	long first_emitter_index;
};

struct s_particle_emitter_table
{
	byte unknown00[0x30];
	long count;
	byte *objects;
};

struct s_particle_emitter_link
{
	byte unknown00[8];
	long next_index;
	byte unknown0c[0x4c - 0xc];
};

/* Updates the transforms of a location's chained particle emitters. */
// @retail 0x248c60
void particle_location_move_emitters(s_particle_location_datum *particle_location, s_particle_system_datum *particle_system,
	transform4x3f const *matrix, bool field_b4)
{
	s_particle_location_frame_view *location = (s_particle_location_frame_view *)particle_location;
	long emitter_index = location->first_emitter_index;
	s_particle_emitter_table *definition = (s_particle_emitter_table *)particle_system->particle_system_lookup_source_block();
	long index = 0;
	location->flags = field_b4;
	for (; emitter_index != NONE && index < definition->count; index++)
	{
		s_particle_emitter_link *emitter = &((s_particle_emitter_link *)g_particle_emitter_pool->data)[emitter_index & 0xffff];
		particle_emitter_set_transform((s_particle_emitter_offsets *)(definition->objects + index * 0xb8),
			(s_particle_emitter_frame *)emitter, matrix);
		emitter_index = emitter->next_index;
	}
}
