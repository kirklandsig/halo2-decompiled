// @flags /O2 /arch:SSE /Gr
/* IMPACTS.CPP: the havok contact impacts (sounds and effects played where
   two havok components touch): a data array of 0x20 impacts of 0xa0 bytes
   and one of 0x20 impact arrays (the impacts of one component) */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "havok_components.h"
#include "impacts.h"
#include "matrix_products.h"
#include "object_queries.h"
#include "object_markers.h"
#include "object_tag_definitions.h"
#include <math.h>
#include <string.h>

class c_impact_material_comparator
{
public:
	static bool impact_has_same_materials(long impact_definition_index, c_surface_material_index material_a,
		c_surface_material_index material_b, c_surface_material_index impact_material_a,
		c_surface_material_index impact_material_b);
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
	char sound_size;
	char type;
	char ground_contact_index;
	bool is_shared_sound;
	byte is_braking_or_locked;
	char impulse_ticks;
	bool has_pending_impulse;
	byte unknown12[2];
	real peak_impulse_strength;
	real pending_impulse_strength;
	char impulse_age_ticks;
	char playback_mode;
	char active_type_ticks;
	char pending_type;
	char pending_type_ticks;
	byte unknown21[3];
	long component_a;
	long component_b;
	c_surface_material_index material_a;
	c_surface_material_index material_b;
	long looping_sound_a;
	long looping_sound_b;
	long effect_a;
	long effect_b;
	real contact_impulse;
	real tangential_speed;
	real rolling_level;
	real sliding_level;
	vector3f motion_direction;
	vector3f normal;
	point3f position;
	point3f local_position_a;
	point3f local_position_b;
	real peak_speed_squared;
	char peak_speed_age_ticks;
	char continuous_ticks;
	byte unknown92[2];
	long time;
	real last_impulse_scale;
	s_physics_model_shape_key shape;
};

/* the objects as the impacts see them */
struct s_impact_object
{
	long definition_index;
	byte unknown04[0x28 - 0x4];
	s_location location;
	byte unknown30[0x70 - 0x30];
	vector3f forward;
	vector3f up;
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
	return (s_impact_object_header *)g_object_headers->data + (object_index & 0xffff);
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

/* the two data arrays (defined in game_state_module_callbacks.cpp, whose game state
   callbacks clear them) */
extern s_record_pool *g_impacts;
extern s_record_pool *g_impact_arrays;
long g_impact_lowest_sorted_position;
long g_impacts_by_priority[32];
/* retail's start-up initialiser 0x378170 computes it: fld qword [0x45e640] (the literal 45.0); fcos; fstp. The
   start-up code moves layout-sensitive functions in the check build, so only the game build computes it. */
#if GAME_BUILD // for the console's own whole program; the port has the same number either way
real g_impact_matching_normal_cosine = (real)cos(45.0);
#else
real g_impact_matching_normal_cosine = 0.52532196f;
#endif

struct s_small_index;
short havok_component_main_body_index(const s_small_index *data);
point3f *object_get_world_position(long object_index, point3f *result);
real vector3f_normalize_get_length(vector3f *v);

/* the havok components (src/havok_components.cpp, src/havok_component_contact_properties.cpp) */
void havok_component_contact_properties_get(s_havok_component const *component, long contact_index, long *property_a, long *property_b);
void matrix4x3_invert(transform4x3f const *in, transform4x3f *out);

#define MIN(a, b) ((a) > (b) ? (b) : (a))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define PIN(value, minimum, maximum) ((value) < (minimum) ? (minimum) : ((value) > (maximum) ? (maximum) : (value)))

PRIVATE inline long game_seconds_to_ticks_round(real seconds)
{
	real ticks = g_game_time_globals->ticks_per_second * seconds;
	long result;

	__asm
	{
		fld ticks
		fistp result
	}
	return result;
}

long game_time_clock_tick_count(void);

PRIVATE inline s_player_state *local_player_state(long local_index)
{
	s_player_state *result = NULL;

	if (local_index != NONE && g_scenario_loaded_structure != NONE)
	{
		s_camera_observer_state_view *player = &g_camera_observer_cameras[local_index];
		result = &player->state;
	}
	return result;
}

/* the looping sounds (src/object_looping_sound_playback.cpp) */
word *object_looping_sound_request_stop(long datum_index);
long looping_sound_attach_to_impact(long tag_index, long value);
void object_looping_sound_set_alternate(long datum_index, bool set);

/* the sound and effect callees (src/vector3d_compression.cpp, src/sound_play_requests.cpp,
   src/material_impact_response.cpp, src/structure_location.cpp) */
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
long sound_play_position_with_label(s_sound_position const *position, s_sound_label_play const *play);
void material_effects_select_tags(long tag_index, bool ignore_distance, point3f const *point, c_surface_material_index element_index, c_surface_material_index entry_element_index, long index, long variant,
	long *first_value04, long *second_value04, long *first_value, long *second_value, long *first_value0c, long *second_value0c);
void location_find_for_position(s_location *location, point3f const *point);
bool location_point_is_submerged(s_location const *location, point3f const *point, short *material);

/* where an impact's effect is attached: the contact point and normal */
struct s_impact_effect_location
{
	point3f position;
	vector3f normal;
	dword marker_name;
};

/* what creates an effect (0x175fa0) */
struct s_effect_new_data
{
	long flags;
	long definition_index;
	long object_index;
	long instigator_player_index;
	long owner_object_index;
	short owner_team;
	byte unknown16[2];
	short node_index;
	byte unknown1a[2];
	s_impact_effect_location const *location;
	long marker_count;
	byte unknown24[0x30 - 0x24];
	long marker_name;
	long scale_a_function;
	long scale_b_function;
	short tint_color_index;
	byte unknown3e[2];
	real scale_a;
	real scale_b;
	byte unknown48[0x54 - 0x48];
	dword color_a;
	dword color_b;
	long visibility_origin;
};

/* effects (effect_instances.cpp, effects.h); s_effect_new_data is this file's
   view of its parameters */
struct s_effect_parameters;
long __stdcall effect_new_from_parameters(s_effect_parameters *parameters);
bool effect_sustain_with_motion(long effect_index, vector3f const *velocity, real scale_a, real scale_b, transform4x3f const *matrix, real const *values); /* effect_instances.cpp */
void effect_pause_or_finish(long effect_index, bool unknown);

/* the havok component impact lists (src/havok_component_impacts.cpp,
   src/havok_component_impact_list.cpp) and their shapes (src/physics_model_blocks.cpp) */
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

real vector3f_normalize_or_default(vector3f *v, vector3f const *fallback);

/* impacts.cpp */
void impact_delete(long impact_index);
void impact_update_sounds_and_effects(long impact_index, long rigid_body_index_a, long rigid_body_index_b, s_impact *impact);
void impact_update(long impact_index, s_impact *impact);
void impact_bind_shape_contacts(long component_index);
void impacts_merge_nearby(void);
void impacts_sort_by_priority(void);
long impact_get_physics_type(long unknown, long component_b, long component_a);
void impact_rigid_body_indices_get(s_impact const *impact, long impact_index, long *rigid_body_index_a, long *rigid_body_index_b);
void impact_local_positions_update(s_impact *impact, long rigid_body_index_a, long rigid_body_index_b);
void impact_set_peak(s_impact *impact, real value);
bool impact_has_sounds_or_effects(s_impact *impact);
real impact_distance_squared_to_nearest_player(point3f const *point, long type);
bool impact_component_b_is_faster(long component_a, long component_b);
bool impact_components_valid(long component_a, long component_b);
bool impact_matches_data(s_impact *impact, s_impact_data const *data, bool check_position);
void impact_orientation_get(s_impact const *impact, long impact_index, long rigid_body_index, point3f *position,
	vector3f *up, vector3f *forward, vector3f *left, real *half_width, real *half_length, bool unknown);

PRIVATE inline s_impact *impact_get(long impact_index)
{
	return &((s_impact *)g_impacts->data)[impact_index & 0xffff];
}

PRIVATE inline s_impact_array *impact_array_get(long array_index)
{
	return &((s_impact_array *)g_impact_arrays->data)[array_index & 0xffff];
}

PRIVATE inline byte *impact_tag_get(long tag_index)
{
	return g_tag_instances[tag_index & 0xffff].bytes;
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

real g_havok_contact_margin = 0.0328f;
bool g_impacts_effects_enabled = true;

// Allocates the pools of impacts and per-component impact lists.
// @retail 0x2263c0
void impacts_initialize(void)
{
	g_impacts = data_new_inlined("impacts", 0x20, sizeof(s_impact), 0, g_memory_virtual_allocator);
	g_impact_arrays = data_new_inlined("impact arrarys", 0x20, sizeof(s_impact_array), 0, g_memory_virtual_allocator);
}

// Frees both impact pools and clears their global pointers.
// @retail 0x226440
void impacts_dispose(void)
{
	data_dispose(g_impacts);
	data_dispose(g_impact_arrays);
	g_impacts = NULL;
	g_impact_arrays = NULL;
}

// Checks whether two impact material pairs contain the same materials in either order.
// @retail 0x227600
bool c_impact_material_comparator::impact_has_same_materials(
	long impact_definition_index,
	c_surface_material_index material_a,
	c_surface_material_index material_b,
	c_surface_material_index impact_material_a,
	c_surface_material_index impact_material_b)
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
	s_impact *impacts = (s_impact *)g_impacts->data;

	return impacts[impact_index_a & 0xffff].priority > impacts[impact_index_b & 0xffff].priority;
}

// @retail 0x227390
long impacts_last_sorted(void)
{
	long index = g_impact_lowest_sorted_position;
	long result = NONE;

	if (index != NONE)
	{
		result = g_impacts_by_priority[index];
		while (index >= 0 && g_impacts_by_priority[index] == NONE)
		{
			g_impact_lowest_sorted_position = --index;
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
	if (!impact->has_pending_impulse || value > impact->pending_impulse_strength)
	{
		if (impact->time == NONE ||
			game_time_clock_tick_count() - impact->time > game_seconds_to_ticks_round(0.2f) ||
			value > impact->last_impulse_scale * 1.3f)
		{
			impact->has_pending_impulse = true;
			impact->pending_impulse_strength = value;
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

	iterator.data = g_player_records;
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
		a_valid = TEST_FIELD_BIT(havok_component_get(component_a)->uses_physics_model);
	if (b_is_biped)
		b_valid = TEST_FIELD_BIT(havok_component_get(component_b)->uses_physics_model);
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
	impact->contact_impulse = 0.0f;
	impact->tangential_speed = unknown44;
	impact->motion_direction = *vector;
	impact->is_braking_or_locked = unknownf;
}

// @retail 0x22a4b0
void impact_set_contact_from_component(
	s_impact *impact)
{
	s_havok_component *component = havok_component_get(impact->component_a);
	s_impact_object *object = impact_object_header_get(component->object_index)->object;

	impact->normal = object->up;
	object_get_world_position(component->object_index, &impact->position);
	impact->contact_impulse = 0.0f;
	impact->tangential_speed = 0.0f;
	impact->motion_direction = object->velocity;
	if (vector3f_normalize_get_length(&impact->motion_direction) == g_math_real_zero)
		impact->motion_direction = object->forward;
}

// @retail 0x227640
bool impacts_match(
	long impact_component_a,
	long impact_component_b,
	long component_a,
	long component_b,
	c_surface_material_index impact_material_a,
	c_surface_material_index impact_material_b,
	c_surface_material_index material_a,
	c_surface_material_index material_b,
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
			c_impact_material_comparator::impact_has_same_materials(NONE, impact_material_a, impact_material_b, material_a, material_b) &&
			impact_unknown == unknown &&
			impact_type == type)
			goto local_0;
	}
	return false;
local_0:
	return true;
}

PRIVATE __forceinline real vector3d_length_squared(vector3f const *arg_0)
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
		impact->ground_contact_index, data->type, impact->is_shared_sound, data->is_shared_sound, impact->shape.type, data->shape.type))
	{
		if (check_position)
		{
			vector3f delta;
			real distance_squared;

			vector3d_from_points3d(&impact->position, &data->position, &delta);
			distance_squared = vector3d_length_squared(&delta);
			if (!(distance_squared < 0.25f) &&
				(!(distance_squared < 16.0f) || !(dot3f(&impact->normal, &data->normal) > g_impact_matching_normal_cosine)))
			{
				return false;
			}
		}
		if (impact_components_valid(data->component_a, local_0))
			return true;
	}
	return false;
}

PRIVATE __forceinline real vector3d_dot_product(vector3f const *arg_0, vector3f const *arg_1)
{
	real local_0 = arg_0->k * arg_1->k;
	local_0 += arg_0->j * arg_1->j;
	local_0 += arg_0->i * arg_1->i;
	return local_0;
}

/* takes local_0 times arg_0 off arg_1; the caller computes the factor (0x227810 passes the dot of its up and
   forward axes), so this reads arg_0 through its own parameter */
PRIVATE __forceinline void vector3d_subtract_scaled(vector3f const *arg_0, vector3f *arg_1, real local_0)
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

PRIVATE __forceinline vector3f const *impact_choose_reference_axis(s_impact_object *arg_0, vector3f const *arg_1)
{
	vector3f const *local_1 = &arg_0->forward;
	real local_0 = local_1->k * arg_1->k;
	local_0 += arg_0->forward.j * arg_1->j;
	local_0 += arg_0->forward.i * arg_1->i;
	if (!(local_0 >= 0.0f))
		local_0 = -local_0;
	if (!(local_0 < 0.9f))
		local_1 = &arg_0->up;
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
	vector3f const *forward = impact_choose_reference_axis(object, &impact->normal);
	matrix->forward = *forward;
	real scale = vector3d_dot_product(&matrix->up, &matrix->forward);
	vector3d_subtract_scaled(&matrix->up, &matrix->forward, scale);
	vector3f_normalize_get_length(&matrix->forward);
	cross3f_staged(&matrix->up, &matrix->forward, &matrix->left);
	vector3f_normalize_get_length(&matrix->left);
}

// Selects the impulse and speed threshold group by object type and whether both bodies move freely.
// @retail 0x2273d0
long impact_get_physics_type(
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

		for (i = 0; i < component->constraints.size; i++)
		{
			s_havok_component_element0c *contact = &component->constraints.data[i];
			s_physics_model_shape_key key = physics_model_shape_key_make(contact->constraint_type, contact->definition_index);

			if (key.type == impact->shape.type && key.index == impact->shape.index)
			{
				contact_index = i;
			}
		}
		havok_component_contact_properties_get(component, contact_index, rigid_body_index_a, rigid_body_index_b);
	}
	else if (impact->ground_contact_index != NONE)
	{
		*rigid_body_index_a = havok_component_main_rigid_body_index_get(component);
		*rigid_body_index_b = NONE;
	}
	else
	{
		*rigid_body_index_a = NONE;
		*rigid_body_index_b = NONE;
		for (i = 0; i < component->contacts.size; i++)
		{
			s_havok_component_element48 *constraint = &component->contacts.data[i];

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

PRIVATE __forceinline void matrix4x3_map_contact_point(transform4x3f const *arg_0, point3f const *arg_1, point3f *arg_2)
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
		matrix4x3_invert(&matrix, &inverse);
		matrix4x3_map_contact_point(&inverse, &impact->position, &impact->local_position_a);
		if (impact->component_b != NONE)
		{
			havok_component_get(impact->component_b)->rigid_body_matrix_get(rigid_body_index_b, &matrix);
			matrix4x3_invert(&matrix, &inverse);
			matrix4x3_map_contact_point(&inverse, &impact->position, &impact->local_position_b);
		}
	}
}

struct s_impact_contact_bounds
{
	real max_x_a;
	real min_x_b;
	real min_y_b;
	real max_y_a;
	real min_x_a;
	real min_y_a;
	real max_y_b;
	real max_x_b;
};

/* An impact's contact frame: its position, its normal (up) and two tangents, and the half extents of the contact
   patch. position and up arrive in registers (EDI, EAX); their place among the stack parameters follows retail's
   bytes. The one caller loads EAX ahead of EDI, so position is declared ahead of up. Here a product loads first the
   operand that ranks higher, and an offset-0 read through a pointer parameter ranks by the parameter's distance from
   the end of the list: retail's third cross product loads up->i ahead of forward->j and its first two load the
   axis's j ahead of up->i, which holds only with up fifth or sixth from the end (directly ahead of forward, or
   between forward and left). */
// @retail 0x227af0
void impact_orientation_get(
	s_impact const *impact,
	long impact_index,
	long rigid_body_index,
	point3f *position,
	vector3f *up,
	vector3f *forward,
	vector3f *left,
	real *half_width,
	real *half_length,
	bool unknown)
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
	else if (impact->reference_count <= 1 && !(impact->is_shared_sound && unknown))
	{
		*half_width = 0.0f;
		*half_length = 0.0f;
		cross3f_staged(up, g_real_math_up3d, forward);
		real length = vector3f_normalize_get_length(forward);
		if (length < 0.001f)
		{
			cross3f_staged(up, g_real_math_forward3d, forward);
			vector3f_normalize_get_length(forward);
		}
		cross3f_staged(up, forward, left);
		vector3f_normalize_get_length(left);
	}
	else
	{
		s_havok_component *component = havok_component_get(impact->component_a);
		bool has_component_b = impact->component_b != NONE;
		s_impact_contact_bounds local_1;
		local_1.min_x_a = 3.4028235e+38f;
		local_1.max_x_a = -3.4028235e+38f;
		local_1.min_y_a = 3.4028235e+38f;
		local_1.max_y_a = -3.4028235e+38f;
		local_1.min_x_b = 3.4028235e+38f;
		local_1.max_x_b = -3.4028235e+38f;
		local_1.min_y_b = 3.4028235e+38f;
		local_1.max_y_b = -3.4028235e+38f;
		matrix3x3 matrix_a;
		matrix3x3 matrix_b;
		long i;

		impact_build_matrix(impact->component_a, impact, &matrix_a);
		if (has_component_b)
		{
			impact_build_matrix(impact->component_b, impact, &matrix_b);
		}
		for (i = 0; i < component->contacts.size; i++)
		{
			s_havok_component_element48 *constraint = &component->contacts.data[i];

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
				if (!(local_1.max_x_a > x))
					local_1.max_x_a = x;
				if (local_1.min_x_a > x)
					local_1.min_x_a = x;
				if (!(local_1.max_y_a > y))
					local_1.max_y_a = y;
				if (local_1.min_y_a > y)
					local_1.min_y_a = y;
				if (has_component_b)
				{
					x = matrix_b.up.i * delta.k + matrix_b.left.i * delta.j + matrix_b.forward.i * delta.i;
					y = matrix_b.up.j * delta.k + matrix_b.left.j * delta.j + matrix_b.forward.j * delta.i;
					if (!(local_1.max_x_b > x))
						local_1.max_x_b = x;
					if (local_1.min_x_b > x)
						local_1.min_x_b = x;
					if (!(local_1.max_y_b > y))
						local_1.max_y_b = y;
					if (local_1.min_y_b > y)
						local_1.min_y_b = y;
				}
			}
		}
		if (has_component_b && !((local_1.max_y_a - local_1.min_y_a) * (local_1.max_x_a - local_1.min_x_a) > (local_1.max_x_b - local_1.min_x_b) * (local_1.max_y_b - local_1.min_y_b)))
		{
			real x_center;
			real y_center;

			*half_width = (local_1.max_x_b - local_1.min_x_b) * 0.5f;
			*half_length = (local_1.max_y_b - local_1.min_y_b) * 0.5f;
			*forward = matrix_b.forward;
			*left = matrix_b.left;
			x_center = (local_1.max_x_b + local_1.min_x_b) * 0.5f;
			position->x += forward->i * x_center;
			position->y += forward->j * x_center;
			position->z += forward->k * x_center;
			y_center = (local_1.max_y_b + local_1.min_y_b) * 0.5f;
			position->x += left->i * y_center;
			position->y += left->j * y_center;
			position->z += left->k * y_center;
		}
		else
		{
			real x_center;
			real y_center;

			*half_width = (local_1.max_x_a - local_1.min_x_a) * 0.5f;
			*half_length = (local_1.max_y_a - local_1.min_y_a) * 0.5f;
			*forward = matrix_a.forward;
			*left = matrix_a.left;
			x_center = (local_1.max_x_a + local_1.min_x_a) * 0.5f;
			position->x += forward->i * x_center;
			position->y += forward->j * x_center;
			position->z += forward->k * x_center;
			y_center = (local_1.max_y_a + local_1.min_y_a) * 0.5f;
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

// @retail 0x228f30
void impact_type_update(
	long impact_index,
	long rigid_body_index_a,
	long rigid_body_index_b,
	s_impact *impact)
{
	s_havok_component *component = havok_component_get(impact->component_a);
	long physics_type = impact_get_physics_type(impact->ground_contact_index, impact->component_b, impact->component_a);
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
	real rotation_speed = impact->peak_speed_squared;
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
		impact->contact_impulse > minimum_impulse)
	{
		impact->type = 0;
		real impulse;

		if (impact->contact_impulse > maximum_impulse)
		{
			impulse = maximum_impulse;
		}
		else if (impact->contact_impulse < maximum_impulse)
		{
			impulse = impact->contact_impulse;
		}
		else
		{
			impulse = impact->contact_impulse;
		}
		strength = (impulse - minimum_impulse) / (maximum_impulse - minimum_impulse);
	}
	else if (impact->is_shared_sound)
	{
		long list_index = component->impact_list_index;
		long sliding_count = 0;
		long rolling_count = 0;
		real sliding_total = 0.0f;
		real rolling_total = 0.0f;
		long i;

		for (i = 0; i < (list_index == NONE ? 0 : ((s_impact_array *)g_impact_arrays->data)[list_index & 0xffff].count); i++)
		{
			long other_index = ((s_impact_array *)g_impact_arrays->data)[list_index & 0xffff].impacts[i];

			if (other_index != impact_index)
			{
				s_impact *other = &((s_impact *)g_impacts->data)[other_index & 0xffff];

				if (!other->is_shared_sound &&
					impact->material_a == c_surface_material_index(other->material_a) &&
					impact->material_b == c_surface_material_index(other->material_b) &&
					other->ground_contact_index != NONE)
				{
					switch (other->type)
					{
					case 2:
						sliding_count++;
						sliding_total += other->sliding_level;
						break;
					case 3:
						rolling_count++;
						rolling_total += other->rolling_level;
						break;
					}
				}
			}
		}
		if (rolling_count > 0 && rolling_count >= sliding_count)
		{
			impact->type = 3;
			impact->rolling_level = rolling_total / rolling_count;
		}
		else if (sliding_count > 0)
		{
			impact->type = 2;
			impact->sliding_level = sliding_total / sliding_count;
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

		if (impact->ground_contact_index == NONE)
		{
			maximum_speed = 0.5f;
		}
		speed_ratio = impact->ground_contact_index != NONE ? 8.0f : 1.25f;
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
			velocity = *g_real_math_zero_vector3d;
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
		if (speed > 0.05f && !impact->is_braking_or_locked &&
			(impact->tangential_speed < 0.001f || speed / impact->tangential_speed > speed_ratio))
		{
			impact->type = 2;
			impact->sliding_level = (MIN(speed, maximum_speed) - 0.05f) / (maximum_speed - 0.05f);
		}
		else if (impact->tangential_speed > 0.05f)
		{
			impact->type = 3;
			impact->rolling_level = (MIN(impact->tangential_speed, 4.0f) - 0.05f) / (4.0f - 0.05f);
		}
		else
		{
			impact->type = 1;
		}
	}
	if (impact->type == 0)
	{
		if (!impact->impulse_ticks)
		{
			impact->peak_impulse_strength = 0.0f;
		}
		impact->peak_impulse_strength = MAX(impact->peak_impulse_strength, strength);
		if (impact->impulse_ticks == 1)
		{
			impact_set_peak(impact, impact->peak_impulse_strength);
		}
		impact->impulse_ticks = MIN(impact->impulse_ticks + 1, 1);
	}
	else
	{
		if (impact->impulse_ticks)
		{
			impact_set_peak(impact, impact->peak_impulse_strength);
		}
		impact->impulse_ticks = 0;
	}
	impact->continuous_ticks = PIN(impact->type, 2, 3) == impact->type ? MIN(impact->continuous_ticks + 1, 0x7e) : 0;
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
			object_looping_sound_request_stop(impact->looping_sound_a);
			impact->looping_sound_a = NONE;
		}
		if (impact->looping_sound_b != NONE)
		{
			object_looping_sound_request_stop(impact->looping_sound_b);
			impact->looping_sound_b = NONE;
		}
	}
	if (stop_effects)
	{
		if (impact->effect_a != NONE)
		{
			effect_pause_or_finish(impact->effect_a, true);
			impact->effect_a = NONE;
		}
		if (impact->effect_b != NONE)
		{
			effect_pause_or_finish(impact->effect_b, true);
			impact->effect_b = NONE;
		}
	}
}

// @retail 0x2277b0
void impact_release(
	long impact_index,
	s_impact *impact)
{
	if (impact->reference_count == 1 && PIN(impact->impulse_ticks, 1, 1) == impact->impulse_ticks)
	{
		long rigid_body_index_a;
		long rigid_body_index_b;

		impact_rigid_body_indices_get(impact, impact_index, &rigid_body_index_a, &rigid_body_index_b);
		impact_set_peak(impact, impact->peak_impulse_strength);
		impact_update_sounds_and_effects(impact_index, rigid_body_index_a, rigid_body_index_b, impact);
	}
	impact->reference_count--;
}

// Stops sounds and effects, unlinks the impact from its contacts and component, and frees its record.
// @retail 0x2266a0
void impact_delete(
	long impact_index)
{
	s_impact *impact = impact_get(impact_index);
	s_havok_component *component = havok_component_get(impact->component_a);
	s_impact_array *impacts;

	if (impact->sort_index != NONE)
	{
		g_impacts_by_priority[impact->sort_index] = NONE;
	}
	impact_sounds_stop(impact, true, true);
	if (impact->reference_count != 0)
	{
		if (impact->ground_contact_index != NONE)
		{
			impact_release(impact_index, impact);
		}
		else
		{
			for (long i = 0; i < component->contacts.size; i++)
			{
				s_havok_component_element48 *constraint = &component->contacts.data[i];

				if (constraint->impact_index == impact_index)
				{
					impact_release(impact_index, impact);
					constraint->impact_index = NONE;
				}
			}
			for (long i = 0; i < component->constraints.size; i++)
			{
				s_havok_component_element0c *contact = &component->constraints.data[i];

				if (contact->impact_index == impact_index)
				{
					impact_release(impact_index, impact);
					component->constraints.data[i].impact_index = NONE;
				}
			}
		}
	}
	impacts = impact_array_get(component->impact_list_index);
	for (long i = 0; i < impacts->count; i++)
	{
		if (impacts->impacts[i] == impact_index)
		{
			impacts->impacts[i] = impacts->impacts[impacts->count - 1];
			impacts->count--;
			break;
		}
	}
	if (impact_array_get(component->impact_list_index)->count == 0)
	{
		record_pool_release(g_impact_arrays, component->impact_list_index);
		component->impact_list_index = NONE;
	}
	record_pool_release(g_impacts, impact_index);
}

// @retail 0x2264a0
long impact_new(
	s_impact_data const *data,
	long type)
{
	long impact_index = record_pool_allocate(g_impacts);
	byte *definition_a;
	s_impact *impact = impact_get(impact_index);

	definition_a = impact_component_definition_get(data->component_a);

	if (data->component_b != NONE)
	{
		byte *definition_b = impact_component_definition_get(data->component_b);

		impact->sound_size = MIN(definition_a[0x1a], definition_b[0x1a]);
	}
	else
	{
		impact->sound_size = definition_a[0x1a];
	}
	impact->flags = 0;
	impact->priority = impact_distance_squared_to_nearest_player(&data->position, type);
	impact->type = (char)type;
	impact->reference_count = 0;
	impact->age = 0;
	impact->component_a = data->component_a;
	impact->component_b = data->component_b;
	impact->ground_contact_index = (char)data->type;
	impact->is_shared_sound = data->is_shared_sound;
	impact->is_braking_or_locked = false;
	impact->material_a = data->material_a;
	impact->material_b = data->material_b;
	impact->impulse_age_ticks = 0x7f;
	impact->active_type_ticks = 0x7f;
	impact->pending_type_ticks = 0x7f;
	impact->looping_sound_a = NONE;
	impact->looping_sound_b = NONE;
	impact->effect_a = NONE;
	impact->effect_b = NONE;
	impact->playback_mode = NONE;
	impact->impulse_ticks = 0;
	impact->has_pending_impulse = false;
	impact->peak_impulse_strength = 0.0f;
	impact->pending_impulse_strength = 0.0f;
	impact->pending_type = NONE;
	impact->normal = data->normal;
	vector3f_normalize_or_default(&impact->normal, g_real_math_up3d);
	dword const *local_0 = (dword const *)&data->position;
	*(dword *)&impact->position.x = local_0[0];
	*(dword *)&impact->position.y = local_0[1];
	*(dword *)&impact->position.z = local_0[2];
	impact->rolling_level = 0.0f;
	impact->sliding_level = 0.0f;
	impact->sort_index = NONE;
	impact->peak_speed_squared = 0.0f;
	impact->peak_speed_age_ticks = 0;
	impact->continuous_ticks = 0;
	impact->shape = data->shape;
	impact->time = NONE;
	impact->last_impulse_scale = 0.0f;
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
		impact_local_positions_update(impact, data->rigid_body_index_a, data->rigid_body_index_b);
		impact_release(impact_index, impact);
	}
	return impact_index;
}

struct s_impact_material_index
{
	short index;
	s_impact_material_index() : index(NONE) {}
};

static __forceinline s_impact_object *impact_component_get_object(long component_index)
{
	s_havok_component *component = havok_component_get(component_index);
	s_havok_component *&barrier = component;
	return impact_object_header_get(barrier->object_index)->object;
}

static __forceinline long impact_get_footstep_effects_tag(long component_index)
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
	c_surface_material_index material_a,
	c_surface_material_index material_b,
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
	s_impact_material_index material;
	s_location location;
	long index;

	if (!has_component_b)
	{
		point.x += normal->i * g_havok_contact_margin;
		point.y += normal->j * g_havok_contact_margin;
		point.z += normal->k * g_havok_contact_margin;
	}
	location_find_for_position(&location, &point);
	if (location.cluster_index == NONE)
	{
		location = impact_component_get_object(component_index)->location;
	}
	if (location_point_is_submerged(&location, &point, &material.index))
	{
		material_b.m_index = material.index;
	}
	if (component_index != NONE && unknownd == NONE)
	{
		tag_index = impact_get_footstep_effects_tag(component_index);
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
	material_effects_select_tags(tag_index, false, position, material_a, material_b, index, unknownb,
		first_value04, second_value04, first_value, second_value, first_value0c, second_value0c);
}

PRIVATE __forceinline s_object_definition *impact_object_definition_get(long arg_0)
{
	return (s_object_definition *)impact_tag_get(impact_object_header_get(havok_component_get(arg_0)->object_index)->object->definition_index);
}

// @retail 0x2284c0
void impact_material_effects_get(
	s_impact const *impact,
	point3f const *position,
	c_surface_material_index material_a,
	c_surface_material_index material_b,
	long type,
	long *first_value04,
	long *second_value04,
	long *first_value,
	long *second_value,
	long *first_value0c,
	long *second_value0c)
{
	long component_index;
	c_surface_material_index first_material;
	c_surface_material_index second_material;

	bool use_component_b = impact->component_b != NONE &&
		impact_object_definition_get(impact->component_a)->footstep_effects.tag_index == NONE &&
		impact_object_definition_get(impact->component_b)->footstep_effects.tag_index != NONE;
	if (use_component_b)
		first_material = material_a;
	else
		first_material = material_b;
	if (use_component_b)
		second_material = material_b;
	else
		second_material = material_a;
	if (use_component_b)
		component_index = impact->component_b;
	else
		component_index = impact->component_a;
	impact_material_effects_get_for_component(component_index, impact->ground_contact_index, &impact->normal, impact->sound_size, impact->component_b != NONE,
		position, second_material, first_material, type,
		first_value04, second_value04, first_value, second_value, first_value0c, second_value0c);
}

PRIVATE __forceinline real impact_level_get(s_impact const *impact, char type)
{
	real level;

	if (type == 3)
	{
		level = PIN(impact->rolling_level, 0.0f, 1.0f);
	}
	else
	{
		level = PIN(impact->sliding_level, 0.0f, 1.0f);
	}
	return level;
}

PRIVATE inline void impact_effect_data_new(s_effect_new_data *data, long definition_index, s_impact_effect_location const *location, real scale)
{
	memset(data, 0, sizeof(*data));
	data->color_a = 0xff808080;
	data->color_b = 0xff808080;
	data->scale_a_function = 0;
	data->scale_b_function = 0;
	data->tint_color_index = 0;
	data->marker_name = 0;
	data->visibility_origin = 0;
	data->flags = 0;
	data->node_index = NONE;
	data->object_index = NONE;
	data->owner_object_index = NONE;
	data->instigator_player_index = NONE;
	data->owner_team = NONE;
	data->definition_index = definition_index;
	data->marker_count = 1;
	data->location = location;
	data->scale_a = scale;
	data->scale_b = scale;
}

/* effect_parameters_initialize_inline's defaults (src/effect_instances.cpp), on this file's view of the parameters */
PRIVATE __forceinline void impact_effect_data_initialize(s_effect_new_data *data)
{
	memset(data, 0, sizeof(*data));
	data->definition_index = NONE;
	data->node_index = NONE;
	data->object_index = NONE;
	data->scale_a_function = 0;
	data->scale_b_function = 0;
	data->tint_color_index = 0;
	data->owner_object_index = NONE;
	data->instigator_player_index = NONE;
	data->owner_team = NONE;
	data->scale_a = 1.0f;
	data->scale_b = 1.0f;
	data->marker_name = 0;
	data->color_a = 0xff808080;
	data->color_b = 0xff808080;
	data->visibility_origin = 0;
	data->flags = 0;
}

// Plays impulse sounds and effects and manages continuing effects and sound loops for sliding and rolling.
// @retail 0x2294a0
void impact_update_sounds_and_effects(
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
	effect_location.marker_name = 0x600022b;
	effect_location.normal = impact->normal;

	if (impact->has_pending_impulse && g_impacts_effects_enabled && impact->impulse_age_ticks > 2)
	{
		impulse = true;
		if (impact_type_is_continuous(impact->playback_mode))
		{
			real level = impact->playback_mode == 3 ? impact->rolling_level : impact->sliding_level;

			if (impact->playback_mode != 2 || !(level < 0.5f || impact->pending_impulse_strength > 0.25f))
			{
				impulse = false;
			}
		}
	}
	if (impulse)
	{
		s_sound_position sound_position;

		scale = PIN(impact->pending_impulse_strength, 0.0f, 1.0f);
		long sound_a = NONE;
		long effect_a = NONE;
		long sound_b = NONE;
		long effect_b = NONE;
		long sound_c = NONE;
		long effect_c = NONE;
		sound_position.position = impact->position;
		sound_position.compressed_forward = vector3d_compress(&impact->motion_direction);
		sound_position.velocity = *g_real_math_zero_vector3d;
		sound_position.location = object->location;
		impact_material_effects_get(impact, &impact->position, c_surface_material_index(impact->material_a), c_surface_material_index(impact->material_b), 0,
			&sound_a, &effect_a, &sound_b, &effect_b, &sound_c, &effect_c);
		if (sound_a != NONE)
		{
			s_sound_label_play play;

			play.tag_index = sound_a;
			play.label = NONE;
			play.scale = scale;
			play.variant = NULL;
			sound_play_position_with_label(&sound_position, &play);
		}
		if (sound_b != NONE)
		{
			s_sound_label_play play;

			play.tag_index = sound_b;
			play.label = NONE;
			play.scale = scale;
			play.variant = NULL;
			sound_play_position_with_label(&sound_position, &play);
		}
		if (sound_c != NONE)
		{
			s_sound_label_play play;

			play.tag_index = sound_c;
			play.label = NONE;
			play.scale = scale;
			play.variant = NULL;
			sound_play_position_with_label(&sound_position, &play);
		}
		if (impact->shape.type == NONE)
		{
			s_effect_new_data data;

			if (effect_a != NONE)
			{
				impact_effect_data_initialize(&data);
				data.definition_index = effect_a;
				data.marker_count = 1;
				data.location = &effect_location;
				data.scale_a = scale;
				data.scale_b = scale;
				impulse_effect_a = effect_new_from_parameters((s_effect_parameters *)&data);
			}
			if (effect_b != NONE)
			{
				impact_effect_data_initialize(&data);
				data.definition_index = effect_b;
				data.marker_count = 1;
				data.location = &effect_location;
				data.scale_a = scale;
				data.scale_b = scale;
				impulse_effect_b = effect_new_from_parameters((s_effect_parameters *)&data);
			}
			if (effect_c != NONE)
			{
				impact_effect_data_initialize(&data);
				data.definition_index = effect_c;
				data.marker_count = 1;
				data.location = &effect_location;
				data.scale_a = scale;
				data.scale_b = scale;
				impulse_effect_b = effect_new_from_parameters((s_effect_parameters *)&data);
			}
		}
		impact->time = g_game_time_globals->game_time;
		impact->last_impulse_scale = scale;
		impact->impulse_age_ticks = 0;
		impact->impulse_ticks = 0;
	}
	else
	{
		char type = impact->type;
		if (impact->type == 1 && impact->active_type_ticks * g_game_time_globals->rate > 0.5f && impact_has_sounds_or_effects(impact))
		{
			impact_sounds_stop(impact, true, true);
			impact->playback_mode = NONE;
		}
		else if (impact_type_is_continuous(type) && impact->continuous_ticks > 2)
		{
			char previous_type = impact->playback_mode;
			if (type != previous_type && impact->active_type_ticks * g_game_time_globals->rate > 0.5f)
			{
				bool continuing = false;

				if (impact->pending_type != type)
				{
					char *pending_ticks = &impact->pending_type_ticks;
					*pending_ticks = 0;
					impact->pending_type = type;
				}
				if (impact->pending_type == type)
				{
					if (impact->pending_type_ticks * g_game_time_globals->rate > 0.3f || !impact_has_sounds_or_effects(impact))
					{
						if (impact_has_sounds_or_effects(impact))
						{
							continuing = impact_type_is_continuous(previous_type) && impact_type_is_continuous(impact->pending_type);
							impact_sounds_stop(impact, true, !continuing);
						}
						impact->playback_mode = NONE;
					}
				}
				if (g_impacts_effects_enabled && (!impact_has_sounds_or_effects(impact) || continuing))
				{
					bool start_looping_sounds = impact->ground_contact_index == NONE || impact->is_shared_sound;
					bool start_effects = (impact->ground_contact_index == NONE || !impact->is_shared_sound) && impact->shape.type == NONE;
					scale = impact_level_get(impact, impact->type);
					long looping_sound_a = NONE;
					long looping_sound_b = NONE;
					long effect_a = NONE;
					long effect_b = NONE;

					impact_material_effects_get(impact, &impact->position, c_surface_material_index(impact->material_a), c_surface_material_index(impact->material_b), impact->type,
						&looping_sound_a, &effect_a, &looping_sound_b, &effect_b, NULL, NULL);
					if (start_looping_sounds)
					{
						if (continuing)
						{
							if (impact->looping_sound_a != NONE)
							{
								object_looping_sound_set_alternate(impact->looping_sound_a, impact->type != 2);
							}
							if (impact->looping_sound_b != NONE)
							{
								object_looping_sound_set_alternate(impact->looping_sound_b, impact->type != 2);
							}
						}
						else
						{
							if (looping_sound_a != NONE)
							{
								impact->looping_sound_a = looping_sound_attach_to_impact(looping_sound_a, impact_index);
								object_looping_sound_set_alternate(impact->looping_sound_a, impact->type != 2);
							}
							if (looping_sound_b != NONE)
							{
								impact->looping_sound_b = looping_sound_attach_to_impact(looping_sound_b, impact_index);
								object_looping_sound_set_alternate(impact->looping_sound_b, impact->type != 2);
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
							data.marker_count = 1;
							data.location = &effect_location;
							data.scale_a = scale;
							data.scale_b = scale;
							impact->effect_a = effect_new_from_parameters((s_effect_parameters *)&data);
						}
						if (effect_b != NONE)
						{
							impact_effect_data_initialize(&data);
							data.definition_index = effect_b;
							data.marker_count = 1;
							data.location = &effect_location;
							data.scale_a = scale;
							data.scale_b = scale;
							impact->effect_b = effect_new_from_parameters((s_effect_parameters *)&data);
						}
					}
					if (impact_has_sounds_or_effects(impact))
					{
						impact->active_type_ticks = 0;
						impact->playback_mode = impact->type;
					}
				}
			}
		}
	}
	impact->pending_type_ticks = MIN(impact->pending_type_ticks + 1, 0x7e);
	impact->impulse_age_ticks = MIN(impact->impulse_age_ticks + 1, 0x7e);
	impact->active_type_ticks = MIN(impact->active_type_ticks + 1, 0x7e);
	if (impact->effect_a != NONE || impact->effect_b != NONE || impulse_effect_a != NONE || impulse_effect_b != NONE)
	{
		real level = impact_level_get(impact, impact->playback_mode);
		s_havok_component *component = havok_component_get(impact->component_a);
		transform4x3f matrix;
		point2f size;
		vector3f velocity;
		hkRigidBody *rigid_body;

		impact_orientation_get(impact, impact_index, rigid_body_index_a, &matrix.position, &matrix.forward, &matrix.up,
			&matrix.left, &size.x, &size.y, false);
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
			velocity = *g_real_math_zero_vector3d;
		}
		if (impact->reference_count != 0 && impact->component_b != NONE)
		{
			vector3f velocity_b;

			havok_component_rigid_body_linear_velocity_get(havok_component_get(impact->component_b), rigid_body_index_b, &velocity_b);
			velocity.i -= velocity_b.i;
			velocity.j -= velocity_b.j;
			velocity.k -= velocity_b.k;
		}
		if (impact->effect_a != NONE && !effect_sustain_with_motion(impact->effect_a, &velocity, level, 0.0f, &matrix, &size.x))
		{
			impact->effect_a = NONE;
		}
		if (impact->effect_b != NONE && !effect_sustain_with_motion(impact->effect_b, &velocity, level, 0.0f, &matrix, &size.x))
		{
			impact->effect_b = NONE;
		}
		if (impulse_effect_a != NONE)
		{
			effect_sustain_with_motion(impulse_effect_a, &velocity, PIN(impact->pending_impulse_strength, 0.0f, 1.0f), level, &matrix, &size.x);
		}
		if (impulse_effect_b != NONE)
		{
			effect_sustain_with_motion(impulse_effect_b, &velocity, PIN(impact->pending_impulse_strength, 0.0f, 1.0f), level, &matrix, &size.x);
		}
	}
	impact->has_pending_impulse = false;
}

/* the alignment of an impact's normal with a constraint's */
static inline real impact_constraint_alignment(s_impact const *impact, s_havok_component_element48 const *constraint)
{
	return dot3f(&impact->normal, &constraint->normal);
}

/* updates an impact from its constraints: position, normal, tangent velocity and peak speed */
// @retail 0x228770
void impact_update(
	long impact_index,
	s_impact *impact)
{
	s_havok_component *component = havok_component_get(impact->component_a);
	long rigid_body_index_a;
	long rigid_body_index_b;
	vector3f normal;
	point3f position;

	impact_rigid_body_indices_get(impact, impact_index, &rigid_body_index_a, &rigid_body_index_b);
	if (impact->ground_contact_index != NONE)
	{
		impact_type_update(impact_index, rigid_body_index_a, rigid_body_index_b, impact);
		impact_update_sounds_and_effects(impact_index, rigid_body_index_a, rigid_body_index_b, impact);
		return;
	}

	{
		transform4x3f matrix;

		component->rigid_body_matrix_get(rigid_body_index_a, &matrix);
		matrix4x3_map_contact_point(&matrix, &impact->local_position_a, &impact->position);
		if (impact->component_b != NONE)
		{
			point3f position_b;
			vector3f delta;

			havok_component_get(impact->component_b)->rigid_body_matrix_get(rigid_body_index_b, &matrix);
			matrix4x3_map_contact_point(&matrix, &impact->local_position_b, &position_b);
			vector3d_from_points3d(&impact->position, &position_b, &delta);
			vector3f_add_scaled((vector3f const *)&impact->position, &delta, 0.5f, (vector3f *)&impact->position);
		}
	}
	normal = *g_real_math_zero_vector3d;
	impact->tangential_speed = 0.0f;
	impact->contact_impulse = 0.0f;
	position = *g_real_math_origin3d;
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
		for (i = 0; i < component->contacts.size; i++)
		{
			s_havok_component_element48 *constraint = &component->contacts.data[i];

			if (constraint->impact_index == impact_index)
			{
				vector3f delta;
				real distance_squared;

				vector3d_from_points3d(&impact->position, &constraint->position, &delta);
				distance_squared = delta.i * delta.i;
				distance_squared += delta.k * delta.k;
				distance_squared += delta.j * delta.j;
				bool keep = distance_squared < 0.25f ||
					(distance_squared < 16.0f && impact_constraint_alignment(impact, constraint) > g_impact_matching_normal_cosine);
				if (keep)
				{
					impact->contact_impulse = MAX(constraint->impulse * mass_ratio, impact->contact_impulse);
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
		if (game_time_clock_tick_count() - component->last_impact_time < game_seconds_to_ticks_round(0.35f))
		{
			impact->contact_impulse += component->recent_impact_speed;
		}
	}
	if (impact->reference_count != 0)
	{
		vector3f velocity;
		real speed_squared;

		impact->normal = normal;
		vector3f_normalize_or_default(&impact->normal, g_real_math_up3d);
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
			vector3d_from_points3d((point3f const *)&scaled_normal, (point3f const *)&velocity_a, &impact->motion_direction);
			impact->tangential_speed = vector3f_normalize_get_length(&impact->motion_direction);
			if (impact->tangential_speed == 0.0f)
			{
				impact->motion_direction = *g_real_math_up3d;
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
		if (impact->peak_speed_age_ticks >= 3)
		{
			impact->peak_speed_squared = 0.0f;
			impact->peak_speed_age_ticks = 0;
		}
		if (speed_squared > impact->peak_speed_squared)
		{
			impact->peak_speed_squared = speed_squared;
			impact->peak_speed_age_ticks = 0;
		}
		impact->peak_speed_age_ticks++;
		impact_type_update(impact_index, rigid_body_index_a, rigid_body_index_b, impact);
		impact_update_sounds_and_effects(impact_index, rigid_body_index_a, rigid_body_index_b, impact);
	}
}

// Finds or creates impacts for eligible shape contacts on an active component and links them to the contacts.
// @retail 0x226a60
void impact_bind_shape_contacts(
	long component_index)
{
	s_havok_component *component = havok_component_get(component_index);

	if (TEST_FIELD_BIT(component->uses_physics_model) && havok_component_any_rigid_body_active(component))
	{
		byte *definition = impact_tag_get(impact_object_header_get(component->object_index)->object->definition_index);
		byte *model = impact_tag_get(*(long *)(definition + 0x38));
		byte *physics_model = impact_tag_get(*(long *)(model + 0x24));
		long i;

		for (i = 0; i < component->constraints.size; i++)
		{
			if (component->constraints.data[i].impact_index == NONE)
			{
				s_havok_component_element0c *contact = &component->constraints.data[i];
				s_physics_model_shape_key shape;
				long element_size;
				s_impact_tag_block *block;
				byte *element = NULL;
				short material_index;

				shape = physics_model_shape_key_make(contact->constraint_type, contact->definition_index);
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
						impact_data_set(&data, false, component_index, rigid_body_index_a, *(c_surface_material_index const *)&material->material_a,
							rigid_body_index_b != NONE ? component_index : NONE, rigid_body_index_b, *(c_surface_material_index const *)&material->material_b,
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

							component->constraints.data[i].impact_index = impact_index;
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

/* the havok component the constraint update reached (g_impact_component_iterator) */
struct s_impact_component_iterator
{
	s_havok_component *component;
	s_record_pool_iterator iterator;
};

s_impact_component_iterator g_impact_component_iterator;

/* steps g_impact_component_iterator's iterator to the next havok component and stores it; false past the last
   one (impacts_assign_component_contacts's walk: the component's address in its own local, the result assigned
   last in each arm and stored once at the join) */
static __forceinline bool impact_component_iterator_next(s_impact_component_iterator *iterator)
{
	s_record_pool *data = iterator->iterator.data;
	long index = data_next_absolute_index_inlined(data, iterator->iterator.index + 1);
	s_havok_component *component;

	if (index != NONE)
	{
		s_havok_component *address = (s_havok_component *)(data->data + data->size * index);
		iterator->iterator.index = index;
		iterator->iterator.datum_index = (*(short *)address << 16) | index;
		component = address;
	}
	else
	{
		iterator->iterator.index = data->maximum_count;
		iterator->iterator.datum_index = NONE;
		component = NULL;
	}
	iterator->component = component;
	return component != NULL;
}

// Scans a batch of components and assigns impacts to unbound constraints and shape contacts.
// @retail 0x226ce0
void impacts_assign_component_contacts(void)
{
	long count = 0;

	if (!data_datum_iterator_next((s_data_datum_iterator *)&g_impact_component_iterator))
	{
		g_impact_component_iterator.iterator.data = g_havok_components;
		g_impact_component_iterator.iterator.index = NONE;
		g_impact_component_iterator.iterator.datum_index = NONE;
	}
	do
	{
		if (!impact_component_iterator_next(&g_impact_component_iterator))
		{
			break;
		}
		s_havok_component *component = g_impact_component_iterator.component;
		if (havok_component_any_rigid_body_active(component) &&
			(component->impact_list_index == NONE ? 0 : impact_array_get(component->impact_list_index)->count) < 15)
		{
			long i;

			for (i = 0; i < component->contacts.size; i++)
			{
				s_havok_component_element48 *constraint = &component->contacts.data[i];
				long component_index = g_impact_component_iterator.iterator.datum_index;

				if (constraint->impact_index == NONE)
				{
					s_havok_component *component_b = constraint->component_b != NONE ? havok_component_get(constraint->component_b) : NULL;
					s_impact_data data;
					long impact_index;

					impact_data_set(&data, false, component_index, constraint->rigid_body_index_a,
						c_surface_material_index(constraint->material_a), constraint->component_b,
						constraint->rigid_body_index_b, c_surface_material_index(constraint->material_b),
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
						s_impact *impact = impact_get(impact_index);

						constraint->impact_index = impact_index;
						impact->reference_count++;
					}
				}
			}
		}
		impact_bind_shape_contacts(g_impact_component_iterator.iterator.datum_index);
		count++;
	} while (count <= 0x20);
}

// Moves compatible constraints between nearby impacts on a component and refreshes the affected impacts.
// @retail 0x226f80
void impacts_merge_nearby(void)
{
	s_impact_iterator iterator;

	iterator.iterator.data = g_impacts;
	iterator.iterator.index = NONE;
	while ((iterator.impact = (s_impact *)data_iterator_next_inlined(&iterator.iterator)) != NULL)
	{
		s_impact *impact = iterator.impact;
		long impact_index = iterator.iterator.datum_index;
		s_havok_component *component = havok_component_get(impact->component_a);
		bool has_sounds = impact_has_sounds_or_effects(impact);
		bool merged = false;
		long i;

		for (i = 0; i < (component->impact_list_index == NONE ? 0 : impact_array_get(component->impact_list_index)->count); i++)
		{
			long other_index = impact_array_get(component->impact_list_index)->impacts[i];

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

						for (j = 0; j < component->contacts.size; j++)
						{
							s_havok_component_element48 *constraint = &component->contacts.data[j];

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
							impact_update(other_index, other);
						}
					}
				}
			}
		}
		if (merged)
		{
			impact_update(impact_index, impact);
		}
	}
}

// Sorts live impacts by priority, records each rank and tracks the last entry for possible removal.
// @retail 0x227280
void impacts_sort_by_priority(void)
{
	s_record_pool_iterator iterator;
	long count = 0;
	long i;

	iterator.data = g_impacts;
	iterator.index = NONE;
	while (data_iterator_next_inlined(&iterator))
	{
		g_impacts_by_priority[count++] = iterator.datum_index;
	}
	if (count > 1)
	{
		c_array_sorter sorter;

		sorter.sort_4byte(g_impacts_by_priority, count, (t_sort_4byte_compare_function)impact_sort_compare, NULL);
	}
	for (i = 0; i < count; i++)
	{
		impact_get(g_impacts_by_priority[i])->sort_index = (char)i;
	}
	if (count > 0)
	{
		g_impact_lowest_sorted_position = count - 1;
	}
	else
	{
		g_impact_lowest_sorted_position = NONE;
	}
}

// @retail 0x2268e0
void impacts_update(void)
{
	s_impact_iterator iterator;

	impacts_assign_component_contacts();
	iterator.iterator.data = g_impacts;
	iterator.iterator.index = NONE;
	while ((iterator.impact = (s_impact *)data_iterator_next_inlined(&iterator.iterator)) != NULL)
	{
		s_impact *impact = iterator.impact;
		long impact_index = iterator.iterator.datum_index;
		s_havok_component *component = havok_component_get(impact->component_a);

		if (impact->reference_count != 0 && havok_component_any_rigid_body_active(component))
		{
			impact->age = 0;
			impact_update(impact_index, impact);
		}
		else
		{
			impact->age = MIN(impact->age + 1, 0x7e);
			if (!impact_has_sounds_or_effects(impact) &&
				(impact->time == NONE || game_time_clock_tick_count() - impact->time > game_seconds_to_ticks_round(0.2f)) ||
				impact->age * g_game_time_globals->rate >= 0.2f)
			{
				impact_delete(impact_index);
				continue;
			}
		}
		impact->priority = impact_distance_squared_to_nearest_player(&impact->position, impact->type);
		if (impact_has_sounds_or_effects(impact))
		{
			impact->priority *= 1.5f;
		}
	}
	impacts_merge_nearby();
	impacts_sort_by_priority();
}

/* ---- where an impact's sound plays ---- */

extern vector3f *g_real_math_zero_vector3d;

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
	if ((char)component->maximum_body_level <= 3 && havok_component_main_body_index((s_small_index const *)component) != NONE)
	{
		hkRigidBody *rigid_body = component->rigid_bodies.data[havok_component_main_body_index((s_small_index const *)component)].rigid_body;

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
void impact_sound_location_get(s_impact const *impact, s_impact_sound_location *source_location, real *scale)
{
	s_havok_component *component = havok_component_get(impact->component_a);
	s_impact_object *object = impact_object_header_get(component->object_index)->object;
	real value = impact->playback_mode == 3 ? impact->rolling_level : impact->sliding_level;

	if (impact->is_shared_sound)
	{
		s_object_marker marker;

		if (object_find_markers(component->object_index, 0x60005bd, &marker, 1, false) == 1)
		{
			source_location->position = marker.matrix.position;
		}
		else
		{
			object_get_world_position(component->object_index, &source_location->position);
		}
	}
	else
	{
		source_location->position = impact->position;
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
					source_location->position = center_a;
					has_a = true;
				}
				if (impact_component_center_get(component_b, &center_b))
				{
					source_location->position = center_b;
					has_b = true;
				}
				if (has_a && has_b)
				{
					point3f_midpoint(&center_a, &center_b, &source_location->position);
				}
			}
			else
			{
				impact_component_center_get(component, &source_location->position);
			}
		}
	}

	source_location->normal = vector3d_compress(&impact->motion_direction);
	source_location->velocity = *g_real_math_zero_vector3d;
	source_location->location = object->location;
	*scale = PIN(value, 0.0f, 1.0f);
}
