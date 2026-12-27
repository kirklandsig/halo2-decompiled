/* Samples light at a surface or around an object and builds the lights used to draw it.
   It also looks up the lightmap color where a decal lands.
   The level's own light is baked, calculated when the level was made. The lightmap bitmaps
   or vertex colors store that light. */

#ifndef OBJECT_SURFACE_LIGHTING_H
#define OBJECT_SURFACE_LIGHTING_H

#include "base_definitions.h"

enum
{
	k_light_sample_several_rays_flag = 1,  /* five rays, 10 units to each side and 40 down */
	k_light_sample_waits_for_bitmaps_flag = 2,  /* Wait for full-size lightmap and level material bitmaps. Object material bitmaps ignore this flag. */
	k_light_sample_supplied_direction_flag = 4,

	/* The bits that ask for several rays, in the flags of an object and in those of its definition */
	_object_takes_several_light_samples_bit = 13,
	_object_definition_takes_several_light_samples_bit = 1,
};

enum e_light_sample_result
{
	_light_sample_taken = 0,  /* A level surface that skips lightmapping also gives this result.
	                             With hits_objects true it gives a gray sample pointing down.
	                             Otherwise it leaves the sample untouched. The collision sampler
	                             always uses this second behavior for such a surface. */
	_light_sample_not_loaded = 1,  /* The lightmap, vertex colors or light transfer could not be sampled.
	                                  Light transfer is lighting calculated for an object this frame.
	                                  If transfer fails, mesh colors can still fill the sample. */
	_light_sample_without_surface = 2,  /* No usable triangle. The ray and collision searches exclude models
	                                      that lack the data needed to calculate light transfer. */
	_light_sample_from_small_bitmap = 3,  /* the lightmap is not loaded in full size yet */
};

struct s_light_sample;
union point3f;
struct s_lighting_record;
struct s_collision_test_result;
struct color3f;

/* For an object whose lighting no tag sets: how steeply its main light can fall, and how far its second light is
   turned. Only the second converts from degrees. The first goes straight to cos. */
extern real g_object_lighting_steepness_limit;
extern real g_object_lighting_fill_turn_degrees;

/* Traces rays from point to find a lightmap triangle and returns an e_light_sample_result.
   The trace can skip objects without lightmap models and retry a two-sided surface.
   An object has lightmap models if it has both a collision model and a render model,
   and the render model has vertex lighting weights and section triangle lookup tables.
   The trace goes 10 units down or follows the vector at supplied_direction_address when requested. The five-ray flag overrides both
   and stops at the first result other than _light_sample_without_surface. Rays ignore object_index. They can hit scenery and
   machines even with hits_objects false. Set it to include other object types with lightmap models. */
long __stdcall surface_lighting_trace_rays(
	long flags, long object_index, bool hits_objects, s_light_sample *sample, long supplied_direction_address,
	point3f const *point);

/* Samples the light at a collision and returns an e_light_sample_result. hit points to an
   s_collision_test_result. For an object without lightmap models, the search tries the level within
   one unit below the point. Scenery excluded by its lightmap policy skips that search too.
   Returns _light_sample_without_surface if no triangle is found. */
long __fastcall surface_lighting_sample_collision(void *hit, s_light_sample *sample);

/* Samples the light at the center of an object's bounds and returns one on success or zero on failure.
   This differs from e_light_sample_result above. Without matching baked lighting it returns one and leaves
   the sample untouched, as does a surface that skips lightmapping when hits_objects is false.
   After a failed five-ray test only a sky sample can restore success, even if the fallback ray hits
   a lit surface. */
long __fastcall object_lighting_sample_environment(long object_index, bool hits_objects, s_light_sample *sample);

/* Turns a light sample into the ambient color, the two lights and the shadow that an object is drawn with.
   takes_several_samples has no effect. */
void __fastcall object_lighting_build_record(
	long object_type, s_light_sample const *sample, long takes_several_samples, s_lighting_record *record);

/* Writes the lightmap color at a collision or black and always returns false.
   The decal creation code therefore never uses the color. */
bool __stdcall lightmap_get_collision_color(s_collision_test_result const *hit, color3f *out);

#endif
