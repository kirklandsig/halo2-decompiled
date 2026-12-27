// @flags /O2 /arch:SSE /Gr
/* Weapons, equipment and garbage share the item object type. A unit can carry or stow an item.
   Loose items can spin, bounce, settle on a surface or detonate after a delay.
   Start at item_advance_tick, at the end. */

#include "tag_groups.h"
#include "collision_flags.h"
#include "object_kinds.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "object_datum.h"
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
#include "items.h"
#include "record_pool.h"
#include "object_attachment.h"
#include "simulation_entity_create.h"
#include "collision_queries.h"
#include "vector_basis_and_quaternion.h"
#include "game_subsystem_callbacks.h"
#include "object_base_type.h"
#include "game_engine_shared_rules.h"
#include "x87_round.h"
#include "object_memory_and_update.h"
#include "object_transforms.h"
#include "object_default_placement.h"
#include "resource_requests.h"
#include "breakable_surface_groups.h"
#include "structure_cluster_portals.h"
#include "vector_magnitudes.h"
#include "random_numbers.h"
#include "sound_random_parameters.h"
#include "object_velocity_change.h"
#include "material_impact_response.h"
#include "vector3d_compression.h"
#include "sound_play_requests.h"
#include "simulation_objects.h"
#include "weapons.h"
#include "matrix4x3.h"
#include "quaternion_and_segment_math.h"
#include "moving_platforms.h"
#include "structure_surface_velocity.h"
#include "game_havok_world.h"
#include "damage.h"
#include "damage_event.h"
#include "object_deletion.h"
#include "game_loop.h"
#include "unit_record.h"
#include "effects.h"
#include "impacts.h"
#include "physics_globals.h"
#include "matrix_products.h"
#include "matrix_transform.h"
#include "object_queries.h"
#include "damage_report.h"
#include "layout_checks.h"
#include "object_lifecycle.h"
#include <math.h>
#include <stddef.h>

enum
{
	k_item_callback_count = 29,
	k_item_type_hierarchy_length = 2,
	k_object_hidden = 1,
	k_object_removed_from_world = 0x80,
	k_object_item_creation_flag = 0x1000,
	_object_on_garbage_list_bit = 14
};

enum
{
	k_item_stowed_flag = 2,
	k_item_held_by_player_flag = 8,
	_item_rests_on_structure_bit = 5,
	_item_rests_on_object_bit = 6,
	k_item_drop_mask = 0xff & ~(k_item_carried_flag | k_item_held_by_player_flag),
	k_item_upright = 1,
	_item_no_gravity_bit = 2,
	_damage_kind_item_detonation = 4
};

enum
{
	_definition_carries_objects_bit = 6,
	k_first_material_impact_entry = 10,
	k_slow_bounces_before_rest = 4,
	k_maximum_slow_impact_count = 0xfe
};

#define k_item_support_type_mask ~0UL
#define k_item_epsilon 0.0001f
#define k_minimum_spin_speed 0.001f
#define k_support_trace_depth 0.1f
#define k_minimum_item_scale 0.5f
#define k_maximum_item_scale 3.0f
#define k_wake_impulse_squared 0.0001f
#define k_item_surface_clearance 0.05f
#define k_item_spin_factor 1.5707964f
#define k_full_impact_sound_speed 3.0f
#define k_campaign_drop_seconds 30.0f
#define k_moving_item_cleanup_seconds 15.0f
#define k_minimum_support_normal_z 0.7071f
#define k_slow_impact_speed 1.5f
#define k_hard_impact_speed 1.0f
#define k_normal_bounce_factor -1.4f
#define k_glancing_bounce_factor -1.8f
#define k_maximum_object_bounce 15.0f
#define k_scroll_acceleration 12.0f
#define k_scroll_side_speed_limit 3.25f
#define k_minimum_scroll_bounce_speed 1.5f
#define k_scroll_bounce_factor 1.8f
#define k_rest_spin_decay 0.9f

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

// This view of s_object_common_datum groups the velocities and axes for item motion.
// Grouping the axes keeps the compiler's address calculations in order during rotation.
struct s_item_object
{
	long definition_index;
	union
	{
		dword object_flags;
		byte object_flags_low;
		struct
		{
			dword : 7;
			dword is_removed_from_world : 1;
		};
	};
	byte unknown008[0x14 - 8];
	long parent_index;
	byte unknown018[0x28 - 0x18];
	s_location location;
	byte unknown030[0x64 - 0x30];
	point3f position;
	s_object_axes axes;
	s_object_velocities velocities;
	real scale;
	byte unknown0a4[0xc1 - 0xa4];
	byte motion_state_flags;
	short owner_team;
	long credited_player_index;
	long owner_object_index;
	byte unknown0cc[0x112 - 0xcc];
	short node_orientations_offset;
	byte unknown114[0x12c - 0x114];
};

CHECK_SIZE(s_item_object, sizeof(s_object_common_datum));
CHECK_OFFSET(s_item_object, object_flags, 4);
CHECK_OFFSET(s_item_object, location, 0x28);
CHECK_OFFSET(s_item_object, axes, 0x70);
CHECK_OFFSET(s_item_object, velocities, 0x88);
CHECK_OFFSET(s_item_object, scale, 0xa0);
CHECK_OFFSET(s_item_object, motion_state_flags, 0xc1);
CHECK_OFFSET(s_item_object, node_orientations_offset, 0x112);

/* A surface belongs to the level itself when instance_index is NONE. For a breakable surface,
   breakable_index selects the bit that tells whether the surface is still intact. */
struct s_item_surface
{
	short bsp_index;
	short instance_index;
	short surface_index;
	byte surface_flags;
	byte breakable_index;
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

// Slow bounces count toward settling even on a steep surface.
struct s_item_rest
{
	s_item_surface surface;
	byte unknown8[2];
	byte slow_impact_count;
	byte support_node_index;
	s_item_support support;
};

// A stowed item still belongs to its carrier.
struct s_item_data
{
	union
	{
		struct
		{
			byte flags_low;
			byte flags_high;
		};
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
			word ignores_impulses : 1;
			word : 8;
		};
	};
	short detonation_ticks;
	s_item_rest rest;
	long ignore_object_index;
	long creation_time;
	long unit_index;
	s_item_spin spin;
};
CHECK_SIZE(s_item_data, 0x40);

struct s_item
{
	s_item_object object;
	s_item_data item;
};
CHECK_SIZE(s_item, 0x16c);
CHECK_OFFSET(s_item, item.flags, 0x12c);
CHECK_OFFSET(s_item, item.flags_low, 0x12c);
CHECK_OFFSET(s_item, item.flags_high, 0x12d);
CHECK_OFFSET(s_item, item.rest.support_node_index, 0x13b);
CHECK_OFFSET(s_item, item.rest.support.object_index, 0x13c);
CHECK_OFFSET(s_item, item.rest.support.point, 0x140);
CHECK_OFFSET(s_item, item.unit_index, 0x154);

#define ITEM_GET(index) ((s_item *)OBJECT_DATUM_AT(index))

/* Looks up one marker and returns true if the name matches. If no marker matches,
   object_find_markers supplies the first node's transform. Only an empty name counts
   that fallback as a match. */
static inline bool item_marker_get(long item_index, long marker_name, s_object_marker *marker)
{
	return object_find_markers(item_index, marker_name, marker, 1, false) != 0;
}

// Lets a resting item move again. Clears the slow impact count and the flag for support by level
// geometry. The flag for support by another object stays unchanged.
// @retail 0x10c850
void item_wake_from_rest(long item_index)
{
	s_item *item = ITEM_GET(item_index);

	object_set_physics_at_rest(item_index, false);
	item->item.rest.slow_impact_count = 0;
	word_flags_set(&item->item.flags, _item_rests_on_structure_bit, false);
}

// True if a unit carries the item and has not stowed it. A hidden weapon still counts as held in hand.
// @retail 0x10cf50
bool item_is_held_in_hand(long item_index)
{
	bool result = false;
	s_item *item = ITEM_GET(item_index);

	if (TEST_FIELD_BIT(item->item.is_carried) && !TEST_FIELD_BIT(item->item.is_stowed))
		result = true;
	return result;
}

// Writes the world position for an objective marker. A carried item uses the carrier's head marker
// or the carrier's first node if the head marker is missing. A loose item uses its own position.
// @retail 0x10da60
void item_get_carried_position(long item_index, point3f *position)
{
	s_item *item = ITEM_GET(item_index);

	if (TEST_FIELD_BIT(item->item.is_carried))
	{
		s_object_marker marker;

		object_find_markers(item->item.unit_index, _marker_head, &marker, 1, false);
		*position = marker.matrix.position;
	}
	else
	{
		object_get_world_position(item_index, position);
	}
}

// Gives axis unit length and returns the length it had. An axis of almost no length stays unchanged
// and returns zero. The squares are summed inside the call to sqrt.
static inline real item_axis_normalize(vector3f *axis)
{
	real length = (real)sqrt(axis->i * axis->i + axis->j * axis->j + axis->k * axis->k);

	if (fabs(length) < k_item_epsilon)
	{
		length = 0.0f;
	}
	else
	{
		vector3f_scale_in_place(axis, 1.0f / length);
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
	if (length > k_minimum_spin_speed && !(item->object.motion_state_flags & k_motion_at_rest))
	{
		real angle = length * g_game_time_globals->seconds_per_tick;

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

// This view of s_collision_test_result in collision_result.h reads only the low halves of the instance and surface
// indices to match the original's code.
#define s_item_ground_hit_view s_collision_test_result
struct s_item_ground_hit_view
{
	long type;
	byte unknown04[0x24 - 4];
	short material_type;
	byte unknown26[0x3c - 0x26];
	short geometry_instance_index;
	byte unknown3e[0x50 - 0x3e];
	short surface_index;
	byte unknown52[0x58 - 0x52];
	byte surface_flags;
	byte breakable_index;
	byte unknown5a[2];
};
#undef s_item_ground_hit_view
CHECK_SIZE(s_collision_test_result, 0x5c);
CHECK_OFFSET(s_collision_test_result, geometry_instance_index, 0x3c);
CHECK_OFFSET(s_collision_test_result, surface_index, 0x50);
CHECK_OFFSET(s_collision_test_result, breakable_index, 0x59);

// Check whether a resting item still has support after the level geometry changes.
// Trace 0.1 world units down. Save the new support or wake the item if neither
// the level nor a geometry instance supports it there.
// @retail 0x10b190
void __stdcall item_on_structure_loaded(long item_index)
{
	s_item *item = ITEM_GET(item_index);

	if (item->object.parent_index == NONE && (item->object.motion_state_flags & k_motion_at_rest) &&
		TEST_FIELD_BIT(item->item.rests_on_structure) && item->item.rest.surface.bsp_index != g_scenario_loaded_structure)
	{
		vector3f vector;
		s_collision_test_result collision;

		vector.i = g_real_math_down3d->i * k_support_trace_depth;
		vector.j = g_real_math_down3d->j * k_support_trace_depth;
		vector.k = g_real_math_down3d->k * k_support_trace_depth;
		collision.material_type = NONE;
		if (collision_trace_line(k_collision_item_placement_mask, &item->object.position, &vector,
			item->item.ignore_object_index, NONE, &collision) &&
			(collision.type == _collision_hit_level || collision.type == _collision_hit_instance))
		{
			item->item.rest.surface.bsp_index = g_scenario_loaded_structure;
			item->item.rest.surface.instance_index = collision.geometry_instance_index;
			item->item.rest.surface.surface_index = collision.surface_index;
			item->item.rest.surface.surface_flags = collision.surface_flags;
			item->item.rest.surface.breakable_index = collision.breakable_index;
		}
		else
		{
			item_wake_from_rest(item_index);
		}
	}
}

void item_update_scale(long item_index);

// Initialize a new item and return true. It starts without a carrier or spin.
// Its age starts at the current game tick. Set its scale for the current game mode.
// @retail 0x10b2c0
bool __stdcall item_create(long item_index, long placement, long out_of_memory_address)
{
	s_item *item = ITEM_GET(item_index);

	ITEM_GET(item_index)->object.object_flags |= k_object_item_creation_flag;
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
	short scenario_datums_offset;
	long scenario_palette_offset_and_size;
	void *functions[k_item_callback_count]; // Through the slot before type_hierarchy in s_object_type_definition.
	void *type_hierarchy[k_item_type_hierarchy_length];
	byte unknown8c[0xc8 - 0x8c];
};

CHECK_OFFSET(s_item_type_definition, functions, 0x10);
CHECK_OFFSET(s_item_type_definition, type_hierarchy, 0x84);
CHECK_SIZE(s_item_type_definition, 0xc8);

bool __stdcall item_advance_tick(long object_index);

s_item_type_definition g_object_type_item =
{
	"item",
	_tag_code_item,
	sizeof(s_item),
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

// Set the item's scale. Carried items use 1. A loose item uses its game mode's scale,
// limited to 0.5 through 3. A nonpositive setting also gives scale 1.
// @retail 0x10dad0
void item_update_scale(long item_index)
{
	s_item *item = ITEM_GET(item_index);
	real scale = 1.0f;

	if (!TEST_FIELD_BIT(item->item.is_carried))
	{
		s_item_definition *definition = (s_item_definition *)
			g_tag_instances[item->object.definition_index & k_tag_index_mask].bytes;
		real tag_scale = g_current_game->game_type == _game_state_multiplayer ? definition->scale_multiplayer : definition->scale;

		if (tag_scale > 0.0f)
			scale = tag_scale < k_minimum_item_scale ? k_minimum_item_scale :
				(tag_scale > k_maximum_item_scale ? k_maximum_item_scale : tag_scale);
	}
	object_change_scale(item_index, scale, 0.0f);
}

// Set up an iterator over active items for the countdown search.
PRIVATE inline void item_iterator_new(s_object_table_cursor *iterator)
{
	iterator->signature = k_object_iterator_signature;
	iterator->type_mask = k_object_item_mask;
	iterator->flags = k_object_header_active;
	iterator->index = 0;
	iterator->object_index = NONE;
}

// Returns true and writes the index of the first active item with a running detonation timer.
// On failure the caller's index stays unchanged.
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

// True for a player-controlled carrier, even if the item is stowed.
static inline bool item_held_by_player(long item_index)
{
	s_item *item = ITEM_GET(item_index);
	bool result = false;
	if (TEST_FIELD_BIT(item->item.is_carried))
		result = UNIT_RECORD_AT(item->item.unit_index)->controlling_player != NONE;
	return result;
}

// Records whether the item's carrier is controlled by a player. A player's stowed items count too.
// For an objective weapon the game also tracks which player that is.
// @retail 0x10ccc0
void item_update_held_by_player(long item_index)
{
	bool held_by_player = item_held_by_player(item_index);
	s_item *item = ITEM_GET(item_index);

	if (held_by_player)
		item->item.is_held_by_player = true;
	else
		item->item.is_held_by_player = false;
	if (((1 << ((s_object_header_datum *)g_object_headers->data)
		[item_index & k_object_pool_index_mask].type) & k_object_weapon_flag) &&
		TEST_FIELD_BIT(((s_weapon_firing_view *)item)->is_objective))
		game_engine_update_objective_holder(item_index);
}

// Draw a random number between lower and upper. Use the deterministic seed so machines
// in sync draw the same countdown interval.
inline real item_real_random_range(real lower, real upper)
{
	dword *seed = &g_random_seeds->deterministic_seed;
	*seed = *seed * (int)k_random_multiplier + (int)k_random_increment;
	return ((upper - lower) * ((real)(*seed >> (int)k_random_result_shift) * (1.0f / k_maximum_random_word)) + lower);
}

// Start the countdown effect and convert a random delay from seconds to ticks.
// Further hits leave a running countdown alone.
// @retail 0x10d4e0
void item_start_detonation(long item_index)
{
	s_item *item = ITEM_GET(item_index);
	s_item_definition *definition = (s_item_definition *)
		g_tag_instances[item->object.definition_index & k_tag_index_mask].bytes;

	if (item->item.detonation_ticks == 0)
	{
		real delay = item_real_random_range(definition->delay_lower, definition->delay_upper);
		// The original looks up the item again for the player and team credited with the effect.
		s_item *owner_item = ITEM_GET(item_index);
		s_effect_owner owner;

		owner.object_index = owner_item->object.owner_object_index;
		owner.player_index = owner_item->object.credited_player_index;
		owner.team = owner_item->object.owner_team;
		effect_start_at_object_position(item_index, &owner, 0.0f, definition->countdown_effect.tag_index, 0.0f, NULL, NULL);
		item->item.detonation_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second * delay);
	}
}

// Takes the item out of inventory and makes it visible. Requests its resources except bitmaps.
// The item rejoins clusters if the structure is loaded. A cluster is a region of the level.
// Rejoining an inactive one can mark the item for deletion. A hidden item regains its lights
// if its root is in a cluster. The callbacks in object_attachment.cpp set structure_loaded
// when items can enter clusters.
// @retail 0x10cdf0
void item_take_out_of_inventory(long object_index)
{
	s_item *item = ITEM_GET(object_index);
	// The preload list is a tag array of predicted resources.
	if (item->object.definition_index != NONE)
		predicted_resources_request((s_predicted_resource_block *)&((s_object_definition *)
			g_tag_instances[item->object.definition_index & k_tag_index_mask].bytes)->preload_list,
			_predicted_resources_without_bitmaps);
	item->item.is_stowed = false;
	item = ITEM_GET(object_index);
	item->object.object_flags &= ~k_object_removed_from_world;
	if (!(bool)((item->object.object_flags >> _object_in_clusters_bit) & 1) &&
		g_object_globals && g_object_globals->structure_loaded)
		object_add_to_clusters(object_index, 0);
	item = ITEM_GET(object_index);
	if (item->object.object_flags_low & k_object_hidden)
	{
		item->object.object_flags &= ~k_object_hidden;
		if (object_root_is_in_clusters(object_index))
			object_relink_attached_lights(object_index, 0, k_add_attached_lights, 0, false);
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
	item->item.flags_low |= (long)k_item_stowed_flag;
	item = ITEM_GET(item_index);
	if (!(item->object.object_flags & k_object_hidden))
	{
		if (object_root_is_in_clusters(item_index))
			object_relink_attached_lights(item_index, k_remove_attached_lights, 0, 0, false);
		item->object.object_flags |= k_object_hidden;
		object_refresh_cluster_record(item_index);
	}
	item = ITEM_GET(item_index);
	object_make_inactive(item_index);
	if ((bool)((item->object.object_flags >> _object_in_clusters_bit) & 1))
		object_remove_from_clusters(item_index);
	item->object.object_flags |= k_object_removed_from_world;
	object_make_active(item_index);
}

// Gives the cross product of left and right. j and k are computed before i is stored, so either input
// can also hold the result.
static inline void item_cross_product(vector3f const *left, vector3f const *right, vector3f *result)
{
	real k = left->i * right->j - left->j * right->i;
	real j = left->k * right->i - left->i * right->k;

	result->i = left->j * right->k - left->k * right->j;
	result->j = j;
	result->k = k;
}

// Stand an unattached item upright if it is in the world and its tag requires it.
// Project its heading onto the horizontal plane. Use world forward if the projection
// has a length below 0.0001.
// @retail 0x10b360
void item_stand_upright(long object_index)
{
	s_item *item = ITEM_GET(object_index);
	s_item_definition *definition = (s_item_definition *)
		g_tag_instances[item->object.definition_index & k_tag_index_mask].bytes;
	if (item->object.parent_index == NONE && !TEST_FIELD_BIT(item->object.is_removed_from_world) &&
		(definition->flags_low & k_item_upright) && !(fabs(item->object.axes.up.k - 1.0f) < k_item_epsilon))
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

/* Get the plane supporting the item in world coordinates. Level planes already use these
   coordinates. Apply an instance's rotation, scale and translation to its plane before
   measuring the item's distance from the surface. */
static __forceinline void item_get_support_plane(s_item &item, plane3f &plane)
{
	short instance_index = item.item.rest.surface.instance_index;
	if (instance_index == NONE)
	{
		s_bsp3d *collision = (s_bsp3d *)g_structure_collision_bsp;
		bsp3d_get_plane(collision, collision->surfaces[item.item.rest.surface.surface_index].plane_index, &plane);
	}
	else
	{
		s_structure_bsp_tag *bsp = g_loaded_level_section;
		s_structure_geometry_instance const &instance = bsp->instances[instance_index];
		s_bsp3d *collision = &bsp->instance_definitions[instance.definition_index].bsp;
		bsp3d_get_plane(collision, collision->surfaces[item.item.rest.surface.surface_index].plane_index, &plane);
		matrix_transform_vector(&instance.transform, &plane.n, &plane.n);
		// The translation along the normal adds to the plane distance.
		plane.d = dot3f((vector3f const *)&instance.transform.position, &plane.n) + instance.transform.scale * plane.d;
	}
}

// Adds velocity and random spin to a loose item. An item with ignores_impulses set stays as it is.
// Outside multiplayer, trigger_effect also starts the countdown for items that detonate on impulse.
// @retail 0x10cf80
void item_apply_impulse(vector3f const *impulse, long item_index, bool trigger_effect)
{
	s_item *item = ITEM_GET(item_index);
	if (TEST_FIELD_BIT(item->item.ignores_impulses) || item->object.parent_index != NONE ||
		(item->item.flags_low & k_item_carried_flag))
		return;

	if (trigger_effect && g_current_game->game_type != _game_state_multiplayer)
	{
		s_item_definition *definition = (s_item_definition *)
			g_tag_instances[item->object.definition_index & k_tag_index_mask].bytes;
		if (TEST_FIELD_BIT(definition->detonates_on_impulse))
			item_start_detonation(item_index);
	}

	vector3f spin;
	s_object_marker marker;

	if (TEST_FIELD_BIT(item->item.rests_on_structure))
	{
		if (!(k_wake_impulse_squared > length_sq3f(impulse)))
		{
			// Lift the item clear of its support using a point 0.05 world units above the plane.
			if (item_marker_get(item_index, _marker_item_ground, &marker))
			{
				plane3f plane;
				item_get_support_plane(*item, plane);
				real distance = plane_distance_to_point(&plane, &marker.matrix.position);
				point3f position;
				point_offset_along_vector(&marker.matrix.position, &plane.n, k_item_surface_clearance - distance, &position);
				object_set_position_and_axes(item_index, &position, NULL, NULL, NULL, false);
			}
			item_wake_from_rest(item_index);
		}
	}
	else
	{
		item_wake_from_rest(item_index);
	}

	// A supported item can turn about its ground marker. In flight the spin axis is perpendicular
	// to world up and the impulse. If their cross product is too short, choose a random axis.
	real spin_scale;
	if (item->item.ignore_object_index == NONE && (item->object.motion_state_flags & k_motion_at_rest) &&
		(TEST_FIELD_BIT(item->item.rests_on_structure) || TEST_FIELD_BIT(item->item.rests_on_object)))
	{
		vector3f axis;
		if (item_marker_get(item_index, _marker_item_ground, &marker))
			axis = marker.matrix.up;
		else
			axis = *g_real_math_up3d;
		spin_scale = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__,
			-k_item_spin_factor, k_item_spin_factor);
		vector3f_scale(&axis, spin_scale, &spin);
	}
	else
	{
		dword *seed = &g_random_seeds->deterministic_seed;
		// A nearly zero impulse still gives the item a random spin.
		real speed = (real)sqrt((impulse->j * impulse->j + impulse->k * impulse->k) + impulse->i * impulse->i);
		if (speed < k_item_epsilon)
		{
			*seed = *seed * (int)k_random_multiplier + (int)k_random_increment;
			speed = (real)(*seed >> (int)k_random_result_shift) * (1.0f / k_maximum_random_word);
		}
		cross3f(g_real_math_up3d, impulse, &spin);
		if (!(vector3f_normalize_get_length(&spin) > 0.0f))
			random_unit_vector(seed, &spin);
		*seed = *seed * (int)k_random_multiplier + (int)k_random_increment;
		spin_scale = (real)(*seed >> (int)k_random_result_shift) * (1.0f / k_maximum_random_word);
		spin_scale *= speed;
		spin_scale *= k_item_spin_factor;
		vector3f_scale(&spin, spin_scale, &spin);
	}
	// Add the impulse and spin to the motion the item already has.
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

// Like the support trace above, this view of collision_result.h starts the material at NONE
// but reads all 32 bits of the geometry instance and surface indices.
struct s_item_impact
{
	long type;
	byte unknown04[4];
	point3f point;
	byte unknown14[8];
	s_location end_location;
	c_surface_material_index material_type;
	byte unknown26[2];
	vector3f normal;
	byte unknown34[8];
	long geometry_instance_index;
	long struck_object_index;
	byte unknown44[2];
	short node_index;
	byte unknown48[8];
	long surface_index;
	byte unknown54[4];
	byte surface_flags;
	byte breakable_index;
	byte unknown5a[2];
};

CHECK_SIZE(s_item_impact, 0x5c);
CHECK_OFFSET(s_item_impact, material_type, 0x24);
CHECK_OFFSET(s_item_impact, normal, 0x28);
CHECK_OFFSET(s_item_impact, breakable_index, 0x59);

// Plays the material effect and the item's own impact sound, scaling the sounds with impact speed.
// When two objects collide, the smaller impact sound size selects the material effect.
// @retail 0x10c880
void item_play_impact_effects(long item_index, vector3f const *velocity, s_item_impact const *impact,
	point3f const *sound_position)
{
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	s_item *item = (s_item *)headers[item_index & k_object_pool_index_mask].object;
	s_item_definition *definition = (s_item_definition *)
		g_tag_instances[item->object.definition_index & k_tag_index_mask].bytes;
	vector3f direction = *velocity;
	real scale = vector3f_normalize_or_default(&direction, g_real_math_down3d) * (1.0f / k_full_impact_sound_speed);
	scale = scale < 0.0f ? 0.0f : (scale > 1.0f ? 1.0f : scale);
	long effect_index = definition->object.footstep_effects.tag_index;
	if (effect_index != NONE)
	{
		long sound_size = definition->object.impact_sound_size;
		if (impact->type == _collision_hit_object)
		{
			s_object_definition *other_definition = (s_object_definition *)
				g_tag_instances[headers[impact->struck_object_index & k_object_pool_index_mask].object->definition_index &
					k_tag_index_mask].bytes;
			sound_size = definition->object.impact_sound_size > other_definition->impact_sound_size ?
				other_definition->impact_sound_size : definition->object.impact_sound_size;
		}
		material_effects_play(effect_index, item_index, sound_size + (long)k_first_material_impact_entry, sound_size, impact->material_type,
			&impact->point, &impact->normal, (long)&direction, &impact->end_location, scale);
	}
	if (definition->impact_sound.tag_index != NONE)
	{
		s_sound_position sound;
		sound.position = *sound_position;
		sound.compressed_forward = vector3d_compress(&impact->normal);
		sound.velocity = *g_real_math_zero_vector3d;
		sound.location = item->object.location;
		sound_play_at_position(&sound, scale, definition->impact_sound.tag_index);
	}
}

// The owner change uses byte strides. Indexing the header array changes the order of loads.
#define ITEM_HEADER_BYTES(headers, index) ((headers) + ((index) & k_object_pool_index_mask) * (long)sizeof(s_object_header_datum))
#define ITEM_FROM_HEADERS(headers, index) \
	(*(s_item **)(ITEM_HEADER_BYTES(headers, index) + (long)offsetof(s_object_header_datum, object)))
#define ITEM_TYPE(index) (ITEM_HEADER_BYTES(g_object_headers->data, index)[offsetof(s_object_header_datum, type)])

// Gives an item to a unit, or drops it if owner_index is NONE. Picking up an item clears its support,
// removes it from cleanup and releases its simulation entity. A drop resets its creation time and
// requests a new simulation entity. Both changes update the item's scale and tell the game engine who
// holds an objective weapon.
// @retail 0x10ca80
void item_set_owner_unit(long object_index, long owner_index)
{
	// The owner index is read through a pointer across the pickup callbacks to match the original's code.
	long const *owner_reference = &owner_index;
	s_record_pool *objects = g_object_headers;
	byte *headers = objects->data;
	s_item *item = ITEM_FROM_HEADERS(headers, object_index);
	byte *header = ITEM_HEADER_BYTES(objects->data, object_index);
	// Taking the low byte by offset preserves the generated code for the owner change.
	byte *item_flags = (byte *)item + (long)offsetof(s_item, item.flags_low);
	struct s_node_flags
	{
		unsigned long lower_flags : 29;
		unsigned long preserve_pose : 1;
		unsigned long upper_flags : 2;
	};
	s_node_flags *node_flags = (s_node_flags *)&item->object.object_flags;
	if (*owner_reference != NONE)
	{
		// Hand the last physics pose back to animation before attaching the item.
		if (TEST_FIELD_BIT(node_flags->preserve_pose) && object_index != NONE &&
			item->object.node_orientations_offset != NONE)
		{
			// preserve_pose and _object_keeps_node_orientations_bit refer to the same bit. The repeated test of bit
			// 29 matches the original's code.
			if ((bool)((item->object.object_flags >> _object_keeps_node_orientations_bit) & 1))
				object_orientations_from_matrices(object_index, 0);
			item->object.object_flags &= ~k_object_keeps_node_orientations;
		}
		// Make a hidden item visible again, including its lights.
		item->item.is_carried = true;
		item->item.was_picked_up = true;
		item->item.unit_index = *owner_reference;
		headers = objects->data;
		s_item_object *current = &ITEM_FROM_HEADERS(headers, object_index)->object;
		if (current->object_flags_low & k_object_hidden)
		{
			current->object_flags &= ~k_object_hidden;
			if (object_root_is_in_clusters(object_index))
				object_relink_attached_lights(object_index, 0, k_add_attached_lights, 0, false);
			object_refresh_cluster_record(object_index);
		}
		// The carrier now supplies the item's location and simulation state.
		item->item.is_stowed = false;
		object_garbage_update(object_index, false, NONE);
		item->item.rests_on_structure = false;
		item->item.rests_on_object = false;
		item->item.ignores_impulses = false;
		item->object.location.leaf_index = NONE;
		item->object.location.cluster_index = NONE;
		item->object.location.bsp_index = g_scenario_loaded_structure;
		item_update_scale(object_index);
		simulation_object_release_entity(object_index);
		// Weapon pickup also requests animation resources and can change the objective holder.
		byte type = ITEM_TYPE(object_index);
		if ((1 << type) & k_object_weapon_flag)
		{
			if (TEST_FIELD_BIT(((s_weapon_firing_view *)item)->is_objective))
				game_engine_on_objective_picked_up(object_index, *owner_reference);
			weapon_request_animations(object_index, *owner_reference);
			item_update_held_by_player(object_index);
			return;
		}
	}
	else
	{
		long old_owner = item->item.unit_index;
		if (g_current_game->game_type == _game_state_campaign)
		{
			// Campaign drops get at least 30 seconds before cleanup. A player's weapon with
			// ammunition can stay off the list.
			bool add_to_cleanup = true;
			if (TEST_FIELD_BIT(item->item.is_held_by_player) &&
				header[offsetof(s_object_header_datum, type)] == _object_kind_weapon && weapon_has_ammunition(object_index) &&
				!(item->item.flags_high & k_item_allow_cleanup_high))
				add_to_cleanup = false;
			object_garbage_update(object_index, add_to_cleanup,
				real_to_long((real)g_game_time_globals->ticks_per_second * k_campaign_drop_seconds));
		}
		// A drop starts a new lifetime for the loose item and requests a new simulation entity.
		headers = objects->data;
		s_item *current = ITEM_FROM_HEADERS(headers, object_index);
		current->item.creation_time = g_game_time_globals->game_time;
		*item_flags &= (long)k_item_drop_mask;
		item->item.unit_index = NONE;
		item_update_scale(object_index);
		simulation_object_create_entities(object_index);
		byte type = ITEM_TYPE(object_index);
		if (((1 << type) & k_object_weapon_flag) && TEST_FIELD_BIT(((s_weapon_firing_view *)item)->is_objective) &&
			g_game_engine_table[g_multiplayer_match_state->engine_index])
			game_engine_on_objective_dropped(object_index, old_owner);
	}
	item_update_held_by_player(object_index);
}

// Turns a loose item so that it lies on a surface. The up axis of its ground marker is aligned with the
// surface normal and the marker moves to origin, or stays in place if origin is null.
// When supplied, position receives the item's new world position. An item that is attached or carried,
// or has no ground marker, does not move and leaves position alone.
// @retail 0x10d710
void item_align_to_surface(long object_index, vector3f const *surface_normal, point3f const *origin, point3f *position)
{
	s_item *item = ITEM_GET(object_index);
	if (item->object.parent_index == NONE && !(item->item.flags_low & k_item_carried_flag))
	{
		s_object_marker marker;
		if (item_marker_get(object_index, _marker_item_ground, &marker))
		{
			if (!origin)
				origin = &marker.matrix.position;
			if (!position)
				position = &marker.matrix.position;
			vector3f forward;
			real dot = dot3f(surface_normal, &marker.matrix.up);
			real square = (dot + 1.0f) * 2.0f;
			if (square > k_item_epsilon)
			{
				real root = (real)sqrt(square);
				quaternionf rotation;
				vector3f axis;
				cross3f(&marker.matrix.up, surface_normal, &axis);
				vector3f_scale(&axis, 1.0f / root, &rotation.vector);
				rotation.scalar = root * 0.5f;
				quaternion_rotate_point(&rotation, &marker.matrix.forward.xyz, &forward.xyz);
			}
			else
			{
				// Opposite normals give no unique turn axis. Project the old heading onto the surface.
				vector3f side;
				cross3f(surface_normal, &marker.matrix.forward, &side);
				cross3f(&side, surface_normal, &forward);
			}
			vector3f_normalize_get_length(&forward);
			transform4x3f transform;
			matrix4x3_from_position_and_axes(&transform, origin, &forward, surface_normal);
			transform.scale = item->object.scale;
			object_move_by_marker(object_index, &marker, &transform);
			*position = item->object.position;
		}
	}
}

// Bring the weapon out of inventory and join its marker to the unit's marker.
// A unit can hide attached weapons and their lights while keeping them in hand.
// @retail 0x10cec0
void item_attach_to_unit_marker(long weapon_index, long unit_index, long parent_marker_name, long marker_name)
{
	item_take_out_of_inventory(weapon_index);
	object_attach_by_markers(unit_index, parent_marker_name, weapon_index, marker_name);
	s_object_common_datum *unit = OBJECT_DATUM_AT(unit_index);
	s_unit_definition *definition = (s_unit_definition *)g_tag_instances[unit->definition_index & k_tag_index_mask].bytes;
	if (TEST_FIELD_BIT(definition->unit.hides_attached_items))
	{
		s_item *item = ITEM_GET(weapon_index);
		if (!(item->object.object_flags_low & k_object_hidden))
		{
			if (object_root_is_in_clusters(weapon_index))
				object_relink_attached_lights(weapon_index, k_remove_attached_lights, 0, 0, false);
			item->object.object_flags |= k_object_hidden;
			object_refresh_cluster_record(weapon_index);
		}
	}
}

// Keeps the pose while physics moves the item. Rebuilds orientations from the matrices on release.
static inline void item_node_orientations_set_valid(long object_index, bool valid)
{
	s_item *item = ITEM_GET(object_index);

	if (object_index != NONE && item->object.node_orientations_offset != NONE)
	{
		if (valid)
		{
			bit_vector_set(&item->object.object_flags, _object_keeps_node_orientations_bit, true);
		}
		else
		{
			if (bit_vector_test(&item->object.object_flags, _object_keeps_node_orientations_bit))
				object_orientations_from_matrices(object_index, 0);
			bit_vector_set(&item->object.object_flags, _object_keeps_node_orientations_bit, false);
		}
	}
}

/* Tell the compiler that execution cannot reach this case. The separate helper preserves
   the last comparison in the original's switch. */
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
	s_item_definition *definition = (s_item_definition *)
		g_tag_instances[item->object.definition_index & k_tag_index_mask].bytes;

	// Only items linked to the level take part in physics.
	bool is_in_clusters = bit_vector_test(&item->object.object_flags, _object_in_clusters_bit);
	if (is_in_clusters)
	{
		bool orientations_valid = bit_vector_test(&ITEM_GET(object_index)->object.object_flags, _object_keeps_node_orientations_bit);
		if (!orientations_valid)
			item_node_orientations_set_valid(object_index, true);
		item_stand_upright(object_index);
		if (!field_bit_test(item->object.motion_state_flags, _object_motion_at_rest_bit))
		{
			real seconds = component_time_step();
			vector3f platform_velocity;
			vector3f velocity;
			vector3f angular_velocity;
			point3f end_point;
			bool came_to_rest = false;
			vector3f impact_velocity = item->object.velocities.linear;
			s_item_impact collision;

			// Landing and bounce use the rider's relative velocity when it turns with the platform.
			// Otherwise they use its velocity before subtracting the platform's displacement per second.
			bool moved_with_platform = object_move_with_platform(object_index, &platform_velocity, true, &impact_velocity);
			velocity = item->object.velocities.linear;
			angular_velocity = item->object.velocities.angular;
			bool no_gravity = bit_vector_test(&definition->flags, _item_no_gravity_bit);
			if (!no_gravity)
			{
				velocity.k -= physics_gravity_get() * seconds;
				impact_velocity.k -= physics_gravity_get() * seconds;
			}
			// Trace the path to the end of the tick. A hit gives the contact point in collision.point and
			// leaves end_point at the end of the path.
			point_offset_along_vector(&item->object.position, &velocity, seconds, &end_point);
			bool update_position = true;
			if (collision_test_points(k_collision_item_placement_mask, &item->object.position, &end_point,
				item->item.ignore_object_index, NONE, (s_collision_test_result *)&collision))
			{
				// Only the component into the surface counts toward a slow landing.
				bool flat = collision.normal.k > k_minimum_support_normal_z;
				bool slow = -dot3f(&collision.normal, &impact_velocity) < k_slow_impact_speed;
				bool can_rest = false;

				// The item's own sound uses the offset end point. Material effects use the contact point.
				vector3f_add_scaled((vector3f *)&end_point, &collision.normal, k_item_surface_clearance, (vector3f *)&end_point);
				item_play_impact_effects(object_index, &velocity, &collision, &end_point);
				// Level geometry always qualifies as support. Objects have their own rules.
				switch (collision.type)
				{
				case _collision_hit_level:
				case _collision_hit_instance:
					can_rest = true;
					break;
				case _collision_hit_object:
					{
						s_object_header_datum *header = &((s_object_header_datum *)g_object_headers->data)
							[collision.struck_object_index & k_object_pool_index_mask];

						// Scenery, machines, controls and light fixtures
						// can support items regardless of their tag flags.
						// Other objects need the carries_objects flag.
						if ((1 << header->type) & (k_object_device_mask | k_object_scenery_flag))
						{
							can_rest = true;
						}
						else
						{
							s_object_common_datum *other = header->object;
							s_object_definition *other_definition = (s_object_definition *)
								g_tag_instances[other->definition_index & k_tag_index_mask].bytes;

							can_rest = field_bit_test(other_definition->flags, _definition_carries_objects_bit);
						}
					}
					break;
				}
				// A slow hit can settle on a flat support at once. After four slow
				// bounces the next slow hit ignores slope and support.
				// A scrolling surface keeps the item moving in either case.
				if (((can_rest && flat && slow) || (slow && item->item.rest.slow_impact_count >= k_slow_bounces_before_rest)) &&
					!(collision.surface_flags & k_surface_moves_things_flag))
				{
					item->item.rest.slow_impact_count = 0;
					end_point = collision.point;
					item_align_to_surface(object_index, &collision.normal, &collision.point, &end_point);
					velocity = *g_real_math_zero_vector3d;
					update_position = false;
					vector3f_scale(&collision.normal, dot3f(&angular_velocity, &collision.normal), &angular_velocity);
					item->item.spin.axis = collision.normal;
					came_to_rest = true;
					object_set_physics_at_rest(object_index, true);
					// Remember the surface to check for breakage or the node to follow as it moves.
					switch (collision.type)
					{
					case _collision_hit_level:
					case _collision_hit_instance:
						word_flags_set(&item->item.flags, _item_rests_on_structure_bit, true);
						word_flags_set(&item->item.flags, _item_rests_on_object_bit, false);
						item->item.rest.surface.bsp_index = g_scenario_loaded_structure;
						item->item.rest.surface.instance_index = (short)collision.geometry_instance_index;
						item->item.rest.surface.surface_index = (short)collision.surface_index;
						item->item.rest.surface.surface_flags = collision.surface_flags;
						item->item.rest.surface.breakable_index = collision.breakable_index;
						break;
					case _collision_hit_object:
						{
							transform4x3f *matrix = object_node_transform(collision.struck_object_index, collision.node_index);

							word_flags_set(&item->item.flags, _item_rests_on_structure_bit, false);
							word_flags_set(&item->item.flags, _item_rests_on_object_bit, true);
							item->item.rest.support.object_index = collision.struck_object_index;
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
					real bounce;

					// A fast hit resets the count. Glancing blows bounce harder off a steep face.
					item->item.rest.slow_impact_count = slow ?
						(item->item.rest.slow_impact_count + 1 > k_maximum_slow_impact_count ?
							k_maximum_slow_impact_count : item->item.rest.slow_impact_count + 1) : 0;
					real approach = dot3f(&collision.normal, &impact_velocity);
					if ((can_rest && flat) || -approach > k_hard_impact_speed)
						bounce = approach * k_normal_bounce_factor;
					else
						bounce = approach * k_glancing_bounce_factor;
					if (collision.type != _collision_hit_level && collision.type != _collision_hit_instance)
					{
						if (bounce > k_maximum_object_bounce)
							bounce = k_maximum_object_bounce;
					}
					if (field_bit_test(collision.surface_flags, _surface_moves_things_bit) && collision.type == _collision_hit_level)
					{
						// The scrolling texture gives the surface a velocity called the flow.
						// Across the flow, the item accelerates in its current direction if its speed
						// is below the sideways limit. Along the flow, it accelerates until it reaches
						// the flow speed. Against the flow, it accelerates backward at any speed.
						// Zero counts as positive in both tests. Even a grazing hit adds a minimum
						// amount of velocity along the surface normal.
						vector3f flow;

						if (structure_get_surface_velocity(
							((s_bsp3d *)g_structure_collision_bsp)->surfaces[collision.surface_index].material_index, &flow))
						{
							real length = vector3f_normalize_get_length(&flow);

							if (length != 0.0f)
							{
								real step = component_time_step() * k_scroll_acceleration;
								vector3f side;

								item_cross_product(&collision.normal, &flow, &side);
								real side_speed = dot3f(&side, &impact_velocity);
								if ((side_speed >= 0.0f ? side_speed : -side_speed) < k_scroll_side_speed_limit)
									vector3f_add_scaled(&velocity, &side, side_speed < 0.0f ? -step : step, &velocity);
								real flow_speed = dot3f(&flow, &velocity);
								if (flow_speed < length)
									vector3f_add_scaled(&velocity, &flow, flow_speed < 0.0f ? -step : step, &velocity);
								bounce = -approach;
								bounce = (bounce < k_minimum_scroll_bounce_speed ?
									k_minimum_scroll_bounce_speed : bounce) * k_scroll_bounce_factor;
							}
						}
					}
					vector3f_add_scaled(&velocity, &collision.normal, bounce, &velocity);
					end_point = collision.point;
					// The solid test reads only the ray origin, so the endpoint alone suffices.
					// If the hit lies inside solid geometry, step out along the
					// normal before falling back to the previous position.
					if (collision_point_is_inside_solid(k_collision_item_placement_mask, (s_vehicle_ray *)&end_point, object_index, NONE))
						vector3f_add_scaled((vector3f *)&collision.point, &collision.normal, k_item_surface_clearance, (vector3f *)&end_point);
					if (collision_point_is_inside_solid(k_collision_item_placement_mask, (s_vehicle_ray *)&end_point, object_index, NONE))
						end_point = item->object.position;
				}
				item->item.ignore_object_index = NONE;
			}
			// Restore the platform contribution before giving the new velocity to Havok.
			if (update_position)
				object_set_position_and_axes(object_index, &end_point, NULL, NULL, &collision.end_location, false);
			if (moved_with_platform)
				vector3f_add(&platform_velocity, &velocity, &velocity);
			object_store_velocities(object_index, &velocity, &angular_velocity, false);
			havok_object_set_velocity(object_index, &velocity, &angular_velocity, true);
			if (came_to_rest)
				item_update_spin(object_index);

			// A moving item on the cleanup list gets at least another 15 seconds.
			bool on_garbage_list = bit_vector_test(&item->object.object_flags, _object_on_garbage_list_bit);
			if (on_garbage_list)
				object_garbage_update(object_index, true,
					real_to_long((real)g_game_time_globals->ticks_per_second * k_moving_item_cleanup_seconds));
		}
		// At rest rotate about the ground marker when possible. In flight rotate the axes directly.
		if (TEST_FIELD_BIT(item->item.is_spinning))
		{
			s_object_marker marker;

			if (field_bit_test(item->object.motion_state_flags, _object_motion_at_rest_bit) &&
				item_marker_get(object_index, _marker_item_ground, &marker))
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

/* Advances the item by one tick and returns true to keep it awake for another update.
   The tick that requests deletion after a detonation still returns true.
   In the level's clusters, check the support under a resting item, damp its spin and advance
   the detonation timer. If the support breaks or disappears, gravity can start the item
   falling again. Request any needed textures and finish with the motion update. */
// @retail 0x10b4d0
bool __stdcall item_advance_tick(long object_index)
{
	s_item *item;
	s_item_definition *definition;
	item = ITEM_GET(object_index);
	definition = (s_item_definition *)g_tag_instances[item->object.definition_index & k_tag_index_mask].bytes;
	bool keep_awake = false;
	if ((bool)((item->object.object_flags >> _object_in_clusters_bit) & 1))
	{
		if (item->object.motion_state_flags & k_motion_at_rest)
		{
			if (!(bool)((definition->flags >> _item_no_gravity_bit) & 1))
			{
				if (TEST_FIELD_BIT(item->item.rests_on_structure) && item->item.rest.surface.bsp_index == g_scenario_loaded_structure)
				{
					// A broken support releases the item with one tick of gravity.
					if (item->item.rest.surface.surface_flags & k_surface_breakable_flag)
					{
						if (!(byte)breakable_surface_is_intact(item->item.rest.surface.instance_index,
							item->item.rest.surface.breakable_index))
						{
							vector3f velocity;

							word_flags_set(&item->item.flags, _item_rests_on_structure_bit, false);
							vector3f_scale(g_real_math_down3d, g_game_time_globals->seconds_per_tick * g_physics_globals->gravity, &velocity);
							item_apply_impulse(&velocity, object_index, false);
						}
						keep_awake = true;
					}
				}
				else if (TEST_FIELD_BIT(item->item.rests_on_object))
				{
					// Follow the point saved in the supporting node until that object disappears.
					long support_index = item->item.rest.support.object_index;
					if (object_try_get(support_index, k_item_support_type_mask))
					{
						point3f point;
						transform4x3f_apply_point(object_node_transform(support_index, item->item.rest.support_node_index),
							&item->item.rest.support.point, &point);
						item_align_to_surface(object_index, &item->item.spin.axis, &point, NULL);
					}
					else
					{
						vector3f velocity;

						vector3f_scale(g_real_math_down3d, g_game_time_globals->seconds_per_tick * g_physics_globals->gravity, &velocity);
						word_flags_set(&item->item.flags, _item_rests_on_object_bit, false);
						item_apply_impulse(&velocity, object_index, false);
					}
					keep_awake = true;
				}
			}
			// Angular velocity decays before the spin flag is updated.
			if (TEST_FIELD_BIT(item->item.is_spinning))
			{
				vector3f_scale(&item->object.velocities.angular, k_rest_spin_decay, &item->object.velocities.angular);
				item_update_spin(object_index);
				keep_awake = true;
			}
		}
		// Moving items need another update after the physics step.
		if (!(item->object.motion_state_flags & k_motion_at_rest))
		{
			object_request_late_update(object_index);
			keep_awake = true;
		}
		if (item->item.detonation_ticks > 0)
		{
			--item->item.detonation_ticks;
			// Distributed clients count down too, but leave the blast, damage and deletion to the host.
			if (g_current_game->simulation_mode != _simulation_distributed_client && item->item.detonation_ticks == 0)
			{
				s_damage_owner owner;
				object_get_owner(object_index, &owner);
				long damage_index = definition->detonation_damage.tag_index;
				if (damage_index != NONE)
				{
					point3f position;
					// The blast uses the item position for both the search and the distance test.
					s_damage_event blast;
					object_get_world_position(object_index, &position);
					damage_event_initialize(&blast, damage_index);
					blast.attack_category = _damage_kind_item_detonation;
					blast.owner = owner;
					blast.scale = 1.0f;
					object_get_root_location(object_index, &blast.location);
					blast.origin = position;
					blast.position = position;
					damage_apply_in_radius(&blast, NONE);
				}
				// The effect and the blast share the same player, object and team fields.
				effect_start_at_object_position(object_index, (s_effect_owner const *)&owner, 0.0f,
					definition->detonation_effect.tag_index, 0.0f, NULL, NULL);
				object_request_deletion(object_index);
			}
			keep_awake = true;
		}
		// An item can request textures here if it has an object credited for its effects.
		// Outside the clusters it needs a parent instead.
		// The bitmap list reads the count and address from the tag block.
		if (item->object.owner_object_index != NONE && definition->bitmaps.count > 0)
			bitmap_references_request_textures((s_bitmap_tag_reference_list *)&definition->bitmaps);
	}
	else
	{
		if (item->object.parent_index != NONE && definition->bitmaps.count > 0)
			bitmap_references_request_textures((s_bitmap_tag_reference_list *)&definition->bitmaps);
	}
	item_update_motion(object_index);
	return keep_awake;
}
