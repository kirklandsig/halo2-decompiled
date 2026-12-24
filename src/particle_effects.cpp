// @flags /O2 /Ob1 /arch:SSE /Gr
// The effects, impact responses and sounds that a single particle starts when it is born, hits something or
// dies. How strong they are depends on the particle's speed.

#include "effects.h"
#include "sound_sources.h"

/* a particle, as far as its velocity; its position is at 0x1c */
struct s_particle_velocity_view
{
	byte unknown00[0x28];
	vector3f vector;
};

/* what a particle hit: the point, the particle's direction of travel, the surface normal and the index of the
   surface material */
struct s_particle_impact
{
	point3f position;
	vector3f direction;
	vector3f normal;
	short index;
};

extern vector3f *g_real_math_down3d;
real vector3f_normalize_or_default(vector3f *v, vector3f const *fallback);
void effect_markers_from_impact(point3f const *point, vector3f const *direction, s_effect_marker *markers, vector3f const *normal);
real particle_get_effect_scale(s_particle_velocity_view const *object);
dword vector3d_compress(vector3f const *vector);
void location_find_for_position(s_location *location, point3f const *point);
long sound_play_at_position(s_sound_position const *position, real scale, long tag_index);

// The strength of what the particle starts: 0 up to a speed of 0.5 units a second, then rising to 1 at a
// speed of 1.5.
// @retail 0x246eb0
real particle_get_effect_scale(s_particle_velocity_view const *object)
{
	real r = (real)sqrt(object->vector.i * object->vector.i + object->vector.j * object->vector.j + object->vector.k * object->vector.k) - 0.5f;
	if (r < 0.f)
	{
		return 0.f;
	}
	if (r > 1.f)
	{
		r = 1.f;
	}
	return r;
}

// Fills in the six effect markers of an impact (effect_markers_from_impact). Without an impact they are taken
// at the particle, with its direction of travel, or down if it does not move, and a normal that points up.
// @retail 0x246f10
void particle_build_effect_markers(s_particle_velocity_view const *particle, s_particle_impact const *impact, s_effect_marker *markers)
{
	if (impact)
		effect_markers_from_impact(&impact->position, &impact->direction, markers, &impact->normal);
	else
	{
		point3f position = *(point3f const *)((byte const *)particle + 0x1c);
		vector3f normal = *g_real_math_up3d;
		vector3f direction = particle->vector;
		vector3f_normalize_or_default(&direction, g_real_math_down3d);
		effect_markers_from_impact(&position, &direction, markers, &normal);
	}
}

// Plays a sound at the particle's position with a scale from its speed. The sound does not move and always
// faces the same way.
// @retail 0x247000
void particle_play_sound(s_particle_velocity_view const *particle, volatile long tag_index)
{
	s_sound_position position;
	position.position = *(point3f const *)((byte const *)particle + 0x1c);
	position.compressed_forward = vector3d_compress(g_real_math_forward3d);
	position.velocity = *g_real_math_zero_vector3d;
	location_find_for_position(&position.location, &position.position);
	real scale = particle_get_effect_scale(particle);
	sound_play_at_position(&position, scale, tag_index);
}

void effect_parameters_set_markers(s_effect_parameters *parameters, long tag_index, long marker_count, s_effect_marker *markers, long mode);
long __stdcall effect_new_from_parameters(s_effect_parameters *parameters);

// Written this way to match the original's code.
#pragma inline_depth(0)

// Starts an effect at the supplied impact or, without one, at the particle. Its speed sets both scales.
// @retail 0x246fa0
void particle_spawn_effect(s_particle_velocity_view const *particle, s_particle_impact const *impact, long tag_index)
{
	s_effect_marker markers[6];
	particle_build_effect_markers(particle, impact, markers);
	real scale = particle_get_effect_scale(particle);
	s_effect_parameters parameters;
	parameters.flags = 0;
	effect_parameters_set_markers(&parameters, tag_index, 6, markers, 0);
	parameters.scale_a = scale;
	parameters.scale_b = scale;
	effect_new_from_parameters(&parameters);
}

#pragma inline_depth(255)

/* The particle's tag interface as far as it is needed here: v12 tells whether the particle always uses the
   first variant of a material's response. */
class c_particle_material_interface
{
public:
	virtual void v0() = 0;
	virtual void v1() = 0;
	virtual void v2() = 0;
	virtual void v3() = 0;
	virtual void v4() = 0;
	virtual void v5() = 0;
	virtual void v6() = 0;
	virtual void v7() = 0;
	virtual void v8() = 0;
	virtual void v9() = 0;
	virtual void v10() = 0;
	virtual void v11() = 0;
	virtual bool v12() = 0;
};

#include "impacts.h"
void material_effects_play(long tag_index, long object_index, long index, long variant, c_surface_material_index material,
	point3f const *point, vector3f const *forward, long effect_value, s_location const *location, real scale);

// Response 10 uses the supplied surface material and the particle's speed. The location lookup uses
// the particle's position even when the impact point differs. Without an impact no response plays.
// @retail 0x247070
void particle_play_material_effects(s_particle_velocity_view const *particle, s_particle_impact const *impact, long definition_index, long tag_index)
{
	s_location location;
	location_find_for_position(&location, (point3f const *)((byte const *)particle + 0x1c));
	if (impact)
	{
		c_particle_material_interface *definition = (c_particle_material_interface *)particle_get_tag_interface(definition_index);
		long variant = definition->v12() ? 0 : NONE;
		short index = impact->index;
		real scale = particle_get_effect_scale(particle);
		material_effects_play(tag_index, NONE, 10, variant, c_surface_material_index(index),
			&impact->position, &impact->normal, (long)&impact->direction, &location, scale);
	}
}

// Starts whatever tag a particle has for an event: an effect, a material response or a sound, by the tag's
// group. Other groups and a tag index of NONE do nothing.
// @retail 0x246e60
void particle_trigger_effect(s_particle_velocity_view const *particle, long definition_index, dword group, long tag_index, s_particle_impact const *impact)
{
	if (tag_index != NONE)
	{
		switch (group)
		{
		case 'effe': particle_spawn_effect(particle, impact, tag_index); break;
		case 'foot': particle_play_material_effects(particle, impact, definition_index, tag_index); break;
		case 'snd!': particle_play_sound(particle, tag_index); break;
		}
	}
}
