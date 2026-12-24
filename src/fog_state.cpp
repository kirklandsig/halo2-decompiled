// @flags /O2 /arch:SSE /Gr
/* Steps in working out the fog of a view, after the fogs of the clusters are blended: keeping the values in
   their ranges, the effect of how deep the viewer is in the plane fog, and the choice of how to draw it all. */

#include "base_definitions.h"
#include "real_math_types.h"

#define PIN(n,floor,ceiling) ((n)<(floor) ? (floor) : ((n)>(ceiling)?(ceiling):(n)))

/* black with an alpha; its color is at +4 */
struct s_default_color_view;
extern s_default_color_view *g_color_argb_black;

/* A layer of fog. It starts at distance and reaches its full amount, intensity, at height. */
struct s_fog_layer
{
	color3f color;
	real intensity;
	real distance;
	real height;
};

/* The fog of a view. pending is the plane fog: its distance and height are the distance through it and the
   depth below its plane at which it reaches its full amount. The third layer has only a color and an
   intensity. */
struct s_fog_state
{
	byte unknown00[0x1c];
	s_fog_layer layers[3];
	byte unknown64[0x6c - 0x64];
	long sheets_tag_index;
	color3f sheet_color;
	color3f secondary_sheet_color;
	real minimum_sheet_amount;
	real maximum_sheet_amount;
	real sheet_start_distance;
	real sheet_end_distance;
	byte unknown98[0xa0 - 0x98];
	s_fog_layer pending;
	real fade_start_distance;
	real fade_end_distance;
	bool uses_fallback_fade;
	byte unknownc1[0xf0 - 0xc1];
	dword flags;
	byte unknownf4[0x10c - 0xf4];
	real plane_viewer_depth;
	real plane_start_distance;
	byte unknown114[0x118 - 0x114];
	real layers_fraction;
};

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

/* Chooses how the fog of a view is drawn: 0 no fog, 1 the first and second layers, 2 only the third, 3 the
   plane fog. When the viewer is at the full depth of the plane fog and the layers are gone, the plane fog is
   just another layer. Then it takes the place of an empty layer, or, if it is fully dense, of one that starts
   behind it. The result is 4 if that was the first layer and 5 if it was the second. */
// @retail 0x130de0
long fog_state_choose_mode(s_fog_state *fog)
{
	long result;

	if (fog->pending.intensity > 0.0f)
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
			fog->layers[0].color = fog->pending.color;
			fog->layers[0].intensity = fog->pending.intensity;
			fog->layers[0].distance = fog->plane_start_distance;
			fog->layers[0].height = fog->pending.distance;
		}
		else if (fog->layers[1].intensity == 0.0f)
		{
			result = 5;
			fog->layers[1].color = fog->pending.color;
			fog->layers[1].intensity = fog->pending.intensity;
			fog->layers[1].distance = fog->plane_start_distance;
			fog->layers[1].height = fog->pending.distance;
		}
		else if (fog->pending.intensity == 1.0f)
		{
			real distance = fog->pending.distance > fog->pending.height ? fog->pending.distance : fog->pending.height;
			if (fog->layers[0].distance >= distance)
			{
				result = 4;
				fog->layers[0].color = fog->pending.color;
				fog->layers[0].intensity = fog->pending.intensity;
				fog->layers[0].distance = fog->plane_start_distance;
				fog->layers[0].height = fog->pending.distance;
			}
			else if (fog->layers[1].distance >= distance)
			{
				result = 5;
				fog->layers[1].color = fog->pending.color;
				fog->layers[1].intensity = fog->pending.intensity;
				fog->layers[1].distance = fog->plane_start_distance;
				fog->layers[1].height = fog->pending.distance;
			}
		}
		if (result != 3)
		{
			fog->pending.intensity = 0.0f;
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

/* limits a layer's color, keeps its end behind its start and clears a layer that is too faint */
#define FOG_LAYER_VALIDATE(layer) \
	if ((layer).intensity > 0.0001f) \
	{ \
		real height; \
		(layer).color.red = PIN((layer).color.red, 0.0f, 1.0f); \
		(layer).color.green = PIN((layer).color.green, 0.0f, 1.0f); \
		(layer).color.blue = PIN((layer).color.blue, 0.0f, 1.0f); \
		height = (layer).distance + 0.0001f; \
		(layer).height = height > (layer).height ? height : (layer).height; \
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
		(layer).height = 0.0f; \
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
		fog->pending.intensity = 0.0f;
	}

	FOG_LAYER_VALIDATE(fog->layers[0]);
	FOG_LAYER_VALIDATE(fog->layers[1]);

	if (fog->pending.intensity > 0.0001f)
	{
		fog->pending.color.red = PIN(fog->pending.color.red, 0.0f, 1.0f);
		fog->pending.color.green = PIN(fog->pending.color.green, 0.0f, 1.0f);
		fog->pending.color.blue = PIN(fog->pending.color.blue, 0.0f, 1.0f);
		fog->pending.distance = 0.0001f > fog->pending.distance ? 0.0001f : fog->pending.distance;
		fog->pending.height = 0.0001f > fog->pending.height ? 0.0001f : fog->pending.height;
		if (!fog->uses_fallback_fade)
		{
			fog->fade_end_distance = 0.0001f > fog->fade_end_distance ? 0.0001f : fog->fade_end_distance;
			fog->fade_start_distance = fog->fade_end_distance * 0.125f;
		}
		if (fog->pending.intensity > 0.9999f)
		{
			fog->pending.intensity = 1.0f;
		}
	}
	else
	{
		fog->pending.intensity = 0.0f;
	}

	if (fog->pending.intensity == 0.0f)
	{
		fog->pending.color = *fog_black();
		fog->pending.distance = 0.0f;
		fog->pending.height = 0.0f;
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
bool cluster_contains_fog(long cluster_index, long value);

/* The fog of a view again, with the fields that depend on the plane. plane_distance is the viewer's height
   above the plane, blend its depth in the fog from 0 to 1, and offset the distance at which the plane fog
   starts. fade is the share that the first two layers keep. */
struct s_fog_plane_view
{
	byte unknown00[0x1c];
	s_fog_layer layers[2];
	color3f third_layer_color;
	real third_layer_amount;
	color3f combined_color;
	real combined_intensity;
	long sheets_tag_index;
	color3f sheet_color;
	color3f secondary_sheet_color;
	real minimum_sheet_amount;
	real maximum_sheet_amount;
	real sheet_start_distance;
	real sheet_end_distance;
	byte unknown98[4];
	long tag_index;
	s_fog_layer pending;
	real fade_start_distance;
	real fade_end_distance;
	bool uses_fallback_fade;
	byte unknownc1[3];
	real height_offset_scale;
	byte unknownc8[0x10];
	real plane_blend_offset;
	real plane_blend_weight;
	byte unknowne0[0x14];
	plane3f plane;
	byte unknown104[4];
	real plane_distance;
	real blend;
	real offset;
	byte unknown114[4];
	real fade;
};
/* The fog sheets inside a plane fog. They take over from threshold on, a depth from 0 to 1. index is the tag
   of the sheets. */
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

// Works out how deep a point is in the plane fog. By that depth it changes the sheets to those of the plane
// fog, mixes the colors of the plane fog and the third layer, and fades out the first two layers. With force
// the point counts as at full depth. A point below the plane counts as outside if its cluster does not have
// this fog. The fallback range for the fade, 1023 to 1024 units above the plane, in effect keeps the layers
// out.
// @retail 0x1305d0
void fog_state_blend_by_plane_depth(point3f const *point, long cluster_index, s_fog_plane_view *fog, bool force)
{
	if (fog->pending.intensity > 0.0f)
	{
		if (force)
		{
			fog->plane_distance = 0.0f - fog->pending.height;
			fog->blend = 1.0f;
		}
		else
		{
			fog->plane_distance = point->x * fog->plane.i + fog->plane.j * point->y + fog->plane.k * point->z - fog->plane.d;
			fog->blend = fog_pin_unit(0.0f - fog->plane_distance / fog->pending.height);
			fog->offset = 0.0f - (fog->height_offset_scale / fog->pending.distance) * (0.0f > fog->plane_distance ? 0.0f : fog->plane_distance);
			if (0.0f > fog->plane_distance && !cluster_contains_fog(cluster_index, fog->tag_index))
			{
				fog->plane_distance = 0.0f;
				fog->blend = 0.0f;
				fog->offset = 0.0f;
			}
		}
		if (fog->tag_index != NONE)
		{
			s_fog_blend_tag *tag = (s_fog_blend_tag *)g_tag_instances[fog->tag_index & 0xffff].bytes;
			if (tag->count > 0)
			{
				s_fog_blend_definition *definition = tag->definitions;
				real threshold = PIN(definition->threshold, 0.0f, 0.9999f);
				real blend = PIN((fog->blend - threshold) / (1.0f - threshold), 0.0f, 1.0f);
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
		fog->offset += fog->plane_blend_weight * fog->plane_blend_offset;
		if (fog->uses_fallback_fade)
		{
			fog->fade_end_distance = 1024.0f;
			fog->fade_start_distance = 1023.0f;
		}
		fog->fade_start_distance = fog->fade_start_distance > 0.0f ? fog->fade_start_distance : 0.0f;
		real end = fog->fade_start_distance + 0.0001f;
		fog->fade_end_distance = fog->fade_end_distance > end ? fog->fade_end_distance : end;
		if (fog->layers[0].intensity > 0.0f || fog->layers[1].intensity > 0.0f)
			fog->fade = fog_pin_unit((fog->plane_distance - fog->fade_start_distance) / (fog->fade_end_distance - fog->fade_start_distance));
		else
			fog->fade = 0.0f;
	}
	else
		fog->fade = 1.0f;
	real weight = PIN(fog->blend * fog->pending.intensity, 0.0f, 1.0f);
	if (fog->blend > 0.0f)
	{
		real scale = PIN(fog->third_layer_amount, 0.0f, 1.0f);
		real remainder = 1.0f - weight;
		scale = PIN(remainder, 0.0f, 1.0f) * scale;
		real value = fog->pending.color.red * weight + fog->third_layer_color.red * scale;
		fog->combined_color.red = PIN(value, 0.0f, 1.0f);
		value = fog->pending.color.green * weight + fog->third_layer_color.green * scale;
		fog->combined_color.green = PIN(value, 0.0f, 1.0f);
		value = fog->pending.color.blue * weight + fog->third_layer_color.blue * scale;
		fog->combined_color.blue = PIN(value, 0.0f, 1.0f);
		value = 1.0f - fog->third_layer_amount;
		value = PIN(value, 0.0f, 1.0f);
		real remaining = PIN(remainder, 0.0f, 1.0f);
		fog->combined_intensity = fog_pin_unit(1.0f - remaining * value);
	}
	else
	{
		real scale = PIN(fog->third_layer_amount, 0.0f, 1.0f);
		real value = fog->third_layer_color.red * scale;
		fog->combined_color.red = PIN(value, 0.0f, 1.0f);
		value = fog->third_layer_color.green * scale;
		fog->combined_color.green = PIN(value, 0.0f, 1.0f);
		value = fog->third_layer_color.blue * scale;
		fog->combined_color.blue = PIN(value, 0.0f, 1.0f);
		fog->combined_intensity = fog_pin_unit(fog->third_layer_amount);
	}
}
