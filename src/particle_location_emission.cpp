// @flags /O2 /Ob1 /arch:SSE /Gr
// The update of a particle location, a place in the world where a particle system emits: its fade by
// distance, and the emitters it needs.

#include "base_definitions.h"
#include "effects.h"

#define MAX(a, b) ((a) > (b) ? (a) : (b))

real magnitude3d(vector3f const *vector);
struct s_particle_spawn_inputs;
struct s_particle_emitter_offsets;
struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;

/* a particle location; uses_view_transform is set for one on a first person model */
struct s_particle_emission_location
{
	short field_0;
	byte uses_view_transform;
	byte field_3;
	long first_emitter_index;
	long last_emitter_index;
	long field_c;
	point3f position;
	real distance_fade;
	byte field_20[0x34 - 0x20];
};

/* A particle system definition, as far as its fade distances and its emitters (0xb8 bytes each). Particles
   are seen between the near and far distances and fade in and out over the two ranges inside them. */
struct s_particle_emission_settings
{
	byte field_0[0x18];
	real near_distance;
	real near_fade_range;
	real near_fade_scale;
	real far_distance;
	real far_fade_range;
	real far_fade_scale;
	long emitter_count;
	byte *emitters;
};

/* a particle emitter */
class c_particle_spawn_controller
{
public:
	short salt;
	word particle_count;
	long first_particle_index;
	long next_index;
	real emission_accumulator;
	matrix3x3 field_10;
	point3f field_34;
	point3f field_40;
	void particle_emitter_update_emission(real time_step, s_particle_system_datum *particle_system, s_particle_emitter_offsets *emitter_definition,
		s_particle_spawn_inputs *spawn_inputs, transform4x3f const *source_transform, dword color);
};

/* Moves a particle location to the transform, works out its fade and updates one emitter for each emitter of
   the definition, allocating and linking those that are missing. The fade is the largest one over the local
   players; it is 1 on a first person model, for a system in the sky and while a cutscene plays. A viewer's
   distance is multiplied by the ratio of the current field of view to the default one, so zooming in brings
   the particles closer. The fade is also stored as input 7 of the particle properties. */
// @retail 0x248970
void particle_location_update_emitters(s_particle_location_datum *particle_location, bool is_first_person, real time_step, s_particle_system_datum *particle_system,
	real *input_values, transform4x3f const *source_transform)
{
	s_particle_emission_location *location = (s_particle_emission_location *)particle_location;
	long head = location->first_emitter_index;
	s_particle_emission_settings *definition = (s_particle_emission_settings *)particle_system->particle_system_lookup_source_block();
	long child_count = definition->emitter_count;
	location->position = source_transform->position;
	location->uses_view_transform = is_first_person;
	if (!is_first_person)
	{
		location->distance_fade = 0.f;
		for (long viewer_index = 0; viewer_index < *(short *)((byte *)g_local_player_assignments + 8); ++viewer_index)
		{
			s_player_state const *viewer = 0;
			if (viewer_index != NONE && g_scenario_loaded_structure != NONE)
				viewer = (s_player_state const *)((byte const *)(g_camera_observer_cameras + viewer_index) + 0xb8);
			vector3f offset;
			vector3d_from_points3d(&viewer->position, &location->position, &offset);
			real view_distance = magnitude3d(&offset) * viewer->radius;
			real fade = 0.f;
			if (g_cutscene_globals && ((byte *)g_cutscene_globals)[5])
				fade = 1.f;
			else if (view_distance > definition->near_distance && definition->far_distance > view_distance)
			{
				if (definition->near_fade_range + definition->near_distance > view_distance)
					fade = (view_distance - definition->near_distance) * definition->near_fade_scale;
				else if (view_distance > definition->far_distance - definition->far_fade_range)
					fade = (definition->far_distance - view_distance) * definition->far_fade_scale;
				else
					fade = 1.f;
			}
			location->distance_fade = MAX(location->distance_fade, MAX(fade, TEST_FIELD_BIT(particle_system->is_in_sky) ? 1.f : 0.f));
		}
	}
	else
		location->distance_fade = 1.f;
	*(real *)((byte *)input_values + 0x1c) = location->distance_fade;
	for (long emitter_definition_index = 0; emitter_definition_index < child_count; ++emitter_definition_index)
	{
		s_record_pool *emitter_pool = g_particle_emitter_pool;
		if (head == NONE)
		{
			long child_index = record_pool_allocate(emitter_pool);
			if (child_index != NONE)
			{
				c_particle_spawn_controller *new_emitter = DATUM(emitter_pool, c_particle_spawn_controller, child_index);
				new_emitter->next_index = NONE;
				new_emitter->particle_count = 0;
				new_emitter->first_particle_index = NONE;
				new_emitter->emission_accumulator = 0.f;
			}
			head = child_index;
			if (head == NONE)
				break;
			c_particle_spawn_controller *linked_emitter = DATUM(emitter_pool, c_particle_spawn_controller, head);
			/* Written this way to match the original's code. */
			long const &salt = linked_emitter->salt;
			long const &ordinal = linked_emitter - (c_particle_spawn_controller *)emitter_pool->data;
			long linked_index = (salt << 16) | ordinal;
			linked_emitter->next_index = NONE;
			if (location->first_emitter_index == NONE)
				location->first_emitter_index = linked_index;
			if (location->last_emitter_index != NONE)
				DATUM(emitter_pool, c_particle_spawn_controller, location->last_emitter_index)->next_index = linked_index;
			location->last_emitter_index = linked_index;
		}
		c_particle_spawn_controller *emitter = DATUM(emitter_pool, c_particle_spawn_controller, head);
		emitter->particle_emitter_update_emission(time_step, particle_system, (s_particle_emitter_offsets *)(definition->emitters + emitter_definition_index * 0xb8), (s_particle_spawn_inputs *)input_values, source_transform, particle_system->color);
		head = emitter->next_index;
	}
}
