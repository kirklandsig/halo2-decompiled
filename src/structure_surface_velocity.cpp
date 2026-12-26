// @flags /O2 /arch:SSE /Gr
/* The movement of level surfaces like conveyor belts, taken from how their shader scrolls. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "render_lights_shadows_sky.h"
#include "structure_surface_velocity.h"
#include "structure_geometry.h"

// The surface moves against the scroll of its shader along the two axes of its material. Returns false if the shader
// does not scroll. index is that of the surface material in the structure bsp.
// @retail 0x181db0
bool structure_get_surface_velocity(long index, vector3f *result)
{
	s_tag_block_entry *entry = &g_loaded_level_section->entries[index];
	s_structure_bsp_tag *bsp = g_loaded_level_section;
	bool valid = false;
	if (entry->scroll_axes_index != NONE && bsp->scroll_axes_count > entry->scroll_axes_index)
	{
		s_surface_scroll_axes *axes = &bsp->scroll_axes[entry->scroll_axes_index];
		real first, second;
		valid = shader_get_scroll_speeds(entry->shader_tag_index, 0, &first, &second);
		if (!valid)
			valid = shader_get_scroll_speeds(entry->shader_tag_index, 1, &first, &second);
		if (valid)
		{
			first = 0.0f - first;
			vector3f a, b;
			a.i = axes->first.i * first;
			a.j = axes->first.j * first;
			a.k = axes->first.k * first;
			second = 0.0f - second;
			b.i = axes->second.i * second;
			b.j = axes->second.j * second;
			b.k = axes->second.k * second;
			result->i = b.i + a.i;
			result->j = b.j + a.j;
			result->k = b.k + a.k;
		}
	}
	return valid;
}
