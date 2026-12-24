#include "base_definitions.h"
#include "effects.h"

// @flags /O2 /Ob1 /arch:SSE /Gr

#define MAX(a, b) ((a) > (b) ? (a) : (b))

real magnitude3d(vector3f const *vector);
struct s_particle_spawn_inputs;
struct s_particle_emitter_offsets;
struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;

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
	void particle_emitter_update_emission(real arg_0, s_particle_system_datum *arg_1, s_particle_emitter_offsets *arg_2,
		s_particle_spawn_inputs *arg_3, transform4x3f const *arg_4, dword arg_5);
};

/* updates a particle location: its position, its fade over the viewers, then its chain of emitters,
   allocating and linking any it lacks */
// @retail 0x248970
void particle_location_update_emitters(s_particle_location_datum *arg_0, bool arg_5, real arg_1, s_particle_system_datum *arg_2,
	real *arg_3, transform4x3f const *arg_4)
{
	s_particle_emission_location *local_20 = (s_particle_emission_location *)arg_0;
	long head = local_20->first_emitter_index;
	s_particle_emission_settings *local_1 = (s_particle_emission_settings *)arg_2->particle_system_lookup_source_block();
	long child_count = local_1->emitter_count;
	local_20->position = arg_4->position;
	local_20->uses_view_transform = arg_5;
	if (!arg_5)
	{
		local_20->distance_fade = 0.f;
		for (long local_3 = 0; local_3 < *(short *)((byte *)g_local_player_assignments + 8); ++local_3)
		{
			s_player_state const *local_6 = 0;
			if (local_3 != NONE && g_scenario_loaded_structure != NONE)
				local_6 = (s_player_state const *)((byte const *)(g_camera_observer_cameras + local_3) + 0xb8);
			vector3f offset;
			vector3d_from_points3d(&local_6->position, &local_20->position, &offset);
			real local_10 = magnitude3d(&offset) * local_6->radius;
			real local_11 = 0.f;
			if (g_cutscene_globals && ((byte *)g_cutscene_globals)[5])
				local_11 = 1.f;
			else if (local_10 > local_1->near_distance && local_1->far_distance > local_10)
			{
				if (local_1->near_fade_range + local_1->near_distance > local_10)
					local_11 = (local_10 - local_1->near_distance) * local_1->near_fade_scale;
				else if (local_10 > local_1->far_distance - local_1->far_fade_range)
					local_11 = (local_1->far_distance - local_10) * local_1->far_fade_scale;
				else
					local_11 = 1.f;
			}
			local_20->distance_fade = MAX(local_20->distance_fade, MAX(local_11, TEST_FIELD_BIT(arg_2->is_in_sky) ? 1.f : 0.f));
		}
	}
	else
		local_20->distance_fade = 1.f;
	*(real *)((byte *)arg_3 + 0x1c) = local_20->distance_fade;
	for (long local_14 = 0; local_14 < child_count; ++local_14)
	{
		s_record_pool *local_15 = g_particle_emitter_pool;
		if (head == NONE)
		{
			long child_index = record_pool_allocate(local_15);
			if (child_index != NONE)
			{
				c_particle_spawn_controller *local_16 = DATUM(local_15, c_particle_spawn_controller, child_index);
				local_16->next_index = NONE;
				local_16->particle_count = 0;
				local_16->first_particle_index = NONE;
				local_16->emission_accumulator = 0.f;
			}
			head = child_index;
			if (head == NONE)
				break;
			c_particle_spawn_controller *local_17 = DATUM(local_15, c_particle_spawn_controller, head);
			/* the salt is read ahead of the division, as particle_location_link_emitter does */
			long const &salt = local_17->salt;
			long const &ordinal = local_17 - (c_particle_spawn_controller *)local_15->data;
			long local_18 = (salt << 16) | ordinal;
			local_17->next_index = NONE;
			if (local_20->first_emitter_index == NONE)
				local_20->first_emitter_index = local_18;
			if (local_20->last_emitter_index != NONE)
				DATUM(local_15, c_particle_spawn_controller, local_20->last_emitter_index)->next_index = local_18;
			local_20->last_emitter_index = local_18;
		}
		c_particle_spawn_controller *local_19 = DATUM(local_15, c_particle_spawn_controller, head);
		local_19->particle_emitter_update_emission(arg_1, arg_2, (s_particle_emitter_offsets *)(local_1->emitters + local_14 * 0xb8), (s_particle_spawn_inputs *)arg_3, arg_4, arg_2->color);
		head = local_19->next_index;
	}
}
