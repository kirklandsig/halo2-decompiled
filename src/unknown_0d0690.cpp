// @flags /O2 /Ob1 /arch:SSE /Gr
#include "view_context_storage.h"
/* UNKNOWN_0D0690.CPP: object child iteration, object state helpers and the
   render model triangle interpolation (positions, texture coordinates,
   normals and colors at barycentric coordinates) */

#include "unknown_11c920.h"
#include "unknown_0259d0.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "axis_rotation.h"
#include "globals.h"
#include "unknown_0d0690.h"
#include "geometry_cache.h"
#include "scenario_skies.h"

struct s_collision_result_1697c0;
bool __stdcall function_1697c0(long flags, point3f const *point, vector3f const *vector,
    long ignore_object_index, long ignore_unit_index, s_collision_result_1697c0 *result);
color3f *function_131c20(color3f *result, color3f const *a, color3f const *b, dword flags, real t);
dword __cdecl pack_color3f(color3f const *color);

struct s_sky_surface_record
{
    vector3f direction;
    dword color0;
    dword color1;
};

real function_30bf0(vector3f *vector);

/* the value limited to [minimum, maximum] */
PRIVATE __forceinline real pinned_real(real const &value, real minimum, real maximum)
{
	if (value < minimum) return minimum;
	if (value > maximum) return maximum;
	return value;
}

// Matched with 0x131c20 taking its result first (result, a, b, flags, t): retail forms the `&color` pair in ecx
// and copies it to edi, which only that order gives; 0x131c20, 0x131d60 and 0xc0c80 stay matched.
// @retail 0xd1a30
long __stdcall function_d1a30(long ignore_object_index, point3f const *point, s_sky_surface_record *record)
{
    byte collision[0x5c];
    *(short *)(collision + 0x24) = NONE;
    long result = 2;
    if (g_4b9ee9 && g_4b9eec != NONE)
    {
        long index = g_4b9eec;
        byte *sky = sky_surface_data((short)index);
        if (sky != NULL)
        {
            vector3f direction = *g_4687a4;
            color3f color = *(color3f *)g_468718;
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
                            function_131c20(&color, &color, (color3f *)(entry + 4), 0, blend);
                            strength += *power;
                        }
                    }
                }
                function_30bf0(&direction);
                vector3f ray;
                vector3f_scale(&direction, 100.0f, &ray);
                bool hit = function_1697c0(0x10000001, point, &ray, ignore_object_index, NONE,
                    (s_collision_result_1697c0 *)collision);
                bool open = hit ? *(short *)(collision + 0x5a) == NONE : false;
                if (!open)
                    color = *(color3f *)(sky + 0x34);
            }
            else
            {
                color = *(color3f *)(sky + 0x34);
                direction.i = direction.j = direction.k = -1.0f;
                function_30bf0(&direction);
            }
            record->color0 = 0xff555555;
            record->direction = direction;
            if (color.red < 0.0f) color.red = 0.0f;
            else if (color.red > 1.0f) color.red = 1.0f;
            if (color.green < 0.0f) color.green = 0.0f;
            else if (color.green > 1.0f) color.green = 1.0f;
            if (color.blue < 0.0f) color.blue = 0.0f;
            else if (color.blue > 1.0f) color.blue = 1.0f;
            record->color1 = pack_color3f(&color);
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
	word flag1 : 1;
	word : 14;
	byte unknown04[0x1d4 - 4];
	real value1d4;
	byte unknown1d8[4];
	real value1dc;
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
	dword flag13 : 1;
	dword unknown04a : 12;
	dword flag26 : 1;
	dword unknown04b : 5;
	byte unknown08[4];
	long next_sibling;
	long first_child;
	long value14;
	byte unknown18[0xaa - 0x18];
	byte type;
	byte unknownab[0x15c - 0xab];
	vector3f vector15c;
	vector3f vector168;
	byte unknown174[0x180 - 0x174];
	union
	{
		vector3f vector180;
		struct
		{
			real unknown180;
			real value184;
			real unknown188;
		};
	};
	byte unknown18c[0x1fa - 0x18c];
	byte counter1fa;
	byte counter1fb;
	short value1fc;
	byte unknown1fe[0x212 - 0x1fe];
	char slot212;
	byte unknown213[5];
	long children[1];
	byte unknown21c[0x22a - 0x21c];
	short value22a;
	short value22c;
	byte unknown22e[0x2a0 - 0x22e];
	long value2a0;
	short value2a4;
	byte unknown2a6[2];
	long value2a8;
	long value2ac;
	byte unknown2b0[0x334 - 0x2b0];
	real value334;
	real value338;
	byte unknown33c[2];
	short offset33e;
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

#define OBJECT_FROM_INDEX(index) (((s_object_header *)g_4e0300->data)[(index) & 0xffff].object)
#define TAG_FROM_OBJECT(object) ((s_object_tag *)g_4e3b44[(object)->tag_index & 0xffff].bytes)


/* advances the child iterator to the next child object of type 0 or 1 */
// @retail 0xd0690
bool function_d0690(s_object_child_iterator *iterator)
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
				iterator->child_short = child->value1fc;
				iterator->child_value = child->value14;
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
					if (TEST_FIELD_BIT(child->flag26))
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
					iterator->child_short = child->value1fc;
					iterator->child_value = child->value14;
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
					if (TEST_FIELD_BIT(child->flag26))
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
void function_d0930(long object_index, vector3f *vector)
{
	s_object *object = OBJECT_FROM_INDEX(object_index);

	object->vector15c = *vector;
	object->vector180 = *vector;
}

// @retail 0xd0980
void __stdcall function_d0980(long object_index)
{
	s_object *object = OBJECT_FROM_INDEX(object_index);

	object->value2a0 = NONE;
	object->value2a4 = NONE;
	object->value2a8 = NONE;
	object->value2ac = NONE;
}

// @retail 0xd0b70
void function_d0b70(long object_index, long a, long b, real value, long slot)
{
	s_object *object = OBJECT_FROM_INDEX(object_index);
	long child_index = object->children[slot];

	if (child_index != NONE)
	{
		s_object *child = OBJECT_FROM_INDEX(child_index);
		s_object_tag *tag = TAG_FROM_OBJECT(child);

		child->value184 = value;
		if (tag->count > 0)
		{
			s_object_range *range = tag->ranges;

			child->value22c = (short)(a < 0 ? 0 : a > range->maximum_a ? range->maximum_a : a);
			child->value22a = (short)(b < 0 ? 0 : b > range->maximum_b ? range->maximum_b : b);
		}
	}
}

// @retail 0xd0dc0
void function_d0dc0(long object_index, long value)
{
	s_object *object = OBJECT_FROM_INDEX(object_index);
	s_object_entry *entry = (s_object_entry *)((byte *)object + object->offset33e + 0x30);

	if (entry->value == value)
		entry->value = NONE;
}

// @retail 0xd1210
real function_d1210(long object_index)
{
	s_object *object = OBJECT_FROM_INDEX(object_index);

	if (object->value334 > 0.0f)
	{
		s_object_tag *tag = TAG_FROM_OBJECT(object);

		if (object->value338 == 0.0f)
		{
			if (tag->value1d4 > object->value334)
				return object->value334 / tag->value1d4;
			return 1.0f;
		}
		if (object->value334 > object->value338)
			return (object->value334 - object->value338) / tag->value1dc;
	}
	return 0.0f;
}

// @retail 0xd1490
real function_d1490(long object_index, long child_index)
{
	real result = 1.0f;

	if (object_index != NONE && child_index != NONE)
	{
		s_object *object = OBJECT_FROM_INDEX(object_index);
		short slot = object->slot212;
		long current = NONE;
		byte counter;

		if (slot != NONE)
			current = object->children[slot];
		if (current == child_index)
		{
			counter = object->counter1fb;
			if (counter > 0)
			{
				real value = (real)counter * g_510c54->rate * (10.0f / 3.0f);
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
		counter = object->counter1fa;
		if (counter > 0)
		{
			real value = (real)counter * g_510c54->rate * (10.0f / 3.0f);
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

bool __stdcall function_c4410(long unit_index, void const *creation, bool *out_of_memory);
void __stdcall function_c4820(long unit_index);
void __stdcall function_c4880(long unit_index);
bool __stdcall function_c6b30(long unit_index);
bool __stdcall function_c6b90(long unit_index, long name, real *value, bool *active);
void __stdcall function_ced30(long unit_index, long object_index);
void __stdcall function_ceea0(long unit_index, long object_index);
void __stdcall function_112070(long unit_index, dword const *node_mask, long node_count, struct real_quaternion_transform *transforms);
void __stdcall function_112dc0(long unit_index, transform4x3f *matrix);
void __stdcall function_1130f0(long unit_index, long node_count, transform4x3f *nodes);
void __stdcall function_114710(long arg_0, long arg_1, long arg_2);
void __stdcall function_72c70(dword value);

/* empty ret-12 handler folded with retail 0x2dae30 (marked on class_2dae30::function_2dae30 in src/unknown_2dae10.cpp) */
PRIVATE void __stdcall unit_callback_empty_ret12(long, long, long) {}

/* the callbacks of the unit object type's table at 0x4679c0 */
void *g_4679c0[29] =
{
	0, 0, 0, 0, 0,
	0, 0, (void *)function_c4410, 0, 0,
	(void *)function_c4820, (void *)function_c4880, (void *)function_c6b30, 0, 0,
	(void *)function_c6b90, 0, (void *)function_d0980, (void *)function_ced30, (void *)function_ceea0,
	(void *)unit_callback_empty_ret12, 0, 0, (void *)function_112070, (void *)function_112dc0,
	(void *)function_1130f0, 0, (void *)function_114710, (void *)function_72c70
};

struct s_vertex_block
{
	byte type;
	byte unknown01[3];
	long offset4;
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

// @retail 0xd35a0
s_vertex_block *function_d35a0(long index, s_surface_colour_group *group, bool instance, long vertex_index)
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
	if ((resource->flags & 2) && function_12de70(&resource->block, 3))
	{
		result = &resource->runtime->data->block;
		long offset;
		if (result->type == 0x2e)
			offset = *first_vertex * 4;
		else
			offset = *first_vertex * 3;
		result->offset4 = offset;
		result->offset = offset;
	}
	return result;
}

struct s_structure_lightmap_triangle
{
	long cluster_index;
	long instance_index;
	byte unknown08[0x18 - 0x08];
	long unknown18;
	byte unknown1c[4];
	long part_index;
	long part_offset;
	long lightmap_part_index;
	byte unknown2c[4];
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

struct s_16e290_resource;
long function_16e290(s_16e290_resource *resource);

// @retail 0xd1d70
bool function_d1d70(s_structure_lightmap_triangle const *triangle, s_mesh **out)
{
	bool result = false;
	byte *bsp = (byte *)g_4e0348;
	if (triangle->instance_index != NONE)
	{
		byte *instances = *(byte **)(bsp + 0x144);
		short definition_index = *(short *)(instances + triangle->instance_index * 0x58 + 0x34);
		byte *definitions = *(byte **)(bsp + 0x13c);
		s_surface_geometry_resource *resource = (s_surface_geometry_resource *)(definitions + definition_index * 0xc8);
		if (function_12de70(&resource->block, 3))
		{
			result = true;
			*out = resource->sections;
		}
	}
	else if (*(long const *)triangle->unknown08 == NONE)
	{
		byte *clusters = *(byte **)(bsp + 0xa0);
		s_surface_geometry_resource *resource = (s_surface_geometry_resource *)(clusters + triangle->cluster_index * 0xb0);
		if (function_12de70(&resource->block, 3))
		{
			result = true;
			*out = (s_mesh *)function_16e290((s_16e290_resource *)resource);
		}
	}
	return result;
}

#define MESH_BLOCK_UV_FLOAT 0x18
#define MESH_BLOCK_UV_A 0x1e
#define MESH_BLOCK_UV_B 0x1f
#define MESH_BLOCK_COLOR_A 0x2e
#define MESH_BLOCK_COLOR_B 0x2f
#define MESH_BLOCK_NORMAL 0x30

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

// score 4 (was 4): in the compressed branch retail reads the triangle's b and
// c indices in the other order, so the two unpacked points land in the other
// pair of SSE registers and u and v swap registers.
// @retail 0xd2bf0
void function_d2bf0(s_mesh *mesh, long triangle_index, real u, real v, real *out_a, real *out_b)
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

// @retail 0xd2dc0
void function_d2dc0(s_mesh *mesh, long triangle_index, real u, real v, real *out_a, real *out_b)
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

static inline void unpack_normal(dword value, vector3f *vector)
{
	vector->i = ((real)(long)(value << 21) * (1.0f / 1048576.0f) + 1.0f) * (1.0f / 2047.0f);
	value >>= 11;
	vector->j = ((real)(long)(value << 21) * (1.0f / 1048576.0f) + 1.0f) * (1.0f / 2047.0f);
	value >>= 11;
	vector->k = ((real)(long)(value << 22) * (1.0f / 2097152.0f) + 1.0f) * (1.0f / 1023.0f);
}

// @retail 0xd31c0
bool function_d31c0(s_mesh *mesh, real u, real v, long triangle_index, vector3f *out)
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

// @retail 0xd33a0
bool function_d33a0(s_mesh *mesh, long triangle_index, real u, real v, color3f *out)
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

// @retail 0xd3630
bool function_d3630(s_vertex_block *block, long triangle_index, s_mesh *mesh, real u, real v, color3f *out)
{
	bool result = false;

	if (block)
	{
		s_triangle *triangle = mesh->triangles + triangle_index;
		byte *data = block->data + block->offset4;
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

// @retail 0xd0620
void function_d0620(s_object_child_iterator *iterator, long object_index)
{
	s_object *object = OBJECT_FROM_INDEX(object_index);
	bool done = false;

	while (!done)
	{
		if (object->value14 != NONE && TEST_FIELD_BIT(object->flag26) && ((1 << OBJECT_FROM_INDEX(object->value14)->type) & 3))
		{
			object_index = object->value14;
			object = OBJECT_FROM_INDEX(object_index);
		}
		else
			done = true;
	}

	iterator->root = object_index;
	iterator->current = object_index;
	iterator->next = object->first_child;
}

struct s_effect_color_query
{
	real unknown00;
	real unknown04;
	real unknown08;
	dword color_a;
	dword color_b;
};

long __stdcall function_d2a50(long flags, long object_index, bool value, s_effect_color_query *query,
    long unused, point3f const *point);
long function_e5670(long unit_index);

bool function_14af40(bool value, point3f const *point, vector3f const *vector, long object_index,
    bool a, void *surface, point3f *hit_point);
long __stdcall function_d1e10(void const *surface, s_effect_color_query *query, long flags, bool value);
struct s_structure_collision_result;
bool function_14b120(s_structure_collision_result const *collision, void *surface);

extern vector3f const g_4406f0[5] =
{
    { -10.0f, 0.0f, 0.0f }, { 10.0f, 0.0f, 0.0f },
    { 0.0f, -10.0f, 0.0f }, { 0.0f, 10.0f, 0.0f }, { 0.0f, 0.0f, -40.0f }
};
extern vector3f const g_4406e4 = { 0.0f, 0.0f, -10.0f };

// @retail 0xd2a50
long __stdcall function_d2a50(long flags, long object_index, bool value, s_effect_color_query *query,
    long supplied_direction, point3f const *point)
{
    long result = 2;
    vector3f const *directions;
    long count;
    if (flags & 1) { directions = g_4406f0; count = 5; }
    else
    {
        directions = (flags & 4) ? (vector3f const *)supplied_direction : &g_4406e4;
        count = 1;
    }
    if (g_4e0344 && g_4e0344->count > 0 && g_4e0348)
    {
        byte *bsp = (byte *)g_4e0344->locations;
        if (*(long *)(bsp + 0x1c) != NONE && *(long *)(bsp + 4) == *(long *)((byte *)g_4e0348 + 8))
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
                if (function_14af40((bool)value, &start, direction, object_index, true, surface, &hit_point))
                    result = function_d1e10(surface, query, flags, value);
                long next = frame.i + 1;
                frame.i = next;
                direction++;
            }
        }
    }
    return result;
}

// @retail 0xd2bb0
long function_d2bb0(void *source, s_effect_color_query *query)
{
    byte surface[0x38];
    s_effect_color_query **query_reference = &query;
    long result = 2;
    if (function_14b120((s_structure_collision_result const *)source, surface))
        result = function_d1e10(surface, *query_reference, 0, 0);
    return result;
}

/* a query's flags without the option that samples several directions */
#define SURFACE_QUERY_FLAGS_ONE_DIRECTION(flags) ((flags) & 1 ? (flags) & ~1 : (flags))

PRIVATE __forceinline bool surface_status_failed(long status)
{
    return status == 1 || status == 2 || status == 3;
}

// @retail 0xd1850
long function_d1850(long object_index, bool value, s_effect_color_query *query)
{
    bool failed = false;
    if (g_4e0344 && g_4e0344->count > 0 && g_4e0348)
    {
        byte *bsp = (byte *)g_4e0344->locations;
        if (*(long *)(bsp + 0x1c) != NONE && *(long *)(bsp + 4) == *(long *)((byte *)g_4e0348 + 8))
        {
            s_object *object = OBJECT_FROM_INDEX(object_index);
            s_object_tag *definition = TAG_FROM_OBJECT(object);
            long flags = 0;
            if (TEST_FIELD_BIT(object->flag13)) flags |= 1;
            if (TEST_FIELD_BIT(definition->flag1)) flags |= 1;
            point3f *point = (point3f *)((byte *)object + 0x30);
            long status = function_d2a50(flags, object_index, value, query, 0, point);
            if (surface_status_failed(status))
            {
                failed = true;
                if (flags & 1)
                {
                    status = function_d2a50(SURFACE_QUERY_FLAGS_ONE_DIRECTION(flags), object_index, value, query, 0, point);
                    if (surface_status_failed(status)) failed = true;
                }
                if (status != 3)
                {
                    short type = definition->type;
                    if (type == 1)
                    {
                        byte *unit_tag_bytes = g_4e3b44[OBJECT_FROM_INDEX(object_index)->tag_index & 0xffff].bytes;
                        if (!((1 << unit_tag_bytes[0x1f0]) & 0x28)) goto no_sky;
                    }
                    else if (type == 0) { if (function_e5670(object_index) != 2) goto no_sky; }
                    else if (type == 0xc)
                    {
                        byte *unit_tag_bytes = g_4e3b44[OBJECT_FROM_INDEX(object_index)->tag_index & 0xffff].bytes;
                        if (!(bool)((*(dword *)(unit_tag_bytes + 0xd4) >> 4) & 1)) goto no_sky;
                    }
                    else goto no_sky;
                    failed = surface_status_failed(function_d1a30(object_index, point, (s_sky_surface_record *)query));
                no_sky:;
                }
            }
        }
    }
    return failed ? 0 : 1;
}

struct s_lighting_record
{
	color3f color0;
	vector3f direction0;
	real length;
	real value1c;
	color3f color1;
	vector3f direction1;
	color3f color2;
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
	s_tag_data value1c;
};

struct s_lighting_parameter_block
{
	long count;
	s_lighting_parameters *entries;
};

void function_117c80(vector3f const *input, vector3f *output, real angle);
real magnitude3d(vector3f const *vector);
real function_13b390(void const *function, real input, real range);

#define lighting_pin(value, lower, upper) ((value) < (lower) ? (lower) : (value) > (upper) ? (upper) : (value))

PRIVATE __forceinline void lighting_pin_color(color3f const *input, color3f const *lower, color3f const *upper, color3f *out)
{
	out->red = lighting_pin(input->red, lower->red, upper->red);
	out->green = lighting_pin(input->green, lower->green, upper->green);
	out->blue = lighting_pin(input->blue, lower->blue, upper->blue);
}

PRIVATE __forceinline real lighting_function(s_tag_data const *function, real input)
{
	real value = function_13b390(function, input, 1.0f);
	byte *header = function->address;
	if (!(header[1] & 0xf0))
	{
		real lower = *(real *)(header + 4);
		real upper = *(real *)(header + 8);
		value = lighting_pin(value, 0.0f, 1.0f);
		value = (upper - lower) * value + lower;
	}
	return value;
}

PRIVATE __forceinline void lighting_negate(vector3f *vector)
{
	vector->i = 0.0f - vector->i;
	vector->j = 0.0f - vector->j;
	vector->k = 0.0f - vector->k;
}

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

// score 375 (was 390): existing length_sq3f(&record->direction0) matches direction0's reload, x87 length sum and
// normalize verbatim (2172/2189 B, exact 566/566 insns, frame 0x28); TEST operands at +0x2b, lightmap vs normal
// loads, length slot, pins, rotation and scale scheduling remain.
// Earlier 390 (was 414): single-return lighting_function clamping value in place (as function_13bb90) removes the
// duplicated fourth-call tail and recovers 2189/2189 B at frame 0x28; TEST operands at +0x2b, lightmap vs normal
// loads, length slot, pins, rotation and scale scheduling remain.
// Earlier 450 (was 501): 2189/2189 B, frame 0x28. TEST operands at +0x2b, lightmap vs normal
// loads at +0x49, length slot, pins, rotation and scale scheduling differ. A square-weighted
// reflected color doubled in place by vector3f_scale restores the RGB store order.
// Earlier work recovered the 0x28 frame and entry/scan (0..28, +0x2b) at 2189/2189 B (aligned 527 ->
// 305, masked 338 -> 250) with retail parameter order (type, query, block, ...), single-loop scan,
// false-initialized result flag, aggregate lightmap copy + bias, existing rotate_vector_170d70,
// vector3f_negate_ab, vector3f_scale and two-return lighting_function. Body block order, normalize
// x87 order and blend registers remain.
// MiniMax A (11-19): no new form, no lower score (529 plain, 602 on the reduced image): retail takes the block in
// EAX, the type in ECX and the query in EDX, and this build takes the block in EDX and the query in EAX, so the
// entry's register roles, the frame (0x2c against retail's 0x28) and every later register differ; the parameter
// order is fixed by the rules, so retail's order is reported here. The base and lightmap arguments exchanged at
// the definition and at the call compile to the same bytes, so the exchange cannot be measured from this file;
// the body is unchanged.
// Earlier detail: The 0x2c frame has an extra word. The selection result spills and the block and query use exchanged registers.
// Previously noted: frame 0x2c against 0x28, the selection result spilled where retail has constant exits, and the block/query arrive swapped (ours block EDX, query EAX; retail EAX/EDX); retail's convention form (452) raises 0xd4080.
// MiniMax I (11-17): no new form, no lower score (529): the reduced build of this function is not faithful on its
// own - a single-address reduced image reads 602 and 2139 bytes where the wider reduced image and the full image
// read 529 and 2189 - so this round's forms were judged on the full check. The one that lowers the reduced score,
// returning the result from the found block instead of from a stored byte, gives retail's frame (0x28) and retail's
// length (2189) and reads 566 on the full image, which is worse than the 529 the kept body reads there, so it was
// dropped and the body restored. What still differs is the entry: retail keeps the block in EAX and the query in
// EDX where this build has the block in EDX, and the count is tested twice around the scan.
// MiniMax H (11-18): score 529 (was 529): no new form, no lower score; retail hands this function its block in
// EAX and its query in EDX where this build has the block in EDX and the query in EAX, the frame stays 0x2c
// against retail's 0x28, and the selection result still spills where retail keeps it in a register; the
// parameter order that would fix the swap is retail's and the callers' declarations are in files this lane
// may not edit.
// MiniMax C (11-19): no new form, no lower score (529): the frame is 0x2c against retail's 0x28, the selection result still spills where retail keeps it in a register, and the block and the query still arrive swapped (ours block EDX and query EAX, retail EAX and EDX); retail's own parameter order is (type, query, block), which this lane may not change.
// Earlier score 529 (was 529): frame 0x2c against 0x28, the selection result spilled where retail has constant exits, and the block/query arrive swapped (ours block EDX, query EAX; retail EAX/EDX); retail's convention form (452) raises 0xd4080.
// Earlier status line, merged in r127 (529, was 529): frame 0x2c against 0x28, the selection result spilled where retail has constant exits, and the block/query arrive swapped (ours block EDX, query EAX; retail EAX/EDX); retail's convention form (452) raises 0xd4080.
// MiniMax E (11-16): no new form, no lower score (529): the call boundaries agree with retail's; what is left is the entry - our frame is 0x2c against retail's 0x28, retail saves EDI in the prologue where this build pushes it inside the branch, retail keeps the block in EBX and the query in EDX where this build has the block in EDX, and the selection result still spills where retail keeps it in a register.
// MiniMax E (11-15): no new form, no lower score (529): the call boundaries agree with retail's (0x117c80 and 0x13b390 four times), so what is left is the frame (0x2c against retail's 0x28) and the selection-result spill.
// MiniMax C (11-16): 529, was 529: no new form, no lower score; the call boundaries agree with retail's
// (0x117c80 and 0x13b390 four times), but the frame is still 0x2c against retail's 0x28, the selection
// result still spills where retail keeps it in a register, and the selection root's three components are
// still stored in the other order (retail stores the x and the y before the z).
// Earlier status line (529, was 529): Frame 0x2c versus 0x28, selection-result spill and block/query homes remain (ours ends `ret 0xc` as retail).
// MiniMax I (11-15): no new form, no lower score (529): retail hands this function its block in eax and its query in edx
// while this build swaps them, so the frame stays 0x2c against retail's 0x28 and the selection result still spills where
// retail keeps it in a register; the parameter order is retail's and the callers are in files this lane may not edit.
// MiniMax B (11-12): no new form, no lower score (529); retail hands this function its block in eax and its
// query in edx while this build swaps them, so its frame is 0x2c against retail's 0x28 and the selection
// result spills where retail keeps it in a register; the parameter order that would fix the swap is
// retail's, and the callers' declarations are in files this lane may not edit.
// MiniMax S (11-11): no new form, no lower score (529): retail hands this function its block in eax and its query in edx while this build swaps them, and its frame is 0x2c against retail's 0x28.
// MiniMax S (11-14): no new form, no lower score (529): re-measured this round; retail still hands this function its block in EAX and its query in EDX while this build swaps them, so the frame stays 0x2c against retail's 0x28 and the selection result still spills where retail keeps it in a register; the parameter order that would fix the swap is retail's, and the callers' declarations are in files this lane may not edit.
// MiniMax D (11-01): no new form, no lower score; retail hands this function its block in eax
// and its query in edx while ours swaps them, and the parameter order is not ours to change.
// Earlier (529, was 529): Frame 0x2c versus 0x28, selection-result spill and block/query homes remain (m3 lane 13 r77 too).
// w14B (11-06): walked against retail statement by statement: no logic difference (field offsets, constants,
// condition directions, call arguments and the result path all agree). Early return (`if (parameters) {...
// return true;} return false;`) 566: frame 0x28 and the stack-argument load agree, block still in EDX and query in
// EAX; every order of the type/query/block parameters stays 566 (only 0xd4080 moves, 440-441): the convention
// follows the body. `bool result = false; ... result = true;` 573 (0xd4080 509); `if (count <= 0) return false;` 561.
// Retail's statement order (adjusted pinned with lower2/upper2 before base; square formed right after the
// direction1 negate): pins swapped 560, early square 555, both 547; none kept (0xd4080 363 and 0x3db00 MATCH unchanged).
// Round 52 (lane 13, fast): the selection loop without the outer count test and the mask in the test 581;
// that loop with `bool result = false` ... `result = true` 602 (0x3db00 lost); with `if (!parameters) return
// false;` ... `return true;` 563 (frame 0x28, single count test and constant results as retail; block/query
// still swapped); result first, that loop, `if (parameters)`, true last 589 (lost); retail's block start
// (length, `adjusted = *lightmap`, `normal = *input_normal`, bias added in place after the normalize) with
// the result variable 581, with true/false returns 549, alone 554 (all lose 0x3db00: block takes ebx as
// retail, but record then takes esi and arrives in esi, `ret 8`).
// Round 36 (lane 1, fast, with matched 0x3db00; aligned/shape = difflib counts over the listing, base 527/271):
// `record` stays a stack argument only while our allocator gives it EBP; when it gets ESI this function
// returns `ret 8`, 0xd4080's convention moves and 0x3db00 is lost. Loop without the outer count test 581
// (526/267); plus `bool result = false ... = true` 589 (record in esi, 0x3db00 lost); plus early
// `return false` 564 (frame 0x28); plus `if (parameters) { ... return true; } return false;` 580 (505/262,
// frame 0x28) = base B; B + struct-copy normal after the length 564 (lost); B + lightmap copied into
// `adjusted` with the bias added in place 572 (lost); B + lightmap clamp before base clamp 567 (489/218);
// B + direction0 as `0 - normal` 608; B + both length scales before either is applied 542 (412/257,
// 2189 bytes); B + fade named before the last luminance 586 (440/244); B + clamps + scales + fade 552
// (351/195, 2189 bytes, frame 0x28) = C; C + struct-copy normal / lightmap copy / both 565/592/593 (lost;
// block in eax and query in edx as retail, but record in esi); both + direction0 `0 - normal` 558
// (442/174, frame 0x2c) = D; D + `real bias = parameters->bias` read once (retail loads it once into
// xmm2) 552 (439/156); that + the direction0.k clamp through `pinned_real` 562 (lost); that with
// (block, query, type) declared order 552 (identical); with `dword mask` named before the loop 559
// (mask in eax as retail); with the result variable 554 (lost: block/query take edi/ebx and
// parameters/record ebp/esi, retail's allocation exactly permuted).
// Round 39 (lane 1, fast, 0x3db00 kept unless noted): the incoming register follows the callee-saved home
// (ebx <- eax, edi <- edx), so the convention is decided by which web gets ebx. The existing input_normal
// alias declared at the top 529 (identical); D9 + named mask + result variable 565 (0x3db00 lost); D13 with
// the result declared at the top/after parameters/late, `result = true` first or last, mask named or not:
// 554/565/553/549, 554/565/553/549, 559/557/526/525; on D9, result (top/late/none) x true first/last x
// named mask x length from the copy x struct-copy normal (40 forms): best `bool result = false;` declared
// right before the found test with `result = true;` first in the block 520 (2189 bytes, shape 271 -> 187,
// block eax and query edx as retail, 0xd4080's call setup becomes retail's; it uses D9's one-use fade and
// direction0 negated per component as 0xd4080 writes it), without fade 526, with copy + lighting_negate 598, both 605;
// that 526 form with the base pin first 550, scale2 at its use 529, both 575, `result = true` last 559;
// result at the top with true first: 549/545 (retail's ebp/esi/edi homes, result in bl, 0x3db00 kept).
// Diagnostics: the normal copied before the loop (before or after the count read) gives block eax /
// query edx; one more block read after the loop makes block a stack argument.
// Selected ordinal 587; combined admission mask 570; unsigned scan 529; shared bias local 559
// (caller lost); common blend weight 533.
// frame 0x2c versus 0x28, stored result and block/query registers differ.
// Late success return 577; short result 585; direct primary output 598; early square 579;
// negate normal before copy 546; late return plus parameter order 577; ordered countdown
// traversal 560 (retail length); countdown with tested result 566.
// second scale starts at its application; retail length, extra frame word remains.
// Early lightmap workspace 579 (caller lost); lightmap clamp first 587; primary copy/clamp 598;
// early final fade 529/2196; second scale at use 529/2189 kept.
// Final fade with late second scale 541/2175 (restored).
// Complete RGB sample/lower/both/upper/sample-upper/lower-upper/all captures 634/655/774/664/810/730/913 (upper
// forms lose caller); read-only selected parameters 529. Original helper and body restored.
// Captured normal with existing squared-length helper 508 plain (rejected: caller 442); final selected-pointer result
// 570; captured normal plus final pointer 561; completion-assigned result 572 and with normal 573
// (both lose caller); early color declarations 529; declaration/completion forms 572/573.
// Native normal copy and its name/scope combinations 613 (caller 510; matched caller lost);
// captured-normal role names, entry color declarations and entry length 508 (caller 442);
// inline/noinline declarations 508 (caller 442). Restore original body to preserve caller 364.
// Round 222: native query-vector field 529; field at every use 567; native query copy 578; original-query squared-length helper 529; native-query length before copy 528; all RGB first products 530; all RGB illumination terms 577; normal memcpy 578.
// Negative selection bool/byte/short/long 534/534/567/565; with uniform live block count
// 561/561/531/533. Original selection, count snapshot and every math/helper form restored.
// Incoming lightmap value before normal: native/component/library copy 551/546/551;
// after length: native/component/library copy 556/554/556;
// reused channel scalars 555; native adjusted-value construction 551. All restored.
// Curve helper per-use header/bounds/both 534/545/529; clamp in mapping expression 529;
// with per-use header/bounds/both 534/576/564; header guard return 529. All restored.
// Round 161: Native clamp/rotation/negation results 716/568/611; clamp-rotation/clamp-
// negation/rotation-negation/all 728/808/649/831; all with ordinary clamp inline 831. Negation
// result forms lose the matched caller; original helpers and body restored.
// Paired scalar-output recovery: numeric/vector results 578/578; helper guard 574;
// parallel products 577; early numeric returns/input copy 577/586; entry/root defaults
// 570/573; captured length/default plus capture 577/560; coordinated order/order plus capture 577/577.
// Every paired helper, input observation, signature and call restored.
// Round 165: Positive selection result byte/word/long/dword at original declaration
// 531/561/559/559; entry declarations 531/561/559/559. Original bool result and every
// vector/color/rotation operation restored; frame 0x2c versus 0x28 and block/query/result homes
// remain. Both caller levels preserve their original measurements.
// Round 245: Ordinary normalization/clamp/curve inline availability, each and all
// seven combinations, 529 each; all three plus ordinary negation 529. All restored.
// Round 384: channel-local sample/lower/upper/sample-lower/sample-upper/lower-upper/all
// clamp captures 591/582/569/581/566/562/569; plain clamp branch stores 572.
// All eight lose the matched caller; original complete clamp and target body restored.
// Round 220: Indexed entry-base snapshot 563; repeated flag snapshot 530; both 563;
// default-first with base/flags/both 562/531/562; live count with base/base-flags 564/563.
// Base snapshots recover frame 0x28 but regress; original scan and complete body restored.
// Round 390: conditional last-selection publication with native entry pointer,
// combined admission mask and live-count masks 0-7: 529/565/570/567/567/561/574/570.
// Original scan, positive result, complete math body and all helper/caller contracts restored.
// Round 392: dead first-clamp workspace reused for either later clamp, native/CRT
// normal copies before/after intrinsic length: 567/581/566/588 for each workspace.
// CRT forms lose a matched caller; original distinct color objects and body restored.
// Round 247: current-frame normal/color/both role names, entry declarations and their
// three naming combinations, bounded-color consumption scope with both names: 529 each.
// Original vector/color homes, declaration phases, selection and complete body restored.
// Round 253: Native RGB bias/reflected/scales/bias-reflected/bias-scales/
// reflected-scales/all/all-short component loops 541/537/530/532/578/530/577/572.
// Original selection, all private helpers, complete body and shared color type restored.
// Existing curve mapper scalar-first/persistent-record-reference/both contracts,
// forced or ordinary inline, 529 each; scalar-first or record-reference outlined
// contracts 849 (1903 bytes; caller lost). Original mapper, all calls and body restored.
// Round 257: Mapper lower-independent/upper-independent/upper-exclusive bounds
// 529/551/551; separate bounded input with lower-exclusive/lower-independent/
// upper-independent/upper-exclusive tests 529/529/551/551; existing returning pin 529.
// Original mapper, complete body and every caller contract restored.
// Round 207: reverse ordinal last-applicable search with current-entry receiver,
// complete admission mask and final-pointer result subsets 0-7:
// 568/562/525/563/576/582/576/592. Combined-mask 525 is only four lower, dropped;
// original forward scan, positive result and complete body/helper contracts restored.
// Round 209: Captured-normal squared-length helper with entry-base/flag/both/live-count/base-
// count/flag-count/all/all-readonly forms 554/508/550/544/555/508/554/554. Entry-base combinations
// recover frame 0x28 and first +8, but argument homes remain. All leave the caller 441/442 versus
// 364; plain confirms 508/442, a target gain of 21 against caller regression 78. Original scan,
// input observations, math, helpers, interfaces and complete body restored.
// Complete reused scalar normal captures ijk/ikj/jik/jki/kij/kji:
// 555/555/553/553/553/553; immutable/native component-publication 555/555.
// Frame remains 0x2c; every form puts caller at 442 versus 364. Original
// input observations, native vector, length expression and complete body restored.
// Round 268: shared final color-scale scalar pairs 1-2/1-0/2-0/all, original luminance
// workspace 567 each; split luminance producers 529/529/529/567. Frame stays 0x2c;
// caller 364 and exact caller survive all eight. Original scalar graph and body restored.
// Round 232: Ordered normalizer single-result zero/magnitude defaults, direct/shared
// scale, forced/ordinary inline: 530 each (caller 457/413 versus 364). Original
// returned-length contract, helper, all inputs and full body restored.
// Round 235: uniform published-length field consumers with combined admission/entry-base/
// late-result subsets 0-7: 577/562/569/564/571/571/577/570. All regress both caller
// levels; original local length, selection, helper graph and complete body restored.
// Round 273: Repeated primary/secondary/ambient output-field pointers in single/pair/all
// subsets 535/529/530/532/533/537/533; all with primary direction 532. Original fields,
// native workspaces, helper contracts and body restored; frame 0x2c versus 0x28 remains.
// Round 235: Complete selection-header value with native-entry/combined-mask/entry-false
// result subsets 567/568/573/572/544/545/571/572. Frame 0x28 is recovered but type moves
// to the stack; original scan inputs, result, helpers and complete body restored.
// DH291: Library-copy primary-color/secondary-direction/ambient-direction publications,
// seven subsets 529 each; complete transfers with dead bounded-color workspace reused for the
// final ambient clamp 556. Original complete body and all helper/caller contracts restored.
// M321: Complete input/normal/limited squared-magnitude stages, masks 1/2/4/3/5/6/7, then complete products
// 529/529/530/529/530/530/530/574. Original complete body restored; frame 0x2c versus 0x28, selection spill and block/query homes remain.
// Lane 17 r36 (fast): `if (!parameters) return false;` with `return true` at the end 568 (frame 0x28 as retail,
// 2168 bytes); that without the `count > 0` wrapper (one count test, as retail) 564 (2153); plus the lightmap
// copied to a local and biased in place 569 (2189 bytes, 0x3db00 lost); single-test loop with `bool result = false;`
// and `result = true;` first 595; early return with a named mask before the unwrapped loop 564. Block/query stay EDX/EAX.
// P286: Complete cosine/axis/subtraction vector phases with existing setter/add-scaled
// subsets 1/2/4/3/5/6/7 554/553/554/554/555/554/555; complete initial-scale helper 554.
// All restored; frame/selection/query homes remain, both shared-user controls unchanged.
// Round 79 (m3 lane 9, fast; 0x3db00 kept, 0xd4080 364 throughout): the entries array in a pointer local for the
// scan 565; the block count read at each use 567; the normal copied after the length store 528 (as round 222);
// the luminance's 2.0 written last 529; count declared before the parameters pointer 529 (same code). Ours now
// returns `ret 0xc` like retail; the block/query registers (ours edx/eax, retail eax/edx) and frame 0x2c remain.
// DL254: Existing shared clamp/negation/rotation output-pointer contracts, seven subsets then ordinary inline:
// 529/529/529/529/529/529/529/529. Original complete body and helper contracts restored;
// NOT kept: unsupported storage/return/domain nonmatches; native homes remain.
// M344: Scan-produced found/missing outcomes in bool/byte/short/long storage
// 597/534/561/560/538/538/562/560. NOT kept: unmatched scan flags enlarge the
// body; five native-frame forms also regress the caller 363 -> 440. Original
// selection result, frame, helpers and entire body restored.
// B407: Early degenerate normalizer exit, native/readonly output pointer, direct/existing
// scaler and forced/ordinary inline: 529/529/608/608/529/529/608/608. NOT kept: no gain;
// shared user 363 -> 368/364. Original helper, calls and complete body restored.
// P302: Existing RGB clamp actual lower/upper/input/output record references,
// graphs 1/2/3/5/6/7/15 then ordinary-inline full graph: 529/529/529/529/529/529/529/529. Original
// clamp/body restored; frame, selection-result spill and block/query homes remain.
// M353: Common failure exit with completed bool/byte/short/long results,
// retained count guard then early count exit: 573/579/575/576/573/579/575/576.
// All regress and lose matched caller 0x3db00; original full body and helpers restored.
// M356: One-past-entry forward !=/< and reverse !=/> scans, direct/reused flags:
// 559/562/564/564/535/536/535/536. NOT kept: all regress; original selection,
// complete body and helpers restored. Frame, result spill and block/query homes remain.
// M374: Native forward cursor/consumed positive count on the current scale graph,
// tested-pointer/bool-completion/early-failure/branch-success results, original/combined
// admission: 581/578/585/587/570/587/568/566. NOT kept: all regress; bool-completion also
// loses the matched caller. Original scan, full body and helper contracts restored.
// M377: Existing shared setter for initial/secondary/ambient vector copies,
// seven subsets, then complete graph with existing same-tree dot: 529/578/562/582/562/559/563/563.
// NOT kept: no gain; secondary/ambient forms grow frame to 0x30 and lose the
// matched caller. Original native copies, all helpers and complete body restored.
// M390: Double square/three color scales/two luminances, subsets 1/2/4/3/5/6/7,
// then all with immutable real length: 566/570/573/605/595/615/624/624. NOT kept: nonexact precision
// forms; original body restored, frame/result and block/query homes remain.
// M392: Existing normalization magnitude/paired rotation trig/projection double receivers, subsets 1/2/4/3/5/6/7 then immutable all: 628/618/617/676/673/622/678/678.
// NOT kept: nonexact precision/lifetime forms; no supported native-frame repair. Original complete body restored.
// AC556: Per-entry admission result confined to the original OR producer,
// bool/byte/char/signed-char/short/word/int/long: eight at 569, 2174 bytes.
// NOT kept: all regress and shorten away from retail; original scan, result,
// helpers, all nonqueued bodies and full target body restored.
// M398: Original primary/bounded-base/bounded-lightmap output defaults, masks
// 1/2/3/4/5/6/7, then all at entry: 529/529/529/553/553/529/529/580.
// NOT kept: no frame/result/carrier gain; original workspaces, helpers and body restored.
// M403: Actual serialized curve header, local/tag-field producer, native float/bounds
// members and mutable/readonly input: eight at 529/2189. NOT kept: no native
// frame/result/carrier recovery; original helper, records and entire body restored.
// N390: Explicit absolute-magnitude real/immutable-real, success/early exits,
// 574/574/574/574; double/immutable-double 573/573/573/573. NOT kept:
// no exact scratch/result form, shared-user regressions; original normalizer and complete body restored.
// Round 143 (m3 lane 7, fast, with 0xd4080, 0x3db00, 0x3dfe0): 0xd4080's unread stack argument passed on
// as an unread seventh parameter (any position; 0xd4080's parameter-address lines dropped) 530, 0xd4080 446
// at 1870 B with frame 0x40 and `ret 4` kept (the dead argument is dropped at the call). On it: 0xd4080's
// direction2 copied, negated and rotated in place 530/464; the rotation reading the axis through the global
// pointer 609/513 (record becomes a register argument, 0x3db00 lost), with in place 609/498, without the
// seventh parameter 610/496; single count test 581; `bool result = false;` first and `result = true;` last
// 573 (record arrives in ESI, `ret 8`, 0x3db00 lost; the scan is then retail's but for ESI/EBP and the
// incoming EAX/EDX), both 589; normal as an aggregate copy 579; lightmap copied whole then biased in place
// 536; lightmap pin before base 559; both copies 557; four together 570; five 586 (2209 B); five + in-place
// rotation 586/476; block/type/query in all six orders: 573 on the result form, 586 on the five-piece form
// (whose four callee-saved homes are retail's exactly reversed).
// m3 lane 10 r87 (fast with 0xd4080, 0x3db00, 0x3dfe0): re-measured `bool result = false;` first with `result = true;`
// last 573 (block and query take retail's EBX/EDI homes but arrive in EDX/EAX, record arrives in ESI) and the early
// `if (parameters) { ... return true; } return false;` 566. Listed forms first measured on the current body: `bool
// result = false;` declared right before the found test with `result = true;` first in the block 573 (2172 bytes);
// declared there with `result = true;` last 590 (0x3db00 lost); the first with the normal copied whole 570 (0x3db00
// lost). New: no result variable and `return parameters != NULL;` 570; that without the `count > 0` wrapper 587;
// `bool result = false;` first with `return true;` at the end of the found block and `return result;` last 563
// (masked aligned 281 -> 259, frame 0x28); `if (!parameters) return result;` ahead of the body 565 (2171 bytes).
// m3 lane 13 r77 (fast with 0xd4080 378 and 0x3db00 matched): retail's homes are block -> EBX (then the flags word, `test bl,
// 1`), query -> EDI, count -> EDX, mask -> EAX; ours query -> EBX, block stays in EDX (then the flags), count -> EAX, mask -> EDI.
// The only caller 0xd4080 sets EAX (block), then EDX (query), ECX (type). The /Gd compile-only pass already loads block into
// EAX and count into EDX, so it cannot screen this. Diagnostics (reverted): deleting the 0x117c80 call or any one of the four
// 0x13b390 curve calls leaves block in EDX (594/675/649/649/645), so no single call's pressure decides it. Forms: `bool result
// = false;` before the test with `result = true;` first in the block 573; the mask computed before the count read 569 (query
// then takes EDI, block still EDX), with that result form 584, with early `return true`/`return false` 570; the input normal
// copied before the scan 532 (block arrives in EAX -> EBX and the flags take EBX as retail, but count/mask stay EAX/EDI and the
// query reads move ahead of the scan; aligned 333 -> 326), with the mask at the top too 566, with early `return true`/`return
// false` instead 567 (frame 0x28 and block EAX -> EBX as retail, masked+stack aligned 319, the lowest seen; count and mask stay
// EAX/EDI). (The result placement and the early normal copy are round 39's forms, measured here on the current base.)
// Round 169 (m3 lane 6, plain checks with the file's 28 other functions, 0x3db00 and 0x3dfe0): our function already returns
// `ret 0xc` (block EAX, query EDX, type ECX in retail; ours query EAX, block EDX). Retail's length is the x87 body of an
// inlined magnitude3d taken before the normal copy: magnitude3d(input_normal) in place 529 (inlined, same code: the copy
// defined first reverses the sum); the length through magnitude3d ahead of the normal copy 528 (retail's exact x87
// sequence; one point, not kept); that with `adjusted = *lightmap` right after the length and the bias added in place
// after the normalize 552 (2191 bytes; loses matched 0x3db00, 8, and 0xd4080 378 -> 508); on the 528 form `bool result
// = false;` with `result = true;` first in the block 573 (2172 bytes, masked lower), constant exits (`if (!parameters)
// return false; ... return true;`) 568 (2168 bytes), `real bias = parameters->bias;` read once 559 (loses 0x3db00 again,
// 8; 0xd4080 508), the selection loop without the outer count test 579 (2172 bytes).
// M3 lane 1 r90 (fast with the file's functions, 0x3db00 and 0x3dfe0; aligned/register-masked counts in brackets,
// control 529 [527/281]; 0xd4080 378, 0x3db00 MATCH): base R = lane 10 r87's `bool result = false;` first with
// `return true;` at the end of the found block (re-measured 563 [505/259], frame 0x28). R without the `count > 0`
// wrapper (one count test, as retail) 567 [490/270] (2167 B): the loop's homes become retail's exactly (mask EAX,
// count EDX, block then the flags in EBX, query EDI), but block arrives in EDX and query in EAX. On that body the
// declared parameter order picks the incoming registers: (type, query, block) gives retail's convention (block
// EAX -> EBX, query EDX -> EDI) and retail's call setup in 0xd4080 (`mov edx, edi; mov ecx, ebx`, the order the
// last-to-first rule implies) 566 [491/272] (0xd4080 380, 0x3db00 kept); (query, type, block) 566 with the setup
// reversed (0xd4080 379); (type, block, query) 567 (unchanged convention). (type, query, block) on this body 529
// (same code; 0xd4080 455). On the one-test body with the old order, the normal and the lightmap copied whole with the
// bias added in place 578 (0x3db00 lost, 0xd4080 508); with (type, query, block) 576 (0x3db00 lost; record leaves EBP,
// frame 0x2c). Lead: the one-test result form with (type, query, block) has retail's entry, convention and loop;
// what is left is the body's copy/clamp schedule, whose retail forms move record off EBP and lose 0x3db00. All restored.
// M3 lane 14 r80 (fast with 0xd4080 378 and 0x3db00; masked = aligned count with registers and esp offsets masked, 275 at 529):
// retail's body order (the square right after the direction1 negate, the lightmap pin before the base pin) brings the body closest
// but its homes cascade. New: `if (parameters) { ... return true; } return false;` with a single-test scan (mask in the test, no
// outer count test) 579 (2162 bytes, masked 272); that return with retail's square and pin order 535 (masked 202, callers kept);
// that with the single-test scan 575 (2167, 226); the 535 form with `color3f adjusted = *lightmap;` after the length and the bias
// added in place 573 (2204, masked 194, but record becomes a register argument: `ret 8`, 0xd4080 508, 0x3db00 lost); `bool result = false;` first
// and `result = true;` last with retail's square and pin order 568 (masked 206, 0x3db00 lost). Re-measured: the early return 566
// (masked 263); `bool result = false;` first with `result = true;` last 573 (block EBX and query EDI as retail, record ESI,
// 0x3db00 lost).
// MiniMax R (11-11): no new form, no lower score (529): the entry convention and the loop's homes stay rotated against retail's, and the parameter order that would fix the entry is not ours to change.
// M3 lane 12 r120 (fast with 0xd4080, 0x3db00, 0x3dfe0, 0xd1e10; control 529, aligned 521, register/stack-masked 275; callers
// 378 / MATCH / 21): combinations of the listed retail forms, measured together for the first time. Letters: R `bool result =
// false;` first with `return true;` closing the found block, T `result = true;` there instead, B one count test, C
// parameters as (type, query, block), M the mask written in the loop test, D1 square right after the direction1 negate, D2
// lightmap pin ahead of the base pin, E length through magnitude3d ahead of the copies, S1 normal as an aggregate copy, S2
// lightmap copied whole with a named bias added in place, Q the query's three leading reals typed as a vector member (0xd1e10's
// three stores renamed with it). Positional/aligned/masked: R B C 566/491/272; R B C D1 D2 570/447/225; R B C D1 D2 E
// 570/438/218 (frame 0x28, `ret 0xc`, retail's entry up to +0xc, callers 380 / MATCH / 21: the closest form that keeps the
// convention, 2168 bytes); R B C M D1 D2 E 575/457/219 (0xd4080 455); R B C D1 D2 E Q 573/448/224. Every form with S1 or S2
// makes record a register argument (`ret 8`, parameters in EBP and record in ESI where retail has ESI and EBP) and loses
// 0x3db00 (8), with or without Q: R B C D1 D2 E S1 572/555/207, + S2 578/607/227, R B C E S1 S2 573/599/277, R B C D1 D2 E S2
// 587/589/209, R B C M D1 D2 E S1 583/555/206, R B D1 D2 E S1 574, R D1 D2 E S1 562, R T B C D1 D2 E S1 573, B C D1 D2 E S1
// 552 (frame 0x30), D1 D2 E S1 564; R T D1 D2 E S1 574 keeps `ret 0xc` but takes block in ECX and type from the stack (0x3db00
// lost). With S1 and E the x87 length and the interleaved normal copy are retail's instruction for instruction; what is left
// is which of parameters and record gets ESI. None kept (every positional score is above 529).
// P451: Count admission enclosing scan and consumer 573; selected pointer scoped inside 574;
// that graph with length before normal copy / early lightmap copy / shared bias / direct primary
// output / early square / lightmap-first clamps 573/568/573/606/548/571. NOT kept: all regress
// and lose 0x3db00; original body/helpers restored, frame 0x2c versus native 0x28 remains.
// M3 lane 4 r196 (fast with 0xd4080 378, 0x3db00 MATCH, 0x3dfe0 21, all unchanged): the second luminance in its own local
// 530; the first luminance's products field-first 529 (same code); `real remainder = 1.0f - square;` for the three color2
// rows 533; `real falloff = 1.0f - (0.1f * length + 0.6f);` ahead of scale0 541 (2175 B); the second luminance's products
// field-first 529 (same code).
// P476: Standard first-product-seeded input/normal/ambient magnitude reductions, masks 1/2/4/3/5/6/7, then explicit operations; normal/ambient forms lose matched 0x3db00. Scores 552/603/552/619/531/603/624/681.
// NOT kept: unmatched diagnostic source forms; original executable body restored.
// M3 lane 5 r182 (fast with 0xd4080, 0xd1e10, 0x3db00, 0x3dfe0): direction0's normalize through the existing normalize3d 540
// (retail's x87 magnitude shape appears); with direction0 as `0.0f - normal.x` per component 580 (2135 B: the k pin folds);
// the normal's normalize through normalize3d 540 (2174 B). Retail scales color1 through the register that holds
// &record->color1 for the copy ([ebx] here, [edi] in 0xd4080): a file-local in-place `*=` color-scale helper for the three
// scalings in both functions gives it, 524 (2191 B, masked 281 -> 270; 0xd4080 467), with both length scales ahead of
// either use 556. Retail-order rewrite (lead, build/r182/lead-d37f0-d4080.patch, match-only as a set): parameters as
// (type, query, block) with 0xd4080's call to match, one count test, length through magnitude3d ahead of
// `color3f adjusted = *lightmap;` and `vector3f normal = *input_normal;`, bias added in place, square right after the
// direction1 negate, lightmap pin ahead of the base pin, `return true` closing the found block, lighting_rotate reading the
// axis through `vector3f const *axis = g_4687b0` and the helper: 562 (2172 B, frame 0x28, 566 instructions as retail,
// masked 184); `result = true;` there instead 540 (entry and scan retail's but for the xor order); `parameters` declared
// before `result` 538; plus the bias in a local at its use 452 (2189 B, retail's length; 0x3db00 kept, 0xd4080 449);
// the bias local right after the lightmap copy 568; early `return false` 583. Left on 452: the normal copy through a
// copied query pointer, the bias load scheduled before the normalize, the length and normal magnitude in each other's slot
// (retail keeps the length in record's argument slot), the normalize's j/k operand order, the rotation's sine/dot
// interleave. Only acceptable forms (order, one test, copies, bias local, magnitude3d, helper, live axis) 515 but 0xd4080
// 454; without the live axis and helper 567 and 0x3db00 lost (8). On 452: the normalize's j/k as `*=` 452 (same code);
// lighting_rotate's projection (k, i, j) before the cross product 454 (masked 162; 0xd4080 433): retail's dot order differs
// between the two functions ((k + j) + i here, (k + i) + j in 0xd4080), so the shared helper's order cannot give both.
// P490: Standard forward coordinate copies at input/secondary/ambient transfers,
// masks 1/2/4/3/5/6/7, then backward complete transfers: 571/597/544/596/577/597/601/596.
// NOT kept: all regress and shorten away from retail; secondary forms also lose the matched
// caller. Original native copies, helpers and complete body restored; frame/result/carrier gaps remain.
// M3 lane 8 r167 (fast with 0xd4080, 0x3db00, 0x3dfe0; base = lane 5 r182's lead patch, re-measured 452 at 2189 bytes, 0xd4080
// 449, 0x3db00 MATCH): the mask written ahead of the flags, `(1 << (type + 1)) & flags`, 452 (VC keeps `test ebx, eax`);
// the length renamed to sort after the normalize's magnitude (normal_length, size) 452 each (the two slots stay swapped);
// the query's three leading reals as a vector3f member read as `query->normal` for the normal copy and the length, with
// and without the input_normal pointer (0xd1e10's three stores renamed with it, 542 unchanged), 452/452 (retail's `mov
// ecx, edi` copy pointer does not appear); the bias local ahead of the length, right after the normal copy, right after
// the length store 568/568/569 (2176 bytes); the normal's square as dot3f(&normal, &normal) 524 (2198 bytes).
// P500: Complete standard RGB bias/reflection/scale arithmetic, seven subsets, then both luminance producers:
// 530/983/650/1012/660/1080/1110/1343. NOT kept: All regress; reflected/scale forms grow beyond retail and do not
// recover native frame/result/carrier shape. Original complete executable body restored.
// m3 lane 14 r96 (fast with 0xd4080 378, 0x3db00 MATCH, 0x3dfe0 21, 0xd1e10 542; control 529): retail's only call
// (0xd4080: pushes, then `mov edx, edi` for the query and `mov ecx, ebx` for the type, the block already in EAX for its NULL
// test) fits (type, query, block) under the last-to-first setup rule, as lane 1 r90 found. New this round: the scan reading
// `block->count` in its own test (no count local, no outer test) 582 (2167 B); the square from the stored `record->length`
// 586 (2166 B; 0x3db00 lost, 8; 0xd4080 508); every later length use from `record->length` as well 577 (2175 B; same
// losses); the normal's squared length passed as `i * i + j * j + k * k` 540 (2174 B); the type mask as `long` 529 (same
// code). Body unchanged.
// M3 lane 11 r105 (fast with 0xd4080 378, 0x3db00 MATCH, 0x3dfe0 21, 0xd1e10 542; control 529): R T B C (`bool result
// = false;` first, `result = true;` closing the found block, one count test with the mask named before the loop,
// (type, query, block) with 0xd4080's call to match) 586 at 2159 B (frame 0x28 and block in EAX, but the result takes BL
// and record leaves EBP; 0x3db00 lost, 8; 0xd4080 503); `-0.75f < direction0.k` 529; `1.4f *` leading scale0 529;
// the first luminance's `* 2.0f` last 529; direction2 through a `turned` local negated and rotated into the record (0xd4080's
// form) 580 (2172 B; 0x3db00 lost, 8; 0xd4080 508). Body unchanged.
// P572: Existing curve-mapper range-byte admission, positive/complementary
// bool/byte/short/long: 529/529/529/529/529/529/529/529. NOT kept: no native
// frame/result or block/query-home recovery. Original mapper, four curve calls,
// observation boundaries and complete body restored.
// M3 lane 1 r112 (fast with 0xd4080 378, 0x3db00 MATCH, 0x3dfe0 21, 0xd1e10 542; the kept form also plain with the file's
// 30 other functions): kept the length through the existing magnitude3d at the same place (identical instructions, 529).
// Tried: on lane 5 r182's lead patch (re-measured 452, 0xd4080 449) the length as `real length = record->length =
// magnitude3d(input_normal);` after the two copies 547 (2216 B), ahead of them 490 (2214 B); the lead's body and helpers
// with main's 0xd4080 body (only its call reordered, scales through the lead's helper) 452 with 0xd4080 479; on main the
// chained length 562.
// MiniMax C (11-16): score 529 (was 529): no new form, no lower score; the call boundaries agree with retail's
// Round 179 (m3 lane 8, fast with 0xd4080 378, 0x3db00 MATCH, 0x3dfe0 21, 0xd1e10 542, all unchanged): retail's exits
// are a false hoisted into the entry block for the count test, a fresh false for the not-found test and a true at the
// end. On main's count test, `if (!parameters) return false;` with `return true;` at the end 568 (2168 B, first +0xc);
// the count guard and the loop reading `block->count` (no count local) 567 (2176 B); the query's normal pointer declared
// at the top 529 (same code); the block and the found parameters `const` 529 (same code); the scan through an entry
// pointer stepped with the index 568 (2175 B). Block EDX / query EAX against retail's EAX / EDX still.
// M3 lane 15 r94 (fast with 0xd4080 378, 0x3db00 MATCH, 0x3dfe0 21, 0xd1e10 542; control 529, aligned/masked 527/442): the
// scan's guard written `if (0 < count)` 568 (520/441): the guard merges with the loop's own test (one count test as
// retail), the block moves to EBX and the query to EDI and the flags reuse EBX, all as retail, but the block still arrives
// in EDX and the query in EAX; that plus (type, query, block) at the definition and 0xd4080's call 570 (523/445): retail's
// incoming EAX block / EDX query and homes, 0xd4080 380 (the order alone is the listed 529 with 0xd4080 455). On that:
// `if (parameters) { ... return true; } return false;` 574 (2174 B, frame 0x28; 503/397); `bool result = false;` first with
// `return true;` closing the found block and `return result;` 571 (2189 B, first difference +0x9; 508/402); `bool result =
// false;` first with `result = true;` closing / opening the found block 570 / 563 (both lose 0x3db00, 0xd4080 504); the
// result declared after the scan with `result = true;` closing / opening the block, or `return parameters != NULL;`, 588
// (0x3db00 lost) / 580 / 579; the 571 and 574 forms with lane 5 r182's statement order (length, lightmap copy, normal copy,
// bias local added in place, square after the direction1 negate, lightmap pin first) 586 / 587 (2206 B, 0x3db00 lost).
// Lead: `0 < count` with (type, query, block) is the first form giving retail's whole entry convention on main's order.
// AC570: Both length curves before the color stores, with tested selection,
// success exit, failure guard or late success, then early attenuation with
// those results: 539/577/554/569/529/573/553/579. NOT kept: failure guards restore frame and length
// but still swap block/query and regress. Late success loses 0x3db00.
// The scan result still spills and the incoming block/query registers are exchanged.
// Publish and read length 562, read published length after the primary direction 583, publish and read before normal copy 560.
// Ordinal sentinel scan 573, count predicate updated with selected entry 561, empty scan early false 540,
// selected/missing completion assignments 572, missing/selected completion assignments 589.
// NOT kept: the count-predicate form reaches the retail frame but grows to 2194 bytes. Late readback and both
// completion assignments lose a matched caller.
// Primary clamp-only/full-output scope 529/529; reflected clamp-only/full-output
// scope 529/529; joined and separate output scopes 529/529; scoped curve outputs
// with separate luminances 530; with the normal scope ending at its final copy 530.
// The 0x2c frame and selection spill remain.
// Round 422: Sole-exit missing-selection branch, success after/before the record stores: guarded index 573/547,
// one-test index 586/586, consumed-count cursor 568/565, end cursor 578/577.
// The selected result and incoming register homes still differ.
// Indexed rejection by combined/nested tests 529/529, with a single flags read 530/530.
// Counted entry cursor with either rejection test 541/541, with a single flags read 578/578.
// The cursor forms reach frame 0x28 but leave the result spill and shorten the body.
// m3 lane 10 r121 (fast with 0xd4080 378, 0x3db00 MATCH, 0x3dfe0 21, 0xd1e10 542; control 529, aligned / stack-masked 527 / 503 by
// this round's counter). Both builds end `ret 0xc`; the convention difference is only block EDX / query EAX against retail's
// EAX / EDX. Re-measured as a base: (type, query, block) with `if (0 < count)` 570 (523 / 500; 0xd4080 380): retail's incoming
// registers. On it: `bool result = false;` first with `return true;` closing the found block 571 (508 / 497): frame 0x28, first
// difference +0x9, where retail keeps the count in EDX and the mask in EAX and clears AL for the result ahead of the count test
// (ours count EAX, mask EDX, one false at the shared exit); the result declared after the pointer and set true at the end of
// the block with one return 570 (559 / 540): the false is then cleared at entry and the count sits in EDX as in retail, but in
// CL, with the query arriving in ECX and the type from the stack (0x3db00 lost, 8; 0xd4080 504); that with the count read
// declared first 565 (2193 B; same losses, the result spilled); `if (!parameters) return false;` with `return true;` at the end
// on the reordered parameters 575 (2166 B; 516 / 498); lane 5 r182's order (length, whole lightmap and normal copies, bias local,
// square after the negate, lightmap pin first, result set true at the end) without its helper changes 599 (2222 B; 0x3db00
// lost). So the form that hoists the false as retail does is the one that moves the incoming registers: what keeps the type in
// ECX and the query in EDX while the result is live from the top is not found.
// MiniMax G (11-18): no new form, no lower score (529): this build's frame is 0x2c against retail's 0x28 and the
// selected result still spills; retail's own parameter order is (type, query, block), with the block in EAX and the
// query in EDX, and this lane may not change the parameter order, so the lead that needs it stays blocked.
// M3 lane 7 r184 (fast with 0xd4080, 0x3db00, 0x3dfe0; control 529, aligned 365, masked 176): the caller's unread
// parameter passed on as an unread first parameter (every declaration and call) 530; that with the block moved last
// (flag, type, query, record, base, lightmap, block) 530; the block last without the flag 529 (same code: the
// convention follows the body); `bool result = false;` first with `if (parameters)` and `result = true;` last 573
// (0x3db00 lost), `result = true;` first 547 (frame 0x30, 0x3db00 lost); those without the count wrapper (mask before
// a `for (i < block->count)` loop) 585 (2160 B, frame 0x28, 0x3db00 lost) and 567 (0x3db00 kept).
// M3 lane 13 r114 (fast with 0xd4080 378, 0x3db00 MATCH, 0x3dfe0 21; aligned/masked [365/176]): the lightmap pin
// ahead of the base pin 560 (2193 B) [362/151]; the square right after the direction1 negate 555 [373/173]; `real
// bias = parameters->bias;` for the three adds 559 (0x3db00 lost, 8; 0xd4080 508); (type, query, block) with
// 0xd4080's call to match and the guard `0 < count` 570 (0xd4080 380) [359/179]; that with the lightmap pin first
// 559 [354/152], with the square moved too 565 [336/142], plus `if (!parameters) return false; ... return true;` 581
// (2171 B) [329/138]. Every retail-order form lowers the masked count and raises the positional one. Body unchanged.
// Conditional last-row selection 529, with an entry receiver 530, combined mask 571, or general bit first 531.
// Return true in the selected branch 566, with the entry receiver 563; explicit empty-block
// failure with the receiver 560 or combined mask 571. The selection spill and register homes still differ.
// M3 lane 7 r186 (fast with 0xd4080 378, 0x3db00 MATCH, 0x3dfe0 21, 0xd1e10 542; control 529, aligned/masked 527/401):
// (type, query, block) alone 529 (same code; 0xd4080 455, masked 293 -> 277); + `if (!parameters) return false;` and
// `return true;` 568 (2168 B, frame 0x28, 518/377); + one count test (mask in the test) 564 (2153 B, 514/372); on that the
// square after the direction1 negate and the lightmap pin ahead of the base pin 588 (2158 B, 475/344, best aligned); that
// with `if (parameters) { ... return true; } return false;` 576 (2166 B, 466/331); on the one-test form `color3f adjusted =
// *lightmap;` with the bias added in place 569, `vector3f normal = *input_normal;` after magnitude3d 586, both with the bias
// local 568, all with retail's order 585 (2204 B): each aggregate copy moves `parameters` to EBP and `record` to ESI, so
// record becomes a register parameter (`ret 8`), 0x3db00 is lost (8) and 0xd4080 rises to 495-504. Diagnostic (not
// keepable): retail's order with record read once through its address 586 (2215 B; block EAX -> EBX as retail, record on
// the stack but homed in ESI, parameters EBP; 0xd4080 380). Retail homes parameters ESI, query EDI, block EBX, record EBP:
// with retail's statement order this build ranks record above parameters.
// Lightmap copy before normal and length 555, length before lightmap and normal copies 552, lightmap copy between
// normal and length 552, lightmap copy between length and store 555, early lightmap copy with shared bias 559,
// channel initializer after length 562, early lightmap copy with clamp scope 555, early lightmap copy with branch
// returns 556. NOT kept: All early adjusted-color forms raise the score and move the record argument into a
// register. They lose the matched 0x3db00 caller.
// Workspace order for the three addressable 12-byte locals, all six name orders 529 each;
// both orders of the two color declarations at the start of the selected block 529/529.
// The entry still reserves 0x2c and spills the selection byte. Original body restored.
// Last applicable ordinal through indexed block entries, a captured array, an
// advancing cursor, or an exclusive end. Result before publication 591/571/601/577;
// constant result on each exit 611/587/609/572. NOT kept: all grow past retail;
// the 0x28 frame on the direct-index forms still leaves different entry roles.
// Signed indexed do/while latches with tested outcome, literal branch returns,
// early failure or late success assignment: do 569/580/583/580, while
// 529/566/568/573. NOT kept: the 569 form recovers frame and length but
// regresses. Late success changes the matched upstream caller.
// Success default true at entry or after selection, present or missing arm first,
// 563/565/564/568. Failure default false in the same forms 589/574/575/569.
// NOT kept: entry success default recovers frame 0x28 but the native register setup still differs.
// M3 lane 13 r127 (fast with 0xd4080 378, 0x3db00 MATCH, 0x3dfe0 21, 0xd1e10 542; control 529, aligned/masked 527/275; the
// second stacked score line above merged into the note). Lane 5 r182's retail-order lead rebuilt on this tree (its 0xd37f0
// part, the in-place colour-scale helper, the rotation reading the axis through the pointer and (type, query, block) with
// 0xd4080's call to match): 452 [448/187], entry and scan retail's but for `test ebx, eax` (retail `test eax, ebx`);
// 0xd4080 493, so it stays a lead. Its pieces: without the live axis 549 (2229 B; 0xd4080 380), without the helper 561
// (0x3db00 lost), with neither 599 (0x3db00 lost); the live axis alone on main's body 610 (2132 B; 0x3db00 lost, 0xd4080
// 515). On the lead: both length scales taken before either is applied (retail holds the first in the lightmap argument's
// slot across the second call) 582 (2205 B; 0x3db00 lost), with the falloff named ahead of the last luminance as well
// (retail stores it in that slot before the call) 572 (2198 B; 0x3db00 lost) [497/171], that with `return true` closing
// the block 575 (2204 B) [390/173]; the length chained `record->length = length = magnitude3d(...)` ahead of the copies
// 465, after them 517 (2191 B); the length stored to the record and read back into the local (defined after the record's
// first read) 490 (2214 B) at either place: the length still takes the frame's low slot and the normalize's magnitude the
// record argument's home, the reverse of retail; the mask named ahead of the loop 533 (2192 B); the bias local right after
// the lightmap copy 568 (2176 B: it loads early as retail's, but the query then stays in EDX); the normal copied per
// component 461 (2193 B), through the existing vector3f_assign 457 (2191 B) [408/173]; the length from the cast query with
// the normal's pointer declared after the lightmap copy 452 (same code: the pointer folds into the query's EDI, retail
// copies it to ECX for the normal); direction0 as `0.0f - normal.i` per component (retail's form) 478 (2162 B) [348/182];
// one to four unused locals at the top 488, 487, 489, 489 (first difference +0x19; no count gives retail's j/k normalize
// sides). Body unchanged.
// M3 lane 7 r202 (fast with 0xd4080 378, 0x3db00 MATCH, 0x3dfe0 21; control 529, aligned 527, masked 281). New lever: the
// three colour scalings through an in-place `lighting_scale_color(color3f *, real)` on the plain scan loop (`for (i = 0; i <
// block->count; i++)` with the mask in the test), `bool result = false;` declared after the parameters pointer, `result =
// true` last and (type, query, block): record's direct uses drop, it is homed in EBP and stays a stack argument, and the
// entry is retail's instruction for instruction (`mov ebp, [record]; mov ebx, eax; mov edi, edx; mov edx, [ebx]; xor esi,
// esi; xor al, al`), 0x3db00 still MATCH: 565 at 2231 B (aligned 467, masked 177; 0xd4080 380). Without the helper the same
// body gives 585 (record arrives in ESI, block homed EDI, query EBX, parameters EBP); the declared order (type, block,
// query) or (block, query, type) on it 585 / 585 (the order sets the incoming registers only). On main's `0 < count` loop
// the retail-order rewrite 605 (result in CL, type on the stack, 0x3db00 lost), `return true` closing the block 592, the
// result declared after the count 603, no result variable 593, the found block nested in the count test 605, a walked entry
// pointer 610, a flags local 599. On the 565 form: the mask written first in the test 565 (same code); the normal's square
// as (j*j + k*k) + i*i 566 (aligned 455: retail's k, j, i x87 order); the bias local named right after the lightmap copy
// (where retail loads it into XMM2) 579 (frame 0x24, block ECX / query EAX; 0xd4080 455); the shared rotation reading its
// axis through the pointer 518 at 2191 B (aligned 422; 0xd4080 493 at 1830 B). Normalize spellings on main: j and k as `*=`
// or through n[] 529 / 529 (same code), through references 574. A 110-form grid of loop, result, copy, pin-order, helper
// (one or both functions), live-axis and parameter-order options: best 500 at 2170 B (plain loop, result variable,
// per-field copies with the bias at each use, retail pin order, helper, live axis; 0xd4080 493 / 479), then 505, 518; at
// 2189 B 526 and 532; without the live axis 554 at best. A second grid of 0xd4080's own options on the two best forms
// (direction2 in place, the square after the negate, three normalize orders, select stores): 0xd4080 445 to 496 (445 at
// its retail 1870 B). Every form under 521 raises 0xd4080 above 378, so none is kept; leads saved as
// build/r202/lead-0xd37f0-500.patch and build/r202/lead-0xd37f0-entry-565.patch. Body unchanged.
// M3 lane 16 r166 (fast with 0xd4080 378, 0x3db00 MATCH, 0x3dfe0 21 unless noted; control 529, aligned 521 by this
// round's counter). Retail ends the found block with its own epilogue (`mov al, 1` among the pops) and has one false
// tail (`xor al, al` at 0xd4071, the empty-block jump landing just past it with AL cleared at the top). On main's
// parameter order: two early `return false` (empty block, nothing selected) with `return true` last 579 (aligned 526);
// the found block ending in `return true` and `return false` after it 566 (aligned 510), without the count wrapper
// 580 (2162 B, aligned 503), with the entries table named once ahead of the scan 566 (aligned 496); that named table
// on main's result variable 565 (aligned 514); the scan as a counted-down `do` over a walked entry 581 (2161 B,
// 0xd4080 380). Body unchanged.
// primary shared negate 569, secondary shared negate and copy 591, ambient shared negate and copy 552,
// primary shared negate and secondary shared negate and copy 549, primary shared negate and ambient
// shared negate and copy 606, secondary shared negate and copy and ambient shared negate and copy 622,
// primary shared negate and secondary shared negate and copy and ambient shared negate and copy 613, all
// shared negates with separate rotation input 634.
// NOT kept: All eight forms shorten away from the retail extent and raise the score.
// The 0x2c frame exceeds 0x28. The selection byte still spills and the block and query arrive in exchanged registers.
// M3 lane 2 r129 (h2m fast with 0xd4080, 0x117c80, 0x13b390, 0x3db00, 0x3dfe0; control 529, 0xd4080 378, 0x3db00 MATCH;
// this build already returns `ret 0xc`): the input normal pointer and the normal copy moved ahead of the count test 532
// (2189 B; the block then arrives in EAX and the query in EDX as retail, 0xd4080 380, 0x3db00 still MATCH, but the copy
// runs in the entry block); that with `if (parameters) { ... return true; } return false;` 567 (frame 0x28 as retail,
// 2190 B); the mask written into the loop test (no named mask) 575 (2172 B; the mask still takes EDI); that with the
// constant returns 569 (frame 0x28, block EDX and query EAX again); the normal copy placed between the loop and the found
// test 565 (2193 B; block EDX, query EAX). Reading: the query's convention follows a read of it in the entry block; the
// mask takes EDI ahead of the query in every form where the copy stays in the found block.
// Default-false with late success and primary/reflected/ambient/all curve scopes 573/573/573/573.
// Constant exits with those scopes 566/566/563/563, frame 0x28.
// NOT kept: the default forms lose the matched caller; constant exits recover the frame but raise the score.
// M3 lane 8 r217 (h2m fast with 0xd4080, 0x3db00, 0x3dfe0, 0xd1e10; controls 529 / 378; letters as in 0xd4080's note). New
// pair: a file-local in-place colour scale helper (each channel `scale * channel`) for the six scalings of both functions,
// together with lighting_rotate reading its axis through a `vector3f const *` from g_4687b0, keeps record on the stack and
// 0x3db00 MATCH (the live axis alone loses it): on main's bodies 606 (2137 B) with 0xd4080 at 316 (its N D0 IP ES SS). On the
// pair, 104 combinations of this body: best natural rows 510 ((type, query, block), the scan without its guard block, the
// lightmap copied whole with a bias local, normalize3d), 511, 513 (`count > 0` kept, the normal and the lightmap as aggregate
// copies, the bias read from the record, normalize3d; check.py --fast agrees); with order moves 491 to 496. All need 0xd4080's
// moved square (ES): without it 0xd4080 reads 427 to 486 in all 16 subsets of N/D0/IP/SS, so 513 / 316 is a lead only
// (build/r217/lead-d37f0-d4080-316.patch in the m3-lane8 worktree). Body unchanged.
// M3 lane 16 r174 (h2m fast with 0xd4080 378, 0x3db00 MATCH, 0x3dfe0, 0xd1e10, 0x117c80, 0x13b390; control 529, aligned
// 521): the found test through a `bool const &` to the result 530 (same code); a `const &` second name for the selected
// block in the found block 530 (same code); the length ahead of the normal copy with the lightmap copied whole and biased
// in place 537 (2199 B, aligned 550); the entry flags read once into a local in the scan 530 (same code); the result
// started false at the top and set true at the start of the found block 547 (0x3db00 lost, 0xd4080 508). Body unchanged.
// M3 lane 12 r173 (h2m fast with 0xd4080 378, 0x3db00 MATCH, 0x3dfe0 21, all unchanged; control 529). Retail's found
// block copies the lightmap colour whole into the adjusted colour and adds the bias in place, and returns constants
// (`mov al, 1` / `xor al, al`, the entry's `xor al, al` serving the empty-block exit). The adjusted colour as
// `= *lightmap` then three `+= bias` 538 (2199 B); constant returns (`if (parameters) { ... return true; } return
// false;`) 566 (frame 0x28 as retail, first difference +0xc: the block and query registers stay exchanged); both 587
// (2213 B); the scan without its `count > 0` guard 579 (2172 B), with the constant returns 570 (2164 B), with both
// forms 575 (2198 B). Retail's caller sets the block in EAX first, then EDX = query, ECX = type: the declared order
// (block, type, query) is the one its setup implies, so the exchange is the body's. Body unchanged.
// Shared flag predicate on the default bit, category mask, or both 577/529/577;
// default bit compared with its set value 529. One flag word with both predicates
// 530, separately named decisions 530, reject before selection 530, conditional
// category/fallback 564. NOT kept: the result spill, 0x2c frame, and exchanged
// block/query registers persist.
// M3 lane 7 r216 (H2M_FAST with 0xd4080, 0x3db00 and 0x3dfe0; control 529, 0xd4080 378, 0x3db00 MATCH, 0x3dfe0 21): lane 2
// r129's input pointer and normal copy ahead of the count test re-measured 532 (0xd4080 380); on it the adjusted colour
// copied whole from the lightmap with the bias added in place 553 (2205 B), the bias read once into a named real 562
// (2193 B; 0xd4080 504, 0x3db00 lost), the whole lightmap copy at the top of the found block with the bias added after
// the normalize 558 (2197 B; 0x3db00 lost); that last form on main's entry 552 (2191 B; 0x3db00 lost); on main, the scan
// through a per-iteration entry pointer local 530, the mask typed `long` 529 (same code). Retail's loop keeps the mask
// in EAX and the flags in EBX (the block's home), ours the mask in EDI: the query then takes EBX here and EDI in
// retail, which is the block/query exchange at the entry. Body unchanged.
// M3 lane 11 r153 (H2M_FAST with 0xd4080 378, 0x3db00 MATCH and 0x3dfe0 21, all unchanged; control 529): the mask as `long`
// 529 (same code); a named entry pointer in the scan (both flag tests and the selection) 530; `return parameters != NULL;`
// with no result local re-measured 570; the count guard as `0 < count` 568 (the operand order alone moves the
// allocation); the scan bound read from the block at each pass 529 (same code). Body unchanged.
// M3 lane 4 r252 (H2M_FAST with 0xd4080 378, 0x3db00 MATCH, 0x3dfe0 21, all unchanged; control 529). Reading: both
// builds give one local the dead `record` argument slot ([esp+0x40] after the pushes): ours the spilled result byte,
// retail the length, so the extra frame dword is the length's own cell. On constant returns (566, frame 0x28): the
// length stored to the record and read back from it 560 (2193 B); `if (count <= 0) return false;` 561; a per-entry
// pointer in the scan 563; the mask written inside the test 569 (2172 B); the mask inside the test on the plain
// result 575 (2172 B). Body unchanged.
// M3 lane 14 r146 (H2M_FAST with 0xd4080 378, 0x3db00 MATCH and 0x3dfe0 21 unless named; control 529, aligned 527, masked
// 281). Reading: VC packs locals into dead argument homes; ours puts the spilled result byte in record's argument slot
// (`mov [esp + 0x40], al`) where retail, returning constants, keeps the length there (`fst [esp + 0x3c]`). Forms: the
// normal as `= *input_normal` 578 (2172 B; 0x3db00 8, 0xd4080 508); constant returns with no result local 566 (frame
// 0x28, first +0xc: the block and query still arrive exchanged); the mask computed ahead of the count read 569; both
// 570 (2172 B); `result = false` at the top and `result = true` closing the found block 590 (2157 B; 0x3db00 8, 0xd4080
// 508).
// M3 lane 15 r135 (the coordinator's rotation-family screen, h2m fast): both lighting_rotate calls (this function's and 0xd4080's) through include/axis_rotation.h's helper, sine and
// cosine of a named angle, 605 (2136 B; 0xd4080 470). Restored.
// M3 lane 2 r143 (h2m fast with 0xd4080 378 and 0x3db00 MATCH unless noted; control 529): the colour2 blend reading
// the `primary` local instead of the record's colour1 566 (2176 B); `real length = record->length = magnitude3d(...)` 562;
// the selection scan through an entry pointer stepped with the index 568 (2175 B); the primary blend with `if (parameters)
// { ... return true; } return false;` 571 (2176 B); direction2 rotated from a negated copy straight into the record 580
// (2172 B; 0x3db00 lost, 8; 0xd4080 508). Body unchanged.
// M3 lane 11 r162 (H2M_FAST with 0xd4080 378, 0x3db00 MATCH and 0x3dfe0 21 unless named; control 529): the scan as a pointer
// stepped with a down-counter (`for (long remaining = count; remaining > 0; --remaining, ++entry)`) 579 (2171 B); the length
// through magnitude3d ahead of the normal copy 528 (one point); the first luminance as `(...) * 2.0f` 529 (same code); `bool
// result = false;` with `result = true;` opening the found block 573 (2172 B); the square from `record->length` read back
// at both operands 586 (2166 B; 0x3db00 lost, 8; 0xd4080 508). Body unchanged.
// M3 lane 2 r146 (h2m fast with 0xd4080, 0x3db00, 0x3dfe0, 0xd1e10, 0x117c80, 0x13b390; control 529, 0xd4080 378, 0x3db00
// MATCH; a = aligned rows, control 365; body unchanged). LEAD 182 at retail's 2189 B and 0x28 frame (a 99, 40 with
// registers masked) with 0xd4080 at 295 (1870 B), 0x3db00 still MATCH; fast, check.py --fast and the plain check over the
// file agree; build/r146/lead-d37f0-182-d4080-295.patch in the m3-lane2 worktree. Not kept: it rests on statements and
// declarations placed in retail's order (kept only with a byte match), and no part of it stands without them (see the end
// of this entry). The lead is retail's order read statement by statement: the scan as one loop over `block->count` with
// the mask in its test; `bool result = false;` with `result = true;` closing the found block; the lightmap copied whole
// and the bias read once ahead of the length store (retail loads through the lightmap and parameters pointers before it
// stores through the record), the normal copied whole; the existing normalize3d at both normalizes (the x87 length with
// all three components loaded first); the square right after the direction1 negate and the lightmap pin ahead of the
// base pin; direction0 through the existing vector3f_negate_ab (retail stores the three differences from the stack copy;
// a copy negated in place stores through a formed address, per-field statements forward the value and fold the pin);
// the first luminance pinned in a statement of its own; both length curves taken before either colour is scaled (retail
// calls the second curve before it stores colour1, the first result waiting in a stack cell); the three scales through a
// by-address colour-scale helper shared with 0xd4080 (retail scales colour1 through the address formed for its aggregate
// copy); scale0 started from the falloff term ahead of the last luminance and multiplied in after the curve call; the
// shared rotate reading its axis through the pointer global. Steps: constant returns 566 (re-measure); `bool result =
// false;` with `result = true;` closing the found block 573 (0x3db00 lost: the allocator then ranks the record above the
// parameters, 208 against 201, the record takes ESI and becomes a register argument), opening it 547 (0x3db00 lost);
// lane 5 r182's lead with lane 8 r217's 0xd4080 lead 452 (a 284; 0xd4080 331), on main's parameter order 456 (0xd4080
// 316); with direction0 through vector3f_negate_ab in both functions and normalize3d for direction0 405 (a 194; 0xd4080
// 308); the found block opening lightmap copy, normal copy, bias, length 451 (2172 B, a 145; ten orders 405 to 542); with
// both curves ahead of both scales, a named falloff and normalize3d for the first normalize 189; the first luminance pinned
// in its own statement 182; the falloff as one expression (the call first, the falloff first, the luminance inline) 243
// each (2195 B: a single expression evaluates the call first); the falloff as scale0's first value 182 (the lead). On
// the lead: (type, query, block) or (query, type, block) 178 (first +0x19, but 0xd4080 323 / 325); a two-return curve
// helper 182 (scale1's store as retail, the first product of each colour scale flips); one limited variable for both
// lightmap pins 199; the blend's product written lightmap first 372 at 2192 B (a 89: the second lightmap pin then matches
// retail row for row, the base pin's three registers are permuted), with the two addends exchanged or the complement
// written first 372 (same code), base first with the same exchanges 182 (same code), `* square * 2.0f` flat 312, `2.0f *`
// leading 372, `lightmap * (base * square)` 371, `(square * 2.0f)` grouped 311, a named `1.0f - square` 222; on the
// lightmap-first blend: base declared first 372, one limited variable 403, the two-return helper 375, the scale helper
// as `scale * channel` 372, result declared first 374, a named pinned luminance 372, a named falloff 372. Drop-one on the
// lead (the part put back to main's form): the falloff statement 243; constant returns 551; `result = parameters != NULL`
// 562; the count and mask locals with the outer test 560, without the test 550; the square after the pins 486; the base
// pin first 461, both 437; each scale after its own curve 278; the length ahead of the copies 527; without the scale
// helper 561 (0x3db00 lost); without the live axis 549. Left on the lead: the block and query arrive in each other's
// registers (EDX/EAX for retail's EAX/EDX) and the scan tests `test ebx, eax`; one store of the normal copy lands a row
// late; the first normalize sums its squares (i, k, j) for retail's (k, j, i); the second lightmap pin keeps its results
// in registers where retail stores green and blue in the first pin's cells and pins red in place; the rotation's product
// and cross operand orders; scale1 is stored ahead of the curve's remap where retail stores it at each of the curve's
// exits. Without any reordered statement or moved declaration: existing helpers, live axis, scale helper, single-exit
// result and aggregate copies in both functions 397 but 0xd4080 432 (all 48 combinations of 0xd4080's own forms without
// its early square 426 to 497); with 0xd4080 and the shared rotate left alone 560 to 622 with 0x3db00 lost (nine forms).
// Frame packing by local names: normal first 529; biased lightmap last 529; primary clamp by lightmap 529; bounded
// base first 529; bounded lightmap before base 529; saved magnitude last 529; normal/lightmap/primary names in
// frame order 529; reflected pair before normal 529. The selection byte still takes the incoming output slot,
// leaving the 0x2c frame.
// Round 469: selected entry reference (read-only or mutable) 530/530, scan-entry reference 530,
// scan and selected entry references 529/529, one flag word from the scan reference 529,
// also with the two selected entry references 530/530. Frame and selection spill persist. Restored.
// Existing in-place vector scaler for primary/secondary/both/ambient/primary and ambient/
// secondary and ambient/all colors 534/529/524/529/534/529/524; all with constant returns 565.
// NOT kept: 524 gains five and grows two bytes. Constant returns recover the frame only.
// M3 lane 8 r237 (h2m fast with 0xd4080 378 and 0x3db00 MATCH throughout; control 529). Frame packer reading: the result
// byte (two references) takes record's dead argument home first, so the length gets a cell of its own (the extra frame
// word); retail keeps the result in AL with constant exits and homes the length in record's slot. Retail also computes
// scale0's falloff (1 - (0.1 length + 0.6)) ahead of the second luminance and keeps it in lightmap's dead slot. Forms: the
// falloff as scale0's first factor with the second luminance written as the call's argument 529, the falloff first with
// the luminance statement kept 529, the luminance as the argument with the falloff second 529 (identical code each: the
// order is the scheduler's); the square right after direction1's negate with the lightmap pin ahead of the base pin 547;
// the lightmap pin ahead of the base pin alone 560 (2193 B). Body unchanged.
// M3 lane 16 r190 (fast screen with 0xd4080 378 and 0x3db00 MATCH unless said; control 529; body unchanged). Allocator
// reading of the entry: the query is ranked last of the integer values (live from the entry across the scan with no
// reference there, its sum goes negative) and the block late with only EDX and EBX free (the count took EAX first), so
// the block arrives in EDX and the query in EAX; retail's entry zeroes the result in AL first, so its block cannot stay
// in EAX and moves to EBX. A forced-ranking search over 24 single decisions: best 523 (the third flag-header value in
// EBX), none flips the entry. Forms: the query's normal pointer declared at the top of the body 529 (same code); that
// with constant exits (`if (!parameters) return false; ... return true;`) 568 (2168 B, frame 0x28, entry exact to
// +0xc, block/query still swapped), with the count declared ahead of the parameters pointer as well 568 (same code);
// the constant exits with the count first, pointer in place, 568 (same code); the pointer at the top with `bool result
// = false;` first and `result = true;` last 573 (0x3db00 lost, 8; 0xd4080 508). The pair with 0xd4080 stays the blocker.
// The selected-result byte and the exchanged block/query carriers still differ.
// Shared curve range mapping for output luminance/primary/secondary/ambient
// 526/533/529/539, both length curves 533, both luminance curves 542,
// all four 546, and all four with constant success/failure returns 587.
// NOT kept: the output luminance gains three points; the others tie or regress.
// M3 lane 16 r191 (h2m fast with 0xd4080 378 and 0x3db00 MATCH unless noted; control 529, aligned 527, masked 281): the
// count read ahead of the selection pointer's declaration 529 (same code); the type mask computed at the top of the body
// 569; a pointer to the scanned entry for the two flag tests and the selection 530; no result local (the found block
// under `if (parameters != NULL)`, `return parameters != NULL;`) 570 (first +0x9); the normal copied as one aggregate
// 578 (2172 B, 0x3db00 8, 0xd4080 508). Body unchanged; the pair with 0xd4080 stays the blocker.
// M3 lane 4 r264 (h2m fast with 0xd4080 378 and 0x3db00 MATCH each run; control 529; body unchanged). Retail's exits
// are constants: AL cleared at the entry (the empty-block test jumps straight to the epilogue), `xor al, al` for no
// entry and `mov al, 1` after the colours. On the constant-exit form (re-measured 568 at 2168 B; with the count read
// ahead of the pointer 568, same code): the scan through an entry pointer 574 (2163 B); the block's count read at each
// use 568 (same code); `if (count <= 0) return false;` ahead of the scan 568 (2189 B, but a separate early epilogue);
// the body in the found arm with `return true;` and one `return false;` at the end 566 (2189 B, frame 0x28, entry to
// +0xc; block and query still arrive swapped), with the count read at each use 566 (same code).
// M3 lane 6 r251 (h2m fast with 0xd4080 378, 0x3db00 MATCH and 0x3dfe0 21 unless named; control 529): the found block
// nested in the count test (retail's exit layout: false hoisted ahead of the count test, a fresh false for no entry)
// with `bool result = false;` first and `result = true;` closing it 573 (0x3db00 lost, 8; 0xd4080 508); nested with
// constant returns 566 (first +0xc); nested with `if (parameters == NULL) return false;` after the scan 561 (+0x9, its
// own epilogue); the last two with the guard `0 < count` 572 / 572 (2174 B); the last two with (type, query, block)
// and 0xd4080's call 561 / 566 (0xd4080 455). Body unchanged.
// M3 lane GA r25 (34 fast trials with 0xd4080/0x3db00/0x3dfe0/0xd1e10/0x117c80/0x13b390; control 529, 0xd4080 378,
// 0x3db00 MATCH, 0x3dfe0 21; body unchanged): on main's 529 base, cross3f_staged in lighting_rotate 530, projection
// before cross3f_staged 561 (0xd4080 488), two-return lighting_function 529, pinned_real in lighting_pin_color 599
// (0x3db00 lost) and on direction0.k/luminance 538, vector3f_negate_ab+normalize3d for direction0 581 (0x3db00 lost),
// existing vector3f_scale for the three color scales 524 (2191 B, -5 under keep bar). On lane 2 r146's retail-order
// lead (re-measured 182 / 0xd4080 295 at 2189/1870 B, 0x3db00 MATCH): adding (type, query, block) + two-return
// lighting_function + projection ahead of cross3f_staged pushes the pair to 171 at 2189 B (+0x19, mk 60; lines 4-53
// minus 1 insn, 72-159, 320-569 verbatim) with 0xd4080 239 at 1870 B and 0x3db00 MATCH (held as a match-only lead;
// with inline k/j/i rotation + lightmap-first blend 282 at +0x2b, al 87, mk 58, 0xd4080 289; ordered first normalize
// + d0 scale order 481, mk 59).
// M3 lane 12 r197 (fast screen with 0xd4080, 0x3db00, 0x3dfe0 and 0xd1e10; control 529, 0xd4080 378, 0x3db00 and 0xd1e10
// MATCH, 0x3dfe0 21; body unchanged). Retail's call in 0xd4080 sets the block (EAX, at the tag lookup), then the query
// (EDX), then the type (ECX); the all-stack first pass of this body loads the block and later the query into EAX, the
// count into EDX and the type into ECX. Forms: constant exits 568 (2168 B, first +0xc); with (type, query, block) 568 (same
// code; 0xd4080 455); with the scan bounded by `block->count` and no count local 568 (same code); `bool result = false;`
// with `result = true;` closing the found block 590 (2157 B; 0x3db00 lost, 8; 0x3dfe0 35; 0xd4080 508); that with
// (type, query, block) 590 (0xd4080 495).
// M3 lane 2 r162 (fast screen with 0xd4080, 0x3db00, 0x3dfe0, 0xd1e10, 0x117c80, 0x13b390; control 529, 0xd4080 378,
// 0x3db00 MATCH throughout): the scan as one loop over `block->count` with the mask in its test, on main's result form,
// 581 (2167 B; a re-measure of the 582 form); the entry's flags word named once for both tests 530; the mask written
// into the loop test with the count local and the outer test kept 575 (2172 B); the normal pointer taken as the query's
// first member's address 529 (same code); the blend's `1.0f - square` named once for the three channels 533. Body unchanged.
// M3 lane GA r35 (50 fast trials with 0xd4080/0x3db00/0x3dfe0/0xd1e10/0x117c80/0x13b390; control 529, 0xd4080 378,
// 0x3db00 MATCH, 0x3dfe0 21; body unchanged): on HEAD, ordered first normalize as `(j*j + k*k) + i*i` 529 and `(mask &
// flags)` 529 (same code). On the retail-order lead: `normalize3d_jki` (`(j*j + k*k) + i*i` with `vector3f_scale`) matches
// the normal copy stores and first normalize verbatim (186 consecutive insns lines 2-187 minus 1 `test` operand swap);
// `if (block->count > 0)` wrapping `dword mask = 1 << (type + 1);` + `(mask & flags)` recovers retail's `test eax, ebx`
// (al 78, mk 55) but adds a second count test (2198 B, 555), while `mask` inside the `for` loop folds back to `test ebx,
// eax` (2189 B). With `normalize3d_jki`, lightmap-first blend, `two-return` lighting_function, `0xd4080` default-false
// mobile flag and `lighting_rotate` using `(axis->i * input->i + input->j * axis->j) + axis->k * input->k` ahead of
// sin/cos and `cosine * input->k`, the match-only lead reaches 145 at 2189 B (al 91, +0x19; lines 2-187 minus 1 insn and
// 316-567 minus 3 short swaps verbatim) with 0xd4080 at 180 (1870 B) and 0x3db00 MATCH (held as a patch; with
// cross_after_proj 276 al 83 / 0xd4080 204; with dot3f_kji helper 268 / 0xd4080 197; with blended struct 518, in-place
// base multiply 512, early inv_square 526, post-pin inv_square LHS 238, mix helper 280, x84d9e8 304). Remaining pockets
// on the 145 lead: single-test `test eax, ebx`, the 4-reg cyclic shift of limited_base and `1-square` (`xmm3/1/0/2` vs
// `xmm1/3/2/0`), and lighting_rotate's dot/cross schedule.
// M3 lane 3 r322 (fast screen with 0xd4080 378, 0x3db00 MATCH, 0x3dfe0 21, 0xd1e10 MATCH, all unchanged; control 529;
// body unchanged): on main, the blend's product written lightmap first 553 (2195 B); the first luminance summed red
// first 529, the second luminance red first 529, the value pin through the file's pinned_real 529, the bias added
// ahead of the lightmap channels 529 (the same code each).
// M3 lane 4 r275 (fast screen with 0xd4080 378, 0x3db00, 0xd1e10, 0x117c80 and 0x13b390 MATCH, 0x3dfe0 21; control 529;
// body unchanged): the scan's two flag tests exchanged (low bit first) 530; one test against `mask | 1` 570; the low
// bit folded into the mask's declaration 570; the mask as a signed long 529, the mask written first in each test 529,
// both tests written `!= 0` 529 (the same code each).
// M3 lane 16 r206 (fast screen with 0xd4080 378 and 0x3db00 MATCH on main; body unchanged). All on lane GA r35's
// retail-order lead, re-measured 145 at 2189 B with 0xd4080 180 and 0x3db00 MATCH. The scan's flags word named after
// or ahead of the mask 157 / 157, no mask local 158, a scan entry pointer 145 (same code): `test ebx, eax` stays. A
// forced-ranking search over 54 single decisions: best 133 (the result's register), 142 for the blend block (the green
// base ranked one lower); no single decision turns the blend's four registers (the base red, green and blue rank 204,
// 207 and 210 by how long each waits for the block, the complement 204, where retail's registers need the complement
// first and red ahead of blue and green), so the lead still needs several at once. Symbol-count diagnostic (unused
// locals at the top, removed): uninitialised 1 to 8 give the same code; initialised to zero 157, 167, 159, 156, 161,
// 161, 159, 155, and with 3 or 4 the scan test is retail's `test eax, ebx` (first difference +0x2b) while the lead's
// hand-ordered products turn the other way, so the lead's operand orders fit one symbol count and retail's another.
// The lead with the rotation through the existing dot3f and cross3f on the live axis and normalize3d for the first
// normalize 374 (0xd4080 290), with 1 to 7 initialised unused locals 374, 373, 373, 374, 375, 377, 374.
// M3 lane 15 r166 (fast screen with 0xd4080 378, 0x3db00 MATCH, 0x3dfe0 21, 0xd1e10, 0x117c80 and 0x13b390 MATCH on
// main; control 529, aligned 365 / 335 with stack offsets masked / 176 with registers masked too; body unchanged).
// Lane GA r35's lead rebuilt on today's tree: 145 at 2189 B, aligned 63/63/47, 0xd4080 180, 0x3db00 MATCH; every row
// left on it is an operand order or the register it decides (the scan test, the blend's four registers, the rotation's
// dot and cross products, the three colour scalings' `field * scale` sides). Two-phase diagnostic on the lead (0 to
// 7 unused initialised locals at the top by 0 to 3 redundant parenthesis pairs on the first channel sum, 32 builds):
// no cell below 145 (zero pairs 145, 157, 167, 159, 156, 161, 161, 159; one pair 351 to 360; two 233 to 365; three
// 228 to 280), best aligned 52 at one local and one pair. The same grid with the rotation written naturally in the
// CC0 Halo CE helper's structure (the existing dot3f on the live axis, the three cross components named, each row
// `cosine * input + projection * axis - sine * cross`): 145 at no locals and two pairs (aligned 61/61/43, 0xd4080
// 196), 232 with none, 155 at one local and two pairs, best aligned 48 at one local and three pairs; so the
// hand-ordered products of the lead are one expression-count phase away from the natural helper, and the pockets
// (scan, blend, rotation, scalings) do not share one phase. Clean subsets on main's body (accepted forms only: the
// parameters as (type, query, block) with the call updated, the plain scan loop with `result` started false and set
// last): the mask declared ahead of the loop 585 (2160 B, 0x3db00 8, 0xd4080 503), inside it or written into the
// test 589 / 589 (0x3db00 8); the mask ahead with the existing normalize3d at both normalizes 575 (2171 B, 0x3db00
// MATCH, 0xd4080 379), with the normal as an aggregate copy 583 (0x3db00 8), with the rotation through the axis
// pointer, the existing cross3f and dot3f 589 (0x3db00 8), through dot3f on the axis copy 586, with direction0
// through vector3f_negate_ab 604 (2133 B). With the three colour scalings through an in-place helper (which keeps
// 0x3db00 matched in every form): the helper alone 524 (2191 B), with the parameter order alone 524 (0xd4080 455);
// with the mask ahead of the loop 574 (0xd4080 380), inside it 554 (aligned 332/307/167), with normalize3d 557, with
// the aggregate normal and the pointer rotation 531 (aligned 280/262/130, 0xd4080 498), with vector3f_negate_ab 592
// (aligned 256/217/121, 0xd4080 500): the aligned counts fall with every natural form while the positional score
// and 0xd4080 rise, so nothing here is kept.
// M3 lane 13 r178 (fast screen with 0xd4080 378, 0x3db00 and 0xd1e10 MATCH, 0x3dfe0 21 on main; control 529; body
// unchanged). Existing shared helpers on main's parameter order, one at a time: the first normalize through
// normalize3d 540 (2174 B); both normalizes through it 544 (2174 B); the normal as an aggregate copy of the query's
// vector 578 (2172 B; 0x3db00 8, 0x3dfe0 35, 0xd4080 508); that copy with normalize3d for the first normalize 550
// (2189 B; the same three callers move); the length taken from normalize3d's result with no separate magnitude call
// 579 (2149 B; 0xd4080 457); direction0 written by vector3f_negate_ab from the normal 552 (2156 B; 0x3db00 8,
// 0x3dfe0 35, 0xd4080 508). The aggregate copy and the negate helper change this function's argument registers
// (they cost matched 0x3db00), so they belong with the held retail-order lead and not with main's order.
// M3 lane 6 r269 (reduced-image screens with 0xd4080 378 and 0x3db00 MATCH unless noted; control 529; body unchanged): the selected
// entry as a const pointer 529 and the adjusted colour brace-initialised from the biased lightmap 529 (same code each);
// direction2 through the shared vector3f_negate_ab from direction1 591 (2150 B, 0x3db00 8, 0xd4080 508); the three
// in-place negates through vector3f_negate_ab(v, v) in place of the file's forceinline twin 574 (2169 B); the block's
// count read at each use with no count local 567 (2176 B); the first luminance pinned in its own statement 529.
// M3 lane 2 r178 (reduced-image screens with 0xd4080 378, 0x3db00 MATCH and 0x3dfe0 21; control 529; body unchanged). The parameters as
// (type, query, block) alone, the call updated, 529 (same code: the entry registers follow the body, 0xd4080 455). Lane 7
// r202's entry lead rebuilt 565 (2231 B, first +0x19, 0xd4080 380); without its in-place colour-scale helper 585 (0x3db00
// 8, 0xd4080 504); with a `color3f *` pointer per scaled colour in place of the helper 573 (2237 B, first +0x19, 0x3db00
// MATCH, 0xd4080 380: the pointers keep the record homed as the helper does); that with the bias read first in the block
// 587 (the entry flips back, 0xd4080 455). Left on the entry lead: the scan test's operands, the early bias load, the
// length's home in the record argument's slot and the normalize's k, j, i squares.
// M3 lane 2 r180 (reduced-image screens with 0xd4080 378, 0x3db00 MATCH and 0x3dfe0 21 unless noted; control 529; body
// unchanged). Lane 2 r146's retail-order lead re-applied 182 (0xd4080 295, 0x3db00 MATCH). On it: (type, query, block)
// with 0xd4080's call updated 178 (+0x19; 0xd4080 310); that with the bias read at each use 513; with the normal copied
// ahead of the lightmap 187; with colour1 pinned straight into the record 618 (0x3db00 8, 0xd4080 481). On main: the
// bias read once into a local 559 (0x3db00 8, 0xd4080 508).
// M3 lane GA r58 (26 untried fast trials with 0xd4080, 0x3db00 MATCH, 0x3dfe0 21, 0xd1e10 MATCH; body unchanged at 529).
// On main: passing 0xd4080's unread flag as a 7th parameter (dropping flag_reference) 530 (0xd4080 446). On the GA r35
// 145 lead (rebuilt 145, 2189 B, al=91, mk=80, 0xd4080 180): inline shift `(1 << (type + 1)) & flags` dropping the mask
// local 158 (2189 B, al=86, mk=61, matching lines 318-541 including second normalize and scale2 verbatim); separate fade
// local on it returns to 145 (confirming the single-symbol parity toggle), on 145 gives 157 (mk=70); 7th flag param on
// 145 gives 157 (mk=70, 0xd4080 244); `long count = block->count; if (count > 0)` with mask 548 (2196 B, al=78, mk=53:
// recovers `test eax, ebx` and scale0 but emits a second `test edx, edx; jle`); `mask` ahead of `for` 557 (2194 B, +0xf);
// `do/while` with count guard 749 (1993 B); inline-scale0, count-local inline-shift, and `scale * color` helper 145 each;
// named `inv_square` or `base * lightmap` / `color1`-first blends 361-369; rotate_direction 230, rotate_vector_170d70 235,
// function_x84d9e8 353, kji dot variants 362 (`k + (j + i)` 158).
// M3 lane 2 r184 (H2M_FAST with 0xd4080 378, 0x3db00 MATCH and 0x3dfe0 21, all unchanged; control 529). Reading from the
// allocator's ranking: `count` ranks 54 (four references, three of them in the nine-candidate entry block) and `mask`
// 23, so the count takes EAX first and the mask falls to EDI; the block (21) then takes EDX and the query (-9, live but
// unread across eight blocks) the last free EBX. Retail's registers (mask EAX, count EDX, block EBX, query EDI) need
// the mask ranked first. Forms: the mask computed at the top ahead of the count 569; `long i` declared outside the scan
// 529; the mask `dword const` 529; the guard written `count >= 1` 528; the selected pointer `s_lighting_parameters
// const *` 529 (same code each but the first and the guard). Re-measured: the entries array in a pointer local 565, the
// count declared ahead of the parameters pointer 529. Body unchanged.
// M3 lane 12 r223 (fast screen with 0xd4080 378, 0x3db00 MATCH, 0x3dfe0 21, 0xd1e10, 0x117c80 and 0x13b390 MATCH, all
// unchanged unless named; control 529, aligned 327, masked 174). Retail keeps the length in record's dead argument slot
// where this body spills the result byte; a local takes that slot only when it is first defined after the parameter's
// first read: `real length; record->length = length = magnitude3d(input_normal);` 529 (same code); `real length =
// record->length = magnitude3d(input_normal);` 562. The three colour scalings through the existing vector3f_scale
// (another file scales a colour that way) 524 (2191 B, aligned 315, masked 166: five points, under the bar), with the
// first chained form 524, with the second 558; the same helper at 0xd4080's three scalings too 524 (0xd4080 479), at
// 0xd4080's alone 529 (0xd4080 479); with normalize3d for direction0 / the normal / both 532 / 537 / 536. Body unchanged.
// M3 lane 16 r229 (fast screen with 0xd4080 378, 0x3db00 MATCH, 0x3dfe0 21 unless named; control 529, aligned 365,
// register-blind 218). Lane GA r35's retail-order lead re-measured 145 (aligned 63, 0xd4080 180, 0x3db00 MATCH). On
// main: the adjusted colour copied whole from the lightmap with the bias added at once, at the top of the found block,
// 565 (2210 B); the length from the local normal copy (`magnitude3d(&normal)`) 508 (aligned 377: the magnitude inlines
// as SSE code, not retail's x87 sum; 0xd4080 457); a `vector3f *` local for record's direction0 through its negate, pin
// and normalize 515 (2161 B, aligned 368); every found-block local declared at the block's top and assigned in place
// 529; the nine colour scalings written `scale * channel` 529 (the same code each). Body unchanged.
// M3 lane 13 r193 (reduced-image screens with 0xd4080, 0x3db00 and 0x3dfe0; control 529; 52 new builds, all on lane GA
// r35's held retail-order lead, rebuilt 145 at 2189 B, aligned 63, 0xd4080 180). The lead's remaining rows by pocket:
// scan test 1, blend 41, rotation 30, second normalize 3, colour scalings 16. Phase map (diagnostic, 32 builds): the
// rotation written naturally (dot3f on the axis pointer, the cross as three named fields, rows `cosine * input +
// projection * axis - sine * cross`) with 0-7 unused initialised locals x 0-3 redundant parenthesis pairs on the first
// channel sum 164-368 (best 164 at 6 locals and 2 pairs): the scan test is 1 row in every cell, the blend 45-46 rows in
// every cell (register colouring, no phase), the rotation 44-86 rows (never retail's in that spelling), the second
// normalize 0 rows at 2 or 3 pairs, the scalings 4-6 rows at 3 pairs and 13-37 elsewhere. Node shifts on the lead
// itself: 1-3 pairs around the pinned k (a conditional) 145 each (same code: a conditional in parentheses is no node);
// 1, 2, 3 pairs around the first luminance 145 (same code) / 167 / 184; 1 pair around the rotation's angle product 361
// (aligned 54: scalings 16 -> 5 rows, the colour-0 scaling then retail's, rotation 28), 2 and 3 pairs 236 / 238; the
// rotation in main's sum order on the axis pointer with the existing cross3f, the dot named ahead of the sine, with 0-3
// pairs ahead of it 233 / 280 / 164 / 360 (rotation 60-71 rows; with the dot inside the projection the same code each);
// the natural rotation with 1-3 pairs ahead of it 245 / 166 / 354. Reading: the lead's pockets sit on different node
// phases: one more float node ahead of the rotation gives retail's colour scalings (all but one `scale * field` side)
// while the lead's hand-ordered rotation products need the phase they were fitted to; no natural rotation spelling
// comes within 40 rows in any phase; the blend's four registers depend on neither. Nothing under 145, nothing kept.
// Body unchanged.
// M3 lane 12 r228 (reduced-image screens with 0xd4080 378, 0x3db00 and 0xd1e10 MATCH, 0x3dfe0 21, all unchanged; control
// 529, aligned 527 of 566; body unchanged). New forms on main's body: the scan's rejection as a `continue` 529; the
// scan's selection as one conditional assignment 529; the falloff's product written `length * 0.1f` 529; the blend's
// complement written first in each channel 529 (the same code each); the blend computed into a local colour and
// copied to the record 580 (2208 B, aligned 538). Re-measured: constant exits (`return true;` closing the found
// block, `return false;` last) 566 (frame 0x28, first +0xc, aligned 515); that with the scan as one loop over
// `block->count` and the mask in its test 580 (2161 B, aligned 505). Reading of the exits: retail clears AL in the
// entry block for the empty-block path and clears it again for the no-entry path, which is one false result whose
// range is cut by the mask in EAX, not two constant returns (both of ours jump to one cleared block); that is the
// held retail-order lead's form, which needs the record kept a stack argument to keep 0x3db00. Nothing kept.
// M3 lane GA r65 (21 untried fast trials across 2 batches with 0xd4080, 0x3db00, 0x3dfe0, 0xd1e10, 0x117c80, 0x13b390;
// control 529 at 2189/2189 B, +0x2, 0xd4080 378, 0x3db00/0xd1e10 MATCH; body unchanged). On main: lighting_pin_color
// returning color3f by value 716 (2320 B, 0xd4080 594), if/else-if pin 572 (0xd4080 500, 0x3db00 8), non-forceinline
// pin 529 (same code), double angle on lighting_rotate 528 (0xd4080 462, 0x3db00 143), typed function header struct in
// lighting_function 529 (same code), 3-argument lighting_scale_color on 0xd37f0 alone 524 (2191 B, -5 under bar, 0xd4080
// 378, 0x3db00 MATCH). On the held 145 retail-order lead (re-measured 145 at 2189 B, mk 82, 0xd4080 180, 0x3db00 MATCH):
// pin by value 673 (0xd4080 398), if/else-if pin 465 (0xd4080 261), pinned_real in pin 585 (0xd4080 495, 0x3db00 8),
// non-forceinline pin 145 (same code), primary local in color2 blend 485, color1 pointer local 189, double angle rotate
// 155 (0xd4080 281, 0x3db00 143), inline shift with dot3f/cross3f rotate 363 (2189 B, mk 74, 0xd4080 290), inline shift
// with pin by value 676 or primary blend 484, staged multiply+scale blend 530 (2162 B), in-place limited_base multiply
// with color1-first blend 463 (2165 B), 3-argument lighting_scale_color 147 / with inline shift 158 (0xd4080 245),
// cross3f_staged with (k,j,i) dot rotate 284 (2189 B, mk 80, 0xd4080 222).
// M3 lane 12 r229 (reduced-image screens with 0xd4080 378, 0x3db00 and 0xd1e10 MATCH, 0x3dfe0 21; control 529, aligned
// 527 of 566; body unchanged). Forms around the normal copy ahead of the scan (lane 13 r77's 532: the block then arrives
// in EAX and moves to EBX as in retail, but the copy is made at the entry where retail makes it after the scan): re-measured
// 532 (aligned 522, 0xd4080 380); that with the mask computed ahead of the count read 566 (aligned 529, 0xd4080 380); with
// the length computed ahead of the scan as well (its store left in the found block) 544 (2199 B); only the query's normal
// pointer declared ahead of the scan 529 (same code); the copy between the count read and its test 532 (same code as the
// first). 0x3db00 matched in each. The early copy as an aggregate assignment (`vector3f normal = *input_normal;`) 583
// (2170 B; 0x3db00 lost, 8; 0xd4080 508). The block's register follows any reference to the query ahead of the scan,
// so the swap is the query's rank over the scan, not the block's.
// M3 lane GD r6 (20 untried fast trials across 2 batches with 0xd4080, 0x3db00, 0x3dfe0, 0xd1e10, 0x117c80 and 0x13b390;
// control 529 at 2189/2189 B, fr 0x2c, 0xd4080 378, 0x3db00 MATCH; body unchanged): retail body-order elements on HEAD
// without editing 0xd4080: `scale1`+`scale2` computed before scaling color1/color2 539 (2204 B, fr 0x2c), + `attenuation`
// before `luminance` and `scale0` 529 (2196 B, fr 0x2c); `limited_lightmap` pinned before `limited_base` with early
// `square` 547 (2189 B, fr 0x2c); `direction0` negated directly from `normal` 566 (2150 B, fr 0x30); retail top order
// (`adjusted = *lightmap`, `normal = *input_normal`, `adjusted += bias` after normalize) 559 (2189 B, fr 0x30, 0xd4080
// 504, 0x3db00 8). All four retail body orders combined on HEAD: 496 (2189 B, fr 0x30, 0xd4080 378, 0x3db00 MATCH),
// with lightmap-first blend 468 (2191 B, fr 0x30, 0xd4080 378, 0x3db00 MATCH), with brace-init normal 477 (2190 B, fr 0x30),
// without `attenuation` local 498 / with brace-init normal 486 (fr 0x30, 0xd4080 378, 0x3db00 MATCH); dropping direct
// `direction0` negation drops 0x3db00 to 8 (565-576, fr 0x30), keeping HEAD top with rest retail 571 (fr 0x30) / without
// direct negation 567 (fr 0x2c); with nested or flat constant returns (fr 0x2c) 562 / + two-return `lighting_function` 563 /
// + lightmap-first blend 573 (0xd4080 378, 0x3db00 MATCH); with nested `bool result = false` 506 (fr 0x2c, 0xd4080 508,
// 0x3db00 8). None kept: every sub-529 form on HEAD grows the frame to 0x30 (away from retail's 0x28) or loses 0x3db00.
// M3 lane GB r71 (59 fast trials across 4 batches + plain full-LTCG verified with 0xd4080, 0x3db00, 0x3dfe0, 0x170d70,
// 0x209520, file peers and 0x185be0/0x1c4590 MATCH; control 529 at 2189/2189 B, fr 0x2c, +0x2, al 527, mk 338): KEPT
// 501 (-28) at 2189/2189 B, fr 0x28, +0x2b (entry+scan 0..28 verbatim except test ebx, eax), al 305, mk 250 (also drops
// 0xd4080 254 -> 249 alone, 0x3db00 MATCH, 0x3dfe0 21): retail parameter order (type, query, block, record, base, lightmap)
// with updated sole call in 0xd4080, single-loop scan over block->count, bool result = false set true inside if (parameters),
// aggregate lightmap copy + 3-use bias, existing rotate_vector_170d70 (unused lighting_rotate removed), vector3f_negate_ab
// on direction0, vector3f_scale on color1/2/0, and two-return lighting_function. Drop-one ablations on 501 (fast):
// without param order 505 (0xd4080 254), without 1-loop 464 (grows 2202 B, extra test/jle), without result=false 559
// (fr 0x2c, 0xd4080 406), without vector3f_scale 562 (fr 0x2c, 0x3db00 lost), without vector3f_negate_ab 548 (2212 B),
// without rotate_vector_170d70 558 (2215 B), without agg lightmap 573 (2152 B), without bias local 539, without two-return
// lighting_function 525. Also tried on 501: normalize3d on normal/direction0/both 528/524 (al 271, mk 215)/523,
// basis_dot_xzy on normal/direction0/both 529/522/524, 4-use color1 ptr 500 (-1), drop primary 624 (0x3db00 lost), drop
// scale locals 522, drop angle local 523, agg normal 467 (2197 B, 0xd4080 422), pinned_real on direction0.k/luminance 530;
// on HEAD: rotate_vector_170d70 alone 544, + vector3f_negate_ab 567, + vector3f_scale 557, live-axis lighting_rotate 563.
// M3 lane GC r11 (53 fast trials across 4 batches with 0xd4080=215, 0x3db00/0xd1e10/0x117c80/0x13b390/0x30bf0/0x170d70/
// 0x209520 MATCH and 0x3dfe0=21; control 501 at 2189/2189 B, fr 0x28, +0x2b; body unchanged): on 501 without moving body
// blocks: luminance = lighting_pin(luminance, 0, 1) 525 (al 198, mk 116), + normalize3d on direction0 / both 524 / 516,
// lightmap * base blend 515, scale1+scale2 together + attenuation local 518, limited_lightmap first 478 (2194 B, order),
// top order (adjusted + bias + agg normal before normalize) 500, all four retail body orders with ordered normalize 422
// (al 81, mk 52; length first 520; normalize3d on d0 356, normalize_inline both 324, jki + norm3d d0 350). New clean
// match-only lead (NOT kept: order + attenuation local, held as a patch; zero 0xd4080 edits, existing normalize3d on both
// + rotate_vector_170d70 + luminance = lighting_pin(luminance, 0, 1)): with lightmap * base blend 369 at 2189/2189 B,
// 566/566 insns, fr 0x28, al 47, mk 23 (lines 1..186 verbatim minus test ebx,eax and 1 faddp swap; lines 307..565 verbatim
// minus 3 single-insn mulss commutes; remaining pocket is limited_base/complement xmm3/1/0/2 vs xmm1/3/2/0 and 10 rotation
// lines; if/else luminance pin ties 369, complement local 374..439, c1 first / mask LHS tie 369, rbg 373 at mk 22, flat
// 234, product struct 463, blend helper 516, mixed add 370 at mk 22, base into color2 414 losing 0x3db00); with base *
// lightmap blend 147 at 2189/2189 B (al 61, mk 29; without luminance assign 169 at al 75, mk 41; with lighting_mix_channel
// helper 140 at al 58, mk 26; function_x84d9e8 434/402, rotate_direction 629). Body unchanged.
// M3 lane 14 r203 (H2M_FAST with 0xd4080 239, 0x3db00, 0xd1e10, 0x117c80, 0x13b390 and 0x170d70 MATCH, 0x3dfe0 21;
// control 501; lane GC r11's held 147 lead rebuilt 147 at 2189 B, aligned 90, masked 45). Allocator reading of the
// lead's blend: the three lightmap pins rank 191, 197 and 203 (each carries its channel's whole product chain, 12
// references, cost 18) and take xmm3/xmm2/xmm1, while the base red ranks 34 and the base green and blue are not
// coloured; retail makes the base pins the chains' registers (xmm1/xmm3/xmm2) and spills the lightmap green and
// blue. Retail also adds red as product + colour1 term but green and blue as colour1 term + product. On the lead:
// green and blue written colour1 term first 147 (same code); `real complement = 1.0f - square;` named after the
// square 441 (2175 B), after the base pin 196, each with the green/blue exchange 441 / 196. Body unchanged.
// M3 lane 12 r236 (fast screen with 0x3db00, 0x170d70 and 0x117c80 MATCH, 0xd4080 239; control 501): `real complement =
// 1.0f - square;` for the three colour-2 rows 505; `real doubled = square * 2.0f;` for them 544 (2174 B); an attenuation
// local for `1.0f - (0.1f * length + 0.6f)` 536 (2169 B, aligned 259, masked 206); the colour-1 pin written straight into
// the record 624 (2125 B; 0xd4080 484, 0x3db00 8); the first luminance named apart from the second 504. Body unchanged.
// M3 lane GA r82 (48 untried fast trials across 6 batches with 0xd4080 215, 0x3dfe0 21, and 0x3db00/0xd1e10/0x117c80/
// 0x13b390/0x30bf0/0x170d70/0x209520 MATCH; control 501 at 2189/2189 B, fr 0x28, +0x2b; body unchanged): on 501 order,
// swapped bit-test + in-place `limited_base *= limited_lightmap` + `(1 - (0.1*length+0.6)) * lighting_function` 537
// (2170 B). On retail-order without `attenuation` local (hoists `1.0f` to XMM7 and duplicates scale0 clamp tail +10 B):
// plain 538 (2214 B), in-place `limited_base *= limited_lightmap` 422 (2203 B; shifts product chain onto `limited_base`,
// + `limited_base = (limited_base * square) * 2.0f` 407 at 2199 B; + `vector3f_scale` 423/502; `limited_lightmap *=` 435;
// `color1` ptr 505; `lighting_normalize_ordered` 532; `function_x84d9e8` 513). On retail-order with `attenuation` local:
// top-order variants (`adjusted += bias` before/after `normalize3d`, `bias` local vs `parameters->bias`, `length` first)
// 510-542 (with in-place `limited_base *=` 351-554; `function_x84d9e8` 377). On rebuilt `147` lead (`adjusted`, `bias`,
// `normal`, `length`, `normalize3d`, `adjusted += bias` at 2189/2189 B): reusing `primary` for `limited_lightmap` hits
// 138 (2189/2189 B, fr 0x28; match-only lead, not kept); scalar base pins 145 (2189 B); `limited_base` declared first
// 147 (with green/blue swap 147, with `limited_lightmap * limited_base` 369); scalar lightmap pins 407 (fr 0x2c);
// separate `mixed` struct 434 (2172 B, + `vector3f_scale`/`vector3f_add_scaled` 539); in-place `limited_base *=` on `147`
// 464/533 (2173/2169 B). Body unchanged.
// M3 lane 13 r208 (fast screens with 0xd4080 239, 0x3db00, 0xd1e10, 0x117c80, 0x13b390 and 0x170d70 MATCH, 0x3dfe0 21, all
// unchanged unless named; control 501, aligned 305; body unchanged). The held retail-order leads rebuilt on today's
// tree: 147 (aligned 90) and, with the first pin's local reused for the lightmap pin, 138 (aligned 93); the
// lightmap-first blend on the 147 form 369 (aligned 77). New on them: lighting_normalize_ordered (main's helper) at
// both normalizes in place of normalize3d 426 (aligned 127: the length and the normalize's magnitude then take each
// other's homes, [esp+0x10] and the record argument's slot), at the first normalize only 297 (aligned 111); the
// lightmap-first blend with the first pin's local reused 383 (aligned 117); the scan as a `__forceinline` helper of
// (block, type) returning the entry, on the 138 form 788 (1955 B) and on the lightmap-first form 785 (1959 B): the
// helper uses up the inline budget, normalize3d stays a call at both sites and 0xd4080 rises to 395 (1872 B), and the
// scan test is still `test flags, mask`. On main's order: one `limited` local for the first pin and the lightmap pin
// 525 (2193 B); that with the blend's product spelled lightmap first 463 (2205 B, aligned 312: sixteen bytes long and
// more rows apart, not a gain); the product spelled lightmap first alone 515 (2201 B, a re-measure).
// Allocator reading of the lightmap-first lead's blend (the four registers left there): base blue ranks 210, green
// 207, red 204 and the complement 204 (created later, it wins the tie), so they take XMM0, XMM1, XMM3 and XMM2;
// retail's XMM2 (blue), XMM3 (green), XMM1 (red) and XMM0 (complement) need the complement first, then red, blue,
// green. Retail also keeps every channel's sum in one register: red adds the colour-1 term into the base chain,
// green and blue add the base chain into the term, so red's chain has two more references than the other two.
// Operand-rank reading of that asymmetry (the reassociation sort puts the higher-ranked operand of a sum first, a
// rank being node height first, then weight): the lead's parenthesised `((base * lightmap) * square) * 2.0f` is height
// 8, a flat `base * lightmap * square * 2.0f` one four-operand product of height 4, the red term (a bare load times
// the complement) height 3 and the green and blue terms (loads at an offset) height 4, so in both spellings every
// sum is product first. Only a product of height 3 gives retail's green and blue: the base times lightmap product
// made first in a statement of its own, then `product * square * 2.0f + colour1 * (1.0f - square)`. Forms on the 147
// lead (all match-only, none kept): the flat product base first 300 (aligned 106, first +0x2b), lightmap first 234
// (2193 B, aligned 95), base first with the first pin's local reused 359 (2193 B), the sum spelled term first 300
// (same code); the product made first into a `product` local 312 (2189 B, aligned 104: green and blue then add the
// chain into the term as retail, red does too), in place in the base pin's local 457 (2174 B), with the first
// pin's local reused 455 (2171 B), in place in the lightmap pin's local 337 (2189 B); the product-local form with a
// colour-1 pointer for the copy, the blend and the scale 272 (2176 B), for the copy and the blend 269 (2176 B), with
// a named complement 332. Red's term outranks its product there because the colour-1 red load is a pooled
// temporary whose number follows the dereferences ahead of it: with the record as the last parameter it does not
// move; with the normal initialised member by member (one aggregate copy fewer) it drops to the pool's first slot
// and all three sums are retail's (red: chain += term; green, blue: term += chain) but the normal's copy is then
// not retail's (550 at 2163 B); with both copies member by member it is the seventh slot. One to eight unused
// initialised locals ahead of the scan on the product-local form 332, 335, 338, 330, 320, 320, 330, 312 (red's sum
// never turns). Left on the product-local form: red's sum, the result register (ours XMM0 with the complement in
// XMM1, retail the reverse), the scan test, the first normalize's sum order, the rotation rows and three scalings.
// M3 lane 4 r316 (fast screens with 0x3db00 MATCH and 0xd4080 239; control 501, aligned 226; every form moves the
// first difference to +0x19): value1c computed after the three colour scalings (its luminance in its own local) 556
// (2150 B); the colour-0 pin made ahead of the direction-2 rotation 526 (2191 B); the bias read from the parameters at
// each of its three adds 539 (aligned 213); the second scale factor computed ahead of the first colour scaling 534
// (2204 B, aligned 210); the direction-1 turn angle named ahead of the colour-1 store 526 (aligned 223). Body unchanged.
// M3 lane GB r88 (26 compiled fast trials across 2 batches checking 0xd4080 (215), 0x3dfe0 (21) and 7 matched peers
// 0x3db00, 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70 and 0x209520 all MATCH; control 501 at 2189/2189 B, fr=0x28,
// +0x2b; body unchanged): on main's 501 order, LHS `(1.0f - (0.1f * length + 0.6f)) * lighting_function(...)` 501 (same
// code). On the held retail-order leads (re-measured 147 at 2189 B and 138 reusing `primary` at 2189 B): removing the
// `attenuation` local via LHS `(1 - (0.1*length+0.6)) * lighting_function` 206 (`2203 B`: MSVC still evaluates the
// call first and duplicates the clamp tail; with inlined luminance 206, inlined `scale0` 184 at `2199 B`, `1.4f` left
// 206, mask LHS 206, separated scale1/scale2 227 at `2189 B`, flat product 318, `lightmap * base` 391, `(k,j,i)`
// rotation 312, bias before normalize 538); on `138` with `attenuation`: `dword flags` local 380 (`test ebx, eax` stays),
// `dword mask` before loop + `flags` local 558 (`2192 B`, flips `test` to mask-first `test edx, ecx` but hoists shift
// above `jle`), `entry` pointer loop 147, `flags` local + `color3f product` 261 (`2189 B`; on `147` 269 at `2175 B,
// 566/566` insns, `lightmap * base` 458, no `input_normal` local 319 — all keep red `term += chain`), `(block, type,
// query, ...)` parameter order updating 0xd4080 151 (`0xd4080` 220; + `product` 316), `0x30bf0`-style `v->i * inv` on
// `direction0` 288 (`2190 B`, matches lines 395-400 verbatim; direct `function_30bf0` call stays out of line 423 at
// `2085 B`), `(k,j,i)` dot + `cj/ck/ci` rotation on `138` 155 (`2189 B`, cuts masked diffs 116 -> 96, matches cross_j/k
// rows), 1-arg `(k*k + j*j) + i*i` first normalize 360 (puts `i*i` last, swaps `j`/`k`). Body unchanged.
// M3 lane GA r93 (33 compiled untried fast trials across 3 batches with 0xd4080 215, 0x3dfe0 21, and all 7 matched
// peers 0x3db00, 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70 and 0x209520 MATCH throughout; control 501 at
// 2189/2189 B, fr=0x28, +0x2b, al=305, mk=222; body unchanged): zero-one-use `scale0` accumulation (`real scale0 =
// 1.0f - (0.1f * length + 0.6f); luminance = ...; scale0 = (lighting_function(...) * scale0) * 1.4f;` or `*=`) eliminates
// both the one-use `attenuation` local and `primary` reuse on the retail-order lead, hitting 138 at exact 2189/2189 B
// (fr=0x28, al=84, mk=37, lines 292-566 verbatim minus one mulss commute at 488-490; held as a patch, NOT kept: order)
// and 369 with `limited_lightmap * limited_base` (566/566 insns, al=71, mk=34; no `input_normal` 351; `entry` ptr 374;
// `primary` reuse 140/392). Also on retail-order + `scale0` accumulation: inside-loop `mask` + `flags` 160; in-place
// `limited_base *= limited_lightmap` + 2 `vector3f_scale` + `vector3f_add_scaled` 533; `product` local + 2 scales +
// `vector3f_add_scaled` 538 (reusing `primary` 393); 1 scale (`square`) + expr in-place 527 / `product` 378; `product`
// local `product * square * 2.0f` (`base*lm` 320, `lm*base` 455, parenthesized 433, no `input_normal` 329, `entry` ptr
// 253 at 2176 B / 566 insns, reusing `primary` 271); inline `(k*k+j*j)+i*i` / stepwise `k,j,i` / `i*i+(j*j+k*k)` first
// normalize 408/336/338/476/402/330 (all move `i*i` last, swapping `j`/`k`); `entry` ptr on `138` 380. On HEAD order:
// `scale0` accumulation 535 (2170 B), inside-loop `mask` + `flags` 501 (same code), `normalize3d` + `luminance` assign +
// `scale0` accumulation 548 (2159 B), in-place blend + 2 `vector3f_scale` + `vector3f_add_scaled` 477 (2189 B, 5 trailing
// int3s, al=536 worse than 305, not kept). Body unchanged.
// M3 lane GC r29 (20 compiled untried fast trials across 2 batches with 0xd4080 215, 0x3dfe0 21, and all 7 matched
// peers 0x3db00, 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70 and 0x209520 MATCH unless noted; control 501 at
// 2189/2189 B, +0x2b, fr=0x28, ins=566/566, al=343, mk=296; body unchanged). On HEAD 501: `((1 << (type + 1)) & flags)`
// mask LHS 501 (same code); dropping one-use `scale1`/`scale2` 501 (same code; dropping `scale0` too 522, `mk=319`);
// 3-use `color1` ptr 500 (`al=347, mk=299`, -1 under bar); 3-use `direction2` ptr 517; `cross3f`+`dot3f` rotation 529;
// `vector3f_negate_ab` on all 3 negates 536 (`2202 B`; + `normalize3d` on both 483 at `2193 B, 570/566, mk=311`, length
// and `mk` worse, NOT kept); `normal = *input_normal` aggregate copy 467 (`2197 B`, breaks `0xd4080` `215 -> 413`);
// separate `luminance0` + inline `scale0` 521. On retail-order + `normal = *input_normal` + `scale0` accumulation
// (`242` with `luminance = lighting_pin` / `264` inline pin, `2169/2168 B, fr=0x28, d4080=215`): mask LHS 264 (same
// code); `cross3f`+`dot3f` rotation 319; `kji`-dot + inline-`cross_i` + `proj*axis`-first rotation 265 (on `242` + drop
// `scale1`/`scale2` 236 at `2170 B`; drop `scale1`/`scale2` alone 239; + `color1` ptr 255); `normalize_inline(&normal)`
// 318; direct `lighting_pin_color(..., &record->color1)` 638 (loses `0x3db00`, `0xd4080` `486`). Body unchanged.
// M3 lane GC r31 (44 compiled untried fast trials across 4 batches with 0xd4080 215, 0x3dfe0 21, and all 7 matched
// peers 0x3db00, 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70 and 0x209520 MATCH throughout; control 501 at
// 2189/2189 B, +0x2b, fr=0x28, ins=566/566, al=318, mk=223; body unchanged). On HEAD 501: existing `pin_real` on
// luminance 525 / both 524; `color3f product` local 410 (2197 B, al=331 worse than 318, NOT kept); `entry` pointer in
// single-loop scan 523; `vector3f_scale`+`vector3f_add_scaled` blend 527; `rotate_direction` 740 (1974 B, stays a call);
// union `query->normal` 525; interleaved `limited_base *=` 553 (2220 B); interleaved `color3f product` 479 (2206 B,
// al=317, longer than retail, NOT kept). On retail-order + `scale0` accumulation: `pin_real(&luminance)` 140 (2189 B,
// al=92, mk=39); `product` (`base*lm`) + `entry` ptr 253 (2176 B, 566/566, al=111, mk=58: `complement` takes `xmm0` and
// green/blue take `color1 + product`, but `limited_lightmap.g/b` stay in regs); `lighting_mul_color` 447, + blend
// helper 452; `product` + `lighting_add_bias` 320 (2189 B); `vector3f_scale`+`vector3f_add_scaled` 435; `product`
// (`lm*base`) 455 (2175 B; + union `query->normal` 455, + `vector3f_negate_ab` on d1/d1+d2 469/468, + `entry` ptr 455,
// + `qnorm`+`negab` 468, + length first 528, + `2.0f *` first 462, in-place `limited_base = lm * base` 457); interleaved
// `limited_base *= lm` 513 (2217 B, mk=60: simultaneously spills `limited_lightmap.g/b` to `[esp+0x30]/[esp+0x34]`, puts
// `complement` in `xmm0` and green/blue in `color1 + product`, with extra `movaps` from self-mutation); interleaved
// `limited_lightmap *= base` 465; interleaved scalar `r, g, b` 377/300; `lighting_mix_p` helper 297/380; flat `lm*base`
// + named `complement` 234 (566/566); interleaved `color3f product` 421/359 (2189 B, 566/566, al=80), parenthesized 156
// (2189 B, +0x2b); interleaved `primary` reuse 513/467; diagnostic brace-init `normal` on `product` (560/559) and
// interleaved `product` (535/549) confirms dropping one aggregate copy flips red to `product + color1_term` while green
// and blue keep `color1_term + product`. Body unchanged.
// M3 lane GD r37 (27 compiled untried fast trials across 2 batches with 0xd4080 215, 0x3dfe0 21, and all 7 matched
// peers 0x3db00, 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70 and 0x209520 MATCH throughout unless noted; control
// 501 at 2189/2189 B, +0x2b, ins=566/566; body unchanged): by-value `color3f` return from `lighting_pin_color` on HEAD
// 689 (2313 B) and on retail-order + `scale0` accumulation 647 (`base*lm` and `lm*base`, 2295 B) / 584 (`product`
// `lm*base`, 2320 B) / 454 (`color1` only, 2176 B); grouped scalar `prod_r/g/b` on retail-order 369 (`lm*base`,
// 2189/2189 B, 566/566, al=51, mk=28; flat 300 at 2194 B) / 150 (`base*lm`, 2189 B, 571/566); `color3f secondary` temp
// for `color2` 588 (2215 B, loses `0x3db00` and regresses `0xd4080` to 487); swapping `normal` before `adjusted` on
// `product` 464 (2175 B); componentwise `adjusted = lightmap + bias` 577 (2140 B); `vector3f_scale(&record->color1,
// 1.0f - square, &c1_scaled)` + `vector3f_add_scaled(&c1_scaled, &product, 2.0f, &record->color2)` 474 (`lm*base`,
// 2163 B) / 435 (`base*lm`, 2168 B) / 473 (in-place `limited_base`) / 532 (`c1_scaled` first) / 512 (direct mul);
// `long flags` with mask-LHS 501 on HEAD / 138 on retail-order (same code, `test ebx, eax` stays); two-branch
// `if`/`else if` scan 525 HEAD / 153 retail-order; outer `if (block->count > 0)` + `dword mask` flips scan to retail's
// `test eax, ebx` but duplicates `test edx, edx; jle` (+9/+13 B, 470/457 on HEAD, 541/557 on retail-order, NOT kept);
// stacking `normalize3d_jki` (`(j*j+k*k)+i*i`, matches lines 51-86 verbatim) + `(k,j,i)` rotation on guarded-mask
// retail-order 551/532 (2189/2192 B). Body unchanged.
// M3 lane GC r35 (24 compiled untried fast trials across 2 batches with 0xd4080 215, 0x3dfe0 21, and all 7 matched
// peers 0x3db00, 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70 and 0x209520 MATCH unless noted; control 501 at
// 2189/2189 B, +0x2b, fr 0x28, ins 566/566; body unchanged). On HEAD 501: `1U << (type + 1)` 501 and
// `lighting_normalize_ordered(&normal, (j*j + k*k) + i*i)` 501 (same code each); single-paren `(base * lm) * sq *
// 2.0f` 524 (2190 B), `(lm * base) * sq * 2.0f` 460 (2202 B, 569/566, float-grouping parens and +13 B longer, NOT
// kept); pre-loop `entries` ptr 534 (2197 B, fr 0x24, 0xd4080 395). On retail-order + `scale0` accumulation (`138`/
// `369`): `((dword)1 << (type + 1))` mask-LHS 138 (`test ebx, eax` stays); inside-loop `dword mask = 1U << (type + 1)`
// without `flags` local 147 (`test ebx, eax` stays); `normalize3d_jki` (`(j*j + k*k) + i*i`, matching lines 5-190
// verbatim minus `test ebx, eax`) on `base*lm` 374 (`2190 B`), on `lm*base` 294 (`2194 B`), + grouped `color3f
// product` `lm*base`/`base*lm` 459/399 (`2162/2167 B`), + grouped scalar `prod_r/g/b` `lm*base` 225 (`2193 B,
// 566/566, al 87, mk 64`), + `lm*base` + `(k,j,i)` dot and `cj/ck/ci` rotation 227 (`2192 B, 566/566, al 82, mk 54`),
// + inline `scale1`/`scale2` 570 (`2170 B, fr 0x2c, 0x3db00` lost, `0xd4080 486`); single-paren `(lm*base)*sq*2.0f`
// 297 / `(base*lm)*sq*2.0f` 377; `product = (lm*base)*sq` 381 (`2176 B`); on `lm*base` (`369`, `2189 B, 566/566, al
// 65, mk 34`), renaming blend/primary locals, returning `color3f *` from `lighting_pin_color`, and `(1 - sq) * c1`
// all tie 369; `lighting_normalize_ordered` `(j*j+k*k)+i*i` 330 (`2190 B, mk 69`); `vector3f_negate_ab` on d1/d2 230
// (`2192 B, mk 61`); `c1` ptr on `product` (`lm*base`) 456 (`2170 B`); pre-loop `entries` ptr 563 (`fr 0x24, 0xd4080
// 395`). Body unchanged.
// M3 lane 15 r208 (reduced-image screens with 0xd4080 239, 0x3db00, 0x3dfe0, 0xd1e10, 0x117c80, 0x13b390 and 0x170d70
// MATCH; control 501). The lightmap copy declared at the top of the function, ahead of the scan, 550 (2193 B, first +0x2);
// the lightmap copy first in the found block, ahead of the normal copy and the length, 497 (an order, under the bar);
// the colour pin helper through the file's pinned_real 590 (2161 B; 0x3db00 8, 0x3dfe0 14, 0xd4080 427); retail's tail
// order (both scale factors, then both colour scalings, then a named attenuation ahead of the second luminance) 518, with
// the lightmap copy first in the block as well 514. Retail's tail stores the first scale factor to the stack across the
// second factor's call and scales colour 1 as factor * component (ours component * factor). Body unchanged.
// M3 lane 11 r221 (fast screens with 0xd4080 215 and 0x3db00, 0x3dfe0, 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70
// and 0x209520 MATCH; control 501; body unchanged). On the held retail-order 138 lead (re-measured 138, al 84): both
// pinned colours declared at the top of the found block 138, green/blue blends written `color1 term + product` 138 (same
// code each), `type++` ahead of the scan with `1 << type` 155 (`test` unchanged). On HEAD: `normalize3d` at both
// normalizes 523 (al 278); `vector3f_negate_ab(&record->direction1, &record->direction2)` 588 (2163 B, 0x3db00 lost).
// M3 lane GB r105 (36 compiled untried fast trials across 2 batches with all 8 matched peers 0x3db00, 0x3dfe0,
// 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70 and 0x209520 MATCH throughout, 0xd4080 215 unless noted; control 501
// at 2189/2189 B, +0x2b, fr=0x28, ins=566/566, al=395, mk=223; body unchanged): on HEAD 501: inside-loop `dword mask`
// before `entry` ptr 525 (`2193 B`), `record->color2` in-place `base * lm` multiply 524, scoped `primary` 501 (same
// code), `cross3f` + `(k+j)+i` inline rotation 525, scalar `prod_r/g/b` (`lm*base`/`base*lm`) 519/510, dropping
// `input_normal` local 525, `color0` pin local 556 (`2217 B`). On held retail-order + `scale0` accumulation leads
// (re-measured 138 `base*lm` `mk=37` and 369 `lm*base` `566/566, mk=34`, lines 296..565 verbatim minus 1 `mulss`
// commute at 488-490): scan probes (`entry++` / countdown ptr `553`/`555` `fr=0x24, 0xd4080=395, test ebx, ecx`,
// inside-loop `mask` before `entry` `381`, `long bit = 1; bit << (type + 1)` `147`, `!= 0` cmps `138`) all keep
// `test ebx, eax`/`ecx`; blend probes (`record->color2` in-place `base*lm`/`lm*base` `379`/`302` with `lm*base`
// spilling `limited_lightmap.g/b` to `[esp+0x30]/[esp+0x34]`, scoped `primary` `138` / + `color3f product` `lm*base`
// `455`, `product` + 1 or 2 `vector3f_scale` `lm*base` `524`/`529`, 3-use `c1` ptr + `product` `base*lm` `285`,
// `2.0f * (square * ...)` `138`, scalar `prod_r/g/b` `lm*base`/`base*lm` `300`/`377`, `c1`-first `300`, `length`-first
// / `normal`-after-`length` `368`/`368`, in-place `limited_base = lm * base` `457`, in-place `limited_lightmap *= base`
// `334`); rotation/normalize probes (`cross3f` + `(k+j)+i` on `138` `175`, projection-first inline helper on `369`
// ties `369` identical to `rotate_vector_170d70`, `kji` inline helper `232` at `2191 B`, `lighting_normalize_jki` +
// projection-first helper `304` on `369` / `231` on `prod_r/g/b` / `380` on `138`). Body unchanged.
// M3 lane GC r44 (16 untried + 2 repro compiled fast trials with 0xd4080 215 and all 8 matched peers 0x3db00, 0x3dfe0,
// 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70 and 0x209520 MATCH throughout; control 501 at 2189/2189 B, +0x2b,
// fr=0x28, ins=566/566, al=318, mk=223; body unchanged). On HEAD 501: `base * lm * 2.0f * square` 535 (`2202 B`),
// `lm * base * 2.0f * square` 518 (`2214 B`), `2.0f * base * lm * square` 535 (`2202 B`), two-step `record->color2 =
// (base*lm)*2.0f` then lerp 525 (`2193 B`), `(lm*base)*2.0f` then lerp 456 (`2205 B`, `569/566`, +16 B longer than retail,
// NOT kept), `color3f product = (base*lm)*2.0f` / `(lm*base)*2.0f` then lerp 536 / 484 (`2194 B`, `al=326`, NOT kept),
// `while` scan 501 (same code). On held retail-order + `scale0` accumulation (`138` `al=83, mk=32` / `369` `al=64,
// mk=33`): `base * lm * 2.0f * square` 297 (`2189 B, +0x2b`), `lm * base * 2.0f * square` 231 (`2193 B`), two-step
// `record->color2 = (base*lm)*2.0f` / `(lm*base)*2.0f` 153 / 370 (`2189 B`), `color3f product = (base*lm)*2.0f` /
// `(lm*base)*2.0f` 406 / 512, interleaved scalar `pr/pg/pb = (lm*base)*2.0f` / `(base*lm)*2.0f` 370 / 150 (`2189 B`).
// M3 lane GC r46 (27 untried + 3 repro compiled fast trials across 2 batches with 0xd4080 215 and all 8 matched peers
// 0x3db00, 0x3dfe0, 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70 and 0x209520 MATCH throughout unless noted; control
// 501 at 2189/2189 B, +0x2b, fr=0x28; body unchanged). On HEAD 501: `length` before `normal` 527 (`2193 B`), +
// `normalize3d` both 525 (`2189 B`), signed `long flags` in struct + mask LHS 501 (same code), inline `lighting_flags_match`
// 529 (`2194 B`), `entry < end` ptr scan 508 (`fr=0x24, 0xd4080=393`), `2.0f*(sq*(lm*base)) + (1-sq)*c1` 515, existing
// `pin_real` on `direction0.k` alone 520, `scale1+scale2` before scales + `luminance = lighting_pin` (no `attenuation`)
// 540 (`2207 B, mk=187`). On retail-order + `scale0` accum (`369` repro at `2189 B, mk=33`, `length`-before-`adjusted`
// `510` at `mk=38..39`): `prod_g/b/r` scalar order 369 (`mk=45`, `c1`-first 369), `prod_r/g/b` + late `complement` 371
// (`lm*base`) / 191 (`base*lm`), `primary` reuse + `color3f product` (`lm*base`) 464, `product = (base*lm)*sq` 374
// (`2175 B`), `color2 = (lm*base)*sq` then lerp 370, inline `lighting_flags_match` 221 (`2190 B, mk=56`, `test ebx, eax`
// stays), `pin_real` on `direction0.k` 371; on `length`-before-`adjusted` (`510`): signed `long flags` 510, `bit = type
// + 1` in loop 510, `lighting_flags_match` 509, `primary` reuse + `product` 531, `product = (base*lm)*sq` 481 (`2173 B`),
// `color2 = (lm*base)*sq` 514, `prod_rgb + comp` 511, `prod_gbr` 508, `struct prod + comp` 539, `pin_real` dir0 505.
// M3 lane GA r116 (65 untried compiled fast trials + 2 repros across 4 batches with 0xd4080 215 and all 8 matched peers
// 0x3db00, 0x3dfe0, 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70 and 0x209520 MATCH unless noted, 0 caveats; control
// 501 at 2189/2189 B, +0x2b, ins=566/566; body unchanged). Clean HEAD (15 trials): `long count = block->count; if (count
// > 0) { dword mask = ...; for (i < count) }` 464 (2202 B, flips scan to `test eax, ebx` with duplicate `jle`, +13 B NOT
// kept), `if (block->count > 0) { dword mask = ...; for (i != block->count) }` 526 (2210 B, `test eax, ebx` with extra
// `test/je`), `for (long i = 0, mask = ...; ...)` 527, `s_color_bounds` pair struct 505, flat scalar `prod_r/g/b` (`lm*base`)
// 519, `c1`-first `lm*base` 515, `vector3f_negate_ab` on `direction1` 529, brace-init `adjusted` 555 (2168 B), two-step
// `record->color2 = lm*base` / `base*lm` then flat blend 462 (2203 B, +14 B NOT kept) / 524, bit-first `flag_bit_first`
// 501 (same code), `c_flags`-style `flags.test()` 535 (2202 B), `lights[2]` union 501 (same code), by-value `pinned_real`
// in `lighting_pin_color` 568 (loses `0x3db00`/`0x3dfe0`, `0xd4080` 451), `vector3f const *` param 2 525 (2193 B, al 302),
// `union u_color3f` 501 (same code). On held retail-order + `scale0` accumulation (`369` repro at 2189 B, al 65, mk 34;
// `138` repro; 50 trials): `count_if_mask` 548 / 544 (`138`) / + `product` `lm*base` 551 / `base*lm` 534 / + scalar `prod`
// 561 / 563 / + `complement` 558 (`test eax, ebx` with duplicate `jle`), `if_count_ne_mask` 553 (`test eax, ebx` with extra
// `test/je`), `for_init_mask` 554, `s_color_bounds` 367 (2189 B, +0x2b) / + `product` 458, `dir1` `vector3f_negate_ab` 221
// (2190 B, al 91) / + `product` 469, `axis` local 369, `dir2` ptr 427, brace-init `adjusted` 541 (2168 B) / + `product`
// `lm*base` 569 (2139 B) / `base*lm` 553 (both flip red to `prod + c1` while keeping green/blue `c1 + prod`, confirming
// aggregate-copy pool slot, but drop `adjusted` copy and `lm.g/b` spills) / + interleaved `product` 543 / 550 (field-assign
// `adjusted` 543), two-step `record->color2 = lm*base` / `base*lm` (grouped or interleaved) 302 / 379 (with brace `adjusted`
// 541 / 547), field-assign `color1` + interleaved `product` 621 (loses `0x3db00`/`0x3dfe0`), `flag_bit_first` 369, `c_flags`
// `flags.test()` 231 (2193 B), `(k,j,i)` projection-first `cross_j/k`-first rotation diag 232 (2191 B, still hoists `v.i/j`
// and puts `[ecx]` before `[eax]`), `2.0f * (square * (lm * base))` 369, 7th `flag` param from `0xd4080` (3 positions,
// dropping `flag_reference`: `0xd4080` 213) 369 (`al` 71, `mk` 40: flips `d0.i` and `color2.r` `mulss` ties) / 147 (`138`) /
// 456 (`product`) / 352 (interleaved `product`), `lights[2]` union 369, ref-taking `lighting_pin_color` 369, by-value
// `pinned_real` (color/all/prod lose `0x3db00`/`0x3dfe0` at 567..581; `d0`+`lum` only 372), `vector3f const *` param 2 351
// (2189 B) / + `product` 455, `union u_color3f` 369 / + `product` 455 / + 3-iter blend loop 299 (2195 B). Body unchanged.
// M3 lane GA r118 (19 compiled untried fast trials + 2 repros across 2 batches with 0xd4080 215 and all 8 matched peers
// 0x3db00, 0x3dfe0, 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70 and 0x209520 MATCH unless noted, 0 caveats; control
// 501 at 2189/2189 B, +0x2b, fr=0x28, ins=566/566; body unchanged). Clean HEAD (5 trials): `__forceinline` scan helper
// a file-local parameter-search helper (with pre-loop `mask`) 570 (`2170 B`, `test eax, ebx` with shift hoisted above `jle`,
// `0xd4080` 397); `long shift = type + 1` before scan 504 (`2189 B, +0x15`); `color3f product` (`lm*base`) + `scale(sq)`
// + `scale(color1, 1-sq, &color2)` + `add_scaled(&color2, &product, 2)` 485 (`2195 B, fr=0x2c`, loses `0x3db00`/`0x3dfe0`);
// `product` + `scale(sq)` + `scale(2)` + `add_scaled(&product, &color1, 1-sq, &color2)` 477 (`2189 B, 572/566, al=340,
// mk=230`, NOT kept: extra insns and worse `al`/`mk`); existing `function_x84d9e8` 531 (`2191 B`). On held retail-order +
// `scale0` accumulation (`138`/`369` repros; 14 trials): a file-local parameter-search helper (pre-loop `mask` 783/785 `test eax,
// ebx`, inline mask 780 `test ebx, eax`, outlines `rotate_vector_170d70` at `1960 B`, `0xd4080` 397); guarded `do/while`
// with `mask` 755/734 (`1987/1991 B, fr=0x24`, outlines rotation); a two-color lerp form 570 (loses `0x3db00`/`0x3dfe0`); product-first order
// 533 (`2165 B`); a forced-inline file-local color-blend helper (`base*lm` + `inv` 165 at `2189 B, 566/566, al=95`; `lm*base`
// without `inv` 352 at `2189 B, 566/566, al=70`); `function_x84d9e8` 391 (`573/566`); `k,j,i`-dot + inline `cross_i`
// rotation (staged `ni/nj/nk` 370; direct stores `v->i/j/k` 297 on `138` / 231 on `369` at `2190 B, 566/566` / 224 with
// the color-blend helper). Body unchanged.
// M3 lane 2 r212 (fast screen with 0xd4080 239, 0x3db00 and 0x3dfe0 MATCH each run; control 501 at 2189/2189 B,
// +0x2b; operand orders only, no statement moved). The scan's type test with the shifted mask as the first operand
// 501, and with the low-bit test as `1 & flags` as well 501; the blend's second term as `(1 - square) * color1` 501;
// the first term as `2 * (product * square)` 501; the first luminance summed red first 501 (the five the same code:
// the operands are put in the compiler's own order, so the scan still tests `ebx, eax` where retail has `eax, ebx`);
// scale0 as `curve * ((1 - (0.1 * length + 0.6)) * 1.4)` 501 (two rows change); the blend's product as lightmap
// times base 515 (2201 B, first +0x19). Body unchanged.
// M3 lane 14 r214 (H2M_FAST with 0xd4080 215, 0x3db00, 0x3dfe0, 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70 and
// 0x209520 MATCH each run; control 501 at 2189/2189 B, +0x2b, aligned 305). The rotation's sine and cosine through
// sinf/cosf 527 (2202 B, first +0x19); the first luminance pinned into itself before the value1c call 525 (2192 B,
// +0x19); direction0 copied from the normal then negated in place (direction2's form) 548 (2212 B); direction0's
// normalize sum written k, j then i (the normal's order) 501 (aligned 307); one angle local for both turns, angle1's
// assigned at its call 501 (same rows). Body unchanged.
// M3 lane 2 r213 (fast screen with 0xd4080, 0x3db00 and 0x3dfe0; control 501, aligned 305). The scan's test order: the
// operand ranks put the flags address (0x205040a) above the shifted mask (0x2030213), out of reach of any ordinal.
// Forms: 1-6 and 8 unused initialised locals ahead of the scan (diagnostic) 504, 504, 507, 506, 505, 504, 501, order
// unchanged; a walked entry pointer 564 (2195 B: the test is retail's, but the block arrives in ECX, the type on the
// stack); an element pointer in the body 523 (2193 B); `type` as short, char, byte or word 524 each (2190 B); the mask
// named before the loop 527 (2197 B, mask first but ahead of the count test), inside the body 504, first in the
// function 530; the count read once and tested, the mask named, then the index loop 464 (2202 B: the scan retail's but
// for a second count test), on `block->count` 470; that with an index do/while 468 (2199 B); with a walked pointer and
// `do ... while (--count)` 503 at 2189 B, the scan then retail's byte for byte (lead: a hand-inverted loop, kept only
// with a match); with an index and `--count` 534; a walked pointer under `while (count-- > 0)` 569. On the held 138
// lead (re-measured 138): the guarded walked scan 732 (1976 B: a normalize stops expanding), the guarded index loop
// 555, the mask named before the loop 552. Body unchanged.
// M3 lane 14 r216 (fast screen with 0xd4080 239, 0x3db00 and 0x3dfe0 MATCH each run; control 501 at 2189 B, +0x2b). Retail
// sums the length (i*i + j*j) + k*k and loads the lightmap and the bias ahead of the length store; ours sums k, j, i.
// Forms: the length taken from the normal's copy 547 (2194 B; 0xd4080 414); the length as the root of dot3f of the
// query's normal 501 (same code); direction0's k set to -0.75 in place of its pin (the pin can give nothing else under
// that test) 558 (2151 B); a named entries pointer for the scan 534 (2197 B, first +0x0; 0xd4080 393); direction0's
// normalize sum through dot3f 521 (+0x19). Body unchanged.
// M3 lane 14 r217 (fast screen with 0xd4080 239, 0x3db00 and 0x3dfe0 MATCH each run; control 501 at 2189 B, aligned 305).
// Retail pins the lightmap (lower2/upper2, red kept in XMM6) before the base, with the square taken from the length's
// home at the start of that pin, and blends base times lightmap. Forms: the lightmap pin first 525 (aligned 274); that
// with the square ahead of both pins 478 (2194 B, aligned 249); the square ahead of the pins alone 530 (2195 B); the
// lightmap's limited colour declared first 501 (same code); on the 478 form the normal as an aggregate copy 527 (2202 B,
// aligned 231), the lightmap copy and the bias moved ahead of the normal 474 (2194 B, aligned 246), both 519 (2202 B).
// Lead (statement orders, kept only with a match): the 474 form; what is left there is the normalize's j/k operand
// order and its length home, the pins' register choices and retail's limited colour stores. Body unchanged.
// M3 lane 1 r231 (fast screens with 0xd4080, 0x3db00, 0x3dfe0, 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70 and
// 0x209520): in the scan's flag test the flags address `block->entries[i].flags` sorts above the shifted mask among the
// operands, so ours tests `ebx, eax` where retail has the mask first; only a simpler flags address (a walked entry
// pointer) sorts below the mask. Forms: a walked entry pointer stepped in the for increment 564 (2195 B; the test is
// retail's, but the block then arrives in ECX, the query in EAX and the type on the stack); the pointer stepped at the
// end of the body 564 (same code); the walked pointer with the shifted mask named ahead of it 549 (2189 B, frame 0x24;
// the scan is retail's apart from the mask computed ahead of the count test, the block in EAX and the type in ECX as
// retail, but the query on the stack where retail passes it in EDX); that with the pointer declared ahead of the mask
// 549 (same code); the mask named inside the loop body 567 (2200 B). Body unchanged.
// M3 lane 1 r232 (fast screens; control 501 at 2189/2189 B, +0x2b): retail copies the lightmap and loads the bias while
// the length is summed (i*i + j*j) + k*k; ours sums k first and swaps the length's home (+0x10) with the normalize
// magnitude's (+0x3c). Forms: the normal as an aggregate copy `vector3f normal = *input_normal;` 467 (2197 B, first
// +0x8; the length's sum is then retail's, but the convention flips, the block in EDX and the query on the stack, and
// the caller 0xd4080 rises 239 -> 414 on the same screen: not a gain); the length and its store ahead of the normal's
// copy 527 (2193 B); the lightmap copy and the bias read ahead of the normal block 531 (2189 B); the same between the
// length store and the normalize 538; the length first with the aggregate copy 530 (2195 B). Body unchanged.
// M3 lane 15 r216 (fast screens with 0xd4080 239, 0x3db00 and 0x3dfe0 MATCH each run; control 501 at 2189 B, +0x2b).
// On lane 14 r217's 474 lead (the lightmap copy and bias ahead of the normal block, the square ahead of the pins, the
// lightmap pin first; reproduced at 474, 2194 B, aligned 258): the length taken from the query cast ahead of an aggregate
// copy of the normal, with no pointer local, 422 (2195 B, aligned 254; 0xd4080 stays 239 and the length's sum is then
// retail's (i*i + j*j) + k*k); the same with the pointer local kept 422 (2200 B); the aggregate copy ahead of the length
// 455 (2197 B); the bias added after the normalize 515 (2189 B, aligned 226), with the aggregate form 529; normalize3d for
// the normal 478 (2201 B), with the bias after the normalize 527. On the body alone (no order change): the aggregate copy
// through the cast ahead of the length 531 (2192 B; 0xd4080 414, the convention flips); the length first 526 (2190 B).
// Lead (statement orders, match-only): the 422 form; left there are the bias adds (retail adds them after the
// normalize), the normal copy (retail copies through a second pointer before the length's root), the normalize sum's
// j/k order and the swapped homes of the length and the normalize magnitude. Body unchanged.
// M3 lane 2 r219 (fast screens with 0xd4080 239, 0x3db00 and 0x3dfe0 MATCH each run; control 501 at 2189 B, aligned
// 305). One statement order throughout (the lightmap copy and the bias read first, then the normal and its length,
// the normalize, the bias adds after it, the square ahead of the pins and the lightmap pin ahead of the base pin):
// 515 (aligned 226, first +0x19); that with the base pin first 531 (aligned 289); with the normal as an aggregate copy
// 430 (2191 B, aligned 192); with the length taken ahead of the normal copy 527 (aligned 203); with the normalize sum
// written (i*i + k*k) + j*j 515 (aligned 232). On the 430 form: the length first 522 (aligned 215); the normalize
// sum so 430 (aligned 196); the copy and the length straight from the query cast, no pointer local, 488 (aligned 195).
// Lead (statement orders, match-only): the 430 form. Body unchanged.
// M3 lane 2 r221 (fast screens with 0xd4080 239, 0x3db00 and 0x3dfe0 MATCH each run; control 501 at 2189 B). Two
// findings on r219's 430 form, both through existing helpers. (1) Retail reloads direction0.k from the record after its
// pin (`movss [ebp+0x14], xmm0; fld [ebp+0x14]`) where ours forwards the stored value through the record parameter's
// stack slot, which also swaps the homes of the length and the normal's normalize magnitude: the direction0 square
// summed through length_sq3f(&record->direction0) gives retail's reload, sum and magnitude slot, 407 (2191 B). (2)
// Retail multiplies the normal's j and k by the inverse after reloading them (each store invalidates the next), which
// happens when the normal's members are never named directly: its normalize as normalize3d(&normal) 301 (2193 B), the
// same code as the square through dot3f or length_sq3f into lighting_normalize_ordered (301 each). Left on that 301
// form: the normal copy's stores and its squared terms come out j, i, k against retail's k, j, i (a rank phase); the
// two colour pins spill the other colour's green and blue; the inlined rotation's dot order; direction0's scale
// products now i inverse-first, j and k component-first (retail the reverse); the tail. Forms on the 301 form: the
// length taken first 471; `record->length` stored after the normalize 386; the bias read after the normal block 522;
// the normal block ahead of the lightmap copy 530; the copy through the query cast 305 (2192 B); the magnitude through
// the cast 301; no pointer local 313 (2189 B); the pointer declared first 301; pins base, lightmap, square 434; square,
// base, lightmap 427; lightmap, base, square 479; base, square, lightmap 331; lightmap, square, base 495; the two
// pinned colours declared the other way round 301; a scan entry pointer 302; the scan tests as `!= 0` 301; the scan
// mask in a local 570; the lightmap copy and the normal copy as separate assignments 301 each. On 430: direction0
// through normalize3d 439, through dot3f 486 (memory-operand squares). On main's body: direction0 through
// normalize3d 524, length_sq3f 517, dot3f 521; the normal through normalize3d 528, with direction0 through
// length_sq3f 523. Lead (match-only, statement orders): the 301 form, held as a patch. Body unchanged.
// M3 lane 2 r223 (fast screens with 0xd4080 239, 0x3db00 and 0x3dfe0 MATCH unless noted; control 501 at 2189 B). On r221's
// 301 form (re-measured 301 at 2193 B): the blend's products spelled lightmap times base 336; direction2 through
// vector3f_negate_ab from direction1 584 (0x3db00 8, 0x3dfe0 14, 0xd4080 484); the length taken from the normal's copy
// 560; the lightmap pin read through a const reference in the blend 275; direction0's normalize through the existing
// normalize3d 249 at retail's 2189 B (direction0's x87 length and its i, j, k scale are then retail's). On that 249
// form: the first luminance pinned in place (`luminance = lighting_pin(luminance, 0.0f, 1.0f);`, retail stores it
// and overwrites it on the clamped paths) 227; retail's tail order (both scale factors, both colour scalings, the
// attenuation named ahead of the second luminance) 169; both 147; with one `limited` colour for the primary pin and the
// lightmap pin 138 (2189 B). On 138: the base pin first 449; the blend lightmap-first 383; the base colour declared at
// the block top 138 (same code); the shared colour taking the base pin instead 158; no attenuation local 204 (2202 B;
// the normal copy's stores and dot become retail's, the tail does not). A 32-form grid over these five choices has 138
// as its best. Left on 138: the scan's mask test operands, the normal copy's store and dot order (a rank phase that
// follows the float-local count), which of the two pinned colours keeps its green and blue in memory (ours the base,
// retail the lightmap), the inlined rotation's dot order and the first product of each tail colour scale. Lead
// (statement orders, match-only): the 138 form, held as a patch. Body unchanged.
// M3 lane 5 r320 (fast screens with 0xd4080 239, 0x3db00 and 0x3dfe0 MATCH each run; control 501 at 2189 B, aligned
// 305). On main: the first luminance pinned in place and then passed 525 (2192 B, first +0x19); one `limited` colour
// for the primary pin and the lightmap pin (no `primary`) 525 (2193 B); both 501 (2189 B, other code: aligned 301);
// the scan's test written mask first 501 (same code: the operands follow rank, not spelling). Lane 2 r223's held 138
// form rebuilt 138 (aligned 93, 48 hunks of colouring and schedule left); with the mask-first scan test 138 (same code).
// Body unchanged.
// Consuming i++ at the entry lookup 554, next++ 566, a shared flags read 506/545, same four scores
// skipping failed rows. On this body / the earlier 138 order, shifting the flags 516/554, combining
// the shifted and default bits 468/502, naming the masked type bits 501/380, comparing the whole
// one-bit mask 546/561, a shifted bool 517/559. NOT kept: the 468 frame shrinks to 0x24 and the
// body grows to 2203 B. The 380 needs statement order and still tests EBX before EAX.
// M3 lane 5 r321 (fast screen with 0x3db00 and 0x3dfe0 MATCH and 0xd4080 239 each run unless noted; control 501 at
// 2189 B). Retail loads the lightmap copy and the bias ahead of the record's length store (they cannot cross that store
// unless the source reads them first). Forms: the bias read at the top of the found block 539 (first +0x19); the
// lightmap copy declared at the top of the found block 497 (2189 B, first +0x2b); both at the top 531; the lightmap copy
// at the top with the normal as an aggregate copy 459 (2197 B; 0xd4080 stays 239; a declaration moved past a store,
// match-only lead); the lightmap copy at the top with the length taken ahead of the normal copy 514 (2193 B); the
// aggregate normal copy alone re-measured 467 (0xd4080 414). Body unchanged.
// M3 lane 1 r241 (fast screen with 0x3db00 and 0x3dfe0 MATCH and 0xd4080 239 each run; control 501 at 2189 B). On main:
// the direction-1 turn angle named at its rotation call, after the colour-1 store, 504 (first +0x19); the two limited
// colours in one declaration 501 (same code); the biased colour built channel by channel from the lightmap and the bias
// (no aggregate copy) 573 (2152 B, +0x19: retail copies the lightmap as words first); the lightmap's limited colour
// renamed to sort ahead of the base's 501; the biased colour renamed to sort ahead of the normal 501 (both the same
// code: these stack homes do not follow the names). Body unchanged.
// AC r698, current order / earlier 138 order with scale0 accumulation. Limiting the bit index to
// the word 496/553, bit_vector_test on type or both bits 637/623 each (0xd4080 218), on default
// 535/297. Named default bit 501/138, through TEST_FIELD_BIT 535/297, with the type through
// bit_vector_test 637/623 (0xd4080 218). Both tests on a local word 597/575 (0xd4080 219).
// The 138 still tests EBX first and has five trailing int3s. NOT kept: order, 496 at 2198 B.
// Sample through pin_real 531/138 or with a single return 525/360. The common s_function_data
// layout 501/138, single return 525/360, pin_real 531/141, both 525/363. The 360s fix the normal
// copy and x87 order but store scale1 ahead of its remap.
// particle_direction_squared_2b on the normal 524/288, scale_particle_vector_2b on the colors
// 525/370, both 528/254. Taking the input length with length_sq3f leaves the square-sum forms
// 524/288 and 528/254. At 288 the normal copy and sum match but the base pin still spills.
// Two RGB terms with vector3f_add 473/489, primary through vector3f_scale 518/477, scaling
// the product by two or by the square then two 544/484 or 440/481 with either scale helper.
// NOT kept: 473 grows to 2199 B, 440 to 2192 B with more aligned differences. Adding the bias
// with vector3f_add from an aggregate or vector3f_assign 504/159 or 504/148.
// Accumulating in color2 on current / 288 square-sum order, vector3f_add_scaled 514/537, adding
// the primary directly or after scaling 574/555 or 579/551, adding to the primary in color2
// 583/564 or 580/576. All ten grow the frame to 0x2c, 0x3db00 8, 0x3dfe0 14, 0xd4080 486.
// The scan still tests EBX before EAX. A row or flag reference or a flag pointer 523, a block
// subscript 501, either reference through it 523, either direct reference with a mask local 525.
// fog_color_add_scaled from color2, base, lightmap or a separate product 514/530/530/529, with
// two vector3f_scale calls 635/549/549/530. Both color2 forms lose 0x3db00 and 0x3dfe0.
// real_pin on curve samples 501, scalar clamps 509, RGB pins 568, all 559. The RGB versions
// lose the same callers. scale_particle_vector_2b in lighting_normalize_ordered 501 or 288 on
// the earlier square-sum order. function_13bb40 on all four curve results 523. On the 288 /
// 138 orders 299/379, with lightmap times base 224/373. NOT kept: the 224 form held as a patch
// moves the lightmap and bias, square, pins and scales and reverses the product. 2193 B, 566
// instructions. The lightmap spills and call positions agree, but base red uses XMM3 for XMM1.
// Returning the doubled RGB product to vector3f_add_scaled or vector3f_add 517/520, nesting
// both scales 549/552. On the square-sum order with lightmap first 417/446 and 534/504.
// On 224, guarded cursor with row reference 540, plain guarded cursor 430, countdown with row
// reference 587, advancing subscript 633. The 430 gets TEST EAX,EBX but outlines normalize3d.
// With function_13bb40 / original conversion the plain guarded walk is 430/426. Keeping direction0
// inline with lighting_normalize_ordered gives 180/176, with length_sq3f 136/126. NOT kept: 126
// held as a patch needs the inverted scan, moved setup, pin and scale order and swapped product.
// 2191 B, 566 instructions, no padding. Branch displacement at +0x19, then base red XMM3 for XMM1,
// blend scheduling, axis and direction loads in the rotation and first scale products differ.
// Both shared square sums alone 526. On 126, color1 pointer throughout 359, named complementary
// weight after or before the clamps 287/356, primary term first or its weight first 126 each.
// Separate lightmap clamps with the descending normal sum and length_sq3f on direction0 reproduce 126.
// On 126, direct term / reflected product as scalars 284/368 either before or at each store, as a color
// 507/456 before or 252/497 at the stores. Product in either pin before weighting, weighted, doubled 454/523/536.
// Indexed scan 359, one flags word with shift inside / outside 138/561, type bool 142. Next row on use
// 589/569, end pointer 616/594, counted flags read 590. The 138 still has TEST EBX,EAX at +0x2b.
// On 126, vector3f_negate_ab on either turn 363, both 226. Rotation via function_x84d9e8 215,
// both angles named 126, second angle before the copy 130. scale_particle_vector_2b on the pair or
// all 193, last alone 126. Separate sine then cosine 126, cosine then sine 124 (2191 B, first +0x19).
// NOT kept: order. The 124 held as a patch needs the inverted scan, moved setup, pins and scales,
// swapped product and reversed trig order. Retail has FSIN first. Aligned differences rise from 78 to 81.
// On 126 / indexed 138 a per-channel helper with the full sum, product, direct term, weighted product
// or doubled product named gave 370/390/374/372/374 and 368/387/373/368/373. NOT kept: one-caller helper.
// On the guarded scan with FSIN first, grouped color factors 368, RGB product initializer 456
// (with a primary pointer 448 or preloaded channels 449). Reflected terms split at the pair,
// square or double in one scalar 368/126/288, at the square or double per channel 124/284,
// in a color 214/477. Group the direct term against a flat chain, pair, three scalars,
// interleaved or aggregate RGB product 345/126/124/499/453. Accumulate either way in each output
// with flat / paired factors 296/359. The 296 gets the three base registers and ADDSS pairs.
// On 296, common weight after / before / between pins 141/213/176. Copy then multiply 118,
// name or group the input 317/296, group both reflected products 212. With the common weight,
// group input / direct result 141/342 either way. One expression grouping both / direct term 287/110.
// Flat chain alone 232, named weight 155, in-place direct / pair / reflected / named direct
// 357/281/140/112, grouped direct with early / middle weight 420/386. Product per channel in a
// color / destination / base / lightmap 428/141/422/422. Term or factor first 232, stored sum 296.
// On 232 / 296, local row flags 224/321, indexed flags 223/158, shift on use 499/536 (0xd4080 395),
// direct query reads 169/108. memcpy for normal, lightmap or primary ties 232/110 on either sum.
// On 224, direction pointer 422, named sine and cosine 226, both angles 244, function_x84d9e8 311,
// early angle 256, vector3f_negate_ab on direction2 248, both 72. NOT kept: order. The 72 held as a
// patch needs the guarded do/while, moved input, pin and scale setup and reordered flat products.
// 2191 B, 566 instructions. Exit distance at +0x19, then the first red load versus the complement,
// rotation dot and cross loads, and the first product of each paired scale. No caller losses in preview.
// On 224, direct-only helper 224, pair / weighted / doubled helper 262 each or 181 with named weight.
// On 72, direct query or flag reads 314 each, both 98. Scale pointers 155, primary pointer 362,
// named trig 88, both angles 93. Scale direct into output / temp 569/498, direct stores first 322,
// vector3f_add_scaled from output / reflected color 562/534, preload RGB 315. 569 and 562 lose 0x3db00 and 0x3dfe0.
// On 72 / grouped 110 a separate input normalize, primary pin, whole first light or
// secondary blend 695/693, 691/693, 758/758, 847/848. Requiring expansion when an
// extra call remained gives 316/337, 72/110 and 319/110 for normalize, pin and blend.
// NOT kept: one-caller helpers. No byte match. Body unchanged.
// M3 lane GB r127 (20 compiled untried fast trials + 1 repro with 0xd4080 215 and all 11 matched peers 0x3db00,
// 0x3dfe0, 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70, 0x209520, 0x146320, 0x224550 and 0x13bb40 MATCH every run,
// 0 caveats; control 501 at 2189/2189 B, +0x2b, frame 0x28, 566/566 insns, aligned 305, masked 226; body unchanged):
// standalone on main (10 trials): existing `rotate_vector_146320` 504 (2189 B, 567/566); `color0` component-wise
// `*= scale0` 501 (same code; with LHS attenuation 501; with `rotate_vector_146320` 504; with `rotate_vector_146320`
// and inlined `scale1`/`scale2` 501); existing `interpolate_linear` on `color2` with `base * lightmap` 524 (2190 B,
// flat 535 at 2202 B, with `rotate_vector_146320` 508 at 2189 B), with `lightmap * base` 460 (2202 B, 569/566 insns,
// NOT kept: changes float grouping `* 2.0f` ahead of `* square` and lengthens body +13 B away from retail's 2189 B;
// with `rotate_vector_146320` 515 at 2198 B). On the held guarded-cursor 126 lead (repro 126 at 2191 B, 566/566 insns,
// aligned 78, masked 53; 10 trials): `rotate_vector_146320` 126 and `color0` component-wise `*= scale0` 126 (same code
// each); `interpolate_linear` `lightmap * base` 368 (2189 B; with `rotate_vector_146320` 368; plus `function_13bb40`
// and `color0 *=` 362) or `base * lightmap` 389 (2175 B; with `rotate_vector_146320` 389); `rotate_vector_146320` +
// `scale_particle_vector_2b` on `color1`/`color2` + `color0 *=` 195 (2189 B); reusing `primary` for `limited_lightmap`
// with `rotate_vector_146320` 400 (`lightmap * base`, 2189 B, 566/566 insns, masked 50, matching `cross_k` and `v->j`
// rows verbatim while shifting stack homes) / 149 (`base * lightmap`, 2189 B). Body unchanged at 501.
// F574 on the held 72, BGR stores with lightmap or base first 418/401. Scalar input pairs 221, reused pair 190,
// color pair 302/447. First angle named 82 (+0x301, 2189 B), second early 104, rotate_direction 88,
// rotate_vector_146320 92, scale_particle_vector_2b 248. Scaling the fields directly 574 loses 0x3db00 and 0x3dfe0.
// One complement after the clamps and grouped green and blue direct products recover the red load before the
// subtract and all three sums. Flat red 284, both red terms grouped 232, each red multiply grouped 79 (2191 B).
// Base first throughout 334, only red 408, only green and blue 409. Flat red with function_13bb40 90, named trig
// 106, axis pointer 92, either lighting_negate 304 (36 aligned differences in the rotation and red scales).
// Separate vector terms 267-496. Reuse first pin for lightmap or base 326/91, complement before or between pins
// 413/378, square before negating or between or after pins 284/515/391. Turn by radians alone on main 504.
// NOT kept: order. The 79 held as a patch still needs the guarded walk, moved inputs, pins and scales and
// product order. Exit distance differs at +0x19, then the dot and cross loads around fsin and both red scales.
// Entry predicate taking type, mask or bit 523 each. Block predicate by type or mask 528, local
// flags 529. Last matching row from the block 527, skipping empty blocks or enclosing the mask
// 592 each (0xd4080 397). The single indexed searches still test EBX before EAX.
// Through the second turn in one helper, starting at the pins or first turn 505 each. On the
// guarded walk with flat products 87 from the square or 83 from the first turn (2189 B, +0x301).
// With the shared weight and grouped red products, direction only 363, from limited colors 471,
// from the pins or square 84, from the first turn 301. The 84 reaches the rotation with just exit
// distances differing, then starts the dot at i instead of k.
// On this body / grouped blend, shape_dot_reverse or dot_11ea30 on the copied normal 528/245,
// shape_dot 501/238. For the two length scales or all colors, direction_scale or shape_scale3d
// 501/79 each. Both red channels still load before multiplying by the factor.
// On the first luminance and mapped samples, pin_unit, clamp_2e9e0 and clamp_11ea30
// 523/79, 505/302, 501/79. NOT kept: order. The 79 held as a patch still needs the guarded
// countdown, moved input, pin and scale setup, and different product order and grouping. The
// 83 also needs a one-caller helper. Neither improves the earlier 72.
// M3 lane 5 r324 (reduced-image screen with 0xd4080, 0x3db00 and 0x3dfe0, the last two MATCH each run; control 501 at
// +0x2b). On main: the first rotation's angle named like the second 504 (+0x19); the scan entry named (three uses) 523
// (2193 B); a named `1.0f - square` for the three color2 rows 505; a color2 pointer for the three rows 523 (2193 B); the
// adjusted colour brace-initialised from the lightmap plus the bias 573 (2152 B). Body unchanged.
// AC723. vector3f_assign on normal / final sums 521/503. Direct vector3f_scale alone / with
// final setter 535/445. NOT kept: combination held as a patch, both parts regress alone.
// Setter on base times lightmap / weighted / doubled 519/537/472, then vector3f_add_scaled 528.
// Full reflection as color3f initializer / fields 472/472. Weighted color doubled at uses /
// in place 537/450. Scale both factors / square only 540/518. Finish with vector3f_add_scaled /
// fog_color_add_scaled / pass scale result directly 514/514/514. Shared complement on in-place /
// full initializer 522/531, whole normal copy 440/543. NOT kept: copy raises caller to 413.
// On the guarded scan with reordered inputs, pins and scales and regrouped blend, descending
// dot with cross_out_11ea30 / cross3f_staged / vector_basis_cross / cross3f 558/558/558/558.
// Scale cosine / axis or add projection 358/550/317. Direction pointer at turn / copy or both
// pointers 329/425/329. Rotation helper taking trig pair / angle 250/250. With cross3f_staged,
// split dot 252, stepwise k to i with trig pair / angle 84/84, scale after cross / share
// axis k / step each row 325/307/165, cross_k_split_23de50 302. The 84 starts at k but
// forwards the stored component into the dot. Retail reads it back after loading the axis.
// First turn and negate helper 303. Second turn on vectors in degrees / radians from
// copy 442/394, negate 437/399, rotation 102/74, both turns in degrees 431.
// NOT kept: order, guarded countdown, grouping, field pointers or one-caller helpers.
// The 74 starts the dot on j instead of k and still differs on the normal and two red scales.
// The 74, 84 and 440 are held as patches.
// M3 lane GC r72 (25 compiled untried fast trials across 2 batches with 0xd4080 215 and all 11 matched peers 0x3db00,
// 0x3dfe0, 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70, 0x209520, 0x146320, 0x224550 and 0x13bb40 MATCH unless noted,
// 0 caveats; control 450 at 2189/2189 B, +0x2b, al=336, mk=208): on the 450 body: existing length_sq3f(&record->direction0)
// reaches 433 (-17, 2189/2189 B, +0x2b, al=335, mk=206, 0xd4080 215, 0 int3 padding, matching direction0's reload and
// x87 length verbatim; NOT kept, held lead: plain check confirms 433 and all 27 matched file peers plus 0x3db00/0x3dfe0
// but loses layout flipper 0x185be0 at score 2); normalize3d on direction0 / normal / both 528 / 521 / 529; length_sq3f on
// normal / both 521 / 476; dot3f on direction0 / both 532 / 528; normalize_inline on direction0 444 (al=350, mk=218);
// basis_dot_xzy on direction0 532; luminance pinned in place via lighting_pin / pin_real 452 / 452; pin_real on
// direction0.k alone 471, paired with length_sq3f(&record->direction0) 421 (NOT kept: pin_real alone regresses to 471 and
// al/mk worsen to 339/210); function_x84d9e8 539; rotate_vector_146320 ties 450 (and 433 with length_sq3f); lightmap * base
// in reflected initializer 480; inline scale1/scale2 453; paired scale1/scale2 468; function_13bb40 with length_sq3f 699
// (loses 0x3db00/0x3dfe0, 0xd4080 485). On the held retail-order + scale0 accumulation base (match-only diagnostics):
// reflected + vector3f_scale(2.0f) base*lm / lm*base 480 / 449; a file-local late-cross_i rotation helper on plain blend /
// reflected blend 371 (al=122, mk=67) / 476 (al=238, mk=82). Body unchanged at 450.
// Both bits of the indexed flags through test_bit 745 (0x3db00 and 0x3dfe0 lost). Query length via
// component_surface_length 450. contact_normalize on direction0 445 restores the three length
// slots but loads j, i, k. On the normal, projectile_normalize / function_29419d / function_206094 /
// function_184442 450/450/565/547. Stepped squares via function_2274f1 on the query / direction0 /
// both 514/531/448. function_294240 into the reflection or into color2 starting from the direct
// or reflected term 610/553/552. flock_add_direction into the reflection / color2 611/553.
// render_range_156b60 on all four samples 525, render_clamp_156b60 on the first luminance 452.
// particle_property_evaluate 445 stores value1c before remapping. Local result 529, paired scales 517.
// On the grouped 79, dot_11ea30 and cross_out_11ea30 with axis first, cosine first or two
// separate vector products 317/318/505. Axis first with flock_add_direction 318.
// render_range_156b60 / render_clamp_156b60 302/75. NOT kept: order. The 75 held as a patch
// needs the guarded countdown, moved inputs, square, pins and scales and changed product order
// and grouping. 2190 B, exit distance at +0x19, then the rotation starts at i instead of k.
// The first multiplies of direction0 and color1.red still differ.
// AC733. copy_vector on the normal restores the i, j, k x87 sum through FSTP ST(3): 414 at
// 2197 B in the full check, 0 lost. Held: copy_vector is an inline helper defined in another
// file, so it first moves to a shared header both files include.
// The second sum starts with j then k. The two lengths still use opposite slots.
// copy_vector on adjusted / primary / direction2 515/562/570. The latter two lose
// 0x3db00 and 0x3dfe0. magnitude3d on the copy 569 raises 0xd4080 to 413.
// particle_direction_squared_2b alone / with the transfer 518/418. function_227811
// on the local normal alone / with the transfer 518/418. function_1d3fc1 on direction0 /
// normal / both 528/521/529. function_1d24a1 on direction0 / query / both 532/518/522.
// Doubling via scale_particle_vector_2b / scale_vector_by_double / function_206096
// 524/584/519. function_206096 on paired / all sampled scales 570/570 loses both callers.
// Reflected vector3f 450. function_2922b3 on luminance / clipped k / both 452/523/506.
// Accumulated first / second / both luminances 525/525/450, on grouped 79 303/303/79.
// function_29c9ee / function_293133 on direction2 519/557, on grouped 79 285/347.
// The 285 reloads k and matches the first product, then schedules j before FSIN.
// On that blend a separate angle 284, copy_vector on the normal 516. Separate turn
// inputs and output with function_227811 and vector_basis_cross / function_25a131 /
// matrix_cross / cross3f_staged 249/300/249/249. NOT kept: order and one-caller helper.
// The 285 held as a patch needs the guarded countdown, moved inputs, pins and scales
// and regrouped color products. Both red scale multiplies still start with color loads.
// M3 lane 11 r242 (fast screen with 0xd4080 239, 0x3db00 and 0x3dfe0 MATCH each run; control 414 at 2197 B). Retail
// makes the third lighting call (scale2) before scaling colour 1 and computes `1.0f - (0.1f * length + 0.6f)` before the
// second luminance, keeping it in a stack slot across the last call. Forms (each a statement move, so match-only): scale1
// and scale2 both computed ahead of the two colour scalings 396 (2212 B: the scale1/scale2 block becomes retail's; the
// last call's clamp tail is still duplicated); that with the falloff named ahead of the second luminance and multiplied
// in after the call 321 (2193 B, no duplicated tail); the falloff as the product's left operand in place 396 (2212 B,
// same code as the first); the first form with the lightmap copy and the bias read ahead of the normal copy 521 (2201
// B); the second with that early copy 510 (2189 B). Body unchanged.
// M3 lane 8 r320 (reduced-image diff with 0xd4080, 0x3db00, 0x3dfe0, 0x117c80, 0x13b390, 0x30bf0, 0x170d70 and
// 0x224550; control 414). Earlier held lead rebuilt 74 (pad scan, diagnostic, 300 / 74 / 79). Natural text in retail's
// statement order (lightmap copy and bias first, lightmap pinned before base, square ahead of the pins, scale1 and
// scale2 both ahead of the two scalings, the falloff `1 - (0.1 * length + 0.6)` before the last call), the normal copied
// by assignment, normalize3d on both vectors, vector3f_negate_ab on the two directions and colour 2 as one expression
// per channel: 220 (pad scan, diagnostic, 213 to 387). On that, one change each: normal / direction0 through the
// ordered normalize 385 / 316; rotation through a wrapper 383; lightmap factor first 392; main's three-line scale0 146;
// falloff named 158; function value first 220; falloff accumulated (`scale0 = 1 - ...; scale0 *= ...; scale0 *= 1.4f`)
// 146, the same with a luminance local 146. On the accumulated 146: entry pointer in the scan 379; ordered normalize on
// normal / direction0 294 / 236; weight local 198; luminance clamped in the call 167; lighting_negate 297; rotation
// wrapper 364; copy_vector on the normal 507. The fast check of the 146: 2189 B, 0xd4080 239, 0x3db00 and 0x3dfe0
// MATCH. Main's statement order with the natural spellings 390; with any of the three scale0 spellings 385; + copy_vector
// 527; + the reflected record 519; + lighting_negate 443; + the luminance clamped in the call 387 (main's scale0 too:
// 387); + main's normalize spelling on normal / direction0 / both 458 / 525 / 532. The fast check of that 387: 2194 B
// and 0xd4080 239 -> 414. One change at a time on main (fast check, 0xd37f0 / 0xd4080): the normal copied by assignment
// 440 / 414; normalize3d 520 / 239; vector3f_negate_ab 517 / 239; colour 2 as one expression 521 / 239; the three
// without the copy 521 / 239; three with the copy 473, 522, 419 / 414 each. The copy is what moves 0xd4080, and
// nothing gains without it. Not kept: the 146 rests on four statement moves, the 387 costs 0xd4080; both held as
// patches. Body unchanged.
// M3 lane GB r161 (35 compiled untried fast trials across 4 batches with all 12 matched peers 0x3db00, 0x3dfe0,
// 0x117c80, 0x13b390, 0x30bf0, 0x170d70, 0x224550, 0xd1a30, 0xd1850, 0xd3630, 0xd47d0 and 0xd1e10 MATCH unless noted;
// plain confirmed 414 -> 390 at 2189/2189 B with all 27 matched peers in this file, callers, callees, 0x1c4590 and
// 0x24cf66 MATCH and 0xd4080 unchanged at 204): kept single-return `lighting_function` assigning `value =
// lighting_pin(value, 0.0f, 1.0f); value = (upper - lower) * value + lower;` (same single-exit form as matched
// `function_13bb90`, 414 -> 390, -24, exact 2189/2189 B; `if/else if` single-return and `0.0f > value` ternary tie
// 390; two-return `if/else if` 393; local `t` as `function_13bb40` ties 414). Other clean main-order trials (0xd4080
// 226 fast unless noted): `mask & flags` and shared 2-caller luminance helper with 0xd4080 tie 414; `pinned_real` on
// luminance ties 414, on direction0.k 409, on both 408, with `pinned_real` in `lighting_function` 407 (`2194 B`), and
// `lighting_function` + luminance `if/else if` + `pinned_real` direction0.k 389 (NOT kept: mixed subset, luminance
// `if/else if` alone regresses to 513 and with two-return `lighting_function` to 516); all three scalar clamps as
// `if/else if` 406; `normalize_inline` on both vectors 450; 3-use `inv_square` local 515; `function_x84d9e8` 542;
// in-place `*=` color scales 557 and `pinned_real` in `lighting_pin_color` 600 (both regress 0xd4080 and lose 0x3db00/
// 0x3dfe0). Match-pursuit trials on retail statement order (held as a patch, NOT kept: statement moves): rebuilt lead
// with `normalize3d` and accumulated `scale0` 432 (`ad=128`; `mask & flags` 432, `func`-LHS falloff 433, `x84d9e8`
// 486, `normalize_inline` on normal 517, in-place `*=` scales 566 losing callers); moving plain normal copy ahead of
// length + in-place luminance `if/else if` clamp 303 (`2189 B, ad=112`, `0xd4080` unchanged; with `copy_vector` 366,
// `pinned_real` in `lighting_function` 318, color1 pointer 318, k-j-i rotation diagnostic 383 at `ad=109`, hoisted
// `type_mask` 568).
// M3 lane 2 r234 (reduced-image screens with 0xd4080 226, 0x3db00, 0x3dfe0, 0x117c80, 0x13b390, 0x170d70 and 0x30bf0
// MATCH unless given; control 390, 573 rows against retail's 566 with 220 that do not pair when the two listings are
// aligned). All on retail's statement order, so match-only, none matched: lane 8 r320's natural text rebuilt on this
// tree 370 (79 rows unpaired); with one pin local shared by the first pin and the lightmap pin 149 (2189 B, first
// difference +0x2b, 64 unpaired); on that: main's ordered normalize on the normal, grouped 404 / ungrouped 479, on the
// unshared text 368; the scan's element named once 171; the three aggregate copies through the shared copy helper 569
// (2175 B: the record changes register and 0x3db00 8, 0x3dfe0 14, 0xd4080 491), without the normal's copy 571; a
// pointer local for the first direction (call, negate, copy) 183; the base pins as three scalar locals 280 (2191 B);
// main's in-place negate helper on both directions 358 (2196 B); a pointer local for colour 1 used for its copy and
// its scaling 139 (2189 B, 47 unpaired: 521 of 566 rows pair). On the 139: the scan's element named 369; scalar base
// pins 136 (48 unpaired); the first-direction pointer 362; colour 1 read through the pointer in the blend 397; the
// blend products lightmap-first 144 (2194 B); the base-times-lightmap product parenthesised 350; the base pin record
// declared first 139 (same code). Left on the 139: the scan's `test` operands, the two pin groups' registers exchanged
// (retail keeps the base pins in XMM1/XMM3/XMM2 and leaves the lightmap green and blue in their stack cells), the
// first component's operand order in the colour-1 and colour-2 scalings and in direction 0's normalize, three
// rotation rows and the second curve's result store. The one added pointer local moved the normal's store order, the
// first normalize's square order and part of the rotation together: those rows follow symbol numbering, not the text.
// Body unchanged.
// M3 lane 16 r275 (reduced-image screens with 0xd4080 226 and 0x3db00, 0x3dfe0, 0x117c80, 0x13b390, 0x170d70 and
// 0x30bf0 MATCH each run; control 390). All on lane 2 r234's retail-order 139 (rebuilt here: 139, 47 rows unpaired, 26
// with registers masked), so match-only, none matched. The pin groups: retail multiplies INTO the base pins (they take
// XMM1/XMM3/XMM2 and the second lightmap pin's green and blue stay in stack cells) and a product's destination is the
// operand written second, so the blend products are lightmap-first: on the 139 that gives 144 (2194 B) with both pin
// groups and every blend row but one retail's (18 rows unpaired with registers masked), but the shared pin local then
// has 20 references and packs below the normal and the adjusted colour, where retail's order is normal, adjusted, pin
// local. A second colour local for the lightmap pin (12 + 8 references, sharing the first pin local's cells) restores
// retail's frame and its second pin group: 365 lightmap-first (the same 365 in check.py --fast), 167 base-first. In
// those the three blend sums put the product first; retail does so for red only and puts `color1 * (1 - square)`
// first for green and blue. Operand ranks read for the blend: the shared complement is a compiler temporary ranking
// 0x1fb40 on the 139 (above the colour-1 red load at 0x14008, so red multiplies complement-first, the one blend row
// the 139 misses) and 0x10340 on every other form whatever the symbol count (below the products, so green and blue
// sum product-first). Retail's three orders together need it between about 0x11520 and 0x14008, the ranks of locals
// first named after the blue pin (the second angle and the luminance rank 0x11840 and 0x11860). Function-level symbols
// take numbers up to 31 in order of first naming, the pin pieces fill what is left of those and the rest start at 193.
// Forms on the 139 unless given: complement named ahead of the blend 209 (it ranks 0x10320, numbered ahead of the pin
// pieces), with the separate pin local 182, with the shared local and lightmap-first products 393; separate pin local
// with the products base-first and the complement named 360; the three products named ahead of a named complement 292,
// ahead of the written-out complement 351; the colour-1 term through vector3f_scale into a local, separate / shared
// pin local / through `&record->color1` 504 / 515 / 515 (2211 to 2220 B); one to seven unused locals as a numbering
// scan (diagnostic) 152 to 167 on the 139, 183 to 355 with the complement named, 348 to 366 on the separate-local
// form (the red load's rank moves with period 8, the complement's does not). Left on the separate-local form
// besides the blend sums: the scan's `test` operands, the normal copy's store order against the x87 sum, `fsin`'s
// place, the rotation rows and the second curve's result store. Body unchanged.
// M3 lane 15 r242 (reduced-image screen with 0x3db00, 0x3dfe0, 0x117c80, 0x13b390, 0x170d70 and 0x30bf0, MATCH unless
// given, and 0xd4080 226; control 390 at 2189 B), each on main's statement order: the second luminance in its own local
// instead of reusing the first 392; the first turn's angle named where it is computed, just ahead of the 0x117c80 call
// 392; the scan's element named once for both flag tests and the pick 393; the first colour pinned straight into the
// record with no local 638 (2112 B; 0x3db00 8, 0x3dfe0 14, 0xd4080 491); the scan's flags read once into a `dword` 516.
// Body unchanged.
// M3 lane AO r18 (reduced-image screens with 0xd4080 226 and 0x3db00, 0x3dfe0 and 0x117c80 MATCH each run; control
// 390). Retail stores the first luminance before its clamp and overwrites it in the two bound arms (ours stores in
// each arm): the clamp as its own `luminance = lighting_pin(...)` statement ahead of the curve call 389, as an if /
// else-if pair 389 (lead, under the bar). The attenuation named ahead of the second luminance 412 (2175 B); `length`,
// `square` or `normal` renamed 390 each (same code); direction2 through vector3f_negate_ab from direction1 586 (2155
// B); an early `return false` with a final `return true` 573 (2171 B); the scan's mask written ahead of the flags 390
// (same code: the `test` operands stay), the scan's general bit tested first 556 (2192 B). Body unchanged.
// M3 lane AO r20 (reduced-image screens with 0xd4080 226 and 0x3db00, 0x3dfe0 and 0x117c80 MATCH unless given; control
// 390). Read: retail's length and the normalize's root take each other's homes (the length gets the dead stack
// argument's cell, the root [esp+0x10]); retail keeps the first two curve results in a stack cell across the next curve
// call and scales both colours after it, and forms the falloff ahead of the second luminance. Forms: the normalize
// inline's root renamed 390 (same code); the length read back from the record after its store 525; the record's
// length field read at each use 569 (2173 B; 0x3db00 8, 0x3dfe0 14, 0xd4080 491); the adjusted colour built as
// lightmap plus bias with no copy 550 (2152 B); the bias read from the parameters at each use 552 (2165 B); the scan's
// tests with `!= 0` and the pick as `entries + i` 390 (same code); the type bit as a shift of the flags 567 (2197 B,
// 0xd4080 400); the second rotation's sine and cosine as the float library calls 526 (2174 B); the curve's range step
// as its own inline taking the evaluated value (two-step curve) 390 (same code). Body unchanged.
// M3 lane 1 r262 (reduced-image screens with 0xd4080 226 and 0x3db00, 0x3dfe0, 0x117c80, 0x13b390, 0x170d70 and
// 0x30bf0 MATCH unless given; control 390 at 2189 B). New lever, from 0x281b60's match: a file-local inline helper
// written as a statement macro, so its expansions carry no parameter copies. The colour pin helper as a statement
// macro 385 (2189 B; 0xd4080 221 at 1871 B: a lead under the bar on both); the negate helper as one 580 (2170 B;
// 0x3db00 8, 0x3dfe0 14, 0xd4080 494); both 578 (2172 B; 0x3db00 8, 0x3dfe0 14, 0xd4080 495); the curve helper as one
// that takes the result's name (the three scales declared ahead of their expansions) 508 (2189 B); that with the
// colour pin macro 516 (0xd4080 221). The retail-order tree with one pin local shared by the first pin and the
// lightmap pin, rebuilt on this tree, is still 149 at +0x2b (2189 B; match-only, its statements are moved); on it
// the colour pin macro 286 (2199 B; 0xd4080 221), and that with the negate macro (used by 0xd4080 only there) 286
// (2199 B; 0xd4080 222 at 1872 B). Body unchanged.
// M3 lane 1 r263 (fast screens with 0xd4080 226; control 390 at 2189 B). Forms: the entry array named ahead of the scan
// and indexed in it 546 (first +0x0; 0xd4080 402 at 1871 B); the entry's flags named in the scan 516 (re-measured);
// the length, the lightmap copy and the bias read ahead of the normal copy 523 (2171 B); the bias read ahead of the
// lightmap copy 390 (same code); the second turn's sine and cosine named where computed 394. Body unchanged.
// M3 lane 1 r264 (fast screens with 0xd4080 226 and 0x3db00, 0x3dfe0 and 0x117c80 MATCH unless given; control 390).
// The ordered normalize helper as a statement macro at both uses 477 (2173 B); the doubled reflection built straight
// into the record's colour 2 and the colour-1 term added in place 594 (2217 B; 0x3db00 8, 0x3dfe0 14, 0xd4080 491); the
// query cast at both uses with no normal-pointer local 392; the block parameter as a pointer to const 390 (same code);
// both degree-to-radian products constant first 390 (same code). Body unchanged.
// M3 lane GA r177 (12 compiled untried fast trials with 0xd4080 226 and all 8 matched peers 0x3db00, 0x3dfe0,
// 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70 and 0x224550 MATCH every run; control 390 at 2189/2189 B, +0x19):
// kept existing length_sq3f(&record->direction0) reaching 375 (-15, 2172/2189 B, 566/566 insns, frame 0x28, full
// check confirmed 375 with 0 lost, 0xd4080 unchanged at 204 and 0x41640/0x1c4590/0x24cf66 MATCH). Other trials on 390:
// s_lighting_parameter_block::operator[], plain inline on the four file helpers, out-first color pin helper, and typed
// header struct in lighting_function all tie 390 (same code); length_sq3f + block operator[] ties 375; scale0 accumulation 410 (2175 B); normalize3d on direction0 437 / both 456; by-value
// inline scalar pin 475; length_sq3f on both 526; retail-order match-pursuit with block operator[], two-step curve
// remap and luminance helper 305 (2193 B).
// M3 lane GB r182 (21 compiled untried fast trials across 2 batches with 0xd4080 226 and all 8 matched peers 0x3db00,
// 0x3dfe0, 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70 and 0x224550 MATCH every run, 0 caveats on 0xd37f0; control
// 375 at 2172/2189 B, +0x19, al=315, mk=190; body unchanged): on the 375 base: `luminance = lighting_pin(luminance,
// 0.0f, 1.0f)` statement 374 (`2173 B`, -1 under bar); attenuation LHS, `1.4f` first in `scale0`, unsigned `1u <<`
// scan mask, and component-wise `color0 *= scale0` all tie 375 (same code); direct `color2` formula without `reflected`
// 416 (lightmap-first, `2189 B`) / 531 (base-first, `2175 B`); `vector3f_add_scaled` on `color2` 443; two-return
// `lighting_function` + `luminance` pin statement 516 (`2189 B`); `dot3f`, `basis_dot_xzy` and `dot3f_kij` on `normal`
// 526 / 527 / 547; `lightmap * base` in `reflected` 539; `function_x84d9e8` 566. Match-pursuit on retail order with
// scoped `primary`/`limited_lightmap` and two-return `lighting_function` (held as a patch, match-only): with
// `normalize3d` on both `normal` and `direction0` reaches `507` at `2189/2189 B` with `al=78, mk=47` (188-insn
// direction2-through-scale2 run and 66-insn scale0 tail verbatim; left only `test` order, normal copy `mov ecx, edi`,
// `color1` copy reg, base-pin/blend ranks, 5 rotation lines and red scale operand order); with `lighting_normalize_ordered`
// + `length_sq3f` 510..519 (`al=118..129, mk=76..94`). Body unchanged at 375.
// M3 lane GA r186 (22 untried compiled fast trials across 3 batches with 0xd4080 226 and all 8 matched peers 0x3db00,
// 0x3dfe0, 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70 and 0x224550 MATCH unless noted, 0 caveats on 0xd37f0;
// control 375 at 2172/2189 B, +0x19; body unchanged): on the 375 base: RGB luminance sum order and `(j*j+k*k)+i*i`
// normal square order tie 375 (`2172 B`, same code); `vector3f_assign` on `reflected` 383 (`2169 B`), on `color2`
// 556 (`2161 B`), on both 551 (`2164 B`); `point_offset_along_vector` on `color2` 443 (`2172 B`); `pinned_real` on
// `direction0.k` and `luminance` 444 (`2176 B`); `normalize_inline` on `direction0` 447 (`2189 B`), both 456 (`2189
// B`), `normal` 529 (`2175 B`); `vector3f_scale` + `vector3f_add` on `color2` 455 (`2175 B`); `vector3f_negate_ab` on
// `direction1`/`direction2` 464 (`2173 B`); constant `-0.75f` store on `direction0.k` 519 (`2142 B`); inlining
// `scale1`/`scale2`/`scale0` calls directly into `vector3f_scale` 529 (`2166 B`, + `point_offset_along_vector` 535);
// copy + `lighting_negate` on `direction0` 543 (`2207 B`, 0xd4080 402); guarded `dword mask = 1 << (type + 1)` 549
// both mask-first and flags-first (`2189 B`, flips `test eax, ebx` verbatim but adds a second `count > 0` check),
// unguarded 558 (`2189 B`); `normal = *input_normal` 554 (`2173 B`, 0xd4080 413); two-step `vector3f_scale` on
// `reflected` (`square` then `2.0f`) 558 (`2162 B`); `copy_vector` on `adjusted`, `color1` and `direction2` 584
// (`2160 B`, 0x3db00/0x3dfe0 lost, 0xd4080 491). Body unchanged at 375.
// M3 lane GB r189 (21 untried compiled fast trials across 2 batches with 0xd4080 226 unless noted and all 9 matched
// peers 0x3db00, 0x3dfe0, 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70, 0x224550 and 0x146320 MATCH every run, 0
// caveats on 0xd37f0; control 375 at 2172/2189 B, +0x19, al=315, mk=190; body unchanged): on the 375 base (16):
// existing `pin_real(&luminance, 0.0f, 1.0f)` 374 (`2173 B`, -1 under bar, NOT kept); `pinned_real` on `luminance`,
// `scale_particle_vector_2b` on `reflected`, and `pin_real` inside `lighting_function` all tie 375 (`2172 B`, same
// code); `rotate_vector_146320` 382 (`2171 B`); `real_point3d_set` on `reflected` 383 (`2169 B`); `scale_particle_vector_2b`
// on `color1`/`color2`/`color0` 403 (`2162 B`); `pin_real` on `direction0.k` 407 (`2176 B`) / both 406 (`2189 B`);
// `pinned_real` on `direction0.k` 442 (`2189 B`); `particle_direction_squared_2b` on `direction0` 448 (`2189 B`), on
// `normal` 547 (`2161 B`, same for `particle_vector_squared_2b`); `interpolate_linear` on `color2` 533 (`2173 B`);
// `scale_vector_by_double` on `reflected` 561 (`2209 B`); `short i` scan counter 570 (`2204 B`, 0xd4080 400). On
// retail-order match-pursuit with shared pin local and `color1` pointer (5, NOT kept: match-only): `normalize3d`
// baseline 350 (`2189 B, al=110`), + `pin_real(&luminance, 0.0f, 1.0f)` 351 (`al=107`), + `lighting_normalize_ordered`
// with `length_sq3f(&record->direction0)` 240 (`2189 B`), lightmap-first + `pin_real` 261 (`2191 B, 566/566, al=85,
// mk=59`), without `color1` pointer + `pin_real` 368 (`2195 B`). Body unchanged at 375.
// M3 lane GA r192 (20 untried compiled fast trials across 2 batches with 0xd4080 226 unless noted and all 9 matched
// peers 0x3db00, 0x3dfe0, 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70, 0x224550 and 0x146320 MATCH unless noted,
// 0 caveats on 0xd37f0; control 375 at 2172/2189 B, +0x19; body unchanged): on the 375 base (16): `pin_real` on both
// `luminance` and `lighting_function` 374 (`2173 B`, -1 under bar, NOT kept); LHS `(1 << (type + 1)) & flags` ties
// 375 (`2172 B`, same code); dropping `input_normal` local 377 (`2172 B`); `vector3f_add_scaled` on `color2` 443
// (`2172 B`); `normalize3d` on both `normal` and `direction0` 456 (`2175 B`), on `normal` only 526 (`2189 B`);
// `dot3f_kij` on `direction0` 464 (`2167 B`), on `normal` 547 (`2161 B`); `dot3f` and `length_sq3f` on `normal` 526
// each (`2189 B`), `basis_dot_xzy` on `normal` 527 (`2189 B`); `count`-guarded `mask` (LHS or RHS) 540 (`2189 B`,
// flips `test eax, ebx` verbatim while adding a second `count > 0` branch); `function_x84d9e8` 566 (`2154 B`);
// `vector3f_negate_ab` on `direction2` alone 590 (`2150 B`, `0xd4080` 491, loses `0x3db00`/`0x3dfe0`); direct pin
// into `record->color1` 649 (`2102 B`, `0xd4080` 491, loses `0x3db00`/`0x3dfe0`). Clean retail-order match-pursuit
// without field pointers (4, NOT kept: order): plain scan + direct blend + `copy_vector` 390 (`2195 B, al=224`),
// `count`-guarded `mask` with direct blend / reflected + struct normal / reflected + `copy_vector` 529 / 538 / 540
// (`2206`/`2189`/`2189 B`). Body unchanged at 375.
// AC795. The 0x28 frame and 566 rows agree. First +0x19 is the exit displacement. The second pins and scale1
// spill differ. Earlier order with normalize3d on the copy, a color1 pointer, shared pin output and separate
// luminance assignment 218 (2189 B, +0x2b), pin_real 250, both unchanged by one scale0 expression, pin in call 272.
// NOT kept (order, pointer and reused pin). On 375 a default bitfield, paired angle and scale records,
// interpolate_real on the remaps and vector3f_scale inside lighting_normalize_ordered all tie 375. vehicle_dot on
// the normal 530. RGB vector3f_assign 578, copying then pin_real 624. particle_clamp_175430 on RGB / remaps /
// luminance / direction0.k 587/375/375/437, control_pitch_pin on RGB / direction0.k / remaps 585/420/375.
// The 587 gets TEST EAX,EBX but grows the frame to 0x2c. The 587, 585 and 624 lose 0x3db00 and 0x3dfe0.
// Clamped argument to interpolate_real via lighting_pin / pinned_real 375/375, on 218 316/335 (the first scale
// still spills before the header test). On 218 vector3f_scale in the normalizer 227, map-first products 236
// (right pins but +0x18/1c). On 316 separate pin outputs and no color1 pointer 197 (2186 B plus 3 pad), original
// normalizer 339, also copy_vector 484. NOT kept (normal and statement order).
// On 197 original remap / function_13bb40 / map-first blend 287/282/330. The latter two together 232
// (2193 B, map at +0x30/34 and both scale1 stores on the right paths, base red and green swapped registers),
// restoring normal copy and normalization 519. NOT kept (order). Body unchanged at 375.
// M3 lane GB r195 (16 untried compiled fast trials with 0xd4080 226 and all 9 matched peers 0x3db00, 0x3dfe0,
// 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70, 0x224550 and 0x146320 MATCH every run, 0 caveats on 0xd37f0;
// control 375 at 2172/2189 B, +0x19; body unchanged): on the 375 base (12): `i*i + (k*k + j*j)` normal square,
// `s_effect_color_query` normal union, component-wise `reflected` assignment, a 2-caller inline luminance helper
// shared with `0xd4080`, and `scale_particle_vector_2b` on `color0` alone all tie 375 (`2172 B`, same code);
// `k*k + (j*j + i*i)` (`i,j,k` x87 sum) and `(i*i + k*k) + j*j` (`k,i,j` x87 sum) tie 375 (`2172 B`); `scale0`
// attenuation accumulation 395 (`2165 B`); `scale_particle_vector_2b` on `color1`/`color2` only 403 (`2162 B`);
// `if/else if` clamp on `direction0.k` 475 (`2172 B`); split `if/else if` scan 526 (`2169 B`); `s_tag_array` block
// view 528 (`2168 B`). On retail-order match-pursuit with `color1` pointer, `length_sq3f` on `direction0`, `pin_real`
// on `luminance` and single-return `lighting_function` (4, NOT kept: match-only): shared pin `base * lightmap` 222
// (`2189 B`, same 222 with the 2-caller luminance helper), shared pin `lightmap * base` 379 (`2190 B`), separate
// `limited_lightmap` `lightmap * base` 253 (`2197 B`). Body unchanged at 375.
// M3 lane 16 r294 (fast screens with 0x3db00, 0x3dfe0, 0xd1e10, 0x117c80, 0x13b390, 0x30bf0, 0x170d70 and 0x224550
// MATCH and 0xd4080 unchanged unless named; control 375 at 2172 B, +0x19): `length * length` written at each use in
// place of the named square 429 (2173 B); the second luminance in its own local 377; direction 1 or direction 2
// negated in place through vector3f_negate_ab 486 each (2169 B); the last scale with the falloff as the left factor,
// the order retail computes it in, 375 (same code: the call is still made first); colour 1 and direction 2 copied
// through copy_vector 586 (2159 B, 0x3db00 and 0x3dfe0 lost). Body unchanged.
// @retail 0xd37f0
bool function_d37f0(long type, s_effect_color_query const *query, s_lighting_parameter_block *block,
	s_lighting_record *record, color3f const *base, color3f const *lightmap)
{
	s_lighting_parameters *parameters = NULL;
	bool result = false;
	for (long i = 0; i < block->count; i++)
	{
		if ((block->entries[i].flags & (1 << (type + 1))) || (block->entries[i].flags & 1))
			parameters = &block->entries[i];
	}
	if (parameters)
	{
		vector3f const *input_normal = (vector3f const *)query;
		vector3f normal;
		copy_vector(&normal, input_normal);
		real length = magnitude3d(input_normal);
		record->length = length;
		lighting_normalize_ordered(&normal, (normal.k * normal.k + normal.j * normal.j) + normal.i * normal.i);
		color3f adjusted = *lightmap;
		real bias = parameters->bias;
		adjusted.red += bias;
		adjusted.green += bias;
		adjusted.blue += bias;
		color3f primary;
		lighting_pin_color(&adjusted, &parameters->lower1, &parameters->upper1, &primary);
		record->color1 = primary;
		function_117c80(&normal, &record->direction1, parameters->angle1 * 0.01745329238474369f);
		lighting_negate(&record->direction1);
		color3f limited_base;
		color3f limited_lightmap;
		lighting_pin_color(base, &parameters->lower_base, &parameters->upper_base, &limited_base);
		lighting_pin_color(&adjusted, &parameters->lower2, &parameters->upper2, &limited_lightmap);
		real square = length * length;
		color3f reflected =
		{
			(limited_base.red * limited_lightmap.red) * square,
			(limited_base.green * limited_lightmap.green) * square,
			(limited_base.blue * limited_lightmap.blue) * square
		};
		vector3f_scale((vector3f *)&reflected, 2.0f, (vector3f *)&reflected);
		record->color2.red = reflected.red + record->color1.red * (1.0f - square);
		record->color2.green = reflected.green + record->color1.green * (1.0f - square);
		record->color2.blue = reflected.blue + record->color1.blue * (1.0f - square);
		record->direction2 = record->direction1;
		lighting_negate(&record->direction2);
		real angle = parameters->angle2 * 0.01745329238474369f;
		rotate_vector_170d70(&record->direction2, g_4687b0, (real)sin(angle), (real)cos(angle));
		lighting_pin_color(&adjusted, &parameters->lower0, &parameters->upper0, &record->color0);
		vector3f_negate_ab(&normal, &record->direction0);
		if (record->direction0.k > -0.75f)
		{
			record->direction0.k = lighting_pin(record->direction0.k, -1.0f, -0.75f);
			lighting_normalize_ordered(&record->direction0, length_sq3f(&record->direction0));
		}
		real luminance = 2.0f * (0.11f * lightmap->blue + 0.59f * lightmap->green + 0.3f * lightmap->red);
		record->value1c = lighting_function(&parameters->value1c, lighting_pin(luminance, 0.0f, 1.0f));
		real scale1 = lighting_function(&parameters->scale1, length);
		vector3f_scale((vector3f *)&record->color1, scale1, (vector3f *)&record->color1);
		real scale2 = lighting_function(&parameters->scale2, length);
		vector3f_scale((vector3f *)&record->color2, scale2, (vector3f *)&record->color2);
		luminance = 0.114f * adjusted.blue + 0.587f * adjusted.green + 0.299f * adjusted.red;
		real scale0 = (lighting_function(&parameters->scale0, luminance) * (1.0f - (0.1f * length + 0.6f))) * 1.4f;
		vector3f_scale((vector3f *)&record->color0, scale0, (vector3f *)&record->color0);
		result = true;
	}
	return result;
}

real g_467484 = 15.0f;
real g_467494 = 5.0f;
real function_30bf0(vector3f *vector);

void rotate_vector_146320(vector3f *v, vector3f const *axis, real sine, real cosine); /* inline in src/unknown_146240.cpp */

// The one-use locals, the two copies of the turn angle and the order of the early square are match-only.
// @retail 0xd4080
void function_d4080(long type, s_effect_color_query const *query, long flag, s_lighting_record *record)
{
	long const *const flag_reference = &flag;
	long flag_value = *flag_reference;
	(void)flag_value;
	byte *context = (byte *)g_4e0350;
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
		block = (s_lighting_parameter_block *)g_4e3b44[tag_index & 0xffff].bytes;
	else
		block = (s_lighting_parameter_block *)g_4e3b44[*(long *)((byte *)g_4e034c + 0x184) & 0xffff].bytes;
	bool found = block && function_d37f0(type, query, block, record, &base, &lightmap);
	if (!found)
	{
		color3f *color1 = &record->color1;
		*color1 = lightmap;
		function_117c80(&normal, &record->direction1, g_467484);
		lighting_negate(&record->direction1);
		real square = length * length;
		color3f limited = base;
		limited.red = lighting_pin(limited.red, 0.25, 0.75);
		limited.green = lighting_pin(limited.green, 0.25, 0.75);
		limited.blue = lighting_pin(limited.blue, 0.25, 0.75);
		record->color2.red = pinned_real((lightmap.red * limited.red) * 2.0f, 0.0f, 1.0f);
		record->color2.green = pinned_real((lightmap.green * limited.green) * 2.0f, 0.0f, 1.0f);
		record->color2.blue = pinned_real((lightmap.blue * limited.blue) * 2.0f, 0.0f, 1.0f);
		record->color2.red = record->color2.red > 0.0f ? record->color2.red : 0.0f;
		record->color2.green = record->color2.green > 0.0f ? record->color2.green : 0.0f;
		record->color2.blue = record->color2.blue > 0.0f ? record->color2.blue : 0.0f;
		record->color2.red = (1.0f - square) * record->color1.red + record->color2.red * square;
		record->color2.green = (1.0f - square) * record->color1.green + record->color2.green * square;
		record->color2.blue = (1.0f - square) * record->color1.blue + record->color2.blue * square;
		record->direction2 = record->direction1;
		lighting_negate(&record->direction2);
		rotate_vector_146320(&record->direction2, g_4687b0, (real)sin(g_467494 * 0.01745329238474369f), (real)cos(g_467494 * 0.01745329238474369f));
		record->color0 = lightmap;
		vector3f_negate_ab(&normal, &record->direction0);
		record->direction0.k *= 2.0f;
		function_30bf0(&record->direction0);
		real brightness = 1.18f;
		real luminance = 0.114f * lightmap.blue + 0.587f * lightmap.green + 0.299f * lightmap.red;
		if (!mobile)
			brightness = 0.75f;
		real response = (brightness - 0.7f) * luminance + 0.7f;
		real scale0 = (1.0f - (0.1f * length + 0.6f)) * response;
		vector3f_scale((vector3f *)&record->color0, scale0, (vector3f *)&record->color0);
		real delta = 0.05f * length;
		vector3f_scale((vector3f *)&record->color1, delta + 0.4f, (vector3f *)&record->color1);
		real scale2 = 0.4f - delta;
		vector3f_scale((vector3f *)&record->color2, scale2, (vector3f *)&record->color2);
		record->value1c = 1.0f;
	}
	record->color1.red = lighting_pin(record->color1.red, 0.0f, 1.0f);
	record->color1.green = lighting_pin(record->color1.green, 0.0f, 1.0f);
	record->color1.blue = lighting_pin(record->color1.blue, 0.0f, 1.0f);
	record->color2.red = lighting_pin(record->color2.red, 0.0f, 1.0f);
	record->color2.green = lighting_pin(record->color2.green, 0.0f, 1.0f);
	record->color2.blue = lighting_pin(record->color2.blue, 0.0f, 1.0f);
	record->color0.red = lighting_pin(record->color0.red, 0.0f, 1.0f);
	record->color0.green = lighting_pin(record->color0.green, 0.0f, 1.0f);
	record->color0.blue = lighting_pin(record->color0.blue, 0.0f, 1.0f);
}

#undef lighting_pin

#include "unknown_03bcb0.h"

PRIVATE inline D3DTexture *surface_bitmap_cached(s_bitmap_data *bitmap)
{
    s_bitmap_predict_view *view = (s_bitmap_predict_view *)bitmap;
    D3DTexture *texture = NULL;
    if (view->last_frame > g_4e6488)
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
            texture = function_12ce00(bitmap, flags, bias);
    }
    return texture;
}

// @retail 0xd15e0
D3DTexture *function_d15e0(s_bitmap_data *bitmap, real bias)
{
    return surface_bitmap_texture(bitmap, 0, bias);
}

// @retail 0xd1630
D3DTexture *function_d1630(s_bitmap_data *bitmap)
{
    return surface_bitmap_texture(bitmap, 6, 0.0f);
}

// @retail 0xd1680
D3DTexture *function_d1680(s_bitmap_data *bitmap)
{
    return surface_bitmap_texture(bitmap, 4, 0.0f);
}

struct s_type_7ba8e9;
struct s_bitmap_view;
struct D3DSurface;
s_type_7ba8e9 *function_137550(long group_index, short bitmap_index);
D3DTexture *function_12360(s_bitmap_view *bitmap, real bias);
D3DTexture *function_1cfb0(s_bitmap_view *bitmap);
bool __stdcall function_1d2f0(D3DSurface *surface, byte *bitmap);
dword function_1362b0(s_type_7ba8e9 const *bitmap, point2f const *uv, real detail);
dword function_015cd0(long index, dword entry);

// @retail 0xd2f90
long function_d2f90(long flags, short bitmap_index, long palette_index, real u, real v, color3f *out)
{
    long result = 1;
    byte temporary[0x74];
    if (g_4e0344 && g_4e0344->count > 0)
    {
        byte *bsp = (byte *)g_4e0344->locations;
        if (*(long *)(bsp + 0x1c) != NONE)
        {
            s_bitmap_data *bitmap = (s_bitmap_data *)function_137550(*(long *)(bsp + 0x1c), bitmap_index);
            if ((flags & 2) && bitmap && !function_d1680(bitmap))
                function_1cfb0((s_bitmap_view *)bitmap);
            if (bitmap)
            {
                if (!function_d15e0(bitmap, 0.0f))
                {
                    if (!*(void **)((byte *)bitmap + 0x54))
                    {
                        function_12360((s_bitmap_view *)bitmap, 0.0f);
                        result = 1;
                    }
                    else
                        result = 0;
                }
                else if (function_d1680(bitmap))
                    result = 0;
                else
                {
                    function_d1630(bitmap);
                    if (function_1d2f0((D3DSurface *)function_d15e0(bitmap, 0.0f), temporary))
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
                dword pixel = function_1362b0((s_type_7ba8e9 const *)bitmap, &uv, 1.0f);
                if (*(short *)((byte *)bitmap + 0xc) == 0x12)
                    pixel = function_015cd0(palette_index, pixel);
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

// @retail 0xd30d0
bool function_d30d0(long tag, long flags, real u, real v, color3f *out)
{
    bool result = true;
    byte temporary[0x74];
    s_bitmap_data *sample_bitmap = NULL;
    s_bitmap_data *bitmap = NULL;
    if (tag != NONE)
    {
        byte *definition = g_4e3b44[tag & 0xffff].bytes;
        if (definition && *(long *)(definition + 0x44) > 0)
            bitmap = *(s_bitmap_data **)(definition + 0x48);
    }
    if ((flags & 2) && bitmap && !function_d1680(bitmap))
        function_1cfb0((s_bitmap_view *)bitmap);
    if (bitmap)
    {
        if (!function_d15e0(bitmap, 0.0f))
        {
            if (*(void **)((byte *)bitmap + 0x54))
                sample_bitmap = bitmap;
            else
                function_12360((s_bitmap_view *)bitmap, 0.0f);
        }
        else if (function_1d2f0((D3DSurface *)function_d15e0(bitmap, 0.0f), temporary))
            sample_bitmap = (s_bitmap_data *)temporary;
    }
    if (sample_bitmap)
    {
        point2f uv = { u, v };
        unpack_color3f(function_1362b0((s_type_7ba8e9 const *)sample_bitmap, &uv, 1.0f), out);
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

struct s_33a0b_default
{
    dword unknown0;
    vector3f vector;
};
extern s_33a0b_default *g_4686d4;
extern color3f *g_468714;

/* an instance's or cluster's lightmap bitmap (4 bytes) */
struct s_d16d0_bitmap_entry
{
    short bitmap_index;
    char palette_index;
    byte unknown3;
};

// @retail 0xd16d0
bool function_d16d0(s_structure_lightmap_triangle const *triangle, color3f *out, real *weight)
{
    bool result = false;
    /* never assigned: retail hands back whatever this slot holds (the one
       caller ignores it) */
    real sample_weight;
    if (*(long const *)triangle->unknown08 == NONE)
    {
        s_mesh *mesh = NULL;
        if (function_d1d70(triangle, &mesh))
        {
            byte *bsp = (byte *)g_4e0344->locations;
            long index = triangle->instance_index;
            real v = 0.0f, u = 0.0f;
            long palette_index;
            long bitmap_index;
            if (index != NONE)
            {
                s_d16d0_bitmap_entry const *entry = &(*(s_d16d0_bitmap_entry const **)(bsp + 0x4c))[index];
                palette_index = entry->palette_index;
                bitmap_index = entry->bitmap_index;
            }
            else
            {
                s_d16d0_bitmap_entry const *entry = &(*(s_d16d0_bitmap_entry const **)(bsp + 0x2c))[triangle->cluster_index];
                palette_index = entry->palette_index;
                bitmap_index = entry->bitmap_index;
            }

            color3f color = *(color3f *)g_468714;
            function_d2bf0(mesh, triangle->lightmap_part_index, triangle->u, triangle->v, &u, &v);
            if (function_d2f90(0, bitmap_index, palette_index, u, v, &color) == 0)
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

// @retail 0xd47d0
bool __stdcall function_d47d0(s_cluster_query const *query, color3f *out)
{
    s_structure_lightmap_triangle triangle;
    *out = *(color3f *)&g_4686d4->vector;
    if (g_4e0344 && structure_get_lightmap_triangle((s_structure_collision_result const *)query, &triangle))
    {
        real weight;
        function_d16d0(&triangle, out, &weight);
    }
    return false;
}

struct s_sample_point
{
    real index;
    real weight[4];
};
struct s_24490_definition;
struct s_13da30_owner;
bool function_0241c0(long key, long block, vector3f *scale_out, long index,
    s_sample_point const *a, s_sample_point const *b, s_sample_point const *c,
    real u, real v, vector3f *result);
void *function_24490(long key, s_24490_definition *definition, long entry_key);
real magnitude3d(vector3f const *vector);
bool function_13d9f0(long type);
long function_13da30(s_13da30_owner const *owner);
extern color3f const *g_468734;
extern color3f *g_46872c;

PRIVATE __forceinline void surface_pin_color(color3f *color)
{
    pin_real(&color->red, 0.0f, 1.0f);
    pin_real(&color->green, 0.0f, 1.0f);
    pin_real(&color->blue, 0.0f, 1.0f);
}

PRIVATE __forceinline void surface_sample_unpack(short const *source, s_sample_point *point)
{
    point->index = (real)source[0];
    point->weight[0] = dequantize16(source[1]);
    point->weight[1] = dequantize16(source[2]);
    point->weight[2] = dequantize16(source[3]);
    point->weight[3] = dequantize16(source[4]);
}

/* the colour query for a surface: a structure triangle samples its lightmap (per vertex or from the bitmap) and
   base colour, a model section blends its dynamic and base lighting by luminance */
// Matches retail byte for byte. What its bytes need: every vector scaling goes through vector3f_scale (a
// `for (component < 3)` loop in front of a call raises that block's estimated frequency, and the link-time inliner
// then expands the magnitude and material lookups that retail calls); each format arm forms its three sample
// pointers up front (retail scales vertices[0] once ahead of the format test and builds a, b, c in order); the
// block lookup's definition is named as at the other 0x24490 callers (retail loads it and copies it to EDI); the
// result block stores the flag again in both arms (retail's zero in EBX, 1 / EBX after the result); the blend is
// two scalings and an add; the weights are written red first; and the instance test reads the triangle's
// instance index itself (the local copy flips the address's base and index registers).
// @retail 0xd1e10
long __stdcall function_d1e10(void const *surface, s_effect_color_query *query, long flags, bool value)
{
    s_structure_lightmap_triangle const *triangle = (s_structure_lightmap_triangle const *)surface;
    long result = 2;
    if (*(long const *)triangle->unknown08 == NONE)
    {
        s_mesh *mesh = NULL;
        if (function_d1d70(triangle, &mesh))
        {
            byte *part = *(byte **)((byte *)mesh + 4) + triangle->part_index * 0x48;
            if (function_13d9f0(*(word *)part))
            {
                if ((byte)value)
                {
                    query->unknown00 = 0.0f;
                    query->unknown04 = 0.0f;
                    query->color_a = 0xff404040;
                    query->color_b = 0xff404040;
                    query->unknown08 = -1.0f;
                }
                return 0;
            }
            real base_v = 0.0f, base_u = 0.0f;
            real v = 0.0f, u = 0.0f;
            byte *bsp = (byte *)g_4e0344->locations;
            long index = triangle->instance_index;
            long bitmap_index = NONE;
            long palette_index = NONE;
            bool per_vertex;
            if (index != NONE && *(word *)(*(byte **)((byte *)g_4e0348 + 0x144) + triangle->instance_index * 0x58 + 0x56) != 0)
                per_vertex = true;
            else
            {
                byte *entry = index != NONE ? *(byte **)(bsp + 0x4c) + index * 4 :
                    *(byte **)(bsp + 0x2c) + triangle->cluster_index * 4;
                palette_index = (signed char)entry[2];
                bitmap_index = *(short *)entry;
                per_vertex = false;
            }
            long material = function_13da30((s_13da30_owner const *)(
                *(byte **)((byte *)g_4e0348 + 0xa8) + *(short *)(part + 4) * 0x20));
            vector3f normal = *g_4687b0;
            color3f base = *g_468734;
            color3f lightmap = *g_46872c;
            if (!per_vertex)
            {
                function_d2bf0(mesh, triangle->lightmap_part_index, triangle->u, triangle->v, &u, &v);
                result = function_d2f90(flags, bitmap_index, palette_index, u, v, &lightmap);
            }
            else
            {
                s_vertex_block *block = function_d35a0(index, (s_surface_colour_group *)bsp, true, NONE);
                if (block)
                {
                    function_d3630(block, triangle->lightmap_part_index, mesh, triangle->u, triangle->v, &lightmap);
                    result = 0;
                }
                else
                    result = 1;
            }
            function_d2dc0(mesh, triangle->lightmap_part_index, triangle->u, triangle->v, &base_u, &base_v);
            if (!function_d30d0(material, flags, base_u, base_v, &base))
                base.red = base.green = base.blue = 0.5f;
            function_d31c0(mesh, triangle->u, triangle->v, triangle->lightmap_part_index, &normal);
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
            byte *definition = g_4e3b44[*(long const *)(record + 0xc) & 0xffff].bytes;
            s_mesh *mesh = *(s_mesh **)(*(byte **)(definition + 0x28) + section_index * 0x5c + 0x34);
            word const *vertices = (word const *)((byte *)mesh->triangles + triangle->part_offset * 2);
            bool dynamic_valid = false;
            color3f dynamic_color;
            vector3f dynamic_normal;
            if (*(long *)(definition + 0x74) > 0)
            {
                s_24490_definition *resource = *(s_24490_definition **)(definition + 0x78);
                byte *block = (byte *)function_24490(*(long const *)(record + 8), resource, section_index);
                if (block)
                {
                    byte *data = *(byte **)(block + 0xc) + *(long *)(block + 4);
                    // Each format stores five values per sample.
                    if (block[0] != 0x39)
                    {
                        s_sample_point *sample_a = (s_sample_point *)data + vertices[0];
                        s_sample_point *sample_b = (s_sample_point *)data + vertices[1];
                        s_sample_point *sample_c = (s_sample_point *)data + vertices[2];
                        dynamic_valid = function_0241c0(*(long const *)(record + 8), *(long const *)triangle->unknown2c,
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
                        dynamic_valid = function_0241c0(*(long const *)(record + 8), *(long const *)triangle->unknown2c,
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
            bool base_valid = function_d33a0(mesh, triangle->lightmap_part_index, triangle->u, triangle->v, &base)
                && function_d31c0(mesh, triangle->u, triangle->v, triangle->lightmap_part_index, &normal);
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
                    function_30bf0(out);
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
                *(vector3f *)query = *g_4687b0;
            }
            real u, v;
            function_d2dc0(mesh, triangle->lightmap_part_index, triangle->u, triangle->v, &u, &v);
            byte *part = *(byte **)((byte *)mesh + 4) + triangle->part_index * 0x48;
            long material = function_13da30((s_13da30_owner const *)(
                *(byte **)(definition + 0x64) + *(short *)(part + 4) * 0x20));
            color3f sampled;
            if (function_d30d0(material, 0, u, v, &sampled))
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
