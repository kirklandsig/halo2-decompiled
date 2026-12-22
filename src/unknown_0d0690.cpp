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
real function_13bb40(s_tag_data const *function, real value); /* the value mapped to the function's bounds */
extern real const g_45dc54; /* radians in a degree (src/globals.cpp) */

#define lighting_pin(value, lower, upper) ((value) < (lower) ? (lower) : (value) > (upper) ? (upper) : (value))

/* lighting_pin with the value and its bounds read through references */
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
	return function_13bb40(function, function_13b390(function, input, 1.0f));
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

void rotate_vector_146320(vector3f *v, vector3f const *axis, real sine, real cosine); /* inline in src/unknown_146240.cpp */

// Every pin of a colour reads its value and its bounds again at each use, as lighting_pinned does. Match-only: the locals
// angle1, fade and luminance2 (used once), `adjusted` filled by copy_vector, the parentheses in the green and blue blend.
// @retail 0xd37f0
bool function_d37f0(long type, s_effect_color_query const *query, s_lighting_parameter_block *block,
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
		record->color1 = primary;
		real angle1 = parameters->angle1 * g_45dc54;
		function_117c80(&normal, &record->direction1, angle1);
		lighting_negate(&record->direction1);
		real square = length * length;
		color3f limited_lightmap;
		limited_lightmap.red = lighting_pinned(adjusted.red, parameters->lower2.red, parameters->upper2.red);
		limited_lightmap.green = lighting_pinned(adjusted.green, parameters->lower2.green, parameters->upper2.green);
		limited_lightmap.blue = lighting_pinned(adjusted.blue, parameters->lower2.blue, parameters->upper2.blue);
		color3f limited_base;
		lighting_pin_color(base, &parameters->lower_base, &parameters->upper_base, &limited_base);
		real inverse_square = 1.0f - square;
		record->color2.red = record->color1.red * inverse_square + limited_base.red * limited_lightmap.red * square * 2.0f;
		record->color2.green = (record->color1.green * inverse_square) + limited_base.green * limited_lightmap.green * square * 2.0f;
		record->color2.blue = (record->color1.blue * inverse_square) + limited_base.blue * limited_lightmap.blue * square * 2.0f;
		record->direction2 = record->direction1;
		lighting_negate(&record->direction2);
		rotate_vector_146320(&record->direction2, g_4687b0, (real)sin(parameters->angle2 * g_45dc54), (real)cos(parameters->angle2 * g_45dc54));
		lighting_pin_color(&adjusted, &parameters->lower0, &parameters->upper0, &record->color0);
		vector3f_negate_ab(&normal, &record->direction0);
		if (record->direction0.k > -0.75f)
		{
			record->direction0.k = lighting_pinned(record->direction0.k, -1.0f, -0.75f);
			lighting_normalize_ordered(&record->direction0, length_sq3f(&record->direction0));
		}
		real luminance = 2.0f * (0.11f * lightmap->blue + 0.59f * lightmap->green + 0.3f * lightmap->red);
		luminance = lighting_pin(luminance, 0.0f, 1.0f);
		record->value1c = lighting_function(&parameters->value1c, luminance);
		real scale1 = lighting_function(&parameters->scale1, length);
		real scale2 = lighting_function(&parameters->scale2, length);
		vector3f_scale((vector3f *)&record->color1, scale1, (vector3f *)&record->color1);
		vector3f_scale((vector3f *)&record->color2, scale2, (vector3f *)&record->color2);
		real fade = 1.0f - (0.1f * length + 0.6f);
		real luminance2 = 0.114f * adjusted.blue + 0.587f * adjusted.green + 0.299f * adjusted.red;
		real scale0 = lighting_function(&parameters->scale0, luminance2) * fade * 1.4f;
		vector3f_scale((vector3f *)&record->color0, scale0, (vector3f *)&record->color0);
		result = true;
	}
	return result;
}

real g_467484 = 15.0f;
real g_467494 = 5.0f;
real function_30bf0(vector3f *vector);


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
