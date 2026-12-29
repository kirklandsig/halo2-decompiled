// @flags /O2 /Ob1 /arch:SSE /Gr
/* Samples nearby surfaces or the sky and builds the lights used to draw an object.
   Start at object_lighting_sample_environment and object_lighting_build_record.
   The level's lighting is baked, calculated when the level is made. Vertex colors and lightmaps
   (bitmaps laid over surfaces) store that light. This file also looks up textures and samples
   the lightmap where a decal lands. The decal code ignores the sampled color because
   lightmap_get_collision_color always returns false. */
#include "angles.h"
#include "collision_flags.h"
#include "object_kinds.h"
#include "view_context_storage.h"

#include "base_definitions.h"
#include "tag_data.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "globals.h"
#include "lightmap_object_lookup.h"
#include "object_surface_lighting.h"
#include "geometry_cache.h"
#include "scenario_skies.h"

#include "collision_queries.h"
#include "color_interpolation.h"
#include "color_packing.h"
#include "vector_magnitudes.h"
#include "color_conversion.h"
#include "resource_requests.h"
#include "unit_actions.h"
#include "unit_object_type.h"
#include "unit_record.h"
#include "structures.h"
#include "structure_geometry.h"
#include "render_geometry.h"
#include "render_model_tag.h"
#include "vertex_inputs.h"
#include "collision_result.h"
#include "object_tag_definitions.h"
#include "vehicle_tag_definition.h"
#include "bitmap_sequences.h"
#include "object_script_values.h"
#include "flexible_surface.h"
#include "fullscreen_passes.h"
#include "tag_function.h"
#include "random_numbers.h"
#include "bitmap_tag_lookups.h"
#include "render_device.h"
#include "bitmap_pixels.h"
#include "texture_creation.h"
#include "shader_external_vector.h"
#include "player_hud_markers.h"
#include "geometry_materials.h"
#include "player_team_colors.h"

#define k_light_sample_sky_gray 0xff555555
#define k_light_sample_unlit_gray 0xff404040
#define k_light_sample_missing_texture_color 0xffc0c0d0
#define k_light_sample_sky_distance 100.0f
#define k_light_sample_start_fraction 0.001f
#define k_light_sample_uv_bound 1000.0f
#define k_object_light_minimum_weight 0.0001f
#define k_object_shadow_z_limit_before_normalization -0.75f
#define k_object_tag_ambient_scale 1.4f

// The part of the ambient light that is taken away grows with the length of the light's direction.
#define k_object_ambient_loss_base 0.6f
#define k_object_ambient_loss_change 0.1f

// Fallback lighting interpolates from the dark response to the object's bright or ordinary response.
#define k_object_dark_ambient_response 0.7f
#define k_object_bright_ambient_response 1.18f
#define k_object_default_ambient_response 0.75f
#define k_object_directional_light_base 0.4f
#define k_object_directional_light_change 0.05f
#define k_secondary_surface_lower 0.25
#define k_secondary_surface_upper 0.75

enum
{
	k_base_texture_coordinate_stream = 1,
	k_first_baked_stream = 3,
	k_shorts_per_uv = 2,
	k_object_lighting_all_types_flag = 1
};

// Returns the value clamped to the supplied range.
PRIVATE __forceinline real pinned_real(real const &value, real minimum, real maximum)
{
	if (value < minimum)
		return minimum;
	if (value > maximum)
		return maximum;
	return value;
}

// Samples the light of the sky at a point and returns _light_sample_taken. Without a sky model or tag, returns
// _light_sample_without_surface and leaves the sample unchanged.
// Blends colors by power and sums directions without weighting them. The ray follows the
// normalized sum for 100 units. Only a hit on a level surface with material index NONE, which counts as the
// sky, keeps the blend. Otherwise uses ambient light. A sky without lights uses ambient light along (-1, -1, -1).
// @retail 0xd1a30
long __stdcall object_lighting_sample_sky(long ignore_object_index, point3f const *point, s_light_sample *sample)
{
	s_collision_test_result collision;
	// The field is set by its offset to match the original's code. The sky test below uses a different field,
	// bsp_material_index.
	*(short *)((byte *)&collision + (long)offsetof(s_collision_test_result, material_type)) = NONE;
	long result = _light_sample_without_surface;
	if (g_render_view_storage.view_context.sky_has_render_model && g_render_view_storage.view_context.sky_index != NONE)
	{
		long index = g_render_view_storage.view_context.sky_index;
		s_sky_tag *sky = scenario_sky_at_index((short)index);
		if (sky != NULL)
		{
			vector3f direction = *g_real_math_zero_vector3d;
			// The shared black point supplies the three RGB components.
			color3f color = *(color3f *)g_color_rgb_black;
			real strength = 0.0f;
			if (sky->light_count > 0)
			{
				// Power affects the color but never scales a light's direction.
				for (long i = 0; i < sky->light_count; ++i)
				{
					s_sky_light *light = TABLE_ENTRY(s_sky_light, sky->lights, i);
					if (light->power_count > 0)
					{
						s_sky_light_power *entry = light->powers;
						real const *power = &entry->power;
						vector3f contribution;
						vector3f_assign(&contribution, (real)(cos(light->angles.heading) * cos(light->angles.elevation)),
							(real)(sin(light->angles.heading) * cos(light->angles.elevation)), (real)sin(light->angles.elevation));
						vector3f_add(&direction, &contribution, &direction);
						if (i == 0)
						{
							color = entry->color;
							strength = *power;
						}
						else if (*power > 0.0f)
						{
							real blend = pinned_real(1.0f - strength / *power / ((real)i + 2.0f),
								0.0f, 1.0f);
							color_interpolate(&color, &color, &entry->color, 0, blend);
							strength += *power;
						}
					}
				}
				// The ray tests whether the sky lights reach this point.
				vector3f_normalize_get_length(&direction);
				vector3f ray;
				vector3f_scale(&direction, k_light_sample_sky_distance, &ray);
				bool hit = collision_trace_line((k_collision_level_flag | k_collision_any_hit_flag), point, &ray, ignore_object_index, NONE,
					&collision);
				bool reaches_sky = hit ? collision.bsp_material_index == NONE : false;
				if (!reaches_sky)
					color = sky->ambient_color;
			}
			else
			{
				color = sky->ambient_color;
				direction.i = direction.j = direction.k = -1.0f;
				vector3f_normalize_get_length(&direction);
			}
			// The sky lights a gray surface in the sample.
			sample->surface_color = k_light_sample_sky_gray;
			sample->direction = direction;
			if (color.red < 0.0f)
				color.red = 0.0f;
			else if (color.red > 1.0f)
				color.red = 1.0f;
			if (color.green < 0.0f)
				color.green = 0.0f;
			else if (color.green > 1.0f)
				color.green = 1.0f;
			if (color.blue < 0.0f)
				color.blue = 0.0f;
			else if (color.blue > 1.0f)
				color.blue = 1.0f;
			sample->light_color = pack_color3f(&color);
			result = _light_sample_taken;
		}
	}
	return result;
}

// Each corner indexes the same vertex in each stream, a separate array of colors, normals or coordinates.
struct s_triangle
{
	word a, b, c;
};

struct s_rgb24
{
	byte r, g, b;
};

// Requests the baked vertex colors of a level mesh instance (a placed copy of a mesh) or an object and returns
// their stream. It asks to wait, but the cache normally disables the wait. It returns null if there are no colors,
// the load fails or the read is still in progress. index selects the instance or object entry in the lightmap.
// Sets the stream's byte offsets to the first vertex to read. An instance has one first vertex.
// An object's run record gives a separate first vertex for each model section.
// lightmap_get_vertex_color_stream does the same for drawing, without the load.
// @retail 0xd35a0
s_geometry_stream *lightmap_load_vertex_color_stream(long index, s_level_lightmap *lightmap, bool instance, long section_index)
{
	s_geometry_stream *result = NULL;
	s_lightmap_vertex_run *run;
	word *first_vertex;
	if (instance)
	{
		run = &lightmap->instance_runs[index];
		first_vertex = run->first_vertices;
	}
	else
	{
		run = &lightmap->object_runs[index];
		first_vertex = &run->first_vertices[section_index];
	}
	s_lightmap_vertex_resource *resource = &lightmap->resources[run->resource_index];
	if ((resource->flags & k_lightmap_has_vertex_colors_flag) &&
		geometry_cache_block_acquire(&resource->block, k_geometry_block_read_and_wait))
	{
		// Lightmap stream 1 holds colors. Stream 0 holds directions when present.
		result = &resource->runtime->streams[1];
		// A color takes four bytes, or three when packed.
		long offset;
		if (result->description.format == _vertex_layout_color)
			offset = *first_vertex * (long)sizeof(dword);
		else
			offset = *first_vertex * (long)sizeof(s_rgb24);
		result->description.data_offset = offset;
		result->description.offset = offset;
	}
	return result;
}

// Finds the mesh of the cluster (a region of the level) or instance that a triangle belongs to, reading its geometry
// block if necessary. Returns true if the block is there, although the cluster lookup can still write a null address to
// out. Returns false without the block or if the triangle belongs to an object.
// @retail 0xd1d70
bool lightmap_get_triangle_mesh(s_structure_lightmap_triangle const *triangle, s_draw_geometry **out)
{
	bool result = false;
	s_structure_bsp_tag *structure = g_loaded_level_section;
	if (triangle->instance_index != NONE)
	{
		s_structure_geometry_instance *instances = structure->instances;
		short definition_index = TABLE_ENTRY(s_structure_geometry_instance, instances, triangle->instance_index)->definition_index;
		s_structure_instance_definition *definitions = structure->instance_definitions;
		s_structure_section *section = &TABLE_ENTRY(s_structure_instance_definition, definitions, definition_index)->section;
		if (geometry_cache_block_acquire(&section->block, k_geometry_block_read_and_wait))
		{
			result = true;
			*out = section->geometry;
		}
	}
	else if (triangle->object_index == NONE)
	{
		s_level_cluster *clusters = structure->clusters;
		s_structure_section *section = &TABLE_ENTRY(s_level_cluster, clusters, triangle->cluster_index)->section;
		if (geometry_cache_block_acquire(&section->block, k_geometry_block_read_and_wait))
		{
			result = true;
			*out = (s_draw_geometry *)structure_geometry_get_address((s_structure_geometry_resource *)section);
		}
	}
	return result;
}

#define k_packed_signed_16_range 65535.0f

/* Unpacks a signed 16-bit value to the range -1 to 1. */
static inline real dequantize16(short value)
{
	return ((real)value * 2.0f + 1.0f) * (1.0f / k_packed_signed_16_range);
}

// Expands a pair of signed 16-bit texture coordinates.
static inline void unpack_point(byte *data, long index, point2f *point)
{
	short *packed_uv = (short *)data + index * k_shorts_per_uv;

	point->x = dequantize16(packed_uv[0]);
	point->y = dequantize16(packed_uv[1]);
}

// The second stream holds base texture coordinates. Searches for baked lighting start
// at the fourth stream and use the last if no layout matches.

// Interpolates the lightmap coordinates of a point on a triangle. Without a fourth stream the outputs stay
// unchanged.
// @retail 0xd2bf0
void lightmap_interpolate_uv(s_draw_geometry *geometry, long triangle_index, real u, real v, real *out_u, real *out_v)
{
	long i = k_first_baked_stream;
	bool is_packed = false;

	if (geometry->stream_count > i)
	{
		s_geometry_stream const *stream = geometry->streams + i;
		s_geometry_stream const *found;

		// The first matching stream determines how coordinates are stored.
		do
		{
			found = stream;
			if (stream->description.format == _vertex_layout_lightmap_coordinates)
				break;
			if (stream->description.format == _vertex_layout_packed_lightmap_coordinates)
			{
				is_packed = true;
				break;
			}
			i++;
			stream++;
		}
		while (i < geometry->stream_count);

		// The weights u and v belong to corners B and C.
		s_triangle *triangle = (s_triangle *)geometry->indices + triangle_index;

		if (!is_packed)
		{
			byte *data = found->description.data;
			point2f *pa = (point2f *)data + triangle->a;
			point2f *pb = (point2f *)data + triangle->b;
			point2f *pc = (point2f *)data + triangle->c;

			real ax = pa->x, bx = pb->x, cx = pc->x;
			*out_u = (cx - ax) * v + (bx - ax) * u + ax;
			real ay = pa->y, by = pb->y, cy = pc->y;
			*out_v = (by - ay) * u + (cy - ay) * v + ay;
		}
		else
		{
			byte *data = found->description.data;
			point2f a, b, c;

			// Packed coordinates expand to the range from -1 to 1.
			unpack_point(data, triangle->a, &a);
			unpack_point(data, triangle->b, &b);
			unpack_point(data, triangle->c, &c);

			real ax = a.x, ay = a.y;
			real bx = b.x, by = b.y;
			real cx = c.x, cy = c.y;
			*out_u = (cx - ax) * v + (bx - ax) * u + ax;
			*out_v = (cy - ay) * v + (by - ay) * u + ay;
		}
	}
}

// Clamps a single component in place.
static inline void pin_real(real *value, real minimum, real maximum)
{
	if (minimum > *value)
		*value = minimum;
	else if (*value > maximum)
		*value = maximum;
}

// Interpolates the texture coordinates of a point on a triangle and limits both to the range -1000 to 1000.
// @retail 0xd2dc0
void surface_interpolate_base_uv(s_draw_geometry *geometry, long triangle_index, real u, real v, real *out_u, real *out_v)
{
	s_geometry_stream const *stream = geometry->streams + k_base_texture_coordinate_stream;
	s_triangle *triangle = (s_triangle *)geometry->indices + triangle_index;
	byte *data = stream->description.data + stream->description.offset;

	if (stream->description.format == _vertex_layout_texture_coordinates)
	{
		point2f *pa = (point2f *)data + triangle->a;
		point2f *pb = (point2f *)data + triangle->b;
		point2f *pc = (point2f *)data + triangle->c;

		real ax = pa->x, bx = pb->x, cx = pc->x;
		*out_u = (cx - ax) * v + (bx - ax) * u + ax;
		real ay = pa->y, by = pb->y, cy = pc->y;
		*out_v = (by - ay) * u + (cy - ay) * v + ay;
	}
	else
	{
		short *pa = (short *)data + triangle->a * k_shorts_per_uv;
		short *pb = (short *)data + triangle->b * k_shorts_per_uv;
		short *pc = (short *)data + triangle->c * k_shorts_per_uv;
		real ax = (real)pa[0], ay = (real)pa[1];
		real bx = (real)pb[0], by = (real)pb[1];
		real cx = (real)pc[0], cy = (real)pc[1];
		point2f a, b, c;
		a.x = (ax * 2.0f + 1.0f) * (1.0f / k_packed_signed_16_range);
		a.y = (ay * 2.0f + 1.0f) * (1.0f / k_packed_signed_16_range);
		b.x = (bx * 2.0f + 1.0f) * (1.0f / k_packed_signed_16_range);
		b.y = (by * 2.0f + 1.0f) * (1.0f / k_packed_signed_16_range);
		c.x = (cx * 2.0f + 1.0f) * (1.0f / k_packed_signed_16_range);
		c.y = (cy * 2.0f + 1.0f) * (1.0f / k_packed_signed_16_range);

		*out_u = (c.x - a.x) * v + (b.x - a.x) * u + a.x;
		*out_v = (c.y - a.y) * v + (b.y - a.y) * u + a.y;
	}
	*out_u = pinned_real(*out_u, -k_light_sample_uv_bound, k_light_sample_uv_bound);
	*out_v = pinned_real(*out_v, -k_light_sample_uv_bound, k_light_sample_uv_bound);
}

#define k_normal_xy_bits 11
#define k_normal_xy_sign_shift 21
#define k_normal_z_sign_shift 22
#define k_normal_xy_half_step 1048576.0f
#define k_normal_z_half_step 2097152.0f
#define k_normal_xy_range 2047.0f
#define k_normal_z_range 1023.0f

/* Unpacks a normal whose x, y and z take 11, 11 and 10 bits.
   Each left shift puts the component's sign in bit 31. Dividing by half a step in that
   shifted value gives twice the signed component, as in dequantize16. */
static inline void unpack_normal(dword value, vector3f *vector)
{
	vector->i = ((real)(long)(value << k_normal_xy_sign_shift) * (1.0f / k_normal_xy_half_step) + 1.0f) *
		(1.0f / k_normal_xy_range);
	value >>= k_normal_xy_bits;
	vector->j = ((real)(long)(value << k_normal_xy_sign_shift) * (1.0f / k_normal_xy_half_step) + 1.0f) *
		(1.0f / k_normal_xy_range);
	value >>= k_normal_xy_bits;
	vector->k = ((real)(long)(value << k_normal_z_sign_shift) * (1.0f / k_normal_z_half_step) + 1.0f) *
		(1.0f / k_normal_z_range);
}

// Interpolates the direction toward the baked light at a point on a triangle into out and returns true.
// Each corner stores this direction in the format of a packed normal, but it is not the normal of the surface.
// The result stays unnormalized. Its length says how directional the light is.
// If no stream has that format, it reads the last one. Without a fourth stream it returns false and leaves out
// unchanged.
// @retail 0xd31c0
bool surface_interpolate_light_direction(s_draw_geometry *geometry, real u, real v, long triangle_index, vector3f *out)
{
	long i = k_first_baked_stream;
	bool result = false;

	if (geometry->stream_count > i)
	{
		s_geometry_stream const *stream = geometry->streams + i;
		s_geometry_stream const *found;

		do
		{
			found = stream;
			if (stream->description.format == _vertex_layout_packed_normal)
				break;
			i++;
			stream++;
		}
		while (i < geometry->stream_count);

		s_triangle *triangle = (s_triangle *)geometry->indices + triangle_index;
		dword *data = (dword *)found->description.data;
		vector3f a, b, c;

		unpack_normal(data[triangle->a], &a);
		unpack_normal(data[triangle->b], &b);
		unpack_normal(data[triangle->c], &c);

		out->i = (b.i - a.i) * u + (c.i - a.i) * v + a.i;
		out->j = (b.j - a.j) * u + (c.j - a.j) * v + a.j;
		out->k = (b.k - a.k) * u + (c.k - a.k) * v + a.k;
		result = true;
	}
	return result;
}

// Interpolates the light baked into the corners of a mesh's triangle at a point on it into out and returns true.
// If no stream holds colors, it reads four-byte colors from the last one. Without a fourth stream it returns false and
// leaves out unchanged.
// @retail 0xd33a0
bool surface_interpolate_mesh_color(s_draw_geometry *geometry, long triangle_index, real u, real v, color3f *out)
{
	long i = k_first_baked_stream;
	bool result = false;
	bool is_packed = false;

	if (geometry->stream_count > i)
	{
		s_geometry_stream const *stream = geometry->streams + i;
		s_geometry_stream const *found;
		color3f a, b, c;

		// Each corner's color occupies four bytes or three when packed.
		do
		{
			found = stream;
			if (stream->description.format == _vertex_layout_color)
				break;
			if (stream->description.format == _vertex_layout_packed_color)
			{
				is_packed = true;
				break;
			}
			i++;
			stream++;
		}
		while (i < geometry->stream_count);

		s_triangle *triangle = (s_triangle *)geometry->indices + triangle_index;

		if (!is_packed)
		{
			dword *data = (dword *)found->description.data;

			unpack_color3f(data[triangle->a], &a);
			unpack_color3f(data[triangle->b], &b);
			unpack_color3f(data[triangle->c], &c);
		}
		else
		{
			s_rgb24 *data = (s_rgb24 *)found->description.data;
			s_rgb24 pa = data[triangle->a];
			s_rgb24 pb = data[triangle->b];
			s_rgb24 pc = data[triangle->c];

			a.red = (real)pa.r * (1.0f / 255.0f);
			a.green = (real)pa.g * (1.0f / 255.0f);
			a.blue = (real)pa.b * (1.0f / 255.0f);
			b.red = (real)pb.r * (1.0f / 255.0f);
			b.green = (real)pb.g * (1.0f / 255.0f);
			b.blue = (real)pb.b * (1.0f / 255.0f);
			c.red = (real)pc.r * (1.0f / 255.0f);
			c.green = (real)pc.g * (1.0f / 255.0f);
			c.blue = (real)pc.b * (1.0f / 255.0f);
		}

		// The point's position sets each corner's share of the color.
		out->red = (c.red - a.red) * v + (b.red - a.red) * u + a.red;
		out->green = (c.green - a.green) * v + (b.green - a.green) * u + a.green;
		out->blue = (c.blue - a.blue) * v + (b.blue - a.blue) * u + a.blue;
		result = true;
	}
	return result;
}

// Interpolates the baked vertex colors of the lightmap at a point on a triangle into out and returns true.
// If lightmap_load_vertex_color_stream gave a null stream, it returns false and leaves out unchanged.
// @retail 0xd3630
bool lightmap_interpolate_vertex_color(s_geometry_stream *stream, long triangle_index, s_draw_geometry *geometry, real u, real v, color3f *out)
{
	bool result = false;

	if (stream)
	{
		s_triangle *triangle = (s_triangle *)geometry->indices + triangle_index;
		byte *data = stream->description.data + stream->description.data_offset;
		color3f a, b, c;

		if (stream->description.format == _vertex_layout_color)
		{
			unpack_color3f(((dword *)data)[triangle->a], &a);
			unpack_color3f(((dword *)data)[triangle->b], &b);
			unpack_color3f(((dword *)data)[triangle->c], &c);
		}
		else
		{
			s_rgb24 *colors = (s_rgb24 *)data;
			s_rgb24 pa = colors[triangle->a];
			s_rgb24 pb = colors[triangle->b];
			s_rgb24 pc = colors[triangle->c];

			a.red = (real)pa.r * (1.0f / 255.0f);
			a.green = (real)pa.g * (1.0f / 255.0f);
			a.blue = (real)pa.b * (1.0f / 255.0f);
			b.red = (real)pb.r * (1.0f / 255.0f);
			b.green = (real)pb.g * (1.0f / 255.0f);
			b.blue = (real)pb.b * (1.0f / 255.0f);
			c.red = (real)pc.r * (1.0f / 255.0f);
			c.green = (real)pc.g * (1.0f / 255.0f);
			c.blue = (real)pc.b * (1.0f / 255.0f);
		}

		out->red = (c.red - a.red) * v + (b.red - a.red) * u + a.red;
		out->green = (c.green - a.green) * v + (b.green - a.green) * u + a.green;
		out->blue = (c.blue - a.blue) * v + (b.blue - a.blue) * u + a.blue;
		result = true;
	}
	return result;
}

long __stdcall surface_lighting_sample_triangle(void const *triangle_address, s_light_sample *sample, long flags,
	bool hits_objects);

/* The rays of a sample with several, and the one ray, straight down, of a plain sample */
extern vector3f const g_surface_lighting_ray_table[5] =
{
	{ -10.0f, 0.0f, 0.0f }, { 10.0f, 0.0f, 0.0f },
	{ 0.0f, -10.0f, 0.0f }, { 0.0f, 10.0f, 0.0f }, { 0.0f, 0.0f, -40.0f }
};
extern vector3f const g_surface_lighting_default_ray = { 0.0f, 0.0f, -10.0f };

// Traces rays from a point, samples the light where one meets a surface and returns an e_light_sample_result.
// Only _light_sample_without_surface calls for another ray. Rays ignore object_index. They can meet the level,
// scenery and machines or, with hits_objects, the level and objects of any type that have lightmap models.
// Scenery supplies light only under _scenery_lightmap_policy_without_entry. A ray that meets such scenery or a
// machine without lightmap models is traced again against the level alone.
// With hits_objects false, a level surface that skips lightmapping gives _light_sample_taken without
// changing the sample.
// @retail 0xd2a50
long __stdcall surface_lighting_trace_rays(long flags, long object_index, bool hits_objects, s_light_sample *sample,
	long supplied_direction_address, point3f const *point)
{
	long result = _light_sample_without_surface;
	vector3f const *directions;
	long count;
	if (flags & k_light_sample_several_rays_flag)
	{
		directions = g_surface_lighting_ray_table;
		count = NUMBEROF(g_surface_lighting_ray_table);
	}
	else
	{
		directions = (flags & k_light_sample_supplied_direction_flag) ?
			(vector3f const *)supplied_direction_address : &g_surface_lighting_default_ray;
		count = 1;
	}
	if (g_level_baked_lighting && g_level_baked_lighting->count > 0 && g_loaded_level_section)
	{
		s_level_lightmap *lightmap = g_level_baked_lighting->lighting;
		if (lightmap->bitmap_tag_index != NONE && lightmap->checksum == g_loaded_level_section->checksum)
		{
			vector3f const *direction = directions;
			// The locals share one struct to match the original's code.
			struct { long i; point3f start, probe_start; s_structure_lightmap_triangle triangle; } frame;
			for (frame.i = 0; frame.i < count;)
			{
				if (result != _light_sample_without_surface)
					break;
				point3f &start = frame.start;
				// Receives the start of the last attempt, which is not used here.
				point3f &probe_start = frame.probe_start;
				s_structure_lightmap_triangle *triangle = &frame.triangle;
				// Start a thousandth of the ray before the point, so that a surface at the point counts.
				start.x = point->x - direction->i * k_light_sample_start_fraction;
				start.y = point->y - direction->j * k_light_sample_start_fraction;
				start.z = point->z - direction->k * k_light_sample_start_fraction;
				if (lightmap_trace_triangle((bool)hits_objects, &start, direction, object_index, true, triangle, &probe_start))
					result = surface_lighting_sample_triangle(triangle, sample, flags, hits_objects);
				long next = frame.i + 1;
				frame.i = next;
				direction++;
			}
		}
	}
	return result;
}

// Samples the light at a collision and returns an e_light_sample_result.
// For a hit on an object without lightmap models it looks for the level up to one unit below instead.
// Scenery excluded by its lightmap policy skips both searches.
// @retail 0xd2bb0
long surface_lighting_sample_collision(void *hit, s_light_sample *sample)
{
	s_structure_lightmap_triangle triangle;
	// The extra pointer to the sample matches the original's code.
	s_light_sample **sample_reference = &sample;
	long result = _light_sample_without_surface;
	if (lightmap_triangle_from_collision((s_collision_test_result const *)hit, &triangle))
		result = surface_lighting_sample_triangle(&triangle, *sample_reference, 0, 0);
	return result;
}

/* The flags of a sample without the one that asks for several rays */
#define LIGHT_SAMPLE_FLAGS_ONE_RAY(flags) \
	((flags) & k_light_sample_several_rays_flag ? (flags) & ~k_light_sample_several_rays_flag : (flags))

/* The hover and flight physics types can use the sky sample. */
#define k_flying_vehicle_types_mask ((1 << _vehicle_kind_hover) | (1 << _vehicle_flight))

// Returns true if the sample needs a fallback, even if a smaller bitmap supplies a usable color.
PRIVATE __forceinline bool light_sample_failed(long result)
{
	return result == _light_sample_not_loaded || result == _light_sample_without_surface || result == _light_sample_from_small_bitmap;
}

// Samples the light at the center of the object's bounds and returns 1 on success or 0 on failure.
// Without matching baked lighting it returns 1 and leaves the sample untouched. A surface that skips
// lightmapping does the same if the first trace hits it and hits_objects is false.
// If the first trace fails, only a sample of the sky restores success. Vehicles that hover or fly and flying
// bipeds and creatures can take one. If the first trace had five rays, a single ray is tried before the sky.
// Light that this ray finds stays in the sample and the function returns 0 unless a sky sample replaces it.
// @retail 0xd1850
long object_lighting_sample_environment(long object_index, bool hits_objects, s_light_sample *sample)
{
	bool failed = false;
	if (g_level_baked_lighting && g_level_baked_lighting->count > 0 && g_loaded_level_section)
	{
		s_level_lightmap *lightmap = g_level_baked_lighting->lighting;
		if (lightmap->bitmap_tag_index != NONE && lightmap->checksum == g_loaded_level_section->checksum)
		{
			s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
			s_object_definition *definition = (s_object_definition *)
				g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
			long flags = 0;
			if ((bool)((object->object_flags >> _object_takes_several_light_samples_bit) & 1))
				flags |= k_light_sample_several_rays_flag;
			if ((bool)((definition->flags >> _object_definition_takes_several_light_samples_bit) & 1))
				flags |= k_light_sample_several_rays_flag;
			point3f *point = &object->bounds_center;
			long status = surface_lighting_trace_rays(flags, object_index, hits_objects, sample, 0, point);
			if (light_sample_failed(status))
			{
				failed = true;
				if (flags & k_light_sample_several_rays_flag)
				{
					status = surface_lighting_trace_rays(LIGHT_SAMPLE_FLAGS_ONE_RAY(flags), object_index, hits_objects, sample, 0, point);
					// failed is already true here. No success of the single ray clears it.
					if (light_sample_failed(status))
						failed = true;
				}
				// Try the sky for hover or flight vehicles, flying bipeds and creatures flagged for flight.
				// Skip the sky if the last trace returns _light_sample_from_small_bitmap.
				if (status != _light_sample_from_small_bitmap)
				{
					short type = definition->object_type;
					if (type == _object_kind_vehicle)
					{
						// Only the low byte of the type (e_vehicle_physics_type) is read, to match the original's code.
						byte *vehicle_tag_record = g_tag_instances[
							OBJECT_DATUM_AT(object_index)->definition_index & k_tag_index_mask].bytes;
						if (!((1 << vehicle_tag_record[offsetof(s_vehicle_tag_definition, type)]) & k_flying_vehicle_types_mask))
							goto no_sky;
					}
					else if (type == _object_kind_biped)
					{
						if (biped_get_physics_mode(object_index) != _biped_physics_flying)
							goto no_sky;
					}
					else if (type == _object_kind_creature)
					{
						s_creature_definition *creature_definition = (s_creature_definition *)g_tag_instances[
							OBJECT_DATUM_AT(object_index)->definition_index & k_tag_index_mask].bytes;
						// Bit 4 is k_creature_physics_flying_bit in creature_object_type.cpp.
						if (!(bool)((creature_definition->physics.flags >> 4) & 1))
							goto no_sky;
					}
					else
						goto no_sky;
					failed = light_sample_failed(object_lighting_sample_sky(object_index, point, sample));
				no_sky:;
				}
			}
		}
	}
	return failed ? 0 : 1;
}

/* An entry of a lighting tag says how to turn a light sample into the lights that an object is drawn with.
   It applies to all object kinds if bit 0 of flags is set or to one kind if bit (kind + 1) is set.
   Angles are in degrees. Color limits apply per channel before blending and scaling.
   Light scales depend on direction length. The ambient curve uses biased brightness.
   The shadow curve uses twice the original brightness, clamped to [0, 1]. */
struct s_lighting_parameters
{
	dword flags;
	real bias;  /* added to the color of the light */
	color3f primary_lower;
	color3f primary_upper;
	real primary_steepness_limit;
	s_tag_data primary_scale;
	color3f secondary_light_lower;
	color3f secondary_light_upper;
	color3f secondary_surface_lower;
	color3f secondary_surface_upper;
	real secondary_turn;
	s_tag_data secondary_scale;
	color3f ambient_lower;
	color3f ambient_upper;
	s_tag_data ambient_scale;
	s_tag_data shadow_intensity_curve;
};

struct s_lighting_parameters_tag
{
	long count;
	s_lighting_parameters *entries;
};

#define lighting_pin(value, lower, upper) ((value) < (lower) ? (lower) : (value) > (upper) ? (upper) : (value))

// Returns the clamped value using bounds passed by reference. The earlier pinned_real takes them by value.
PRIVATE __forceinline real lighting_pinned(real const &value, real const &minimum, real const &maximum)
{
	if (value < minimum)
		return minimum;
	if (value > maximum)
		return maximum;
	return value;
}

// Clamps each channel between its own lower and upper limits.
PRIVATE __forceinline void lighting_pin_color(color3f const *input, color3f const *lower, color3f const *upper, color3f *out)
{
	out->red = lighting_pinned(input->red, lower->red, upper->red);
	out->green = lighting_pinned(input->green, lower->green, upper->green);
	out->blue = lighting_pinned(input->blue, lower->blue, upper->blue);
}

// Evaluates a lighting curve of the tag and scales the result to the curve's bounds.
// The curve must have data, because its header supplies the bounds.
PRIVATE __forceinline real lighting_function(s_tag_data const *function, real input)
{
	// A curve can hold two ranges to blend between. The 1 takes the second where there is one.
	return tag_function_scale_to_bounds(function, tag_function_evaluate_fraction(function, input, 1.0f));
}

// Reverses the light direction in place.
PRIVATE __forceinline void lighting_negate(vector3f *vector)
{
	vector->i = 0.0f - vector->i;
	vector->j = 0.0f - vector->j;
	vector->k = 0.0f - vector->k;
}

/* Normalizes a vector whose squared length is given. Returns its length, or 0 if it is too short. */
PRIVATE __forceinline real lighting_normalize_ordered(vector3f *v, real square)
{
	real magnitude = (real)sqrt(square);
	if (!(fabs(magnitude) < k_minimum_normalizable_length))
	{
		real inverse = 1.0f / magnitude;
		v->i = inverse * v->i;
		v->j = v->j * inverse;
		v->k = v->k * inverse;
		return magnitude;
	}
	return 0.0f;
}

// Builds an object's lighting record from the light sample by the lighting tag's entry for this type of object.
// Returns true if there is one. The last entry that applies to all objects or to this type wins. Without one it leaves
// the record unchanged. surface_color and light_color are the colors of the sample.
// @retail 0xd37f0
bool object_lighting_apply_parameters(long type, s_light_sample const *sample, s_lighting_parameters_tag *lighting_tag,
	s_lighting_record *record, color3f const *surface_color, color3f const *light_color)
{
	s_lighting_parameters *parameters = NULL;
	bool result = false;
	for (long i = 0; i < lighting_tag->count; i++)
	{
		s_lighting_parameters *entry = &lighting_tag->entries[i];
		if ((entry->flags & (1 << (type + 1))) || (entry->flags & k_object_lighting_all_types_flag))
			parameters = entry;
	}
	if (parameters)
	{
		vector3f const *direction = &sample->direction;
		// Bias and clamp the sampled light color. The sample points toward the light, so reverse the direction after
		// limiting its steepness. The temporary values, copy into adjusted and blend order match the original's code.
		color3f adjusted;
		copy_vector((vector3f *)&adjusted, (vector3f const *)light_color);
		vector3f unit_direction = *direction;
		real length = magnitude3d(direction);
		real bias = parameters->bias;
		record->direction_length = length;
		lighting_normalize_ordered(&unit_direction, length_sq3f(&unit_direction));
		adjusted.red += bias;
		adjusted.green += bias;
		adjusted.blue += bias;
		color3f primary;
		primary.red = lighting_pinned(adjusted.red, parameters->primary_lower.red, parameters->primary_upper.red);
		primary.green = lighting_pinned(adjusted.green, parameters->primary_lower.green, parameters->primary_upper.green);
		primary.blue = lighting_pinned(adjusted.blue, parameters->primary_lower.blue, parameters->primary_upper.blue);
		record->primary_color = primary;
		real steepness_limit = parameters->primary_steepness_limit * g_math_degrees_to_radians;
		vector3f_limit_steepness(&unit_direction, &record->primary_direction, steepness_limit);
		lighting_negate(&record->primary_direction);
		// The more directional the light, the more the secondary color comes from light reflected by the surface.
		real square = length * length;
		color3f limited_light;
		limited_light.red = lighting_pinned(adjusted.red,
			parameters->secondary_light_lower.red, parameters->secondary_light_upper.red);
		limited_light.green = lighting_pinned(adjusted.green,
			parameters->secondary_light_lower.green, parameters->secondary_light_upper.green);
		limited_light.blue = lighting_pinned(adjusted.blue,
			parameters->secondary_light_lower.blue, parameters->secondary_light_upper.blue);
		color3f limited_surface;
		lighting_pin_color(surface_color, &parameters->secondary_surface_lower, &parameters->secondary_surface_upper, &limited_surface);
		real primary_weight = 1.0f - square;
		record->secondary_color.red = record->primary_color.red * primary_weight + limited_surface.red * limited_light.red * square * 2.0f;
		record->secondary_color.green = (record->primary_color.green * primary_weight) + limited_surface.green * limited_light.green * square * 2.0f;
		record->secondary_color.blue = (record->primary_color.blue * primary_weight) + limited_surface.blue * limited_light.blue * square * 2.0f;
		record->secondary_direction = record->primary_direction;
		lighting_negate(&record->secondary_direction);
		vector3d_apply_axis_rotation(&record->secondary_direction, g_real_math_up3d,
			(real)sin(parameters->secondary_turn * g_math_degrees_to_radians),
			(real)cos(parameters->secondary_turn * g_math_degrees_to_radians));

		// The ambient color uses the bias. The shadow intensity curve takes twice the original
		// light's luminance, clamped to [0, 1].
		lighting_pin_color(&adjusted, &parameters->ambient_lower, &parameters->ambient_upper, &record->ambient_color);
		vector3f_negate_inline(&unit_direction, &record->shadow_direction);
		// A flat shadow is tilted downward. Normalizing it again can bring z back above the limit.
		if (record->shadow_direction.k > k_object_shadow_z_limit_before_normalization)
		{
			record->shadow_direction.k = lighting_pinned(record->shadow_direction.k, -1.0f,
				k_object_shadow_z_limit_before_normalization);
			lighting_normalize_ordered(&record->shadow_direction, length_sq3f(&record->shadow_direction));
		}
		real luminance = 2.0f * (0.11f * light_color->blue + 0.59f * light_color->green + 0.3f * light_color->red);
		luminance = lighting_pin(luminance, 0.0f, 1.0f);
		record->shadow_intensity = lighting_function(&parameters->shadow_intensity_curve, luminance);

		// Direction length drives both directional lights. Ambient strength also depends on the biased color.
		real primary_scale = lighting_function(&parameters->primary_scale, length);
		real secondary_scale = lighting_function(&parameters->secondary_scale, length);
		vector3f_scale(&record->primary_color_vector, primary_scale, &record->primary_color_vector);
		vector3f_scale(&record->secondary_color_vector, secondary_scale, &record->secondary_color_vector);
		real fade = 1.0f - (k_object_ambient_loss_change * length + k_object_ambient_loss_base);
		// Ambient light uses more precise color weights than the shadow above.
		real adjusted_luminance = 0.114f * adjusted.blue + 0.587f * adjusted.green + 0.299f * adjusted.red;
		real ambient_scale = lighting_function(&parameters->ambient_scale, adjusted_luminance) *
			fade * k_object_tag_ambient_scale;
		vector3f_scale(&record->ambient_color_vector, ambient_scale, &record->ambient_color_vector);
		result = true;
	}
	return result;
}

// The fallback's steepness limit counts as radians, although 15 looks like degrees. Scripts can change it.
// At the default of 15, the cosine is about -0.76. vector3f_limit_steepness sets the vertical component to
// about 0.76 for a negative input and -0.76 otherwise. Light from above then shines upward.
real g_object_lighting_steepness_limit = 15.0f;
real g_object_lighting_fill_turn_degrees = 5.0f;

// Turns a light sample into the ambient color, the two lights and the shadow that an object is drawn with. The
// lighting tag of the scenario takes precedence over that of the globals. Without an entry for the kind of object
// fixed numbers are used, with a brighter ambient color for bipeds, vehicles and weapons.
// @retail 0xd4080
void object_lighting_build_record(long object_type, s_light_sample const *sample, long takes_several_samples, s_lighting_record *record)
{
	// takes_several_samples has no effect. Its reads, the temporary values and the order of terms match the
	// original's code.
	long const *const flag_reference = &takes_several_samples;
	long flag_value = *flag_reference;
	(void)flag_value;
	s_loaded_scenario *scenario = g_scenario;
	vector3f const *direction = &sample->direction;
	real length = magnitude3d(direction);
	bool is_brighter = false;
	if (object_type == _object_kind_biped || object_type == _object_kind_vehicle || object_type == _object_kind_weapon)
		is_brighter = true;
	vector3f unit_direction = *direction;
	real length_squared = basis_dot_xzy(&unit_direction, &unit_direction);
	record->direction_length = lighting_normalize_ordered(&unit_direction, length_squared);
	color3f surface_color, light_color;
	unpack_color3f(sample->surface_color, &surface_color);
	unpack_color3f(sample->light_color, &light_color);
	long tag_index = scenario->lighting_parameters_index;
	s_lighting_parameters_tag *lighting_tag;
	if (tag_index != NONE)
		lighting_tag = (s_lighting_parameters_tag *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
	else
		lighting_tag = (s_lighting_parameters_tag *)g_tag_instances[g_globals_tag->lighting_parameters_index & k_tag_index_mask].bytes;
	bool found = lighting_tag &&
		object_lighting_apply_parameters(object_type, sample, lighting_tag, record, &surface_color, &light_color);
	if (!found)
	{
		// The fallback steepness limit goes to cos without the conversion from degrees that the tag's limit gets.
		color3f *primary_color = &record->primary_color;
		*primary_color = light_color;
		vector3f_limit_steepness(&unit_direction, &record->primary_direction, g_object_lighting_steepness_limit);
		lighting_negate(&record->primary_direction);
		// The secondary light, blended with the primary one where the light comes from all sides
		real square = length * length;
		color3f limited = surface_color;
		limited.red = lighting_pin(limited.red, k_secondary_surface_lower, k_secondary_surface_upper);
		limited.green = lighting_pin(limited.green, k_secondary_surface_lower, k_secondary_surface_upper);
		limited.blue = lighting_pin(limited.blue, k_secondary_surface_lower, k_secondary_surface_upper);
		record->secondary_color.red = pinned_real((light_color.red * limited.red) * 2.0f, 0.0f, 1.0f);
		record->secondary_color.green = pinned_real((light_color.green * limited.green) * 2.0f, 0.0f, 1.0f);
		record->secondary_color.blue = pinned_real((light_color.blue * limited.blue) * 2.0f, 0.0f, 1.0f);
		record->secondary_color.red = record->secondary_color.red > 0.0f ? record->secondary_color.red : 0.0f;
		record->secondary_color.green = record->secondary_color.green > 0.0f ? record->secondary_color.green : 0.0f;
		record->secondary_color.blue = record->secondary_color.blue > 0.0f ? record->secondary_color.blue : 0.0f;
		record->secondary_color.red = (1.0f - square) * record->primary_color.red + record->secondary_color.red * square;
		record->secondary_color.green = (1.0f - square) * record->primary_color.green + record->secondary_color.green * square;
		record->secondary_color.blue = (1.0f - square) * record->primary_color.blue + record->secondary_color.blue * square;
		record->secondary_direction = record->primary_direction;
		lighting_negate(&record->secondary_direction);
		vector3d_apply_axis_rotation(&record->secondary_direction, g_real_math_up3d,
			(real)sin(g_object_lighting_fill_turn_degrees * k_radians_per_degree),
			(real)cos(g_object_lighting_fill_turn_degrees * k_radians_per_degree));
		// The ambient color, the shadow and the strength of the lights
		record->ambient_color = light_color;
		vector3f_negate_inline(&unit_direction, &record->shadow_direction);
		record->shadow_direction.k *= 2.0f;
		vector3f_normalize_get_length(&record->shadow_direction);
		real brightness = k_object_bright_ambient_response;
		real luminance = 0.114f * light_color.blue + 0.587f * light_color.green + 0.299f * light_color.red;
		if (!is_brighter)
			brightness = k_object_default_ambient_response;
		real response = (brightness - k_object_dark_ambient_response) * luminance + k_object_dark_ambient_response;
		real ambient_scale = (1.0f - (k_object_ambient_loss_change * length + k_object_ambient_loss_base)) * response;
		vector3f_scale(&record->ambient_color_vector, ambient_scale, &record->ambient_color_vector);
		// As light grows more directional, the primary scale gains what the secondary loses.
		real delta = k_object_directional_light_change * length;
		vector3f_scale(&record->primary_color_vector, delta + k_object_directional_light_base, &record->primary_color_vector);
		real secondary_scale = k_object_directional_light_base - delta;
		vector3f_scale(&record->secondary_color_vector, secondary_scale, &record->secondary_color_vector);
		record->shadow_intensity = 1.0f;
	}
	record->primary_color.red = lighting_pin(record->primary_color.red, 0.0f, 1.0f);
	record->primary_color.green = lighting_pin(record->primary_color.green, 0.0f, 1.0f);
	record->primary_color.blue = lighting_pin(record->primary_color.blue, 0.0f, 1.0f);
	record->secondary_color.red = lighting_pin(record->secondary_color.red, 0.0f, 1.0f);
	record->secondary_color.green = lighting_pin(record->secondary_color.green, 0.0f, 1.0f);
	record->secondary_color.blue = lighting_pin(record->secondary_color.blue, 0.0f, 1.0f);
	record->ambient_color.red = lighting_pin(record->ambient_color.red, 0.0f, 1.0f);
	record->ambient_color.green = lighting_pin(record->ambient_color.green, 0.0f, 1.0f);
	record->ambient_color.blue = lighting_pin(record->ambient_color.blue, 0.0f, 1.0f);
}

#undef lighting_pin

#include "bitmap_texture_fetch.h"

// Returns the texture if its cache entry remains valid beyond this frame, otherwise NULL.
// The samples below use s_bitmap_element for pixels. The cache takes the same record as
// s_bitmap_data and the loader as s_bitmap_view.
PRIVATE inline D3DTexture *surface_bitmap_cached(s_bitmap_data *bitmap)
{
	s_bitmap_predict_view *view = (s_bitmap_predict_view *)bitmap;
	D3DTexture *texture = NULL;
	if (view->last_valid_frame > g_texture_cache_frame_index)
		texture = view->texture;
	return texture;
}

// Returns the bitmap's cached texture or, if it is no longer valid, one that the flags and the bias choose.
// Returns NULL if neither the lookup nor the fetch supplies a texture.
PRIVATE __forceinline D3DTexture *surface_bitmap_texture(s_bitmap_data *bitmap, dword flags, real bias)
{
	s_bitmap_predict_view *view = (s_bitmap_predict_view *)bitmap;
	D3DTexture *texture = surface_bitmap_cached(bitmap);
	if (!texture)
	{
		// The processor starts loading what the cache reads next.
		_mm_prefetch((char const *)&view->flags, _MM_HINT_T0);
		_mm_prefetch((char const *)&view->block_index_0, _MM_HINT_T0);
		_mm_prefetch((char const *)&view->block_index_1, _MM_HINT_T0);
		_mm_prefetch((char const *)&view->block_index_2, _MM_HINT_T0);
		_mm_prefetch((char const *)view->texture, _MM_HINT_T0);
		texture = texture_cache_bitmap_get_texture(bitmap, flags, bias);
		if (!texture)
			texture = texture_cache_bitmap_fetch_texture(bitmap, flags, bias);
	}
	return texture;
}

// Looks up the bitmap's texture without requesting a load. Returns NULL if the cache supplies none.
// The bias helps the cache choose full, half or quarter size.
// A higher bias favors smaller textures. The cache can also supply a shared texture.
// @retail 0xd15e0
D3DTexture *bitmap_get_texture_at_bias(s_bitmap_data *bitmap, real bias)
{
	return surface_bitmap_texture(bitmap, 0, bias);
}

// Returns the full-size texture if available or requests it without waiting for the load.
// @retail 0xd1630
D3DTexture *bitmap_request_full_texture(s_bitmap_data *bitmap)
{
	return surface_bitmap_texture(bitmap, k_bitmap_fetch_load_flag | k_bitmap_fetch_full_size_flag, 0.0f);
}

// Looks for the full-size texture without requesting a load or waiting for one.
// @retail 0xd1680
D3DTexture *bitmap_find_full_texture(s_bitmap_data *bitmap)
{
	return surface_bitmap_texture(bitmap, k_bitmap_fetch_full_size_flag, 0.0f);
}

// Samples a lightmap bitmap and returns an e_light_sample_result. If only a smaller texture is available,
// it requests full size, samples the texture in memory and returns _light_sample_from_small_bitmap.
// If bitmap_from_surface fails, it returns _light_sample_not_loaded. If that call succeeds without pixel
// data, bitmap_sample_color gives white and the result stays _light_sample_from_small_bitmap.
// Failure writes black unless baked lighting is missing or the bitmap tag index is NONE.
// @retail 0xd2f90
long lightmap_sample_bitmap(long flags, short bitmap_index, long palette_index, real u, real v, color3f *out)
{
	long result = _light_sample_not_loaded;
	byte temporary[sizeof(s_bitmap_element)];
	if (g_level_baked_lighting && g_level_baked_lighting->count > 0)
	{
		s_level_lightmap *lightmap = g_level_baked_lighting->lighting;
		if (lightmap->bitmap_tag_index != NONE)
		{
			s_bitmap_element *bitmap = bitmap_tag_get_bitmap(lightmap->bitmap_tag_index, bitmap_index);
			if ((flags & k_light_sample_waits_for_bitmaps_flag) && bitmap &&
				!bitmap_find_full_texture((s_bitmap_data *)bitmap))
				bitmap_get_full_texture((s_bitmap_view *)bitmap);
			if (bitmap)
			{
				// Without a texture, the bitmap's own pixels can still supply color.
				if (!bitmap_get_texture_at_bias((s_bitmap_data *)bitmap, 0.0f))
				{
					if (!bitmap->base_address)
					{
						bitmap_request_texture((s_bitmap_view *)bitmap, 0.0f);
						result = _light_sample_not_loaded;
					}
					else
						result = _light_sample_taken;
				}
				else if (bitmap_find_full_texture((s_bitmap_data *)bitmap))
					result = _light_sample_taken;
				else
				{
					// A smaller texture can stand in while full resolution loads.
					bitmap_request_full_texture((s_bitmap_data *)bitmap);
					if (bitmap_from_surface((D3DSurface *)bitmap_get_texture_at_bias((s_bitmap_data *)bitmap, 0.0f),
						temporary))
					{
						result = _light_sample_from_small_bitmap;
						bitmap = (s_bitmap_element *)temporary;
					}
					else
						bitmap = NULL;
				}
			}
			// Some lightmaps store a palette index at each pixel.
			if (result != _light_sample_not_loaded && bitmap)
			{
				point2f uv = { u, v };
				dword pixel = bitmap_sample_color(bitmap, &uv, 1.0f);
				if (bitmap->format == _bitmap_format_palette)
					pixel = lightmap_palette_get_color(palette_index, pixel);
				unpack_color3f(pixel, out);
			}
			else
			{
				out->blue = 0.0f;
				out->green = 0.0f;
				out->red = 0.0f;
			}
		}
	}
	return result;
}

// Samples the color of the tag's first bitmap at texture coordinates u and v and returns true.
// Failure writes black and returns false. The color comes from the texture in memory or, without one, from
// the bitmap's own pixels. If both are missing, it requests a texture without using it in this call.
// The wait flag requests the full-size texture first and waits for it.
// No palette is applied, so a palette index is read as if it were a color. If the texture turns out to have
// no pixel data, bitmap_sample_color gives white and the function still returns true.
// @retail 0xd30d0
bool surface_sample_base_texture(long bitmap_tag_index, long flags, real u, real v, color3f *out)
{
	bool result = true;
	byte temporary[sizeof(s_bitmap_element)];
	s_bitmap_element *sample_bitmap = NULL;
	s_bitmap_element *bitmap = NULL;
	if (bitmap_tag_index != NONE)
	{
		s_bitmap_tag *definition = g_tag_instances[bitmap_tag_index & k_tag_index_mask].bitmap;
		if (definition && definition->bitmap_count > 0)
			bitmap = definition->bitmaps;
	}
	if ((flags & k_light_sample_waits_for_bitmaps_flag) && bitmap && !bitmap_find_full_texture((s_bitmap_data *)bitmap))
		bitmap_get_full_texture((s_bitmap_view *)bitmap);
	if (bitmap)
	{
		if (!bitmap_get_texture_at_bias((s_bitmap_data *)bitmap, 0.0f))
		{
			if (bitmap->base_address)
				sample_bitmap = bitmap;
			else
				bitmap_request_texture((s_bitmap_view *)bitmap, 0.0f);
		}
		else if (bitmap_from_surface((D3DSurface *)bitmap_get_texture_at_bias((s_bitmap_data *)bitmap, 0.0f), temporary))
			sample_bitmap = (s_bitmap_element *)temporary;
	}
	if (sample_bitmap)
	{
		point2f uv = { u, v };
		unpack_color3f(bitmap_sample_color(sample_bitmap, &uv, 1.0f), out);
	}
	else
	{
		out->blue = 0.0f;
		out->green = 0.0f;
		out->red = 0.0f;
		result = false;
	}
	return result;
}

// Samples the lightmap at a point on a triangle of the level and returns true if out has the color, with each
// component limited to 0 through 1. A triangle of an object, a geometry block that is not there or a sample from a
// smaller bitmap gives false. A successful mesh lookup is taken to give a valid geometry pointer, although the cluster
// lookup can give null. On success the value written to weight is indeterminate.
// @retail 0xd16d0
bool lightmap_sample_triangle(s_structure_lightmap_triangle const *triangle, color3f *out, real *weight)
{
	bool result = false;
	/* Never assigned: the original returns whatever is in this place, and its one caller ignores it. */
	real sample_weight;
	if (triangle->object_index == NONE)
	{
		s_draw_geometry *geometry = NULL;
		if (lightmap_get_triangle_mesh(triangle, &geometry))
		{
			s_level_lightmap *lightmap = g_level_baked_lighting->lighting;
			long index = triangle->instance_index;
			real v = 0.0f, u = 0.0f;
			long palette_index;
			long bitmap_index;
			if (index != NONE)
			{
				s_lightmap_bitmap_entry const *entry = &lightmap->instance_bitmaps[index];
				palette_index = entry->palette_index;
				bitmap_index = entry->bitmap_index;
			}
			else
			{
				s_lightmap_bitmap_entry const *entry = &lightmap->cluster_bitmaps[triangle->cluster_index];
				palette_index = entry->palette_index;
				bitmap_index = entry->bitmap_index;
			}

			color3f color = *g_color_rgb_gray;
			lightmap_interpolate_uv(geometry, triangle->triangle_index, triangle->u, triangle->v, &u, &v);
			if (lightmap_sample_bitmap(0, bitmap_index, palette_index, u, v, &color) == _light_sample_taken)
			{
				result = true;
				*weight = sample_weight;
				if (0.0f > color.red)
					color.red = 0.0f;
				else if (color.red > 1.0f)
					color.red = 1.0f;
				if (0.0f > color.green)
					color.green = 0.0f;
				else if (color.green > 1.0f)
					color.green = 1.0f;
				if (0.0f > color.blue)
					color.blue = 0.0f;
				else if (color.blue > 1.0f)
					color.blue = 1.0f;
				*out = color;
			}
		}
	}
	return result;
}

// Writes the lightmap color at a collision or black and always returns false.
// The triangle lookup leaves object_index uninitialized. lightmap_sample_triangle reads the
// lightmap only if that field happens to equal NONE. Otherwise the color stays black.
// The decal creation code never uses the color because this function returns false.
// @retail 0xd47d0
bool __stdcall lightmap_get_collision_color(s_collision_test_result const *hit, color3f *out)
{
	s_structure_lightmap_triangle triangle;
	// The pointer load matches the original's code.
	*out = ((color4f const *)g_color_argb_black)->rgb;
	if (g_level_baked_lighting && structure_get_lightmap_triangle(hit, &triangle))
	{
		real weight;
		lightmap_sample_triangle(&triangle, out, &weight);
	}
	return false;
}

// Clamps the three channels to the range that pack_color3f expects.
PRIVATE __forceinline void surface_pin_color(color3f *color)
{
	pin_real(&color->red, 0.0f, 1.0f);
	pin_real(&color->green, 0.0f, 1.0f);
	pin_real(&color->blue, 0.0f, 1.0f);
}

/* Unpacks the five 16-bit values of a light transfer sample. */
PRIVATE __forceinline void surface_sample_unpack(short const *source, s_sample_point *point)
{
	point->index = (real)source[0];
	point->weight[0] = dequantize16(source[1]);
	point->weight[1] = dequantize16(source[2]);
	point->weight[2] = dequantize16(source[3]);
	point->weight[3] = dequantize16(source[4]);
}

// Samples light at a point on a triangle and returns an e_light_sample_result. Success can leave the sample
// untouched. Levels use baked vertex colors or lightmaps. Objects can combine baked mesh light with light
// calculated for the object this frame, called light transfer. The material bitmap supplies the surface color.
// @retail 0xd1e10
long __stdcall surface_lighting_sample_triangle(void const *triangle_address, s_light_sample *sample, long flags,
	bool hits_objects)
{
	s_structure_lightmap_triangle const *triangle = (s_structure_lightmap_triangle const *)triangle_address;
	long result = _light_sample_without_surface;
	if (triangle->object_index == NONE)
	{
		s_draw_geometry *geometry = NULL;
		if (lightmap_get_triangle_mesh(triangle, &geometry))
		{
			s_geometry_part_range *part = TABLE_ENTRY(s_geometry_part_range, geometry->parts, triangle->part_index);
			if (geometry_part_skips_lightmap(part->type))
			{
				// A part without a lightmap counts as sampled. The gray sample is only for callers that also ask for
				// objects.
				if ((byte)hits_objects)
				{
					sample->direction.i = 0.0f;
					sample->direction.j = 0.0f;
					sample->surface_color = k_light_sample_unlit_gray;
					sample->light_color = k_light_sample_unlit_gray;
					sample->direction.k = -1.0f;
				}
				return _light_sample_taken;
			}
			// The baked light, from the colors of the vertices or a bitmap of the lightmap
			real base_v = 0.0f, base_u = 0.0f;
			real v = 0.0f, u = 0.0f;
			s_level_lightmap *baked = g_level_baked_lighting->lighting;
			long index = triangle->instance_index;
			long bitmap_index = NONE;
			long palette_index = NONE;
			bool per_vertex;
			if (index != NONE &&
				TABLE_ENTRY(s_structure_geometry_instance, g_loaded_level_section->instances,
					triangle->instance_index)->uses_vertex_lightmap != 0)
				per_vertex = true;
			else
			{
				s_lightmap_bitmap_entry *entry = index != NONE ? &baked->instance_bitmaps[index] :
					&baked->cluster_bitmaps[triangle->cluster_index];
				palette_index = entry->palette_index;
				bitmap_index = entry->bitmap_index;
				per_vertex = false;
			}
			long bitmap_tag_index = geometry_material_get_bitmap(
				TABLE_ENTRY(s_material_shader_reference, g_loaded_level_section->materials, part->material_index));
			vector3f direction = *g_real_math_up3d;
			color3f surface_color = *g_color_rgb_pink;
			color3f light_color = *g_color_rgb_yellow;
			if (!per_vertex)
			{
				lightmap_interpolate_uv(geometry, triangle->triangle_index, triangle->u, triangle->v, &u, &v);
				result = lightmap_sample_bitmap(flags, bitmap_index, palette_index, u, v, &light_color);
			}
			else
			{
				s_geometry_stream *stream = lightmap_load_vertex_color_stream(index, baked, true, NONE);
				if (stream)
				{
					lightmap_interpolate_vertex_color(stream, triangle->triangle_index, geometry, triangle->u, triangle->v, &light_color);
					result = _light_sample_taken;
				}
				else
					result = _light_sample_not_loaded;
			}
			// The color of the surface itself, from the bitmap of its material, and the direction of the light
			surface_interpolate_base_uv(geometry, triangle->triangle_index, triangle->u, triangle->v, &base_u, &base_v);
			if (!surface_sample_base_texture(bitmap_tag_index, flags, base_u, base_v, &surface_color))
				surface_color.red = surface_color.green = surface_color.blue = 0.5f;
			surface_interpolate_light_direction(geometry, triangle->u, triangle->v, triangle->triangle_index, &direction);
			surface_pin_color(&surface_color);
			surface_pin_color(&light_color);
			sample->surface_color = pack_color3f(&surface_color);
			sample->light_color = pack_color3f(&light_color);
			sample->direction = direction;
		}
	}
	else
	{
		// The second pointer to the triangle matches the original's code.
		s_structure_lightmap_triangle const *record = (s_structure_lightmap_triangle const *)triangle_address;
		long section_index = record->section_index;
		if (section_index != NONE)
		{
			s_render_model_tag_view *definition =
				(s_render_model_tag_view *)g_tag_instances[triangle->render_model_index & k_tag_index_mask].bytes;
			s_draw_geometry *geometry = TABLE_ENTRY(s_model_section_record, definition->sections, section_index)->geometry;
			word const *corners = geometry->indices + triangle->first_index;
			// Only light transfer changes the return code. If sampling it fails, the result is
			// _light_sample_not_loaded. Mesh colors can still fill the sample.
			// A model without transfer data would leave the result at _light_sample_without_surface
			// even with mesh colors. Both triangle searches exclude such models in object_get_lightmap_models.
			// The repeated assignments match the original's code.
			bool transfer_valid = false;
			color3f transfer_color;
			vector3f transfer_direction;
			if (definition->light_transfer_count > 0)
			{
				s_light_transfer_definition *resource = definition->light_transfer;
				s_stream_description *stream = (s_stream_description *)light_transfer_get_vertex_stream(
					triangle->object_index, resource, section_index);
				if (stream)
				{
					byte *data = stream->data + stream->data_offset;
					// Each vertex stores a block index and four weights as shorts or floats.
					// The sampler writes the three RGB components through a vector pointer.
					if (stream->format != _vertex_layout_packed_light_transfer)
					{
						s_sample_point *sample_a = (s_sample_point *)data + corners[0];
						s_sample_point *sample_b = (s_sample_point *)data + corners[1];
						s_sample_point *sample_c = (s_sample_point *)data + corners[2];
						transfer_valid = light_transfer_sample_triangle(triangle->object_index, triangle->node_index,
							&transfer_direction, triangle->region_index, sample_a, sample_b, sample_c,
							triangle->u, triangle->v, (vector3f *)&transfer_color);
					}
					else
					{
						s_sample_point point_a;
						s_sample_point point_b;
						s_sample_point point_c;
						// The block index takes one short, as does each weight.
						enum { k_shorts_per_sample = 1 + (long)NUMBEROF(point_a.weight) };
						short *sample_a = (short *)data + corners[0] * k_shorts_per_sample;
						short *sample_b = (short *)data + corners[1] * k_shorts_per_sample;
						short *sample_c = (short *)data + corners[2] * k_shorts_per_sample;
						surface_sample_unpack(sample_a, &point_a);
						surface_sample_unpack(sample_b, &point_b);
						surface_sample_unpack(sample_c, &point_c);
						transfer_valid = light_transfer_sample_triangle(triangle->object_index, triangle->node_index,
							&transfer_direction, triangle->region_index, &point_a, &point_b, &point_c,
							triangle->u, triangle->v, (vector3f *)&transfer_color);
					}
				}
				if (transfer_valid)
				{
					result = _light_sample_taken;
					transfer_valid = true;
				}
				else
				{
					result = _light_sample_not_loaded;
					transfer_valid = false;
				}
			}
			// The light baked into the mesh of the model
			color3f mesh_color;
			vector3f mesh_direction;
			bool mesh_valid = surface_interpolate_mesh_color(geometry, triangle->triangle_index, triangle->u, triangle->v, &mesh_color)
				&& surface_interpolate_light_direction(geometry, triangle->u, triangle->v, triangle->triangle_index, &mesh_direction);
			// If both lights are bright enough, add their colors and blend their directions by brightness.
			if (transfer_valid && mesh_valid)
			{
				real transfer_weight = transfer_color.red * 0.3f + transfer_color.green * 0.59f + transfer_color.blue * 0.11f;
				real mesh_weight = mesh_color.red * 0.3f + mesh_color.green * 0.59f + mesh_color.blue * 0.11f;
				if (transfer_weight > k_object_light_minimum_weight && mesh_weight > k_object_light_minimum_weight)
				{
					color3f combined;
					combined.red = mesh_color.red + transfer_color.red;
					combined.green = mesh_color.green + transfer_color.green;
					combined.blue = mesh_color.blue + transfer_color.blue;
					surface_pin_color(&combined);
					sample->light_color = pack_color3f(&combined);
					real mesh_length = magnitude3d(&mesh_direction);
					if (mesh_length > k_minimum_normalizable_length)
					{
						real scale = 1.0f / mesh_length;
						vector3f_scale(&mesh_direction, scale, &mesh_direction);
					}
					real transfer_length = magnitude3d(&transfer_direction);
					if (transfer_length > k_minimum_normalizable_length)
					{
						real scale = 1.0f / transfer_length;
						vector3f_scale(&transfer_direction, scale, &transfer_direction);
					}
					// Blend the directions by luminance, normalize if possible and restore the greater original length.
					// Scaling through vector3f_scale matches the original's code.
					vector3f *out = &sample->direction;
					vector3f_scale(&mesh_direction, mesh_weight, &mesh_direction);
					vector3f_scale(&transfer_direction, transfer_weight, &transfer_direction);
					vector3f_add(&transfer_direction, &mesh_direction, out);
					vector3f_normalize_get_length(out);
					real length = transfer_length > mesh_length ? transfer_length : mesh_length;
					vector3f_scale(out, length, out);
				}
				else if (transfer_weight > k_object_light_minimum_weight)
				{
					surface_pin_color(&transfer_color);
					sample->light_color = pack_color3f(&transfer_color);
					sample->direction = transfer_direction;
				}
				else
				{
					surface_pin_color(&mesh_color);
					sample->light_color = pack_color3f(&mesh_color);
					sample->direction = mesh_direction;
				}
			}
			else if (transfer_valid)
			{
				surface_pin_color(&transfer_color);
				sample->light_color = pack_color3f(&transfer_color);
				sample->direction = transfer_direction;
			}
			else if (mesh_valid)
			{
				surface_pin_color(&mesh_color);
				sample->light_color = pack_color3f(&mesh_color);
				sample->direction = mesh_direction;
			}
			else
			{
				sample->surface_color = sample->light_color = 0;
				sample->direction = *g_real_math_up3d;
			}
			// The color of the surface itself
			real u, v;
			surface_interpolate_base_uv(geometry, triangle->triangle_index, triangle->u, triangle->v, &u, &v);
			s_geometry_part_range *part = TABLE_ENTRY(s_geometry_part_range, geometry->parts, triangle->part_index);
			long bitmap_tag_index = geometry_material_get_bitmap(
				TABLE_ENTRY(s_material_shader_reference, definition->materials, part->material_index));
			color3f sampled;
			if (surface_sample_base_texture(bitmap_tag_index, 0, u, v, &sampled))
			{
				surface_pin_color(&sampled);
				sample->surface_color = pack_color3f(&sampled);
			}
			else
				sample->surface_color = k_light_sample_missing_texture_color; // Use light bluish gray when the material bitmap cannot supply a color.
		}
	}
	return result;
}
