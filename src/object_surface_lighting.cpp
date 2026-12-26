// @flags /O2 /Ob1 /arch:SSE /Gr
/* Lights objects from the level's baked lighting: finds the surface under or around an object, samples its
   colors and normal at that point (or the sky's lights), and builds the lights the object is drawn with. Also
   holds the walk over the units attached to a unit, and a few small helpers for units. */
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
#include "render_light_setup.h"
#include "color_conversion.h"
#include "resource_requests.h"
#include "unit_actions.h"
#include "unit_object_type.h"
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
#include "game_time_and_random.h"
#include "bitmap_tag_lookups.h"
#include "render_device.h"
#include "bitmap_pixels.h"
#include "texture_creation.h"
#include "shader_external_vector.h"
#include "player_hud_markers.h"
#include "geometry_materials.h"
#include "player_team_colors.h"

PRIVATE __forceinline real pinned_real(real const &value, real minimum, real maximum)
{
	if (value < minimum)
		return minimum;
	if (value > maximum)
		return maximum;
	return value;
}

// Takes the light of the sky as a sample: the normalized sum of the directions of its lights, and their colors blended by
// their power. A 100-unit ray toward the light must hit a surface without a material, as that of the sky, or
// the ambient color is used.
// @retail 0xd1a30
long __stdcall object_lighting_sample_sky(long ignore_object_index, point3f const *point, s_light_sample *sample)
{
	s_collision_test_result collision;
	// The field is set by its offset to match the original's code. The sky test below uses a different field,
	// bsp_material_index.
	*(short *)((byte *)&collision + (long)offsetof(s_collision_test_result, material_type)) = NONE;
	long result = _light_sample_without_surface;
	if (g_render_view_storage.view_context.kind && g_render_view_storage.view_context.sky_index != NONE)
	{
		long index = g_render_view_storage.view_context.sky_index;
		s_sky_tag *sky = scenario_get_sky((short)index);
		if (sky != NULL)
		{
			vector3f direction = *g_real_math_zero_vector3d;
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
				vector3f_scale(&direction, 100.0f, &ray);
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
			sample->surface_color = 0xff555555;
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

/* Views of an object and of its definition that serve every kind of object, as this file has functions for units,
   for weapons and for all of them. */
struct s_lit_object_tag
{
	short type;
	word : 1;
	word takes_several_light_samples : 1;
	word : 14;
	byte unknown04[0x1d4 - 4];
	real boost_rise_time;
	byte unknown1d8[4];
	real boost_fall_time;
	byte unknown1e0[0x2c0 - 0x1e0];
	long magazine_count;
	struct s_object_magazine *magazines;
};

/* Of a weapon: how many rounds can be loaded, and how many carried besides */
struct s_object_magazine
{
	byte unknown00[0xa];
	short maximum_loaded_rounds;
	short maximum_reserve_rounds;
};

// This view extends s_object_common_datum with the unit and weapon fields used below.
struct s_lit_object
{
	long definition_index;
	dword unknown04 : 13;
	dword takes_several_light_samples : 1;
	dword unknown04a : 12;
	dword is_variant_child : 1;
	dword unknown04b : 5;
	byte unknown08[4];
	long next_sibling_index;
	long first_child_index;
	long parent_index;
	byte unknown18[0x30 - 0x18];
	point3f bounds_center;
	byte unknown3c[0xaa - 0x3c];
	byte type;
	byte unknownab[0x15c - 0xab];
	vector3f desired_aim_direction;
	vector3f vector168;
	byte unknown174[0x180 - 0x174];
	union
	{
		vector3f desired_look_direction;
		struct
		{
			real heat;
			real battery_used_fraction;
			real unknown188;
		};
	};
	byte unknown18c[0x1fa - 0x18c];
	byte primary_fire_ticks;
	byte secondary_fire_ticks;
	short parent_seat_index;
	byte unknown1fe[0x212 - 0x1fe];
	char current_weapon_index;
	byte unknown213[5];
	long weapon_object_indices[k_unit_weapon_slot_count];
	byte unknown228[0x22a - 0x228];
	short reserve_round_count;
	short loaded_round_count;
	byte unknown22e[0x2a0 - 0x22e];
	long replicated_parent_index;
	short replicated_seat_index;
	byte unknown2a6[2];
	long replicated_player_index;
	long replicated_actor_slot;
	byte unknown2b0[0x334 - 0x2b0];
	real boost_time;
	real boost_cooldown_time;
	byte unknown33c[2];
	short animation_control_offset;
};

CHECK_OFFSET(s_lit_object, weapon_object_indices, 0x218);
CHECK_OFFSET(s_lit_object, reserve_round_count, 0x22a);

struct s_unit_sound_trigger_view
{
	byte unknown00[8];
	long sound_tag_index;
};

struct s_lit_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	s_lit_object *object;
};

#define OBJECT_FROM_INDEX(index) (((s_lit_object_header *)g_object_headers->data)[(index) & 0xffff].object)
#define TAG_FROM_OBJECT(object) ((s_lit_object_tag *)g_tag_instances[(object)->definition_index & 0xffff].bytes)

/* Moves to the next biped or vehicle attached to the root unit, and after those to the ones
   attached to each unit that the root's model variant created. Returns false at the end. */
// @retail 0xd0690
bool unit_rider_iterator_next(s_object_child_iterator *iterator)
{
	bool result = false;

	// The root's own riders come first.
	if (iterator->root == iterator->current)
	{
		while (iterator->next != NONE)
		{
			long index = iterator->next;
			s_lit_object *child = OBJECT_FROM_INDEX(index);
			iterator->next = child->next_sibling_index;
			if ((1 << child->type) & k_object_unit_mask)
			{
				result = true;
				iterator->child_index = index;
				iterator->parent_seat_index = child->parent_seat_index;
				iterator->parent_index = child->parent_index;
				break;
			}
		}
		if (!result)
		{
			// A second pass finds units supplied by the model variant.
			long index = OBJECT_FROM_INDEX(iterator->root)->first_child_index;
			while (index != NONE)
			{
				s_lit_object *child = OBJECT_FROM_INDEX(index);
				if ((1 << child->type) & k_object_unit_mask)
				{
					if (TEST_FIELD_BIT(child->is_variant_child))
						break;
				}
				index = child->next_sibling_index;
			}
			iterator->current = index;
			if (index != NONE)
				iterator->next = OBJECT_FROM_INDEX(index)->first_child_index;
		}
	}

	// Each of those units can carry riders of its own.
	if (iterator->root != iterator->current)
	{
		while (iterator->current != NONE)
		{
			while (iterator->next != NONE)
			{
				long index = iterator->next;
				s_lit_object *child = OBJECT_FROM_INDEX(index);
				iterator->next = child->next_sibling_index;
				if ((1 << child->type) & k_object_unit_mask)
				{
					result = true;
					iterator->child_index = index;
					iterator->parent_seat_index = child->parent_seat_index;
					iterator->parent_index = child->parent_index;
					break;
				}
			}
			if (result)
				break;
			long index = OBJECT_FROM_INDEX(iterator->current)->next_sibling_index;
			while (index != NONE)
			{
				s_lit_object *child = OBJECT_FROM_INDEX(index);
				if ((1 << child->type) & k_object_unit_mask)
				{
					if (TEST_FIELD_BIT(child->is_variant_child))
						break;
				}
				index = child->next_sibling_index;
			}
			iterator->current = index;
			if (index != NONE)
				iterator->next = OBJECT_FROM_INDEX(index)->first_child_index;
		}
	}

	return result;
}

// Sets the desired aim and look of a unit to the same direction.
// @retail 0xd0930
void unit_set_aim_and_look(long object_index, vector3f *direction)
{
	s_lit_object *object = OBJECT_FROM_INDEX(object_index);

	object->desired_aim_direction = *direction;
	object->desired_look_direction = *direction;
}

// Clears the last parent, seat, player and actor slot received in unit updates.
// @retail 0xd0980
void __stdcall unit_clear_replicated_assignments(long object_index)
{
	s_lit_object *object = OBJECT_FROM_INDEX(object_index);

	object->replicated_parent_index = NONE;
	object->replicated_seat_index = NONE;
	object->replicated_player_index = NONE;
	object->replicated_actor_slot = NONE;
}

// Sets the ammunition of a unit's weapon: the fraction of its battery that is used, and the loaded and the other
// rounds of its first magazine, each from 0 to its limit.
// @retail 0xd0b70
void unit_update_weapon_ammunition(long object_index, long loaded_rounds, long reserve_rounds, real battery_used, long slot)
{
	s_lit_object *object = OBJECT_FROM_INDEX(object_index);
	long weapon_index = object->weapon_object_indices[slot];

	if (weapon_index != NONE)
	{
		s_lit_object *weapon = OBJECT_FROM_INDEX(weapon_index);
		s_lit_object_tag *tag = TAG_FROM_OBJECT(weapon);

		weapon->battery_used_fraction = battery_used;
		if (tag->magazine_count > 0)
		{
			s_object_magazine *magazine = tag->magazines;

			weapon->loaded_round_count = (short)(loaded_rounds < 0 ? 0 :
				loaded_rounds > magazine->maximum_loaded_rounds ? magazine->maximum_loaded_rounds : loaded_rounds);
			weapon->reserve_round_count = (short)(reserve_rounds < 0 ? 0 :
				reserve_rounds > magazine->maximum_reserve_rounds ? magazine->maximum_reserve_rounds : reserve_rounds);
		}
	}
}

// Clears the sound of the unit's animation state if it is the one given. Called when that sound stops.
// @retail 0xd0dc0
void unit_animation_clear_sound_trigger(long object_index, long sound_tag_index)
{
	s_lit_object *object = OBJECT_FROM_INDEX(object_index);
	// The periodic layer starts at 0x30 in the animation control. Its sound tag is at 0x38.
	s_unit_sound_trigger_view *entry = (s_unit_sound_trigger_view *)((byte *)object + object->animation_control_offset + 0x30);

	if (entry->sound_tag_index == sound_tag_index)
		entry->sound_tag_index = NONE;
}

// Boost strength rises from 0 to 1 over the rise time. During recovery it falls with the time remaining
// above boost_cooldown_time, reaching zero when only the cooldown remains.
// @retail 0xd1210
real unit_get_boost_fraction(long object_index)
{
	s_lit_object *object = OBJECT_FROM_INDEX(object_index);

	if (object->boost_time > 0.0f)
	{
		s_lit_object_tag *tag = TAG_FROM_OBJECT(object);

		if (object->boost_cooldown_time == 0.0f)
		{
			if (tag->boost_rise_time > object->boost_time)
				return object->boost_time / tag->boost_rise_time;
			return 1.0f;
		}
		if (object->boost_time > object->boost_cooldown_time)
			return (object->boost_time - object->boost_cooldown_time) / tag->boost_fall_time;
	}
	return 0.0f;
}

// Returns the other hand's firing blend: 1 right after a shot or a failed shot, falling to 0 in 0.3 seconds. The
// weapon in the current slot looks at the second hand's timer, any other weapon at the first hand's. Returns
// 1 without a unit or weapon.
// @retail 0xd1490
real unit_weapon_get_barrel_blend(long object_index, long weapon_index)
{
	real result = 1.0f;

	if (object_index != NONE && weapon_index != NONE)
	{
		s_lit_object *object = OBJECT_FROM_INDEX(object_index);
		short slot = object->current_weapon_index;
		long current = NONE;
		byte counter;

		if (slot != NONE)
			current = object->weapon_object_indices[slot];
		if (current == weapon_index)
		{
			counter = object->secondary_fire_ticks;
			if (counter > 0)
			{
				real value = (real)counter * g_game_time_globals->seconds_per_tick * (10.0f / 3.0f);
				if (0.0f > value)
					result = 0.0f;
				else if (value > 1.0f)
					result = 1.0f;
				else
					result = value;
			}
			else
				result = 0.0f;
			return result;
		}
		counter = object->primary_fire_ticks;
		if (counter > 0)
		{
			real value = (real)counter * g_game_time_globals->seconds_per_tick * (10.0f / 3.0f);
			if (0.0f > value)
				result = 0.0f;
			else if (value > 1.0f)
				result = 1.0f;
			else
				result = value;
		}
		else
			result = 0.0f;
	}
	return result;
}

/* The corners of a triangle, as indices of vertices */
struct s_triangle
{
	word a, b, c;
};

struct s_rgb24
{
	byte r, g, b;
};

// Sets the color stream's byte offsets to the first vertex of the instance or of the selected model section.
// An instance has one run of vertices, an object one per section. Returns null if the colors are unavailable.
// @retail 0xd35a0
s_geometry_stream *lightmap_get_vertex_color_block(long index, s_level_lightmap *lightmap, bool instance, long section_index)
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
		result = &resource->runtime->streams[1];
		long offset;
		if (result->description.format == _vertex_layout_color)
			offset = *first_vertex * 4;
		else
			offset = *first_vertex * 3;
		result->description.data_offset = offset;
		result->description.offset = offset;
	}
	return result;
}

// Finds the geometry of the structure cluster or instance a triangle is in. Returns false when it is not
// loaded or when the triangle belongs to an object.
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

/* Unpacks a signed 16-bit value to the range -1 to 1. */
static inline real dequantize16(short value)
{
	return ((real)value * 2.0f + 1.0f) * (1.0f / 65535.0f);
}

static inline void unpack_point(byte *data, long index, point2f *point)
{
	short *p = (short *)data + index * 2;

	point->x = dequantize16(p[0]);
	point->y = dequantize16(p[1]);
}

// The second stream of a geometry holds its texture coordinates. The functions below look for the streams of the
// baked light from the fourth on, and take the last one if none has the right layout.

// Interpolates the lightmap coordinates of a point on a triangle. Without a fourth stream the outputs stay
// unchanged.
// @retail 0xd2bf0
void lightmap_interpolate_uv(s_draw_geometry *geometry, long triangle_index, real u, real v, real *out_u, real *out_v)
{
	long i = 3;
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
	s_geometry_stream const *stream = geometry->streams + 1;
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
		short *pa = (short *)data + triangle->a * 2;
		short *pb = (short *)data + triangle->b * 2;
		short *pc = (short *)data + triangle->c * 2;
		real ax = (real)pa[0], ay = (real)pa[1];
		real bx = (real)pb[0], by = (real)pb[1];
		real cx = (real)pc[0], cy = (real)pc[1];
		point2f a, b, c;
		a.x = (ax * 2.0f + 1.0f) * (1.0f / 65535.0f);
		a.y = (ay * 2.0f + 1.0f) * (1.0f / 65535.0f);
		b.x = (bx * 2.0f + 1.0f) * (1.0f / 65535.0f);
		b.y = (by * 2.0f + 1.0f) * (1.0f / 65535.0f);
		c.x = (cx * 2.0f + 1.0f) * (1.0f / 65535.0f);
		c.y = (cy * 2.0f + 1.0f) * (1.0f / 65535.0f);

		*out_u = (c.x - a.x) * v + (b.x - a.x) * u + a.x;
		*out_v = (c.y - a.y) * v + (b.y - a.y) * u + a.y;
	}
	*out_u = pinned_real(*out_u, -1000.0f, 1000.0f);
	*out_v = pinned_real(*out_v, -1000.0f, 1000.0f);
}

/* Unpacks a normal whose x, y and z take 11, 11 and 10 bits. */
static inline void unpack_normal(dword value, vector3f *vector)
{
	vector->i = ((real)(long)(value << 21) * (1.0f / 1048576.0f) + 1.0f) * (1.0f / 2047.0f);
	value >>= 11;
	vector->j = ((real)(long)(value << 21) * (1.0f / 1048576.0f) + 1.0f) * (1.0f / 2047.0f);
	value >>= 11;
	vector->k = ((real)(long)(value << 22) * (1.0f / 2097152.0f) + 1.0f) * (1.0f / 1023.0f);
}

// Interpolates the normals of the corners without normalizing the result. Returns false without a fourth stream.
// @retail 0xd31c0
bool surface_interpolate_normal(s_draw_geometry *geometry, real u, real v, long triangle_index, vector3f *out)
{
	long i = 3;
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

// Interpolates the colors of the corners. Returns false without a fourth stream.
// @retail 0xd33a0
bool surface_interpolate_mesh_color(s_draw_geometry *geometry, long triangle_index, real u, real v, color3f *out)
{
	long i = 3;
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

// Interpolates the baked colors that lightmap_get_vertex_color_block found, at a point on a triangle.
// @retail 0xd3630
bool lightmap_interpolate_vertex_color(s_geometry_stream *block, long triangle_index, s_draw_geometry *geometry, real u, real v, color3f *out)
{
	bool result = false;

	if (block)
	{
		s_triangle *triangle = (s_triangle *)geometry->indices + triangle_index;
		byte *data = block->description.data + block->description.data_offset;
		color3f a, b, c;

		if (block->description.format == _vertex_layout_color)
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

// Starts the rider walk at the given unit, climbing while the current object is a variant child and
// its parent is a biped or vehicle.
// @retail 0xd0620
void unit_rider_iterator_begin(s_object_child_iterator *iterator, long object_index)
{
	s_lit_object *object = OBJECT_FROM_INDEX(object_index);
	bool done = false;

	while (!done)
	{
		if (object->parent_index != NONE && TEST_FIELD_BIT(object->is_variant_child) &&
			((1 << OBJECT_FROM_INDEX(object->parent_index)->type) & k_object_unit_mask))
		{
			object_index = object->parent_index;
			object = OBJECT_FROM_INDEX(object_index);
		}
		else
			done = true;
	}

	iterator->root = object_index;
	iterator->current = object_index;
	iterator->next = object->first_child_index;
}

long __stdcall surface_lighting_sample_triangle(void const *surface, s_light_sample *sample, long flags, bool hits_objects);

/* The rays of a sample with several, and the one ray, straight down, of a plain sample */
extern vector3f const g_surface_lighting_ray_table[5] =
{
	{ -10.0f, 0.0f, 0.0f }, { 10.0f, 0.0f, 0.0f },
	{ 0.0f, -10.0f, 0.0f }, { 0.0f, 10.0f, 0.0f }, { 0.0f, 0.0f, -40.0f }
};
extern vector3f const g_surface_lighting_default_ray = { 0.0f, 0.0f, -10.0f };

// Try rays in order until a sample returns something other than _light_sample_without_surface.
// Besides level geometry, the rays can hit scenery and machines. hits_objects admits other object types
// with lightmap models too. The trace ignores object_index. Returns an e_light_sample_result.
// A surface that skips lightmapping can count as sampled without changing the sample.
// @retail 0xd2a50
long __stdcall surface_lighting_trace_rays(long flags, long object_index, bool hits_objects, s_light_sample *sample,
	long supplied_direction, point3f const *point)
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
			(vector3f const *)supplied_direction : &g_surface_lighting_default_ray;
		count = 1;
	}
	if (g_level_baked_lighting && g_level_baked_lighting->count > 0 && g_loaded_level_section)
	{
		s_level_lightmap *lightmap = g_level_baked_lighting->lighting;
		if (lightmap->bitmap_tag_index != NONE && lightmap->checksum == g_loaded_level_section->checksum)
		{
			vector3f const *direction = directions;
			// The locals share one struct to match the original's code.
			struct { long i; point3f start, hit_point; s_structure_lightmap_triangle triangle; } frame;
			for (frame.i = 0; frame.i < count;)
			{
				if (result != _light_sample_without_surface)
					break;
				point3f &start = frame.start;
				point3f &hit_point = frame.hit_point;
				s_structure_lightmap_triangle *triangle = &frame.triangle;
				// Start a thousandth of the ray before the point, so that a surface at the point counts.
				start.x = point->x - direction->i * 0.0010000000474974513f;
				start.y = point->y - direction->j * 0.0010000000474974513f;
				start.z = point->z - direction->k * 0.0010000000474974513f;
				if (lightmap_trace_triangle((bool)hits_objects, &start, direction, object_index, true, triangle, &hit_point))
					result = surface_lighting_sample_triangle(triangle, sample, flags, hits_objects);
				long next = frame.i + 1;
				frame.i = next;
				direction++;
			}
		}
	}
	return result;
}

// Samples the light at a collision, sometimes tracing down to the level. Returns an e_light_sample_result. The extra pointer
// to the sample matches the original's code.
// @retail 0xd2bb0
long surface_lighting_sample_collision(void *hit, s_light_sample *sample)
{
	s_structure_lightmap_triangle triangle;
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
#define k_flying_vehicle_types_mask ((1 << 3) | (1 << 5))

PRIVATE __forceinline bool light_sample_failed(long result)
{
	return result == _light_sample_not_loaded || result == _light_sample_without_surface || result == _light_sample_from_small_bitmap;
}

// Samples the light at the object's center. Returns 1 on success and, with the sample untouched, without baked
// lighting for the loaded level. Returns 0 on failure. If several rays fail, that counts as a failure even
// when the single ray tried next succeeds, unless a sample of the sky succeeds.
// @retail 0xd1850
long object_lighting_sample_environment(long object_index, bool hits_objects, s_light_sample *sample)
{
	bool failed = false;
	if (g_level_baked_lighting && g_level_baked_lighting->count > 0 && g_loaded_level_section)
	{
		s_level_lightmap *lightmap = g_level_baked_lighting->lighting;
		if (lightmap->bitmap_tag_index != NONE && lightmap->checksum == g_loaded_level_section->checksum)
		{
			s_lit_object *object = OBJECT_FROM_INDEX(object_index);
			s_lit_object_tag *definition = TAG_FROM_OBJECT(object);
			long flags = 0;
			if (TEST_FIELD_BIT(object->takes_several_light_samples))
				flags |= k_light_sample_several_rays_flag;
			if (TEST_FIELD_BIT(definition->takes_several_light_samples))
				flags |= k_light_sample_several_rays_flag;
			point3f *point = &object->bounds_center;
			long status = surface_lighting_trace_rays(flags, object_index, hits_objects, sample, 0, point);
			if (light_sample_failed(status))
			{
				failed = true;
				if (flags & k_light_sample_several_rays_flag)
				{
					status = surface_lighting_trace_rays(LIGHT_SAMPLE_FLAGS_ONE_RAY(flags), object_index, hits_objects, sample, 0, point);
					if (light_sample_failed(status))
						failed = true;
				}
				// For a flying object, try the sky unless the last ray already supplied a lower-resolution sample.
				if (status != _light_sample_from_small_bitmap)
				{
					short type = definition->type;
					if (type == _object_kind_vehicle)
					{
						byte *vehicle_definition = g_tag_instances[OBJECT_FROM_INDEX(object_index)->definition_index & 0xffff].bytes;
						if (!((1 << vehicle_definition[offsetof(s_vehicle_tag_definition, type)]) & k_flying_vehicle_types_mask))
							goto no_sky;
					}
					else if (type == _object_kind_biped)
					{
						if (biped_get_physics_mode(object_index) != 2)  // flying
							goto no_sky;
					}
					else if (type == _object_kind_creature)
					{
						s_creature_definition *creature_definition = (s_creature_definition *)g_tag_instances[
							OBJECT_FROM_INDEX(object_index)->definition_index & 0xffff].bytes;
						if (!(bool)((creature_definition->physics.flags >> 4) & 1))  // flying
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

/* How to turn a light sample into the lights for some kinds of objects: bit 0 of flags for all, bit (kind + 1) for
   one kind. Colors are kept between a lower and an upper one, angles are in degrees. The scales and the shadow
   intensity are functions of the length of the sample's direction or of a brightness. */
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

/* Gives the value mapped to the function's bounds, or unchanged for a color function. */
real tag_function_scale_to_bounds(s_tag_data const *function, real value);

#define lighting_pin(value, lower, upper) ((value) < (lower) ? (lower) : (value) > (upper) ? (upper) : (value))

PRIVATE __forceinline real lighting_pinned(real const &value, real const &minimum, real const &maximum)
{
	if (value < minimum)
		return minimum;
	if (value > maximum)
		return maximum;
	return value;
}

PRIVATE __forceinline void lighting_pin_color(color3f const *input, color3f const *lower, color3f const *upper, color3f *out)
{
	out->red = lighting_pinned(input->red, lower->red, upper->red);
	out->green = lighting_pinned(input->green, lower->green, upper->green);
	out->blue = lighting_pinned(input->blue, lower->blue, upper->blue);
}

PRIVATE __forceinline real lighting_function(s_tag_data const *function, real input)
{
	return tag_function_scale_to_bounds(function, tag_function_evaluate_fraction(function, input, 1.0f));
}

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
	if (!(fabs(magnitude) < 0.0001f))
	{
		real inverse = 1.0f / magnitude;
		v->i = inverse * v->i;
		v->j = v->j * inverse;
		v->k = v->k * inverse;
		return magnitude;
	}
	return 0.0f;
}

// Builds the light of an object from the last entry of the tag that holds for its kind, or returns false if none
// does. surface_color and light_color are the colors of the sample.
// @retail 0xd37f0
bool object_lighting_apply_parameters(long type, s_light_sample const *sample, s_lighting_parameters_tag *block,
	s_lighting_record *record, color3f const *surface_color, color3f const *light_color)
{
	s_lighting_parameters *parameters = NULL;
	bool result = false;
	for (long i = 0; i < block->count; i++)
	{
		s_lighting_parameters *entry = &block->entries[i];
		if ((entry->flags & (1 << (type + 1))) || (entry->flags & 1))
			parameters = entry;
	}
	if (parameters)
	{
		vector3f const *direction = &sample->direction;
		// Bias and clamp the sampled light color. The sample points toward the light, so reverse the direction after
		// limiting its steepness. The temporary values, copy into adjusted and blend order match the original's code.
		color3f adjusted;
		copy_vector((vector3f *)&adjusted, (vector3f const *)light_color);
		vector3f normal = *direction;
		real length = magnitude3d(direction);
		real bias = parameters->bias;
		record->direction_length = length;
		lighting_normalize_ordered(&normal, length_sq3f(&normal));
		adjusted.red += bias;
		adjusted.green += bias;
		adjusted.blue += bias;
		color3f primary;
		primary.red = lighting_pinned(adjusted.red, parameters->primary_lower.red, parameters->primary_upper.red);
		primary.green = lighting_pinned(adjusted.green, parameters->primary_lower.green, parameters->primary_upper.green);
		primary.blue = lighting_pinned(adjusted.blue, parameters->primary_lower.blue, parameters->primary_upper.blue);
		record->primary_color = primary;
		real steepness_limit = parameters->primary_steepness_limit * g_math_degrees_to_radians;
		vector3f_limit_steepness(&normal, &record->primary_direction, steepness_limit);
		lighting_negate(&record->primary_direction);
		// The secondary light is what the surface throws back, the more so the more the light comes from one side.
		// It falls the opposite way, turned about the up axis.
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
		vector3f_negate_inline(&normal, &record->shadow_direction);
		if (record->shadow_direction.k > -0.75f)
		{
			record->shadow_direction.k = lighting_pinned(record->shadow_direction.k, -1.0f, -0.75f);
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
		real fade = 1.0f - (0.1f * length + 0.6f);
		real adjusted_luminance = 0.114f * adjusted.blue + 0.587f * adjusted.green + 0.299f * adjusted.red;
		real ambient_scale = lighting_function(&parameters->ambient_scale, adjusted_luminance) * fade * 1.4f;
		vector3f_scale(&record->ambient_color_vector, ambient_scale, &record->ambient_color_vector);
		result = true;
	}
	return result;
}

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
	vector3f normal = *direction;
	real length_squared = basis_dot_xzy(&normal, &normal);
	record->direction_length = lighting_normalize_ordered(&normal, length_squared);
	color3f surface_color, light_color;
	unpack_color3f(sample->surface_color, &surface_color);
	unpack_color3f(sample->light_color, &light_color);
	long tag_index = scenario->lighting_parameters_index;
	s_lighting_parameters_tag *block;
	if (tag_index != NONE)
		block = (s_lighting_parameters_tag *)g_tag_instances[tag_index & 0xffff].bytes;
	else
		block = (s_lighting_parameters_tag *)g_tag_instances[g_globals_tag->lighting_parameters_index & 0xffff].bytes;
	bool found = block && object_lighting_apply_parameters(object_type, sample, block, record, &surface_color, &light_color);
	if (!found)
	{
		// Use the sampled color directly. The fallback steepness limit goes to the angle routine unchanged.
		color3f *primary_color = &record->primary_color;
		*primary_color = light_color;
		vector3f_limit_steepness(&normal, &record->primary_direction, g_object_lighting_steepness_limit);
		lighting_negate(&record->primary_direction);
		// The secondary light, blended with the primary one where the light comes from all sides
		real square = length * length;
		color3f limited = surface_color;
		limited.red = lighting_pin(limited.red, 0.25, 0.75);
		limited.green = lighting_pin(limited.green, 0.25, 0.75);
		limited.blue = lighting_pin(limited.blue, 0.25, 0.75);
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
		vector3f_negate_inline(&normal, &record->shadow_direction);
		record->shadow_direction.k *= 2.0f;
		vector3f_normalize_get_length(&record->shadow_direction);
		real brightness = 1.18f;
		real luminance = 0.114f * light_color.blue + 0.587f * light_color.green + 0.299f * light_color.red;
		if (!is_brighter)
			brightness = 0.75f;
		real response = (brightness - 0.7f) * luminance + 0.7f;
		real ambient_scale = (1.0f - (0.1f * length + 0.6f)) * response;
		vector3f_scale(&record->ambient_color_vector, ambient_scale, &record->ambient_color_vector);
		real delta = 0.05f * length;
		vector3f_scale(&record->primary_color_vector, delta + 0.4f, &record->primary_color_vector);
		real secondary_scale = 0.4f - delta;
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

PRIVATE inline D3DTexture *surface_bitmap_cached(s_bitmap_data *bitmap)
{
	s_bitmap_predict_view *view = (s_bitmap_predict_view *)bitmap;
	D3DTexture *texture = NULL;
	if (view->last_valid_frame > g_texture_cache_frame_index)
		texture = view->texture;
	return texture;
}

// Reuses the bitmap's cached texture before consulting the flags and bias or requesting a fetch.
PRIVATE __forceinline D3DTexture *surface_bitmap_texture(s_bitmap_data *bitmap, dword flags, real bias)
{
	s_bitmap_predict_view *view = (s_bitmap_predict_view *)bitmap;
	D3DTexture *texture = surface_bitmap_cached(bitmap);
	if (!texture)
	{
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

// Looks up the texture at the given level bias, allowing a shared or lower resolution texture.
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

struct s_bitmap_element;
struct s_bitmap_view;

// Samples a bitmap of the lightmap. Returns an e_light_sample_result. If only a smaller texture is available,
// it is used and the full size requested. Without baked lighting the color stays untouched. If the lightmap
// cannot be sampled it is black.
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
			s_bitmap_data *bitmap = (s_bitmap_data *)bitmap_tag_get_bitmap(lightmap->bitmap_tag_index, bitmap_index);
			if ((flags & k_light_sample_waits_for_bitmaps_flag) && bitmap && !bitmap_find_full_texture(bitmap))
				bitmap_get_full_texture((s_bitmap_view *)bitmap);
			if (bitmap)
			{
				// Without a texture, the bitmap's own pixels can still supply color.
				if (!bitmap_get_texture_at_bias(bitmap, 0.0f))
				{
					if (!((s_bitmap_element *)bitmap)->base_address)
					{
						bitmap_request_texture((s_bitmap_view *)bitmap, 0.0f);
						result = _light_sample_not_loaded;
					}
					else
						result = _light_sample_taken;
				}
				else if (bitmap_find_full_texture(bitmap))
					result = _light_sample_taken;
				else
				{
					// A smaller texture can stand in while full resolution loads.
					bitmap_request_full_texture(bitmap);
					if (bitmap_from_surface((D3DSurface *)bitmap_get_texture_at_bias(bitmap, 0.0f), temporary))
					{
						result = _light_sample_from_small_bitmap;
						bitmap = (s_bitmap_data *)temporary;
					}
					else
						bitmap = NULL;
				}
			}
			// Some lightmaps store a palette index at each pixel.
			if (result != _light_sample_not_loaded && bitmap)
			{
				point2f uv = { u, v };
				dword pixel = bitmap_sample_color((s_bitmap_element const *)bitmap, &uv, 1.0f);
				if (((s_bitmap_element *)bitmap)->format == _bitmap_format_palette)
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

// Samples the first bitmap of a bitmap tag, for the color of the surface itself. When it is not loaded this gives
// black, returns false and asks for it.
// @retail 0xd30d0
bool surface_sample_base_texture(long tag, long flags, real u, real v, color3f *out)
{
	bool result = true;
	byte temporary[sizeof(s_bitmap_element)];
	s_bitmap_data *sample_bitmap = NULL;
	s_bitmap_data *bitmap = NULL;
	if (tag != NONE)
	{
		s_bitmap_tag *definition = (s_bitmap_tag *)g_tag_instances[tag & 0xffff].bytes;
		if (definition && definition->bitmap_count > 0)
			bitmap = (s_bitmap_data *)definition->bitmaps;
	}
	if ((flags & k_light_sample_waits_for_bitmaps_flag) && bitmap && !bitmap_find_full_texture(bitmap))
		bitmap_get_full_texture((s_bitmap_view *)bitmap);
	if (bitmap)
	{
		if (!bitmap_get_texture_at_bias(bitmap, 0.0f))
		{
			if (((s_bitmap_element *)bitmap)->base_address)
				sample_bitmap = bitmap;
			else
				bitmap_request_texture((s_bitmap_view *)bitmap, 0.0f);
		}
		else if (bitmap_from_surface((D3DSurface *)bitmap_get_texture_at_bias(bitmap, 0.0f), temporary))
			sample_bitmap = (s_bitmap_data *)temporary;
	}
	if (sample_bitmap)
	{
		point2f uv = { u, v };
		unpack_color3f(bitmap_sample_color((s_bitmap_element const *)sample_bitmap, &uv, 1.0f), out);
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

// Samples the lightmap color at a point on a structure triangle, limited to 0 to 1. Returns false for an
// object's triangle or without a full-size bitmap.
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

			color3f color = *(color3f *)g_color_rgb_gray;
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


// Gives the lightmap color at a collision, or black. It always returns false, so its caller, the creation of
// decals, never uses the color.
// @retail 0xd47d0
bool __stdcall lightmap_get_collision_color(s_collision_test_result const *hit, color3f *out)
{
	s_structure_lightmap_triangle triangle;
	*out = *(color3f *)&g_color_argb_black->vector;
	if (g_level_baked_lighting && structure_get_lightmap_triangle(hit, &triangle))
	{
		real weight;
		lightmap_sample_triangle(&triangle, out, &weight);
	}
	return false;
}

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

// Samples the light at a point on a triangle. That of the level is baked, in the colors of its vertices or in the
// bitmaps of the lightmap. An object has what is baked into its model and what was worked out for it this frame.
// Returns an e_light_sample_result. Success can leave the sample untouched.
// @retail 0xd1e10
long __stdcall surface_lighting_sample_triangle(void const *surface, s_light_sample *sample, long flags, bool hits_objects)
{
	s_structure_lightmap_triangle const *triangle = (s_structure_lightmap_triangle const *)surface;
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
					sample->surface_color = 0xff404040;
					sample->light_color = 0xff404040;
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
			long material = geometry_material_get_bitmap(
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
				s_geometry_stream *stream = lightmap_get_vertex_color_block(index, baked, true, NONE);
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
			if (!surface_sample_base_texture(material, flags, base_u, base_v, &surface_color))
				surface_color.red = surface_color.green = surface_color.blue = 0.5f;
			surface_interpolate_normal(geometry, triangle->u, triangle->v, triangle->triangle_index, &direction);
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
		s_structure_lightmap_triangle const *record = (s_structure_lightmap_triangle const *)surface;
		long section_index = record->section_index;
		if (section_index != NONE)
		{
			s_render_model_tag_view *definition =
				(s_render_model_tag_view *)g_tag_instances[triangle->render_model_index & k_tag_index_mask].bytes;
			s_draw_geometry *geometry = TABLE_ENTRY(s_model_section_record, definition->sections, section_index)->geometry;
			word const *corners = geometry->indices + triangle->first_index;
			// Only light transfer changes the return code. Mesh colors alone can fill the sample while the result
			// stays _light_sample_without_surface. The repeated assignments match the original's code.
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
					// Five values for each vertex: 16-bit ones or floats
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
						short *sample_a = (short *)data + corners[0] * 5;
						short *sample_b = (short *)data + corners[1] * 5;
						short *sample_c = (short *)data + corners[2] * 5;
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
				&& surface_interpolate_normal(geometry, triangle->u, triangle->v, triangle->triangle_index, &mesh_direction);
			// Both lights together: the sum of the colors, and the directions weighted by their brightness
			if (transfer_valid && mesh_valid)
			{
				real transfer_weight = transfer_color.red * 0.3f + transfer_color.green * 0.59f + transfer_color.blue * 0.11f;
				real mesh_weight = mesh_color.red * 0.3f + mesh_color.green * 0.59f + mesh_color.blue * 0.11f;
				if (transfer_weight > 0.0001f && mesh_weight > 0.0001f)
				{
					color3f combined;
					combined.red = mesh_color.red + transfer_color.red;
					combined.green = mesh_color.green + transfer_color.green;
					combined.blue = mesh_color.blue + transfer_color.blue;
					surface_pin_color(&combined);
					sample->light_color = pack_color3f(&combined);
					real mesh_length = magnitude3d(&mesh_direction);
					if (mesh_length > 0.0001f)
					{
						real scale = 1.0f / mesh_length;
						vector3f_scale(&mesh_direction, scale, &mesh_direction);
					}
					real transfer_length = magnitude3d(&transfer_direction);
					if (transfer_length > 0.0001f)
					{
						real scale = 1.0f / transfer_length;
						vector3f_scale(&transfer_direction, scale, &transfer_direction);
					}
					// Blend the unit directions by luminance, then restore the greater of their original lengths.
					// Scaling through vector3f_scale matches the original's code.
					vector3f *out = &sample->direction;
					vector3f_scale(&mesh_direction, mesh_weight, &mesh_direction);
					vector3f_scale(&transfer_direction, transfer_weight, &transfer_direction);
					vector3f_add(&transfer_direction, &mesh_direction, out);
					vector3f_normalize_get_length(out);
					real length = transfer_length > mesh_length ? transfer_length : mesh_length;
					vector3f_scale(out, length, out);
				}
				else if (transfer_weight > 0.0001f)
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
			long material = geometry_material_get_bitmap(
				TABLE_ENTRY(s_material_shader_reference, definition->materials, part->material_index));
			color3f sampled;
			if (surface_sample_base_texture(material, 0, u, v, &sampled))
			{
				surface_pin_color(&sampled);
				sample->surface_color = pack_color3f(&sampled);
			}
			else
				sample->surface_color = 0xffc0c0d0;
		}
	}
	return result;
}
