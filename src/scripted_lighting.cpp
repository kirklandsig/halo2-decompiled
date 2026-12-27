// @flags /O2 /Ob1 /arch:SSE /Gr
/* The two lights of the lighting that a script gives to objects. object_set_uses_scripted_lighting turns it on. */

#include "angles.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include <xmmintrin.h>
#include "object_drawing_state.h"
#include <math.h>

PRIVATE __forceinline void vector3f_negate(vector3f const *vector, vector3f *result)
{
	result->i = 0.0f - vector->i;
	result->j = 0.0f - vector->j;
	result->k = 0.0f - vector->k;
}

// Sets the second light of the scripted lighting. The angles are in degrees and point to the light, so the reverse of the
// direction they give is stored.
// @retail 0xbc070
void __stdcall scripted_lighting_set_secondary_light(real pitch, real yaw, real red, real green, real blue)
{
	s_lighting_record *lighting = SCRIPTED_LIGHTING_GET();
	real vertical = pitch * k_radians_per_degree;
	real horizontal = yaw * k_radians_per_degree;
	lighting->secondary_direction.i = (real)(cos(horizontal) * cos(vertical));
	lighting->secondary_direction.j = (real)(sin(horizontal) * cos(vertical));
	lighting->secondary_direction.k = (real)sin(vertical);
	vector3f_negate(&lighting->secondary_direction, &lighting->secondary_direction);
	real_point3d_set((point3f *)&lighting->secondary_color, red, green, blue);
}

// Sets the first light of the scripted lighting in the same way. Shadows fall in its direction.
// @retail 0xbbfc0
void __stdcall scripted_lighting_set_primary_light(real pitch, real yaw, real red, real green, real blue)
{
	s_lighting_record *lighting = SCRIPTED_LIGHTING_GET();
	real vertical = pitch * k_radians_per_degree;
	real horizontal = yaw * k_radians_per_degree;
	lighting->primary_direction.i = (real)(cos(horizontal) * cos(vertical));
	lighting->primary_direction.j = (real)(sin(horizontal) * cos(vertical));
	lighting->primary_direction.k = (real)sin(vertical);
	vector3f_negate(&lighting->primary_direction, &lighting->primary_direction);
	real_point3d_set((point3f *)&lighting->primary_color, red, green, blue);
	lighting->shadow_direction = lighting->primary_direction;
	lighting->direction_length = 0.8f;
	lighting->shadow_intensity = 0.8f;
	lighting->unused_lighting_value = NONE;
}
