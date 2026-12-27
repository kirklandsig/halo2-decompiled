// @flags /O2 /arch:SSE /Gr
/* Limits each fog layer, blends the layers by the viewer's depth and chooses how to draw them.
   The first two layers thicken with distance. The third has the same amount at every distance.
   Plane fog fills one side of a plane or an entire region. It mixes with the third layer to make flat fog.
   Start with fog_state_compute_for_view in fog_view_state.cpp. It calls fog_state_validate_layers,
   fog_state_blend_by_plane_depth, fog_state_validate_sheets and fog_state_choose_mode in that order. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "fog_state.h"
#include "shader_external_vector.h"
#include "resource_requests.h"
#include "fog_records.h"
#include "value_limits.h"

/* A view of consecutive fields in s_fog_state. Only the first two layers use start and end.
   For plane fog and the third layer, fog_state_choose_mode and fog_state_validate_layers
   use this view only for color and amount to match the original's code. */
struct s_fog_layer
{
	color3f color;
	real amount;
	real start;
	real end;
};
#define FOG_LAYER(fog, name) (*(s_fog_layer *)&(fog)->name##_color)

/* Layer amounts at or below the lower threshold vanish. Those above the upper threshold become opaque.
   The lower threshold also sets the minimum gap between the start and end of a distance range. */
#define k_fog_nearly_zero 0.0001f
#define k_fog_nearly_one 0.9999f

#define k_fog_fade_start_fraction 0.125f

/* With the fallback fade the first two layers fade back in from 1023 to 1024 units above the plane. */
#define k_fog_fallback_fade_start 1023.0f
#define k_fog_fallback_fade_end 1024.0f

// Limits the colors, amounts and distances of the fog sheets (textures that drift over the view), and clears them
// if they do not show.
// Keeps the sheet tag.
// @retail 0x130bb0
void fog_state_validate_sheets(s_fog_state *fog)
{
	if (fog->sheets_tag_index != NONE && fog->maximum_sheet_amount > k_fog_nearly_zero &&
		fog->sheet_end_distance > k_fog_nearly_zero)
	{
		real nearest_end_distance;

		fog->sheet_color.red = PIN(fog->sheet_color.red, 0.0f, 1.0f);
		fog->sheet_color.green = PIN(fog->sheet_color.green, 0.0f, 1.0f);
		fog->sheet_color.blue = PIN(fog->sheet_color.blue, 0.0f, 1.0f);
		fog->secondary_sheet_color.red = PIN(fog->secondary_sheet_color.red, 0.0f, 1.0f);
		fog->secondary_sheet_color.green = PIN(fog->secondary_sheet_color.green, 0.0f, 1.0f);
		fog->secondary_sheet_color.blue = PIN(fog->secondary_sheet_color.blue, 0.0f, 1.0f);
		fog->minimum_sheet_amount = PIN(fog->minimum_sheet_amount, 0.0f, 1.0f);
		fog->maximum_sheet_amount = PIN(fog->maximum_sheet_amount, fog->minimum_sheet_amount, 1.0f);
		nearest_end_distance = fog->sheet_start_distance + k_fog_nearly_zero;
		fog->sheet_end_distance =
			nearest_end_distance > fog->sheet_end_distance ? nearest_end_distance : fog->sheet_end_distance;
		if (fog->maximum_sheet_amount > k_fog_nearly_one)
		{
			fog->maximum_sheet_amount = 1.0f;
		}
	}
	else
	{
		fog->maximum_sheet_amount = 0.0f;
	}

	if (fog->maximum_sheet_amount == 0.0f)
	{
		// The shader exposes g_color_opaque_black as a vector after alpha.
		// The pointer load matches the original code.
		color3f const *black = &((color4f const *)g_color_argb_black)->rgb;

		fog->sheet_color = *black;
		fog->secondary_sheet_color = *black;
		fog->minimum_sheet_amount = 0.0f;
		fog->maximum_sheet_amount = 0.0f;
		fog->sheet_start_distance = 0.0f;
		fog->sheet_end_distance = 0.0f;
	}
}

// Returns the e_fog_mode that tells the renderer how to draw the view's fog.
// At full depth with both distance layers faded out, an empty layer can draw the plane fog.
// Opaque plane fog can also replace a layer that starts at or beyond the greater of the
// plane's full distance and full depth. When a layer takes over, the function clears
// the plane amount and viewer depth and sets layers_fraction to 1 so the layer shows in full.
// @retail 0x130de0
long fog_state_choose_mode(s_fog_state *fog)
{
	long result;

	if (FOG_LAYER(fog, plane).amount > 0.0f)
		result = _fog_mode_plane;
	else if (FOG_LAYER(fog, first_layer).amount > 0.0f || FOG_LAYER(fog, second_layer).amount > 0.0f)
		result = _fog_mode_layers;
	else if (FOG_LAYER(fog, third_layer).amount > 0.0f)
		result = _fog_mode_flat;
	else
		result = _fog_mode_none;

	// At full depth an empty layer can draw the plane fog.
	if (result == _fog_mode_plane && fog->plane_viewer_depth == 1.0f && fog->layers_fraction == 0.0f)
	{
		if (FOG_LAYER(fog, first_layer).amount == 0.0f)
		{
			result = _fog_mode_plane_as_first_layer;
			FOG_LAYER(fog, first_layer).color = FOG_LAYER(fog, plane).color;
			FOG_LAYER(fog, first_layer).amount = FOG_LAYER(fog, plane).amount;
			FOG_LAYER(fog, first_layer).start = fog->plane_start_distance;
			FOG_LAYER(fog, first_layer).end = fog->plane_full_distance;
		}
		else if (FOG_LAYER(fog, second_layer).amount == 0.0f)
		{
			result = _fog_mode_plane_as_second_layer;
			FOG_LAYER(fog, second_layer).color = FOG_LAYER(fog, plane).color;
			FOG_LAYER(fog, second_layer).amount = FOG_LAYER(fog, plane).amount;
			FOG_LAYER(fog, second_layer).start = fog->plane_start_distance;
			FOG_LAYER(fog, second_layer).end = fog->plane_full_distance;
		}
		else if (FOG_LAYER(fog, plane).amount == 1.0f)
		{
			// An opaque plane can also replace a layer hidden beyond it.
			real opaque_distance = fog->plane_full_distance > fog->plane_full_depth ?
				fog->plane_full_distance : fog->plane_full_depth;
			if (FOG_LAYER(fog, first_layer).start >= opaque_distance)
			{
				result = _fog_mode_plane_as_first_layer;
				FOG_LAYER(fog, first_layer).color = FOG_LAYER(fog, plane).color;
				FOG_LAYER(fog, first_layer).amount = FOG_LAYER(fog, plane).amount;
				FOG_LAYER(fog, first_layer).start = fog->plane_start_distance;
				FOG_LAYER(fog, first_layer).end = fog->plane_full_distance;
			}
			else if (FOG_LAYER(fog, second_layer).start >= opaque_distance)
			{
				result = _fog_mode_plane_as_second_layer;
				FOG_LAYER(fog, second_layer).color = FOG_LAYER(fog, plane).color;
				FOG_LAYER(fog, second_layer).amount = FOG_LAYER(fog, plane).amount;
				FOG_LAYER(fog, second_layer).start = fog->plane_start_distance;
				FOG_LAYER(fog, second_layer).end = fog->plane_full_distance;
			}
		}
		// Once a layer draws the fog the separate plane pass is unnecessary.
		if (result != _fog_mode_plane)
		{
			FOG_LAYER(fog, plane).amount = 0.0f;
			fog->plane_viewer_depth = 0.0f;
			fog->layers_fraction = 1.0f;
		}
	}
	return result;
}

// Returns a pointer to the three channels of g_color_opaque_black.rgb.
// The shader reads the same channels as a vector. The pointer load matches the original code.
static __forceinline color3f const *fog_black(void)
{
	return &((color4f const *)g_color_argb_black)->rgb;
}

/* Limits a layer's color, keeps its end beyond its start and clears a layer that is too faint. */
#define FOG_LAYER_VALIDATE(layer) \
	if (FOG_LAYER(fog, layer).amount > k_fog_nearly_zero) \
	{ \
		real minimum_end_distance; \
		FOG_LAYER(fog, layer).color.red = PIN(FOG_LAYER(fog, layer).color.red, 0.0f, 1.0f); \
		FOG_LAYER(fog, layer).color.green = PIN(FOG_LAYER(fog, layer).color.green, 0.0f, 1.0f); \
		FOG_LAYER(fog, layer).color.blue = PIN(FOG_LAYER(fog, layer).color.blue, 0.0f, 1.0f); \
		minimum_end_distance = FOG_LAYER(fog, layer).start + k_fog_nearly_zero; \
		FOG_LAYER(fog, layer).end = minimum_end_distance > FOG_LAYER(fog, layer).end ? minimum_end_distance : FOG_LAYER(fog, layer).end; \
		if (FOG_LAYER(fog, layer).amount > k_fog_nearly_one) \
		{ \
			FOG_LAYER(fog, layer).amount = 1.0f; \
		} \
	} \
	else \
	{ \
		FOG_LAYER(fog, layer).amount = 0.0f; \
	} \
	if (FOG_LAYER(fog, layer).amount == 0.0f) \
	{ \
		FOG_LAYER(fog, layer).color = *fog_black(); \
		FOG_LAYER(fog, layer).start = 0.0f; \
		FOG_LAYER(fog, layer).end = 0.0f; \
	}

// Apply the viewer's fog flags before clamping colors, amounts and distances.
// @retail 0x1301c0
void fog_state_validate_layers(s_fog_state *fog)
{
	if (fog->flags & k_fog_without_first_layer_flag)
	{
		FOG_LAYER(fog, first_layer).amount = 0.0f;
	}
	if (fog->flags & k_fog_without_second_layer_flag)
	{
		FOG_LAYER(fog, second_layer).amount = 0.0f;
	}
	if (fog->flags & k_fog_without_plane_fog_flag)
	{
		FOG_LAYER(fog, plane).amount = 0.0f;
	}

	// Both distance layers need a nonempty interval.
	FOG_LAYER_VALIDATE(first_layer);
	FOG_LAYER_VALIDATE(second_layer);

	// The plane has separate limits for distance and depth. Its fade brings the other layers back.
	if (FOG_LAYER(fog, plane).amount > k_fog_nearly_zero)
	{
		FOG_LAYER(fog, plane).color.red = PIN(FOG_LAYER(fog, plane).color.red, 0.0f, 1.0f);
		FOG_LAYER(fog, plane).color.green = PIN(FOG_LAYER(fog, plane).color.green, 0.0f, 1.0f);
		FOG_LAYER(fog, plane).color.blue = PIN(FOG_LAYER(fog, plane).color.blue, 0.0f, 1.0f);
		fog->plane_full_distance = k_fog_nearly_zero > fog->plane_full_distance ? k_fog_nearly_zero : fog->plane_full_distance;
		fog->plane_full_depth = k_fog_nearly_zero > fog->plane_full_depth ? k_fog_nearly_zero : fog->plane_full_depth;
		// The tag's start only decides whether the interval is usable. The fade itself starts
		// at one eighth of the end distance.
		if (!fog->uses_fallback_fade)
		{
			fog->fade_end_distance = k_fog_nearly_zero > fog->fade_end_distance ? k_fog_nearly_zero : fog->fade_end_distance;
			fog->fade_start_distance = fog->fade_end_distance * k_fog_fade_start_fraction;
		}
		if (FOG_LAYER(fog, plane).amount > k_fog_nearly_one)
		{
			FOG_LAYER(fog, plane).amount = 1.0f;
		}
	}
	else
	{
		FOG_LAYER(fog, plane).amount = 0.0f;
	}

	if (FOG_LAYER(fog, plane).amount == 0.0f)
	{
		FOG_LAYER(fog, plane).color = *fog_black();
		fog->plane_full_distance = 0.0f;
		fog->plane_full_depth = 0.0f;
		fog->fade_start_distance = 0.0f;
		fog->fade_end_distance = 0.0f;
	}

	// The third layer has no distance limits.
	if (FOG_LAYER(fog, third_layer).amount > k_fog_nearly_zero)
	{
		FOG_LAYER(fog, third_layer).color.red = PIN(FOG_LAYER(fog, third_layer).color.red, 0.0f, 1.0f);
		FOG_LAYER(fog, third_layer).color.green = PIN(FOG_LAYER(fog, third_layer).color.green, 0.0f, 1.0f);
		FOG_LAYER(fog, third_layer).color.blue = PIN(FOG_LAYER(fog, third_layer).color.blue, 0.0f, 1.0f);
		if (FOG_LAYER(fog, third_layer).amount > k_fog_nearly_one)
		{
			FOG_LAYER(fog, third_layer).amount = 1.0f;
		}
	}
	else
	{
		FOG_LAYER(fog, third_layer).amount = 0.0f;
	}

	if (FOG_LAYER(fog, third_layer).amount == 0.0f)
	{
		FOG_LAYER(fog, third_layer).color = *fog_black();
	}
}

// Limits a value to 0 to 1 and makes one that is nearly 0 or 1 exact.
__forceinline real fog_pin_unit(real value)
{
	value = PIN(value, 0.0f, 1.0f);
	if (value < k_fog_nearly_zero)
		value = 0.0f;
	else if (value > k_fog_nearly_one)
		value = 1.0f;
	return value;
}

// Computes the viewer's depth in the plane fog, blends the sheet settings and mixes the plane
// fog with the third layer. Height above the plane controls how much of the first two layers
// returns. A cluster is a region of the level. Fog that fills the entire cluster gives full
// depth. Otherwise the viewer gets zero depth below the plane if the cluster fails the fog test.
// @retail 0x1305d0
void fog_state_blend_by_plane_depth(point3f const *point, long cluster_index, s_fog_state *fog, bool fills_cluster)
{
	if (fog->plane_amount > 0.0f)
	{
		// Below the plane, the fog test accepts any fog when plane_tag_index is NONE.
		// The all_clusters flag in g_fog_cluster_flags accepts every cluster.
		// A missing cluster always fails the test.
		if (fills_cluster)
		{
			fog->plane_distance = 0.0f - fog->plane_full_depth;
			fog->plane_viewer_depth = 1.0f;
		}
		else
		{
			fog->plane_distance = point->x * fog->plane.i + fog->plane.j * point->y + fog->plane.k * point->z - fog->plane.d;
			fog->plane_viewer_depth = fog_pin_unit(0.0f - fog->plane_distance / fog->plane_full_depth);
			fog->plane_start_distance = 0.0f - (fog->height_offset_scale / fog->plane_full_distance) *
				(0.0f > fog->plane_distance ? 0.0f : fog->plane_distance);
			if (0.0f > fog->plane_distance && !cluster_contains_fog(cluster_index, fog->plane_tag_index))
			{
				fog->plane_distance = 0.0f;
				fog->plane_viewer_depth = 0.0f;
				fog->plane_start_distance = 0.0f;
			}
		}
		// Blend toward the plane tag's sheet settings, keeping any sheet tag already chosen.
		if (fog->plane_tag_index != NONE)
		{
			s_plane_fog_definition *tag =
				(s_plane_fog_definition *)g_tag_instances[fog->plane_tag_index & k_tag_index_mask].bytes;
			if (tag->sheets_count > 0)
			{
				s_plane_fog_sheets *definition = tag->sheets;
				real threshold = PIN(definition->depth_threshold, 0.0f, k_fog_nearly_one);
				real blend = PIN((fog->plane_viewer_depth - threshold) / (1.0f - threshold), 0.0f, 1.0f);
				if (blend > 0.0f)
				{
					fog->sheet_color.red += (definition->color.red - fog->sheet_color.red) * blend;
					fog->sheet_color.green += (definition->color.green - fog->sheet_color.green) * blend;
					fog->sheet_color.blue += (definition->color.blue - fog->sheet_color.blue) * blend;
					fog->secondary_sheet_color.red += (definition->secondary_color.red - fog->secondary_sheet_color.red) * blend;
					fog->secondary_sheet_color.green += (definition->secondary_color.green - fog->secondary_sheet_color.green) * blend;
					fog->secondary_sheet_color.blue += (definition->secondary_color.blue - fog->secondary_sheet_color.blue) * blend;
					fog->minimum_sheet_amount += (definition->minimum_amount - fog->minimum_sheet_amount) * blend;
					fog->maximum_sheet_amount += (definition->maximum_amount - fog->maximum_sheet_amount) * blend;
					fog->sheet_start_distance += (definition->start_distance - fog->sheet_start_distance) * blend;
					fog->sheet_end_distance += (definition->end_distance - fog->sheet_end_distance) * blend;
					if (fog->sheets_tag_index == NONE)
						fog->sheets_tag_index = definition->tag_index;
				}
			}
		}
		// Recover the first two layers as the viewer rises above the plane.
		fog->plane_start_distance += fog->plane_blend_weight * fog->plane_blend_offset;
		if (fog->uses_fallback_fade)
		{
			fog->fade_end_distance = k_fog_fallback_fade_end;
			fog->fade_start_distance = k_fog_fallback_fade_start;
		}
		fog->fade_start_distance = fog->fade_start_distance > 0.0f ? fog->fade_start_distance : 0.0f;
		real minimum_fade_end = fog->fade_start_distance + k_fog_nearly_zero;
		fog->fade_end_distance = fog->fade_end_distance > minimum_fade_end ? fog->fade_end_distance : minimum_fade_end;
		if (fog->first_layer_amount > 0.0f || fog->second_layer_amount > 0.0f)
			fog->layers_fraction = fog_pin_unit((fog->plane_distance - fog->fade_start_distance) /
				(fog->fade_end_distance - fog->fade_start_distance));
		else
			fog->layers_fraction = 0.0f;
	}
	else
		fog->layers_fraction = 1.0f;
	// Only the part of the third layer visible through the plane fog contributes to flat fog.
	real plane_opacity = PIN(fog->plane_viewer_depth * fog->plane_amount, 0.0f, 1.0f);
	if (fog->plane_viewer_depth > 0.0f)
	{
		real third_layer_weight = PIN(fog->third_layer_amount, 0.0f, 1.0f);
		real plane_transmission = 1.0f - plane_opacity;
		third_layer_weight = PIN(plane_transmission, 0.0f, 1.0f) * third_layer_weight;
		real value = fog->plane_color.red * plane_opacity + fog->third_layer_color.red * third_layer_weight;
		fog->flat_color.red = PIN(value, 0.0f, 1.0f);
		value = fog->plane_color.green * plane_opacity + fog->third_layer_color.green * third_layer_weight;
		fog->flat_color.green = PIN(value, 0.0f, 1.0f);
		value = fog->plane_color.blue * plane_opacity + fog->third_layer_color.blue * third_layer_weight;
		fog->flat_color.blue = PIN(value, 0.0f, 1.0f);

		// Combine the plane and third-layer transmissions into flat_amount.
		value = 1.0f - fog->third_layer_amount;
		value = PIN(value, 0.0f, 1.0f);
		real clamped_transmission = PIN(plane_transmission, 0.0f, 1.0f);
		fog->flat_amount = fog_pin_unit(1.0f - clamped_transmission * value);
	}
	else
	{
		real third_layer_weight = PIN(fog->third_layer_amount, 0.0f, 1.0f);
		real value = fog->third_layer_color.red * third_layer_weight;
		fog->flat_color.red = PIN(value, 0.0f, 1.0f);
		value = fog->third_layer_color.green * third_layer_weight;
		fog->flat_color.green = PIN(value, 0.0f, 1.0f);
		value = fog->third_layer_color.blue * third_layer_weight;
		fog->flat_color.blue = PIN(value, 0.0f, 1.0f);
		fog->flat_amount = fog_pin_unit(fog->third_layer_amount);
	}
}
