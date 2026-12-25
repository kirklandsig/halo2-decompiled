// @flags /O2 /arch:SSE /Gr
/* Steps in working out the fog of a view, after the fogs of the clusters are blended: keeping the values in
   their ranges, the effect of how deep the viewer is in the plane fog, and the choice of how to draw it all. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "fog_state.h"
#include "shader_external_vector.h"
#include "resource_requests.h"

#define PIN(n,floor,ceiling) ((n)<(floor) ? (floor) : ((n)>(ceiling)?(ceiling):(n)))

/* The RGB components follow the four-byte alpha value. */
struct s_default_color_view;

// Limits the colors, amounts and distances of the fog sheets, and clears them if they do not show.
// @retail 0x130bb0
void fog_state_validate_sheets(s_fog_state *fog)
{
	if (fog->sheets_tag_index != NONE && fog->maximum_sheet_amount > 0.0001f && fog->sheet_end_distance > 0.0001f)
	{
		real value90;

		fog->sheet_color.red = PIN(fog->sheet_color.red, 0.0f, 1.0f);
		fog->sheet_color.green = PIN(fog->sheet_color.green, 0.0f, 1.0f);
		fog->sheet_color.blue = PIN(fog->sheet_color.blue, 0.0f, 1.0f);
		fog->secondary_sheet_color.red = PIN(fog->secondary_sheet_color.red, 0.0f, 1.0f);
		fog->secondary_sheet_color.green = PIN(fog->secondary_sheet_color.green, 0.0f, 1.0f);
		fog->secondary_sheet_color.blue = PIN(fog->secondary_sheet_color.blue, 0.0f, 1.0f);
		fog->minimum_sheet_amount = PIN(fog->minimum_sheet_amount, 0.0f, 1.0f);
		fog->maximum_sheet_amount = PIN(fog->maximum_sheet_amount, fog->minimum_sheet_amount, 1.0f);
		value90 = fog->sheet_start_distance + 0.0001f;
		fog->sheet_end_distance = value90 > fog->sheet_end_distance ? value90 : fog->sheet_end_distance;
		if (fog->maximum_sheet_amount > 0.9999f)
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
		color3f const *black = (color3f const *)((byte const *)g_color_argb_black + 4);

		fog->sheet_color = *black;
		fog->secondary_sheet_color = *black;
		fog->minimum_sheet_amount = 0.0f;
		fog->maximum_sheet_amount = 0.0f;
		fog->sheet_start_distance = 0.0f;
		fog->sheet_end_distance = 0.0f;
	}
}

/* Mode 0 has no fog, 1 uses either or both of the first two layers, 2 uses the third alone and 3 uses
   plane fog. At full depth with both layers faded out, plane fog can replace the first (4) or second (5).
   It takes an empty slot first. Opaque plane fog can also replace a layer starting at or beyond both its
   full-density distance and its full-density depth. */
// @retail 0x130de0
long fog_state_choose_mode(s_fog_state *fog)
{
	long result;

	if (fog->plane_fog.intensity > 0.0f)
		result = 3;
	else if (fog->layers[0].intensity > 0.0f || fog->layers[1].intensity > 0.0f)
		result = 1;
	else if (fog->layers[2].intensity > 0.0f)
		result = 2;
	else
		result = 0;
	if (result == 3 && fog->plane_viewer_depth == 1.0f && fog->layers_fraction == 0.0f)
	{
		if (fog->layers[0].intensity == 0.0f)
		{
			result = 4;
			fog->layers[0].color = fog->plane_fog.color;
			fog->layers[0].intensity = fog->plane_fog.intensity;
			fog->layers[0].distance = fog->plane_start_distance;
			fog->layers[0].end_distance_or_depth = fog->plane_fog.distance;
		}
		else if (fog->layers[1].intensity == 0.0f)
		{
			result = 5;
			fog->layers[1].color = fog->plane_fog.color;
			fog->layers[1].intensity = fog->plane_fog.intensity;
			fog->layers[1].distance = fog->plane_start_distance;
			fog->layers[1].end_distance_or_depth = fog->plane_fog.distance;
		}
		else if (fog->plane_fog.intensity == 1.0f)
		{
			real distance = fog->plane_fog.distance > fog->plane_fog.end_distance_or_depth ? fog->plane_fog.distance : fog->plane_fog.end_distance_or_depth;
			if (fog->layers[0].distance >= distance)
			{
				result = 4;
				fog->layers[0].color = fog->plane_fog.color;
				fog->layers[0].intensity = fog->plane_fog.intensity;
				fog->layers[0].distance = fog->plane_start_distance;
				fog->layers[0].end_distance_or_depth = fog->plane_fog.distance;
			}
			else if (fog->layers[1].distance >= distance)
			{
				result = 5;
				fog->layers[1].color = fog->plane_fog.color;
				fog->layers[1].intensity = fog->plane_fog.intensity;
				fog->layers[1].distance = fog->plane_start_distance;
				fog->layers[1].end_distance_or_depth = fog->plane_fog.distance;
			}
		}
		if (result != 3)
		{
			fog->plane_fog.intensity = 0.0f;
			fog->plane_viewer_depth = 0.0f;
			fog->layers_fraction = 1.0f;
		}
	}
	return result;
}

static __forceinline color3f const *fog_black(void)
{
	return (color3f const *)((byte const *)g_color_argb_black + 4);
}

/* Limits a layer's color, keeps its end beyond its start and clears a layer that is too faint. */
#define FOG_LAYER_VALIDATE(layer) \
	if ((layer).intensity > 0.0001f) \
	{ \
		real minimum_end_distance; \
		(layer).color.red = PIN((layer).color.red, 0.0f, 1.0f); \
		(layer).color.green = PIN((layer).color.green, 0.0f, 1.0f); \
		(layer).color.blue = PIN((layer).color.blue, 0.0f, 1.0f); \
		minimum_end_distance = (layer).distance + 0.0001f; \
		(layer).end_distance_or_depth = minimum_end_distance > (layer).end_distance_or_depth ? minimum_end_distance : (layer).end_distance_or_depth; \
		if ((layer).intensity > 0.9999f) \
		{ \
			(layer).intensity = 1.0f; \
		} \
	} \
	else \
	{ \
		(layer).intensity = 0.0f; \
	} \
	if ((layer).intensity == 0.0f) \
	{ \
		(layer).color = *fog_black(); \
		(layer).distance = 0.0f; \
		(layer).end_distance_or_depth = 0.0f; \
	}

// Clears the fogs that the flags switch off (bit 0 the first layer, bit 1 the second, bit 2 the plane fog)
// and limits the colors, amounts and distances of the others. The range over which the layers come back above
// the plane fog starts at an eighth of its end, unless the fallback range is used.
// @retail 0x1301c0
void fog_state_validate_layers(s_fog_state *fog)
{
	if (fog->flags & 1)
	{
		fog->layers[0].intensity = 0.0f;
	}
	if (fog->flags & 2)
	{
		fog->layers[1].intensity = 0.0f;
	}
	if (fog->flags & 4)
	{
		fog->plane_fog.intensity = 0.0f;
	}

	FOG_LAYER_VALIDATE(fog->layers[0]);
	FOG_LAYER_VALIDATE(fog->layers[1]);

	if (fog->plane_fog.intensity > 0.0001f)
	{
		fog->plane_fog.color.red = PIN(fog->plane_fog.color.red, 0.0f, 1.0f);
		fog->plane_fog.color.green = PIN(fog->plane_fog.color.green, 0.0f, 1.0f);
		fog->plane_fog.color.blue = PIN(fog->plane_fog.color.blue, 0.0f, 1.0f);
		fog->plane_fog.distance = 0.0001f > fog->plane_fog.distance ? 0.0001f : fog->plane_fog.distance;
		fog->plane_fog.end_distance_or_depth = 0.0001f > fog->plane_fog.end_distance_or_depth ? 0.0001f : fog->plane_fog.end_distance_or_depth;
		if (!fog->uses_fallback_fade)
		{
			fog->fade_end_distance = 0.0001f > fog->fade_end_distance ? 0.0001f : fog->fade_end_distance;
			fog->fade_start_distance = fog->fade_end_distance * 0.125f;
		}
		if (fog->plane_fog.intensity > 0.9999f)
		{
			fog->plane_fog.intensity = 1.0f;
		}
	}
	else
	{
		fog->plane_fog.intensity = 0.0f;
	}

	if (fog->plane_fog.intensity == 0.0f)
	{
		fog->plane_fog.color = *fog_black();
		fog->plane_fog.distance = 0.0f;
		fog->plane_fog.end_distance_or_depth = 0.0f;
		fog->fade_start_distance = 0.0f;
		fog->fade_end_distance = 0.0f;
	}

	if (fog->layers[2].intensity > 0.0001f)
	{
		fog->layers[2].color.red = PIN(fog->layers[2].color.red, 0.0f, 1.0f);
		fog->layers[2].color.green = PIN(fog->layers[2].color.green, 0.0f, 1.0f);
		fog->layers[2].color.blue = PIN(fog->layers[2].color.blue, 0.0f, 1.0f);
		if (fog->layers[2].intensity > 0.9999f)
		{
			fog->layers[2].intensity = 1.0f;
		}
	}
	else
	{
		fog->layers[2].intensity = 0.0f;
	}

	if (fog->layers[2].intensity == 0.0f)
	{
		fog->layers[2].color = *fog_black();
	}
}

#include "globals.h"

/* Sheet settings blend in above threshold and take full effect at depth 1. The sheet tag index
   comes from this definition only if the view has no sheet tag yet. */
struct s_fog_blend_definition
{
	color3f sheet_color;
	color3f colorc;
	real minimum_sheet_amount;
	real maximum_sheet_amount;
	real sheet_start_distance;
	real sheet_end_distance;
	real threshold;
	byte unknown2c[4];
	long index;
};
struct s_fog_blend_tag
{
	byte unknown00[0x30];
	long count;
	s_fog_blend_definition *definitions;
};
// Limits a value to 0 to 1 and makes one within 0.0001 of either end exact.
__forceinline real fog_pin_unit(real value)
{
	value = PIN(value, 0.0f, 1.0f);
	if (value < 0.0001f)
		value = 0.0f;
	else if (value > 0.9999f)
		value = 1.0f;
	return value;
}

// Depth blends the sheet settings and mixes plane fog with the third layer. The first two layers
// fade back in above the plane, from 1023 to 1024 units up if the fallback range is used.
// The force flag gives full depth. Otherwise a cluster without this fog gives zero depth below the plane.
// @retail 0x1305d0
void fog_state_blend_by_plane_depth(point3f const *point, long cluster_index, s_fog_state *fog, bool force)
{
	if (fog->plane_fog.intensity > 0.0f)
	{
		if (force)
		{
			fog->plane_distance = 0.0f - fog->plane_fog.end_distance_or_depth;
			fog->plane_viewer_depth = 1.0f;
		}
		else
		{
			fog->plane_distance = point->x * fog->plane.i + fog->plane.j * point->y + fog->plane.k * point->z - fog->plane.d;
			fog->plane_viewer_depth = fog_pin_unit(0.0f - fog->plane_distance / fog->plane_fog.end_distance_or_depth);
			fog->plane_start_distance = 0.0f - (fog->height_offset_scale / fog->plane_fog.distance) * (0.0f > fog->plane_distance ? 0.0f : fog->plane_distance);
			if (0.0f > fog->plane_distance && !cluster_contains_fog(cluster_index, fog->plane_tag_index))
			{
				fog->plane_distance = 0.0f;
				fog->plane_viewer_depth = 0.0f;
				fog->plane_start_distance = 0.0f;
			}
		}
		if (fog->plane_tag_index != NONE)
		{
			s_fog_blend_tag *tag = (s_fog_blend_tag *)g_tag_instances[fog->plane_tag_index & 0xffff].bytes;
			if (tag->count > 0)
			{
				s_fog_blend_definition *definition = tag->definitions;
				real threshold = PIN(definition->threshold, 0.0f, 0.9999f);
				real blend = PIN((fog->plane_viewer_depth - threshold) / (1.0f - threshold), 0.0f, 1.0f);
				if (blend > 0.0f)
				{
					fog->sheet_color.red += (definition->sheet_color.red - fog->sheet_color.red) * blend;
					fog->sheet_color.green += (definition->sheet_color.green - fog->sheet_color.green) * blend;
					fog->sheet_color.blue += (definition->sheet_color.blue - fog->sheet_color.blue) * blend;
					fog->secondary_sheet_color.red += (definition->colorc.red - fog->secondary_sheet_color.red) * blend;
					fog->secondary_sheet_color.green += (definition->colorc.green - fog->secondary_sheet_color.green) * blend;
					fog->secondary_sheet_color.blue += (definition->colorc.blue - fog->secondary_sheet_color.blue) * blend;
					fog->minimum_sheet_amount += (definition->minimum_sheet_amount - fog->minimum_sheet_amount) * blend;
					fog->maximum_sheet_amount += (definition->maximum_sheet_amount - fog->maximum_sheet_amount) * blend;
					fog->sheet_start_distance += (definition->sheet_start_distance - fog->sheet_start_distance) * blend;
					fog->sheet_end_distance += (definition->sheet_end_distance - fog->sheet_end_distance) * blend;
					if (fog->sheets_tag_index == NONE)
						fog->sheets_tag_index = definition->index;
				}
			}
		}
		fog->plane_start_distance += fog->plane_blend_weight * fog->plane_blend_offset;
		if (fog->uses_fallback_fade)
		{
			fog->fade_end_distance = 1024.0f;
			fog->fade_start_distance = 1023.0f;
		}
		fog->fade_start_distance = fog->fade_start_distance > 0.0f ? fog->fade_start_distance : 0.0f;
		real end = fog->fade_start_distance + 0.0001f;
		fog->fade_end_distance = fog->fade_end_distance > end ? fog->fade_end_distance : end;
		if (fog->layers[0].intensity > 0.0f || fog->layers[1].intensity > 0.0f)
			fog->layers_fraction = fog_pin_unit((fog->plane_distance - fog->fade_start_distance) / (fog->fade_end_distance - fog->fade_start_distance));
		else
			fog->layers_fraction = 0.0f;
	}
	else
		fog->layers_fraction = 1.0f;
	real weight = PIN(fog->plane_viewer_depth * fog->plane_fog.intensity, 0.0f, 1.0f);
	if (fog->plane_viewer_depth > 0.0f)
	{
		real scale = PIN(fog->third_layer_amount, 0.0f, 1.0f);
		real remainder = 1.0f - weight;
		scale = PIN(remainder, 0.0f, 1.0f) * scale;
		real value = fog->plane_fog.color.red * weight + fog->third_layer_color.red * scale;
		fog->flat_color.red = PIN(value, 0.0f, 1.0f);
		value = fog->plane_fog.color.green * weight + fog->third_layer_color.green * scale;
		fog->flat_color.green = PIN(value, 0.0f, 1.0f);
		value = fog->plane_fog.color.blue * weight + fog->third_layer_color.blue * scale;
		fog->flat_color.blue = PIN(value, 0.0f, 1.0f);
		value = 1.0f - fog->third_layer_amount;
		value = PIN(value, 0.0f, 1.0f);
		real remaining = PIN(remainder, 0.0f, 1.0f);
		fog->flat_amount = fog_pin_unit(1.0f - remaining * value);
	}
	else
	{
		real scale = PIN(fog->third_layer_amount, 0.0f, 1.0f);
		real value = fog->third_layer_color.red * scale;
		fog->flat_color.red = PIN(value, 0.0f, 1.0f);
		value = fog->third_layer_color.green * scale;
		fog->flat_color.green = PIN(value, 0.0f, 1.0f);
		value = fog->third_layer_color.blue * scale;
		fog->flat_color.blue = PIN(value, 0.0f, 1.0f);
		fog->flat_amount = fog_pin_unit(fog->third_layer_amount);
	}
}
