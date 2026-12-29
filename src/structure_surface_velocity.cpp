// @flags /O2 /arch:SSE /Gr
/* The movement of level surfaces like conveyor belts, taken from how their shader scrolls. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "render_lights_shadows_sky.h"
#include "structure_surface_velocity.h"
#include "structure_geometry.h"

// Writes the surface velocity to result and returns true if the material has usable axes and an offset curve.
// The axes are the directions on the surface in which the texture coordinates U and V scroll. They are usable if
// scroll_axes_index names an entry of the BSP. An offset curve is the shader's curve that shifts a texture along
// U or V over time.
// The surface moves opposite the shader's U and V scroll along the material axes. Try the second
// bitmap only if the first has neither offset curve. A curve with zero speed still counts.
// Returns false without usable axes or curves and leaves result untouched.
// @retail 0x181db0
bool structure_get_surface_velocity(long material_index, vector3f *result)
{
	s_collision_material_entry *entry = &g_loaded_level_section->collision_materials[material_index];
	s_structure_bsp_tag *bsp = g_loaded_level_section;
	bool valid = false;
	if (entry->scroll_axes_index != NONE && bsp->scroll_axes_count > entry->scroll_axes_index)
	{
		s_surface_scroll_axes *axes = &bsp->scroll_axes[entry->scroll_axes_index];
		real u_speed, v_speed;
		valid = shader_get_scroll_speeds(entry->shader_tag_index, 0, &u_speed, &v_speed);
		if (!valid)
			valid = shader_get_scroll_speeds(entry->shader_tag_index, 1, &u_speed, &v_speed);
		if (valid)
		{
			u_speed = 0.0f - u_speed;
			vector3f u_velocity, v_velocity;
			u_velocity.i = axes->u.i * u_speed;
			u_velocity.j = axes->u.j * u_speed;
			u_velocity.k = axes->u.k * u_speed;
			v_speed = 0.0f - v_speed;
			v_velocity.i = axes->v.i * v_speed;
			v_velocity.j = axes->v.j * v_speed;
			v_velocity.k = axes->v.k * v_speed;
			result->i = v_velocity.i + u_velocity.i;
			result->j = v_velocity.j + u_velocity.j;
			result->k = v_velocity.k + u_velocity.k;
		}
	}
	return valid;
}
