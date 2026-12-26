// @flags /O2 /Ob1 /arch:SSE /Gr
// Starts effects, material responses and sounds for particle events. Both particle tag interfaces
// supply impact and death effects but return NONE for birth effects.
// On impact the direction comes from before the bounce and the speed from after it.

#include "tag_groups.h"
#include "effects.h"
#include "sound_sources.h"
#include "particle_effects.h"
#include "particle_records.h"
#include "vector_basis_and_quaternion.h"
#include "vector_magnitudes.h"
#include "effect_instances.h"
#include "vector3d_compression.h"
#include "structure_location.h"
#include "sound_play_requests.h"
#include "material_impact_response.h"
#include "impacts.h"
#include "particle_tag_interface.h"

enum
{
	/* Particles use event 10. Items add their impact sound size to 10, using the smaller size against another object. */
	k_particle_material_response = 10,
	_particle_first_material_variant = 0,
	_effect_creation_default = 0,
};

#define k_particle_effect_speed_threshold 0.5f

// Returns the effect scale for the particle's current speed. The scale is zero up to 0.5 world units
// per second, rises linearly to 1 at 1.5 and stays at 1 above that speed.
// @retail 0x246eb0
real particle_get_effect_scale(s_particle_datum const *particle)
{
	real scale = (real)sqrt(particle->velocity.i * particle->velocity.i + particle->velocity.j * particle->velocity.j +
		particle->velocity.k * particle->velocity.k) - k_particle_effect_speed_threshold;
	if (scale < 0.f)
	{
		return 0.f;
	}
	if (scale > 1.f)
	{
		scale = 1.f;
	}
	return scale;
}

// Builds the effect markers from the impact. Without a hit, uses the particle's position and direction of
// travel with an upward normal. A stationary particle points down.
// @retail 0x246f10
void particle_build_effect_markers(s_particle_datum const *particle, s_particle_impact const *impact, s_effect_marker *markers)
{
	if (impact)
		effect_markers_from_impact(&impact->position, &impact->direction, markers, &impact->normal);
	else
	{
		point3f position = particle->position;
		vector3f normal = *g_real_math_up3d;
		vector3f direction = particle->velocity;
		vector3f_normalize_or_default(&direction, g_real_math_down3d);
		effect_markers_from_impact(&position, &direction, markers, &normal);
	}
}

// Plays a sound at the particle's position with a scale from its speed. The sound does not move and always
// faces the same way.
// @retail 0x247000
void particle_play_sound(s_particle_datum const *particle, volatile long tag_index)
{
	s_sound_position position;
	position.position = particle->position;
	position.compressed_forward = vector3d_compress(g_real_math_forward3d);
	position.velocity = *g_real_math_zero_vector3d;
	location_find_for_position(&position.location, &position.position);
	real scale = particle_get_effect_scale(particle);
	// The volatile parameter matches the original's code.
	sound_play_at_position(&position, scale, tag_index);
}

// Keep the local helper calls out of line to match the original's code.
#pragma inline_depth(0)

// Starts an effect at the supplied impact or, without one, at the particle. Its speed sets both scales.
// @retail 0x246fa0
void particle_spawn_effect(s_particle_datum const *particle, s_particle_impact const *impact, long tag_index)
{
	s_effect_marker markers[k_impact_marker_count];
	particle_build_effect_markers(particle, impact, markers);
	real scale = particle_get_effect_scale(particle);
	s_effect_parameters parameters;
	parameters.flags = 0;
	effect_parameters_set_markers(&parameters, tag_index, k_impact_marker_count, markers, _effect_creation_default);
	parameters.scale_a = scale;
	parameters.scale_b = scale;
	effect_new_from_parameters(&parameters);
}

#pragma inline_depth(255)

// Plays the material response for the surface the particle hit. Without an impact there is no response.
// Uses the particle's position for the level location. The particle's speed scales only the sounds.
// @retail 0x247070
void particle_play_material_effects(s_particle_datum const *particle, s_particle_impact const *impact,
	long particle_tag_index, long tag_index)
{
	s_location location;
	location_find_for_position(&location, &particle->position);
	if (impact)
	{
		c_particle_tag_interface *definition = particle_get_tag_interface(particle_tag_index);
		long variant = definition->uses_first_material_variant() ? _particle_first_material_variant : NONE;
		short material_index = impact->material_index;
		real scale = particle_get_effect_scale(particle);
		material_effects_play(tag_index, NONE, k_particle_material_response, variant, c_surface_material_index(material_index),
			&impact->position, &impact->normal, (long)&impact->direction, &location, scale);
	}
}

// Starts whatever tag a particle has for an event: an effect, a material response or a sound, by the tag's
// group. Other groups and a tag index of NONE do nothing.
// @retail 0x246e60
void particle_trigger_effect(s_particle_datum const *particle, long particle_tag_index, dword group, long tag_index,
	s_particle_impact const *impact)
{
	if (tag_index != NONE)
	{
		switch (group)
		{
		case _tag_code_effect:
			particle_spawn_effect(particle, impact, tag_index);
			break;
		case _tag_code_material_effects:
			particle_play_material_effects(particle, impact, particle_tag_index, tag_index);
			break;
		case _tag_code_sound:
			particle_play_sound(particle, tag_index);
			break;
		}
	}
}
