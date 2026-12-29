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
	k_light_sample_supplied_direction_flag = 4,  /* one ray along a given vector instead of 10 units down */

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
	_light_sample_without_surface = 2,  /* No usable triangle. The ray and collision samplers also return
	                                      this if baked lighting is missing or does not match the level.
	                                      The sky sampler returns it without a sky model or tag.
	                                      The ray and collision searches exclude models
	                                      that lack the data needed to calculate light transfer. */
	_light_sample_from_small_bitmap = 3,  /* the lightmap is not loaded in full size yet */
};

struct s_light_sample;
union point3f;
struct s_lighting_record;
struct s_collision_test_result;
struct color3f;

/* For an object whose lighting no tag sets: how steeply its main light can fall, and how far its second light is
   turned. The second is in degrees. The first goes to cos as it stands, so its 15 counts as radians. */
extern real g_object_lighting_steepness_limit;
extern real g_object_lighting_fill_turn_degrees;

/* Traces rays from point, samples the light where one meets a surface and returns an e_light_sample_result.
   Each ray starts a thousandth of its length behind point, so that a surface at point counts.
   One ray goes 10 units down or, if its flag is set, along the vector at supplied_direction_address. Five-ray
   mode overrides both. It tries the next ray only after _light_sample_without_surface.
   Rays ignore object_index and can go on through a two-sided surface that gives no triangle.
   Without hits_objects they can meet the level, scenery and machines. With it they can meet objects of any
   type, but only those with lightmap models, and that holds for scenery and machines too. Lightmap models are
   a collision model and a render model with vertex lighting weights and section triangle lookup tables.
   Scenery supplies light only under _scenery_lightmap_policy_without_entry. A ray that meets such scenery or a
   machine without lightmap models is traced again against the level alone. */
long __stdcall surface_lighting_trace_rays(
	long flags, long object_index, bool hits_objects, s_light_sample *sample, long supplied_direction_address,
	point3f const *point);

/* Samples the light at a collision and returns an e_light_sample_result. hit points to an
   s_collision_test_result. For an object without lightmap models, the search tries the level within
   one unit below the point. Scenery whose lightmap policy is not _scenery_lightmap_policy_without_entry
   gets neither search. Returns _light_sample_without_surface if no triangle is found. */
long __fastcall surface_lighting_sample_collision(void *hit, s_light_sample *sample);

/* Samples light at the center of the object's bounds. Unlike e_light_sample_result, one means
   success and zero means failure. Missing or mismatched baked lighting gives one and leaves the sample
   unchanged. So does a surface that skips lightmapping if the first trace hits it and hits_objects is false.
   Once the first trace has failed, only light from the sky gives one. Hovering or flying vehicles and flying
   bipeds and creatures can take it, and it replaces what the sample holds. If the first trace had five rays,
   a single ray goes down before that. It can fill the sample, but alone it still gives zero. If the last trace
   finds only a small bitmap, the sky is not tried. */
long __fastcall object_lighting_sample_environment(long object_index, bool hits_objects, s_light_sample *sample);

/* Turns a light sample into the ambient color, the two lights and the shadow that an object is drawn with.
   takes_several_samples has no effect. */
void __fastcall object_lighting_build_record(
	long object_type, s_light_sample const *sample, long takes_several_samples, s_lighting_record *record);

/* Writes the lightmap color at a collision or black and always returns false.
   The decal creation code therefore never uses the color. Even a collision on a lit surface can give black:
   the lookup of its triangle never sets object_index, and the color is read only if that field happens
   to hold NONE. */
bool __stdcall lightmap_get_collision_color(s_collision_test_result const *hit, color3f *out);

#endif
