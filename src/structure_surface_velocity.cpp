// @flags /O2 /arch:SSE /Gr

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "render_lights_shadows_sky.h"
#include "structure_surface_velocity.h"

struct s_motion_entry
{
	byte field_0[0xa];
	short basis_index;
	byte field_c[4];
	long tag_index;
};

struct s_motion_basis
{
	vector3f first;
	vector3f second;
};

struct s_motion_globals_view
{
	byte field_0[0x10];
	s_motion_entry *entries;
	byte field_14[0xb4 - 0x14];
	long basis_count;
	s_motion_basis *bases;
};

// The surface moves opposite the shader scroll along each material basis vector.
// @retail 0x181db0
bool structure_get_surface_velocity(long index, vector3f *result)
{
	s_motion_entry *entry = &((s_motion_globals_view *)g_loaded_level_section)->entries[index];
	s_motion_globals_view *globals = (s_motion_globals_view *)g_loaded_level_section;
	bool valid = false;
	if (entry->basis_index != NONE && globals->basis_count > entry->basis_index)
	{
		s_motion_basis *basis = &globals->bases[entry->basis_index];
		real first, second;
		valid = shader_get_scroll_speeds(entry->tag_index, 0, &first, &second);
		if (!valid)
			valid = shader_get_scroll_speeds(entry->tag_index, 1, &first, &second);
		if (valid)
		{
			first = 0.0f - first;
			vector3f a, b;
			a.i = basis->first.i * first;
			a.j = basis->first.j * first;
			a.k = basis->first.k * first;
			second = 0.0f - second;
			b.i = basis->second.i * second;
			b.j = basis->second.j * second;
			b.k = basis->second.k * second;
			result->i = b.i + a.i;
			result->j = b.j + a.j;
			result->k = b.k + a.k;
		}
	}
	return valid;
}
