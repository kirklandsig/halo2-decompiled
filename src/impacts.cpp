// @flags /O2 /arch:SSE /Gr
/* IMPACTS.CPP: the havok contact impacts (sounds and effects played where
   two havok components touch): a data array of 0x20 impacts of 0xa0 bytes
   and one of 0x20 impact arrays (the impacts of one component) */

#include "unknown_11c920.h"
#include "globals.h"
#include "data_array.h"
#include "unknown_0259d0.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "unknown_1cec30.h"
#include "impacts.h"
#include "unknown_1428b0.h"
#include "object_queries.h"
#include "object_markers.h"
#include "object_tag_definitions.h"
#include <math.h>
#include <string.h>

class c_class_227600
{
public:
	static bool function_227600(long impact_definition_index, c_type_47f957 material_a,
		c_type_47f957 material_b, c_type_47f957 impact_material_a,
		c_type_47f957 impact_material_b);
};

struct s_impact
{
	short salt;
	union
	{
		byte flags;
		struct
		{
			byte flag0 : 1;
			byte component_b_faster : 1;
			byte flags2 : 6;
		};
	};
	char sort_index;
	real priority;
	short reference_count;
	char age;
	char unknownb;
	char type;
	char unknownd;
	bool unknowne;
	byte unknownf;
	char unknown10;
	bool unknown11;
	byte unknown12[2];
	real unknown14;
	real unknown18;
	char unknown1c;
	char unknown1d;
	char unknown1e;
	char unknown1f;
	char unknown20;
	byte unknown21[3];
	long component_a;
	long component_b;
	c_type_47f957 material_a;
	c_type_47f957 material_b;
	long looping_sound_a;
	long looping_sound_b;
	long effect_a;
	long effect_b;
	real unknown40;
	real unknown44;
	real unknown48;
	real unknown4c;
	vector3f unknown50;
	vector3f normal;
	point3f position;
	point3f local_position_a;
	point3f local_position_b;
	real unknown8c;
	char unknown90;
	char unknown91;
	byte unknown92[2];
	long time;
	real unknown98;
	s_physics_model_shape_key shape;
};

/* the objects as the impacts see them */
struct s_impact_object
{
	long definition_index;
	byte unknown04[0x28 - 0x4];
	s_location location;
	byte unknown30[0x70 - 0x30];
	vector3f unknown70;
	vector3f unknown7c;
	vector3f velocity;
};

struct s_impact_object_header
{
	short salt;
	byte flags;
	byte type;
	byte unknown04[4];
	s_impact_object *object;
};

PRIVATE inline s_impact_object_header *impact_object_header_get(long object_index)
{
	return (s_impact_object_header *)g_4e0300->data + (object_index & 0xffff);
}

/* the impacts of one havok component */
struct s_impact_array
{
	short salt;
	short count;
	long impacts[15];
};

/* what a player is to the impacts: its local player index */
struct s_impact_player
{
	byte unknown00[0x28];
	short local_index;
};

/* the two data arrays (defined in unknown_03d380.cpp, whose game state
   callbacks clear them) */
extern s_record_pool *g_51ebfc;
extern s_record_pool *g_51ec00;
long g_502138;
long g_50213c[32];
/* retail startup initializer 378170 */
real g_55c2d0 = 0.52532196f;

struct s_small_index;
short function_0b67a0(const s_small_index *data);
point3f *function_b9dd0(long object_index, point3f *result);
real function_30bf0(vector3f *v);

/* the havok components (src/unknown_1cec30.cpp, src/unknown_0dc3a0.cpp) */
void havok_component_contact_properties_get(s_havok_component const *component, long contact_index, long *property_a, long *property_b);
void function_141590(transform4x3f const *in, transform4x3f *out);

#define MIN(a, b) ((a) > (b) ? (b) : (a))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define PIN(value, minimum, maximum) ((value) < (minimum) ? (minimum) : ((value) > (maximum) ? (maximum) : (value)))

PRIVATE inline long game_seconds_to_ticks_round(real seconds)
{
	real ticks = g_510c54->field_2_3 * seconds;
	long result;

	__asm
	{
		fld ticks
		fistp result
	}
	return result;
}

long function_146650(void);

PRIVATE inline s_player_state *local_player_state(long local_index)
{
	s_player_state *result = NULL;

	if (local_index != NONE && g_4686c4 != NONE)
	{
		s_player_4e9bd4 *player = &g_4e9bd4[local_index];
		result = &player->state;
	}
	return result;
}

/* the looping sounds (src/unknown_18a2f0.cpp) */
word *function_18a5e0(long datum_index);
long function_18a6c0(long tag_index, long value);
void function_18a720(long datum_index, bool set);

/* the sound and effect callees (src/unknown_188dd0.cpp, src/unknown_189010.cpp,
   src/unknown_187ec0.cpp, src/unknown_11bed0.cpp; the effects are stubs) */
struct s_sound_position
{
	point3f position;
	dword compressed_forward;
	vector3f velocity;
	s_location location;
};

struct s_sound_label_play
{
	long label;
	long tag_index;
	real scale;
	char const *variant;
};

dword vector3d_compress(vector3f const *vector);
long function_189650(s_sound_position const *position, s_sound_label_play const *play);
void function_1883e0(long tag_index, bool ignore_distance, point3f const *point, c_type_47f957 element_index, c_type_47f957 entry_element_index, long index, long variant,
	long *first_value04, long *second_value04, long *first_value, long *second_value, long *first_value0c, long *second_value0c);
void function_11bed0(s_location *location, point3f const *point);
bool function_11c120(s_location const *location, point3f const *point, short *material);

/* where an impact's effect is attached: the contact point and normal */
struct s_impact_effect_location
{
	point3f position;
	vector3f normal;
	dword unknown18;
};

/* what creates an effect (0x175fa0) */
struct s_effect_new_data
{
	long unknown00;
	long definition_index;
	long unknown08;
	long unknown0c;
	long unknown10;
	short unknown14;
	byte unknown16[2];
	short unknown18;
	byte unknown1a[2];
	s_impact_effect_location const *location;
	long unknown20;
	byte unknown24[0x30 - 0x24];
	long unknown30;
	long unknown34;
	long unknown38;
	short unknown3c;
	byte unknown3e[2];
	real scale_a;
	real scale_b;
	byte unknown48[0x54 - 0x48];
	dword color_a;
	dword color_b;
	long unknown5c;
};

/* effects (unknown_175bd0.cpp, effects.h); s_effect_new_data is this file's
   view of its parameters */
struct s_effect_parameters;
long __stdcall effect_new_from_parameters(s_effect_parameters *parameters);
bool function_17b030(long effect_index, vector3f const *velocity, real scale_a, real scale_b, transform4x3f const *matrix, real const *values); /* unknown_175bd0.cpp */
void function_177260(long effect_index, bool unknown);

/* the havok component impact lists (src/unknown_1d5460.cpp,
   src/unknown_2055f0.cpp) and their shapes (src/unknown_1eb1b0.cpp) */
struct s_havok_impact_contact;
long havok_component_impact_find(s_havok_component *component, s_havok_impact_contact const *contact, bool check_position);
bool havok_component_impact_make_room(long rigid_body_index, s_havok_component *component, real strength);
bool havok_component_any_rigid_body_active(s_havok_component *component);
real havok_component_rigid_body_mass_get(long rigid_body_index, s_havok_component *component);
void havok_component_rigid_body_point_velocity_get(vector3f *velocity, long rigid_body_index, s_havok_component *component, point3f const *point);
void havok_component_rigid_body_linear_velocity_get(s_havok_component *component, long rigid_body_index, vector3f *velocity);
void havok_component_impact_add(s_havok_component *component, long impact_index);

/* a physics model's material: its two global materials and the shapes made
   of it */
struct s_physics_model_material_shape
{
	short type;
	short index;
	byte flags;
	byte unknown05[0xc - 0x5];
};

struct s_physics_model_material
{
	short material_a;
	short material_b;
	byte unknown04[4];
	long shape_count;
	s_physics_model_material_shape *shapes;
	byte unknown10[0x18 - 0x10];
};

/* the sort routines (unknown_13dcd0.cpp); the third parameter is never read.
   impact_sort_compare returns a long (retail sets all of eax) */
#include "array_sort.h"
void impact_type_update(long impact_index, long rigid_body_index_a, long rigid_body_index_b, s_impact *impact);
long impact_new(s_impact_data const *data, long type);
long __stdcall impact_sort_compare(long impact_index_a, long impact_index_b, void *context);

real function_1201a0(vector3f *v, vector3f const *fallback);

/* impacts.cpp */
void function_2266a0(long impact_index);
void function_2294a0(long impact_index, long rigid_body_index_a, long rigid_body_index_b, s_impact *impact);
void function_228770(long impact_index, s_impact *impact);
void function_226a60(long component_index);
void function_226f80(void);
void function_227280(void);
long function_2273d0(long unknown, long component_b, long component_a);
void impact_rigid_body_indices_get(s_impact const *impact, long impact_index, long *rigid_body_index_a, long *rigid_body_index_b);
void impact_local_positions_update(s_impact *impact, long rigid_body_index_a, long rigid_body_index_b);
void impact_set_peak(s_impact *impact, real value);
bool impact_has_sounds_or_effects(s_impact *impact);
real impact_distance_squared_to_nearest_player(point3f const *point, long type);
bool impact_component_b_is_faster(long component_a, long component_b);
bool impact_components_valid(long component_a, long component_b);
bool impact_matches_data(s_impact *impact, s_impact_data const *data, bool check_position);
void impact_orientation_get(s_impact const *impact, long impact_index, long rigid_body_index, vector3f *forward,
	vector3f *left, real *half_width, real *half_length, bool unknown, point3f *position, vector3f *up);

PRIVATE inline s_impact *impact_get(long impact_index)
{
	return &((s_impact *)g_51ebfc->data)[impact_index & 0xffff];
}

PRIVATE inline s_impact_array *impact_array_get(long array_index)
{
	return &((s_impact_array *)g_51ec00->data)[array_index & 0xffff];
}

PRIVATE inline byte *impact_tag_get(long tag_index)
{
	return g_4e3b44[tag_index & 0xffff].bytes;
}

/* the definition of a havok component's object */
PRIVATE inline byte *impact_component_definition_get(long component_index)
{
	return impact_tag_get(impact_object_header_get(havok_component_get(component_index)->object_index)->object->definition_index);
}

PRIVATE __forceinline bool impact_type_is_continuous(char type)
{
	return PIN(type, 2, 3) == type;
}

real g_47f05c = 0.0328f;
bool g_47f07a = true;

// @retail 0x2263c0
void function_2263c0(void)
{
	g_51ebfc = data_new_inlined("impacts", 0x20, sizeof(s_impact), 0, g_468758);
	g_51ec00 = data_new_inlined("impact arrarys", 0x20, sizeof(s_impact_array), 0, g_468758);
}

// @retail 0x226440
void function_226440(void)
{
	data_dispose(g_51ebfc);
	data_dispose(g_51ec00);
	g_51ebfc = NULL;
	g_51ec00 = NULL;
}

// @retail 0x227600
bool c_class_227600::function_227600(
	long impact_definition_index,
	c_type_47f957 material_a,
	c_type_47f957 material_b,
	c_type_47f957 impact_material_a,
	c_type_47f957 impact_material_b)
{
	if (material_a == impact_material_a && material_b == impact_material_b ||
		material_b == impact_material_a && material_a == impact_material_b)
	{
		return true;
	}
	return false;
}

// @retail 0x227350
long __stdcall impact_sort_compare(
	long impact_index_a,
	long impact_index_b,
	void *context)
{
	s_impact *impacts = (s_impact *)g_51ebfc->data;

	return impacts[impact_index_a & 0xffff].priority > impacts[impact_index_b & 0xffff].priority;
}

// @retail 0x227390
long impacts_last_sorted(void)
{
	long index = g_502138;
	long result = NONE;

	if (index != NONE)
	{
		result = g_50213c[index];
		while (index >= 0 && g_50213c[index] == NONE)
		{
			g_502138 = --index;
		}
	}
	return result;
}

// @retail 0x22a0e0
bool impact_has_sounds_or_effects(
	s_impact *impact)
{
	return impact->looping_sound_a != NONE || impact->looping_sound_b != NONE || impact->effect_a != NONE || impact->effect_b != NONE;
}

// @retail 0x229430
void impact_set_peak(
	s_impact *impact,
	real value)
{
	if (!impact->unknown11 || value > impact->unknown18)
	{
		if (impact->time == NONE ||
			function_146650() - impact->time > game_seconds_to_ticks_round(0.2f) ||
			value > impact->unknown98 * 1.3f)
		{
			impact->unknown11 = true;
			impact->unknown18 = value;
		}
	}
}

// @retail 0x22a560
real impact_distance_squared_to_nearest_player(
	point3f const *point,
	long type)
{
	real result = 25000000.0f;
	s_record_pool_iterator iterator;
	s_impact_player *player;

	iterator.data = g_4e8c24;
	iterator.index = NONE;
	while ((player = (s_impact_player *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (player->local_index != NONE)
		{
			s_player_state *state = local_player_state(player->local_index);
			vector3f delta;
			real distance;

			vector3d_from_points3d(point, &state->position, &delta);
			switch (type)
			{
			case 0:
				distance = delta.j * delta.j + delta.i * delta.i + delta.k * delta.k;
				break;
			case 1:
				distance = delta.j * delta.j + delta.i * delta.i + delta.k * delta.k;
				break;
			case 2:
				distance = delta.j * delta.j + delta.i * delta.i + delta.k * delta.k;
				break;
			case 3:
				distance = delta.j * delta.j + delta.i * delta.i + delta.k * delta.k;
				break;
			default:
				__assume(0);
			}
			result = MIN(distance, result);
		}
	}
	return result;
}

// @retail 0x2283e0
bool impact_component_b_is_faster(
	long component_a,
	long component_b)
{
	bool result = false;

	if (component_b != NONE)
	{
		s_impact_object *object_b = impact_object_header_get(havok_component_get(component_b)->object_index)->object;
		s_impact_object *object_a = impact_object_header_get(havok_component_get(component_a)->object_index)->object;

		result = length_sq3f(&object_b->velocity) > length_sq3f(&object_a->velocity);
	}
	return result;
}

PRIVATE inline bool impact_component_is_biped(long component_index)
{
	return component_index != NONE &&
		((1 << impact_object_header_get(havok_component_get(component_index)->object_index)->type) & 1);
}

// @retail 0x2276d0
bool impact_components_valid(
	long component_a,
	long component_b)
{
	bool a_is_biped = impact_component_is_biped(component_a);
	bool b_is_biped = impact_component_is_biped(component_b);
	bool a_valid = true;
	bool b_valid = true;

	if (a_is_biped)
		a_valid = TEST_FIELD_BIT(havok_component_get(component_a)->flag11);
	if (b_is_biped)
		b_valid = TEST_FIELD_BIT(havok_component_get(component_b)->flag11);
	return a_valid && b_valid;
}

// @retail 0x22a440
void impact_set_contact(
	s_impact *impact,
	s_impact_data const *data,
	vector3f const *vector,
	real unknown44,
	bool unknownf)
{
	impact->normal = data->normal;
	impact->position = data->position;
	impact->unknown40 = 0.0f;
	impact->unknown44 = unknown44;
	impact->unknown50 = *vector;
	impact->unknownf = unknownf;
}

// @retail 0x22a4b0
void impact_set_contact_from_component(
	s_impact *impact)
{
	s_havok_component *component = havok_component_get(impact->component_a);
	s_impact_object *object = impact_object_header_get(component->object_index)->object;

	impact->normal = object->unknown7c;
	function_b9dd0(component->object_index, &impact->position);
	impact->unknown40 = 0.0f;
	impact->unknown44 = 0.0f;
	impact->unknown50 = object->velocity;
	if (function_30bf0(&impact->unknown50) == g_45dbd8)
		impact->unknown50 = object->unknown70;
}

// @retail 0x227640
bool impacts_match(
	long impact_component_a,
	long impact_component_b,
	long component_a,
	long component_b,
	c_type_47f957 impact_material_a,
	c_type_47f957 impact_material_b,
	c_type_47f957 material_a,
	c_type_47f957 material_b,
	long impact_type,
	long type,
	bool impact_flag,
	bool flag,
	long impact_unknown,
	long unknown)
{
	if (impact_flag)
	{
		if (flag)
		{
			if (impact_material_a == material_a && impact_material_b == material_b ||
				impact_material_b == material_a && impact_material_a == material_b)
				goto local_0;
		}
	}
	else if (!flag)
	{
		if ((impact_component_a == component_a && impact_component_b == component_b ||
			impact_component_a == component_b && impact_component_b == component_a) &&
			c_class_227600::function_227600(NONE, impact_material_a, impact_material_b, material_a, material_b) &&
			impact_unknown == unknown &&
			impact_type == type)
			goto local_0;
	}
	return false;
local_0:
	return true;
}

PRIVATE __forceinline real function_2274f1(vector3f const *arg_0)
{
	real local_0 = arg_0->i * arg_0->i;
	local_0 += arg_0->j * arg_0->j;
	local_0 += arg_0->k * arg_0->k;
	return local_0;
}

// @retail 0x2274f0
bool impact_matches_data(
	s_impact *impact,
	s_impact_data const *data,
	bool check_position)
{
	unsigned long local_0 = *(volatile long *)&data->component_b;

	if (impacts_match(impact->component_a, impact->component_b, data->component_a, local_0,
		impact->material_a, impact->material_b, data->material_a, data->material_b,
		impact->unknownd, data->type, impact->unknowne, data->unknown38, impact->shape.type, data->shape.type))
	{
		if (check_position)
		{
			vector3f delta;
			real distance_squared;

			vector3d_from_points3d(&impact->position, &data->position, &delta);
			distance_squared = function_2274f1(&delta);
			if (!(distance_squared < 0.25f) &&
				(!(distance_squared < 16.0f) || !(dot3f(&impact->normal, &data->normal) > g_55c2d0)))
			{
				return false;
			}
		}
		if (impact_components_valid(data->component_a, local_0))
			return true;
	}
	return false;
}

PRIVATE __forceinline real function_227811(vector3f const *arg_0, vector3f const *arg_1)
{
	real local_0 = arg_0->k * arg_1->k;
	local_0 += arg_0->j * arg_1->j;
	local_0 += arg_0->i * arg_1->i;
	return local_0;
}

/* takes local_0 times arg_0 off arg_1; the caller computes the factor (0x227810 passes the dot of its up and
   forward axes), so this reads arg_0 through its own parameter */
PRIVATE __forceinline void function_227812(vector3f const *arg_0, vector3f *arg_1, real local_0)
{
	vector3f local_1;
	local_1.i = local_0;
	local_1.i *= arg_0->i;
	local_1.j = arg_0->j * local_0;
	local_1.k = arg_0->k * local_0;
	arg_1->i -= local_1.i;
	arg_1->j -= local_1.j;
	arg_1->k -= local_1.k;
}

PRIVATE __forceinline vector3f const *function_227813(s_impact_object *arg_0, vector3f const *arg_1)
{
	vector3f const *local_1 = &arg_0->unknown70;
	real local_0 = local_1->k * arg_1->k;
	local_0 += arg_0->unknown70.j * arg_1->j;
	local_0 += arg_0->unknown70.i * arg_1->i;
	if (!(local_0 >= 0.0f))
		local_0 = -local_0;
	if (!(local_0 < 0.9f))
		local_1 = &arg_0->unknown7c;
	return local_1;
}

// @retail 0x227810
void impact_build_matrix(
	long component_index,
	s_impact const *impact,
	matrix3x3 *matrix)
{
	s_havok_component *component = havok_component_get(component_index);
	s_impact_object_header *header = impact_object_header_get(component->object_index);
	s_impact_object *object = header->object;

	matrix->up = impact->normal;
	vector3f const *forward = function_227813(object, &impact->normal);
	matrix->forward = *forward;
	real scale = function_227811(&matrix->up, &matrix->forward);
	function_227812(&matrix->up, &matrix->forward, scale);
	function_30bf0(&matrix->forward);
	cross3f_staged(&matrix->up, &matrix->forward, &matrix->left);
	function_30bf0(&matrix->left);
}

// @retail 0x2273d0
long function_2273d0(
	long unknown,
	long component_b,
	long component_a)
{
	long result = 2;

	if (unknown == NONE &&
		((1 << impact_object_header_get(havok_component_get(component_a)->object_index)->type) & 0x1001))
	{
		result = 0;
	}
	if (component_a != NONE && component_b != NONE)
	{
		s_havok_component *havok_component_a = havok_component_get(component_a);
		s_havok_component *havok_component_b = havok_component_get(component_b);
		long rigid_body_index_a = havok_component_main_rigid_body_index_get(havok_component_a);
		long rigid_body_index_b = havok_component_main_rigid_body_index_get(havok_component_b);

		if (rigid_body_index_a != NONE && rigid_body_index_b != NONE &&
			!havok_component_rigid_body_get(rigid_body_index_a, havok_component_a)->m_fixed &&
			!havok_component_a->rigid_body_keyframed(rigid_body_index_a) &&
			!havok_component_rigid_body_get(rigid_body_index_b, havok_component_b)->m_fixed &&
			!havok_component_b->rigid_body_keyframed(rigid_body_index_b))
		{
			result = 1;
		}
	}
	return result;
}

PRIVATE inline s_physics_model_shape_key physics_model_shape_key_make(short type, short index)
{
	s_physics_model_shape_key key;

	key.type = type;
	key.index = index;
	return key;
}

// @retail 0x227990
void impact_rigid_body_indices_get(
	s_impact const *impact,
	long impact_index,
	long *rigid_body_index_a,
	long *rigid_body_index_b)
{
	s_havok_component *component = havok_component_get(impact->component_a);
	long i;

	if (impact->shape.type != NONE)
	{
		long contact_index = NONE;

		for (i = 0; i < component->unknown7c.size; i++)
		{
			s_havok_component_element0c *contact = &component->unknown7c.data[i];
			s_physics_model_shape_key key = physics_model_shape_key_make(contact->unknown00, contact->unknown02);

			if (key.type == impact->shape.type && key.index == impact->shape.index)
			{
				contact_index = i;
			}
		}
		havok_component_contact_properties_get(component, contact_index, rigid_body_index_a, rigid_body_index_b);
	}
	else if (impact->unknownd != NONE)
	{
		*rigid_body_index_a = havok_component_main_rigid_body_index_get(component);
		*rigid_body_index_b = NONE;
	}
	else
	{
		*rigid_body_index_a = NONE;
		*rigid_body_index_b = NONE;
		for (i = 0; i < component->unknown88.size; i++)
		{
			s_havok_component_element48 *constraint = &component->unknown88.data[i];

			if (constraint->impact_index == impact_index)
			{
				if (*rigid_body_index_a == NONE || constraint->rigid_body_index_a < *rigid_body_index_a)
				{
					*rigid_body_index_a = constraint->rigid_body_index_a;
				}
				if (constraint->component_b != NONE &&
					(*rigid_body_index_b == NONE || constraint->rigid_body_index_b < *rigid_body_index_b))
				{
					*rigid_body_index_b = constraint->rigid_body_index_b;
				}
			}
		}
	}
}

PRIVATE __forceinline void function_2281a1(transform4x3f const *arg_0, point3f const *arg_1, point3f *arg_2)
{
	real local_0 = arg_1->x;
	real local_1 = arg_1->y;
	real local_2 = arg_1->z;
	if (arg_0->scale != 1.f)
	{
		local_0 = arg_0->scale * local_0;
		local_1 = arg_0->scale * local_1;
		local_2 = arg_0->scale * local_2;
	}
	arg_2->x = arg_0->up.i * local_2 + arg_0->left.i * local_1 + arg_0->forward.i * local_0 + arg_0->position.x;
	real local_3 = arg_0->up.j * local_2;
	local_3 += arg_0->left.j * local_1;
	local_3 += arg_0->forward.j * local_0;
	arg_2->y = local_3 + arg_0->position.y;
	arg_2->z = arg_0->up.k * local_2 + arg_0->left.k * local_1 + arg_0->forward.k * local_0 + arg_0->position.z;
}

// @retail 0x2281a0
void impact_local_positions_update(
	s_impact *impact,
	long rigid_body_index_a,
	long rigid_body_index_b)
{
	transform4x3f matrix;
	transform4x3f inverse;

	havok_component_get(impact->component_a)->rigid_body_matrix_get(rigid_body_index_a, &matrix);
	if (impact->shape.type != NONE)
	{
		impact->position = matrix.position;
	}
	else
	{
		function_141590(&matrix, &inverse);
		function_2281a1(&inverse, &impact->position, &impact->local_position_a);
		if (impact->component_b != NONE)
		{
			havok_component_get(impact->component_b)->rigid_body_matrix_get(rigid_body_index_b, &matrix);
			function_141590(&matrix, &inverse);
			function_2281a1(&inverse, &impact->position, &impact->local_position_b);
		}
	}
}

struct s_227af0
{
	real field_0;
	real field_4;
	real field_8;
	real field_c;
	real field_10;
	real field_14;
	real field_18;
	real field_1c;
};

// score 4 (was 4): no logic difference found. The only differing instructions are the operand order of two
// `movss`/`mulss` pairs in the inlined cross product of the second call (g_4687a8) and two in the third call
// (forward x normal): retail's second call has the same order as its first, ours swaps one pair; retail's third call
// has `a.i * b.j` first and `b.i * a.j` second, ours swaps both. The order follows the pointer variables' identity, not
// the source order of the products. Tried: using `up` instead of `normal` in the cross products, every combination of
// the three calls (6-8); a fresh alias for the second or third call's operand (6-16); swapping each product's operands
// inside function_227814 (no change); `normal` as a non-const pointer or declared at the top (4).
// Permuter, 35 minutes (11-05): nothing below 4.
// M3 lane 2 r160 (variant-file screen; control 4). What decides each order: the second reassociation pass sorts a
// product's operands by descending rank, stable on the first pass's order. A float read straight through a pointer
// symbol (`b->i` of the helper parameter that receives the global axis) ranks by that symbol's number mod 8; the reads
// at an offset (`a->j`, `b->j`) rank by a level that moves with the float values created earlier, not with the
// symbols. Here the second call needs its axis parameter on the same level as the first call's (0; it is 1, one symbol
// later) and the third call needs `forward->j` below `normal->i` (4 against 2). Forms: `up` for `normal` in all three
// calls 6, with the constraint point read in place 11, the point read in place alone 15; one axis pointer local
// assigned before each call 22, two axis pointer locals 264; the shared staged cross helper for the file's own copy
// (function_227814, now removed) 4, the same code, kept; the length in a named local 10; the two zero stores exchanged or chained 6 / 6; `normal` declared ahead of the
// zero stores 4 (same code); `up` in the third call only 8, in the first only 6, in the second only 8; the length test
// negated 313. Diagnostic (alias locals of the position parameter, not keepable): the symbol numbering moved by one to
// eight gives 4, 24, 24, 24, 24, 14, 14, 20, so no numbering alone gives both calls.
// M3 lane 3 r320 (h2m fast; control 4): the threshold test as `!(length >= 0.001f)` 313 (1692 B); with the constant
// on the left 4; `normal` as a const pointer 4; the else-if test as `(!impact->unknowne || !unknown)` 4; the two unused
// normalize results cast to void 4 (all four the same code).
// Roasted-Codes (claimed and returned 2026-11-28; control 4 at 1708 B, first difference +424): normal as a vector3f
// value copied from up and passed by address to all three calls 486 (1783 B, frame 0x7c -> 0x8c); value copies of
// the global axis just before the second call and of the forward vector just before the third, normal left a
// pointer, 410 (1777 B, frame 0x88).
// M3 lane 7 r240 (fast screen; control 4). Rank reading: the first operand's offset-0 reads rank at the `normal`
// symbol's level (2) in all three calls and the axis loads at 0, 1 and 7 (forward); the second call needs its axis read
// at or under the normal's offset read, the third needs `forward->j` (level 4) at or under `normal->i`. Diagnostic grids
// (unused locals in the cross block ahead of `normal` 0..7 x after it 0, 1, 2, 6, 7; float paren pairs round the first
// length test or in the last arm's centre sum, 1..7; one pair x both local counts): best 4, and every 4 cell leaves the
// same two products wrong; file-local cross copies with a returned pointer, one or two unused locals, or the i component
// stored without its local, 4 each. Forms: `normal` pointing at the impact's own normal 325 (1714 B), with `up` in the
// third call 327; the cross block in its own braces 4.
// M3 lane 13 r170 (fast; control 4). Rank reading (pass 2): the axis parameter's offset-0 read ranks at symbol level 0
// in the first call, 1 in the second and 7 in the third (forward); the second call's `a.j` (node level 0) needs the axis
// read at level 0, the third call's `forward->j` (node level 4) needs level 0. Forms: the header's direct-store cross
// helper for the third call 24, for the first call 24, for the second 26 (the stores then interleave with the loads); the
// last normalize through the header's inline copy 5; the matrix copy through the rotation member 4 (same code).
// Diagnostics (not kept): an unused local inside the fallback block 4, ahead of the third call 4 (inline symbols do not
// move with the function's locals); float parentheses round the length call in the test 10.
// M3 lane 8 r251 (fast screen with 0x227810, MATCH each run; control 4). Rank trace: normal reads fold into `up`
// (parameter level 2), the axis reads at offset 0 take levels 0, 1 and 7 for the three calls, and the axis j reads
// take 6, 2 and 4; both wrong products come right only with the second axis read at 0 and the j reads at 6, 4 or 6,
// and 2 with normal's own level at 3 or 4. Forms: all three crosses through the header's direct-store helper 54; one
// axis pointer local declared at the function's top and reassigned for the second call 26, declared in the block
// ahead of `normal` 26, after `normal` 22, with `normal` at the top as well 26; the axis local for the first call
// only 16. Body unchanged.
// M3 lane 8 r252 (fast screen with 0x227810; control 4): `normal` as a const reference to `*up` 4 (same code); the
// second call's axis through a pointer local inside the fallback block 6; the third call's forward through a const
// cast 4 (same code); the cross arm and the bounds arm exchanged with the condition negated 4 (same code: neither the
// layout nor the ranks follow the arms' source order), with the fallback's axis local 6. Body unchanged.
// M3 lane 2 r167 (fast screen with 0x227810 MATCH; control 4): the shape arm's matrix declared at function scope 4,
// the bounds arm's locals (the bounds record, both 3x3 matrices, `i`) at function scope 4 (the same code each); the
// shape arm's two zero stores chained 6; the chain nested as `if (shape == NONE) { cross / bounds } else { shape }`
// 385; diagnostic, not keepable: the first length named plus the fallback axis in a pointer local 28.
// M3 lane 15 r162 (fast screen with 0x227810 MATCH; control 4): the two zero stores after the whole cross block 71,
// between the fallback and the third cross 58, right after the first cross 28; the shared-count test as
// `reference_count < 2` 6 (the test block changes); the fallback axis through a block-local pointer 6 (lane 8 r252's
// form, re-measured). Body unchanged.
// M3 lane 14 r173 (h2m fast with 0x227810 MATCH each run; control 4). Per product: retail's first two crosses are the
// same (ours swaps `normal->j * axis->i` in the second), and its third has `normal->i * forward->j` with normal
// first. Forms: the cross written through a block macro (no helper parameters) at the first two sites 14, at all
// three 20, at the second only 18, the third only 14, the first only 26, the second and third 8, the first and
// third 16; the whole perpendicular block in a file-local inline helper taking (normal, forward, left) 686 (1427 B:
// it stays out of line), as `__forceinline` 6 in six parameter orders (the first two crosses are then alike as in
// retail, but both swap `normal->j * axis->k`, and the third is unchanged); a two-argument helper for the forward
// axis with the third cross left in the body 6 (also with `normal` kept for the third cross, as plain inline, with
// the parameters reversed, or returning its result for the third cross's argument); on that helper one axis pointer
// local reassigned for the fallback 22, two axis locals 261, the first length named 6. Body unchanged.
// M3 lane 1 r187 (h2m fast with 0x227810 MATCH each run; control 4): the shape arm's component named first as in the
// bounds arm 4 (same code); one function-scope component for the shape and bounds arms 422 (1692 B); the second
// cross's axis as `&g_4687a8[0]` 4 and the third cross's forward as `&forward[0]` 4 (the same code each); the
// threshold compared as a double literal 343 (1714 B). Body unchanged.
// M3 lane 6 r264 (h2m fast with 0x227810 MATCH each run; control 4). Levels per product from the operand-rank view (a
// product loads its higher level first): the normal's i, j, k reads sit at 2, 0, 2 in all three crosses; the axis
// reads i, j, k at 0, 6, 0 in the first cross, 1, 2, 0 in the second and 7, 4, 0 in the third. Retail's second cross
// needs its axis i read at 0 (under the normal's j), and its third needs the normal's i read above forward's j while
// forward's j stays at or above the normal's k, so the normal's i and k reads cannot share a level there (for example
// 2, 0, 0 with forward's j at 1): three levels to move, not one. Forms: the `normal` declaration between the two zero
// stores 4 (same code), ahead of them with the stores exchanged 6, between the exchanged stores 6, ahead of the stores
// chained width-first 6, ahead of them chained length-first 4 (same code). Body unchanged.
// Crossing and normalizing as one operation at all three sites, at the two forward sites, or at the two discarded
// lengths scores 4 each. The shared point-difference helper scores 45. Returning after each fixed orientation
// scores 4, or 45 with that helper. Publishing one selected basis and bounds scores 359, or 398 with the helper.
// Returning the staged cross by value for both forward axes, all axes, or the left axis scores 410, 432, or 331.
// Using the forward/up matrix constructor for the left axis, the two forward candidates or all three
// crosses scores 289/353/394. Rotating the second contact through the shared axes scores 28; the
// sibling's dot helper for the first contact scores 4, or 28 with the rotation. Both center moves
// through the point setter 146; the rigid-body matrix accessor 4; the vector setter for delta 53;
// the out-of-line second-contact rotation 286. Both 4s retain the two original product orders.
// A two-axis retry loop scored 414, or 399 with a local tangent. Normalizing before
// publishing forward scored 448, publishing it after the left cross 468, publishing only
// the successful first tangent 368. In-place forward axes scored 374, in-place left 313,
// two local basis axes 491, and a local normalized side 315. The incoming normal and point
// through their setters scored 399/385/415 separately or together. Two constant-size
// contact copies scored 4 with the same two reversed products.
// Staged scalars published through the vector setter, or determinants supplied directly 4/4. A complete
// perpendicular aggregate, or a vector filled in reverse component order 432/432. The direct cross into a
// separate result 432. Staged positive products, or two cyclic product vectors 431/51. Capturing both
// inputs, or staging only on output overlap 643/627. Separate scalar determinant accumulators, or the
// basis normalizer products as vector differences or accumulations 20/432/431. Component publication from
// the staged vector or from a direct cross into a temporary 8/32. The fallback and final cross each retain
// one reversed product.
// One shared or two per-basis projected points scored 14/14. Two rectangles, four scalar intervals
// or empty rectangle initializers scored 36 each. Reusing rectangle spans scored 160, separate
// projected points with empty rectangles 45, or with reused spans 169. Staging both reference axes
// in one vector scored 430, also staging forward 473. A normal snapshot at each cross scored 550,
// paired normal and reference snapshots 647. The fallback and final products still load in reverse order.
// Walking contacts to an end pointer scored 257. Rejecting unrelated contacts first scored 4.
// Separate scans per basis scored 2452. A shared projected-interval expansion, scaled additions
// for both center translations, a footprint-area helper and an interval midpoint helper each scored 4.
// The interval expansion on the contact cursor scored 257. Midpoints with scaled additions scored
// 4, separate scans with scaled additions 2452. Both cross products keep the reversed operands.
// M3 lane 8 r264 (fast with 0x227810 MATCH; control 4): a new pass-through inline around the normalize call (zero to
// three pointer locals) at the first normalize, the second or both, 24 forms, 4 each (same code: inline expansions between
// the crosses do not move their ranks); the fallback as the empty then-arm of `!(length < 0.001f)` 4 (same code); a
// `side` pointer local for the third cross's output 12; a `direction` pointer local for the third cross's forward 10, the
// same declared at the top, ahead of `normal`, after it or at its use 10 each, with an `axis` local for the second cross
// (any of those places) 20. Body unchanged.
// Carrying the destination returned by the normal, origin or both contact copies scored 12/14/24.
// Sharing the zero extents through the saved shape test scored 427, or 428 through the selected
// normal, including with the returned normal. Selecting by the rigid transform, tangent or contact
// flag scored 341/378/418. Fixed-size copies for the rigid axes, rigid transform, selected axes
// or both transforms each scored 4. A read-only copied normal for the crosses scored 8 with
// either rigid-copy form. At 4 the fallback normal.j/axis.i and final normal.i/forward.j still reverse.
// M3 lane 14 r187 (fast screens with 0x227810 MATCH each run; control 4): axis pointer locals for the first cross
// (`g_4687b0`) and the fallback (`g_4687a8`), placed first x fallback, all at 1708 B: none x block top 263, none x
// inside the fallback 6, none x after `normal` 262, block top x none 18, block top x block top 265, block top x inside
// the fallback 28, block top x after `normal` 264, after `normal` x none 16, after `normal` x block top 265, after
// `normal` x inside the fallback 26, after `normal` x after `normal` 264. Body unchanged.
// M3 lane 16 r223 (fast screen with 0x227810 MATCH each run; control 4): the two copies at the top written member by
// member 403 (1708 B, the copies become float loads and stores); the shape arm's four matrix copies member by member
// 113 (1756 B); both 447 (1752 B); `normal` bound as a `vector3f const *const &` to `up` 245 (`up` then gets a stack
// home); the cross and bounds arms nested under one `else` 4 (same code). Body unchanged.
// M3 lane 16 r226 (fast screen with 0x227810 MATCH each run; control 4). Rank reading of the third cross: retail
// needs the normal's i read at or above forward's j and forward's j above the normal's k, and forward's k at or below
// the normal's i; the offset reads move together with the node count, so no shift of the nodes ahead of that cross
// gives all three. Forms: the cross-arm test as `!(impact->reference_count > 1 || (impact->unknowne && unknown))` 4;
// the count compared as `1 >= impact->reference_count` 4 (same code each); `up` in the first two crosses with `normal`
// declared just ahead of the third 6; the shape arm's two zero stores ahead of its four copies 39; the two copies at
// the top exchanged 8. Body unchanged.
// Native component-array reads and the planar XY cross each scored 4, with both original products reversed.
// Separate XY/ZX/YZ projections scored 493, two reusable planar vectors 407. Transposing the operands into
// three coordinate pairs scored 324 with named pairs or a fixed gather loop. Positive-face table pairs scored
// 626. The oriented-plane projector for staged scalar areas or a three-plane walk scored 645/617, compile-time
// plane indices 442. Direct XY/YZ views scored 18, also gathering ZX 323. Capturing the normal or reference
// projections while viewing the other operand's contiguous planes directly scored 371/370.
// M3 lane 6 r284 (fast screen with 0x227810 MATCH each run; control 4): the two centre arms' x_center and y_center
// declared once for the whole bounds arm 10 (two symbols fewer: the first cross's j products then reverse too); the
// second-component flag read from the field at each use 389 (1694 B, the prologue changes); the loop counter declared
// in its `for` 4, the two dot results declared at their initialisers 4, the centre locals declared at their
// initialisers 4 (the same code each); re-measured: the constraint point read in place 15. Body unchanged.
// The staged basis and matrix crosses for both reference axes, the closing tangent, or all three
// scored 4 in all six forms. Constructing the empty bounds scored 50. Separating the rigid arm,
// the contact scan arm, or both scored 4/26/26. A per-contact bounds operation scored 247 with
// either initialization. Scanning from the bounds record scored 263/260. Common publication of
// the projected footprint scored 10. A complete single-contact footprint scored 6, three separate
// geometry arms 30. Publishing the stored normal and position together scored 4, or 6/30 with
// the single-contact or three-arm split. Both reference crosses then agree but reverse their
// first i product. The closing tangent still reverses normal.i and forward.j.
// Capturing the normal, the reference, or both as scalar coordinates scored 325/328/331;
// paired coordinate reads 324, publishing directly after either six-scalar capture 331/324.
// Staging the subtracted or positive products scored 20/20, all six cyclically or in plane pairs
// 10/10. The XY quarter-turn and planar dot on either input scored 344/372. All twelve shared
// cross changes also raised the matched matrix builder's score.
// Direct signed areas with two indices, fixed indices or four scalar coordinates scored 10/475/4.
// Fixed planes with only the normal or reference kept as a vector, or selected by the output axis, scored 403/416/475.
// Reporting a short preferred tangent, testing both reference axes, returning a candidate pointer, or carrying that
// pointer to the closing cross scored 4/4/4/6. Normalizing each returned cross destination scored 4.
// Retaining the returned tangent, replacing it in place, or normalizing the replacement directly scored 10/10/10.
// Forced inlining of the four fixed-plane forms scored 475/403/416/475. Selecting named members at run time or
// compile time, or selecting only the normal's or reference's members, scored 4/475/403/416.
// Native arrays with two indices, cyclic selection on vectors or arrays, and ordinary indices with only the normal
// or reference kept as a vector scored 10/18/18/4/10. The retained body still reverses the fallback and closing XY products.
// M3 lane 4 r306 (fast screen with 0x227810 MATCH each run; control 4). Rank view read per product. An offset-0
// read takes its pointer symbol's number mod 8: parameters count from the last one (`up` 1, `forward` 7) and global
// pointers from 32 in order of first mention (the up axis 32, the fallback axis 33). A +4 or +8 read takes the
// position of its address sum in the expression area, in 32-byte cells, mod 8: here normal+4 0, normal+8 2, the up
// axis 6 and 0, the fallback axis 2 and 0, forward 4 and 0. Retail's eighteen products then ask, ties allowed:
// both axes' +4 >= `up` >= forward+4 >= normal+8 >= both axes' own levels, and `up` >= both axes' +8 >= normal+4 >=
// the axes' own levels and forward+8. With these symbol numbers that means normal+4, normal+8, both axes' +8 and
// forward+4 all on level 1 and the fallback axis on the up axis's level, where this build has 0, 2, 0, 0, 4 and
// 1 against 0. Diagnostics (statements that do nothing, removed): the fallback axis mentioned first 4, the miss
// moving to the first cross; one to eight other globals mentioned between the two axes 4, 6, 6, 6, 6, 6, 2, 4: with
// seven (the fallback axis then eight numbers above the up axis) the second cross is retail's and only the third
// cross's `normal->i * forward->j` is left. Forms: the three crosses through a file-local copy of the staged cross 4
// (same code); that copy with every product in a redundant pair 10, the first products 20, the second products 20,
// whole rows 20, products and rows 8, the k row's products only 14, the k and j rows' 6; the up axis read as the
// third pointer from the address of the fallback axis's global 4 (one symbol for both, the miss moves to the first
// cross), both axes indexed that way 4; the fallback axis indexed back from the up axis's global 93. Body unchanged.
// M3 lane 3 r353 (fast screen with 0x227810 MATCH each run; control 4). Rank view re-read: the pool global of the
// component getter is numbered 34, after both axis globals, although the source mentions it first, so nothing ahead
// of the cross arm moves the axes' numbers. Forms: the first component index in a function-scope local used by the
// shape arm, the bounds arm and the matrix build 407 (the prologue changes); one function-scope component pointer
// assigned in the shape and bounds arms 4, the shape arm's component in a block local 4 (the same code each);
// `forward` through a second named pointer in the cross arm 20; the first cross's length in a local reassigned by
// the fallback 10; the reference axis in one pointer local reassigned ahead of each cross 20. Body unchanged.
// M3 lane 2 r193 (fast screen with 0x227810 MATCH each run; control 4): the perpendicular block as a file-local helper
// taking both reference axes as parameters (normal, axis, fallback axis, forward, left), called with the two globals:
// `__forceinline` 6 (the first two crosses alike, both with `normal->j * axis->k` reversed, the third unchanged), plain
// `inline` 671 (1441 B, out of line); the forward-axis part alone in that helper (normal, axis, fallback axis, forward)
// with the third cross in the body, `__forceinline` 4 and `inline` 4 (first +0x13c: the second cross is retail's, the
// miss moves to the first cross's `normal->j * axis->i`; the third unchanged). Diagnostic parameter orders of that helper
// (normal, fallback, axis, forward) 4 at +0x1a8, (forward, normal, axis, fallback) 4 at +0x13c, (axis, fallback, normal,
// forward) 4 at +0x13c: the two axis symbols always sit one level apart, so one of the two crosses misses in every order.
// Body unchanged.
// M3 lane 7 r272 (fast screen with 0x227810 MATCH each run; control 4): a file-local cross taking const references
// at all three sites 4 (the same four rows); the two reference axes in a local pointer array read per cross 264; a
// file-local cross with the result parameter first 4 (the same rows); a file-local cross staged into one local vector
// copied out whole 432 (1777 B); a pointer to the impact's normal at the top for the `up` copy with the crosses
// through `up` 419 (1692 B). Body unchanged.
// M3 lane 3 r355 (fast screen with 0x227810 MATCH each run; control 4): the else-if's flag test with the parameter
// first, `!(unknown && impact->unknowne)` 7 (+0x101). Diagnostics, not keepable: the three axis pointers read as
// members of one file-local record (forward, left, up at +0, +4, +8) 6: both axis crosses then come out alike, as in
// retail, but both with `normal->j * axis->i` reversed, and the closing cross unchanged; that record with 1 to 7
// unused locals at the top 6, 16, 16, 16, 16, 6, 6; the fallback axis through a file-local inline returning the
// global 4 (same code); both axes through one file-local inline taking a selector 6 (the same rows as the record).
// So one symbol for both axes couples the two crosses; the level of that symbol's reads is then the one count left
// for them. Body unchanged.
// M3 lane 16 r237 (fast screen with 0x227810 MATCH each run; control 4): `up` read once through its own address for
// `normal` 239 (`up` then travels on the stack, `ret 0x24`, where retail passes it in EAX); `up`, `forward` or both
// declared as const pointers 4 (same code); `normal` as a pointer to the impact's normal, also used for the top copy,
// 325 (1714 B). Diagnostics, removed: 1 to 8 dead initialised locals between the two top copies 4, 14, 14, 14, 14, 4,
// 4, 10, and the same at the top of the body 4, 14, 14, 14, 14, 4, 4, 10 (their place does not matter). Body unchanged.
// M3 lane 14 r205 (fast screen with 0x227810 MATCH each run; control 4). The two register-passed pointers (`up` in
// EAX, `position` in EDI) are declared in the order retail's only call sets them up (EAX first), so their symbol
// numbers are fixed by evidence. Pairings of listed forms: the fallback axis through a block-local pointer with `up` in
// the third cross 6 (the third cross's j product then reversed too), with `up` in the second cross 10, with the first
// length named 28; the two zero stores chained with `up` in the third cross 10; the two zero stores exchanged with
// `up` in the second cross 10. Body unchanged.
// M3 lane 4 r315 (fast screen with 0x227810 MATCH each run; control 4): the cross arm's test held in a bool named at
// the top of the body 424 (1724 B); the else-if's flag test as `(!unknown || !impact->unknowne)` 7 (+0x101); the first
// length test held in a named bool 4 (same code); the fallback axis bound to a `vector3f const &` inside the fallback
// block 6; the up axis bound so ahead of the first cross 16 (+0x137). Re-measured: `normal` declared at the arm's top 4.
// Body unchanged.
// @retail 0x227af0
void impact_orientation_get(
	s_impact const *impact,
	long impact_index,
	long rigid_body_index,
	vector3f *forward,
	vector3f *left,
	real *half_width,
	real *half_length,
	bool unknown,
	point3f *position,
	vector3f *up)
{
	*up = impact->normal;
	*position = impact->position;
	if (impact->shape.type != NONE)
	{
		transform4x3f matrix;

		havok_component_get(impact->component_a)->rigid_body_matrix_get(rigid_body_index, &matrix);
		*position = matrix.position;
		*forward = matrix.forward;
		*up = matrix.up;
		*left = matrix.left;
		*half_width = 0.0f;
		*half_length = 0.0f;
	}
	else if (impact->reference_count <= 1 && !(impact->unknowne && unknown))
	{
		*half_width = 0.0f;
		*half_length = 0.0f;
		vector3f const *normal = up;
		cross3f_staged(normal, g_4687b0, forward);
		if (function_30bf0(forward) < 0.001f)
		{
			cross3f_staged(normal, g_4687a8, forward);
			function_30bf0(forward);
		}
		cross3f_staged(normal, forward, left);
		function_30bf0(left);
	}
	else
	{
		s_havok_component *component = havok_component_get(impact->component_a);
		bool has_component_b = impact->component_b != NONE;
		s_227af0 local_1;
		local_1.field_10 = 3.4028235e+38f;
		local_1.field_0 = -3.4028235e+38f;
		local_1.field_14 = 3.4028235e+38f;
		local_1.field_c = -3.4028235e+38f;
		local_1.field_4 = 3.4028235e+38f;
		local_1.field_1c = -3.4028235e+38f;
		local_1.field_8 = 3.4028235e+38f;
		local_1.field_18 = -3.4028235e+38f;
		matrix3x3 matrix_a;
		matrix3x3 matrix_b;
		long i;

		impact_build_matrix(impact->component_a, impact, &matrix_a);
		if (has_component_b)
		{
			impact_build_matrix(impact->component_b, impact, &matrix_b);
		}
		for (i = 0; i < component->unknown88.size; i++)
		{
			s_havok_component_element48 *constraint = &component->unknown88.data[i];

			if (constraint->impact_index == impact_index)
			{
				vector3f delta;
				real x;
				real y;

				point3f const *point = &constraint->position;
				delta.i = point->x - position->x;
				delta.j = point->y - position->y;
				delta.k = point->z - position->z;

				x = dot3f(&matrix_a.forward, &delta);
				y = dot3f(&matrix_a.left, &delta);
				if (!(local_1.field_0 > x))
					local_1.field_0 = x;
				if (local_1.field_10 > x)
					local_1.field_10 = x;
				if (!(local_1.field_c > y))
					local_1.field_c = y;
				if (local_1.field_14 > y)
					local_1.field_14 = y;
				if (has_component_b)
				{
					x = matrix_b.up.i * delta.k + matrix_b.left.i * delta.j + matrix_b.forward.i * delta.i;
					y = matrix_b.up.j * delta.k + matrix_b.left.j * delta.j + matrix_b.forward.j * delta.i;
					if (!(local_1.field_1c > x))
						local_1.field_1c = x;
					if (local_1.field_4 > x)
						local_1.field_4 = x;
					if (!(local_1.field_18 > y))
						local_1.field_18 = y;
					if (local_1.field_8 > y)
						local_1.field_8 = y;
				}
			}
		}
		if (has_component_b && !((local_1.field_c - local_1.field_14) * (local_1.field_0 - local_1.field_10) > (local_1.field_1c - local_1.field_4) * (local_1.field_18 - local_1.field_8)))
		{
			real x_center;
			real y_center;

			*half_width = (local_1.field_1c - local_1.field_4) * 0.5f;
			*half_length = (local_1.field_18 - local_1.field_8) * 0.5f;
			*forward = matrix_b.forward;
			*left = matrix_b.left;
			x_center = (local_1.field_1c + local_1.field_4) * 0.5f;
			position->x += forward->i * x_center;
			position->y += forward->j * x_center;
			position->z += forward->k * x_center;
			y_center = (local_1.field_18 + local_1.field_8) * 0.5f;
			position->x += left->i * y_center;
			position->y += left->j * y_center;
			position->z += left->k * y_center;
		}
		else
		{
			real x_center;
			real y_center;

			*half_width = (local_1.field_0 - local_1.field_10) * 0.5f;
			*half_length = (local_1.field_c - local_1.field_14) * 0.5f;
			*forward = matrix_a.forward;
			*left = matrix_a.left;
			x_center = (local_1.field_0 + local_1.field_10) * 0.5f;
			position->x += forward->i * x_center;
			position->y += forward->j * x_center;
			position->z += forward->k * x_center;
			y_center = (local_1.field_c + local_1.field_14) * 0.5f;
			position->x += left->i * y_center;
			position->y += left->j * y_center;
			position->z += left->k * y_center;
		}
	}
}


/* Squared length of a vector, with its components summed in the order k, i, j. */
static inline real squared_length_kij(vector3f const *v)
{
	real sum = v->k * v->k;
	sum += v->i * v->i;
	sum += v->j * v->j;
	return sum;
}

// score 241: walked against retail statement by statement (11-05): no logic difference (both switches, every branch,
// constant and field; the pool constants at 0x45e294 and 0x45e298 are 1/3.95 and 2.4674013, as in the source). Not kept,
// though closer to retail's structure (opcode alignment 0.84 -> 0.95): the angular velocity read and subtracted through a
// `vector3f const *` (retail's dead lea/add after the b-subtract), one shared velocity local, the 8.0f speed ratio as an
// initializer and the material compare as `other->material_a == impact->material_a` together score 261 (fast). With them
// what differs is registers: retail keeps 1.0f in xmm4 (it is also rotation_threshold) and minimum_impulse in xmm6, ours
// uses xmm0/xmm4/xmm5 and keeps 0.5f live into the third branch; retail scales rigid_body_index_a in place in ebp; the
// material compare is `cmp [esi+0x2c], cx` in retail; unknown8c is loaded before the velocity copy; frame 0x1c vs 0x18.
// Also tried on that form: unknown91 as one store (183, but rigid_body_index_b then travels in eax and the function
// returns with ret 8 where retail has ret 0xc, which would change what 0x228770 sees); `rotation_threshold = 1.0f; if
// (physics_type) ...` before or after the switches (327-352); rotation_threshold set inside the min switch (352);
// declaration order (no change).
// Permuter, 35 minutes (11-05): full image 180 only with volatile locals and casts that change no value. Its plain
// parts (rotation_threshold declared after physics_type, component->unknown20 read at each use, the sliding/rolling
// else-if chain inverted, speed_ratio declared first, velocity k stored before j) give 239 fast at best (k before j).
// Matched in a full build with stand-in SDK headers (was 241): see the pull request for the nine steps; the plain
// ones are the angular velocity of body b read through a pointer and subtracted member by member, the third branch
// as `maximum_speed = 7.0f; if (...) maximum_speed = 0.5f;` with the ratio as a ternary, and unknown91 as one store.
// @retail 0x228f30
void impact_type_update(
	long impact_index,
	long rigid_body_index_a,
	long rigid_body_index_b,
	s_impact *impact)
{
	s_havok_component *component = havok_component_get(impact->component_a);
	long physics_type = function_2273d0(impact->unknownd, impact->component_b, impact->component_a);
	real maximum_impulse;
	real minimum_impulse;
	real rotation_threshold;
	real strength;
	vector3f angular_velocity;

	switch (physics_type)
	{
	case 0:
		maximum_impulse = 5.0f;
		break;
	case 1:
		maximum_impulse = 0.5f;
		break;
	default:
		maximum_impulse = 2.0f;
		break;
	}
	switch (physics_type)
	{
	case 0:
		minimum_impulse = 1.0f;
		break;
	case 1:
		minimum_impulse = 0.05f;
		break;
	default:
		minimum_impulse = 0.3f;
		break;
	}
	rotation_threshold = physics_type ? 0.5f : 1.0f;

	vector3f const *body_angular_velocity;
	s_havok_component_rigid_body const *first_body = &component->rigid_bodies.data[rigid_body_index_a];
	angular_velocity = first_body->angular_velocity;
	real rotation_speed = impact->unknown8c;
	strength = 0.0f;
	if (impact->component_b != NONE)
	{
		body_angular_velocity = &havok_component_get(impact->component_b)->rigid_bodies.data[rigid_body_index_b].angular_velocity;
		angular_velocity.i -= body_angular_velocity->i;
		angular_velocity.j -= body_angular_velocity->j;
		angular_velocity.k -= body_angular_velocity->k;
	}
	impact->type = NONE;
	if ((rotation_speed > rotation_threshold * rotation_threshold ||
		squared_length_kij(&angular_velocity) > 2.4674013f) &&
		impact->unknown40 > minimum_impulse)
	{
		impact->type = 0;
		real impulse;

		if (impact->unknown40 > maximum_impulse)
		{
			impulse = maximum_impulse;
		}
		else if (impact->unknown40 < maximum_impulse)
		{
			impulse = impact->unknown40;
		}
		else
		{
			impulse = impact->unknown40;
		}
		strength = (impulse - minimum_impulse) / (maximum_impulse - minimum_impulse);
	}
	else if (impact->unknowne)
	{
		long list_index = component->unknown20;
		long sliding_count = 0;
		long rolling_count = 0;
		real sliding_total = 0.0f;
		real rolling_total = 0.0f;
		long i;

		for (i = 0; i < (list_index == NONE ? 0 : ((s_impact_array *)g_51ec00->data)[list_index & 0xffff].count); i++)
		{
			long other_index = ((s_impact_array *)g_51ec00->data)[list_index & 0xffff].impacts[i];

			if (other_index != impact_index)
			{
				s_impact *other = &((s_impact *)g_51ebfc->data)[other_index & 0xffff];

				if (!other->unknowne &&
					impact->material_a == c_type_47f957(other->material_a) &&
					impact->material_b == c_type_47f957(other->material_b) &&
					other->unknownd != NONE)
				{
					switch (other->type)
					{
					case 2:
						sliding_count++;
						sliding_total += other->unknown4c;
						break;
					case 3:
						rolling_count++;
						rolling_total += other->unknown48;
						break;
					}
				}
			}
		}
		if (rolling_count > 0 && rolling_count >= sliding_count)
		{
			impact->type = 3;
			impact->unknown48 = rolling_total / rolling_count;
		}
		else if (sliding_count > 0)
		{
			impact->type = 2;
			impact->unknown4c = sliding_total / sliding_count;
		}
		else
		{
			impact->type = 1;
		}
	}
	else
	{
		s_havok_component *component_a = havok_component_get(impact->component_a);
		real maximum_speed = 7.0f;
		real speed_ratio;
		hkRigidBody *rigid_body;
		vector3f velocity;
		real speed;

		if (impact->unknownd == NONE)
		{
			maximum_speed = 0.5f;
		}
		speed_ratio = impact->unknownd != NONE ? 8.0f : 1.25f;
		rigid_body = component_a->rigid_bodies.data[rigid_body_index_a].rigid_body;
		if (!rigid_body->m_fixed)
		{
			point3f const *local_1 = (point3f const *)&rigid_body->m_motion->m_linear_velocity;
			velocity.i = local_1->x;
			velocity.j = local_1->y;
			velocity.k = local_1->z;
		}
		else
		{
			velocity = *g_4687a4;
		}
		if (impact->component_b != NONE)
		{
			vector3f velocity_b;

			havok_component_rigid_body_linear_velocity_get(havok_component_get(impact->component_b), rigid_body_index_b, &velocity_b);
			velocity.i -= velocity_b.i;
			velocity.j -= velocity_b.j;
			velocity.k -= velocity_b.k;
		}
		speed = (real)sqrt(length_sq3f(&velocity));
		if (speed > 0.05f && !impact->unknownf &&
			(impact->unknown44 < 0.001f || speed / impact->unknown44 > speed_ratio))
		{
			impact->type = 2;
			impact->unknown4c = (MIN(speed, maximum_speed) - 0.05f) / (maximum_speed - 0.05f);
		}
		else if (impact->unknown44 > 0.05f)
		{
			impact->type = 3;
			impact->unknown48 = (MIN(impact->unknown44, 4.0f) - 0.05f) / (4.0f - 0.05f);
		}
		else
		{
			impact->type = 1;
		}
	}
	if (impact->type == 0)
	{
		if (!impact->unknown10)
		{
			impact->unknown14 = 0.0f;
		}
		impact->unknown14 = MAX(impact->unknown14, strength);
		if (impact->unknown10 == 1)
		{
			impact_set_peak(impact, impact->unknown14);
		}
		impact->unknown10 = MIN(impact->unknown10 + 1, 1);
	}
	else
	{
		if (impact->unknown10)
		{
			impact_set_peak(impact, impact->unknown14);
		}
		impact->unknown10 = 0;
	}
	impact->unknown91 = PIN(impact->type, 2, 3) == impact->type ? MIN(impact->unknown91 + 1, 0x7e) : 0;
}

// @retail 0x22a060
void impact_sounds_stop(
	s_impact *impact,
	bool stop_effects,
	bool stop_looping_sounds)
{
	if (stop_looping_sounds)
	{
		if (impact->looping_sound_a != NONE)
		{
			function_18a5e0(impact->looping_sound_a);
			impact->looping_sound_a = NONE;
		}
		if (impact->looping_sound_b != NONE)
		{
			function_18a5e0(impact->looping_sound_b);
			impact->looping_sound_b = NONE;
		}
	}
	if (stop_effects)
	{
		if (impact->effect_a != NONE)
		{
			function_177260(impact->effect_a, true);
			impact->effect_a = NONE;
		}
		if (impact->effect_b != NONE)
		{
			function_177260(impact->effect_b, true);
			impact->effect_b = NONE;
		}
	}
}

// @retail 0x2277b0
void impact_release(
	long impact_index,
	s_impact *impact)
{
	if (impact->reference_count == 1 && PIN(impact->unknown10, 1, 1) == impact->unknown10)
	{
		long rigid_body_index_a;
		long rigid_body_index_b;

		impact_rigid_body_indices_get(impact, impact_index, &rigid_body_index_a, &rigid_body_index_b);
		impact_set_peak(impact, impact->unknown14);
		function_2294a0(impact_index, rigid_body_index_a, rigid_body_index_b, impact);
	}
	impact->reference_count--;
}

// @retail 0x2266a0
void function_2266a0(
	long impact_index)
{
	s_impact *impact = impact_get(impact_index);
	s_havok_component *component = havok_component_get(impact->component_a);
	s_impact_array *impacts;

	if (impact->sort_index != NONE)
	{
		g_50213c[impact->sort_index] = NONE;
	}
	impact_sounds_stop(impact, true, true);
	if (impact->reference_count != 0)
	{
		if (impact->unknownd != NONE)
		{
			impact_release(impact_index, impact);
		}
		else
		{
			for (long i = 0; i < component->unknown88.size; i++)
			{
				s_havok_component_element48 *constraint = &component->unknown88.data[i];

				if (constraint->impact_index == impact_index)
				{
					impact_release(impact_index, impact);
					constraint->impact_index = NONE;
				}
			}
			for (long i = 0; i < component->unknown7c.size; i++)
			{
				s_havok_component_element0c *contact = &component->unknown7c.data[i];

				if (contact->impact_index == impact_index)
				{
					impact_release(impact_index, impact);
					component->unknown7c.data[i].impact_index = NONE;
				}
			}
		}
	}
	impacts = impact_array_get(component->unknown20);
	for (long i = 0; i < impacts->count; i++)
	{
		if (impacts->impacts[i] == impact_index)
		{
			impacts->impacts[i] = impacts->impacts[impacts->count - 1];
			impacts->count--;
			break;
		}
	}
	if (impact_array_get(component->unknown20)->count == 0)
	{
		record_pool_release(g_51ec00, component->unknown20);
		component->unknown20 = NONE;
	}
	record_pool_release(g_51ebfc, impact_index);
}

// @retail 0x2264a0
long impact_new(
	s_impact_data const *data,
	long type)
{
	long impact_index = record_pool_allocate(g_51ebfc);
	byte *definition_a;
	s_impact *impact = impact_get(impact_index);

	definition_a = impact_component_definition_get(data->component_a);

	if (data->component_b != NONE)
	{
		byte *definition_b = impact_component_definition_get(data->component_b);

		impact->unknownb = MIN(definition_a[0x1a], definition_b[0x1a]);
	}
	else
	{
		impact->unknownb = definition_a[0x1a];
	}
	impact->flags = 0;
	impact->priority = impact_distance_squared_to_nearest_player(&data->position, type);
	impact->type = (char)type;
	impact->reference_count = 0;
	impact->age = 0;
	impact->component_a = data->component_a;
	impact->component_b = data->component_b;
	impact->unknownd = (char)data->type;
	impact->unknowne = data->unknown38;
	impact->unknownf = false;
	impact->material_a = data->material_a;
	impact->material_b = data->material_b;
	impact->unknown1c = 0x7f;
	impact->unknown1e = 0x7f;
	impact->unknown20 = 0x7f;
	impact->looping_sound_a = NONE;
	impact->looping_sound_b = NONE;
	impact->effect_a = NONE;
	impact->effect_b = NONE;
	impact->unknown1d = NONE;
	impact->unknown10 = 0;
	impact->unknown11 = false;
	impact->unknown14 = 0.0f;
	impact->unknown18 = 0.0f;
	impact->unknown1f = NONE;
	impact->normal = data->normal;
	function_1201a0(&impact->normal, g_4687b0);
	dword const *local_0 = (dword const *)&data->position;
	*(dword *)&impact->position.x = local_0[0];
	*(dword *)&impact->position.y = local_0[1];
	*(dword *)&impact->position.z = local_0[2];
	impact->unknown48 = 0.0f;
	impact->unknown4c = 0.0f;
	impact->sort_index = NONE;
	impact->unknown8c = 0.0f;
	impact->unknown90 = 0;
	impact->unknown91 = 0;
	impact->shape = data->shape;
	impact->time = NONE;
	impact->unknown98 = 0.0f;
	if (impact_component_b_is_faster(data->component_a, data->component_b))
	{
		impact->flags |= 2;
	}
	else
	{
		impact->flags &= ~2;
	}
	if (data->type == NONE)
	{
		impact->reference_count++;
		impact_local_positions_update(impact, data->unknown08, data->unknown14);
		impact_release(impact_index, impact);
	}
	return impact_index;
}

struct s_material_index_2285d0
{
	short index;
	s_material_index_2285d0() : index(NONE) {}
};

static __forceinline s_impact_object *component_object_get_2285d0(long component_index)
{
	s_havok_component *component = havok_component_get(component_index);
	s_havok_component *&barrier = component;
	return impact_object_header_get(barrier->object_index)->object;
}

static __forceinline long component_tag_index_get_2285d0(long component_index)
{
	s_havok_component *component = havok_component_get(component_index);
	s_havok_component *&barrier = component;
	s_impact_object *object = impact_object_header_get(barrier->object_index)->object;
	s_impact_object *&object_barrier = object;
	byte *bytes = impact_tag_get(object_barrier->definition_index);
	byte *&bytes_barrier = bytes;
	return *(long *)(bytes_barrier + 0x58);
}

// @retail 0x2285d0
void impact_material_effects_get_for_component(
	long component_index,
	long unknownd,
	vector3f const *normal,
	long unknownb,
	bool has_component_b,
	point3f const *position,
	c_type_47f957 material_a,
	c_type_47f957 material_b,
	long type,
	long *first_value04,
	long *second_value04,
	long *first_value,
	long *second_value,
	long *first_value0c,
	long *second_value0c)
{
	point3f point = *position;
	long tag_index = NONE;
	s_material_index_2285d0 material;
	s_location location;
	long index;

	if (!has_component_b)
	{
		point.x += normal->i * g_47f05c;
		point.y += normal->j * g_47f05c;
		point.z += normal->k * g_47f05c;
	}
	function_11bed0(&location, &point);
	if (location.cluster_index == NONE)
	{
		location = component_object_get_2285d0(component_index)->location;
	}
	if (function_11c120(&location, &point, &material.index))
	{
		material_b.m_index = material.index;
	}
	if (component_index != NONE && unknownd == NONE)
	{
		tag_index = component_tag_index_get_2285d0(component_index);
	}
	switch (type)
	{
	case 0:
		index = unknownb + 10;
		break;
	case 2:
		index = 14;
		break;
	default:
		index = 13;
		break;
	}
	function_1883e0(tag_index, false, position, material_a, material_b, index, unknownb,
		first_value04, second_value04, first_value, second_value, first_value0c, second_value0c);
}

PRIVATE __forceinline s_object_definition *function_2284c1(long arg_0)
{
	return (s_object_definition *)impact_tag_get(impact_object_header_get(havok_component_get(arg_0)->object_index)->object->definition_index);
}

// score 50 (was 81): with 0x2285d0's normal third (machine 3, for 0x2294a0's match) the call's arguments are formed in
// retail's order; the notes below were measured on the earlier order.
// Earlier 81: the impact arrives in EAX where retail passes it in ECX, and component_index then takes ECX
// (retail ESI); every later difference follows. The allocator ranks the impact at 104 (three references in the
// 12-candidate call block) above the four tag-lookup temporaries at 80 (cost 10 in 8-candidate blocks); ranked below
// them (a forced-ranking search) the count is 34, with component_index still in EAX. Tried (M3 lane 1 r171): a
// `has_component_b` bool for the test and the call 92 (279 B); the 0x2285d0 call written in each arm 146 (305 B); both
// tag tests through the existing component_tag_index_get_2285d0 78 (270 B: its reference-bound locals add three
// candidates to each lookup block, so the impact takes ECX as retail, but the component address is not folded,
// `add eax, esi` where retail has `[eax + esi + 8]`); that with component_index assigned first in each arm 77 at 267 B
// (lead, arm order by score); `*(long *)(impact_component_definition_get(x) + 0x58)` 125 (226 B); this helper
// returning the +0x58 field 81 (same code), with object/bytes reference-bound locals 81; component_object_get_2285d0
// plus impact_tag_get 91; the selection as a `use_component_b` bool and three conditional values 93; component_a
// named once for the first lookup and the else arm 86; only the component_b lookup through
// component_tag_index_get_2285d0 56 (268 B: entry and first lookup retail's; lead, parallel tests spelled differently),
// only the component_a lookup through it 74.
// HELD (needs the owner's OK; held as a patch), m3 lane 11 r172: 0x2285d0's parameters in the order retail's call sets
// them up (component_index, unknownd, then normal, the one register argument, set up between the pushes of unknownb and
// unknownd) take this function to 50 at 267 B with 0x2285d0 still matching: the impact then arrives in ECX and every
// register is retail's. Left is retail's store of material_b back into its own home in the use-b arm (`mov word ptr
// [esp + 0x1c], ax`), which this build drops (a forced-ranking search finds no decision for it). On the reorder: the
// use-b arm's two material stores swapped 6 (plain; the materials then trade homes), the other arm's swapped 7, both 52;
// the material names, their declaration order, component_index first in each arm, the condition negated with the arms
// exchanged, member-wise copies, a constructed copy for the self-store: 50 each; short locals 112 (241 B); initialisers
// at the declarations with a single if 96 (279 B).
// GA23 (15 fast trials, 0x2285d0 untouched/MATCH, 0x2294a0=586): retail 0x2294a0 sets up `mov ecx, ebx` last after all
// 10 stack pushes (confirming `impact` is param 1). On HEAD without touching 0x2285d0: macro 2284c1 / swap decl order /
// helper plain locals / symmetric bool helper / direct no-helper / non-const impact / swap both material assigns /
// `inline_depth(1)` diag all 81 (same code); `component_index` first in both arms 83 (270 B); both `component_a` and
// `component_b` locals 91 (272 B, al 111->65, `impact` moves to EDX, confirming `lea eax,[..+0x5c]` setup order follows
// 0x2285d0's parameter order); dead object header in helper 93; default-init single if 96; in-place material swap 100
// (253 B); call-args locals at top diag 122; plain inline helper 125 (226 B, 0x2294a0->754). Body unchanged.
// M3 lane 14 r162 (fast with 0x2285d0 MATCH and 0x2294a0 586 unchanged): still BLOCKED-BY 0x2285d0's parameter order
// (contributor code; the reorder is held). Tried: component_b read once into a long used for the test, the use-b arm
// and the call's flag 81 (same code); the condition negated with the arms exchanged 81 (same code); the use-a values
// assigned first with a single overriding if 96 (277 B); the normal's address taken into a pointer at the top 91
// (277 B); component_index initialised to NONE 81 (same code). Body unchanged.
// M3 lane 5 r267 (fast screen with 0x2285d0 MATCH each run; control 81). Why the held reorder works (colouring order
// read on both forms): the ranking is the same either way (the impact 104 = 22 + 16 + 4 + 72 less 10, each lookup
// temporary 80), but with the normal as 0x2285d0's third parameter its EAX argument is formed before the impact's
// last read (unknownd), so EAX is not free for the impact and it takes ECX; with the normal first it is formed last
// and the impact keeps EAX. No form of this body can move that, so this stays BLOCKED-BY 0x2285d0's declared order.
// Re-measured on the held reorder: 50 (267 B; only the use-b arm's self-store missing, its load is left dead), the
// use-b arm's stores swapped 6. New on the held reorder, for the self-store: the second material written back into
// the material_b parameter with no second local (the use-b arm then copies only the first) 41, the same with an
// explicit `material_b = material_b;` 41 (same code: load and store both go); the test in a named bool with a
// ternary for each material and the index 48 (271 B), the same writing material_b in place 48; the callee called in
// each arm with the materials exchanged 136 (297 B, the two calls are not merged), on this body 146 (305 B).
// Reading: in the swapped-store lead the kept self-store has the index load scheduled between its load and store;
// retail keeps it with nothing between, so retail's second material is a separate object that only shares the
// parameter's cell.
// M3 lane 5 r269 (fast screen with 0x2285d0 MATCH and 0x2294a0 495; control 81): the per-component helper returning
// the bool `+0x58 entry != NONE` for both tests 81 (same code). First difference is still the impact's register (EAX
// for retail's ECX), set by 0x2285d0's declared parameter order (contributor code): BLOCKED-BY 0x2285d0.
// GA53 (16 fast trials with 0x2285d0 MATCH and 0x2294a0 487; control 81 at 275/267 B; body unchanged): still
// BLOCKED-BY contributor 0x2285d0's declared parameter order. Even as a const/non-const s_impact member (__thiscall),
// LTCG still assigns impact to EAX (81 each, same code); impact as last param 86 (2294a0 521); writing material_b in
// place 80 (267/267 B, drops self-store, impact still EAX); use-b defaults with single overriding if 96 (279 B);
// s_havok_component pointer locals 94 (280 B); nested if with tag_a/def locals, two-if use_b bool, member-wise or
// constructed material copies, inline component-select helper, late call-arg locals, impact const ref, and swapped
// use-b or else material stores all 81 (same code).
// M3 lane 3 r341 (H2M_FAST with 0x2285d0 and 0x2294a0; control 81). The test's +0x58 reads are now the typed object
// definition's footstep effect tag index (include/object_tag_definitions.h; same code, 81). Allocator reading
// unchanged: the impact ranks 104 (72 of it from three references in the 12-candidate call block) against 80 for
// each lookup temporary (cost 10 in an 8-candidate block), and it gets EAX because nothing else holds EAX while it is
// live: the normal's EAX argument is formed after its last read. Forms: component_index initialised from component_a
// at its declaration, the materials still set in both arms, 85 (271 B); the materials initialised at their
// declarations, component_index set in both arms, 88 (272 B); component_a bound to a `long const &` for the first
// lookup and the else arm 81; component_b bound the same way for the test, the lookup and the use-b arm 83 (269 B).
// Still BLOCKED-BY 0x2285d0's declared parameter order (contributor code; the reorder is held).
// M3 lane 5 r278 (fast with 0x2285d0 MATCH; control 81). Allocator reading: in retail the normal's EAX argument is
// formed between the unknownb push and the unknownd load, so EAX is busy while the impact and component_index are
// both live and they take ECX and ESI; ours forms it first (main: `add eax, 0x5c` over the impact) or last, as
// 0x2285d0's declared order sets it. Forms: the normal named in a pointer local just before the call 81 (same code);
// both tests through the existing component_tag_index_get_2285d0 re-measured 78 (270 B: the lookup temporaries then
// rank 110 above the impact's 107, so the impact takes ECX as retail, and component_index takes EAX, retail ESI);
// this file's tag helper with only the component pointer bound to a reference 91 (277 B), with only the object
// pointer bound 81 (same code); the helper tests with `has_component_b` named for the test and the call's flag 87
// (269 B). Still BLOCKED-BY 0x2285d0's declared parameter order (contributor code; the reorder is held).
// M3 lane 16 r225 (H2M_FAST with 0x2285d0 and 0x2294a0; control 81). A file-local inline wrapper taking the arguments
// in retail's setup order (component_index, unknownd, normal, unknownb, ...) and calling 0x2285d0 unchanged 81, as
// __forceinline or inline (same code: the expansion forwards the normal into the call; diagnostic only). With
// 0x2285d0's own parameters in that order (held with 0x2294a0's match, needs the owner's OK) 50, plain too; with the
// use-b arm storing second_material first 6. What is left there is the two material locals' homes: both have three
// references, and the one that reaches the count first (first_material, pushed first) joins material_b's argument
// home, where retail puts second_material. On that base: the declarations swapped 6 (same code); the else arm storing
// second_material first 52, with the declarations swapped 52; without the use-b arm swap, the declarations swapped 50,
// with the else arm swapped 7; second_material initialised at its declaration (to a or b) 6 (the dead store is not
// counted). Body unchanged.
// M3 lane 4 r303 (H2M_FAST with 0x2285d0 and 0x2294a0, both MATCH each run; control 50; the use-b arm's stores swapped
// re-measured 6). Retail's own self-copies elsewhere (a byte scan finds a dword one in matched 0xaa4d0, where a hoisted
// copy of a parameter is spilled back into that parameter's home) survive as spills; here ours loads material_b and
// drops the store. Forms: second_material bound by reference to material_b, so the use-b arm assigns the parameter to
// itself, 41 (match-only: a reference that renames a parameter; the compiler then drops the load as well as the store);
// the use-b arm's second store after component_index 50, the else arm's 50, both 50 (same code); second_material
// initialised to material_a at its declaration with the else arm's store dropped 84 (272 B). Body unchanged.
// @retail 0x2284c0
void impact_material_effects_get(
	s_impact const *impact,
	point3f const *position,
	c_type_47f957 material_a,
	c_type_47f957 material_b,
	long type,
	long *first_value04,
	long *second_value04,
	long *first_value,
	long *second_value,
	long *first_value0c,
	long *second_value0c)
{
	long component_index;
	c_type_47f957 first_material;
	c_type_47f957 second_material;

	if (impact->component_b != NONE &&
		function_2284c1(impact->component_a)->footstep_effects.tag_index == NONE &&
		function_2284c1(impact->component_b)->footstep_effects.tag_index != NONE)
	{
		second_material = material_b;
		first_material = material_a;
		component_index = impact->component_b;
	}
	else
	{
		first_material = material_b;
		second_material = material_a;
		component_index = impact->component_a;
	}
	impact_material_effects_get_for_component(component_index, impact->unknownd, &impact->normal, impact->unknownb, impact->component_b != NONE,
		position, second_material, first_material, type,
		first_value04, second_value04, first_value, second_value, first_value0c, second_value0c);
}

PRIVATE __forceinline real impact_level_get(s_impact const *impact, char type)
{
	real level;

	if (type == 3)
	{
		level = PIN(impact->unknown48, 0.0f, 1.0f);
	}
	else
	{
		level = PIN(impact->unknown4c, 0.0f, 1.0f);
	}
	return level;
}

PRIVATE inline void impact_effect_data_new(s_effect_new_data *data, long definition_index, s_impact_effect_location const *location, real scale)
{
	memset(data, 0, sizeof(*data));
	data->color_a = 0xff808080;
	data->color_b = 0xff808080;
	data->unknown34 = 0;
	data->unknown38 = 0;
	data->unknown3c = 0;
	data->unknown30 = 0;
	data->unknown5c = 0;
	data->unknown00 = 0;
	data->unknown18 = NONE;
	data->unknown08 = NONE;
	data->unknown10 = NONE;
	data->unknown0c = NONE;
	data->unknown14 = NONE;
	data->definition_index = definition_index;
	data->unknown20 = 1;
	data->location = location;
	data->scale_a = scale;
	data->scale_b = scale;
}

/* effect_parameters_initialize_inline's defaults (src/unknown_175bd0.cpp), on this file's view of the parameters */
PRIVATE __forceinline void impact_effect_data_initialize(s_effect_new_data *data)
{
	memset(data, 0, sizeof(*data));
	data->definition_index = NONE;
	data->unknown18 = NONE;
	data->unknown08 = NONE;
	data->unknown34 = 0;
	data->unknown38 = 0;
	data->unknown3c = 0;
	data->unknown10 = NONE;
	data->unknown0c = NONE;
	data->unknown14 = NONE;
	data->scale_a = 1.0f;
	data->scale_b = 1.0f;
	data->unknown30 = 0;
	data->color_a = 0xff808080;
	data->color_b = 0xff808080;
	data->unknown5c = 0;
	data->unknown00 = 0;
}

// Matched (was 495): M3 lane 16 r225's form, kept by machine 3 after a full check (0 lost). 0x2285d0 takes its normal
// third, after component_index and unknownd, as retail's register setup at its one call shows; 0x22a060's two flags
// and 0x227af0's last two pointers are in retail's order; the effect-data defaults are filled in retail's store order;
// and previous_type is read once into a local. 0x2285d0 and 0x22a060 still match. Earlier notes:
// Earlier 495 (was 586): statement-by-statement walk against retail found no logic differences. What still differs is
// register and stack allocation. Retail keeps the impulse block's scale in xmm5 (spilled at [esp+8], reloaded right after
// each call) where ours reloads xmm0 before each use. It also passes the impact to 0x2284c0 in ECX where ours uses EAX,
// and passes both materials through stack temporaries ([esp+0x24] and [esp+0x94]) where ours reads material_a directly.
// The previous_type load is a separate fresh load in retail's two blocks and is spilled to [esp+0xe]; ours shares one load
// from the top. Tried: previous_type declared at the top of the else block (634), inside the condition (688), a copy of
// material_a as a local (656), explicit if/else for scale instead of PIN (686), scale declared in each block (688),
// level folded into the condition (640).
// Permuter, 35 minutes (11-05): its best form needs a flag set inside a test, the impact object lookup written out,
// temporaries and casts. Its one plain part, impact->type read at each use instead of the `type` local, gives 553.
// M3 lane 8 r235 (H2M_FAST with 0x228770, 0x2284c0 and the matched 0x2266a0, 0x2268e0, 0x226f80, 0x2277b0, 0x2285d0;
// baseline 651): the entry type local gone, the field read at its four uses 586 (kept: the impulse block loads it where
// retail does); declared in each block instead 586 (same code); the else block's `type` read at each use 586 (same
// code). Retail copies both materials into stack temporaries before the 0x2284c0 call (a converting construction):
// both passed directly 725 (frame 0xc8), with `local_3` removed 725, as `c_type_47f957(x.m_index)` temporaries 620 at
// 2997 B (aligned 72, frame 0xd0 = retail; left: 0x2284c0 takes the impact in EAX, retail ECX, BLOCKED-BY 0x2284c0,
// contributor code; the effect fill's colour constant in EAX with a re-zero, retail ECX; the continuing arm's spilled
// entry value; two byte homes swapped); the effect fills through the unused inline twin above 1424 (not expanded).
// M3 lane 3 r307 (H2M_FAST; aligned counts from a sequence diff in brackets, the 586 body [406]): retail builds both
// material arguments as by-value temporaries in two stack slots that its two calls use the other way round and that
// the later `size` pair and the component pointer reuse. Passing `c_type_47f957(impact->material_a)` copies gives that
// frame without the overlay local: 620 at 2997 B [72]. The fill helper's NONE and zero stores interleaved as retail's
// third fill stores them (0x2298d6: two NONE stores, three zero stores, three NONE stores, three zero stores), with the
// colours after the second NONE group, make all five fills retail's, the colour constant in ECX and the block fill's
// zero kept in EAX: 489 at 2987 B [36]. NOT KEPT (review): the colours' place is a statement order picked by score, kept only
// with a byte match, and the copies alone rise to 620; both are in build/r307/held-2294a0-order.patch. The colours' place was screened: first, they re-zero EAX in
// every fill (2997 B); after every zero store they take EAX 519 [72]; after the first three zero stores 502 [54];
// after the two NONE and three zero stores 491 [44]; after the second NONE group 489 [36], the only placement of
// eight that gives all five fills.
// The seven bytes still missing are one local: retail reads the previous continuous type once, keeps it in a stack
// byte (+0xe, reused later for the effects flag) and reads it back after the two has-sounds calls. A `char
// previous_type` local alone folds back into the field (489, same code).
// LEAD, not kept (build/r307/held-2294a0.patch): with that local, one of the two pending stores made through a pointer
// local (`char *pending_ticks = &impact->unknown20; *pending_ticks = 0;`, or the same for the pending type) gives 62
// at retail's 2994 B [26], byte homes included: a store through a pointer local ends the compiler's cached read of the
// field, so the local keeps its own home. A one-use pointer to a field is kept only with a byte match, which the callee
// below rules out. Other forms for that store: the pending type through one pointer or one reference at all four uses
// 481 (2982 B); the four bytes read as an array or as two type/ticks pairs 489/489; either pending byte as a
// bit-field 489/489; the has-sounds helper defined after this function 489; `inline` on its definition 489; its
// result written through a pointer to its own local (diagnostic) [75] at 3015 B.
// The effect location's flags word stored ahead of the normal copy 487 (retail's entry order; two points, not kept).
// Left on the 62 form: BLOCKED-BY 0x2284c0 (contributor code, 81): it takes the impact in EAX where retail has ECX,
// which also moves the store order ahead of both calls here (the allocator ranks its impact parameter 104 against 80
// for its four lookup temporaries; ranked below them it scores 34); `!continuing` read into DL ahead of the push;
// one address formed a step early before the orientation call.
// M3 lane GA round 8 (plain-checked across all 34 impacts.cpp functions + 0x206090; 586 -> 495 at 2987/2994 B, +0x95,
// aligned 406 -> 36; all 27 matched impacts.cpp peers MATCH): replaced the hand-written s_effect_new_data /
// s_impact_effect_location / function_2294a1 duplicates with include/effects.h's s_effect_parameters / s_effect_marker
// and a verbatim copy of the existing matched effect_parameters_initialize_inline (src/unknown_175bd0.cpp;
// src/projectiles.cpp keeps its own) plus by-value c_type_47f957(impact->material_a/b) copies (dropping the local_3 union and
// local-bound size reference); 495 (-91 points, no statement order picked by score), but HELD as a patch: on main the whole-image check then loses the
// matched 0x185be0 (src/unknown_185be0.cpp), as 0x228770's helper forms did (m3 review). Also tried: cross-TU calls to
// matched 0x176a50 (1263-1335, 2422-2487 B, stays out of line); vehicles.cpp init order 501; scale ahead of the four
// continuous NONE outputs alone 495 (al 28); single-field tick-counter / type-slot classes on s_impact 495 (493 with
// impact->type field reads); 2-byte pending sub-struct with plain field stores 495, with constructor 627 (3016 B).
// Leads (not kept: one-caller method / field pointer / declaration order without a byte match): 2-byte pending sub-struct
// method `pending.reset(type)` with `previous_type` local 68 at 2994/2994 B (al 32, no pointer local); 2-byte
// s_impact_state (active_state + pending_state) `.set()` 109, with scale before NONE outputs 69 (67 with field type);
// 2-use pointer/reference or memset(&unknown20, 0, 1) with `previous_type` 68 at 2994 B (al 32), plus scale before NONE
// outputs 28 (al 24), plus r307 fill order and name-before-forward 20 at 2994 B (+0x199, al 16: only 0x2284c0 EAX/ECX,
// 2 jump targets, `!continuing` dl/al, and 2 lea order before 0x227af0). Still BLOCKED-BY 0x2284c0 (contributor code).
// m3 review: the shared helper moved to include/effects.h is not inlined here (1187), nor is that copy as plain
// inline (1197); with impacts.cpp at HEAD the same tree keeps 0x185be0 (0 lost).
// M3 lane 4 r268 (kept, 586 -> 495 at 2987/2994 B, plain): the GA round 8 form without include/effects.h. The effect
// fills call this file's copy of the shared initializer's defaults (impact_effect_data_initialize, in
// effect_parameters_initialize_inline's order, on s_effect_new_data) and then set the effect's fields, as that
// initializer's callers do; the materials go to 0x2284c0 as by-value c_type_47f957 copies (the two-view local_3 and its
// cast gone). GA8's whole-image loss was the include, not the body: effects.h alone (no code change) loses 0x185be0,
// 0x1c4590 and 0x24cf66, and so does any helper added to a file linked ahead of them (keeping function_2294a1 as a
// wrapper around the initializer: 495, but loses 0x1c4590 and 0x24cf66). Without the unknown00 store at each fill 632.
// GA8's 68/28/20 leads above were measured on the same code. Still BLOCKED-BY 0x2284c0 (contributor code).
// On this base: a named previous continuous type for its two reads 495 (same code); the location's tag stored ahead
// of its normal 493 (statement order, two points); the else block's type read at each use 493, with the named previous
// type 493; the contact time named once for its two tests 513.
// M3 lane 5 r267 (fast screen with 0x2284c0, 0x2285d0, 0x22a0e0, 0x228770, 0x226f80, 0x2268e0 and 0x22a560; control
// 495). The chain: this function is BLOCKED-BY 0x2284c0, which is BLOCKED-BY 0x2285d0's declared parameter order
// (held, see its note). For the previous-type local that retail keeps in a stack byte: the local alone 495 (same code,
// re-measured); with `inline` on the has-sounds helper's definition 495 (the helper's calls are not what ends the
// cached read), `inline` alone 495; the local read through a `char const &` bound to it 495 (folds back); the
// earlier lead (the local with the pending ticks cleared through a pointer local) re-measured 68 at 2994 B; on it
// the stop call's flag named (`bool stop_looping_sounds = !continuing;`) 68 (same code), on this body 495.
// Diagnostic with the held 0x2285d0 reorder and 0x2284c0's swapped-store lead applied: this body 484, the 68 lead 57.
// M3 lane 5 r269 (fast screen with 0x2284c0, 0x2285d0, 0x22a0e0, 0x228770, 0x226f80, 0x2268e0 and 0x22a560; control
// 495). New reading of the previous-type byte: the link keeps a value read before a call for a use after it only when
// it knows the callee writes no memory, and 0x22a0e0 is a pure leaf here, so our build re-reads the field after the
// two has-sounds calls; retail keeps the byte (+0xe) and reads it back, as for a callee summarised as writing memory.
// Diagnostic (reverted): a dead store through a pointer to a local of 0x22a0e0's own (its bytes unchanged, MATCH;
// 0x226f80 and 0x2268e0 MATCH) with the named previous type for the test and the continuing check 115 at 2992 B (alone,
// without the named type, 499 at 2983 B); a bool result written through a pointer 115 (0x22a0e0 5: `mov al` returns).
// Forms: 0x22a0e0 reading through a copy of its parameter, with the named type, 495 (same code); 0x22a0e0 as a loop
// walking the four indices 185 (2997 B; 0x22a0e0 22, 0x226f80 150, 0x2268e0 57); the named type alone 495; with 0x22a0e0
// defined after this function 495 (same code: the callee's summary is there either way). So retail's
// 0x22a0e0 is summarised as writing memory although its bytes are a pure leaf; no natural spelling of it found yet.
// Still BLOCKED-BY 0x2284c0 (and that by 0x2285d0's declared order, held).
// GA53 (29 fast trials + 1 plain check with all matched impacts.cpp peers and 0x185be0/0x1c4590/0x24cf66 MATCH; body
// unchanged at 495): a 487 lead (2987/2994 B, +0x95, aligned 41 -> 18, masked 32 -> 12) rests on match-only forms, so it
// counts only if it completes a byte match: impact_effect_data_initialize in the store order of the matched
// projectile_effect_parameters_reset_fd0e0 (src/projectiles.cpp) with unknown00 = 0 moved inside and the five call-site
// stores dropped (489, fixes all five effect fills); scale = impact_level_get(...) moved ahead of the four continuous
// NONE outputs (489, aligned 26); impact_sounds_stop (0x22a060) as (impact, stop_effects, stop_looping_sounds) and
// impact_orientation_get (0x227af0) as (..., position, up), following retail's argument setup order (489, aligned 20;
// 0x22a060 still MATCH, 0x227af0 still 4); and impact->type read directly in the else block in place of the type local
// (487, fixes the two 0x22999f jump targets). On 487 what remains is BLOCKED-BY 0x2284c0 (EAX/ECX + sound_position
// store order), effect_location.unknown18 vs normal (+0x95, 2 insns), and the 7-byte previous_type spill to [esp+0xe].
// Also tried on that base: scale declared per arm 487; impact_has_sounds_or_effects const param 489; sound_position
// location first 495; previous_type hoisted to else top 151 (2995 B, aligned worsens 41 -> 49, still re-reads
// [ebx+0x1d]); value-returning tick/enum operator= or void tick reset() 487-489; reference-returning operator= on
// unknown1d/1f (68, 2994 B, breaks 0x2264a0), unknown1c/1e/20 (70, breaks 0x2264a0), unknown1f only (58, 2996 B,
// 0x2264a0 MATCH), active/pending 2-byte state reset (57/55 at 2994 B, one-caller/synthetic).
// M3 lane 4 r291 (fast screen with 0x2284c0, 0x2285d0, 0x22a0e0, 0x228770, 0x226f80, 0x2268e0, 0x22a560, 0x2266a0 and
// 0x2277b0; control 495): the has-sounds helper's result written through a `bool &` bound to its result local (a store
// through a reference marks a callee as memory-writing, its bytes unchanged) 510 (2996 B) but its inlined copies change
// (0x226f80 128, 0x2268e0 103); with the named previous type 524 (3005 B); the named previous type alone 495 (same code);
// `continuing` tested on the `type` local in place of the +0x1f re-read 495 (2981 B); the level read with `type` 518.
// Still BLOCKED-BY 0x2284c0. Body unchanged.
// M3 lane 3 r341 (H2M_FAST with 0x2284c0, 0x2285d0, 0x22a0e0, 0x228770, 0x226f80, 0x2268e0 and 0x22a560; control 495).
// Reading: retail keeps the first read of the active type (+0x1d, the `type != ...` test) in a stack byte across the
// pending-state stores and both has-sounds calls and reads it back for the continuing check; that is a named value
// spilled because the link may not re-read the field, i.e. the has-sounds call summarised as writing memory (ours
// re-reads it). Diagnostic (reverted at once): the callee's result stored back through a pointer to its own local, with
// a named `previous_type` for the test and the check, 115 at 2992 B (register-masked aligned 26 -> 22; 0x22a0e0 5, the
// other impacts functions unchanged); with the else block reading impact->type at each use as well 113 (2992 B).
// Natural spellings of the callee with the named previous type, none of which changes its summary: an if-chain into a
// result bool 495 (0x22a0e0 17, 0x226f80 137), early returns 495 (0x22a0e0 15, 0x226f80 223), its fields read through
// an `s_impact const &` 495 (same code). Still BLOCKED-BY 0x2284c0 (and that by 0x2285d0's declared order, held) and by
// 0x22a0e0's write summary. Body unchanged.
// M3 lane 5 r278 (fast with 0x2284c0, 0x22a0e0, 0x226f80 and 0x2268e0; control 495): the active type read into a
// char inside the `type != ...` test and used for the continuing check 495 (same code: the field is re-read, no
// +0xe home); 0x22a0e0 taking `s_impact const *` 495 (same code); the impulse block's three effect fills each with its
// own data local 649 (3032 B); one sound play local for the three impulse sounds 495 (same code); the else block's
// type local as `long` 133 at 2997 B, but every type compare gains a movsx where retail compares bytes (aligned
// worse; the positional drop is only the length). Still BLOCKED-BY 0x2284c0 and by 0x22a0e0's write summary.
// M3 lane 16 r225 (H2M_FAST with 0x2284c0, 0x2285d0, 0x227af0, 0x22a060 and the other impacts functions; control 495):
// HELD byte match, held as a patch (needs the owner's OK): it needs contributor 0x2285d0's parameters reordered to
// (component_index, unknownd, normal, unknownb, ...) with its one call in 0x2284c0 updated to match. Plain check of
// the bundle: 0x2294a0 MATCH, 31 of the 34 impacts functions matching, the other three at their baseline counts
// (0x2284c0 50). The bundle, on that reorder: previous_type named in the else block for the `type != ...` test and the
// continuing check; the pending tick reset written through a `char *` to impact->unknown20 (the store through a
// pointer ends the cached read, so previous_type keeps retail's [esp+0xe] byte); impact_effect_data_initialize in the
// store order of projectile_effect_parameters_reset_fd0e0 with unknown00 = 0 inside and the five call-site stores
// dropped; scale read ahead of the four NONE outputs; effect_location.unknown18 set before the normal;
// impact_sounds_stop as (impact, stop_effects, stop_looping_sounds) and impact_orientation_get ending (..., position,
// up), both following retail's argument setup; impact->type in the first test with the type local for the rest.
// Steps (fast): the reorder alone 484 (2987 B); with previous_type 484; with previous_type and the pointer reset 57
// (2994 B); + the fill order 51; + scale first 10; + unknown18 first 6; + the two parameter orders 4; + impact->type
// in the first test 2; + 0x2284c0's use-b arm stores swapped MATCH (0x2284c0 6); without the arm swap MATCH (plain
// too). impact->type read in the whole else block in place of the type local 461 (2997 B), 459-460 with the fill.
// Without the reorder: all the forms above 12 (2994 B, 0x2284c0 81); previous_type with the pointer reset alone 68
// (2994 B); previous_type alone 495; has_sounds_or_effects as an s_impact member with previous_type 495. Keepable part
// (previous_type, the fill order and the two parameter orders) 489, without the fill order 495: below the keep bar, so
// the body was unchanged then. The 0x2285d0 parameter order above lifted the block.
// @retail 0x2294a0
void function_2294a0(
	long impact_index,
	long rigid_body_index_a,
	long rigid_body_index_b,
	s_impact *impact)
{
	s_impact_object *object = impact_object_header_get(havok_component_get(impact->component_a)->object_index)->object;
	s_impact_effect_location effect_location;
	long impulse_effect_a = NONE;
	long impulse_effect_b = NONE;
	real scale;
	bool impulse = false;

	effect_location.position = impact->position;
	effect_location.unknown18 = 0x600022b;
	effect_location.normal = impact->normal;

	if (impact->unknown11 && g_47f07a && impact->unknown1c > 2)
	{
		impulse = true;
		if (impact_type_is_continuous(impact->unknown1d))
		{
			real level = impact->unknown1d == 3 ? impact->unknown48 : impact->unknown4c;

			if (impact->unknown1d != 2 || !(level < 0.5f || impact->unknown18 > 0.25f))
			{
				impulse = false;
			}
		}
	}
	if (impulse)
	{
		s_sound_position sound_position;

		scale = PIN(impact->unknown18, 0.0f, 1.0f);
		long sound_a = NONE;
		long effect_a = NONE;
		long sound_b = NONE;
		long effect_b = NONE;
		long sound_c = NONE;
		long effect_c = NONE;
		sound_position.position = impact->position;
		sound_position.compressed_forward = vector3d_compress(&impact->unknown50);
		sound_position.velocity = *g_4687a4;
		sound_position.location = object->location;
		impact_material_effects_get(impact, &impact->position, c_type_47f957(impact->material_a), c_type_47f957(impact->material_b), 0,
			&sound_a, &effect_a, &sound_b, &effect_b, &sound_c, &effect_c);
		if (sound_a != NONE)
		{
			s_sound_label_play play;

			play.tag_index = sound_a;
			play.label = NONE;
			play.scale = scale;
			play.variant = NULL;
			function_189650(&sound_position, &play);
		}
		if (sound_b != NONE)
		{
			s_sound_label_play play;

			play.tag_index = sound_b;
			play.label = NONE;
			play.scale = scale;
			play.variant = NULL;
			function_189650(&sound_position, &play);
		}
		if (sound_c != NONE)
		{
			s_sound_label_play play;

			play.tag_index = sound_c;
			play.label = NONE;
			play.scale = scale;
			play.variant = NULL;
			function_189650(&sound_position, &play);
		}
		if (impact->shape.type == NONE)
		{
			s_effect_new_data data;

			if (effect_a != NONE)
			{
				impact_effect_data_initialize(&data);
				data.definition_index = effect_a;
				data.unknown20 = 1;
				data.location = &effect_location;
				data.scale_a = scale;
				data.scale_b = scale;
				impulse_effect_a = effect_new_from_parameters((s_effect_parameters *)&data);
			}
			if (effect_b != NONE)
			{
				impact_effect_data_initialize(&data);
				data.definition_index = effect_b;
				data.unknown20 = 1;
				data.location = &effect_location;
				data.scale_a = scale;
				data.scale_b = scale;
				impulse_effect_b = effect_new_from_parameters((s_effect_parameters *)&data);
			}
			if (effect_c != NONE)
			{
				impact_effect_data_initialize(&data);
				data.definition_index = effect_c;
				data.unknown20 = 1;
				data.location = &effect_location;
				data.scale_a = scale;
				data.scale_b = scale;
				impulse_effect_b = effect_new_from_parameters((s_effect_parameters *)&data);
			}
		}
		impact->time = g_510c54->game_time;
		impact->unknown98 = scale;
		impact->unknown1c = 0;
		impact->unknown10 = 0;
	}
	else
	{
		char type = impact->type;
		if (impact->type == 1 && impact->unknown1e * g_510c54->rate > 0.5f && impact_has_sounds_or_effects(impact))
		{
			impact_sounds_stop(impact, true, true);
			impact->unknown1d = NONE;
		}
		else if (impact_type_is_continuous(type) && impact->unknown91 > 2)
		{
			char previous_type = impact->unknown1d;
			if (type != previous_type && impact->unknown1e * g_510c54->rate > 0.5f)
			{
				bool continuing = false;

				if (impact->unknown1f != type)
				{
					char *pending_ticks = &impact->unknown20;
					*pending_ticks = 0;
					impact->unknown1f = type;
				}
				if (impact->unknown1f == type)
				{
					if (impact->unknown20 * g_510c54->rate > 0.3f || !impact_has_sounds_or_effects(impact))
					{
						if (impact_has_sounds_or_effects(impact))
						{
							continuing = impact_type_is_continuous(previous_type) && impact_type_is_continuous(impact->unknown1f);
							impact_sounds_stop(impact, true, !continuing);
						}
						impact->unknown1d = NONE;
					}
				}
				if (g_47f07a && (!impact_has_sounds_or_effects(impact) || continuing))
				{
					bool start_looping_sounds = impact->unknownd == NONE || impact->unknowne;
					bool start_effects = (impact->unknownd == NONE || !impact->unknowne) && impact->shape.type == NONE;
					scale = impact_level_get(impact, impact->type);
					long looping_sound_a = NONE;
					long looping_sound_b = NONE;
					long effect_a = NONE;
					long effect_b = NONE;

					impact_material_effects_get(impact, &impact->position, c_type_47f957(impact->material_a), c_type_47f957(impact->material_b), impact->type,
						&looping_sound_a, &effect_a, &looping_sound_b, &effect_b, NULL, NULL);
					if (start_looping_sounds)
					{
						if (continuing)
						{
							if (impact->looping_sound_a != NONE)
							{
								function_18a720(impact->looping_sound_a, impact->type != 2);
							}
							if (impact->looping_sound_b != NONE)
							{
								function_18a720(impact->looping_sound_b, impact->type != 2);
							}
						}
						else
						{
							if (looping_sound_a != NONE)
							{
								impact->looping_sound_a = function_18a6c0(looping_sound_a, impact_index);
								function_18a720(impact->looping_sound_a, impact->type != 2);
							}
							if (looping_sound_b != NONE)
							{
								impact->looping_sound_b = function_18a6c0(looping_sound_b, impact_index);
								function_18a720(impact->looping_sound_b, impact->type != 2);
							}
						}
					}
					if (start_effects)
					{
						s_effect_new_data data;

						if (effect_a != NONE)
						{
							impact_effect_data_initialize(&data);
							data.definition_index = effect_a;
							data.unknown20 = 1;
							data.location = &effect_location;
							data.scale_a = scale;
							data.scale_b = scale;
							impact->effect_a = effect_new_from_parameters((s_effect_parameters *)&data);
						}
						if (effect_b != NONE)
						{
							impact_effect_data_initialize(&data);
							data.definition_index = effect_b;
							data.unknown20 = 1;
							data.location = &effect_location;
							data.scale_a = scale;
							data.scale_b = scale;
							impact->effect_b = effect_new_from_parameters((s_effect_parameters *)&data);
						}
					}
					if (impact_has_sounds_or_effects(impact))
					{
						impact->unknown1e = 0;
						impact->unknown1d = impact->type;
					}
				}
			}
		}
	}
	impact->unknown20 = MIN(impact->unknown20 + 1, 0x7e);
	impact->unknown1c = MIN(impact->unknown1c + 1, 0x7e);
	impact->unknown1e = MIN(impact->unknown1e + 1, 0x7e);
	if (impact->effect_a != NONE || impact->effect_b != NONE || impulse_effect_a != NONE || impulse_effect_b != NONE)
	{
		real level = impact_level_get(impact, impact->unknown1d);
		s_havok_component *component = havok_component_get(impact->component_a);
		transform4x3f matrix;
		point2f size;
		vector3f velocity;
		hkRigidBody *rigid_body;

		impact_orientation_get(impact, impact_index, rigid_body_index_a, &matrix.up, &matrix.left, &size.x, &size.y, false,
			&matrix.position, &matrix.forward);
		matrix.left.i *= -1.0f;
		matrix.left.j *= -1.0f;
		matrix.left.k *= -1.0f;
		rigid_body = component->rigid_bodies.data[rigid_body_index_a].rigid_body;
		if (!rigid_body->m_fixed)
		{
			point3f const *local_2=(point3f const *)&rigid_body->m_motion->m_linear_velocity;
			velocity.i=local_2->x;
			velocity.j=local_2->y;
			velocity.k=local_2->z;
		}
		else
		{
			velocity = *g_4687a4;
		}
		if (impact->reference_count != 0 && impact->component_b != NONE)
		{
			vector3f velocity_b;

			havok_component_rigid_body_linear_velocity_get(havok_component_get(impact->component_b), rigid_body_index_b, &velocity_b);
			velocity.i -= velocity_b.i;
			velocity.j -= velocity_b.j;
			velocity.k -= velocity_b.k;
		}
		if (impact->effect_a != NONE && !function_17b030(impact->effect_a, &velocity, level, 0.0f, &matrix, &size.x))
		{
			impact->effect_a = NONE;
		}
		if (impact->effect_b != NONE && !function_17b030(impact->effect_b, &velocity, level, 0.0f, &matrix, &size.x))
		{
			impact->effect_b = NONE;
		}
		if (impulse_effect_a != NONE)
		{
			function_17b030(impulse_effect_a, &velocity, PIN(impact->unknown18, 0.0f, 1.0f), level, &matrix, &size.x);
		}
		if (impulse_effect_b != NONE)
		{
			function_17b030(impulse_effect_b, &velocity, PIN(impact->unknown18, 0.0f, 1.0f), level, &matrix, &size.x);
		}
	}
	impact->unknown11 = false;
}

/* the alignment of an impact's normal with a constraint's */
static inline real impact_constraint_alignment(s_impact const *impact, s_havok_component_element48 const *constraint)
{
	return dot3f(&impact->normal, &constraint->normal);
}

/* updates an impact from its constraints: position, normal, tangent velocity and peak speed */
// Matched (was 231): M3 lane 12 r192 applied lane 7 round 230's byte-matching form, whose whole-image losses (0x185be0
// and 0x24cf66) no longer occur on current main (full check: nothing lost). The form: the keep test's dot through a
// file-local helper taking the impact and the constraint, the test held in `bool keep`, unknown44 and unknown40
// cleared before the default position, the midpoint through vector3f_add_scaled, the constraint position sum through
// vector3f_add, the average and the tangent's scale through vector3f_scale, the relative velocity and the tangent and
// linear-velocity differences through vector3d_from_points3d, the two dead point-velocity calls into scoped locals
// and the first rigid body through a pointer local. Earlier notes:
// Earlier 231 (was 485): the midpoint through the existing vector3d_from_points3d + real_point3d_set (Gemini lane GA
// round 5, cut down at coordinator review 2026-11-25): retail's 0x70 frame and EBX = &impact->position come back;
// 1988 B against retail's 1981, first difference +0x248; whole-image check on main 12,400 matched, nothing lost.
// Earlier 485 (was 485): walked statement by statement against retail 0x228770-0x228f2a (2026-11-05): fields, offsets,
// condition directions, callee arguments and loop shape all agree; the remaining difference is register allocation
// and block layout. Retail keeps &impact->position in ebx for the whole function (lea ebx,[edi+0x68] at 0x228803,
// [ebx] in the constraint loop) and spills component to [esp+0x18] (frame 0x70); ours folds the address into
// [edi+0x68], keeps component in ebx and impact_index in ebp (frame 0x6c), and lays out the constraint if/else with
// the impact_release block first. Retail's two point-velocity calls before the shape test both write velocity_b, so
// they are dead and kept as is. Tried: a point3f* local for impact->position (485), function_227811 for the dots
// (485), !()/De Morgan/swapped forms of the constraint test (485), component computed after the early return (487),
// matrix at function scope (485), relative_velocity = velocity_a per component (508, 28 bytes short).
// Permuter, 35 minutes (11-05): 274 only with `constraint->impact_index` cleared as a volatile byte (a behaviour
// change), temporaries and casts. Lead: the constraint count read once into a local before the loop (`long
// constraint_count = component->unknown88.size;`) gives 327 fast, both callers still matching, since the stack slots
// and homes then line up; not kept, as retail rereads the size on every pass (latch 0x228bfa: `mov edx, [ecx+0x8c]`
// with the component reloaded from [esp+0x18] at 0x228bf2). The take block's sums in another order give 480; the
// constraint test inverted or the mass-ratio test as nested ifs change nothing.
// M3 lane 8 r235 (H2M_FAST with 0x2294a0 and the matched 0x2266a0, 0x2268e0, 0x226f80, 0x2277b0): the allocator has no
// candidate for the position's address at all (impact 459, constraint 254, component 88), so retail's EBX pointer
// (and with it the component's own home, frame 0x70) needs the address kept as a value. Forms, all folded back into
// `[edi + 0x68]`: the component through the pool data bound to a const reference 490; a position pointer local at all
// eleven uses 484; that pointer bound as `point3f *const &` 485; a `point3f &` local 484; pool reference + pointer 489.
// Shared separation with point setter, scaled add, half-separation helper, in-place half-separation, or staged half offsets 231/485/379/454/456.
// Averaged-position setter, both setters, and staged midpoint with x-z-y squared dot 509/242/236.
// In-place full separation, indexed additions, separate midpoint, or in-place separation with setter 485/396/383/232.
// Staged midpoint with one position pointer, displacement first, both, or precomputed coordinates 485/231/485/485.
// Staged midpoint with shared scaler before copy, direct scale, rejection continuation, or continuation with scaler and copy 231/242/231/231.
// NOT kept: the best setter form recovers the 0x70 frame and EBX position base but grows to 1988 bytes and groups the last two coordinate calculations before the first store.
// M3 lane 3 r308 (H2M_FAST with 0x2281a0, MATCH throughout; aligned = difflib rows, control 199). Retail has the
// component in EBP again at the velocity calls (`push ebp`) after spilling it at entry. The transform helper returning
// its output pointer 485 (same code), that pointer kept for the averaging block 485 (folds back); rigid body A through a
// pointer like B's 485; `position.x *= inverse_count;` 485. LEAD (not kept, the component fetched again only to move
// loads): the two rigid-body-A velocity calls given `havok_component_get(impact->component_a)` 351 at 2050 B, aligned
// 121: with fewer uses in that block the component loses EBX and much of the body becomes retail's.
// Not kept beyond the midpoint (coordinator review 2026-11-25, Gemini lane GA round 5): 228 at retail's 1981 B (first
// difference +0x248; all 27 matched impacts.cpp peers MATCH) from existing helpers only: the midpoint as
// vector3d_from_points3d + real_point3d_set (retail's 0x70 frame and EBX = &impact->position come back), the
// constraint position sum through vector3f_add, the average through vector3f_scale (dropping the one-use
// inverse_count), the relative velocity computed into velocity_a through vector3d_from_points3d (dropping the
// relative_velocity copy and its else arm) and its tangent part as dot3f + vector3f_scale + vector3d_from_points3d,
// and rigid_bodies[i] for .data[i]; without the two velocity forms 234 at 1994 B. On main the whole-image check then
// loses the matched 0x185be0 (2, +0x21c) and 0xc2d00 (2, +0x12e); the midpoint alone (kept, 231) loses nothing, and
// the other forms alone score 502 at 1960 B and lose both, so they wait for a form that keeps them. The lane's 76
// added statement order (unknown44 and unknown40 zeroed between the normal and the position), a local keep predicate,
// scoped locals for the two dead point-velocity calls and a new three-caller vector3f_sub (kept only with a byte
// match); its match-only leads: a new one-caller helper for the point along a line plus a one-use pointer to the
// first rigid body, 2 at 1981 B (only position.x + constraint->position.x at +0x43e), the position sum as a
// three-element loop 8 at 1982 B.
// Codex lane F round 514 (2026-11-25): no kept change (231). The default position copied after the two field clears
// gives 221, as do the copies as initializers at the declarations or the two clears chained; each moves a statement
// or a store, kept only with a byte match, so the code stays as main has it (lead only). The vector setter 288; a typed
// point advance 485 (it loses retail's frame and position base), with the clears separated 485, a named acceptance
// 482, a shared normal sum 486. Left: the midpoint still groups its coordinate calculations ahead of the stores (+0x248).
// GB12 (99 fast trials with 0x2281a0/0x228f30/0x2277b0/0x2266a0, all MATCH, control 231 at 1988/1981 B; body unchanged):
// on the match-only helpers + first-body-pointer base, existing `vector3f_add_scaled` + `vector3d_from_points3d` +
// `vector3f_add` + `vector3f_scale` (no new helpers) reaches 9 at exact 1981/1981 B (488/488 insns, +0x40b; only four
// offset-0 commutative float pairs); manual normal sum (`B04`) reaches 2 at 1981/1981 B (486/488 insns exact; only
// `position.x + constraint->position.x` at +0x43e; `component->rigid_body_mass_get`, in-place init, `vector3f` position,
// `+=` normal, `for (long i)`, no matrix scope, rename all tie at 2); symmetric `vector3f_add` for both normal and
// position + three `component_b` locals (`D09`) fixes +0x43e and reaches 2 at 1981/1981 B (486/488 insns exact; only
// `dot3f(&impact->normal, &constraint->normal)` i-term at +0x3d5; reversed `dot3f` 4, `rigid_body_mass_get`/`rigid_bodies[]`/
// `for (long i)`/in-place init/split keep/sub helper tie at 2, 2-use constraint normal/position pointers 7-18);
// `B04` + 3 `component_b` locals (`D08`, 14) matches through +0x4ef (only tangent `vector3f_scale` i-term left);
// `basis_dot_xzy` 13-20; `rigid_bodies[]` without the first-body pointer 486; `havok_component_rigid_body_linear_velocity_get`
// 495 (1965 B); no `constraint` pointer 475-476; `if` max 246-250; dead-local phase scan (diagnostic, removed) confirms
// all five offset-0 pairs follow the function's mod-8 symbol-count phase. Body restored at 231.
// Existing typed point advance 485 at 1981 B, with interleaved midpoint stores but a 0x6c
// frame. Scaled separation and shared sum 382, scaled midpoint result 485, standard default
// copies 231, conditional mass ratio 457, shared constraint position sum 237, tangent setter 231,
// staged normal projection 233, reversed admission operands 231. The midpoint setter still
// preserves the 0x70 frame and the position base while grouping all three calculations.
// Sequential midpoint assignments 231 and compound additions 231, both first +0x24f
// at 1989 bytes. A transform-scope position pointer with stores or setter 485 each.
// Common transform for both endpoints or its returned second endpoint 781 each.
// Endpoint and separation names 231, original point snapshot at publication 519.
// M3 lane GA r13 (59 compiled fast trials with 6 matched peers all MATCH; control 231 at 1988/1981 B, +0x248; body unchanged):
// on the zero-new-helper score-2 base (vector3f_add_scaled + vector3d_from_points3d + vector3f_add + vector3f_scale + match-only
// a first-body local/bool keep/reset order/scoped dead vel): existing havok_component_rigid_body_matrix_get x2 reaches 2 (1981/1981 B,
// +0x3d5 dot3f i-term only) with zero extra component_b locals (1-site mat_a/mat_b 7/18; mass method 9; rigid_bodies[] 9/4);
// dot3f arg swap fixes +0x3d5 while flipping .k/.j (4); function_227811 on constraint dot 4/18 (2 on manual normal);
// late/reordered normal/position/for-i/scoped velocity_a/b tie 2; single dead velocity local 164; squared_length_kij 50/28;
// linear_velocity pointer locals 66; manual position.x += 96-98; plain position.n[k] loop + inverse_count (or + midpoint
// component_b, or + position.n[k] *= loop) matches all 5 pairs A-E simultaneously at 8 (1982/1981 B, only +0x67a position.x *
// inv_count left; manual position scale 17). Clean mod-8 phase scan confirms A, B/C, and D/E intervals have empty intersection
// on this helper set.
// M3 lane 7 r230: a byte MATCH (fast, plain and full check), NOT kept: the whole-image check then loses matched
// 0x185be0 (2, +0x21c) and 0x24cf66 (2, +0x3bd), which flip with the whole image. The matching form, on the earlier
// lead of existing helpers: the keep test's dot through a new file-local inline helper taking the impact and the
// constraint (`return dot3f(&impact->normal, &constraint->normal);`), the test held in `bool keep`; unknown44 and
// unknown40 cleared between the normal and the position defaults; the midpoint through vector3f_add_scaled; the normal
// sum written out as now and the position sum through vector3f_add; the average and the tangent's scale through
// vector3f_scale (normalize3d.h included); the relative velocity formed in velocity_a and the tangent and linear-velocity
// differences through vector3d_from_points3d; the two dead point-velocity calls into scoped locals; the first rigid body
// through a pointer local. Dead-local scans and a link-time lab showed the five offset-0 float pairs follow the
// function's symbol count (no count fixes all five) and change with the inlined helpers' shapes; the one-caller helper
// is what moves the keep test's dot i-term alone. Ablations (lab, exact rows against retail): without the helper 2,
// without the bool 12, without the pointer 40, the midpoint as now 11, any one velocity/average block as now 8-15; the
// earlier lead's three one-use component_b locals are not needed (0 with none, or with one or all three). Whole-image
// diagnostics: normalize3d.h's include alone loses 0x185be0 and the accepted 0xc2d00; the midpoint helper alone or the
// position-sum helper alone does the same; every matching variant tried (none, one or three component_b locals, either
// normal-sum spelling, a scale-only header instead of normalize3d.h) loses 0x185be0 and 0x24cf66 and keeps 0xc2d00.
// Body unchanged (231).
// @retail 0x228770
void function_228770(
	long impact_index,
	s_impact *impact)
{
	s_havok_component *component = havok_component_get(impact->component_a);
	long rigid_body_index_a;
	long rigid_body_index_b;
	vector3f normal;
	point3f position;

	impact_rigid_body_indices_get(impact, impact_index, &rigid_body_index_a, &rigid_body_index_b);
	if (impact->unknownd != NONE)
	{
		impact_type_update(impact_index, rigid_body_index_a, rigid_body_index_b, impact);
		function_2294a0(impact_index, rigid_body_index_a, rigid_body_index_b, impact);
		return;
	}

	{
		transform4x3f matrix;

		component->rigid_body_matrix_get(rigid_body_index_a, &matrix);
		function_2281a1(&matrix, &impact->local_position_a, &impact->position);
		if (impact->component_b != NONE)
		{
			point3f position_b;
			vector3f delta;

			havok_component_get(impact->component_b)->rigid_body_matrix_get(rigid_body_index_b, &matrix);
			function_2281a1(&matrix, &impact->local_position_b, &position_b);
			vector3d_from_points3d(&impact->position, &position_b, &delta);
			vector3f_add_scaled((vector3f const *)&impact->position, &delta, 0.5f, (vector3f *)&impact->position);
		}
	}
	normal = *g_4687a4;
	impact->unknown44 = 0.0f;
	impact->unknown40 = 0.0f;
	position = *g_468788;
	if (impact->shape.type == NONE)
	{
		real mass_ratio = 1.0f;
		long i;

		if (impact->component_b != NONE && impact->reference_count != 0)
		{
			s_havok_component *component_b = havok_component_get(impact->component_b);
			long mass_rigid_body_index_a;
			long mass_rigid_body_index_b;
			real mass_a;
			real mass_b;

			impact_rigid_body_indices_get(impact, impact_index, &mass_rigid_body_index_a, &mass_rigid_body_index_b);
			mass_a = havok_component_rigid_body_mass_get(mass_rigid_body_index_a, component);
			mass_b = havok_component_rigid_body_mass_get(mass_rigid_body_index_b, component_b);
			if (mass_a > mass_b)
			{
				mass_ratio = mass_a / mass_b;
			}
		}
		for (i = 0; i < component->unknown88.size; i++)
		{
			s_havok_component_element48 *constraint = &component->unknown88.data[i];

			if (constraint->impact_index == impact_index)
			{
				vector3f delta;
				real distance_squared;

				vector3d_from_points3d(&impact->position, &constraint->position, &delta);
				distance_squared = delta.i * delta.i;
				distance_squared += delta.k * delta.k;
				distance_squared += delta.j * delta.j;
				bool keep = distance_squared < 0.25f ||
					(distance_squared < 16.0f && impact_constraint_alignment(impact, constraint) > g_55c2d0);
				if (keep)
				{
					impact->unknown40 = MAX(constraint->impulse * mass_ratio, impact->unknown40);
					normal.i = constraint->normal.i + normal.i;
					normal.j = constraint->normal.j + normal.j;
					normal.k = constraint->normal.k + normal.k;
					vector3f_add((vector3f const *)&position, (vector3f const *)&constraint->position, (vector3f *)&position);
				}
				else
				{
					impact_release(impact_index, impact);
					constraint->impact_index = NONE;
				}
			}
		}
		if (function_146650() - component->unknown10 < game_seconds_to_ticks_round(0.35f))
		{
			impact->unknown40 += component->unknown14;
		}
	}
	if (impact->reference_count != 0)
	{
		vector3f velocity;
		real speed_squared;

		impact->normal = normal;
		function_1201a0(&impact->normal, g_4687b0);
		{
			vector3f point_vel_a;
			havok_component_rigid_body_point_velocity_get(&point_vel_a, rigid_body_index_a, component, &impact->position);
		}
		if (impact->component_b != NONE)
		{
			vector3f point_vel_b;
			havok_component_rigid_body_point_velocity_get(&point_vel_b, rigid_body_index_b, havok_component_get(impact->component_b), &impact->position);
		}
		if (impact->shape.type == NONE)
		{
			vector3f velocity_a;
			vector3f velocity_b;

			havok_component_rigid_body_point_velocity_get(&velocity_a, rigid_body_index_a, component, &impact->position);
			if (impact->component_b != NONE)
			{
				havok_component_rigid_body_point_velocity_get(&velocity_b, rigid_body_index_b, havok_component_get(impact->component_b), &impact->position);
				vector3d_from_points3d((point3f const *)&velocity_b, (point3f const *)&velocity_a, &velocity_a);
			}
			real dot;
			vector3f scaled_normal;
			dot = dot3f(&impact->normal, &velocity_a);
			vector3f_scale(&impact->normal, dot, &scaled_normal);
			vector3d_from_points3d((point3f const *)&scaled_normal, (point3f const *)&velocity_a, &impact->unknown50);
			impact->unknown44 = function_30bf0(&impact->unknown50);
			if (impact->unknown44 == 0.0f)
			{
				impact->unknown50 = *g_4687b0;
			}
		}
		vector3f_scale((vector3f const *)&position, 1.0f / impact->reference_count, (vector3f *)&position);
		impact->position = position;
		impact_local_positions_update(impact, rigid_body_index_a, rigid_body_index_b);
		s_havok_component_rigid_body const *primary_body = &component->rigid_bodies.data[rigid_body_index_a];
		velocity = primary_body->linear_velocity;
		if (impact->component_b != NONE)
		{
			s_havok_component_rigid_body const *rigid_body_b = &havok_component_get(impact->component_b)->rigid_bodies.data[rigid_body_index_b];
			vector3d_from_points3d((point3f const *)&rigid_body_b->linear_velocity, (point3f const *)&velocity, &velocity);
		}
		speed_squared = velocity.i * velocity.i;
		speed_squared += velocity.k * velocity.k;
		speed_squared += velocity.j * velocity.j;
		if (impact->unknown90 >= 3)
		{
			impact->unknown8c = 0.0f;
			impact->unknown90 = 0;
		}
		if (speed_squared > impact->unknown8c)
		{
			impact->unknown8c = speed_squared;
			impact->unknown90 = 0;
		}
		impact->unknown90++;
		impact_type_update(impact_index, rigid_body_index_a, rigid_body_index_b, impact);
		function_2294a0(impact_index, rigid_body_index_a, rigid_body_index_b, impact);
	}
}

// @retail 0x226a60
void function_226a60(
	long component_index)
{
	s_havok_component *component = havok_component_get(component_index);

	if (TEST_FIELD_BIT(component->flag11) && havok_component_any_rigid_body_active(component))
	{
		byte *definition = impact_tag_get(impact_object_header_get(component->object_index)->object->definition_index);
		byte *model = impact_tag_get(*(long *)(definition + 0x38));
		byte *physics_model = impact_tag_get(*(long *)(model + 0x24));
		long i;

		for (i = 0; i < component->unknown7c.size; i++)
		{
			if (component->unknown7c.data[i].impact_index == NONE)
			{
				s_havok_component_element0c *contact = &component->unknown7c.data[i];
				s_physics_model_shape_key shape;
				long element_size;
				s_impact_tag_block *block;
				byte *element = NULL;
				short material_index;

				shape = physics_model_shape_key_make(contact->unknown00, contact->unknown02);
				block = physics_model_shape_block_get(physics_model, &shape, &element_size);
				if (shape.index < block->count)
				{
					element = block->address + shape.index * element_size;
				}
				material_index = *(short *)(element + 0x70);
				if (material_index != NONE)
				{
					long local_2;
					s_physics_model_material *material = &(*(s_physics_model_material **)(physics_model + 0x34))[material_index];
					local_2 = material->shape_count;
					long j;

					for (j = 0; j < local_2; j++)
					{
						s_physics_model_material_shape *material_shape = &material->shapes[j];

						if (material_shape->type == shape.type && material_shape->index == shape.index)
						{
							if (material_shape->flags & 2)
							{
								goto next;
							}
							break;
						}
					}
					{
						s_impact_data data;
						transform4x3f matrix;
						long rigid_body_index_a;
						long rigid_body_index_b;
						long impact_index;

						havok_component_contact_properties_get(component, i, &rigid_body_index_a, &rigid_body_index_b);
						component->rigid_body_matrix_get(rigid_body_index_a, &matrix);
						impact_data_set(&data, false, component_index, rigid_body_index_a, *(c_type_47f957 const *)&material->material_a,
							rigid_body_index_b != NONE ? component_index : NONE, rigid_body_index_b, *(c_type_47f957 const *)&material->material_b,
							&matrix.position, &matrix.forward, NONE, &shape);
						impact_index = havok_component_impact_find(component, (s_havok_impact_contact const *)&data, false);
						if (impact_index == NONE)
						{
							if (havok_component_impact_make_room(impact_index, component, impact_distance_squared_to_nearest_player(&data.position, 1) * 1.1f))
							{
								impact_index = impact_new(&data, 1);
								havok_component_impact_add(component, impact_index);
							}
						}
						if (impact_index != NONE)
						{
							s_impact *impact = impact_get(impact_index);

							component->unknown7c.data[i].impact_index = impact_index;
							impact->reference_count++;
						}
					}
				}
			}
		next:;
		}
	}
}

/* an iteration over the impacts that keeps the current impact */
struct s_impact_iterator
{
	s_impact *impact;
	s_record_pool_iterator iterator;
};

/* the havok component the constraint update reached (g_5021bc) */
struct s_impact_component_iterator
{
	s_havok_component *component;
	s_record_pool_iterator iterator;
};

s_impact_component_iterator g_5021bc;

// score 162 (was 162): register roles. Retail keeps the component in EBP (copied to ESI for 0x1d1c10's argument) and
// component_b in ESI; the allocator ranks the component (the iterator's datum) at 208 against 180 for component_b, so
// the component takes ESI and component_b EBP; the outer loop's pool pointer is in ESI/EDI where retail has EDX. Two
// spots also differ in form: retail tests the impact count as `movsx eax, word; cmp eax, 0xf` and forms the impact's
// address before the constraint store. M3 lane 1 r171: the iterator as the real s_data_datum_iterator through the
// existing data_datum_iterator_next_inlined 162 (same code; not kept: 0x1c2690's file declares the record too); the count test as matched 0x226f80's
// `(component->unknown20 == NONE ? 0 : impact_array_get(component->unknown20)->count) < 15` 162 (retail's movsx form;
// lead); the reference count bumped before the store 164 (673 B); that count form with matched 0x226a60's
// `s_impact *impact = impact_get(impact_index);` ahead of the store 164 (both spots then retail's code; one-use pointer,
// match-only; lead: a forced ranking of component_b above the component gives 69 on it, and of impact_index above the
// constraint 42, both register permutations of the same allocation); the pointer form alone 164; component_b set by
// an if/else on that lead 164.
// M3 lane 11 r172 (reduced image with 0x226a60 and 0x226f80, control 162): the allocator ranks the component 208 to
// 210 over component_b 180 (component_b loses 36 for living across the first find's 9-candidate block), so the
// component takes ESI and needs no copy for 0x1d1c10, where retail keeps it in EBP. The matched twin 0x226a60's loop
// form (the element tested by index, its pointer formed inside the test, the impact pointer ahead of the store indexed
// by i) 199 (677 B), without the indexed store 194, either with the count ternary 201/194; the impact pointer alone
// 164, with the count ternary 164; the count ternary alone 162 (retail's movsx test); the constraint loop as a
// file-local forced-inline helper taking the component 162 (same code; the parameter does not split the component's
// candidate), with the count ternary 162, with that and the impact pointer 164. A forced-ranking search on this body
// (50 decisions, many timing out) finds nothing under 151.
// M3 lane 14 r162 (fast with 0x226a60 and 0x226f80, MATCH). Ledger: the component (the inlined iterator's result) sums
// 324 over eleven blocks less 114 live-but-unused = 210; component_b sums 216 (160 of it in its lookup block: cost 8 x
// weight 4 x five candidates) less 36 across the first find's nine-candidate block = 180. One more candidate in the
// lookup block (n 6) would give it 212 and retail's ESI/EBP pair. Tried (all the same code unless given): the iterator's
// result stored straight into the global's component field, tested there and then read into the local 162, with the
// count ternary 162; component_b started NULL and set by an if 168 (674 B); component_b's index named for the test, the
// lookup and the data's second index 162; the data and impact index declared ahead of component_b 162.
// M3 lane GA r29 (21 compiled fast trials with 9 matched peers MATCH; control 162 at 672/672 B, +0x1c; body unchanged):
// on c4 (`movsx` count + impact pointer, 164): `== NONE` 164, `continue` on component_b hit 164, nested `if`s 164,
// `while` outer loop 164, `for (long count = 0; count <= 0x20; count++)` 211 (687 B), `g_5021bc.component` in outer
// test with inner `component` 172 (687 B), `component` after active test 172 (687 B), `g_5021bc.component` everywhere
// 200 (681 B), `havok_component_try_and_get` helper 166, `component_b` after `impact_data_set` 193 (puts component in
// EBP as retail but moves lookup below data set), `component_b` inside `if (impact_index == NONE)` 193, inline count +
// iterator-next helpers 164, `continue` on existing impact 164, nested active/count `if`s 164, `constraints` pointer
// 164, `impact_index = constraint->impact_index` 164; `component_index` local (`datum_index`) 161 on c4 / 151 on base
// (recovers outer-loop pool in EDX, but grows frame 0x4c -> 0x50 and keeps component in ESI; not kept), `component_a`
// inside inner `if` 114 (frame 0x50, 675 B, component still ESI; not kept), `rigid_body_index_a` local 177 (frame 0x50,
// 680 B).
// M3 lane 7 r238 (fast with 0x226a60 and 0x226f80 MATCH; the ledger as round 162's: component_b 180 = lookup block
// 160 (cost 8 x w4 x n5) + 56 less 36 across the first find; the component 210): the active test's argument read
// from the global's component field 162 (forwarded, same code); the count test through a file-local copy of 0x1d5460's
// impact-count helper 162 (retail's movsx form, as the ternary); the component declared ahead of the loop 162; the
// constraint index declared in the `for` 162; the impact index declared at the first find 162.
// M3 lane GB r36 (14 fast trials with 0x226a60, 0x226f80, 0x2264a0, 0x2276d0, 0x22a560 MATCH; control 162 at 672/672 B,
// +0x1c, fr=0x4c, al=104, mk=12; body unchanged): *(c_type_47f957 const *)& material deref 162 (on c4 164, mk=5); direct
// impact_components_valid(datum_index, component_b) 163 (on c4 165, al=83, mk=5, 198/198 insns; loads global/constraint
// instead of stack, proving retail reads data.component_a/b); data.unknown08 in make_room 162; reset datum_index first
// 162; reset component = NULL 180 (688 B); == NONE ternary 163; c4 + data first + material deref 164; out-of-line
// record_pool_iterator_step 298 (564 B); 2-use inner component_index 151 (fr=0x50, 675 B, component still ESI; not kept);
// data at for scope 182 (681 B); while (count <= 0x20) 162; constraint_count local 194.
// M3 lane 11 r180 (fast screen with 0x226a60, 0x226f80, 0x2264a0, 0x2276d0 and 0x22a560 MATCH; control 162; the
// count ternary with the impact pointer re-measured 164). Colouring order on that 164 form: constraint 584 (EDI,
// 432 of it from its six reads in the impact-data block, cost 2 x weight 4 x nine candidates each), impact index 328
// (EBX), the component 208 (ESI, it prefers ESI as 0x1d1c10's argument register), component_b 180 (EBP). Retail's
// four registers (constraint EDI, impact index EBX, component_b ESI, component EBP) are this order with only the
// last two exchanged, so the inner loop needs component_b above the component and nothing else.
// A forced-ranking search over 16 priority decisions: the impact index ranked above the constraint puts the component in EBP but
// rotates the other three (42 left, a permutation that is not retail's); the remaining decisions change nothing. The
// outer walk differs separately: retail holds the pool in EDX, the high-water count in EDI and the bitmap in ESI,
// where the bitmap pointer (32) is coloured here before the pool (26) and takes EDX. Forms: the impact test and the
// creation tests as one condition 162; the second find's result named, with the component_b test in a ternary 162,
// on the 164 form 164; the make-room's rigid body read from the impact data 162; the second find compared with NONE
// 162 (all the same code or register-neutral).
// Roasted-Codes (claimed and returned 2026-11-28; control 162 at 672 B, first difference +28, frame 0x4c): the
// impact data and the output index grouped in a record local to the body 163 (685 B, first difference +2, frame
// 0x50); the second component and the impact data grouped in a request record, the component lookup stored into it,
// 208 (687 B, first difference +2, frame 0x50).
// M3 lane 12 r203 (H2M_FAST with 0x226a60 and 0x226f80 MATCH, control 162; aligned 57, 12 with registers masked).
// Ledger of the outer walk: the bitmap pointer 32 (its scan-body block counts four candidates, two of them the
// constants 1 and 0x1f), the pool 26, the high-water count 20; a forced-ranking search with the pool above the bitmap
// gives retail's outer registers (153, first difference +0x85), and the component ranked below the second component
// gives 150. The pool needs one more candidate in the found arm (where the datum index is formed), which a datum-index
// local gives only by taking a stack cell (151 at frame 0x50, as round GA r29). Forms: the walk through data_iterator.h's
// datum iterator (the do/while scan), the component read back from the global after the test 162 (same code); the
// count ternary 162 (traced: the component 208 against 180, unchanged order); that walk with the count ternary and the
// sibling 0x2264a0's impact pointer ahead of the store 164 (198/198 instructions, register-only: aligned 41, 5 with
// registers masked, all from the rotations). Lead: on that 164 form the component ranked 208 -> 179 alone gives 18,
// with the bitmap pointer 32 -> 25 as well 9 (two forced decisions); the 9 left are the second component's index in
// ECX where retail has EDX (a third decision). No source form found for any of the three.
// M3 lane 5 r267 (fast screen with 0x226a60 and 0x226f80 MATCH each run; control 162, the count ternary with the impact
// pointer re-measured 164). Ledger arithmetic on that 164 form: component_b 180 = 216 less 36 for living unread
// across the data-set and first-find block (nine candidates), the component 210, the second component's index 152
// against 144 for each of the two material words of that block. One read of component_b in that block (ten
// candidates) would give component_b 296 over the component's 218 and tie the index with the material words at 160
// (the later-created words then colour first and the index takes EDX): two of the three decisions from one count;
// no natural read found. Forms: the data's second index as `component_b ? constraint->component_b : NONE` 181
// (686 B, an extra test); the matched sibling 0x277b80's spellings on the 164 form: `== NONE ? NULL : lookup` 165,
// that with the second find compared with NONE 165, that with the distance named and the make-room test nested
// 165, the nested named-distance form alone 164, with `== impact_index` 165; the reversed lookup with the nested
// form on this body 163. Diagnostic (four files, restored at once): an unread fourth parameter on 0x1d5460 handed
// the other component at every call 162, on the 164 form 164 (the same code: the argument is dropped before
// colouring, and 0x1d5460, 0x226a60, 0x277b80 and 0x2078f0 keep their match).
// M3 lane GB r47 (24 fast trials with 8 matched peers MATCH; control 162 at 672/672 B, +0x1c; body unchanged): on the
// 164 form (`movsx` count ternary + impact pointer ahead of store, 198/198 insns, al=41, mk=5): `while (next)` +
// `++count > 0x20` break 164, `count++ >= 0x20` 157 (673 B), `do/while(true)` break 164, `for (; count <= 0x20; count++)`
// 164; `data_find_index` outer walk 164; 3 nested creation ifs 164; `other_has` bool flag 169 (676 B); byte-arith
// `component_b` 164, `(word)` mask 168, explicit `(idx*5)<<5` 164; `1.1f * distance` 164; `impact_count` local 164;
// `c_type_47f957` material locals 164; hand-expanded `impact_data_set` diag 182; `s_havok_array48 *constraints` 164;
// `g_5021bc.component` in loop 174 (693 B); `components = g_51e9b8` top local 183; `g_5021bc.iterator.data->data` in
// `component_b` 165 (al=33, mk=3: fixes `component_b` index EDX / `material_a` CX); `datum_get_absolute_inlined` /
// `datum_get_inlined` 197/201. Structural confirmation: `* g_51e9b8->size` in `component_b`'s lookup (reads `g_51e9b8`
// twice, adding the 6th candidate in that block) drops `al 41 -> 16` (`138`, 672 B, all 104 inner/tail insns verbatim:
// `component` EBP, `component_b` ESI, `component_b` index EDX, `material_a` CX, `high_water` EDI; NOT kept: runtime
// `imul [eax+0x24]` instead of retail's `*160` shift; same 138 with `1u` shift or direct `iterator.data` outer walk).
// M3 lane 1 r191 (fast screen with 0x226a60 and 0x226f80 MATCH each run; control 162). Ledger on main: the component
// 210 (the impact-data block's nine candidates give it 72; the second component's lookup block takes 20 for its living
// there unread), the second component 180 (160 of it in that lookup block at five candidates). The two-use component
// index local (impact data and 0x226a60's argument) re-measured 151 (frame 0x50; the outer walk's three registers
// become retail's, the datum index store moves to the join and spills; the component then ranks 254 against 176),
// declared with its initialiser ahead of the break 151; not kept: retail reads the global at both uses and has no stack
// cell for it. On it: the count ternary 157, the ternary with the impact pointer 161, the impact pointer alone 155.
// That local as a `long const &` to the iterator field 162 (same code as main). Body unchanged.
// M3 lane 8 r263 (fast screen with 0x226a60 and 0x226f80, MATCH each run; control 162). Ledger re-read on main: the
// component 210 (72 in the iterator block, 72 in the impact-data block at nine candidates, less 114 live but unread),
// the second component 180 (160 in its lookup block, less 36 across the first find). Forms, all the same code: a
// redundant `0 < size` guard around the constraint loop 162; the second component named and read through a
// `s_havok_component *const &` 162; the iterator's result named and the component read through a
// `s_havok_component *const &` 162; the impact index initialised to NONE at its declaration 162; the constraint index
// declared at function scope beside the count 162. Body unchanged.
// M3 lane 14 r186 (fast screen with 0x226a60 and 0x226f80, MATCH each run; control 162). Ledger on main: the component
// 210 (72 of it in the data-set and first-find block, nine candidates), the second component 180. Forms: the second
// component's lookup through the pool data bound to a `s_havok_component *const &` (0xb9b90's form) 162 (the data load
// hoists above the NONE test and adds no candidate to the lookup block); its index bound by `long const &` for the test,
// the lookup and the data's second index 162; the constraint as a reference to the element 162 (same code each).
// Lead (a global read at one use while the local serves the rest, match-only): the first find handed the global's
// component field 151 (676 B): the component then takes EBP and the second component ESI as in retail; with the count
// ternary and the impact pointer ahead of the store 42 (675 B). Left on that 42: the outer walk's pool in ESI where
// retail has EDX, the second component's index in ECX where retail has EDX, and the extra global load itself (retail
// hands the first find the component's register). Body unchanged.
// M3 lane 1 r197 (fast screen with 0x226a60 and 0x226f80 MATCH each run; control 162, aligned 57, 12 with registers
// masked). Ledger on main re-read: the component 210 (72 in the data-set block at nine candidates), the second
// component 180 (160 in its lookup block at five, less 36 across the data-set block); the impact index now ranks 424.
// Forms: the constraint loop reading the component
// through a `s_havok_component *const &` bound inside the active test 162 (folded back, same code), with the count
// ternary and the impact pointer 164; the impact index declared ahead of the second component 162; the constraint
// loop as a plain file-local function taking the component 613 (253 B: LTCG keeps it out of line); the impact data
// declared at the top of the constraint loop body 200 (682 B), with the count ternary and the impact pointer 182
// (681 B). Body unchanged.
// M3 lane GA r61 (26 fast trials across 2 batches with 10 matched peers MATCH; control 162 at 672/672 B, +0x1c, fr=0x4c):
// on the 164 form (`movsx` count ternary + `s_impact *impact`, al=41, mk=5), reading `long salt = *(short *)result;`
// BEFORE `iterator->index = index;` in the inlined iterator's found arm raises `pool` above `bitmap` without spilling
// (`fr=0x4c`, 672/672 B, 158 at +0x74, al=38, mk=8; on main 159 at +0x74, 673 B; matching all 39 outer-walk insns
// `0x226ce0..0x226d51` verbatim, with `movsx` folded ahead of `add` in the found arm); keeping `iterator->index = index;`
// first with `salt`/`size`/`base`/`datum_index` locals stays 164 (+0x1c); `data_datum_index(data, index)` in found arm
// 170 (681 B, +0x74); direct `g_5021bc.iterator.data` walk 164; `1u << (index & 0x1f)` 299 (563 B); `component_b`
// scoped pool/idx/base locals 164, `comp_try_get(g_51e9b8, idx)` 165, byte-sizeof arith 164; wrapped `impact_data_set`
// 288 (575 B); `g_5021bc.component` at outer checks / size / make_room+add 183/175/84 (681-694 B; make_room+add drops
// component below component_b into EBP/ESI, al=24, mk=5); combined creation `if` on 164 164; `component_iterator_next`
// helper 164; `salt`-before-`index` combined with `g_5021bc.component` at first find 144 (676 B, +0x74, al=21, mk=9),
// with `g_5021bc.iterator.data->data` 159 (+0x74, al=30, mk=6), with both 144, with `while` or `data + i` 158 each.
// Body unchanged.
// M3 lane 1 r202 (fast with 0x226a60 and 0x226f80 MATCH each run; control 162, aligned 50, masked 9). Forms: the
// outer walk as a for loop counting to 0x20 211 (688 B); the second find compared with NONE in place of the index
// 162 (same code); component_b's ternary inverted 163; the component's datum index named once per pass for the data
// set and the closing call 151 positional only (aligned 50 -> 76, masked 9 -> 20: retail reads the global again at
// the closing call); the reference count pre-incremented, `+= 1`, and an already-linked constraint skipped by
// `continue`, 162 each (same code). Body unchanged.
// M3 lane 4 r303 (H2M_FAST with 0x226a60 and 0x226f80 MATCH each run; control 162, aligned 50, masked 11). An empty
// `do {} while (false);` statement (a compiled-out check) to add a block where the component is live: at the top of
// the unlinked-constraint arm 162, after the second component's lookup 162, after the impact data set 162, after the
// iterator's NULL test 162 (same code each: a marker in straight-line code merges into its block); after the
// constraint loop 186 (674 B). Body unchanged.
// M3 lane 3 r351 (H2M_FAST with 0x226a60 and 0x226f80 MATCH each run; control 162; the count ternary with the impact
// pointer ahead of the store re-measured 164, aligned 40, 4 with registers masked). Reading: the second component's
// lookup block counts five candidates (its index, the masked index, the constant 0xffff, the second component and the
// pool value carried through the constraint loop from its head). A statement written in both arms of the lookup counts
// in each arm when registers are assigned and is merged into the join afterwards, leaving the same code. Diagnostics
// on the 164 form (a statement duplicated in both arms, steering; none kept): the lookup as an if/else whose arms each
// also read the constraint's first material word into a local handed to the data set 20 (672 B, 198/198 instructions,
// aligned 20, 4 masked: the component in EBP with retail's `mov esi, ebp`, the second component in ESI; the lookup
// block then counts seven and the second component ranks 260 over the component's 192); the second material word read
// that way 18 (aligned 18, 2 masked); the second rigid body index read that way 52; the component's datum index read
// that way 38 (the load is hoisted above the test); the data's second index set in both arms (NONE in the else arm)
// 149 (675 B). Left on the 18: the outer walk's pool in ESI where retail has EDX (seven instructions), the second
// component's index in ECX where retail has EDX, and the first material word in DX where retail has CX with the index
// store one row later. The outer walk on the 20 form: the iterator step with the current datum stored in each arm
// (0 in the not-found arm) and the result read back 186 (674 B: the not-found arm goes straight to the exit and the
// join test is gone); the salt read ahead of the index store (round GA r61's form) 139 (673 B, aligned 21, 9 masked:
// the walk's registers are retail's, the found arm folds the salt read and the loop's alignment row is lost).
// Body unchanged.
// M3 lane 8 r274 (reduced-image screens with 0x226a60 and 0x226f80 MATCH each run; control 162, aligned 50, 13 with
// registers masked; body unchanged). Ledger on this body, block by block: the second component 180 = +160 in its
// lookup arm (five candidates at loop weight 4), +16 in the NULL arm, +16 at its NULL test, +24 at the second find,
// less 36 for crossing the impact-data block (nine candidates) unread; the component 210 = +324 over eleven blocks
// (+72 where the iterator forms it, +72 in the impact-data block, where it is the first find's argument) less 114
// over the eleven blocks it crosses unread (-20 in the lookup arm). Ties go to the second component (created later),
// so it needs +30: a sixth candidate in the lookup arm gives +32 and -4 to the component; two more in the NULL arm
// give +32; three fewer in the impact-data block give +12 and -24. Forms, 162 each (the same code): the component
// declared at function scope; the constraint index declared in the for statement; the impact index declared at the
// first find; the impact data and the impact index declared ahead of the second component. The count test as matched
// 0x226f80's ternary re-measured 162 (aligned 48, 11 masked: retail's movsx form, no positional gain).
// M3 lane GC r3 (36 fast trials across 3 batches with 0x226a60, 0x226f80, 0x2268e0, 0x2264a0, 0x1d5460, 0x1d5500,
// 0x205680, 0x2276d0 and 0x22a560 all MATCH; control 162 at 672/672 B, +0x1c, 196/198 insns, fr=0x4c, al=50, mk=11;
// body unchanged): stepping `g_5021bc` with existing `data_datum_iterator_set_current` (storing `g_5021bc.component` in
// the found arm instead of a local across the not-found arm) flips `component` into EBP and `component_b` into ESI
// without any duplicated statement or diagnostic: on c4 (`movsx` count ternary + `s_impact *impact`, 198/198 insns)
// direct or helper `set_current` 186 (674 B, al=40, mk=27, inner loop/tail 92 insns verbatim except `component_b` index
// ECX/material_a DX, `ret` moved inline after not-found arm; with `data_find_index` 186; `if (index == NONE)` break 186;
// no-break `while (g_5021bc.component && count <= 0x20)` 206 at 689 B, + `g_5021bc.iterator.data->data` 206 at al=39
// fixing `component_b` index EDX; clean without `s_impact *impact` 187 / 206); adding `s_havok_component *component =
// NULL;` before `if (index != NONE)` with `component = g_5021bc.component; ... if (!component) break;` flips BOTH outer
// `pool` into EDX AND inner `component`/`component_b` into EBP/ESI simultaneously at 185 (674 B, al=33, mk=27; same 185
// with `while (count <= 0x20)`, on HEAD 185 at al=44, on clean `movsx` 185 at al=43; + `g_5021bc.iterator.data->data`
// 185 reverts `component` to ESI); storing `g_5021bc.component = component;` at the join restores `ret` to the end with
// `component` in EBP (`218`, 692-693 B, double store); direct `set_current` on HEAD inner body scores 134 (672 B,
// 204/198 insns with 6 int3 pads, al=58, mk=39; + `iterator.data->data` 130, al=50, mk=36; NOT kept: hand-expands
// `data_iterator_next_inlined`, moves `ret` into the middle, and worsens masked diffs 11 -> 39/36); `salt`-before-index
// + no-break 121 / + `iterator.data->data` 116 (674-675 B, `component` ESI, `mk=26-30`). Other trials on c4 (all
// `component` ESI): `while (data_datum_iterator_next_inlined)` 164 (al=39, mk=5); `for (count = 0; ; count++)` break
// 203; `component_b = NULL; if (...)` 166 / + local `pool` 166; `data + i` 164; material derefs + named `distance*1.1f`
// 164; `(dword)` mask 164; `component_b_index` local 164; sibling idioms (`*(c_type_47f957 const *)&`, `== NONE`,
// `data.unknown08`) 164; init `pool` local / init helper 164 each.
// M3 lane GD r6 (39 fast trials across 4 batches with 11 matched peers MATCH; control 162 at 672/672 B, +0x1c; body
// unchanged): storing `g_5021bc.component = found/NULL` LAST in both arms of the stepped iterator and reading
// `component = g_5021bc.component; if (!component) break;` (either direct or via a pointer-returning iterator helper
// with `data_next_absolute_index_inlined` or `data_find_index`) tail-merges the store into the join while splitting
// `found` from `component`, simultaneously solving outer `pool` EDX / `high_water` EDI / `bitmap` ESI (all 42 outer
// insns verbatim) and inner `component` EBP / `component_b` ESI (all 96 tail insns verbatim) at 45 (exact 672/672 B,
// 198/198 insns, +0x6a, al=18, mk=4; on pure HEAD inner 82 at 672 B, +0x86; on movsx inner 79 at 673 B; with
// `iterator.data->data` diagnostic 36 at al=9, mk=2; held as a patch: hand-expands the iterator / one-caller helper
// and `s_impact *impact` pointer). Left on 45: one `mov ebp, ecx` copy at the join (`found` ECX vs `component` EBP)
// and `component_b` index ECX / `material_a` DX. Other trials on c4 (164): `bit_vector_test` / `while`-scan 299
// (563 B); reset `data` last 166; `for (count <= 0x20 && ...)` 164; `data` at function scope 137 (687 B, early
// default ctor); pre-loop `constraint` + `while`, outer `component_b` decl, nested `component_b` `continue` 164 each;
// store-first both arms 143 (678 B, al=23, mk=7; + `salt` first 66 at +0x74; + `iterator.data->data` 138 at al=14;
// clean inner 125); `bool`-returning / direct-global-test / two-return store-last 120 (ret mid-function); on 45:
// `if/else`, `component_b_index`, material deref, reversed add 45 each; inverted ternary 54; `salt` first 63.
// M3 lane 12 r232 (fast with 0x226a60, 0x226f80, 0x2264a0, 0x2276d0 and 0x22a560, MATCH each run; control 162 at
// 672 B, +0x1c). Round 186's 42 lead (the first find handed the global's component field, the count ternary, the
// impact pointer ahead of the store) re-measured 42 (675 B: left the outer walk's pool in ESI and bitmap in EDX, the
// second component's index in ECX and the first material word in DX, and the extra global load). On it: the second
// component looked up through the iterator's pool 42; its index named for the test, the lookup and the data 42; the
// component set by a chained assignment with the global 42; the make-room call handed the global's component 91
// (681 B); the impact add handed it 51 (678 B). Body unchanged.
// M3 lane 15 r196 (fast screen with 0x226a60 and 0x226f80 MATCH each run; control 162). Ledger re-read on main: the
// component 210 (found arm +72 at three candidates, the impact-data block +72 at nine), the second component 180 (its
// lookup arm +160 at five, less 36 across the impact-data block). Forms: the reference count bumped through the stored
// field read back (`impact_get(constraint->impact_index)`) 162 (forwarded, same code); the loop test as `++count <=
// 0x20` 162; the data's contact view named once for both finds 162 (same code each); the count's impact-list index
// named for its two uses 162. Diagnostic (a steering form, restored): the constraint loop wrapped in a once-through
// `do ... while (false)` 273 (748 B, the component still in ESI), so the inner loop's depth is not the lever.
// M3 lane 11 r212 (H2M_FAST with 0x226a60 and 0x226f80 MATCH each run; control 162, aligned 57, 12 masked). Retail's
// outer walk has the shape of data_iterator.h's datum iterator (the bounded do/while scan, the datum stored once at the
// join). Forms: the walk through that iterator with the component read back from it 162 (same code); the second
// component set by an if/else with no initialiser 162; constraints that already have an impact skipped by `continue`
// 162; the datum iterator with the count test as 0x226f80's ternary 162 (aligned 54, masked 9). Body unchanged.
// M3 lane 4 r313 (fast screen with 0x226a60, 0x226f80, 0x2264a0, 0x2276d0 and 0x22a560, MATCH each run; control 162 at
// 672 B, +0x1c). Lead 9, held as a patch (match-only: a new one-caller helper and a one-use pointer): a file-local
// `__forceinline` iterator in 0x14b560's player-iterator shape (the datum's address in its own local, the result
// assigned last in each arm, stored to the global's component field at the join, `return component != NULL`), with
// the count as 0x226f80's ternary and 0x226a60's `s_impact *impact` ahead of the store: 672/672 B, 198/198
// instructions, first difference +0xfa; only the second component's index is in ECX where retail has EDX (so the
// first material word takes DX for CX). That iterator alone 143 (673 B). Ledger on 9: the index (a temp) ranks 152
// (test block +48 at three candidates, lookup +40 at five, impact-data block +72 at nine, less 8 across the NULL
// arm) above the two material words at 144 each (impact-data block only; ties 149/148 against the index's 100). A
// forced-ranking search that puts the index at 143 gives a byte match as the search's best (151 alone, or one
// material word at 153 alone, does not), so one candidate fewer in the test block or the lookup, or one more
// referenced in the impact-data block, should match. On 9, same code each: the contact position named, the outer
// datum index named, both material words named, the material words through 0x226a60's dereferenced casts, the
// second component's lookup as an if/else; the second component set to NULL first and looked up under the test 133.
// Other trials: GD r6's stepped iterator with the count ternary and the impact pointer re-measured 45; with one
// `component` local read back from the global 45; the datum written to the global field and read back 162; 0x6b380's
// body as a file-local `bool` iterator 162 (164 with the count ternary and the impact pointer). Body unchanged.
// M3 lane 15 r200 (H2M_FAST): a byte match exists and is held (copied arms): lane 4 r313's 9 form (the file-local
// component iterator step, 0x226f80's count ternary, 0x226a60's impact pointer) plus the two material words as
// c_type_47f957 locals assigned b, then a, in both arms of the second component's lookup written as an if/else. All
// three parts are needed (40 / 142 / 9 without each); the words assigned a, then b, in each arm 25; the words named
// once ahead of the data set 9 (the second component's index takes ECX where retail has EDX). Body unchanged.
// M3 lane 15 r201 (H2M_FAST with 0x226a60 and 0x226f80, MATCH each run; lane 4 r313's 9 form re-measured 9). Ledger
// on 9: the second component's index ranks 152 (its test block +48 at three candidates, the lookup arm +40 at five, the
// NULL arm -8, the impact-data block +72 at nine) above each material word at 144 (impact-data block only); one
// candidate fewer in the test block, two more in the NULL arm, or one more in the impact-data block would tie them,
// and ties go to the words. Forms on 9 (no copied arms): the index named at the top of the constraint body, ahead of
// the impact-index test, for the test, the lookup and the data 12 (the load moves ahead of the branch, the index still
// ECX: the test-block count moves with it); make-room handed the data's rigid-body index (0x277b80's form) 10; the
// second find compared with NONE 9; the first rigid-body index as a two-use local 167 (686 B); both material words
// as named c_type_47f957 locals after the second component 9 (same code). Body unchanged.
// M3 lane GC r19 (19 compiled untried fast trials across 2 batches with all 10 matched peers MATCH unless noted;
// control 162 at 672/672 B, +0x1c; body and header unchanged): modifying shared `data_datum_iterator_next_inlined`
// (data_iterator.h) to assign `datum = found` last in the found arm reproduces lane 4 r313's `9` (`672/672 B, 198/198
// insns, +0xfa, al=8, mk=1`) with count ternary + `s_impact *impact` and scores `49` (`-113`, `673 B, al=17, mk=5`)
// cleanly without `s_impact *impact` (NOT kept: checking all 231 functions across the 7 header-caller files regresses
// 8 matched functions including `0xc1720`, `0x14df40`, `0x204450`). On the `9` base: `g_51e9b8->data + g_51e9b8->size *
// (index & 0xffff)` drops the lookup arm from 5 candidates to 4 and flips `component_b` index into EDX / `material_a`
// into CX (`131`, `672 B, 198/198 insns, al=4, mk=4`, matching `0x226e27..0x226f7f` verbatim, differing only at the
// `imul` lookup); `(word)` index / byte-offset `(word)` `159` (+ `(word)` impact `162`, breaks `0x2264a0`/`0x226a60`);
// `c_type_47f957` locals declared once ahead of lookup (a,b or b,a) `157` (`al=16, mk=11`); `component_a` ahead of
// lookup `157` (`al=11, mk=4`); direct `s_impact_data` field stores `181`; unsigned `0xffffffffu` compare, `!=
// constraint->impact_index`, `ptr + sizeof`, `ptr + idx`, `0xffffu` (lookup or impact) and `160u` all stay `9`
// (`al=8, mk=1`, `0xffffu` without `s_impact *impact` `49`). Body unchanged.
// M3 lane 7 r280 (fast screen with 0x226a60 and 0x226f80, MATCH each run; lane 4 r313's 9 form re-measured 9). Ledger on
// 9 as before: the second component's index 152 (test block n3 with the -1 constant, lookup arm n5 with the 0xffff
// constant and the pool pointer value, impact-data block n9, NULL arm -8), each material word 144. A forced-ranking
// search on 9 finds one single decision that matches: the index's register pick ECX -> EDX (no other). Forms on 9:
// the lookup as the pool's byte arithmetic `g_51e9b8->data + (index & 0xffff) * 0xa0` 9 (same code); the ternary
// inverted as 0x277b80's `== NONE ? NULL : havok_component_get(...)` 29 (the NULL arm moves inline); a two-return
// NONE-tolerant getter (0x1d96d0's shape, a file-local copy, diagnostic) 9; the index named after the impact-index
// test for the test, the lookup and the data 9 (the local is the index candidate itself, 152); a NONE-tolerant getter
// masking its own parameter in place 9 (152 again); the permuter on 9 (62 tries) 9. Reading: GC r19's
// `g_51e9b8->size *` lookup counts four in the lookup arm because the masked index and the component share one
// register there; retail's constant-size lookup keeps the separate masked temp, so that arm's count is fixed. Body
// unchanged.
// @retail 0x226ce0
void function_226ce0(void)
{
	long count = 0;

	if (!data_datum_iterator_next((s_data_datum_iterator *)&g_5021bc))
	{
		g_5021bc.iterator.data = g_51e9b8;
		g_5021bc.iterator.index = NONE;
		g_5021bc.iterator.datum_index = NONE;
	}
	do
	{
		s_havok_component *component = (s_havok_component *)data_iterator_next_inlined(&g_5021bc.iterator);

		g_5021bc.component = component;
		if (!component)
		{
			break;
		}
		if (havok_component_any_rigid_body_active(component) &&
			(component->unknown20 == NONE || impact_array_get(component->unknown20)->count < 15))
		{
			long i;

			for (i = 0; i < component->unknown88.size; i++)
			{
				s_havok_component_element48 *constraint = &component->unknown88.data[i];

				if (constraint->impact_index == NONE)
				{
					s_havok_component *component_b = constraint->component_b != NONE ? havok_component_get(constraint->component_b) : NULL;
					s_impact_data data;
					long impact_index;

					impact_data_set(&data, false, g_5021bc.iterator.datum_index, constraint->rigid_body_index_a,
						c_type_47f957(constraint->material_a), constraint->component_b,
						constraint->rigid_body_index_b, c_type_47f957(constraint->material_b),
						&constraint->position, &constraint->normal, NONE, NULL);
					impact_index = havok_component_impact_find(component, (s_havok_impact_contact const *)&data, true);
					if (impact_index == NONE)
					{
						if ((!component_b || havok_component_impact_find(component_b, (s_havok_impact_contact const *)&data, false) == impact_index) &&
							impact_components_valid(data.component_a, data.component_b) &&
							havok_component_impact_make_room(constraint->rigid_body_index_a, component,
								impact_distance_squared_to_nearest_player(&data.position, 1) * 1.1f))
						{
							impact_index = impact_new(&data, 1);
							havok_component_impact_add(component, impact_index);
						}
					}
					if (impact_index != NONE)
					{
						constraint->impact_index = impact_index;
						impact_get(impact_index)->reference_count++;
					}
				}
			}
		}
		function_226a60(g_5021bc.iterator.datum_index);
		count++;
	} while (count <= 0x20);
}

/* an iteration over the impacts: the current impact, then the record-pool iterator */
struct s_impact_iterator_226f80
{
	s_impact *impact;
	s_record_pool_iterator iterator;
};

static inline bool impact_iterator_next_226f80(s_impact_iterator_226f80 *iterator)
{
	iterator->impact = (s_impact *)data_iterator_next_inlined(&iterator->iterator);
	return iterator->impact != NULL;
}

// @retail 0x226f80
void function_226f80(void)
{
	s_impact_iterator_226f80 iterator;

	iterator.iterator.data = g_51ebfc;
	iterator.iterator.index = NONE;
	while (impact_iterator_next_226f80(&iterator))
	{
		s_impact *impact = iterator.impact;
		long impact_index = iterator.iterator.datum_index;
		s_havok_component *component = havok_component_get(impact->component_a);
		bool has_sounds = impact_has_sounds_or_effects(impact);
		bool merged = false;
		long i;

		for (i = 0; i < (component->unknown20 == NONE ? 0 : impact_array_get(component->unknown20)->count); i++)
		{
			long other_index = impact_array_get(component->unknown20)->impacts[i];

			if (other_index != impact_index)
			{
				s_impact *other = impact_get(other_index);
				bool other_has_sounds = impact_has_sounds_or_effects(other);

				if (other->reference_count != 0)
				{
					vector3f delta;

					vector3d_from_points3d(&impact->position, &other->position, &delta);
					if (delta.i * delta.i + delta.j * delta.j + delta.k * delta.k < 4.0f &&
						(has_sounds && !other_has_sounds || has_sounds == other_has_sounds))
					{
						bool other_merged = false;
						long j;

						for (j = 0; j < component->unknown88.size; j++)
						{
							s_havok_component_element48 *constraint = &component->unknown88.data[j];

							if (constraint->impact_index == other_index)
							{
								s_impact_data data;

								impact_data_set(&data, false, other->component_a, constraint->rigid_body_index_a, other->material_a,
									other->component_b, constraint->rigid_body_index_b, other->material_b,
									&constraint->position, &constraint->normal, NONE, NULL);
								if (impact_matches_data(impact, &data, true))
								{
#pragma inline_depth(0)
									impact_release(other_index, other);
#pragma inline_depth()
									impact->reference_count++;
									constraint->impact_index = impact_index;
									merged = true;
									other_merged = true;
								}
							}
						}
						if (other_merged && other->reference_count != 0)
						{
							function_228770(other_index, other);
						}
					}
				}
			}
		}
		if (merged)
		{
			function_228770(impact_index, impact);
		}
	}
}

// @retail 0x227280
void function_227280(void)
{
	s_record_pool_iterator iterator;
	long count = 0;
	long i;

	iterator.data = g_51ebfc;
	iterator.index = NONE;
	while (data_iterator_next_inlined(&iterator))
	{
		g_50213c[count++] = iterator.datum_index;
	}
	if (count > 1)
	{
		c_array_sorter sorter;

		sorter.sort_4byte(g_50213c, count, (t_sort_4byte_compare_function)impact_sort_compare, NULL);
	}
	for (i = 0; i < count; i++)
	{
		impact_get(g_50213c[i])->sort_index = (char)i;
	}
	if (count > 0)
	{
		g_502138 = count - 1;
	}
	else
	{
		g_502138 = NONE;
	}
}

// @retail 0x2268e0
void impacts_update(void)
{
	s_impact_iterator iterator;

	function_226ce0();
	iterator.iterator.data = g_51ebfc;
	iterator.iterator.index = NONE;
	while ((iterator.impact = (s_impact *)data_iterator_next_inlined(&iterator.iterator)) != NULL)
	{
		s_impact *impact = iterator.impact;
		long impact_index = iterator.iterator.datum_index;
		s_havok_component *component = havok_component_get(impact->component_a);

		if (impact->reference_count != 0 && havok_component_any_rigid_body_active(component))
		{
			impact->age = 0;
			function_228770(impact_index, impact);
		}
		else
		{
			impact->age = MIN(impact->age + 1, 0x7e);
			if (!impact_has_sounds_or_effects(impact) &&
				(impact->time == NONE || function_146650() - impact->time > game_seconds_to_ticks_round(0.2f)) ||
				impact->age * g_510c54->rate >= 0.2f)
			{
				function_2266a0(impact_index);
				continue;
			}
		}
		impact->priority = impact_distance_squared_to_nearest_player(&impact->position, impact->type);
		if (impact_has_sounds_or_effects(impact))
		{
			impact->priority *= 1.5f;
		}
	}
	function_226f80();
	function_227280();
}

/* ---- where an impact's sound plays ---- */

extern vector3f *g_4687a4;

/* the location of an impact's sound */
struct s_impact_sound_location
{
	point3f position;
	dword normal;
	vector3f velocity;
	s_location location;
};

/* the center of mass of a component's main rigid body, when it has one */
static __forceinline bool impact_component_center_get(s_havok_component *component, point3f *center)
{
	if ((char)component->unknown1c <= 3 && function_0b67a0((s_small_index const *)component) != NONE)
	{
		hkRigidBody *rigid_body = component->rigid_bodies.data[function_0b67a0((s_small_index const *)component)].rigid_body;

		point3f const *local_0 = (point3f const *)((byte *)rigid_body->m_motion + 0x70);
		real x = local_0->x;
		real z = local_0->z;
		real y = local_0->y;
		center->x = x;
		center->y = y;
		center->z = z;
		return true;
	}
	return false;
}

// @retail 0x22a110
void impact_sound_location_get(s_impact const *impact, s_impact_sound_location *arg_26d7e7, real *scale)
{
	s_havok_component *component = havok_component_get(impact->component_a);
	s_impact_object *object = impact_object_header_get(component->object_index)->object;
	real value = impact->unknown1d == 3 ? impact->unknown48 : impact->unknown4c;

	if (impact->unknowne)
	{
		s_object_marker marker;

		if (function_b8d30(component->object_index, 0x60005bd, &marker, 1, false) == 1)
		{
			arg_26d7e7->position = marker.matrix.position;
		}
		else
		{
			function_b9dd0(component->object_index, &arg_26d7e7->position);
		}
	}
	else
	{
		arg_26d7e7->position = impact->position;
		if (impact->reference_count > 0)
		{
			if (impact->component_b != NONE)
			{
				s_havok_component *component_b = havok_component_get(impact->component_a);
				point3f center_a;
				point3f center_b;
				bool has_a = false;
				bool has_b = false;

				if (impact_component_center_get(component, &center_a))
				{
					arg_26d7e7->position = center_a;
					has_a = true;
				}
				if (impact_component_center_get(component_b, &center_b))
				{
					arg_26d7e7->position = center_b;
					has_b = true;
				}
				if (has_a && has_b)
				{
					arg_26d7e7->position.x = (center_a.x + center_b.x) * 0.5f;
					arg_26d7e7->position.y = (center_a.y + center_b.y) * 0.5f;
					arg_26d7e7->position.z = (center_a.z + center_b.z) * 0.5f;
				}
			}
			else
			{
				impact_component_center_get(component, &arg_26d7e7->position);
			}
		}
	}

	arg_26d7e7->normal = vector3d_compress(&impact->unknown50);
	arg_26d7e7->velocity = *g_4687a4;
	arg_26d7e7->location = object->location;
	*scale = PIN(value, 0.0f, 1.0f);
}
