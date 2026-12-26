/* Samples light at a surface or around an object and builds the lights used to draw it.
   Also walks the riders of a unit and updates its aim, weapons and animation sound. */

#ifndef OBJECT_SURFACE_LIGHTING_H
#define OBJECT_SURFACE_LIGHTING_H

#include "base_definitions.h"

enum
{
	k_light_sample_several_rays_flag = 1,  /* five rays, 10 units to each side and 40 down */
	k_light_sample_waits_for_bitmaps_flag = 2,  /* until they are loaded in full size */
	k_light_sample_supplied_direction_flag = 4,

	/* The bits that ask for several rays, in the flags of an object and in those of its definition */
	_object_takes_several_light_samples_bit = 13,
	_object_definition_takes_several_light_samples_bit = 1,
};

enum e_light_sample_result
{
	_light_sample_taken = 0,  /* also returned for a level surface that skips lightmapping */
	_light_sample_not_loaded = 1,  /* the lightmap, vertex colors or light transfer could not be sampled */
	_light_sample_without_surface = 2,  /* mesh colors alone can fill the sample and still give this result */
	_light_sample_from_small_bitmap = 3,  /* the lightmap is not loaded in full size yet */
};

struct s_light_sample;
union point3f;
struct s_lighting_record;
struct s_collision_test_result;
struct color3f;

/* Without tag settings the primary limit goes straight to cos. Only the fill angle converts from degrees. */
extern real g_object_lighting_steepness_limit;
extern real g_object_lighting_fill_turn_degrees;

/* Returns an e_light_sample_result. Traces 10 units down, or along the vector at supplied_direction
   if requested. The five-ray flag overrides both and stops at the first result other than
   _light_sample_without_surface. Rays ignore object_index. They can hit scenery and machines even
   with hits_objects false. Set it to include other object types with lightmap models. */
long __stdcall surface_lighting_trace_rays(
	long flags, long object_index, bool hits_objects, s_light_sample *sample, long supplied_direction,
	point3f const *point);

/* hit points to an s_collision_test_result. Returns an e_light_sample_result, or
   _light_sample_without_surface if the collision supplies no triangle. */
long __fastcall surface_lighting_sample_collision(void *hit, s_light_sample *sample);

/* Samples at the bounds center. Returns one for a good sample or when there is no matching baked
   lighting, in which case the sample stays untouched. After a failed five-ray test only a sky sample
   can restore success, even if the fallback ray hits a lit surface. */
long __fastcall object_lighting_sample_environment(long object_index, bool hits_objects, s_light_sample *sample);

/* Turns a light sample into the ambient color, the two lights and the shadow that an object is drawn with.
   takes_several_samples has no effect. */
void __fastcall object_lighting_build_record(
	long object_type, s_light_sample const *sample, long takes_several_samples, s_lighting_record *record);

/* Gives the lightmap color at a collision, or black. It always returns false, so its caller, the creation
   of decals, never uses the color. */
bool __stdcall lightmap_get_collision_color(s_collision_test_result const *hit, color3f *out);

#endif
