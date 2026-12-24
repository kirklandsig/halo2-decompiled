// @flags /O2 /arch:SSE /Gr
/* Weapons, equipment and garbage share the item object type. A unit can carry or stow an item.
   Loose items can spin, bounce, settle on a surface or detonate after a delay. */

#include "base_definitions.h"
#include "globals.h"
#include "object_markers.h"
#include "object_iterator.h"
#include "sound_sources.h"
#include "vector_products.h"
#include "vector_scale.h"
#include "bit_vector.h"
#include "normalize3d.h"
#include "object_tag_definitions.h"
#include "axis_rotation.h"
#include "collision_test_points.h"
#include "game_time_step.h"

struct s_object_axes
{
	vector3f forward;
	vector3f up;
};

struct s_object_velocities
{
	vector3f linear;
	vector3f angular;
};

/* The first 0x12c bytes are common to all objects. Bit 8 of flags marks an object in the
   level's clusters, where the game checks the item's motion and support. */
struct s_item_object
{
	long definition_index;
	union
	{
		dword flags;
		struct { dword : 7; dword is_removed_from_world : 1; };
	};
	byte unknown008[0x14 - 8];
	long parent_index;
	byte unknown018[0x28 - 0x18];
	s_location location;
	byte unknown030[0x64 - 0x30];
	point3f position;
	s_object_axes axes;
	s_object_velocities velocities;
	byte unknown0a0[0xc1 - 0xa0];
	byte physics_state_flags;
	short owner_team;
	long damage_player_index;
	long owner_object_index;
	byte unknown0cc[0x112 - 0xcc];
	short node_orientations_offset;
	byte unknown114[0x12c - 0x114];
};

/* A surface belongs to the level itself when instance_index is NONE. For a breakable surface,
   plane_index selects the bit that tells whether the surface is still intact. */
struct s_item_surface
{
	short bsp_index;
	short instance_index;
	short surface_index;
	byte surface_flags;
	byte plane_index;
};

/* The contact point stays in the supporting node's coordinates so the item can follow the node. */
struct s_item_support
{
	long object_index;
	point3f point;
};

/* The sine and cosine describe one tick of rotation about the spin axis. */
struct s_item_spin
{
	vector3f axis;
	real sine;
	real cosine;
};

/* Item flag 5 marks a rest on level geometry and flag 6 marks a rest on another object.
   The impact count tracks consecutive slow bounces before the next contact. */
struct s_item_rest
{
	s_item_surface surface;
	byte unknown8[2];
	byte slow_impact_count;
	byte support_node_index;
	s_item_support support;
};

/* A stowed item still belongs to its carrier. The weapon flags at offset 0x16c tell the
   game whether a weapon counts as an objective. */
struct s_item_data
{
	union
	{
		byte flag_byte;
		word flags;
		struct
		{
			word is_carried : 1;
			word is_stowed : 1;
			word was_picked_up : 1;
			word is_held_by_player : 1;
			word is_spinning : 1;
			word rests_on_structure : 1;
			word rests_on_object : 1;
			word does_not_accelerate : 1;
			word : 8;
		};
	};
	short detonation_ticks;
	s_item_rest rest;
	long ignore_object_index;
	long creation_time;
	long unit_index;
	s_item_spin spin;
	word flag16c_0 : 1;
	word flag16c_1 : 1;
	word flag16c_2 : 1;
	word flag16c_3 : 1;
	word flag16c_4 : 1;
	word flag16c_5 : 1;
	word is_objective : 1;
	word flag16c_7 : 1;
	word : 8;
};

struct s_item
{
	s_item_object object;
	s_item_data item;
};

struct s_item_header
{
	byte unknown00[3];
	byte type;
	byte unknown04[4];
	s_item *item;
};

struct s_item_unit
{
	byte unknown000[0x13c];
	long player_index;
};

#define ITEM_GET(index) (((s_item_header *)g_object_headers->data)[(index) & 0xffff].item)

/* A missing named marker returns false even though object_find_markers supplies the first node's
   transform as a fallback. */
static inline bool item_marker_get(long item_index, long marker_name, s_object_marker *marker)
{
	return object_find_markers(item_index, marker_name, marker, 1, false) != 0;
}

void __stdcall object_set_physics_at_rest(long object_index, bool disable);
point3f *object_get_world_position(long object_index, point3f *result);

// Waking clears the slow impact count and the flag for level geometry. The flag for support
// by another object stays unchanged.
// @retail 0x10c850
void item_wake_from_rest(long item_index)
{
	s_item *item = ITEM_GET(item_index);

	object_set_physics_at_rest(item_index, false);
	item->item.rest.slow_impact_count = 0;
	word_flags_set(&item->item.flags, 5, false);
}

// A hidden weapon still counts as held in hand until the carrier stows or drops it.
// @retail 0x10cf50
bool item_is_held_in_hand(long item_index)
{
	bool result = false;
	s_item *item = ITEM_GET(item_index);

	if (TEST_FIELD_BIT(item->item.is_carried) && !TEST_FIELD_BIT(item->item.is_stowed))
		result = true;
	return result;
}

// Objective markers follow the carrier's head while the item is carried and the item itself when loose.
// @retail 0x10da60
void item_get_carried_position(long item_index, point3f *position)
{
	s_item *item = ITEM_GET(item_index);

	if (TEST_FIELD_BIT(item->item.is_carried))
	{
		s_object_marker marker;

		object_find_markers(item->item.unit_index, 0x4000095, &marker, 1, false);
		*position = marker.matrix.position;
	}
	else
	{
		object_get_world_position(item_index, position);
	}
}

/* Normalize in place and return the old length. Lengths below 0.0001 return zero
   and leave the vector unchanged. */
static inline real item_axis_normalize(vector3f *v)
{
	real length = (real)sqrt(v->i * v->i + v->j * v->j + v->k * v->k);

	if (fabs(length) < 0.0001f)
	{
		length = 0.0f;
	}
	else
	{
		vector3f_scale_in_place(v, 1.0f / length);
	}
	return length;
}

// Convert angular velocity in radians per second to one tick of rotation. Spin stops when the
// item rests or its angular speed falls to 0.001 or less.
// @retail 0x10d5f0
void item_update_spin(long item_index)
{
	s_item *item = ITEM_GET(item_index);
	vector3f axis = item->object.velocities.angular;
	real length = item_axis_normalize(&axis);

	/* Both branches store the flag before the rotation data to match the original's code. */
	if (length > 0.001f && !(item->object.physics_state_flags & 1))
	{
		real angle = length * g_game_time_globals->rate;

		item->item.is_spinning = true;
		vector3f *spin_axis = &item->item.spin.axis;
		*spin_axis = axis;
		item->item.spin.sine = (real)sin(angle);
		item->item.spin.cosine = (real)cos(angle);
	}
	else
	{
		item->item.is_spinning = false;
		real *sine = &item->item.spin.sine;
		*sine = 0.0f;
		item->item.spin.cosine = 1.0f;
	}
}

/* In this view of the line trace, surface_index identifies the geometry instance and
   material_index identifies the surface within it. */
struct s_collision_test_result
{
	long type;
	byte unknown04[0x24 - 4];
	short surface_type_index;
	byte unknown26[0x3c - 0x26];
	short surface_index;
	byte unknown3e[0x50 - 0x3e];
	short material_index;
	byte unknown52[0x58 - 0x52];
	byte surface_flags;
	byte support_bit_index;
	byte unknown5a[2];
};

bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_test_result *result);
extern vector3f *g_real_math_down3d;

// After a change of level geometry, trace 0.1 world units down from a resting item.
// Wake it if neither the level nor a geometry instance supports it there.
// @retail 0x10b190
void __stdcall item_on_structure_loaded(long item_index)
{
	s_item *item = ITEM_GET(item_index);

	if (item->object.parent_index == NONE && (item->object.physics_state_flags & 1) && TEST_FIELD_BIT(item->item.rests_on_structure) && item->item.rest.surface.bsp_index != g_scenario_loaded_structure)
	{
		vector3f vector;
		s_collision_test_result collision;

		vector.i = g_real_math_down3d->i * 0.1f;
		vector.j = g_real_math_down3d->j * 0.1f;
		vector.k = g_real_math_down3d->k * 0.1f;
		collision.surface_type_index = NONE;
		if (collision_trace_line(0x24909c0d, &item->object.position, &vector, item->item.ignore_object_index, NONE, &collision) &&
			(collision.type == 1 || collision.type == 3))
		{
			item->item.rest.surface.bsp_index = g_scenario_loaded_structure;
			item->item.rest.surface.instance_index = collision.surface_index;
			item->item.rest.surface.surface_index = collision.material_index;
			item->item.rest.surface.surface_flags = collision.surface_flags;
			item->item.rest.surface.plane_index = collision.support_bit_index;
		}
		else
		{
			item_wake_from_rest(item_index);
		}
	}
}

void item_update_scale(long item_index);

// New items start without a carrier or spin. Their age starts at the current game tick.
// @retail 0x10b2c0
bool __stdcall item_create(long item_index, long a, long b)
{
	s_item *item = ITEM_GET(item_index);

	ITEM_GET(item_index)->object.flags |= 0x1000;
	item->item.spin.sine = 0.0f;
	item->item.spin.cosine = 1.0f;
	item->item.ignore_object_index = NONE;
	item->item.unit_index = NONE;
	item->item.spin.axis = *g_real_math_up3d;
	ITEM_GET(item_index)->item.creation_time = g_game_time_globals->game_time;
	item_update_scale(item_index);
	return true;
}

/* The size in g_object_type_item includes the common object data. The game runs the base
   object callbacks before the item callbacks. */
struct s_item_type_definition
{
	char const *name;
	dword group_tag;
	short datum_size;
	short unknown0a;
	long unknown0c;
	void *functions[29];
	void *types[2];
	byte unknown8c[0xc8 - 0x8c];
};

void callback_empty();
bool __stdcall item_advance_tick(long object_index);
struct s_object_base_type_definition;
extern s_object_base_type_definition g_object_type_base;

s_item_type_definition g_object_type_item =
{
	"item",
	'item',
	0x16c,
	NONE,
	NONE,
	{
		(void *)callback_empty, (void *)callback_empty, (void *)callback_empty, (void *)callback_empty,
		(void *)item_on_structure_loaded, NULL, NULL, (void *)item_create,
		NULL, NULL, NULL, NULL,
		(void *)item_advance_tick
	},
	{ &g_object_type_base, &g_object_type_item }
};

void object_change_scale(long object_index, real scale, real seconds);

struct s_item_definition
{
	byte unknown000[0xbc];
	union
	{
		dword flags;
		struct
		{
			dword flag0 : 1;
			dword detonates_on_impulse : 1;
			dword flag2 : 1;
			dword flag3 : 1;
			dword flag4 : 1;
			dword hides_attached_items : 1;
			dword : 26;
		};
	};
	byte unknown0c0[4];
	real scale_multiplayer;
	real scale;
	byte unknown0cc[0x114 - 0xcc];
	real delay_lower;
	real delay_upper;
	byte unknown11c[4];
	long effect_tag_index;
};

// Carried items keep scale 1. A loose item uses its game mode's scale, limited to 0.5 through 3.
// A nonpositive setting also gives scale 1.
// @retail 0x10dad0
void item_update_scale(long item_index)
{
	s_item *item = ITEM_GET(item_index);
	real scale = 1.0f;

	if (!TEST_FIELD_BIT(item->item.is_carried))
	{
		s_item_definition *definition = (s_item_definition *)g_tag_instances[item->object.definition_index & 0xffff].bytes;
		real value = g_current_game_options->state == 2 ? definition->scale_multiplayer : definition->scale;

		if (value > 0.0f)
			scale = value < 0.5f ? 0.5f : (value > 3.0f ? 3.0f : value);
	}
	object_change_scale(item_index, scale, 0.0f);
}

/* Mask 0x1c selects weapons, equipment and garbage from the object table. */
PRIVATE inline void item_iterator_new(s_object_table_cursor *iterator)
{
	iterator->signature = 0x86868686;
	iterator->type_mask = 0x1c;
	iterator->flags = 1;
	iterator->index = 0;
	iterator->object_index = NONE;
}

// Find the first item with a running detonation timer. On failure the caller's index stays unchanged.
// @retail 0x10ca00
bool __stdcall items_find_detonating(long *item_index)
{
	struct
	{
		s_item *item;
		s_object_table_cursor iterator;
	} iteration;

	bool result = false;

	item_iterator_new(&iteration.iterator);
	while ((iteration.item = (s_item *)object_advance_walk(&iteration.iterator)) != NULL)
	{
		if (iteration.item->item.detonation_ticks > 0)
		{
			*item_index = iteration.iterator.object_index;
			result = true;
			break;
		}
	}
	return result;
}

void game_engine_update_objective_holder(long object_index);

static inline bool item_held_by_player(long item_index)
{
	s_item *item = ITEM_GET(item_index);
	bool result = false;
	if (TEST_FIELD_BIT(item->item.is_carried))
		result = ((s_item_unit *)ITEM_GET(item->item.unit_index))->player_index != NONE;
	return result;
}

// A player's stowed items still count as carried. For an objective weapon the game also tracks
// which player controls the carrier.
// @retail 0x10ccc0
void item_update_held_by_player(long item_index)
{
	bool held_by_player = item_held_by_player(item_index);
	s_item *item = ITEM_GET(item_index);

	if (held_by_player)
		item->item.is_held_by_player = true;
	else
		item->item.is_held_by_player = false;
	if (((1 << ((s_item_header *)g_object_headers->data)[item_index & 0xffff].type) & 4) && TEST_FIELD_BIT(item->item.is_objective))
		game_engine_update_objective_holder(item_index);
}

#include "effects.h"
#include "slot_handler.h"
static __forceinline long real_to_long(real value);

/* This is the inline form of random_real_between using the game's deterministic seed. */
inline real item_real_random_range(real lower, real upper)
{
	dword *seed = &g_random_seeds->deterministic_seed;
	*seed = *seed * 0x19660d + 0x3c6ef35f;
	return ((upper - lower) * ((real)(*seed >> 16) * (1.0f / 65535.0f)) + lower);
}

// Start the countdown effect and convert a random delay from seconds to ticks.
// Further hits leave a running countdown alone.
// @retail 0x10d4e0
void item_start_detonation(long item_index)
{
	s_item *item = ITEM_GET(item_index);
	s_item_definition *definition = (s_item_definition *)g_tag_instances[item->object.definition_index & 0xffff].bytes;

	if (item->item.detonation_ticks == 0)
	{
		real delay = item_real_random_range(definition->delay_lower, definition->delay_upper);
		s_item *owner_item = ITEM_GET(item_index);
		s_effect_owner owner;

		owner.object_index = owner_item->object.owner_object_index;
		owner.player_index = owner_item->object.damage_player_index;
		owner.team = owner_item->object.owner_team;
		effect_start_at_object_position(item_index, &owner, 0.0f, definition->effect_tag_index, 0.0f, NULL, NULL);
		item->item.detonation_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second * delay);
	}
}

void object_detach_from_parent(long object_index);
void __stdcall object_relink_attached_lights(long object_index, long a, long b, long c, bool d);
void object_refresh_cluster_record(long object_index);
void object_make_inactive(long object_index);
void __stdcall object_remove_from_clusters(long object_index);
void object_make_active(long object_index);
bool object_root_is_in_clusters(long object_index);

struct s_predicted_resource_block;
struct s_object_list;
extern s_object_list *g_object_globals;
bool predicted_resources_request(s_predicted_resource_block const *block, short mode);
void __stdcall object_add_to_clusters(long object_index, long unknown);

// Taking out a stowed item requests its resources and restores its links to clusters and lights.
// @retail 0x10cdf0
void item_take_out_of_inventory(long object_index)
{
	s_item *item = ITEM_GET(object_index);
	if (item->object.definition_index != NONE)
		predicted_resources_request((s_predicted_resource_block *)(g_tag_instances[item->object.definition_index & 0xffff].bytes + 0xb4), 1);
	item->item.is_stowed = false;
	item = ITEM_GET(object_index);
	item->object.flags &= ~0x80;
	if (!(bool)((item->object.flags >> 8) & 1) && g_object_globals && *(byte *)g_object_globals)
		object_add_to_clusters(object_index, 0);
	item = ITEM_GET(object_index);
	if (*(byte *)&item->object.flags & 1)
	{
		item->object.flags &= ~1;
		if (object_root_is_in_clusters(object_index))
			object_relink_attached_lights(object_index, 0, 1, 0, false);
		object_refresh_cluster_record(object_index);
	}
}

/* Stowing detaches and hides the item and removes it from the level's clusters.
   The unit keeps ownership while the item is out of the world. */
// @retail 0x10cd50
void item_put_in_inventory(long item_index)
{
	s_item *item = ITEM_GET(item_index);

	if (item->object.parent_index != NONE)
		object_detach_from_parent(item_index);
	item->item.flag_byte |= 2;
	item = ITEM_GET(item_index);
	if (!(item->object.flags & 1))
	{
		if (object_root_is_in_clusters(item_index))
			object_relink_attached_lights(item_index, 1, 0, 0, false);
		item->object.flags |= 1;
		object_refresh_cluster_record(item_index);
	}
	item = ITEM_GET(item_index);
	object_make_inactive(item_index);
	if ((bool)((item->object.flags >> 8) & 1))
		object_remove_from_clusters(item_index);
	item->object.flags |= 0x80;
	object_make_active(item_index);
}

struct s_slot_entry_list;
extern s_slot_entry_list *g_structure_collision_bsp;
struct s_bsp3d;
plane3f *bsp3d_get_plane(s_bsp3d const *bsp, long plane_index, plane3f *plane);
real vector3f_normalize_get_length(vector3f *vector);
void object_set_position_and_axes(long object_index, point3f const *position, vector3f const *forward,
	vector3f const *up, s_location const *location, bool flag);

/* Computing j and k before writing the cross product lets either input double as the result. */
static inline void item_cross_product(vector3f const *a, vector3f const *b, vector3f *result)
{
	real k = a->i * b->j - a->j * b->i;
	real j = a->k * b->i - a->i * b->k;

	result->i = a->j * b->k - a->k * b->j;
	result->j = j;
	result->k = k;
}

// Definition bit 0 keeps a loose item upright. Project its heading onto the horizontal plane
// and use world forward if the old heading was vertical.
// @retail 0x10b360
void item_stand_upright(long object_index)
{
	s_item *item = ITEM_GET(object_index);
	byte *definition = g_tag_instances[item->object.definition_index & 0xffff].bytes;
	if (item->object.parent_index == NONE && !TEST_FIELD_BIT(item->object.is_removed_from_world) &&
		(definition[0xbc] & 1) && !(fabs(item->object.axes.up.k - 1.0f) < 0.0001f))
	{
		item->object.axes.up = *g_real_math_up3d;
		vector3f *up = &item->object.axes.up;
		vector3f *forward = &item->object.axes.forward;
		vector3f side;
		item_cross_product(&item->object.axes.up, &item->object.axes.forward, &side);
		item_cross_product(&side, up, forward);
		if (vector3f_normalize_get_length(forward) == 0.0f)
			*forward = *g_real_math_forward3d;
		object_set_position_and_axes(object_index, &item->object.position, forward, up, &item->object.location, false);
	}
}

vector3f *random_unit_vector(dword *seed, vector3f *result);
struct s_location;
void __stdcall object_change_velocities_and_wake(long object_index, vector3f const *linear_velocity,
	vector3f const *angular_velocity);

struct s_item_collision_surface
{
	short plane_index;
	byte unknown02[4];
	short material_index;
};

struct s_item_collision_data
{
	byte unknown00[0x2c];
	s_item_collision_surface *surfaces;
};

struct s_item_collision_instance
{
	transform4x3f matrix;
	short section_index;
	byte unknown36[0x58 - 0x36];
};

struct s_item_collision_bsp
{
	byte unknown000[0x13c];
	byte *sections;
	byte unknown140[4];
	s_item_collision_instance *instances;
};

/* Level planes already use world coordinates. An instance's plane needs its rotation, scale
   and translation before the item can measure its distance from the surface. */
static __forceinline void item_get_support_plane(s_item &item, plane3f &plane)
{
	short instance_index = item.item.rest.surface.instance_index;
	if (instance_index == NONE)
	{
		s_item_collision_data *collision = (s_item_collision_data *)g_structure_collision_bsp;
		bsp3d_get_plane((s_bsp3d *)collision, collision->surfaces[item.item.rest.surface.surface_index].plane_index, &plane);
	}
	else
	{
		s_item_collision_bsp *bsp = (s_item_collision_bsp *)g_loaded_level_section;
		s_item_collision_instance const &instance = bsp->instances[instance_index];
		s_item_collision_data *collision = (s_item_collision_data *)(bsp->sections + instance.section_index * 0xc8 + 0x70);
		bsp3d_get_plane((s_bsp3d *)collision, collision->surfaces[item.item.rest.surface.surface_index].plane_index, &plane);
		matrix_transform_vector(&instance.matrix, &plane.n, &plane.n);
		plane.d = dot3f((vector3f const *)&instance.matrix.position, &plane.n) + instance.matrix.scale * plane.d;
	}
}

// An impulse adds velocity and random spin to a loose item. Outside multiplayer, trigger_effect
// also starts the countdown for items that detonate on impulse.
// @retail 0x10cf80
void item_apply_impulse(vector3f const *impulse, long item_index, bool trigger_effect)
{
	s_item *item = ITEM_GET(item_index);
	if (TEST_FIELD_BIT(item->item.does_not_accelerate) || item->object.parent_index != NONE || (item->item.flag_byte & 1))
		return;

	if (trigger_effect && g_current_game_options->state != 2)
	{
		s_item_definition *definition = (s_item_definition *)g_tag_instances[item->object.definition_index & 0xffff].bytes;
		if (TEST_FIELD_BIT(definition->detonates_on_impulse))
			item_start_detonation(item_index);
	}

	vector3f spin;
	s_object_marker marker;

	if (TEST_FIELD_BIT(item->item.rests_on_structure))
	{
		if (!(0.0001f > length_sq3f(impulse)))
		{
			// Lift the item clear of its support using a point 0.05 world units above the plane.
			if (item_marker_get(item_index, 0xc0000c1, &marker))
			{
				plane3f plane;
				item_get_support_plane(*item, plane);
				real distance = plane_distance_to_point(&plane, &marker.matrix.position);
				point3f position;
				point_offset_along_vector(&marker.matrix.position, &plane.n, 0.05f - distance, &position);
				object_set_position_and_axes(item_index, &position, NULL, NULL, NULL, false);
			}
			item_wake_from_rest(item_index);
		}
	}
	else
	{
		item_wake_from_rest(item_index);
	}

	real spin_scale;
	if (item->item.ignore_object_index == NONE && (item->object.physics_state_flags & 1) &&
		(TEST_FIELD_BIT(item->item.rests_on_structure) || TEST_FIELD_BIT(item->item.rests_on_object)))
	{
		vector3f axis;
		if (item_marker_get(item_index, 0xc0000c1, &marker))
			axis = marker.matrix.up;
		else
			axis = *g_real_math_up3d;
		spin_scale = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, -1.5707964f, 1.5707964f);
		vector3f_scale(&axis, spin_scale, &spin);
	}
	else
	{
		dword *seed = &g_random_seeds->deterministic_seed;
		// A nearly zero impulse still gives the item a random spin.
		real speed = (real)sqrt((impulse->j * impulse->j + impulse->k * impulse->k) + impulse->i * impulse->i);
		if (speed < 0.0001f)
		{
			*seed = *seed * 0x19660d + 0x3c6ef35f;
			speed = (real)(*seed >> 16) * (1.0f / 65535.0f);
		}
		cross3f(g_real_math_up3d, impulse, &spin);
		if (!(vector3f_normalize_get_length(&spin) > 0.0f))
			random_unit_vector(seed, &spin);
		*seed = *seed * 0x19660d + 0x3c6ef35f;
		spin_scale = (real)(*seed >> 16) * (1.0f / 65535.0f);
		spin_scale *= speed;
		spin_scale *= 1.5707964f;
		vector3f_scale(&spin, spin_scale, &spin);
	}
	{
		vector3f velocity;
		vector3f angular_velocity;
		velocity.i = item->object.velocities.linear.i + impulse->i;
		velocity.j = item->object.velocities.linear.j + impulse->j;
		velocity.k = item->object.velocities.linear.k + impulse->k;
		vector3f_add(&spin, &item->object.velocities.angular, &angular_velocity);
		object_change_velocities_and_wake(item_index, &velocity, &angular_velocity);
	}
	item_update_spin(item_index);
}

struct s_item_impact_definition
{
	byte unknown000[0x1a];
	byte kind;
	byte unknown01b[0x58 - 0x1b];
	long effect_index;
	byte unknown05c[0x100 - 0x5c];
	long sound_index;
};

#include "impacts.h"
struct s_item_impact
{
	long type;
	byte unknown04[4];
	point3f point;
	byte unknown14[8];
	s_location location;
	c_surface_material_index material;
	byte unknown26[2];
	vector3f normal;
	byte unknown34[8];
	long instance_index;
	long object_index;
	byte unknown44[2];
	short node_index;
	byte unknown48[8];
	long surface_index;
	byte unknown54[4];
	byte surface_flags;
	byte plane_index;
	byte unknown5a[2];
};

real vector3f_normalize_or_default(vector3f *v, vector3f const *fallback);
void material_effects_play(long tag_index, long object_index, long index, long variant, c_surface_material_index material,
	point3f const *point, vector3f const *forward, long effect_value, s_location const *location, real scale);
dword vector3d_compress(vector3f const *vector);
long sound_play_at_position(s_sound_position const *position, real scale, long tag_index);

// The impact effect and sound reach full strength at 3 world units per second.
// When two objects collide, the smaller impact sound size selects the material effect.
// @retail 0x10c880
void item_play_impact_effects(long item_index, vector3f const *velocity, s_item_impact const *impact, point3f const *point)
{
	s_item_header *headers = (s_item_header *)g_object_headers->data;
	s_item *item = headers[item_index & 0xffff].item;
	s_item_impact_definition *definition = (s_item_impact_definition *)g_tag_instances[item->object.definition_index & 0xffff].bytes;
	vector3f direction = *velocity;
	real scale = vector3f_normalize_or_default(&direction, g_real_math_down3d) * (1.0f / 3.0f);
	scale = scale < 0.0f ? 0.0f : (scale > 1.0f ? 1.0f : scale);
	long effect_index = definition->effect_index;
	if (effect_index != NONE)
	{
		long kind = definition->kind;
		if (impact->type == 4)
		{
			s_item_impact_definition *other_definition = (s_item_impact_definition *)g_tag_instances[headers[impact->object_index & 0xffff].item->object.definition_index & 0xffff].bytes;
			kind = definition->kind > other_definition->kind ? other_definition->kind : definition->kind;
		}
		material_effects_play(effect_index, item_index, kind + 10, kind, impact->material,
			&impact->point, &impact->normal, (long)&direction, &impact->location, scale);
	}
	if (definition->sound_index != NONE)
	{
		s_sound_position sound;
		sound.position = *point;
		sound.compressed_forward = vector3d_compress(&impact->normal);
		sound.velocity = *g_real_math_zero_vector3d;
		sound.location = item->object.location;
		sound_play_at_position(&sound, scale, definition->sound_index);
	}
}

void object_orientations_from_matrices(long object_index, long a);
bool object_root_is_in_clusters(long object_index);
void __stdcall object_relink_attached_lights(long object_index, long remove, long add, long siblings, bool flags);
void object_refresh_cluster_record(long object_index);
void object_list_update(long object_index, bool add, long delta);
void simulation_object_release_entity(long object_index);
void __stdcall simulation_object_create_entities(long object_index);
bool weapon_has_ammunition(long object_index);
void game_engine_on_objective_picked_up(long object_index, long other_index);
void game_engine_on_objective_dropped(long object_index, long other_index);
void weapon_request_animations(long weapon_index, long unit_index);

// Picking up an item clears its support, removes it from cleanup and releases its simulation entity.
// Passing NONE drops the item and resets its creation time. Both changes update the item's scale
// and tell the game engine who holds an objective weapon.
// @retail 0x10ca80
void item_set_owner_unit(long object_index, long owner_index)
{
    long const *owner_reference = &owner_index;
    s_record_pool *objects = g_object_headers;
    byte *data = objects->data;
    s_item *item = *(s_item **)(data + (object_index & 0xffff) * 12 + 8);
    byte *header = objects->data + (object_index & 0xffff) * 12;
    byte *item_flags = (byte *)item + 0x12c;
    struct s_node_flags { unsigned long : 29; unsigned long dirty : 1; unsigned long : 2; };
    s_node_flags *node_flags = (s_node_flags *)((byte *)item + 4);
    if (*owner_reference != NONE)
    {
        if (TEST_FIELD_BIT(node_flags->dirty) && object_index != NONE &&
            *(short *)((byte *)item + 0x112) != NONE)
        {
            // The repeated test of bit 29 matches the original's code.
            if ((bool)((item->object.flags >> 29) & 1))
                object_orientations_from_matrices(object_index, 0);
            item->object.flags &= ~0x20000000;
        }
        item->item.is_carried = true;
        item->item.was_picked_up = true;
        item->item.unit_index = *owner_reference;
        data = objects->data;
        byte *current = *(byte **)(data + (object_index & 0xffff) * 12 + 8);
        if (current[4] & 1)
        {
            *(dword *)(current + 4) &= ~1;
            if (object_root_is_in_clusters(object_index))
                object_relink_attached_lights(object_index, 0, 1, 0, false);
            object_refresh_cluster_record(object_index);
        }
        item->item.is_stowed = false;
        object_list_update(object_index, false, NONE);
        item->item.rests_on_structure = false;
        item->item.rests_on_object = false;
        item->item.does_not_accelerate = false;
        *(long *)((byte *)item + 0x28) = NONE;
        *(short *)((byte *)item + 0x2c) = NONE;
        *(short *)((byte *)item + 0x2e) = g_scenario_loaded_structure;
        item_update_scale(object_index);
        simulation_object_release_entity(object_index);
        byte type = g_object_headers->data[(object_index & 0xffff) * 12 + 3];
        if ((1 << type) & 4)
        {
            if (TEST_FIELD_BIT(item->item.is_objective))
                game_engine_on_objective_picked_up(object_index, *owner_reference);
            weapon_request_animations(object_index, *owner_reference);
            item_update_held_by_player(object_index);
            return;
        }
    }
    else
    {
        long old_owner = item->item.unit_index;
        if (g_current_game_options->state == 1)
        {
            // Campaign drops get at least 30 seconds before cleanup. A player's weapon with
            // ammunition stays off the list if item flag 8 is clear.
            bool add = true;
            if (TEST_FIELD_BIT(item->item.is_held_by_player) && header[3] == 2 && weapon_has_ammunition(object_index) &&
                !(((byte *)item)[0x12d] & 1))
                add = false;
            object_list_update(object_index, add, real_to_long((real)g_game_time_globals->ticks_per_second * 30.0f));
        }
        data = objects->data;
        s_item *current = *(s_item **)(data + (object_index & 0xffff) * 12 + 8);
        current->item.creation_time = g_game_time_globals->game_time;
        *item_flags &= 0xf6;
        item->item.unit_index = NONE;
        item_update_scale(object_index);
        simulation_object_create_entities(object_index);
        byte type = g_object_headers->data[(object_index & 0xffff) * 12 + 3];
        if (((1 << type) & 4) && TEST_FIELD_BIT(item->item.is_objective) && g_game_engine_table[g_multiplayer_match_state->engine_index])
            game_engine_on_objective_dropped(object_index, old_owner);
    }
    item_update_held_by_player(object_index);
}

#include <math.h>
void matrix4x3_from_position_and_axes(transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up);
void object_move_by_marker(long index, s_object_marker const *old_parent, transform4x3f const *new_parent);
void quaternion_rotate_point(quaternionf const *q, point3f const *v, point3f *out);

// Only an unattached, uncarried item with a ground marker moves or writes to position.
// Align the marker's up axis with facing and move it to origin, or leave it in place if origin is null.
// When supplied, position receives the item's new world position after alignment.
// @retail 0x10d710
void item_align_to_surface(long object_index, vector3f const *facing, point3f const *origin, point3f *position)
{
    s_item *item = ITEM_GET(object_index);
    if (item->object.parent_index == NONE && !(item->item.flag_byte & 1))
    {
        s_object_marker marker;
        if (item_marker_get(object_index, 0xc0000c1, &marker))
        {
            if (!origin) origin = &marker.matrix.position;
            if (!position) position = &marker.matrix.position;
            vector3f up;
            real dot = dot3f(facing, &marker.matrix.up);
            real square = (dot + 1.0f) * 2.0f;
            if (square > 0.0001f)
            {
                real root = (real)sqrt(square);
                quaternionf rotation;
                vector3f axis;
                cross3f(&marker.matrix.up, facing, &axis);
                vector3f_scale(&axis, 1.0f / root, &rotation.vector);
                rotation.scalar = root * 0.5f;
                quaternion_rotate_point(&rotation, (point3f const *)&marker.matrix.forward, (point3f *)&up);
            }
            else
            {
                // Opposite normals give no unique turn axis. Project the old heading onto the surface.
                vector3f side;
                cross3f(facing, &marker.matrix.forward, &side);
                cross3f(&side, facing, &up);
            }
            vector3f_normalize_get_length(&up);
            transform4x3f transform;
            matrix4x3_from_position_and_axes(&transform, origin, &up, facing);
            transform.scale = *(real *)((byte *)item + 0xa0);
            object_move_by_marker(object_index, &marker, &transform);
            *position = item->object.position;
        }
    }
}

void __stdcall object_attach_by_markers(long parent_index, long marker_name, long object_index, long a);

// Bring the weapon out of inventory and join its marker to the unit's marker.
// A unit can hide attached weapons and their lights while keeping them in hand.
// @retail 0x10cec0
void item_attach_to_unit_marker(long weapon_index, long unit_index, long parent_marker_name, long marker_name)
{
    item_take_out_of_inventory(weapon_index);
    object_attach_by_markers(unit_index, parent_marker_name, weapon_index, marker_name);
    byte *unit = (byte *)ITEM_GET(unit_index);
    s_item_definition *definition = (s_item_definition *)g_tag_instances[*(long *)unit & 0xffff].bytes;
    if (TEST_FIELD_BIT(definition->hides_attached_items))
    {
        s_item *item = ITEM_GET(weapon_index);
        if (!(*(byte *)&item->object.flags & 1))
        {
            if (object_root_is_in_clusters(weapon_index)) object_relink_attached_lights(weapon_index, 1, 0, 0, false);
            item->object.flags |= 1;
            object_refresh_cluster_record(weapon_index);
        }
    }
}

#include "physics_globals.h"
#include "matrix_products.h"
struct s_vehicle_ray;
bool __stdcall collision_point_is_inside_solid(long, s_vehicle_ray const *, long, long);
bool object_move_with_platform(long, vector3f *, bool, vector3f *);
bool structure_get_surface_velocity(long, vector3f *);
void object_store_velocities(long, vector3f const *, vector3f const *, bool);
void havok_object_set_velocity(long, void *, void *, bool);
transform4x3f *object_node_transform(long, short);

/* Bit 29 keeps the stored node orientations while physics moves the item. As in
   biped_orientation_flag_set, the game rebuilds them from the node matrices before clearing a set bit. */
static inline void item_node_orientations_set_valid(long object_index, bool valid)
{
	s_item *item = ITEM_GET(object_index);

	if (object_index != NONE && item->object.node_orientations_offset != NONE)
	{
		if (valid)
		{
			bit_vector_set(&item->object.flags, 29, true);
		}
		else
		{
			if (bit_vector_test(&item->object.flags, 29))
				object_orientations_from_matrices(object_index, 0);
			bit_vector_set(&item->object.flags, 29, false);
		}
	}
}

/* The separate helper preserves the last comparison in the original's switch. */
static inline void unreachable_case(void)
{
	__assume(0);
}

/* Move the item with its platform, apply gravity and trace the path of one tick.
   A hit plays the impact effects and either leaves the item on its support or makes it bounce.
   A spinning item at rest turns about its ground marker when it has one. */
// @retail 0x10b850
void __stdcall item_update_motion(long object_index)
{
	s_item *item = ITEM_GET(object_index);
	s_item_definition *definition = (s_item_definition *)g_tag_instances[item->object.definition_index & 0xffff].bytes;

	bool in_motion = bit_vector_test(&item->object.flags, 8);
	if (in_motion)
	{
		bool orientations_valid = bit_vector_test(&ITEM_GET(object_index)->object.flags, 29);
		if (!orientations_valid)
			item_node_orientations_set_valid(object_index, true);
		item_stand_upright(object_index);
		if (!field_bit_test(item->object.physics_state_flags, 0))
		{
			real seconds = component_time_step();
			vector3f carrier_delta;
			vector3f velocity;
			vector3f angular_velocity;
			point3f end_point;
			bool came_to_rest = false;
			vector3f relative_velocity = item->object.velocities.linear;
			s_item_impact collision;

			bool carried = object_move_with_platform(object_index, &carrier_delta, true, &relative_velocity);
			velocity = item->object.velocities.linear;
			angular_velocity = item->object.velocities.angular;
			bool no_gravity = bit_vector_test(&definition->flags, 2);
			if (!no_gravity)
			{
				velocity.k -= physics_gravity_get() * seconds;
				relative_velocity.k -= physics_gravity_get() * seconds;
			}
			point_offset_along_vector(&item->object.position, &velocity, seconds, &end_point);
			bool moved = true;
			if (collision_test_points(0x24909c0d, &item->object.position, &end_point, item->item.ignore_object_index, NONE,
				(s_collision_test_result *)&collision))
			{
				// A hit is slow below 1.5 world units per second into the surface.
				bool flat = collision.normal.k > 0.7071f;
				bool slow = -dot3f(&collision.normal, &relative_velocity) < 1.5f;
				bool can_rest = false;

				vector3f_add_scaled((vector3f *)&end_point, &collision.normal, 0.05f, (vector3f *)&end_point);
				item_play_impact_effects(object_index, &velocity, &collision, &end_point);
				switch (collision.type)
				{
				case 1:
				case 3:
					can_rest = true;
					break;
				case 4:
					{
						s_item_header *header = &((s_item_header *)g_object_headers->data)[collision.object_index & 0xffff];

						// Scenery, machines, controls and light fixtures
						// can support items regardless of their tag flags.
						// Other objects need the carries_objects flag.
						if ((1 << header->type) & 0x3c0)
						{
							can_rest = true;
						}
						else
						{
							s_item *other = header->item;
							s_object_definition *other_definition = (s_object_definition *)g_tag_instances[other->object.definition_index & 0xffff].bytes;

							can_rest = field_bit_test(other_definition->flags, 6);
						}
					}
					break;
				}
				// A slow hit can settle on a flat support at once. After four slow
				// bounces the next slow hit ignores slope and support.
				// Surface bit 5 always prevents rest.
				if (((can_rest && flat && slow) || (slow && item->item.rest.slow_impact_count >= 4)) && !(collision.surface_flags & 0x20))
				{
					item->item.rest.slow_impact_count = 0;
					end_point = collision.point;
					item_align_to_surface(object_index, &collision.normal, &collision.point, &end_point);
					velocity = *g_real_math_zero_vector3d;
					moved = false;
					vector3f_scale(&collision.normal, dot3f(&angular_velocity, &collision.normal), &angular_velocity);
					item->item.spin.axis = collision.normal;
					came_to_rest = true;
					object_set_physics_at_rest(object_index, true);
					switch (collision.type)
					{
					case 1:
					case 3:
						word_flags_set(&item->item.flags, 5, true);
						word_flags_set(&item->item.flags, 6, false);
						item->item.rest.surface.bsp_index = g_scenario_loaded_structure;
						item->item.rest.surface.instance_index = (short)collision.instance_index;
						item->item.rest.surface.surface_index = (short)collision.surface_index;
						item->item.rest.surface.surface_flags = collision.surface_flags;
						item->item.rest.surface.plane_index = collision.plane_index;
						break;
					case 4:
						{
							transform4x3f *matrix = object_node_transform(collision.object_index, collision.node_index);

							word_flags_set(&item->item.flags, 5, false);
							word_flags_set(&item->item.flags, 6, true);
							item->item.rest.support.object_index = collision.object_index;
							item->item.rest.support_node_index = (byte)collision.node_index;
							matrix4x3_unapply_point(matrix, &collision.point, &item->item.rest.support.point);
						}
						break;
					default:
						unreachable_case();
					}
				}
				else
				{
					real scale;

					item->item.rest.slow_impact_count = slow ? (item->item.rest.slow_impact_count + 1 > 0xfe ? 0xfe : item->item.rest.slow_impact_count + 1) : 0;
					real approach = dot3f(&collision.normal, &relative_velocity);
					if ((can_rest && flat) || -approach > 1.0f)
						scale = approach * -1.4f;
					else
						scale = approach * -1.8f;
					if (collision.type != 1 && collision.type != 3)
					{
						if (scale > 15.0f)
							scale = 15.0f;
					}
					if (field_bit_test(collision.surface_flags, 5) && collision.type == 1)
					{
						// Texture scrolling sets the surface velocity.
						vector3f flow;

						if (structure_get_surface_velocity(((s_item_collision_data *)g_structure_collision_bsp)->surfaces[collision.surface_index].material_index, &flow))
						{
							real length = vector3f_normalize_get_length(&flow);

							if (length != 0.0f)
							{
								real step = component_time_step() * 12.0f;
								vector3f side;

								item_cross_product(&collision.normal, &flow, &side);
								real side_speed = dot3f(&side, &relative_velocity);
								if ((side_speed >= 0.0f ? side_speed : -side_speed) < 3.25f)
									vector3f_add_scaled(&velocity, &side, side_speed < 0.0f ? -step : step, &velocity);
								real flow_speed = dot3f(&flow, &velocity);
								if (flow_speed < length)
									vector3f_add_scaled(&velocity, &flow, flow_speed < 0.0f ? -step : step, &velocity);
								scale = -approach;
								scale = (scale < 1.5f ? 1.5f : scale) * 1.8f;
							}
						}
					}
					vector3f_add_scaled(&velocity, &collision.normal, scale, &velocity);
					end_point = collision.point;
					// If the hit lies inside solid geometry, step out along the
					// normal before falling back to the previous position.
					if (collision_point_is_inside_solid(0x24909c0d, (s_vehicle_ray *)&end_point, object_index, NONE))
						vector3f_add_scaled((vector3f *)&collision.point, &collision.normal, 0.05f, (vector3f *)&end_point);
					if (collision_point_is_inside_solid(0x24909c0d, (s_vehicle_ray *)&end_point, object_index, NONE))
						end_point = item->object.position;
				}
				item->item.ignore_object_index = NONE;
			}
			if (moved)
				object_set_position_and_axes(object_index, &end_point, NULL, NULL, &collision.location, false);
			if (carried)
				vector3f_add(&carrier_delta, &velocity, &velocity);
			object_store_velocities(object_index, &velocity, &angular_velocity, false);
			havok_object_set_velocity(object_index, &velocity, &angular_velocity, true);
			if (came_to_rest)
				item_update_spin(object_index);
			// A moving item on the cleanup list gets at least another 15 seconds.
			bool keeps_active = bit_vector_test(&item->object.flags, 14);
			if (keeps_active)
				object_list_update(object_index, true, real_to_long((real)g_game_time_globals->ticks_per_second * 15.0f));
		}
		if (TEST_FIELD_BIT(item->item.is_spinning))
		{
			s_object_marker marker;

			if (field_bit_test(item->object.physics_state_flags, 0) && item_marker_get(object_index, 0xc0000c1, &marker))
			{
				transform4x3f matrix = marker.matrix;

				vector3f_rotate_about_axis(&matrix.forward, &item->item.spin.axis, item->item.spin.sine, item->item.spin.cosine);
				vector3f_rotate_about_axis(&matrix.up, &item->item.spin.axis, item->item.spin.sine, item->item.spin.cosine);
				item_cross_product(&matrix.up, &matrix.forward, &matrix.left);
				item_cross_product(&matrix.left, &matrix.up, &matrix.forward);
				vector3f_normalize_get_length(&matrix.forward);
				vector3f_normalize_get_length(&matrix.left);
				vector3f_normalize_get_length(&matrix.up);
				object_move_by_marker(object_index, &marker, &matrix);
			}
			else
			{
				vector3f_rotate_about_axis(&item->object.axes.forward, &item->item.spin.axis, item->item.spin.sine, item->item.spin.cosine);
				vector3f_rotate_about_axis(&item->object.axes.up, &item->item.spin.axis, item->item.spin.sine, item->item.spin.cosine);
			}
			vector3f side;
			vector3f_normalize_get_length(&item->object.axes.up);
			item_cross_product(&item->object.axes.up, &item->object.axes.forward, &side);
			item_cross_product(&side, &item->object.axes.up, &item->object.axes.forward);
			vector3f_normalize_get_length(&item->object.axes.forward);
		}
	}
}

struct s_damage_owner
{
	long player_index;
	long object_index;
	short team;
};

/* An item detonation fills a 0x88-byte damage event centered on the item. */
struct s_damage_event
{
	long definition_index;
	union
	{
		byte unknown04[4];
		dword flags;
	};
	s_damage_owner owner;
	long owner_object_index;
	long unknown18;
	long leaf_index;
	short unknown20;
	short unknown22;
	point3f position;
	point3f origin;
	vector3f direction;
	vector3f node_direction;
	real scale;
	real unknown58;
	real unknown5c;
	real distance;
	real distance_scale;
	bool in_unknown_radius;
	byte unknown69[3];
	vector3f cone_direction;
	real unknown78;
	c_surface_material_index unknown7c;
	short unknown7e;
	byte unknown80[4];
#if GAME_BUILD
	/* The PC version copies the whole byte to preserve the six-bit damage kind and both flags. */
	byte attack_category;
#else
	bool attack_category;
#endif
	byte unknown85[3];
};

#include "object_queries.h"
struct s_bitmap_tag_reference_list;
void bitmap_references_request_textures(s_bitmap_tag_reference_list const *);
void object_get_owner(long, s_damage_owner *);
void damage_event_initialize(s_damage_event *, long);
long __stdcall damage_apply_in_radius(s_damage_event *, long);
void object_request_late_update(long);
long breakable_surface_is_intact(long index, long bit);
void __stdcall object_request_deletion(long);

/* Each tick checks the support under a resting item, damps its spin and advances the detonation
   timer. If the support breaks or disappears, gravity can start the item falling again.
   A true result keeps the item awake. */
// @retail 0x10b4d0
bool __stdcall item_advance_tick(long object_index)
{
    s_item *item;
    byte *definition;
    item = ITEM_GET(object_index);
    definition = g_tag_instances[item->object.definition_index & 0xffff].bytes;
    bool result = false;
    if ((bool)((item->object.flags >> 8) & 1))
    {
        if (item->object.physics_state_flags & 1)
        {
            if (!(bool)((*(dword *)(definition + 0xbc) >> 2) & 1))
            {
                if (TEST_FIELD_BIT(item->item.rests_on_structure) && item->item.rest.surface.bsp_index == g_scenario_loaded_structure)
                {
                    if (item->item.rest.surface.surface_flags & 8)
                    {
                        if (!(byte)breakable_surface_is_intact(item->item.rest.surface.instance_index, item->item.rest.surface.plane_index))
                        {
                            vector3f velocity;

                            word_flags_set(&item->item.flags, 5, false);
                            vector3f_scale(g_real_math_down3d, g_game_time_globals->rate * g_physics_globals->gravity, &velocity);
                            item_apply_impulse(&velocity, object_index, false);
                        }
                        result = true;
                    }
                }
                else if (TEST_FIELD_BIT(item->item.rests_on_object))
                {
                    long other = *(long *)((byte *)item + 0x13c);
                    if (object_try_get(other, ~0UL))
                    {
                        point3f point;
                        transform4x3f_apply_point(object_node_transform(other, *((byte *)item + 0x13b)),
                            (point3f *)((byte *)item + 0x140), &point);
                        item_align_to_surface(object_index, &item->item.spin.axis, &point, NULL);
                    }
                    else
                    {
                        vector3f velocity;

                        vector3f_scale(g_real_math_down3d, g_game_time_globals->rate * g_physics_globals->gravity, &velocity);
                        word_flags_set(&item->item.flags, 6, false);
                        item_apply_impulse(&velocity, object_index, false);
                    }
                    result = true;
                }
            }
            if (TEST_FIELD_BIT(item->item.is_spinning))
            {
                vector3f_scale(&item->object.velocities.angular, 0.9f, &item->object.velocities.angular);
                item_update_spin(object_index);
                result = true;
            }
        }
        if (!(item->object.physics_state_flags & 1))
        {
            object_request_late_update(object_index);
            result = true;
        }
        if (item->item.detonation_ticks > 0)
        {
            --item->item.detonation_ticks;
            // When the timer reaches zero, clients leave the blast, damage and deletion to the host.
            if (g_current_game_options->mode != 4 && item->item.detonation_ticks == 0)
            {
                s_damage_owner owner;
                object_get_owner(object_index, &owner);
                long damage_index = *(long *)(definition + 0x110);
                if (damage_index != NONE)
                {
                    point3f position;
                    s_damage_event data;
                    object_get_world_position(object_index, &position);
                    damage_event_initialize(&data, damage_index);
                    *(byte *)&data.attack_category = 4;
                    data.owner = owner;
                    data.scale = 1.0f;
                    object_get_root_location(object_index, (s_location *)&data.leaf_index);
                    data.origin = position;
                    data.position = position;
                    damage_apply_in_radius(&data, NONE);
                }
                effect_start_at_object_position(object_index, (s_effect_owner const *)&owner, 0.0f, *(long *)(definition + 0x128), 0.0f, NULL, NULL);
                object_request_deletion(object_index);
            }
            result = true;
        }
        if (item->object.owner_object_index != NONE && *(long *)(definition + 0x104) > 0)
            bitmap_references_request_textures((s_bitmap_tag_reference_list *)(definition + 0x104));
    }
    else
    {
        if (item->object.parent_index != NONE && *(long *)(definition + 0x104) > 0)
            bitmap_references_request_textures((s_bitmap_tag_reference_list *)(definition + 0x104));
    }
    item_update_motion(object_index);
    return result;
}
