// @flags /O2 /Gr /arch:SSE
/* Chooses an object's detail level and overlay effects for the current view. Shields and camouflage
   can supply overlays. A model can also name an object function, a value that sets the strength
   of another overlay when positive. A batch groups the models to draw together, such as the
   first-person arms and weapons. */
#include "object_kinds.h"
#include "model_tag.h"
#include "render_model_tag.h"
#include "unit_record.h"
#include "base_definitions.h"
#include "object_tag_definitions.h"
#include "render_globals_definition.h"
#include "object_datum.h"
#include "globals.h"
#include "render_view_storage.h"
#include "object_render_setup.h"
#include "render_lights_shadows_sky.h"
#include "object_queries.h"
#include "render_visibility_lists.h"
#include "geometry_cache.h"
#include "object_function_lookup.h"
#include "first_person_render_models.h"
#include "value_limits.h"

enum
{
	k_first_person_detail_level = 4,
	k_light_transfer_detail_limit = 4,
	k_fixed_detail_level = k_render_model_level_count - 1,
	k_model_always_camouflaged = 1,
	_model_empty_camouflage_bounds_bit = 1,
	_model_unbounded_camouflage_bit = 2
};

#define k_detail_override_distance_scale 0.3f
#define k_body_depleted_distance_scale 1.7f
#define k_model_camouflage_strength 0.99f

// Chooses the detail level and sets the flags and overlays for an object's render batch. It also sets
// the sort levels that order the transparent parts. Returns the number of models to draw, or zero for
// a hidden object or missing model. object_render_batch_prepare then fills the rest of the batch with
// the models and their sections. Nonzero query_mode (light and shadow queries) skips vertex lighting
// and all overlays except camouflage.
// @retail 0x4bcc0
short object_render_batch_setup(byte *batch_storage, long object_index, real distance, long query_mode,
	bool *uses_first_person_models, bool ignores_first_person, signed char *detail_level)
{
	s_object_render_batch *batch = (s_object_render_batch *)batch_storage;
	short model_count = 0;

	// Only a visible object can use the cached first-person models.
	batch->flags = 0;
	bool visible = false;
	bool is_first_person_unit = false;
	if (!object_or_parent_hidden(object_index))
	{
		visible = true;
		is_first_person_unit = object_index == g_first_person_render_models.object_index;
	}
	// The pointer is required in spite of this test. A visible object reads it again below.
	if (uses_first_person_models)
		*uses_first_person_models = is_first_person_unit;
	if (visible)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		s_object_definition *definition =
			(s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
		if (ignores_first_person)
			*uses_first_person_models = false;
		long model_index = definition->model_tag_index;
		if (model_index != NONE)
		{
			s_model_tag_view *model =
				(s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;
			model_count = object_get_render_model_count(object_index, *uses_first_person_models);
			if (model_count > 0)
			{
				// Acquire vertex lighting before clamping the detail level, where it overrides the split-screen limit.
				if (!query_mode)
				{
					long render_model_index = model->render_model_index;
					if (render_model_index != NONE)
					{
						s_render_model_tag_view *render_model =
							(s_render_model_tag_view *)g_tag_instances[render_model_index & k_tag_index_mask].bytes;
						if (render_model->light_transfer_count > 0)
						{
							s_light_transfer_definition *blocks = render_model->light_transfer;
							if (geometry_cache_block_acquire(&blocks->block, k_geometry_block_read_and_wait))
								batch->flags |= k_render_batch_light_transfer_flag;
						}
					}
				}

				// First-person models use level 4. Other models use fixed level 5 or a distance that
				// shrinks for a view with a detail override and grows for an object with depleted health.
				*detail_level = *uses_first_person_models ? k_first_person_detail_level : NONE;
				if (!*uses_first_person_models)
				{
					bool fixed_level = TEST_FIELD_BIT((object->object_flags >> _object_never_fades_bit) & 1);
					// The object and model tags are looked up again after the cache call
					// to match the original's code.
					s_object_definition *object_definition =
						(s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
					s_model_tag_view const *model_data =
						(s_model_tag_view const *)g_tag_instances[object_definition->model_tag_index & k_tag_index_mask].bytes;
					if (g_render_view_storage.uses_detail_override)
						distance *= k_detail_override_distance_scale;
					if (!fixed_level)
					{
						if (TEST_FIELD_BIT(object->body_depleted))
							distance *= k_body_depleted_distance_scale;
						real fraction;
						*detail_level = (signed char)object_choose_detail_level(object_index, distance,
							&model_data->distance_settings, &fraction);
						long maximum = (batch->flags & k_render_batch_light_transfer_flag)
							? k_light_transfer_detail_limit : g_render_object_detail_level_limit;
						*detail_level = (signed char)PIN(*detail_level, 0, maximum);
					}
					else
						*detail_level = k_fixed_detail_level;
				}

				if (*detail_level != NONE)
				{
					// A model can supply camouflage even when the unit has none.
					bool camouflaged = false;
					if (model->camouflage_flags & k_model_always_camouflaged)
					{
						batch->flags |= k_render_batch_camouflage_flag | k_render_batch_always_camouflaged_flag;
						batch->overlays.camouflage_material = render_globals_get()->default_material.tag_index;
						batch->overlays.camouflage_strength = k_model_camouflage_strength;
						camouflaged = true;
					}
					else
					{
						s_unit_record *unit = (s_unit_record *)OBJECT_DATUM_AT(object_index);
						if (((1 << unit->object_type) & k_object_unit_mask) && unit->camouflage_strength > 0.0f)
						{
							batch->flags |= k_render_batch_camouflage_flag;
							batch->overlays.camouflage_material = render_globals_get()->default_material.tag_index;
							batch->overlays.camouflage_strength = unit->camouflage_strength;
							camouflaged = true;
						}
					}

					// The renderer uses these bounds to test whether depth groups overlap on screen.
					// Unbounded covers the whole screen and empty covers none of it.
					// First-person camouflage always requests unbounded bounds.
					if (camouflaged)
					{
						bool unbounded = (bool)((model->camouflage_flags >> _model_unbounded_camouflage_bit) & 1);
						bool empty_bounds = (bool)((model->camouflage_flags >> _model_empty_camouflage_bounds_bit) & 1);
						if (*uses_first_person_models)
						{
							unbounded = true;
							empty_bounds = false;
						}
						if (unbounded)
							batch->flags |= k_render_batch_unbounded_flag;
						else
							batch->flags &= ~k_render_batch_unbounded_flag;
						if (empty_bounds)
							batch->flags |= k_render_batch_empty_bounds_flag;
						else
							batch->flags &= ~k_render_batch_empty_bounds_flag;
					}

					// Only camera queries add shield and function-driven overlays.
					if (!query_mode)
					{
						if (object->recent_shield_damage > 0.0f && model->damage_info_count > 0)
						{
							s_damage_info *materials = model->damage_info;
							long tag = *uses_first_person_models
								? materials->first_person_shield_hit_material : materials->shield_hit_material;
							if (tag != NONE)
							{
								batch->flags |= k_render_batch_shield_hit_flag;
								batch->overlays.shield_hit_material = tag;
								batch->overlays.shield_hit_strength = object->shield_vitality;
							}
						}
						if (object->shield_vitality > 1.0f && model->damage_info_count > 0)
						{
							s_damage_info *materials = model->damage_info;
							long tag = *uses_first_person_models
								? materials->first_person_overcharge_material : materials->overcharge_material;
							if (tag != NONE)
							{
								batch->flags |= k_render_batch_overcharge_flag;
								batch->overlays.overcharge_material = tag;
								// As in the original, this is negative. visible_geometry_add clamps the opacity to zero.
								batch->overlays.overcharge_strength = 1.0f - object->shield_vitality;
							}
						}

						if (model->function_overlay_material != NONE)
						{
							real overlay_strength = 0.0f;
							if (object_find_named_value(object_index, model->overlay_function_name, &overlay_strength) &&
								overlay_strength > 0.0f)
							{
								batch->flags |= k_render_batch_function_overlay_flag;
								batch->overlays.function_material = model->function_overlay_material;
								batch->overlays.function_strength = overlay_strength;
							}
						}
					}
				}
				else
					model_count = 0;
			}

			object_get_variant_sort_levels(object_index, (s_object_render_batch *)batch_storage, model_count);
		}
	}
	return model_count;
}
