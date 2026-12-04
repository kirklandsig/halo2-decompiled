// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_25FC30.CPP: firing position evaluators (firing_position_group) */

#include "unknown_11c920.h"
#include "unknown_25fc30.h"
#include "globals.h"
#include "data_array.h"
#include "slot_handler.h"
#include "unknown_2626b0.h"
#include "unknown_0d0690.h"
#include "unknown_1e1f20.h"
#include "unknown_0259a0.h"
#include "normalize3d.h"
#include "unknown_11c010.h"

#define MAX(a, b) ((a) > (b) ? (a) : (b))

typedef bool (__stdcall *firing_position_evaluate_proc)(long, s_type_967e20 *, s_type_b36ac5 *);
typedef void (__stdcall *firing_position_pre_evaluate_proc)(long, s_type_967e20 *, short, s_type_b36ac5 *);

struct firing_position_pre_evaluator
{
	short flags;
	firing_position_pre_evaluate_proc proc;
};

struct firing_position_post_evaluator
{
	short flags;
	firing_position_evaluate_proc proc;
};

s_type_b36ac5 *g_51eca0;
extern firing_position_pre_evaluator g_44ad90[12];
extern firing_position_post_evaluator g_44adf0[12];

void __stdcall function_25dd50(long actor_index, s_type_967e20 *context, short count, s_type_b36ac5 *positions);
void __stdcall function_25eea0(long actor_index, s_type_967e20 *context, short count, s_type_b36ac5 *positions);
void __stdcall function_25f290(long actor_index, s_type_967e20 *context, short count, s_type_b36ac5 *positions);
void __stdcall function_25e430(long actor_index, s_type_967e20 *context, short count, s_type_b36ac5 *positions);
bool __stdcall function_25fb60(long actor_index, s_type_967e20 *context, s_type_b36ac5 *position);

/* the actor fields the firing position evaluators read (the actor of
   g_4f55f0) */
struct s_actor_firing_view
{
	byte unknown000[0x18];
	long unknown018;
	byte unknown01c[0x24 - 0x1c];
	short unknown024;
	byte unknown026[0x30 - 0x26];
	long unknown030;
	byte unknown034[0x54 - 0x34];
	long unknown054;
	byte unknown058[0x238 - 0x58];
	point3f position;
	byte unknown244[0x26c - 0x244];
	long unknown26c;
	byte unknown270[0x36c - 0x270];
	real unknown36c;
	point3f unknown370;
	byte unknown37c[0x388 - 0x37c];
	point3f unknown388;
	real unknown394;
	real unknown398;
	real unknown39c;
	point3f unknown3a0;
	byte unknown3ac[0x888 - 0x3ac];
};

bool function_1b6070(long index, short unknown0, short unknown2);
bool function_262890(long actor_index, s_reference reference);
void *function_272a00(long actor_index);
void *function_1e5240(long actor_index);
short function_267a80(point3f const *point, vector3f const *direction, point3f const *position, real *distance, vector3f *unknown);
void function_1b0710(long object_index, long actor_index, real *distance_squared, real *maximum_distance_squared);

/* the squads (g_51e9d8, 0x98 bytes): the zone they hold and their leader */
struct s_squad_firing_view
{
	byte unknown00[0x2a];
	short zone_index;
	byte unknown2c[0x80 - 0x2c];
	long leader_index;
	byte unknown84[0x98 - 0x84];
};

/* the scenario's zones (g_4e0350 +0x244, 0x7c bytes) */
struct s_firing_zone_view
{
	byte unknown00[0x24];
	dword flags;
	byte unknown28[0x4e - 0x28];
	short unknown4e;
	byte unknown50[0x7c - 0x50];
};

struct s_scenario_zone_view
{
	byte unknown000[0x244];
	s_firing_zone_view *zones;
};

/* the unit's team (+0x138) */
struct s_unit_team_view
{
	byte unknown000[0x138];
	short team;
};

/* a character tag's cover behaviour */
struct s_character_cover
{
	dword flags;
};

struct s_character_cover_view
{
	byte unknown00[8];
	long parent_tag_index;
	byte unknown0c[0x5c - 0xc];
	long cover_count;
	s_character_cover *cover;
};

extern s_record_pool *g_51e9d8;

/* the faces of the pathfinding data (+0xc, 16 bytes each) */
struct s_pathfinding_face_view
{
	byte unknown0[5];
	byte flags;
	byte unknown6[0x10 - 0x6];
};

struct s_pathfinding_faces_view
{
	byte unknown00[0xc];
	s_pathfinding_face_view *faces;
};

/* the covers a context holds (+0x64, 0x70 bytes each) */
struct s_firing_cover_view
{
	byte unknown00[0x54];
	vector3f normal;
	point3f point;
	byte unknown6c[0x70 - 0x6c];
};

bool function_29d7b0(long index, s_pathfinding_data *pathfinding, s_type_d4fbfa *definition, vector3f const *direction,
	point3f *point, vector3f *normal, char *side);
long function_1fa7f0(void);

/* the unit's actor (+0x12c) */
struct s_unit_actor_view
{
	byte unknown000[0x12c];
	long actor_index;
};

/* what function_272a00 returns: the firing style of the actor's squad */
struct s_firing_style_view
{
	byte unknown00[0x24];
	short unknown24;
	byte unknown26[0x31 - 0x26];
	char unknown31;
};
real function_11e000(point3f const *b, point3f const *a, vector3f const *d);
real function_11e130(point3f const *a, vector3f const *da, point3f const *b, vector3f const *db);
point3f *function_b9dd0(long object_index, point3f *result);
bool function_29e050(byte *unknown, long target_index, s_type_d4fbfa *definition, s_reference reference, long *unknown6a0);

// @retail 0x25dd20
long __stdcall function_25dd20(long key)
{
	return (key & 0xff) << 2;
}

// @retail 0x25dd30
bool __stdcall function_25dd30(long a, long b)
{
	return a == b;
}

// @retail 0x25dd50
void __stdcall function_25dd50(
	long actor_index,
	s_type_967e20 *context,
	short count,
	s_type_b36ac5 *positions)
{
	s_actor_firing_view *actor = (s_actor_firing_view *)actor_get(actor_index);

	for (short position_index = 0; position_index < count; position_index++)
	{
		s_type_b36ac5 *position = &positions[position_index];

		if (!position->unknown4c)
		{
			continue;
		}

		if (function_262890(actor_index, position->reference))
		{
			position->unknown4d = true;
			if (!context->unknown14)
			{
				position->unknown4c = false;
				continue;
			}
		}

		if (context->unknown51)
		{
			vector3f segment;
			vector3f offset;
			real reach;

			vector3d_from_points3d(&actor->unknown370, &actor->unknown388, &segment);
			vector3d_from_points3d(&actor->unknown3a0, &position->position, &offset);
			reach = actor->unknown39c + 2.5f;
			if (length_sq3f(&offset) < reach * reach)
			{
				real distance;

				if ((real)sqrt(length_sq3f(&segment)) > 0.f)
				{
					distance = function_11e000(&position->position, &actor->unknown370, &segment);
				}
				else
				{
					vector3f delta;

					vector3d_from_points3d(&position->position, &actor->unknown370, &delta);
					distance = (real)sqrt(length_sq3f(&delta));
				}

				real bonus = 0.f;
				if (actor->unknown36c * actor->unknown36c > distance)
				{
					position->unknown4d = true;
					if (!context->unknown14)
					{
						position->unknown4c = false;
						continue;
					}
				}
				else if ((actor->unknown36c + 2.5f) * (actor->unknown36c + 2.5f) > distance)
				{
					bonus = ((real)sqrt(distance) - actor->unknown36c) * 8.f;
				}
				else
				{
					bonus = 20.f;
				}
				position->score += bonus;
			}

			reach = actor->unknown39c + 3.f;
			if (reach * reach > actor->unknown398 && actor->unknown394 > actor->unknown36c)
			{
				real radius = actor->unknown36c;

				if (function_11e000(&actor->position, &actor->unknown370, &segment) > radius * radius)
				{
					vector3f movement;

					vector3f_scale(&position->unknown1c, 3.f, &movement);
					if (length_sq3f(&movement) > 0.0001f)
					{
						real movement_radius = actor->unknown36c;

						if (function_11e130(&actor->position, &movement, &actor->unknown370, &segment) <
							movement_radius * movement_radius)
						{
							position->unknown4d = true;
							if (!context->unknown14)
							{
								position->unknown4c = false;
								continue;
							}
						}
					}
				}
			}
		}

		if (context->sphere_count > 0)
		{
			real nearest = 1.f;

			for (short j = 0; j < context->sphere_count; j++)
			{
				real ratio = 3.4028235e38f;
				vector3f delta;

				vector3d_from_points3d(&position->position, &context->spheres[j].center, &delta);
				if (context->spheres[j].radius > 0.0)
				{
					ratio = length_sq3f(&delta) / (context->spheres[j].radius * context->spheres[j].radius);
				}
				if (nearest > ratio)
				{
					nearest = ratio;
				}
			}

			real bonus = 10.f;
			if (1.f > nearest)
			{
				bonus = (real)sqrt(nearest) * 10.f;
			}
			position->score += bonus;
		}
	}
	for (short position_index_1 = 0; position_index_1 < count; position_index_1++)
	{
		s_type_b36ac5 *position = &positions[position_index_1];

		if (position->unknown4c)
		{
			if (context->unknown698 &&
				(context->unknown69a & position->definition->flags0e) == position->definition->flags0e)
			{
				position->score += 4.f;
			}
			if (position->unknown5a && actor->unknown26c == NONE)
			{
				position->score += 4.f;
			}
		}
	}

	if (context->unknown5b)
	{
		s_slot_object_view *object;

		if (actor->unknown26c != NONE)
		{
			object = object_get(actor->unknown26c);
		}
		else
		{
			object = object_get(actor->unknown018);
		}

		point3f origin;

		function_b9dd0(actor->unknown018, &origin);
		for (short position_index_2 = 0; position_index_2 < count; position_index_2++)
		{
			s_type_b36ac5 *position = &positions[position_index_2];

			if (position->unknown4c)
			{
				vector3f delta;
				real distance_squared;

				vector3d_from_points3d(&origin, &position->position, &delta);
				distance_squared = delta.j * delta.j + delta.k * delta.k + delta.i * delta.i;
				if (!(fabs(distance_squared) < 0.0001f) && 900.f > distance_squared)
				{
					real cosine = dot3f(&delta, &object->forward) / (real)sqrt(distance_squared);

					if ((context->unknown5c ||
						object->velocity.j * object->velocity.j + object->velocity.k * object->velocity.k +
						object->velocity.i * object->velocity.i > 6.25f) &&
						64.f > distance_squared && cosine < 0.70710677f)
					{
						position->unknown4d = true;
						if (!context->unknown14)
						{
							position->unknown4c = false;
							continue;
						}
					}

					real scale = context->unknown60 > 0.f ? context->unknown60 * 0.5f : 5.f;
					real bonus = scale;

					if (0.f > cosine)
					{
						bonus = scale - scale * cosine * -1.f;
					}
					else if (cosine > 0.8660254f)
					{
						bonus = ((cosine - 0.8660254f) * 7.4641008f + 1.f) * scale;
					}
					position->score += bonus;
				}
			}
		}
	}

	if (context->unknown692)
	{
		for (short position_index_3 = 0; count > position_index_3; position_index_3++)
		{
			s_type_b36ac5 *position = &positions[position_index_3];

			if (*(long *)&position->reference == context->unknown694 && position->unknown4c)
			{
				position->score += 10.f;
			}
		}
	}
}

/* the cover a position stands at, in the definition's space, when the position faces it */
static __forceinline bool firing_position_cover_side(s_type_967e20 *context, s_type_b36ac5 *position,
	point3f *point, vector3f *normal, char *side)
{
	s_firing_cover_view *covers = (s_firing_cover_view *)context->unknown64;

	if (!covers)
	{
		return false;
	}

	short cover_index = position->reference.unknown0;

	*normal = covers[cover_index].normal;
	if (dot3f(&position->unknown40, normal) > 0.70710677f)
	{
		if (!function_210690(position->definition->unknown0c, &covers[cover_index].point, point) ||
			!function_210770(position->definition->unknown0c, normal, normal))
		{
			return false;
		}
		*side = (char)position->unknown5c;
		return true;
	}
	else
	{
		position->unknown5c = 0;
		return false;
	}
}

// @retail 0x25e430
void __stdcall function_25e430(
	long actor_index,
	s_type_967e20 *context,
	short count,
	s_type_b36ac5 *positions)
{
	if (!context->unknown55)
	{
		return;
	}

	for (short i = 0; i < count; i++)
	{
		s_type_b36ac5 *position = &positions[i];
		point3f point;
		vector3f normal;
		char side;

		if (!position->unknown4c || !(position->definition->flags & 0x10))
		{
			continue;
		}

		if (!(position->reference.unknown2 & 0x8000))
		{
			s_pathfinding_data *pathfinding = (s_pathfinding_data *)function_1fa7f0();
			vector3f direction;
			s_path_trace_result trace;

			if (!pathfinding)
			{
				continue;
			}

			direction.i = position->unknown40.i * -1.f;
			direction.j = position->unknown40.j * -1.f;
			direction.k = position->unknown40.k * -1.f;
			if (!function_26c590(position->definition->unknown14, (point3f *)position->definition, &trace, pathfinding,
					(point3f *)position->definition, NONE, &direction, 0.35f, 0) ||
				!*(bool *)&trace.unknown00 || *(long *)&trace.unknown10[4] == 0xffff ||
				!(((s_pathfinding_faces_view *)pathfinding)->faces[*(long *)&trace.unknown10[4]].flags & 8))
			{
				continue;
			}

			s_type_d4fbfa *definition = position->definition;

			if (!function_29d7b0(*(long *)&trace.unknown10[4], pathfinding, definition, &direction, &point, &normal, &side))
			{
				continue;
			}
		}
		else if (!firing_position_cover_side(context, position, &point, &normal, &side))
		{
			continue;
		}

		if (!side)
		{
			continue;
		}

		position->unknown5c = side;
		position->unknown60 = point;
		position->unknown6c = normal;
		position->score += 4.f;
		if (!(position->reference.unknown2 & 0x8000) && context->unknown618 &&
			(*(short *)context == 0 || *(short *)context == 3) && (side == 1 || side == 2))
		{
			point3f target;
			vector3f perpendicular;

			perpendicular.i = 0.f - normal.j;
			perpendicular.j = normal.i;
			perpendicular.k = 0.f;
			target.x = point.x - normal.i * 0.15f;
			target.y = point.y - normal.j * 0.15f;
			target.z = point.z - normal.k * 0.15f;
			switch (side)
			{
			case 1:
				target.x -= perpendicular.i * 0.25f;
				target.y -= perpendicular.j * 0.25f;
				target.z -= perpendicular.k * 0.25f;
				break;
			case 2:
				target.x += (perpendicular.i * 0.25f);
				target.y += perpendicular.j * 0.25f;
				target.z += perpendicular.k * 0.25f;
				break;
			}
			function_2104b0(position->definition->unknown0c, &target, &position->position);
		}
	}
}

// @retail 0x25e780
void __stdcall function_25e780(
	long actor_index,
	s_type_967e20 *context,
	short count,
	s_type_b36ac5 *positions)
{
	for (short i = 0; i < count; i++)
	{
		s_type_b36ac5 *position = &positions[i];

		if (position->unknown4c &&
			!((real)context->unknown684 > position->unknown28) &&
			!((real)context->unknown684 > position->unknown2c))
		{
			real value = 0.f;
			real time = (real)context->unknown688;

			if (time <= 0.f || time > position->unknown28)
			{
				value = 20.f;
			}
			else
			{
				real difference = time + 20.f - position->unknown28;
				if (difference > 0.f)
				{
					value = difference;
				}
			}

			position->score += value;
		}
	}
}

// @retail 0x25e800
void __stdcall function_25e800(
	long actor_index,
	s_type_967e20 *context,
	short count,
	s_type_b36ac5 *positions)
{
	long prop_index = NONE;
	short cached_sector = NONE;
	short cached_area = NONE;
	bool cached_result = false;
	bool use_normal = false;
	bool use_facing = false;

	if (context->unknown668 && length_sq3f(&context->unknown66c) > 0.f)
	{
		use_normal = context->unknown55;
		use_facing = context->unknown54;
	}

	if (context->unknown04)
	{
		prop_index = context->unknown08;
	}

	for (short i = 0; i < count; i++)
	{
		s_type_b36ac5 *position = &positions[i];

		if (prop_index != NONE)
		{
			short sector = position->reference.unknown2;
			bool blocked = true;

			if (!(sector & 0x8000))
			{
				short area = NONE;
				union
				{
					s_reference field_0;
					long field_1;
				} local_1;
				local_1.field_1 = *(long const volatile *)&position->reference;
				s_262b40_result *result = function_262b40(local_1.field_0);
				if (result)
				{
					area = result->unknown10;
				}

				if (sector != cached_sector || area != cached_area)
				{
					cached_result = function_1b6070(prop_node_get(prop_index)->unknown08, sector, area);
					cached_sector = sector;
					cached_area = area;
				}
				blocked = cached_result;
			}

			if (blocked)
			{
				position->unknown4d = true;
				if (!context->unknown14)
				{
					position->unknown4c = false;
					continue;
				}
			}
		}

		if (position->unknown4c)
		{
			real value = 5.f;
			if (context->unknown11)
			{
				value = 1.f;
			}

			if (!(context->unknown18 * 0.5f > position->unknown18))
			{
				if (context->unknown18 > position->unknown18)
				{
					value = (context->unknown18 - position->unknown18) * (1.f / (context->unknown18 * 0.5f)) * value;
				}
				else
				{
					value = 0.f;
				}
			}
			position->score += value;

			if (context->unknown618)
			{
				if (20.f > position->unknown28)
				{
					position->score = (20.f - position->unknown28) * 0.25f + position->score;
				}
				else if (!context->unknown11)
				{
					position->unknown4d = true;
					if (!context->unknown14)
					{
						position->unknown4c = false;
						continue;
					}
				}

				if (use_facing)
				{
					real dot = dot3f(&position->unknown34, &context->unknown66c);
					real facing = 0.f;

					if (0.f > dot)
					{
						position->unknown4d = true;
						if (!context->unknown14)
						{
							position->unknown4c = false;
							continue;
						}
					}
					else
					{
						dot *= 1.4142135f;
						if (0.f > dot)
						{
							dot = 0.f;
						}
						facing = dot * 15.f;
					}
					position->score += facing;
				}

				if (use_normal)
				{
					real dot = dot3f(&position->unknown40, &context->unknown66c);

					if (0.f > dot)
					{
						position->unknown4d = true;
						if (!context->unknown14)
						{
							position->unknown4c = false;
						}
					}
					else
					{
						dot *= 1.4142135f;
						if (0.f > dot)
						{
							dot = 0.f;
						}
						position->score += dot * 15.f;
					}
				}
			}
		}
	}
}

PRIVATE __forceinline double function_25eb45(vector3f const *arg_0, vector3f const *arg_1)
{
	double local_0 = (double)arg_1->k * arg_0->k;
	local_0 += (double)arg_0->j * arg_1->j;
	local_0 += (double)arg_1->i * arg_0->i;
	return local_0;
}

// @retail 0x25eb00
void __stdcall function_25eb00(
	long actor_index,
	s_type_967e20 *context,
	short count,
	s_type_b36ac5 *positions)
{
	if (context->unknown618 && context->unknown54 && context->unknown668)
	{
		for (short i = 0; i < count; i++)
		{
			s_type_b36ac5 *position = &positions[i];

			if (position->unknown4c)
			{
				position->score *= (real)fabs(function_25eb45(&context->unknown66c, &position->unknown34));
			}
		}
	}
}

static inline real range_score_25eb70(s_type_967e20 const *context, s_type_b36ac5 const *position)
{
	real value = 0.f;
	if (context->range08 > position->unknown18)
		return value;
	if (context->range08 * 2.f > position->unknown18)
		value = (position->unknown18 - context->range08) / context->range08 * 8.f;
	else if (context->range18 > position->unknown18)
		value = (context->range18 - position->unknown18) * 8.f / (context->range18 - context->range08 * 2.f);
	return value;
}

// @retail 0x25eb70
void __stdcall function_25eb70(
	long actor_index,
	s_type_967e20 *context,
	short count,
	s_type_b36ac5 *positions)
{
	for (short i = 0; i < count; i++)
	{
		s_type_b36ac5 *position = &positions[i];

		if (position->unknown4c)
		{
			position->score += range_score_25eb70(context, position);

			if (context->unknown618)
			{
				real distance_value;

				if (context->range0c * context->range0c > position->unknown30)
				{
					distance_value = 0.f;
				}
				else if (context->range10 * context->range10 > position->unknown30)
				{
					distance_value = (real)((sqrt(position->unknown30) - context->range0c) * 10.f / (context->range10 - context->range0c));
				}
				else
				{
					distance_value = 10.f;
				}
				position->score += distance_value;
			}
		}
	}
}

// @retail 0x25ec90
void __stdcall function_25ec90(
	long actor_index,
	s_type_967e20 *context,
	short count,
	s_type_b36ac5 *positions)
{
	if (context->unknown18 > 0.f)
	{
		for (short i = 0; i < count; i++)
		{
			s_type_b36ac5 *position = &positions[i];

			if (position->unknown4c)
			{
				real value = (1.f - position->unknown18 / context->unknown18) * 8.f;
				if (0.f > value)
				{
					value = 0.f;
				}
				position->score += value;
			}
		}
	}

	if (context->unknown68c)
	{
		for (short j = 0; j < count; j++)
		{
			s_type_b36ac5 *position = &positions[j];

			if (position->unknown4c)
			{
				if ((position->reference.unknown2 & 0x8000) ||
					position->reference.unknown2 != context->unknown68e ||
					position->definition->unknown10 != context->unknown690)
				{
					position->unknown4d = true;
					if (!context->unknown14)
					{
						position->unknown4c = false;
					}
				}
			}
		}
	}
}

// @retail 0x25ed60
void __stdcall function_25ed60(
	long actor_index,
	s_type_967e20 *context,
	short count,
	s_type_b36ac5 *positions)
{
	for (short i = 0; i < count; i++)
	{
		s_type_b36ac5 *position = &positions[i];

		if (position->unknown4c)
		{
			real value = position->unknown28 * 0.05f;
			value = (1.f - value) * 8.f;
			if (0.f > value)
			{
				value = 0.f;
			}
			position->score = value + position->score;
		}
	}
}

// @retail 0x25edd0
void __stdcall function_25edd0(
	long actor_index,
	s_type_967e20 *context,
	short count,
	s_type_b36ac5 *positions)
{
	if (context->unknown618 && context->unknown61c > 0.f)
	{
		for (short i = 0; i < count; i++)
		{
			s_type_b36ac5 *position = &positions[i];

			if (position->unknown4c)
			{
				real value;

				if (position->unknown2c < 3.4028235e38f)
					value = position->unknown2c / (context->unknown61c * 0.8f);
				else
					value = 1.f;
				if (0.5f > value)
				{
					position->unknown4d = true;
					if (!context->unknown14)
					{
						position->unknown4c = false;
						continue;
					}
				}
				if (0.f > value)
					value = 0.f;
				else if (value > 1.f)
					value = 1.f;
				position->score += value * 8.f;
			}
		}
	}
}

/* adds the weapon-range bonuses and the bonus for the distance to the nearest line of type 2 */
// @retail 0x25eea0
void __stdcall function_25eea0(
	long actor_index,
	s_type_967e20 *context,
	short count,
	s_type_b36ac5 *positions)
{
	s_character_weapon *weapon = (s_character_weapon *)function_1e5240(actor_index);

	if (!weapon)
	{
		s_actor_firing_view *actor = (s_actor_firing_view *)actor_get(actor_index);
		s_object_child_iterator iterator;

		if (actor->unknown26c == NONE)
		{
			return;
		}

		function_d0620(&iterator, actor->unknown26c);
		while (function_d0690(&iterator))
		{
			long unit_index = iterator.child_index;
			s_unit_weapon_view *unit = unit_weapon_view_get(unit_index);

			if (unit->type == 0)
			{
				long unit_weapon_index = function_e5280(unit_index);

				if (unit_weapon_index != NONE)
				{
					long tag_index = unit_weapon_view_get(unit_weapon_index)->tag_index;
					long owner_index = ((s_unit_actor_view *)unit)->actor_index;
					s_character_weapon *candidate = (s_character_weapon *)function_1e5280(owner_index != NONE ? owner_index : actor_index,
						tag_index);

					if (candidate && (!weapon || weapon->unknown0c > candidate->unknown0c))
					{
						weapon = candidate;
					}
				}
			}
		}

		if (!weapon)
		{
			return;
		}
	}

	s_firing_style_view *style = (s_firing_style_view *)function_272a00(actor_index);
	real maximum_range = weapon->unknown18;
	real minimum_range = weapon->unknown14;

	if (style)
	{
		short mode = style->unknown31 <= 0 ? style->unknown24 : style->unknown31 - 1;

		switch (mode)
		{
		case 1:
			maximum_range = weapon->unknown28;
			minimum_range = weapon->unknown24;
			break;
		case 2:
			maximum_range = weapon->unknown30;
			minimum_range = weapon->unknown2c;
			break;
		}
	}

	for (short i = 0; i < count; i++)
	{
		s_type_b36ac5 *position = &positions[i];

		if (!position->unknown4c)
		{
			continue;
		}

		if (context->unknown618)
		{
			real distance = (real)sqrt(position->unknown30);

			if (weapon->unknown0c > 0.f)
			{
				real range = weapon->unknown0c * 0.8f;

				position->score += range > distance ? 10.f : 10.f * (range / distance);
			}

			if (maximum_range > 0.f && maximum_range > distance)
			{
				real margin;

				if (!(minimum_range > context->unknown678))
				{
					minimum_range = context->unknown678;
				}
				margin = maximum_range - distance;
				if (minimum_range > 0.f && margin > distance - minimum_range)
				{
					margin = distance - minimum_range;
				}
				real bonus = 0.f;
				if (margin > 2.f)
				{
					bonus = 10.f;
				}
				else if (margin > 0.f)
				{
					bonus = 10.f * (margin / 2.f);
				}
				position->score += bonus;
			}

			if (position->definition->unknown0c == context->unknown65c)
			{
				position->score += 20.f;
			}
		}

		if (context->unknown278 > 0)
		{
			real nearest = 3.4028235e38f;

			for (short j = 0; j < context->line_count; j++)
			{
				if (context->lines[j].type == 2)
				{
					vector3f const *direction = &context->lines[j].direction;
					vector3f offset;
					real t;

					vector3d_from_points3d(&context->lines[j].point, &position->position, &offset);
					t = dot3f(direction, &offset);
					if (t > 0.f)
					{
						vector3f closest;
						real nt = 0.f - t;

						closest.i = direction->i * nt + offset.i;
						closest.j = direction->j * nt + offset.j;
						closest.k = nt * direction->k + offset.k;
						real length_squared = length_sq3f(&closest);

						if (nearest > length_squared)
						{
							nearest = length_squared;
						}
					}
				}
			}

			real bonus = 6.f;

			if (12.25f > nearest)
			{
				bonus = (real)sqrt(nearest) * 0.25f;
			}
			position->score += bonus;
		}
	}
}

// score 44 (was 87): GB r31 kept (53 valid fast trials across 5 batches; plain 253 -> 111 at exact 1306/1306 B, 343/343
// insns, fd=+0x52, fr=0x24, al 200 -> 48, mk 71 -> 13; 58/58 matched peers/includers MATCH): added the 0x40-byte
// `s_firing_position_geometry` sub-struct (+0x0c..+0x4b) to `s_type_b36ac5`, used `geometry = &positions[i].geometry`
// across all three loops with direct `positions[i]` for `unknown4c`/`score`, and used sibling 0x1b0780's `zone` ternary.
// Alone `geometry` across all three loops gives 247 (al 45, mk 12: Loop 2 `add eax, 0x14` and entire 148-insn Loop 3/cover/
// epilogue with `lea edx, [ecx-0x48]`, `lea edi, [edx+0x34]`, `j` in EBX, and 3 counters zeroed by EBX) and `zone` ternary
// alone gives 251 (zone base ESI). Remaining diffs: weight/quotient XMM1/XMM2 colouring (lines 30-78), `0x1df560` SI/CX and
// `0x1b0710` EAX/ECX arg setup, Loop 2 x87 `fst` keep (diagnostic `double d` hits 95, mk 10, not kept), and Loop 3 first
// bonus ternary XMM2/XMM0 swap. Also tried (fast): `geometry` + Loop 3 direct + `1e4a50` do-while + `zone` 117 (same after
// guard 117), `geometry` Loop 1+3 + `zone` 117, `geometry` Loop 3 only 252 (with `position` kept 252, with `zone` 251, with
// `1e4a50` 252), `geometry` Loop 2+3 + `zone` + commuted adds 246, `geometry` all 3 + `1e4a50` 245, + `pos_dist` 114 (al 32,
// fd +0xc0, hoists load before `comiss`) / 243, `max_dist` 252, `point3f const *pos` Loop 2 246, Loop 2 direct / inline
// assign / `double len_sq` / `ge_lt` 251/251/117/249, `leader_index` hoisted / nested 286/251, inner weight clamp 319,
// commuted Loop 2/3 adds 111; on `dir3 + 1e4a50 + zone` (235): switch-type 250, ternary max / outer result / `move_res` /
// preinc `j` / no-`type` / fn-scope `j` / `while` `j` / counter reorder / `point` after guard / Loop 2 kji all 235, no-`point`
// 343, `if/else` bonuses 241, `pos_dist` 246, chained zero 250, ptr/ref Loop 3 322/251, all after guard 316, diag dropping
// `inline_depth(0)` + `distance3d` + `1e4a50` 383.
// GB r33 (51 valid + 5 diag fast trials on the 111 base, 7 peers MATCH; body unchanged): `0x1b0710` param reorder
// `(actor_index, object_index, ...)` 109 (-2, under bar); `no-type`, `move_result`, `j` outer, `scoped i`, `no early
// return`, `factor < 0.f`, `factor` ternary, `distance` no-cast/kji/inline-no-delta, `origin` first, `if` no-`continue`,
// `score` commuted/`if` bonuses/`line_bonus` local, and `weight`/`bonus`/`cover_bonus` scale commutes all 111;
// `weight * 12.f`, `max_dist` inside `if`, `factor` ternary, `distance >= inner`, `double dx/dy/dz`, `ratio` + `no-type`,
// `else if` weight, `weight *=`, and `PIN` clamp all 245-246 (1322 B, flipping both Loop 2 and Loop 3 `addss` parity
// together; `double dx/dy/dz` and `weight *=` hit al 47); `target_dist` 319, `weapon_range` 334, `inner clamp * 12.f` 354,
// `use_type` 246, `bonus` `if/else` or ternary 200, `weight < 4.f` 315, `double distance` 254, `origin - pos` 118,
// `cover_bonus` `if/else` 154, `weight` before early return 130. Diagnostics: dropping `#pragma inline_depth(0)` and
// calling existing `vector3d_from_points3d(&origin, &geometry->position, &delta)` + `magnitude3d(&delta)` (+ `0x1e4a50`)
// matches all 42/42 Loop 2 instructions verbatim (`fstp st(3); fstp st(0); fstp st(0); fst [esp+0x38]; fld [esp+0x40];
// fcompi st(1)` + 2-insn `addss`), but still inlines `0x1e5240` (`364`, 1336 B, al 102, mk 41) even with all 7 retail
// callers of `0x1e5240` linked and with `if (!context->unknown5b)` nesting. Earlier notes follow.
// Earlier 253 (was 253): the cover loop's line index stays in memory where retail keeps it in EBX (sharing the zero
// register); the allocator ranks the moving counter (-38) above the index (-44) for EBX. Also the weight block's
// quotient and weight colours (retail quotient XMM1, weight XMM2), retail keeping the leader distance on the x87 stack
// (`fst`), and the 0x1df560 argument loads. The fast screen needs 0x1e1f20 0x1e5240 0xb9dd0 0x1b0710 0x1df560
// 0x267a80 listed. Round 158 (m3 lane 14, fast): the line type read in the test 253; counters declared exposed,
// behind_cover, moving 253; `short j;` with the counters 253; `short j = 0;` with the counters and `for (; ...)` 318;
// the band test as `inner <= distance` 252; distance defined where computed 253; delta through
// vector3d_from_points3d 262 (with length_sq3f too 262 at 1306 bytes, frame 0x30); length_sq3f alone 275; the factor
// clamp as a conditional expression 253; `weight *= ...` 253.
// M3 lane 6 r247 (fast, same callees listed): the cover loop's inner type tests reading the `type` local 253; the
// factor clamp tested as `factor < 0.f` 253; the band test as `distance >= inner && distance < outer` 252; the weight
// tests with the 4.0 arm first (`if (61c > range * 1.5) weight = 4; else if ...`) 335 (1337 B); `real weight = 12.f;`
// declared ahead of the early return 353 (1337 B). The first difference is the weight's colour (ours XMM1, retail
// XMM2 with the 12.0 kept in XMM0); retail's induction pointers sit at position z (leader loop) and at the score
// (cover loop) where ours use x and the tested byte.
// GB r25 (63 valid fast trials, 6 callees MATCH): improved 253 -> 214 (1307/1306 B, aligned 66, masked 36) by indexing
// `positions[i]` directly in all three loops, caching `real *score = &positions[i].score;` after the cover counters,
// and moving `point3f *point = &positions[i].position;` past the `unknown4c` guard; the cover loop's line index and
// zero now coalesce into EBX, all three counters sit in memory zeroed by EBX, both score updates use retail's 2-insn
// `addss`, and `if (!scored)` matches retail's `xor ebx, ebx` / `cmp ..., ebx`. What still differs: `actor` slot offset
// (+0x28), weight/quotient XMM1/XMM2 colouring, `0x1df560` arg load order, leader loop's `add eax, 0x14` + x87 `fst`
// keep, and cover loop's `+0x4c` anchor (vs retail `+0x54` + `lea edi, [edx+0x34]`). Tried: `0x1e4a50` do-while cover
// shape 253 (with `T33` 252); dropping `inline_depth(0)` + calling `function_1e4a50` 383 (+ `distance3d` 366: inlines
// `0x1e5240` too, though `distance3d` gives retail's `add eax, 0x14` and `fst dword [esp+0x38]`); `double distance`
// 270; `delta.k*delta.k+...` 253; inner weight clamp `* 12.f` / `* weight` 319; `12.f * (...)` 253; `range`/`dist`
// locals 334/276; `leader_index` hoisted 286; dropping `point` 334 (1306 B); `point` after guard alone 250 (1306 B,
// frame 0x20, gives `j` in EBX and `lea edi, [edx+0x34]`); `point` + counters after guard 339; direct `positions[i]`
// alone 252 (gives `add ecx, 0x54`); `score` ptr alone 258; `score` before counters + direct `positions[i]` + `point`
// before guard 237 (1306 B), after guard 214 (1308 B), after counters + `point` after guard 214 (1307 B, kept);
// `score` after guard 250 or after `j` loop 239/251; `position` kept + `score` before/after counters + `point` after
// guard 251/252; `delta.k/j/i` order 213 (flips float sum order, not kept). Lead (not kept, extra double copy):
// `double d = sqrt(...); real distance = (real)d;` with `inner > d && outer > distance` matches retail's x87 `fst`
// (237 alone, 198 on kept form, 177 with `position` kept).
// review (machine 3, 2026-11-26): the GB r25 form above (214) is held, not applied: it rests on where `score` and
// `point` are declared against the `unknown4c` guard (statement order: kept only with a byte match). In main's order
// (`score` in place of the `position` pointer, `point` before the guard, the fields read through `positions[i]`) a full
// check gives 250, under the keep bar; main's form (253) stays.
// M3 lane 15 r151 (H2M_FAST with the same callees, MATCH throughout): the leader distance converted implicitly
// (`distance = sqrt((double)...)`) 253 (same code); the root taken on the float sum (no double) 300 (1353 B); the
// weight loop's quotient named 253; the leader bonus summed as `bonus + score` 253 (same code); the leader bonus as
// one conditional expression 266. Readings: the cover loop's EBX goes to the moving counter (-38) over the line index
// (-44); a forced-ranking search lowering the counter gives only 252, so that contest is not the main cause; retail
// keeps the unrounded root on the x87 stack for the inner compare (`fstp st(3)` ... `fst`), ours stores and reloads.
// GA r26 (45 valid fast trials, 6 callees MATCH): two-use `real pos_dist = position->unknown18;` in loop 1 snaps
// weight to XMM2 and matches all 47 instructions of the weight block verbatim (`250`, al 72 vs 94, but anchors loop 1
// at +0x54 and hoists the load before `comiss`); `zone` ternary fixes zone-table base to ESI (`251`); nesting the
// leader guard with a one-use `leader_unit` local matches `0x1df560` arg load order SI-before-CX (`247`, with zone
// ternary `245`, without the local `253`/`251`); exact `0x1e4a50` post-loop `if (cover && ...)` shape ties `253`
// alone (al 91, mk 39); Loop 3 direct `positions[i]` without `position` (keeping `point` in place) `251` (`1320 B`,
// `add ecx, 0x54`, 2-insn `addss`; all 3 loops direct `252`), combined with zone ternary + `0x1e4a50` post-if `235`
// (`1306 B`, +`pos_dist` `232`, al 58; NOT kept because `0x1e4a50` ties alone at `253` and the 14 B drop is loop-pad
// alignment). Also tried: weight clamp inside `else if` 350, `* 12.f` 253, scaled temp 276, `weight <= 4.f` 267,
// `max_dist` local 255, loop-1 nested `if` / direct / ternary / `ratio` all 253, scalar dx/dy/dz 253, cover `if`
// instead of `continue` 253, separate `move_result` 253, `if/else` bonuses 253, own loop counter `k` 253, counters
// after guard 371, no `position`/`point` + post-if 339. Diagnostics: `#pragma inline_depth(0)` also suppresses
// `__forceinline` (`calls=7`, 268-295); removing it or `#pragma auto_inline(off)`/`inline_depth(1)` inlines `0x1e5240`
// even when all other helpers are called (`366`), while `distance3d` confirms retail's `add eax, 0x14` + `fst` (though
// retail sums i/j/k rather than k/j/i); match-only probe (`pos_dist` + zone ternary + `leader_unit` + `double d` +
// post-if + GB25 cover layout) reaches `186` (`1308/1306 B`, al 42, mk 28). Body unchanged.
// GB28 (44 fast trials with 6 callees MATCH; control 253 at 1321/1306 B, +0x35, al 200, mk 71; body unchanged):
// Loop 3 direct `positions[i]` + two-use `point3f *line_pt = &context->lines[j].point;` before `if (type == 0 || type == 1)`
// reaches `161` (`1306/1306 B`, `343/343` insns, al 173, mk 31; `162` before `type`/`distance`; `j` wins `EBX` via extra
// loop-depth-2 `j` ref, all 3 counters zeroed by `EBX`, 45-line tail exact; NOT kept: new field pointer mixing pointer and
// direct reads of `lines[j]`, hoists `lea esi,[ebp+0x280]` above the type test, and parts alone give `251`/`252`). With
// `line_pt` inside `if` `237` (`1306 B`, al 190, mk 47, `j` stays spilled; with `position` kept `253`/`252`, no `point`
// `342`/`345`); typed `s_line *line = &context->lines[j]` `254` (all 4 forms); Loop 3 direct `if` no-continue / `result >=`
// / ternary max / no-`type` / `distance`-inside `251`; reusing `type` local `236` (`1306 B`, drops retail's post-call reload);
// Loop 1 `weight*factor` / `score = ...` / inline clamp `253`; inner weight clamp `319`; per-branch weight `313`; `zone`
// ternary + nested leader `251`; Loop 2 if/else `score +=` `266` (mk 50), `* bonus` `253`, `delta.k`-first `252` (mk 61),
// nested band `253`; cover if/else `score +=` `260`; `line_pt` + `zone`/`pos_dist`/all-3-direct `247`-`255`.
// GA32 (59 valid fast trials across 5 batches on the 111 base with 6 callees + 0x1b0780 MATCH; body unchanged):
// `0x1b0710` param order `(actor_index, object_index, ...)` (backed by both retail callers `0x1b0780` and `0x25f290`
// setting `EAX` before `ECX`; keeps `0x1b0710`/`0x1b0780` MATCH) gives `109` on HEAD (`-2`, under keep bar). On HEAD:
// cover/moving locals, commuted score1, if/else cover/moving, `factor < 0.f`, no-`(real)` sqrt, kji sqrt, nested zone,
// nested loop 1 all `111`; `* 12.f`/`weight *=`/`direct leader`/`le_lt`/`ratio` `245`-`246`; `max_dist`/`pos_dist_in_if`
// `246`-`309`; `weight <= 4.f` `260`; `cur_dist`/`range`/`else_12` `319`-`334`; `sqrt(real)` `301`; nested `leader_unit`
// `239` (`mk 13->8`: fixes `0x1df560` SI/CX and all 148 insns of Loop 3/cover/epilogue, flips Loop 2 `+=` to 3-insn).
// Match-only lead: nested `leader_unit` + `double d` x87 `fst` + `0x1b0710` reorder hits `68` (`1306/1306 B`, `al=126`,
// `mk=4`; same with `0x1e4a50` do-while, `continue`, `bonus+=score`, `weight*factor`, `score` ptr, outer/inner swap/rename),
// and adding `ratio`/`excess`/`range_limit`/`weight_ternary`/`l1_bonus`/`num`/`scale`/`max_dist` flips the Loop 2/Loop 3
// `addss` parity to **`mk=3`** (`100`, 120 consecutive Loop 2 + Loop 3 cover insns exact); `pos_dist` combo hits `fd=+0xc0` (`105`).
// M3 lane 1 r179 (H2M_FAST with the same callees, control 111): retail calls 0x1e5240 out of line here; without the
// inline-depth pragma this build expands it at a call one or two conditionals deep and calls it at three, as in the
// matched callers 0xcf040, 0x1b9540 and 0x265d30. Without the pragma: distance3d for the leader distance 364 (1336 B);
// with the body nested under the 0x5b test as well 364; the weapon read through `618 ? call : NULL` there 362 (1336 B).
// The pragma around the 0x1e5240 call alone (diagnostic) 87. With the call one level deeper (an always-true test, not
// keepable): distance3d 87, magnitude3d on the hand delta 76 (1306 B; the leader loop's x87 keep and k, j, i squares
// exact; left: the weight block's XMM1/XMM2 colours, the 0x1df560 and 0x1b0710 argument order, the inner/outer loads
// and the leader score's 3-insn add). Lead: a natural third conditional level around the 0x1e5240 call, then magnitude3d.
// GA35 (29 fast source trials + /Ob1 diagnostic probes across 3 batches with 11 peers MATCH; control 111 at 1306/1306 B,
// +0x52, al=50, mk=13; body unchanged): on HEAD (111), commuted Loop 3 bonus 1 / both / local, nested leader guard without
// local, Loop 1 `weight * factor` / commuted add, commuted weight mul, Loop 2 commuted bonus / add / `outer` decl first,
// nested cover guard, Loop 3 `if/else` bonus 1 (plain and commuted) all tie at `111`; Loop 1 ternary clamp / weight split
// `246`; Loop 3 per-arm `+=` `244`, `< 1` ternary `124`; `0x1b0710` param reorder + commuted bonus 1 `109`; dropping
// `#pragma inline_depth(0)` (or `#pragma inline_depth(1)`) with `actor_get`, `object_get`, `vector3d_from_points3d`,
// `magnitude3d` (with or without `function_1e4a50`) auto-inlines `0x1e5240` (`362`, `1336 B`). Loop 3 `real *score =
// &positions[i].score;` for all 3 adds `246` (top or after `j` loop; `244` with `0x1b0710` reorder; all loops `234`); for
// the first 2 adds only `100` (`1306/1306 B`, `mk=12`, fixes `addss xmm0, [ecx]`, not kept: mixed pointer/direct writes).
// Diagnostic (`/Ob1` on `src/character_tag_accessors.cpp` + dropping `#pragma inline_depth(0)` + real helpers `actor_get`,
// `object_get`, `vector3d_from_points3d`, `magnitude3d` + `0x1b0710` reorder): hits `100` (`al=40`, `mk=3`, fixing `0x1df560`
// SI-before-CX and all 45 Loop 2 insns verbatim; `+ pos_dist` `82` at `+0xc0`, `al=22`; `+ *score` for first 2 Loop 3 adds
// `34`, `mk=1`, matching 181 consecutive insns 407-587 verbatim), but `/Ob1` regresses `0x25eea0` (`0 -> 303`) where retail
// auto-inlines `0x1e5240`.
// GA39 (45 valid + 1 diag fast trials across 3 batches with 11 peers MATCH; control 111 at 1306/1306 B, +0x52, al=133, mk=13;
// body unchanged): dropping `#pragma inline_depth(0)` with `if (!context->unknown5b)` nesting + all real helpers (`actor_get`,
// `unit_weapon_view_get`, `vector3d_from_points3d`, `magnitude3d`, `function_1e4a50`) still auto-inlines `0x1e5240` (`362`,
// `1336 B`), as do `distance3d` (`362`), separate `weapon` (`362`), and `__forceinline` weight/Loop 1/Loop 3 helpers
// (`364`/`362`/`362`; non-forceinline stay out of line, `446`/`897`). Diagnostic `#pragma inline_depth(0)` around only the
// `0x1e5240` call + all real helpers (not kept) reaches `70` (`1306/1306 B`, `343/343 insns`, `mk=4`), fixing `0x1df560`
// SI-before-CX, Loop 1 `1.0f`-before-`0.0f` preheader order, all 42 Loop 2 x87 `fst` insns, and all 148 Loop 3/cover/epilogue
// insns verbatim (including `addss xmm0, [ecx]`), leaving weight XMM1/XMM2, `0x1b0710` order, `inner`/`outer` load order, and
// Loop 2 3-insn `addss`. On HEAD (`111`): `weight` top-decl/zero-init/excess-local, Loop 1 `continue`/`<`/`factor -=`, clean
// team cast, split zone/leader, Loop 2 `continue`/scalar `dx/dy/dz` all `111`; `scale`/literal-`12.f`/`else-12`/`quot`/Loop 1
// `bonus`/`>`+`score+`/separate `weapon`/`d` in `if`/`squad_index`/`ge_gt` `245`-`246` (`1322 B`); `double len_sq`, `weight >
// 0.f && count > 0`, `unknown276 > 0 && count > 0`, and `0x1e4a50`-style `if`/`do-while` (`cover = NULL`) each fix Loop 3
// `addss xmm0, [ecx]` (`mk=12`) while flipping Loop 2 to 3-insn (`245`, `1322 B`, pairs/triples `245`-`246`); Loop 3
// `position`+`geometry` `239`, both-bonuses locals `167`, reversed `<` ternary `124`, `if/else` `line_score` `237`, Loop 2
// `if/else` `score +=` `266`/`265`, `12.f` + `weight < 4.f` `314`.
// M3 lane 5 r259 (H2M_FAST with the same callees and 0x1b0780, MATCH throughout; control 111). A forced-ranking search:
// no priority change moves the weight block; the search's best single decision is the weight's register pick (XMM1 ->
// XMM2) at 95, so the lever is the pick's register score, not the ranking. 0x1b0710's (actor, object, ...) order
// re-measured 109; with the leader distance's unrounded double root kept for the inner compare (a second name for the
// value) 93; with the leader check nested on a one-use leader unit as well 68 (left: the weight block's colours, the
// leader loop's score add and one inner/outer load); that with the leader loop's add written bonus-first 68, and the
// bonus-first add on the reorder alone 109.
// M3 lane 16 r203 (fast screen with the same callees and 0x1b0780, control 111). Reading of the float colours: retail's
// weight, the loop's 0.0 and its 1.0 each sit one register above ours (XMM2, XMM3, XMM4 against XMM1, XMM2, XMM3) and
// the loop's quotient takes XMM1 where ours gets XMM4 last, so in retail XMM1 is held across the weight loop by a value
// coloured ahead of the weight (ranked 57 here); ours has none there (the quotient is a block-local temporary). Forms:
// the quotient named (`real ratio = ...; real factor = 1.f - ratio;`) 246 (1322 B, the quotient stays a temporary in
// XMM4); the factor built as `factor = 1.f; factor -= ...` 111 (same code); the clamp folded into the add as
// `(0.f > factor ? 0.f : factor) * weight` 246 (1322 B); the context's range read once into a two-use local ahead of the
// guard 248 (1322 B); the geometry pointer of the weight loop declared const 111 (same code).
// M3 lane 14 r172 (h2m fast with the same callees and 0x1b0780, MATCH throughout; control 111). Retail calls 0x1e5240
// out of line in six functions (0xcf040, 0x1af810, 0x1b9540, this one, 0x262ba0, 0x265d30); in the matched ones the call
// sits in an else arm of a long if / else-if chain or under three or more tests, here under the 0x5b exit and the 0x618
// test only. On 0x1b0710's (actor, object, ...) order (retail's call sets EAX, then ECX; 109): the whole body nested
// under `if (!context->unknown5b)` 109 (same code); the leader distance's squared sum named ahead of the root 109 (same
// code); the leader index read from the squad at each use (no local) 243 (1322 B); inner and outer through sqrtf 261
// (1308 B). Body unchanged.
// M3 lane 4 r278 (fast screen with the same callees, 0x1b0780 and 0x1e1f20: without 0x1e1f20 the reduced image builds
// this function at 324 / 1338 B; control 111). Diagnostic: `/Ob1` on this file with the inline-depth pragma dropped 364
// (1336 B): 0x1e5240 is still expanded here, so the caller's own inline level does not keep it out of line. Forms: the
// leader index named ahead of the zone test (three uses) 287; the leader band test as `distance >= inner && distance <
// outer` 245 (1322 B); the leader bonus set to 12 in an else arm 200 (1308 B); each loop declaring its own counter 111
// (same code); the weapon-range weight as an `if (range > 1.5 max) ... else if (range > max)` chain 246 (1322 B).
// M3 lane 13 r175 (fast screen with the same callees and 0x1b0780, MATCH throughout; control 111). Colouring order: the
// weight (ranked 57) is coloured with only XMM0 taken (the weight loop's limit and factor), so it takes XMM1; retail's
// XMM2, with the loop's 0.0 and 1.0 in XMM3 and XMM4, needs the loop's quotient coloured ahead of all three in XMM1, and
// here the quotient is a block temporary placed last (XMM4). Forms that fold back to this body's weight loop and only
// flip the leader loop's add to the three-instruction form: the quotient assigned first with `factor = 1.f - factor`
// 246 (1322 B); `factor = unknown18; factor /= range; factor = 1.f - factor` 245; a ratio local divided in place 245; a
// ratio local with `factor = 1.f; factor -= ratio` 246; the context's range in a two-use local under a nested position
// test 246. The factor as `(range - distance) / range` 306. BLOCKED-BY 0x1e5240: its call site here needs one more
// written conditional level before the inline-depth pragma can go and the real helpers be used.
// The weight and quotient still exchange XMM homes. Standard maximum at the weapon floor, position floor or both 398/394/455.
// Floor-first weapon band with guarded/selected ramp 315/315. Separate eligibility exits with normalized distance, range, or both operands 242/246/242.
// Bounded position pointers 330, enabled runs 417, qualifying-position search 372, weighted count 349,
// weight in loop condition 325. Leader band width 272, squared query outputs separate from the radii
// 109, common full weight 245, band-relative coordinates 272. The squared outputs fix the radii reload
// order at 1306 bytes. The first weight and quotient registers still differ; the two-point gain was held.
// M3 lane 6 r265 (fast screen with 0x1e5240, 0x1b0710, 0x1b0780, 0x1df560, 0xb9dd0, 0x267a80 and 0x1e1f20, all MATCH;
// control 111): the range weight as `weight * (1.f - ...)` 111 (same code); the weight floor as `if (4.f > weight)` 315
// (1322 B); the leader distance kept as the unrounded double root for the band test, rounded only in the bonus, 254;
// the weapon fetched through `unknown618 ? call : NULL` 245 (1322 B); the weight loop's product stored into the factor
// before the add 246 (1322 B). Body unchanged.
// M3 lane 15 r169 (fast screen with 0x1e5240, 0x1b0710, 0x1b0780, 0x1df560, 0xb9dd0, 0x267a80 and 0x1e1f20, all MATCH;
// control 111). Colouring reading: the weight (ranked 57, blocks 1-16) takes XMM1 with no score on any register; in
// retail the loop's quotient is the same block temporary, so XMM1 is free for it only because the weight sits in XMM2.
// Forms: the range band written positive-first (`if (range > 1.5 max) weight = 4.f; else if (range > max) ...`) 246
// (1322 B); the weapon pointer const 111; the 4.0 floor moved after the weapon block (no weapon leaves 12) 111; the
// weight loop reading `positions[i].geometry` directly without the geometry pointer 111 (the same code each); the
// weapon fetched into a pointer preset to NULL ahead of the 0x618 test 246 (1322 B). Body unchanged.
// M3 lane 11 r193 (fast screen with 0x1e1f20, 0x1e5240, 0xb9dd0, 0x1b0710, 0x1df560, 0x267a80 and 0x1b0780, all MATCH;
// control 111). Float colouring: the weight is a candidate only over the weight loop (priority 16) and is coloured with
// XMM1 free; the 0.0 and 1.0 follow and the quotient stays a block temporary, so retail's order needs the quotient
// ranked ahead of the weight. Forms: the weight loop's guard as `geometry->unknown18 < context->unknown18` 111; its add
// as `score = factor * weight + score` 111; the factor declared at the loop body's top 111 (the same code each);
// `factor *= weight; score += factor;` 246 (1322 B); the position's distance in a one-use local inside the guarded block
// 246 (1322 B); the weapon band as an if / else-if chain re-measured 246. The matched 0x25eea0 in this file expands
// 0x1e5240 at its entry in retail, so the call here is a per-site decision. Body unchanged.
// M3 lane 13 r182 (fast screen with 0x1e5240, 0x1b0710, 0x1b0780, 0x1df560, 0xb9dd0, 0x267a80 and 0x1e1f20, all MATCH;
// control 111). Colouring reading: the weight's range covers the weapon block and the weight loop only, and no candidate
// coloured ahead of it there holds XMM1 (the loop's limit and factor hold XMM0), so it takes XMM1; retail's XMM2 fits a
// weight that overlaps a higher-ranked XMM1 holder (the leader loop's and the line loop's XMM1 candidates rank 104 and 68),
// after which the weapon temporaries and the quotient fall to XMM1 as block temporaries, as retail shows. Forms: one
// `fraction` local for the band ramp and the loop's quotient 245 (1322 B; both fold back, the weight block unchanged); the
// band excess named where it is computed 111; the 1.5 band test written `range * 1.5f < distance` 111 (the same code
// each); the weapon's range in a four-use local 334 (1322 B); `scored` declared just ahead of the leader block 324.
// Body unchanged.
// M3 lane 8 r265 (fast screen with 0x1e5240, 0x1b0710, 0x1b0780, 0x1df560, 0xb9dd0, 0x267a80 and 0x1e1f20, all MATCH;
// control 111). Float ranking: the weight (57, blocks 1-16) is placed with no score on any register, and nothing ranked
// above it holds XMM1 there; 0x1e5240's chain (0x1e1f20, 0x1e5280) uses no float register, so the call the weight lives
// across adds no score either. Forms: loop 1 through a `position` pointer with the geometry taken from it 245 (1322 B);
// the factor as `fraction = distance / range; factor = 0.f; if (fraction < 1.f) factor = 1.f - fraction;` 229 (1322
// B); the weapon band as `if (excess > 1.5 range) weight = 4.f; else if (...) weight *= ...;` 111 (same code); the
// weight declared with the function's top locals 130; the context range named per position ahead of the guard 248
// (1322 B). Body unchanged.
// M3 lane 5 r281 (control 111). The weight is coloured after the loop's factor has XMM0 and takes XMM1; no candidate
// ranked above it holds XMM1 over its range, and the 0.0/1.0 constants follow in XMM2/XMM3. Retail's colours (weight
// XMM2, 0.0 XMM3, 1.0 XMM4, quotient XMM1) need such a holder. Forms: the 4.0 floor inside the computed arm 308; the
// weight test as `weight > 0.f && count > 0` 245; the loop clamp as `factor < 0.f` 111 and the weapon fetch folded
// into the 0x618 test 111 (the same code each); the context's +0x61c distance in a three-use local 319 (the weight
// still XMM1). Body unchanged.
// M3 lane 7 r265 (fast screen with 0x1e5240, 0x1b0710, 0x1b0780, 0x1df560, 0xb9dd0, 0x267a80 and 0x1e1f20, all MATCH;
// control 111). Dead initialised locals as a diagnostic, 1 to 32 at the top or 1 to 8 just ahead of the weight loop:
// 111 at every count; the loop's quotient named with 0 to 8 of them 246 (1322 B) at every count, so neither the
// weight's register nor the score-add form is a symbol-count state. Allocator reading: the weight is placed with only
// XMM0 taken and takes XMM1; retail's weight XMM2, 0.0 XMM3, 1.0 XMM4 and quotient XMM1 are what a quotient coloured
// as a candidate ahead of the weight would give. Forms: the weapon ramp written range first 111 (same code); the actor
// pointer formed after the early return 251 (1308 B); the cover bonus ramp as `cover_bonus *= 1.f - ...` 245 (1322 B:
// the cover loop and epilogue are then retail's to the instruction, aligned 48 -> 43, but the leader loop's add turns
// to three instructions); the leader block's flag set ahead of its loop 150. Body unchanged.
// M3 lane 12 r226 (fast screen with 0x1e5240, 0x1b0710, 0x1b0780, 0x1df560, 0xb9dd0, 0x267a80 and 0x1e1f20, all MATCH;
// control 111). Without the inline-depth pragma: alone 364 (1336 B); magnitude3d plus the whole body nested under
// `if (!context->unknown5b)` 364; the weapon fetched as `unknown618 ? call : NULL` 362 or inside `unknown618 &&
// (weapon = call) != NULL` 364; the weight block as a forceinline helper 364 (each 1336 B, 0x1e5240 expanded). Only one
// more two-way split ahead of the call keeps it a call. LEAD (match-only, held as a patch): the pragma dropped, the fetch
// written `unknown618 ? call : NULL` inside the `if (unknown618)` block (the repeated test folds away), magnitude3d for
// the leader distance, actor_get, `object_get(leader)->team` and 0x1b0710 taking (actor, object, ...) (retail's call sets
// EAX before ECX; 0x1b0710 and 0x1b0780 still match) 68 at 1306 B (0x1df560's setup, the leader loop's x87 keep and the
// cover loop all retail's); the same with vector3d_from_points3d 68 (70 before the reorder); with 0x1e4a50 for the cover
// walk 89. Left on the lead: the weight (one web from the top to the weight loop, ranked 57) takes XMM1 with nothing ranked
// above it holding XMM1 there; a forced-ranking search moves it to XMM2 for 52, and retail's loop colours then need the
// loop's quotient as a register candidate ranked ahead of the weight (it is a block temporary here: named 68, divided in
// place 100, `factor -= ratio` 68). The leader add's two-instruction form and the cover loop's first add flip together
// with the expression-node count ahead of them (diagnostic paren pairs 1/2/3: 87/100/68; dead locals 1-7 inert), and the
// inner/outer preheader loads stay outer-first (outer declared first 68).
// M3 lane 14 r198 (fast screen with 0x1e5240, 0x1b0710, 0x1b0780, 0x1df560, 0xb9dd0, 0x267a80 and 0x1e1f20, all MATCH;
// control 111). KEPT 111 -> 89: the weight loop's quotient named and clamped through the maximum macro,
// `MAX(0.f, 1.f - fraction)`; and the cover ramp in place, `cover_bonus *= 1.f - ...`. The round also had 0x1b0710 taking
// (actor, object, ...) for 87 (1306 B, first difference +0xca; retail's call sets EAX, then ECX; 0x1b0710 and 0x1b0780
// still match either way); review held that reorder, since only this function's score picks the order. The macro reads the quotient twice, so the quotient stays a register candidate ranked ahead of
// the weight and takes XMM1; the weight then takes XMM2 and the loop's 0.0 and 1.0 XMM3 and XMM4: the weight block and
// the weight loop are retail's except the order of the preheader's two constant loads. Parts: the clamp alone 223 (1322
// B, the leader add turns to three instructions); with the cover ramp in place 89 (the same with a `factor` local 89);
// the reorder then 87. The clamp as a plain ternary `0.f > 1.f - fraction ? 0.f : 1.f - fraction` 224, with `weight *=
// ...` 89, with all three ramps in place 89; the unnamed quotient under the same ternary 111 (the old code).
// Rank reading of the three score adds (last reassociation pass): the score read weighs 0x0008, 0x4008, 0x8008 or
// 0xc008. The leader add is retail's (bonus first) only at 0x0008 and the cover loop's first add (ternary first) only at
// 0x0008 or 0x4008. Each spelling moves the three reads together (parentheses around `1.f - fraction` +0x4000, an
// in-place cover or leader ramp +0x8000, an in-place weight ramp +0xc000) and the cover read stays 0x8000 above the
// leader's, so one of the two adds is always off on this body. That distance moved only with: the cover loop without its
// geometry pointer (0: both adds retail's, but the frame and the entry registers change, 338); a position pointer ahead
// of the geometry pointer (0x4000; the cover loop then walks +0x4c, 205); a point pointer alone (0x4000; the cover
// loop's registers change, 207); a score pointer for the three cover adds (0xc000). One to four dead initialised locals ahead
// of the cover loop, a `type` local used at every test, scalar deltas and a separate move result do not move it.
// Other forms: one function-scope local carrying the weapon ramp across its test and reused for the loop's quotient 246
// (the weapon part becomes a candidate in XMM0, the quotient stays a temporary); that local shared with the leader
// distance or with the cover loop's nearest 246-247; the quotient divided in place in it 112; diagnostics with a value
// set under a test (quotient 305, leader distance 332, nearest 349).
// LEAD (match-only, held as a patch): lane 12 r226's lead on this body (the inline-depth pragma dropped, the repeated
// 0x618 test around the weapon fetch, actor_get, object_get, magnitude3d) 44 at 1306 B, first difference +0x128, 7
// aligned rows: everything is retail's except the leader preheader's two loads (retail loads inner, then outer) and
// the leader add's three-instruction form. With the cover ramp written out again 76 (first difference +0x20e, 10
// aligned rows: the same two loads and the cover loop's first add). The two loads go out in ascending symbol number
// and outer is numbered first (the call evaluates its last argument first); declaration order or scope, `distance <
// outer`, nested band tests and `* bonus` do not move them, `distance >= inner` 212.
// M3 lane 12 r229 (fast screens with 17 peers MATCH; control 89, 22 aligned rows of 343). KEPT 89 -> 44 (1306 B, first
// difference +0x128, 7 aligned rows): the inline-depth pragma narrowed from the whole body to the 0x1e5240 call statement
// (retail calls it out of line here; main's pragma did that for the whole body), so the existing helpers expand: actor_get,
// object_get(leader)->team, vector3d_from_points3d and magnitude3d for the leader distance; 0x1b0710's two outputs taken
// into their own squared locals, the radii named from their roots; the leader ramp in place, `bonus *= 1.f - ...`. Parts:
// the pragma narrowed alone 89 (same code); with the helpers 78 (the hand delta the same, 78; without magnitude3d 217,
// 1322 B); then the leader ramp in place 46, the cover ramp written out 46, or the weight ramp in place 46; leader and
// weight in place 65; cover written out and leader in place 78; the radii's two roots swapped 50; the leader add commuted
// 46; the quotient parenthesised 46; the cover loop's first value named 46 (78 without the leader ramp); distance3d for the
// leader distance 100 (233 with the leader ramp, 1322 B); then the squared outputs separate 44 (the leader preheader's two
// loads become retail's); on that, the leader ramp as before 76, the cover ramp written out 44, the weight ramp in place
// 44, leader and weight in place 63, cover written out and leader in place 76, the leader loop without its geometry
// pointer 50 (84 with the old leader ramp), the weight loop without it 44. The pragma set again ahead of the next function
// as well lost 0x25fb60 and 0x25f7b0 (the file already resets the depth after this body). Left: 0x1b0710's register setup
// (retail sets EAX, then ECX, at both of its retail calls, here and in 0x1b0780) and the leader add's three-instruction
// form (the leader and cover score reads stay 0x8000 apart, so one of the two adds is off on each ramp spelling). LEAD
// (held, a 2 gain): 0x1b0710 taking (actor, object, ...) on this body 42 (5 aligned rows, only the leader add left); 44
// with the radii as before.
// @retail 0x25f290
void __stdcall function_25f290(
	long actor_index,
	s_type_967e20 *context,
	short count,
	s_type_b36ac5 *positions)
{
	s_actor_firing_view *actor = (s_actor_firing_view *)actor_get(actor_index);
	short i;
	bool scored = false;

	if (context->unknown5b)
	{
		return;
	}

	real weight = 12.f;

	if (context->unknown618)
	{
#pragma inline_depth(0)
		s_character_weapon *weapon = (s_character_weapon *)function_1e5240(actor_index);
#pragma inline_depth()

		if (weapon)
		{
			if (!(context->unknown61c > weapon->unknown0c * 1.5f))
			{
				if (context->unknown61c > weapon->unknown0c)
				{
					weight = (1.f - (context->unknown61c - weapon->unknown0c) * weapon->unknown0c * 2.f) * weight;
				}
			}
			else
			{
				weight = 4.f;
			}
			if (!(weight > 4.f))
			{
				weight = 4.f;
			}
		}
	}

	if (weight > 0.f)
	{
		for (i = 0; i < count; i++)
		{
			s_firing_position_geometry *geometry = &positions[i].geometry;

			if (positions[i].unknown4c && context->unknown18 > geometry->unknown18)
			{
				real fraction = geometry->unknown18 / context->unknown18;

				positions[i].score += MAX(0.f, 1.f - fraction) * weight;
			}
		}
	}

	if (actor->unknown030 != NONE)
	{
		s_squad_firing_view *squad = (s_squad_firing_view *)(g_51e9d8->data + (actor->unknown030 & 0xffff) * sizeof(s_squad_firing_view));
		s_firing_zone_view *zone = squad->zone_index != NONE ? &((s_scenario_zone_view *)g_4e0350)->zones[squad->zone_index] : NULL;

		if (zone && ((zone->flags & 0x10) || ((zone->flags & 0x20) && zone->unknown4e != NONE)) &&
			squad->leader_index != NONE &&
			!function_1df560(actor->unknown024, object_get(squad->leader_index)->team))
		{
			long leader_index = squad->leader_index;
			real inner_squared;
			real outer_squared;
			point3f origin;

			function_1b0710(leader_index, actor_index, &inner_squared, &outer_squared);
			real inner = (real)sqrt((double)inner_squared);
			real outer = (real)sqrt((double)outer_squared);
			function_b9dd0(leader_index, &origin);
			for (i = 0; i < count; i++)
			{
				s_firing_position_geometry *geometry = &positions[i].geometry;

				if (positions[i].unknown4c)
				{
					vector3f delta;
					real distance;
					real bonus = 12.f;

					vector3d_from_points3d(&origin, &geometry->position, &delta);
					distance = magnitude3d(&delta);
					if (!(inner > distance) && outer > distance)
					{
						bonus *= 1.f - (distance - inner) / (outer - inner);
					}
					positions[i].score += bonus;
				}
			}
			scored = true;
		}
	}

	if (context->unknown276 > 0)
	{
		for (i = 0; i < count; i++)
		{
			s_firing_position_geometry *geometry = &positions[i].geometry;
			short behind_cover = 0;
			short exposed = 0;
			short moving = 0;

			if (!positions[i].unknown4c)
			{
				continue;
			}

			real nearest = 3.4028235e38f;

			for (short j = 0; j < context->line_count; j++)
			{
				short type = context->lines[j].type;
				real distance = 0.f;

				if (type == 0 || type == 1)
				{
					short result = function_267a80(&context->lines[j].point, &context->lines[j].direction, &geometry->position, &distance, 0);

					if (nearest > distance)
					{
						nearest = distance;
					}
					if (context->lines[j].type == 0)
					{
						if (exposed <= result)
						{
							exposed = result;
						}
					}
					else if (context->lines[j].type == 1)
					{
						if (behind_cover <= result)
						{
							behind_cover = result;
						}
					}

					if (result == 0 && context->unknown55)
					{
						result = function_267a80(&context->lines[j].point, &geometry->unknown40, &geometry->position, NULL, 0);
						if (moving <= result)
						{
							moving = result;
						}
					}
				}
			}

			positions[i].score += behind_cover >= 2 ? 0.f : behind_cover >= 1 ? 1.5f : exposed >= 2 ? 4.f : exposed >= 1 ? 6.5f : 10.f;
			positions[i].score += moving >= 2 ? 0.f : moving >= 1 ? 3.f : 6.f;

			if (!scored)
			{
				long tag_index = actor->unknown054;

				while (tag_index != NONE)
				{
					s_character_cover_view *character = (s_character_cover_view *)g_4e3b44[tag_index & 0xffff].bytes;

					if (character->cover_count > 0)
					{
						if (character->cover && (character->cover->flags & 4) && 15.f > nearest)
						{
							real cover_bonus = 10.f;

							if (nearest > 3.f)
							{
								cover_bonus *= 1.f - (nearest - 3.f) * 0.083333336f;
							}
							positions[i].score += cover_bonus;
						}
						break;
					}
					tag_index = character->parent_tag_index;
				}
			}
		}
	}
}
#pragma inline_depth(255)

PRIVATE __forceinline s_actor_view *function_25fb61(long arg_0)
{
	return (s_actor_view *)(g_4f55f0->data + (arg_0 & 0xffff) * sizeof(s_actor_view));
}

// @retail 0x25fb60
bool __stdcall function_25fb60(long actor_index, s_type_967e20 *context, s_type_b36ac5 *position)
{
	s_actor_view *actor = function_25fb61(actor_index);

	if (context->unknown56 ||
		(context->unknown5a && (!position || position->unknown58)) ||
		(context->unknown58 && (!position || position->unknown59)))
	{
		if (!position)
		{
			context->unknown680 += 15.f;
		}
		else if (position->unknown4c)
		{
			if (function_29e050(context->unknown60c, actor->unknown26c, position->definition, position->reference, &context->unknown6a0))
			{
				position->score += 15.f;
			}
			else
			{
				position->unknown4d = true;
				if (!context->unknown14)
				{
					position->unknown4c = false;
				}
			}
		}
	}
	bool local_0 = true;
	if (position)
	{
		local_0 = position->unknown4c;
	}
	return local_0;
}

// @retail 0x25fc30
bool __stdcall function_25fc30(
	long unused,
	s_type_967e20 *context,
	s_type_b36ac5 *position)
{
	bool local_0;
	if (position)
	{
		if (!context->unknown11)
		{
			long time = g_510c54->game_time;
			short x = 0;
			long start = NONE;
			s_game_time_globals *globals = g_510c54;
			bool flag = true;

			if (position->type == 0 && position->unknown18 < 6.f)
			{
				start = time;
				x = 7;
				flag = false;
			}

			if (context->unknown10)
			{
				if (flag)
				{
					position->score += 15.f;
				}
			}
			else if (!flag)
			{
				position->unknown4d = true;
				if (!context->unknown14)
				{
					position->unknown4c = false;
				}
			}

			if (position->unknown4c)
			{
				real local_1 = 10.f;
				real a = 0.f;

				if (start != NONE)
				{
					real scaled = globals->field_2_3 * local_1;
					long rounded;

					__asm
					{
						fld scaled
						fistp rounded
					}

					if (start + rounded < time)
						goto use_full;
					if (start < time)
						a = (time - start) * globals->rate;
				}
				else
				{
use_full:
					a = local_1;
				}
				position->score += a;

				real b = 0.f;
				if (x < 4)
				{
					b = (4 - x) * 5.f;
				}
				position->score += b;
			}
		}

		local_0 = position->unknown4c;
	}
	else
	{
		local_0 = false;
	}

	return local_0;
}

// @retail 0x25fd50
bool __stdcall function_25fd50(
	long unused,
	s_type_967e20 *context,
	s_type_b36ac5 *position)
{
	if (context->unknown618)
	{
		if (!position)
		{
			context->unknown680 += 15.f;
		}
		else
		{
			real value = 0.f;

			if (position->unknown58)
			{
				switch (position->type)
				{
				case 2:
					value = 15.f;
					break;
				case 3:
					value = 8.f;
					break;
				case 0:
				case 1:
					value = 6.f;
					break;
				case 4:
					value = 12.f;
					break;
				}
			}
			else
			{
				switch (position->type)
				{
				case 2:
					value = 12.f;
					break;
				case 4:
					value = 10.f;
					break;
				case 3:
					value = 4.f;
					break;
				case 1:
					if (position->definition->flags & 0x10)
					{
						break;
					}
				case 0:
					position->unknown4d = true;
					if (!context->unknown14)
					{
						position->unknown4c = false;
					}
					break;
				}
			}

			position->score += value;
		}
	}

	if (!position)
	{
		return true;
	}

	return position->unknown4c;
}

// @retail 0x25fe50
bool __stdcall function_25fe50(
	long unused,
	s_type_967e20 *context,
	s_type_b36ac5 *position)
{
	if (context->unknown618)
	{
		if (!position)
		{
			context->unknown680 += 10.f;
		}
		else
		{
			real value = 0.f;

			switch (position->type)
			{
			case 1:
			case 4:
				value = 2.f;
				break;
			case 0:
				value = 10.f;
				break;
			case 2:
			case 3:
				value = 0.f;
				break;
			}

			position->score += value;
		}
	}

	if (!position)
	{
		return true;
	}

	return position->unknown4c;
}

// @retail 0x25fee0
bool __stdcall function_25fee0(
	long unused,
	s_type_967e20 *context,
	s_type_b36ac5 *position)
{
	if (context->unknown618)
	{
		if (!position)
		{
			context->unknown680 += 20.f;
		}
		else
		{
			real value_storage = 0.f;
			real &value = value_storage;

			switch (position->type)
			{
			case 0:
				value = 20.f;
				break;
			case 1:
				value = 10.f;
				break;
			default:
				{
					real d = context->unknown61c - 7.5f;
					if (d < 0.f || position->unknown30 > d * d)
					{
						position->unknown4d = true;
						if (!context->unknown14)
						{
							position->unknown4c = false;
						}
					}
				}
				break;
			}

			position->score += value;
		}
	}

	if (!position)
	{
		return true;
	}

	return position->unknown4c;
}

// @retail 0x25ff90
bool __stdcall function_25ff90(
	long unused,
	s_type_967e20 *context,
	s_type_b36ac5 *position)
{
	if (context->unknown618)
	{
		if (!position)
		{
			context->unknown680 += context->unknown644 ? 6.f : 15.f;
		}
		else
		{
			real value = 0.f;

			switch (position->type)
			{
			default:
				if (!context->unknown644)
				{
					position->unknown4d = true;
					if (!context->unknown14)
					{
						position->unknown4c = false;
					}
				}
				break;
			case 1:
				value = context->unknown644 ? 2.5f : 5.f;
				break;
			case 0:
				value = context->unknown644 ? 6.f : 15.f;
				break;
			}

			position->score += value;
		}
	}

	if (!position)
	{
		return true;
	}

	return position->unknown4c;
}
// @retail 0x260060
void function_260060(
	long a,
	short b,
	s_type_967e20 *context,
	s_type_b36ac5 *position)
{
	for (firing_position_pre_evaluator *e = g_44ad90; e->proc; e++)
	{
		if ((1 << context->type) & e->flags)
		{
			e->proc(a, context, b, position);
		}
	}
}

// @retail 0x2600a0
bool function_2600a0(
	long a,
	s_type_967e20 *context,
	s_type_b36ac5 *position)
{
	bool result = true;

	for (firing_position_post_evaluator *e = g_44adf0; result && e->proc; e++)
	{
		if ((1 << context->type) & e->flags)
		{
			result = e->proc(a, context, position);
		}
	}

	return result;
}

// @retail 0x2600e0
bool __stdcall function_2600e0(
	long a,
	long b,
	void *unused)
{
	s_type_b36ac5 *pa = &g_51eca0[a];
	s_type_b36ac5 *pb = &g_51eca0[b];

	if (pa->unknown4c != pb->unknown4c)
	{
		return (pa->unknown4c ? -1 : 1) > 0;
	}
	if (pa->unknown4d != pb->unknown4d)
	{
		return (pa->unknown4d ? 1 : -1) > 0;
	}
	if (pa->score > pb->score)
	{
		return false;
	}
	if (pb->score > pa->score)
	{
		return true;
	}
	return false;
}
firing_position_pre_evaluator g_44ad90[12] =
{
	{-1, function_25dd50},
	{0x1, function_25eea0},
	{0x4d, function_25f290},
	{0x1, function_25eb00},
	{0x10, function_25ec90},
	{0x100, function_25ed60},
	{0x82, function_25eb70},
	{0x20, function_25e800},
	{0x8, function_25e780},
	{0x6, function_25edd0},
	{0xd, function_25e430},
};

firing_position_post_evaluator g_44adf0[12] =
{
	{0x41, function_25ff90},
	{0x8, function_25fee0},
	{0x6, function_25fd50},
	{0x20, function_25fc30},
	{0x80, function_25fe50},
	{-1, function_25fb60},
};

bool (__stdcall *g_comparator)(long, long, void *) = function_2600e0;

void function_1e3b00(long object_index, long mode, point3f const *reference,
	void const *unknown0, void const *unknown1, point3f *position);
short __stdcall function_272af0(s_match_globals *arg_0, point3f const *arg_1);
short __stdcall function_1c8df0(short arg_3, point3f const *arg_1, point3f const *arg_4, short arg_2,
	long arg_0, long arg_5, bool arg_6, bool arg_7, bool arg_8, long *arg_9);
real normalize2d(point2f *v);

/* the whole result 0x1697c0 fills: 0x5c bytes, where the shared view stops
   at 0x4c */
struct s_collision_result_25f7b0
{
	long type;
	real t;
	point3f point;
	byte unknown14[0x24 - 0x14];
	short unknown24;
	byte unknown26[0x5c - 0x26];
};

/* what an actor at origin sees of a target point: 0 clear, 2 blocked close by the target, 4 blocked or out of sight;
   the parameters follow retail's setup, which evaluates them last to first (the parent test, the cluster, the origin) */
static __forceinline short target_sight_type(point3f const *origin, short origin_cluster, short target_cluster,
	point3f const *target, bool parented)
{
	short type;
	if (clusters_visible_11c010(origin_cluster, target_cluster))
	{
		s_collision_result_25f7b0 collision;
		collision.unknown24 = NONE;
		long flags = 0x15808c2f;
		if (parented)
			flags = 0x15808c0f;
		vector3f direction;
		vector3d_from_points3d(origin, target, &direction);
		if (!function_1697c0(flags, origin, &direction, NONE, NONE, (s_collision_result_1697c0 *)&collision))
		{
			type = 0;
		}
		else
		{
			real fraction = collision.t;
			vector3f offset;
			vector3d_from_points3d(origin, target, &offset);
			real distance = (real)sqrt(length_sq3f(&offset));
			if (distance < 1.f)
				type = 4;
			else if (distance * fraction < 1.f)
				type = 2;
			else
				type = 4;
		}
	}
	else
	{
		type = 4;
	}
	return type;
}

// @retail 0x25f7b0
void __stdcall function_25f7b0(long arg_0, s_type_967e20 *arg_1, s_type_b36ac5 *arg_2)
{
	s_actor_view *local_0 = actor_get(arg_0);
	short local_1 = *(short *)arg_1;
	if (local_1 == 5 && !arg_1->unknown11)
	{
		if (arg_2->unknown18 < 6.f)
		{
			point3f local_2;
			function_1e3b00(local_0->unknown018, 1, &arg_2->position, NULL, NULL, &local_2);
			long local_3;
			if (arg_2->definition->flags & 8)
				local_3 = function_272af0(g_4e0348, &arg_2->position);
			else
				local_3 = arg_2->definition->unknown12;
			arg_2->type = target_sight_type((point3f *)((byte *)local_0 + 0x22c), *(short *)((byte *)local_0 + 0x254),
				(short)local_3, &local_2, local_0->unknown26c != NONE);
		}
		else
		{
			arg_2->type = 4;
		}
	}
	else
	{
		long local_14 = 0;
		void const *local_15;
		vector3f const *local_16;
		vector3f local_17;
		long local_18;
		if (local_1 == 1 || local_1 == 2)
		{
			local_18 = 2;
			local_16 = NULL;
			local_15 = NULL;
		}
		else if (*((byte *)arg_1 + 0x5fc))
		{
			local_18 = 3;
			local_15 = (byte *)arg_1 + 0x600;
			vector3d_from_points3d(&arg_2->position, (point3f *)((byte *)arg_1 + 0x62c), &local_17);
			if (normalize2d((point2f *)&local_17) > 0.f)
			{
				local_17.k = 0.f;
				local_16 = &local_17;
			}
			else
				local_16 = &local_0->unknown290;
		}
		else
		{
			local_18 = 1;
			local_16 = NULL;
			local_15 = NULL;
		}
		byte *local_20 = (byte *)function_1e5240(arg_0);
		if (local_20 && (*local_20 & 2))
			local_18 = 2;
		point3f local_21;
		function_1e3b00(local_0->unknown018, local_18, &arg_2->position, local_16, local_15, &local_21);
		if ((short)local_18 == 2 && arg_2->unknown5c == 3)
			local_21.z -= 0.1f;
		switch (*(short *)arg_1)
		{
		case 1:
		case 3:
			local_14 = 1;
			break;
		case 2:
			local_14 = 0;
			if (!(arg_2->definition->flags & 0x10))
				local_14 = 1;
			break;
		}
		bool local_22 = *(short *)arg_1 != 2 && *(short *)arg_1 != 1;
		short local_23;
		if (arg_2->definition->flags & 8)
			local_23 = function_272af0(g_4e0348, &local_21);
		else
			local_23 = arg_2->definition->unknown12;
		arg_2->type = function_1c8df0(local_23, &local_21, (point3f const *)((byte *)arg_1 + 0x638),
			*(short *)((byte *)arg_1 + 0x660), *(long *)((byte *)arg_1 + 0x648),
			local_14, true, local_0->unknown26c != NONE, local_22, NULL);
	}
}
