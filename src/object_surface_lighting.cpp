// @flags /O2 /Ob1 /arch:SSE /Gr
/* Lights objects from the level's baked lighting: finds the surface under or around an object, samples its
   colors and normal at that point (or the sky's lights), and builds the lights the object is drawn with. Also
   holds the walk over the units attached to a unit, and a few small helpers for units. */
#include "view_context_storage.h"

#include "base_definitions.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "axis_rotation.h"
#include "globals.h"
#include "object_surface_lighting.h"
#include "geometry_cache.h"
#include "scenario_skies.h"

struct s_collision_test_result;
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
    long ignore_object_index, long ignore_unit_index, s_collision_test_result *result);
color3f *color_interpolate(color3f *result, color3f const *a, color3f const *b, dword flags, real t);
dword __cdecl pack_color3f(color3f const *color);

struct s_sky_surface_record
{
    vector3f direction;
    dword base_color;
    dword sky_light_color;
};

real vector3f_normalize_get_length(vector3f *vector);

PRIVATE __forceinline real pinned_real(real const &value, real minimum, real maximum)
{
	if (value < minimum) return minimum;
	if (value > maximum) return maximum;
	return value;
}

// Samples the sky of the current view for a point: adds up the directions of the sky's lights and mixes their
// colors by power. The light counts only when a line of 100 units along that direction hits a surface whose
// word at 0x5a is NONE; otherwise, also when it hits nothing, the sky's ambient color is used. The base color
// is a fixed gray. Returns 0, or 2 when the view has no sky.
// @retail 0xd1a30
long __stdcall object_lighting_sample_sky(long ignore_object_index, point3f const *point, s_sky_surface_record *record)
{
    byte collision[0x5c];
    *(short *)(collision + 0x24) = NONE;
    long result = 2;
    if (g_render_view_storage.view_context.kind && g_render_view_storage.view_context.sky_index != NONE)
    {
        long index = g_render_view_storage.view_context.sky_index;
        byte *sky = sky_surface_data((short)index);
        if (sky != NULL)
        {
            vector3f direction = *g_real_math_zero_vector3d;
            color3f color = *(color3f *)g_color_rgb_black;
            real strength = 0.0f;
            if (*(long *)(sky + 0x78) > 0)
            {
                for (long i = 0; i < *(long *)(sky + 0x78); ++i)
                {
                    byte *light = *(byte **)(sky + 0x7c) + i * 0x34;
                    if (*(long *)(light + 0x2c) > 0)
                    {
                        byte *entry = *(byte **)(light + 0x30);
                        real const *power = (real const *)(entry + 0x10);
                        vector3f contribution;
                        vector3f_assign(&contribution, (real)(cos(*(real *)(light + 0xc)) * cos(*(real *)(light + 0x10))),
                            (real)(sin(*(real *)(light + 0xc)) * cos(*(real *)(light + 0x10))), (real)sin(*(real *)(light + 0x10)));
                        vector3f_add(&direction, &contribution, &direction);
                        if (i == 0)
                        {
                            color = *(color3f *)(entry + 4);
                            strength = *power;
                        }
                        else if (*power > 0.0f)
                        {
                            real blend = pinned_real(1.0f - strength / *power / ((real)i + 2.0f),
                                0.0f, 1.0f);
                            color_interpolate(&color, &color, (color3f *)(entry + 4), 0, blend);
                            strength += *power;
                        }
                    }
                }
                vector3f_normalize_get_length(&direction);
                vector3f ray;
                vector3f_scale(&direction, 100.0f, &ray);
                bool hit = collision_trace_line(0x10000001, point, &ray, ignore_object_index, NONE,
                    (s_collision_test_result *)collision);
                bool open = hit ? *(short *)(collision + 0x5a) == NONE : false;
                if (!open)
                    color = *(color3f *)(sky + 0x34);
            }
            else
            {
                color = *(color3f *)(sky + 0x34);
                direction.i = direction.j = direction.k = -1.0f;
                vector3f_normalize_get_length(&direction);
            }
            record->base_color = 0xff555555;
            record->direction = direction;
            if (color.red < 0.0f) color.red = 0.0f;
            else if (color.red > 1.0f) color.red = 1.0f;
            if (color.green < 0.0f) color.green = 0.0f;
            else if (color.green > 1.0f) color.green = 1.0f;
            if (color.blue < 0.0f) color.blue = 0.0f;
            else if (color.blue > 1.0f) color.blue = 1.0f;
            record->sky_light_color = pack_color3f(&color);
            result = 0;
        }
    }
    return result;
}

color3f *unpack_color3f(dword pixel, color3f *color);

struct s_object_tag
{
	short type;
	word flag0 : 1;
	word uses_multiple_lighting_rays : 1;
	word : 14;
	byte unknown04[0x1d4 - 4];
	real boost_rise_time;
	byte unknown1d8[4];
	real boost_fall_time;
	byte unknown1e0[0x2c0 - 0x1e0];
	long count;
	struct s_object_range *ranges;
};

struct s_object_range
{
	byte unknown00[0xa];
	short maximum_a;
	short maximum_b;
};

struct s_object
{
	long tag_index;
	dword unknown04 : 13;
	dword uses_multiple_lighting_rays : 1;
	dword unknown04a : 12;
	dword is_variant_child : 1;
	dword unknown04b : 5;
	byte unknown08[4];
	long next_sibling;
	long first_child;
	long parent_index;
	byte unknown18[0xaa - 0x18];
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
			real unknown180;
			real weapon_heat;
			real unknown188;
		};
	};
	byte unknown18c[0x1fa - 0x18c];
	byte primary_fire_ticks;
	byte secondary_fire_ticks;
	short parent_seat_index;
	byte unknown1fe[0x212 - 0x1fe];
	char current_weapon_slot;
	byte unknown213[5];
	long children[1];
	byte unknown21c[0x22a - 0x21c];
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

struct s_object_entry
{
	byte unknown00[8];
	long value;
};

struct s_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	s_object *object;
};

#define OBJECT_FROM_INDEX(index) (((s_object_header *)g_object_headers->data)[(index) & 0xffff].object)
#define TAG_FROM_OBJECT(object) ((s_object_tag *)g_tag_instances[(object)->tag_index & 0xffff].bytes)

/* Moves to the next biped or vehicle (type 0 or 1) attached to the root unit, and after those to the ones
   attached to each unit that the root's model variant created. Returns false at the end. */
// @retail 0xd0690
bool unit_rider_iterator_next(s_object_child_iterator *iterator)
{
	bool result = false;

	if (iterator->root == iterator->current)
	{
		while (iterator->next != NONE)
		{
			long index = iterator->next;
			s_object *child = OBJECT_FROM_INDEX(index);
			iterator->next = child->next_sibling;
			if ((1 << child->type) & 3)
			{
				result = true;
				iterator->child_index = index;
				iterator->child_short = child->parent_seat_index;
				iterator->child_value = child->parent_index;
				break;
			}
		}
		if (!result)
		{
			long index = OBJECT_FROM_INDEX(iterator->root)->first_child;
			while (index != NONE)
			{
				s_object *child = OBJECT_FROM_INDEX(index);
				if ((1 << child->type) & 3)
				{
					if (TEST_FIELD_BIT(child->is_variant_child))
						break;
				}
				index = child->next_sibling;
			}
			iterator->current = index;
			if (index != NONE)
				iterator->next = OBJECT_FROM_INDEX(index)->first_child;
		}
	}

	if (iterator->root != iterator->current)
	{
		while (iterator->current != NONE)
		{
			while (iterator->next != NONE)
			{
				long index = iterator->next;
				s_object *child = OBJECT_FROM_INDEX(index);
				iterator->next = child->next_sibling;
				if ((1 << child->type) & 3)
				{
					result = true;
					iterator->child_index = index;
					iterator->child_short = child->parent_seat_index;
					iterator->child_value = child->parent_index;
					break;
				}
			}
			if (result)
				break;
			long index = OBJECT_FROM_INDEX(iterator->current)->next_sibling;
			while (index != NONE)
			{
				s_object *child = OBJECT_FROM_INDEX(index);
				if ((1 << child->type) & 3)
				{
					if (TEST_FIELD_BIT(child->is_variant_child))
						break;
				}
				index = child->next_sibling;
			}
			iterator->current = index;
			if (index != NONE)
				iterator->next = OBJECT_FROM_INDEX(index)->first_child;
		}
	}

	return result;
}

// @retail 0xd0930
void unit_set_aim_and_look(long object_index, vector3f *vector)
{
	s_object *object = OBJECT_FROM_INDEX(object_index);

	object->desired_aim_direction = *vector;
	object->desired_look_direction = *vector;
}

// Clears the last parent, seat, player and actor slot received in unit updates.
// @retail 0xd0980
void __stdcall unit_clear_replicated_assignments(long object_index)
{
	s_object *object = OBJECT_FROM_INDEX(object_index);

	object->replicated_parent_index = NONE;
	object->replicated_seat_index = NONE;
	object->replicated_player_index = NONE;
	object->replicated_actor_slot = NONE;
}

// Sets the heat of the weapon in a unit's slot, and the loaded (a) and reserve (b) rounds of its first
// magazine, each limited to what the weapon's definition allows.
// @retail 0xd0b70
void unit_update_weapon_ammunition(long object_index, long a, long b, real value, long slot)
{
	s_object *object = OBJECT_FROM_INDEX(object_index);
	long child_index = object->children[slot];

	if (child_index != NONE)
	{
		s_object *child = OBJECT_FROM_INDEX(child_index);
		s_object_tag *tag = TAG_FROM_OBJECT(child);

		child->weapon_heat = value;
		if (tag->count > 0)
		{
			s_object_range *range = tag->ranges;

			child->loaded_round_count = (short)(a < 0 ? 0 : a > range->maximum_a ? range->maximum_a : a);
			child->reserve_round_count = (short)(b < 0 ? 0 : b > range->maximum_b ? range->maximum_b : b);
		}
	}
}

// Clears the sound of the unit's animation state if it is the one given. Called when that sound stops.
// @retail 0xd0dc0
void unit_animation_clear_sound_trigger(long object_index, long value)
{
	s_object *object = OBJECT_FROM_INDEX(object_index);
	s_object_entry *entry = (s_object_entry *)((byte *)object + object->animation_control_offset + 0x30);

	if (entry->value == value)
		entry->value = NONE;
}

// Returns how strong a unit's boost is, 0 to 1: it rises over the definition's rise time and, once the
// cooldown timer runs, falls over its fall time.
// @retail 0xd1210
real unit_get_boost_fraction(long object_index)
{
	s_object *object = OBJECT_FROM_INDEX(object_index);

	if (object->boost_time > 0.0f)
	{
		s_object_tag *tag = TAG_FROM_OBJECT(object);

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

// Returns how lately the unit's other hand fired: 1 right after a shot, falling to 0 in 0.3 seconds. The
// weapon in the current slot looks at the second hand's timer, any other weapon at the first hand's. Returns
// 1 without a unit or weapon.
// @retail 0xd1490
real unit_weapon_get_barrel_blend(long object_index, long child_index)
{
	real result = 1.0f;

	if (object_index != NONE && child_index != NONE)
	{
		s_object *object = OBJECT_FROM_INDEX(object_index);
		short slot = object->current_weapon_slot;
		long current = NONE;
		byte counter;

		if (slot != NONE)
			current = object->children[slot];
		if (current == child_index)
		{
			counter = object->secondary_fire_ticks;
			if (counter > 0)
			{
				real value = (real)counter * g_game_time_globals->rate * (10.0f / 3.0f);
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
			real value = (real)counter * g_game_time_globals->rate * (10.0f / 3.0f);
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

bool __stdcall unit_on_creation(long unit_index, void const *creation, bool *out_of_memory);
void __stdcall unit_on_creation_finished(long unit_index);
void __stdcall unit_on_removal(long unit_index);
bool __stdcall unit_on_update(long unit_index);
bool __stdcall unit_get_function_value(long unit_index, long name, real *value, bool *active);
void __stdcall unit_on_object_removed(long unit_index, long object_index);
void __stdcall unit_on_player_removed(long unit_index, long object_index);
void __stdcall unit_adjust_node_orientations(long unit_index, dword const *node_mask, long node_count, struct real_quaternion_transform *transforms);
void __stdcall unit_adjust_root_matrix(long unit_index, transform4x3f *matrix);
void __stdcall unit_adjust_node_matrices(long unit_index, long node_count, transform4x3f *nodes);
void __stdcall unit_dialogue_adopt_sound(long unit_index, long definition_index, long playing_sound_index);
void __stdcall callback_ignore_argument(dword value);

struct s_vertex_block
{
	byte type;
	byte unknown01[3];
	long first_vertex_offset;
	long offset;
	byte *data;
	byte unknown10[0x10];
};

struct s_triangle
{
	word a, b, c;
};

struct s_mesh
{
	byte unknown00[0x24];
	s_triangle *triangles;
	byte unknown28[0x38 - 0x28];
	long block_count;
	s_vertex_block *blocks;
};

struct s_rgb24
{
	byte r, g, b;
};

struct s_surface_colour_bucket
{
	word unknown00;
	word resource_index;
	byte unknown04[4];
	word *first_vertices;
};

struct s_surface_colour_resource
{
	byte flags;
	byte unknown01[0xc - 1];
	s_geometry_block_info block;
	byte unknown30[4];
	struct s_surface_colour_runtime *runtime;
};

struct s_surface_colour_runtime
{
	long count;
	struct s_surface_colour_data
	{
		byte unknown00[0x20];
		s_vertex_block block;
	} *data;
};

struct s_surface_colour_group
{
	byte unknown00[0x44];
	s_surface_colour_resource *resources;
	byte unknown48[0x54 - 0x48];
	s_surface_colour_bucket *buckets_by_instance;
	byte unknown58[0x64 - 0x58];
	s_surface_colour_bucket *other_buckets;
};

// Finds the baked vertex colors of an instance, or of another bucket starting at vertex_index, and sets where
// they start in the block. Returns null when they are not loaded. A color takes 4 bytes in a block of type
// 0x2e and 3 in the others.
// @retail 0xd35a0
s_vertex_block *lightmap_get_vertex_color_block(long index, s_surface_colour_group *group, bool instance, long vertex_index)
{
	s_vertex_block *result = NULL;
	s_surface_colour_bucket *bucket;
	word *first_vertex;
	if (instance)
	{
		bucket = &group->buckets_by_instance[index];
		first_vertex = bucket->first_vertices;
	}
	else
	{
		bucket = &group->other_buckets[index];
		first_vertex = &bucket->first_vertices[vertex_index];
	}
	s_surface_colour_resource *resource = &group->resources[bucket->resource_index];
	if ((resource->flags & 2) && geometry_cache_block_acquire(&resource->block, 3))
	{
		result = &resource->runtime->data->block;
		long offset;
		if (result->type == 0x2e)
			offset = *first_vertex * 4;
		else
			offset = *first_vertex * 3;
		result->first_vertex_offset = offset;
		result->offset = offset;
	}
	return result;
}

/* The triangle a lighting sample falls on, with the barycentric coordinates u and v of the point: of a
   cluster or an instance of the structure or, when the first long of object_index is not NONE, of an object's
   model. Then the longs at 0xc and 0x14 are the render model and its section. lightmap_part_index is the
   triangle's number. */
struct s_structure_lightmap_triangle
{
	long cluster_index;
	long instance_index;
	byte object_index[0x18 - 0x08];
	long unknown18;
	byte unknown1c[4];
	long part_index;
	long part_offset;
	long lightmap_part_index;
	byte vertex_node_index[4];
	real u;
	real v;
};

struct s_surface_geometry_resource
{
	byte unknown00[0x28];
	s_geometry_block_info block;
	byte unknown4c[4];
	s_mesh *sections;
};

struct s_structure_geometry_resource;
long structure_geometry_get_sections(s_structure_geometry_resource *resource);

// Finds the geometry of the structure cluster or instance a triangle is in. Returns false when it is not
// loaded or when the triangle belongs to an object.
// @retail 0xd1d70
bool lightmap_get_triangle_mesh(s_structure_lightmap_triangle const *triangle, s_mesh **out)
{
	bool result = false;
	byte *bsp = (byte *)g_loaded_level_section;
	if (triangle->instance_index != NONE)
	{
		byte *instances = *(byte **)(bsp + 0x144);
		short definition_index = *(short *)(instances + triangle->instance_index * 0x58 + 0x34);
		byte *definitions = *(byte **)(bsp + 0x13c);
		s_surface_geometry_resource *resource = (s_surface_geometry_resource *)(definitions + definition_index * 0xc8);
		if (geometry_cache_block_acquire(&resource->block, 3))
		{
			result = true;
			*out = resource->sections;
		}
	}
	else if (*(long const *)triangle->object_index == NONE)
	{
		byte *clusters = *(byte **)(bsp + 0xa0);
		s_surface_geometry_resource *resource = (s_surface_geometry_resource *)(clusters + triangle->cluster_index * 0xb0);
		if (geometry_cache_block_acquire(&resource->block, 3))
		{
			result = true;
			*out = (s_mesh *)structure_geometry_get_sections((s_structure_geometry_resource *)resource);
		}
	}
	return result;
}

/* The types of a mesh's vertex blocks: texture coordinates as floats (0x18, 0x1e) or as 16-bit values (0x1f),
   colors of 4 bytes (0x2e) or 3 bytes (0x2f), and normals packed in 32 bits (0x30). */
#define MESH_BLOCK_UV_FLOAT 0x18
#define MESH_BLOCK_UV_A 0x1e
#define MESH_BLOCK_UV_B 0x1f
#define MESH_BLOCK_COLOR_A 0x2e
#define MESH_BLOCK_COLOR_B 0x2f
#define MESH_BLOCK_NORMAL 0x30

/* Unpacks a signed 16-bit value to the range -1 to 1. */
static inline real dequantize16(short value)
{
	return ((real)value * 2.0f + 1.0f) * (1.0f / 65535.0f);
}

static inline void unpack_point_at(short *p, point2f *point)
{
	point->x = dequantize16(p[0]);
	point->y = dequantize16(p[1]);
}

static inline void unpack_point(byte *data, long index, point2f *point)
{
	short *p = (short *)data + index * 2;

	point->x = dequantize16(p[0]);
	point->y = dequantize16(p[1]);
}

// Interpolates the lightmap coordinates of a triangle, from the first vertex block after the third that holds
// such coordinates. If there is none, the last block is read as if it did.
// @retail 0xd2bf0
void lightmap_interpolate_uv(s_mesh *mesh, long triangle_index, real u, real v, real *out_a, real *out_b)
{
	long i = 3;
	bool compressed = false;

	if (mesh->block_count > i)
	{
		s_vertex_block *block = mesh->blocks + i;
		s_vertex_block *found;

		do
		{
			found = block;
			if (block->type == MESH_BLOCK_UV_A)
				break;
			if (block->type == MESH_BLOCK_UV_B)
			{
				compressed = true;
				break;
			}
			i++;
			block++;
		}
		while (i < mesh->block_count);

		s_triangle *triangle = mesh->triangles + triangle_index;

		if (!compressed)
		{
			byte *data = found->data;
			point2f *pa = (point2f *)data + triangle->a;
			point2f *pb = (point2f *)data + triangle->b;
			point2f *pc = (point2f *)data + triangle->c;

			real ax = pa->x, bx = pb->x, cx = pc->x;
			*out_a = (cx - ax) * v + (bx - ax) * u + ax;
			real ay = pa->y, by = pb->y, cy = pc->y;
			*out_b = (by - ay) * u + (cy - ay) * v + ay;
		}
		else
		{
			byte *data = found->data;
			point2f a, b, c;

			unpack_point(data, triangle->a, &a);
			unpack_point(data, triangle->b, &b);
			unpack_point(data, triangle->c, &c);

			real ax = a.x, ay = a.y;
			real bx = b.x, by = b.y;
			real cx = c.x, cy = c.y;
			*out_a = (cx - ax) * v + (bx - ax) * u + ax;
			*out_b = (cy - ay) * v + (by - ay) * u + ay;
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

// Interpolates the base texture coordinates of a triangle and limits both to the range -1000 to 1000.
// @retail 0xd2dc0
void surface_interpolate_base_uv(s_mesh *mesh, long triangle_index, real u, real v, real *out_a, real *out_b)
{
	s_vertex_block *block = mesh->blocks + 1;
	s_triangle *triangle = mesh->triangles + triangle_index;
	byte *data = block->data + block->offset;

	if (block->type == MESH_BLOCK_UV_FLOAT)
	{
		point2f *pa = (point2f *)data + triangle->a;
		point2f *pb = (point2f *)data + triangle->b;
		point2f *pc = (point2f *)data + triangle->c;

		real ax = pa->x, bx = pb->x, cx = pc->x;
		*out_a = (cx - ax) * v + (bx - ax) * u + ax;
		real ay = pa->y, by = pb->y, cy = pc->y;
		*out_b = (by - ay) * u + (cy - ay) * v + ay;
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

		*out_a = (c.x - a.x) * v + (b.x - a.x) * u + a.x;
		*out_b = (c.y - a.y) * v + (b.y - a.y) * u + a.y;
	}
	*out_a = pinned_real(*out_a, -1000.0f, 1000.0f);
	*out_b = pinned_real(*out_b, -1000.0f, 1000.0f);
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

// Interpolates the vertex normals at a point on a triangle. The result does not have unit length. Returns
// false for a mesh without a fourth vertex block.
// @retail 0xd31c0
bool surface_interpolate_normal(s_mesh *mesh, real u, real v, long triangle_index, vector3f *out)
{
	long i = 3;
	bool result = false;

	if (mesh->block_count > i)
	{
		s_vertex_block *block = mesh->blocks + i;
		s_vertex_block *found;

		do
		{
			found = block;
			if (block->type == MESH_BLOCK_NORMAL)
				break;
			i++;
			block++;
		}
		while (i < mesh->block_count);

		s_triangle *triangle = mesh->triangles + triangle_index;
		dword *data = (dword *)found->data;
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

// Interpolates the vertex colors stored in the mesh at a point on a triangle. Returns false for a mesh
// without a fourth vertex block.
// @retail 0xd33a0
bool surface_interpolate_mesh_color(s_mesh *mesh, long triangle_index, real u, real v, color3f *out)
{
	long i = 3;
	bool result = false;
	bool compressed = false;

	if (mesh->block_count > i)
	{
		s_vertex_block *block = mesh->blocks + i;
		s_vertex_block *found;
		color3f a, b, c;

		do
		{
			found = block;
			if (block->type == MESH_BLOCK_COLOR_A)
				break;
			if (block->type == MESH_BLOCK_COLOR_B)
			{
				compressed = true;
				break;
			}
			i++;
			block++;
		}
		while (i < mesh->block_count);

		s_triangle *triangle = mesh->triangles + triangle_index;

		if (!compressed)
		{
			dword *data = (dword *)found->data;

			unpack_color3f(data[triangle->a], &a);
			unpack_color3f(data[triangle->b], &b);
			unpack_color3f(data[triangle->c], &c);
		}
		else
		{
			s_rgb24 *data = (s_rgb24 *)found->data;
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

		out->red = (c.red - a.red) * v + (b.red - a.red) * u + a.red;
		out->green = (c.green - a.green) * v + (b.green - a.green) * u + a.green;
		out->blue = (c.blue - a.blue) * v + (b.blue - a.blue) * u + a.blue;
		result = true;
	}
	return result;
}

// Interpolates the baked vertex colors that lightmap_get_vertex_color_block found, at a point on a triangle.
// @retail 0xd3630
bool lightmap_interpolate_vertex_color(s_vertex_block *block, long triangle_index, s_mesh *mesh, real u, real v, color3f *out)
{
	bool result = false;

	if (block)
	{
		s_triangle *triangle = mesh->triangles + triangle_index;
		byte *data = block->data + block->first_vertex_offset;
		color3f a, b, c;

		if (block->type == MESH_BLOCK_COLOR_A)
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

// Starts the walk over the units attached to a unit. A unit that its parent's model variant created stands
// for that parent, so the walk begins at the topmost one.
// @retail 0xd0620
void unit_rider_iterator_begin(s_object_child_iterator *iterator, long object_index)
{
	s_object *object = OBJECT_FROM_INDEX(object_index);
	bool done = false;

	while (!done)
	{
		if (object->parent_index != NONE && TEST_FIELD_BIT(object->is_variant_child) && ((1 << OBJECT_FROM_INDEX(object->parent_index)->type) & 3))
		{
			object_index = object->parent_index;
			object = OBJECT_FROM_INDEX(object_index);
		}
		else
			done = true;
	}

	iterator->root = object_index;
	iterator->current = object_index;
	iterator->next = object->first_child;
}

/* A lighting sample of a surface: its normal, its own color (color_a) and the color of the light on it
   (color_b). */
struct s_effect_color_query
{
	real normal_x;
	real normal_y;
	real normal_z;
	dword color_a;
	dword color_b;
};

long __stdcall surface_lighting_trace_rays(long flags, long object_index, bool value, s_effect_color_query *query,
    long unused, point3f const *point);
long biped_get_physics_mode(long unit_index);

bool lightmap_trace_triangle(bool value, point3f const *point, vector3f const *vector, long object_index,
    bool a, void *surface, point3f *hit_point);
long __stdcall surface_lighting_sample_triangle(void const *surface, s_effect_color_query *query, long flags, bool value);
struct s_structure_collision_result;
bool lightmap_triangle_from_collision(s_structure_collision_result const *collision, void *surface);

/* The rays of a sample with several directions, and the one ray, straight down, of a plain sample. */
extern vector3f const g_surface_lighting_ray_table[5] =
{
    { -10.0f, 0.0f, 0.0f }, { 10.0f, 0.0f, 0.0f },
    { 0.0f, -10.0f, 0.0f }, { 0.0f, 10.0f, 0.0f }, { 0.0f, 0.0f, -40.0f }
};
extern vector3f const g_surface_lighting_default_ray = { 0.0f, 0.0f, -10.0f };

// Traces rays from a point and samples the lighting where the first one hits: one ray 10 units down, or five
// rays with flag 1, or supplied_direction with flag 4. value lets the rays hit objects, other than the one
// given. Returns the status of the sample: 0 good, 1 the data is not loaded yet, 2 nothing was hit, 3 only a
// texture of lower resolution was sampled. The locals share one struct to match the original's code.
// @retail 0xd2a50
long __stdcall surface_lighting_trace_rays(long flags, long object_index, bool value, s_effect_color_query *query,
    long supplied_direction, point3f const *point)
{
    long result = 2;
    vector3f const *directions;
    long count;
    if (flags & 1) { directions = g_surface_lighting_ray_table; count = 5; }
    else
    {
        directions = (flags & 4) ? (vector3f const *)supplied_direction : &g_surface_lighting_default_ray;
        count = 1;
    }
    if (g_level_baked_lighting && g_level_baked_lighting->count > 0 && g_loaded_level_section)
    {
        byte *bsp = (byte *)g_level_baked_lighting->locations;
        if (*(long *)(bsp + 0x1c) != NONE && *(long *)(bsp + 4) == *(long *)((byte *)g_loaded_level_section + 8))
        {
            vector3f const *direction = directions;
            struct { long i; point3f start, hit_point; byte surface[0x38]; } frame;
            for (frame.i = 0; frame.i < count;)
            {
                if (result != 2) break;
                point3f &start = frame.start;
                point3f &hit_point = frame.hit_point;
                byte *surface = frame.surface;
                start.x = point->x - direction->i * 0.0010000000474974513f;
                start.y = point->y - direction->j * 0.0010000000474974513f;
                start.z = point->z - direction->k * 0.0010000000474974513f;
                if (lightmap_trace_triangle((bool)value, &start, direction, object_index, true, surface, &hit_point))
                    result = surface_lighting_sample_triangle(surface, query, flags, value);
                long next = frame.i + 1;
                frame.i = next;
                direction++;
            }
        }
    }
    return result;
}

// Samples the lighting at the point of a collision. Returns a status as surface_lighting_trace_rays does. The
// extra pointer to query matches the original's code.
// @retail 0xd2bb0
long surface_lighting_sample_collision(void *source, s_effect_color_query *query)
{
    byte surface[0x38];
    s_effect_color_query **query_reference = &query;
    long result = 2;
    if (lightmap_triangle_from_collision((s_structure_collision_result const *)source, surface))
        result = surface_lighting_sample_triangle(surface, *query_reference, 0, 0);
    return result;
}

/* The flags of a query without the one that asks for several rays. */
#define SURFACE_QUERY_FLAGS_ONE_DIRECTION(flags) ((flags) & 1 ? (flags) & ~1 : (flags))

PRIVATE __forceinline bool surface_status_failed(long status)
{
    return status == 1 || status == 2 || status == 3;
}

// Samples the lighting around an object's center. Returns 1 if that worked, and also, with the query
// untouched, when the level has no baked lighting for the current structure; 0 if it failed. After a failed
// trace with several rays a single ray is tried, but the first failure still counts. Unless only a texture of
// lower resolution was found, the sky is then tried for vehicles of types 3 and 5, for bipeds in physics mode
// 2 and for creatures with bit 4 set in the flags at 0xd4 of their definition, and its result decides.
// @retail 0xd1850
long object_lighting_sample_environment(long object_index, bool value, s_effect_color_query *query)
{
    bool failed = false;
    if (g_level_baked_lighting && g_level_baked_lighting->count > 0 && g_loaded_level_section)
    {
        byte *bsp = (byte *)g_level_baked_lighting->locations;
        if (*(long *)(bsp + 0x1c) != NONE && *(long *)(bsp + 4) == *(long *)((byte *)g_loaded_level_section + 8))
        {
            s_object *object = OBJECT_FROM_INDEX(object_index);
            s_object_tag *definition = TAG_FROM_OBJECT(object);
            long flags = 0;
            if (TEST_FIELD_BIT(object->uses_multiple_lighting_rays)) flags |= 1;
            if (TEST_FIELD_BIT(definition->uses_multiple_lighting_rays)) flags |= 1;
            point3f *point = (point3f *)((byte *)object + 0x30);
            long status = surface_lighting_trace_rays(flags, object_index, value, query, 0, point);
            if (surface_status_failed(status))
            {
                failed = true;
                if (flags & 1)
                {
                    status = surface_lighting_trace_rays(SURFACE_QUERY_FLAGS_ONE_DIRECTION(flags), object_index, value, query, 0, point);
                    if (surface_status_failed(status)) failed = true;
                }
                if (status != 3)
                {
                    short type = definition->type;
                    if (type == 1)
                    {
                        byte *unit_tag_bytes = g_tag_instances[OBJECT_FROM_INDEX(object_index)->tag_index & 0xffff].bytes;
                        if (!((1 << unit_tag_bytes[0x1f0]) & 0x28)) goto no_sky;
                    }
                    else if (type == 0) { if (biped_get_physics_mode(object_index) != 2) goto no_sky; }
                    else if (type == 0xc)
                    {
                        byte *unit_tag_bytes = g_tag_instances[OBJECT_FROM_INDEX(object_index)->tag_index & 0xffff].bytes;
                        if (!(bool)((*(dword *)(unit_tag_bytes + 0xd4) >> 4) & 1)) goto no_sky;
                    }
                    else goto no_sky;
                    failed = surface_status_failed(object_lighting_sample_sky(object_index, point, (s_sky_surface_record *)query));
                no_sky:;
                }
            }
        }
    }
    return failed ? 0 : 1;
}

struct s_lighting_record
{
	color3f ambient_color;
	vector3f direction0;
	real length;
	real shadow_intensity;
	color3f primary_color;
	vector3f direction1;
	color3f secondary_color;
	vector3f direction2;
	dword unknown50;
};

struct s_tag_data
{
	long size;
	byte *address;
};

struct s_lighting_parameters
{
	dword flags;
	real bias;
	color3f lower1;
	color3f upper1;
	real angle1;
	s_tag_data scale1;
	color3f lower2;
	color3f upper2;
	color3f lower_base;
	color3f upper_base;
	real angle2;
	s_tag_data scale2;
	color3f lower0;
	color3f upper0;
	s_tag_data scale0;
	s_tag_data shadow_intensity_curve;
};

struct s_lighting_parameter_block
{
	long count;
	s_lighting_parameters *entries;
};

void vector3f_limit_steepness(vector3f const *input, vector3f *output, real angle);
real magnitude3d(vector3f const *vector);
real tag_function_evaluate_fraction(void const *function, real input, real range);
/* Gives the value mapped to the function's bounds. */
real tag_function_scale_to_bounds(s_tag_data const *function, real value);
extern real const g_math_degrees_to_radians;

#define lighting_pin(value, lower, upper) ((value) < (lower) ? (lower) : (value) > (upper) ? (upper) : (value))

/* Does the same as lighting_pin, but reads the value and its bounds again at each use. */
PRIVATE __forceinline real lighting_pinned(real const &value, real const &minimum, real const &maximum)
{
	if (value < minimum) return minimum;
	if (value > maximum) return maximum;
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

void vector3d_apply_axis_rotation(vector3f *v, vector3f const *axis, real sine, real cosine);

// Builds an object's lights from a surface sample and the lighting parameters for the object's type. An entry
// with flag 1 is for every type, one with flag 1 << (type + 1) for that type, and the last that fits is used.
// Returns false when none does. The colors are limited to the entry's bounds, and direction2 is direction1
// reversed and turned by the entry's angle. The locals used once, the copy into adjusted and the parentheses
// in the blend match the original's code.
// @retail 0xd37f0
bool object_lighting_apply_parameters(long type, s_effect_color_query const *query, s_lighting_parameter_block *block,
	s_lighting_record *record, color3f const *base, color3f const *lightmap)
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
		vector3f const *input_normal = (vector3f const *)query;
		color3f adjusted;
		copy_vector((vector3f *)&adjusted, (vector3f const *)lightmap);
		vector3f normal = *input_normal;
		real length = magnitude3d(input_normal);
		real bias = parameters->bias;
		record->length = length;
		lighting_normalize_ordered(&normal, length_sq3f(&normal));
		adjusted.red += bias;
		adjusted.green += bias;
		adjusted.blue += bias;
		color3f primary;
		primary.red = lighting_pinned(adjusted.red, parameters->lower1.red, parameters->upper1.red);
		primary.green = lighting_pinned(adjusted.green, parameters->lower1.green, parameters->upper1.green);
		primary.blue = lighting_pinned(adjusted.blue, parameters->lower1.blue, parameters->upper1.blue);
		record->primary_color = primary;
		real angle1 = parameters->angle1 * g_math_degrees_to_radians;
		vector3f_limit_steepness(&normal, &record->direction1, angle1);
		lighting_negate(&record->direction1);
		real square = length * length;
		color3f limited_lightmap;
		limited_lightmap.red = lighting_pinned(adjusted.red, parameters->lower2.red, parameters->upper2.red);
		limited_lightmap.green = lighting_pinned(adjusted.green, parameters->lower2.green, parameters->upper2.green);
		limited_lightmap.blue = lighting_pinned(adjusted.blue, parameters->lower2.blue, parameters->upper2.blue);
		color3f limited_base;
		lighting_pin_color(base, &parameters->lower_base, &parameters->upper_base, &limited_base);
		real inverse_square = 1.0f - square;
		record->secondary_color.red = record->primary_color.red * inverse_square + limited_base.red * limited_lightmap.red * square * 2.0f;
		record->secondary_color.green = (record->primary_color.green * inverse_square) + limited_base.green * limited_lightmap.green * square * 2.0f;
		record->secondary_color.blue = (record->primary_color.blue * inverse_square) + limited_base.blue * limited_lightmap.blue * square * 2.0f;
		record->direction2 = record->direction1;
		lighting_negate(&record->direction2);
		vector3d_apply_axis_rotation(&record->direction2, g_real_math_up3d, (real)sin(parameters->angle2 * g_math_degrees_to_radians), (real)cos(parameters->angle2 * g_math_degrees_to_radians));
		lighting_pin_color(&adjusted, &parameters->lower0, &parameters->upper0, &record->ambient_color);
		vector3f_negate_ab(&normal, &record->direction0);
		if (record->direction0.k > -0.75f)
		{
			record->direction0.k = lighting_pinned(record->direction0.k, -1.0f, -0.75f);
			lighting_normalize_ordered(&record->direction0, length_sq3f(&record->direction0));
		}
		real luminance = 2.0f * (0.11f * lightmap->blue + 0.59f * lightmap->green + 0.3f * lightmap->red);
		luminance = lighting_pin(luminance, 0.0f, 1.0f);
		record->shadow_intensity = lighting_function(&parameters->shadow_intensity_curve, luminance);
		real scale1 = lighting_function(&parameters->scale1, length);
		real scale2 = lighting_function(&parameters->scale2, length);
		vector3f_scale((vector3f *)&record->primary_color, scale1, (vector3f *)&record->primary_color);
		vector3f_scale((vector3f *)&record->secondary_color, scale2, (vector3f *)&record->secondary_color);
		real fade = 1.0f - (0.1f * length + 0.6f);
		real luminance2 = 0.114f * adjusted.blue + 0.587f * adjusted.green + 0.299f * adjusted.red;
		real scale0 = lighting_function(&parameters->scale0, luminance2) * fade * 1.4f;
		vector3f_scale((vector3f *)&record->ambient_color, scale0, (vector3f *)&record->ambient_color);
		result = true;
	}
	return result;
}

real g_object_lighting_steepness_limit = 15.0f;
real g_object_lighting_fill_turn_degrees = 5.0f;
real vector3f_normalize_get_length(vector3f *vector);

// Builds the lights an object is drawn with from a surface sample: a primary and a secondary light, an
// ambient color, and the direction (direction0) and strength of its shadow. The parameters come from the
// scenario's own tag or else from the globals; without an entry for the object's type, fixed values are used,
// with a brighter ambient color for bipeds, vehicles and weapons (types 0 to 2). flag has no effect. The
// reads of flag, the locals used once and the order of the terms match the original's code.
// @retail 0xd4080
void object_lighting_build_record(long type, s_effect_color_query const *query, long flag, s_lighting_record *record)
{
	long const *const flag_reference = &flag;
	long flag_value = *flag_reference;
	(void)flag_value;
	byte *context = (byte *)g_scenario;
	vector3f const *input_normal = (vector3f const *)query;
	real length = magnitude3d(input_normal);
	bool mobile = false;
	if (type == 0 || type == 1 || type == 2)
		mobile = true;
	vector3f normal = *input_normal;
	real length_squared = basis_dot_xzy(&normal, &normal);
	record->length = lighting_normalize_ordered(&normal, length_squared);
	color3f base, lightmap;
	unpack_color3f(query->color_a, &base);
	unpack_color3f(query->color_b, &lightmap);
	long tag_index = *(long *)(context + 0x33c);
	s_lighting_parameter_block *block;
	if (tag_index != NONE)
		block = (s_lighting_parameter_block *)g_tag_instances[tag_index & 0xffff].bytes;
	else
		block = (s_lighting_parameter_block *)g_tag_instances[*(long *)((byte *)g_globals_tag + 0x184) & 0xffff].bytes;
	bool found = block && object_lighting_apply_parameters(type, query, block, record, &base, &lightmap);
	if (!found)
	{
		color3f *color1 = &record->primary_color;
		*color1 = lightmap;
		vector3f_limit_steepness(&normal, &record->direction1, g_object_lighting_steepness_limit);
		lighting_negate(&record->direction1);
		real square = length * length;
		color3f limited = base;
		limited.red = lighting_pin(limited.red, 0.25, 0.75);
		limited.green = lighting_pin(limited.green, 0.25, 0.75);
		limited.blue = lighting_pin(limited.blue, 0.25, 0.75);
		record->secondary_color.red = pinned_real((lightmap.red * limited.red) * 2.0f, 0.0f, 1.0f);
		record->secondary_color.green = pinned_real((lightmap.green * limited.green) * 2.0f, 0.0f, 1.0f);
		record->secondary_color.blue = pinned_real((lightmap.blue * limited.blue) * 2.0f, 0.0f, 1.0f);
		record->secondary_color.red = record->secondary_color.red > 0.0f ? record->secondary_color.red : 0.0f;
		record->secondary_color.green = record->secondary_color.green > 0.0f ? record->secondary_color.green : 0.0f;
		record->secondary_color.blue = record->secondary_color.blue > 0.0f ? record->secondary_color.blue : 0.0f;
		record->secondary_color.red = (1.0f - square) * record->primary_color.red + record->secondary_color.red * square;
		record->secondary_color.green = (1.0f - square) * record->primary_color.green + record->secondary_color.green * square;
		record->secondary_color.blue = (1.0f - square) * record->primary_color.blue + record->secondary_color.blue * square;
		record->direction2 = record->direction1;
		lighting_negate(&record->direction2);
		vector3d_apply_axis_rotation(&record->direction2, g_real_math_up3d, (real)sin(g_object_lighting_fill_turn_degrees * 0.01745329238474369f), (real)cos(g_object_lighting_fill_turn_degrees * 0.01745329238474369f));
		record->ambient_color = lightmap;
		vector3f_negate_ab(&normal, &record->direction0);
		record->direction0.k *= 2.0f;
		vector3f_normalize_get_length(&record->direction0);
		real brightness = 1.18f;
		real luminance = 0.114f * lightmap.blue + 0.587f * lightmap.green + 0.299f * lightmap.red;
		if (!mobile)
			brightness = 0.75f;
		real response = (brightness - 0.7f) * luminance + 0.7f;
		real scale0 = (1.0f - (0.1f * length + 0.6f)) * response;
		vector3f_scale((vector3f *)&record->ambient_color, scale0, (vector3f *)&record->ambient_color);
		real delta = 0.05f * length;
		vector3f_scale((vector3f *)&record->primary_color, delta + 0.4f, (vector3f *)&record->primary_color);
		real scale2 = 0.4f - delta;
		vector3f_scale((vector3f *)&record->secondary_color, scale2, (vector3f *)&record->secondary_color);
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
    if (view->last_frame > g_texture_cache_frame_index)
        texture = view->texture;
    return texture;
}

PRIVATE __forceinline D3DTexture *surface_bitmap_texture(s_bitmap_data *bitmap, dword flags, real bias)
{
    s_bitmap_predict_view *view = (s_bitmap_predict_view *)bitmap;
    D3DTexture *texture = surface_bitmap_cached(bitmap);
    if (!texture)
    {
        _mm_prefetch((char const *)&view->flags, _MM_HINT_T0);
        _mm_prefetch((char const *)&view->data_offset, _MM_HINT_T0);
        _mm_prefetch((char const *)&view->data_offset1, _MM_HINT_T0);
        _mm_prefetch((char const *)&view->data_offset2, _MM_HINT_T0);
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
    return surface_bitmap_texture(bitmap, 6, 0.0f);
}

// Looks for the full-size texture without requesting a load or waiting for one.
// @retail 0xd1680
D3DTexture *bitmap_find_full_texture(s_bitmap_data *bitmap)
{
    return surface_bitmap_texture(bitmap, 4, 0.0f);
}

struct s_bitmap_element;
struct s_bitmap_view;
struct D3DSurface;
s_bitmap_element *bitmap_tag_get_bitmap(long group_index, short bitmap_index);
D3DTexture *bitmap_request_texture(s_bitmap_view *bitmap, real bias);
D3DTexture *bitmap_get_full_texture(s_bitmap_view *bitmap);
bool __stdcall bitmap_from_surface(D3DSurface *surface, byte *bitmap);
dword bitmap_sample_color(s_bitmap_element const *bitmap, point2f const *uv, real detail);
dword lightmap_palette_get_color(long index, dword entry);

// Samples a lightmap bitmap at the given coordinates. Bitmaps of format 0x12 hold indices into the palette.
// Flag 2 waits for the full-size texture. Returns 0 for a good sample, 1 when the bitmap cannot be sampled
// yet, which gives black, and 3 for a sample from a smaller texture, while the full size is requested.
// @retail 0xd2f90
long lightmap_sample_bitmap(long flags, short bitmap_index, long palette_index, real u, real v, color3f *out)
{
    long result = 1;
    byte temporary[0x74];
    if (g_level_baked_lighting && g_level_baked_lighting->count > 0)
    {
        byte *bsp = (byte *)g_level_baked_lighting->locations;
        if (*(long *)(bsp + 0x1c) != NONE)
        {
            s_bitmap_data *bitmap = (s_bitmap_data *)bitmap_tag_get_bitmap(*(long *)(bsp + 0x1c), bitmap_index);
            if ((flags & 2) && bitmap && !bitmap_find_full_texture(bitmap))
                bitmap_get_full_texture((s_bitmap_view *)bitmap);
            if (bitmap)
            {
                if (!bitmap_get_texture_at_bias(bitmap, 0.0f))
                {
                    if (!*(void **)((byte *)bitmap + 0x54))
                    {
                        bitmap_request_texture((s_bitmap_view *)bitmap, 0.0f);
                        result = 1;
                    }
                    else
                        result = 0;
                }
                else if (bitmap_find_full_texture(bitmap))
                    result = 0;
                else
                {
                    bitmap_request_full_texture(bitmap);
                    if (bitmap_from_surface((D3DSurface *)bitmap_get_texture_at_bias(bitmap, 0.0f), temporary))
                    {
                        result = 3;
                        bitmap = (s_bitmap_data *)temporary;
                    }
                    else
                        bitmap = NULL;
                }
            }
            if (result != 1 && bitmap)
            {
                point2f uv = { u, v };
                dword pixel = bitmap_sample_color((s_bitmap_element const *)bitmap, &uv, 1.0f);
                if (*(short *)((byte *)bitmap + 0xc) == 0x12)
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

// Samples the first bitmap of a bitmap tag. When it is not loaded this gives black, returns false and
// requests it. Flag 2 waits for the full-size texture.
// @retail 0xd30d0
bool surface_sample_base_texture(long tag, long flags, real u, real v, color3f *out)
{
    bool result = true;
    byte temporary[0x74];
    s_bitmap_data *sample_bitmap = NULL;
    s_bitmap_data *bitmap = NULL;
    if (tag != NONE)
    {
        byte *definition = g_tag_instances[tag & 0xffff].bytes;
        if (definition && *(long *)(definition + 0x44) > 0)
            bitmap = *(s_bitmap_data **)(definition + 0x48);
    }
    if ((flags & 2) && bitmap && !bitmap_find_full_texture(bitmap))
        bitmap_get_full_texture((s_bitmap_view *)bitmap);
    if (bitmap)
    {
        if (!bitmap_get_texture_at_bias(bitmap, 0.0f))
        {
            if (*(void **)((byte *)bitmap + 0x54))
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

struct s_default_color_view
{
    dword unknown0;
    vector3f vector;
};
extern s_default_color_view *g_color_argb_black;
extern color3f *g_color_rgb_gray;

/* Which lightmap bitmap and palette an instance or a cluster uses. */
struct s_lightmap_bitmap_entry
{
    short bitmap_index;
    char palette_index;
    byte unknown3;
};

// Samples the lightmap color at a point on a structure triangle, limited to 0 to 1. Returns false for an
// object's triangle or without a full-size bitmap.
// @retail 0xd16d0
bool lightmap_sample_triangle(s_structure_lightmap_triangle const *triangle, color3f *out, real *weight)
{
    bool result = false;
    /* Never assigned: the original returns whatever is in this place, and its one caller ignores it. */
    real sample_weight;
    if (*(long const *)triangle->object_index == NONE)
    {
        s_mesh *mesh = NULL;
        if (lightmap_get_triangle_mesh(triangle, &mesh))
        {
            byte *bsp = (byte *)g_level_baked_lighting->locations;
            long index = triangle->instance_index;
            real v = 0.0f, u = 0.0f;
            long palette_index;
            long bitmap_index;
            if (index != NONE)
            {
                s_lightmap_bitmap_entry const *entry = &(*(s_lightmap_bitmap_entry const **)(bsp + 0x4c))[index];
                palette_index = entry->palette_index;
                bitmap_index = entry->bitmap_index;
            }
            else
            {
                s_lightmap_bitmap_entry const *entry = &(*(s_lightmap_bitmap_entry const **)(bsp + 0x2c))[triangle->cluster_index];
                palette_index = entry->palette_index;
                bitmap_index = entry->bitmap_index;
            }

            color3f color = *(color3f *)g_color_rgb_gray;
            lightmap_interpolate_uv(mesh, triangle->lightmap_part_index, triangle->u, triangle->v, &u, &v);
            if (lightmap_sample_bitmap(0, bitmap_index, palette_index, u, v, &color) == 0)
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

struct s_cluster_query;
struct s_structure_collision_result;
bool structure_get_lightmap_triangle(s_structure_collision_result const *query, s_structure_lightmap_triangle *triangle);

// Gives the lightmap color at a collision, or black. It always returns false, so its caller, the creation of
// decals, never uses the color.
// @retail 0xd47d0
bool __stdcall lightmap_get_collision_color(s_cluster_query const *query, color3f *out)
{
    s_structure_lightmap_triangle triangle;
    *out = *(color3f *)&g_color_argb_black->vector;
    if (g_level_baked_lighting && structure_get_lightmap_triangle((s_structure_collision_result const *)query, &triangle))
    {
        real weight;
        lightmap_sample_triangle(&triangle, out, &weight);
    }
    return false;
}

struct s_sample_point
{
    real index;
    real weight[4];
};
struct s_light_transfer_definition;
struct s_material_shader_reference;
bool light_transfer_sample_triangle(long key, long block, vector3f *scale_out, long index,
    s_sample_point const *a, s_sample_point const *b, s_sample_point const *c,
    real u, real v, vector3f *result);
void *light_transfer_get_vertex_stream(long key, s_light_transfer_definition *definition, long entry_key);
real magnitude3d(vector3f const *vector);
bool geometry_part_skips_lightmap(long type);
long geometry_material_get_bitmap(s_material_shader_reference const *owner);
extern color3f const *g_color_rgb_pink;
extern color3f *g_color_rgb_yellow;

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

// Samples the lighting at a point on a triangle: the surface's normal, its own color and the color of the
// light on it. A structure triangle takes the light from its baked vertex colors or its lightmap bitmap;
// parts that skip the lightmap give a fixed gray if value is set. A triangle of an object's model adds the
// light transferred to its vertices to the mesh's own vertex colors, and mixes the two normals by brightness.
// Returns a status as surface_lighting_trace_rays does. The scalings through vector3f_scale, the sample
// pointers formed first and the result stored in both arms match the original's code.
// @retail 0xd1e10
long __stdcall surface_lighting_sample_triangle(void const *surface, s_effect_color_query *query, long flags, bool value)
{
    s_structure_lightmap_triangle const *triangle = (s_structure_lightmap_triangle const *)surface;
    long result = 2;
    if (*(long const *)triangle->object_index == NONE)
    {
        s_mesh *mesh = NULL;
        if (lightmap_get_triangle_mesh(triangle, &mesh))
        {
            byte *part = *(byte **)((byte *)mesh + 4) + triangle->part_index * 0x48;
            if (geometry_part_skips_lightmap(*(word *)part))
            {
                if ((byte)value)
                {
                    query->normal_x = 0.0f;
                    query->normal_y = 0.0f;
                    query->color_a = 0xff404040;
                    query->color_b = 0xff404040;
                    query->normal_z = -1.0f;
                }
                return 0;
            }
            real base_v = 0.0f, base_u = 0.0f;
            real v = 0.0f, u = 0.0f;
            byte *bsp = (byte *)g_level_baked_lighting->locations;
            long index = triangle->instance_index;
            long bitmap_index = NONE;
            long palette_index = NONE;
            bool per_vertex;
            if (index != NONE && *(word *)(*(byte **)((byte *)g_loaded_level_section + 0x144) + triangle->instance_index * 0x58 + 0x56) != 0)
                per_vertex = true;
            else
            {
                byte *entry = index != NONE ? *(byte **)(bsp + 0x4c) + index * 4 :
                    *(byte **)(bsp + 0x2c) + triangle->cluster_index * 4;
                palette_index = (signed char)entry[2];
                bitmap_index = *(short *)entry;
                per_vertex = false;
            }
            long material = geometry_material_get_bitmap((s_material_shader_reference const *)(
                *(byte **)((byte *)g_loaded_level_section + 0xa8) + *(short *)(part + 4) * 0x20));
            vector3f normal = *g_real_math_up3d;
            color3f base = *g_color_rgb_pink;
            color3f lightmap = *g_color_rgb_yellow;
            if (!per_vertex)
            {
                lightmap_interpolate_uv(mesh, triangle->lightmap_part_index, triangle->u, triangle->v, &u, &v);
                result = lightmap_sample_bitmap(flags, bitmap_index, palette_index, u, v, &lightmap);
            }
            else
            {
                s_vertex_block *block = lightmap_get_vertex_color_block(index, (s_surface_colour_group *)bsp, true, NONE);
                if (block)
                {
                    lightmap_interpolate_vertex_color(block, triangle->lightmap_part_index, mesh, triangle->u, triangle->v, &lightmap);
                    result = 0;
                }
                else
                    result = 1;
            }
            surface_interpolate_base_uv(mesh, triangle->lightmap_part_index, triangle->u, triangle->v, &base_u, &base_v);
            if (!surface_sample_base_texture(material, flags, base_u, base_v, &base))
                base.red = base.green = base.blue = 0.5f;
            surface_interpolate_normal(mesh, triangle->u, triangle->v, triangle->lightmap_part_index, &normal);
            surface_pin_color(&base);
            surface_pin_color(&lightmap);
            query->color_a = pack_color3f(&base);
            query->color_b = pack_color3f(&lightmap);
            *(vector3f *)query = normal;
        }
    }
    else
    {
        byte const *record = (byte const *)surface;
        long section_index = *(long const *)(record + 0x14);
        if (section_index != NONE)
        {
            byte *definition = g_tag_instances[*(long const *)(record + 0xc) & 0xffff].bytes;
            s_mesh *mesh = *(s_mesh **)(*(byte **)(definition + 0x28) + section_index * 0x5c + 0x34);
            word const *vertices = (word const *)((byte *)mesh->triangles + triangle->part_offset * 2);
            bool dynamic_valid = false;
            color3f dynamic_color;
            vector3f dynamic_normal;
            if (*(long *)(definition + 0x74) > 0)
            {
                s_light_transfer_definition *resource = *(s_light_transfer_definition **)(definition + 0x78);
                byte *block = (byte *)light_transfer_get_vertex_stream(*(long const *)(record + 8), resource, section_index);
                if (block)
                {
                    byte *data = *(byte **)(block + 0xc) + *(long *)(block + 4);
                    // A sample has five values: 16-bit ones in a block of type 0x39, floats in any other.
                    if (block[0] != 0x39)
                    {
                        s_sample_point *sample_a = (s_sample_point *)data + vertices[0];
                        s_sample_point *sample_b = (s_sample_point *)data + vertices[1];
                        s_sample_point *sample_c = (s_sample_point *)data + vertices[2];
                        dynamic_valid = light_transfer_sample_triangle(*(long const *)(record + 8), *(long const *)triangle->vertex_node_index,
                            &dynamic_normal, *(long const *)(record + 0x1c), sample_a, sample_b, sample_c,
                            triangle->u, triangle->v, (vector3f *)&dynamic_color);
                    }
                    else
                    {
                        s_sample_point point_a;
                        s_sample_point point_b;
                        s_sample_point point_c;
                        short *sample_a = (short *)data + vertices[0] * 5;
                        short *sample_b = (short *)data + vertices[1] * 5;
                        short *sample_c = (short *)data + vertices[2] * 5;
                        surface_sample_unpack(sample_a, &point_a);
                        surface_sample_unpack(sample_b, &point_b);
                        surface_sample_unpack(sample_c, &point_c);
                        dynamic_valid = light_transfer_sample_triangle(*(long const *)(record + 8), *(long const *)triangle->vertex_node_index,
                            &dynamic_normal, *(long const *)(record + 0x1c), &point_a, &point_b, &point_c,
                            triangle->u, triangle->v, (vector3f *)&dynamic_color);
                    }
                }
                if (dynamic_valid)
                {
                    result = 0;
                    dynamic_valid = true;
                }
                else
                {
                    result = 1;
                    dynamic_valid = false;
                }
            }
            color3f base;
            vector3f normal;
            bool base_valid = surface_interpolate_mesh_color(mesh, triangle->lightmap_part_index, triangle->u, triangle->v, &base)
                && surface_interpolate_normal(mesh, triangle->u, triangle->v, triangle->lightmap_part_index, &normal);
            if (dynamic_valid && base_valid)
            {
                real dynamic_weight = dynamic_color.red * 0.3f + dynamic_color.green * 0.59f + dynamic_color.blue * 0.11f;
                real base_weight = base.red * 0.3f + base.green * 0.59f + base.blue * 0.11f;
                if (dynamic_weight > 0.0001f && base_weight > 0.0001f)
                {
                    color3f combined;
                    combined.red = base.red + dynamic_color.red;
                    combined.green = base.green + dynamic_color.green;
                    combined.blue = base.blue + dynamic_color.blue;
                    surface_pin_color(&combined);
                    query->color_b = pack_color3f(&combined);
                    real base_length = magnitude3d(&normal);
                    if (base_length > 0.0001f)
                    {
                        real scale = 1.0f / base_length;
                        vector3f_scale(&normal, scale, &normal);
                    }
                    real dynamic_length = magnitude3d(&dynamic_normal);
                    if (dynamic_length > 0.0001f)
                    {
                        real scale = 1.0f / dynamic_length;
                        vector3f_scale(&dynamic_normal, scale, &dynamic_normal);
                    }
                    vector3f *out = (vector3f *)query;
                    vector3f_scale(&normal, base_weight, &normal);
                    vector3f_scale(&dynamic_normal, dynamic_weight, &dynamic_normal);
                    vector3f_add(&dynamic_normal, &normal, out);
                    vector3f_normalize_get_length(out);
                    real length = dynamic_length > base_length ? dynamic_length : base_length;
                    vector3f_scale(out, length, out);
                }
                else if (dynamic_weight > 0.0001f)
                {
                    surface_pin_color(&dynamic_color);
                    query->color_b = pack_color3f(&dynamic_color);
                    *(vector3f *)query = dynamic_normal;
                }
                else
                {
                    surface_pin_color(&base);
                    query->color_b = pack_color3f(&base);
                    *(vector3f *)query = normal;
                }
            }
            else if (dynamic_valid)
            {
                surface_pin_color(&dynamic_color);
                query->color_b = pack_color3f(&dynamic_color);
                *(vector3f *)query = dynamic_normal;
            }
            else if (base_valid)
            {
                surface_pin_color(&base);
                query->color_b = pack_color3f(&base);
                *(vector3f *)query = normal;
            }
            else
            {
                query->color_a = query->color_b = 0;
                *(vector3f *)query = *g_real_math_up3d;
            }
            real u, v;
            surface_interpolate_base_uv(mesh, triangle->lightmap_part_index, triangle->u, triangle->v, &u, &v);
            byte *part = *(byte **)((byte *)mesh + 4) + triangle->part_index * 0x48;
            long material = geometry_material_get_bitmap((s_material_shader_reference const *)(
                *(byte **)(definition + 0x64) + *(short *)(part + 4) * 0x20));
            color3f sampled;
            if (surface_sample_base_texture(material, 0, u, v, &sampled))
            {
                surface_pin_color(&sampled);
                query->color_a = pack_color3f(&sampled);
            }
            else
                query->color_a = 0xffc0c0d0;
        }
    }
    return result;
}
