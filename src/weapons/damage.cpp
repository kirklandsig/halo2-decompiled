// @flags /O2 /Ob1 /arch:SSE /Gr
/* Applies hits and blasts to objects, from armor and shields through body vitality and damage to riders.
   A damage region takes damage in stages. A model region is a visible part of the object.
   A stage can change which version of a model region is visible (its permutation).
   A model variant can attach other objects, called variant children, to the parent.
   A model target names a marker (a point and orientation on the model).
   It can also name a damage region to hit.
   Breaking a constraint (a physics joint) can detach whole groups of model regions.

   Hits enter at damage_apply_to_object and blasts at damage_apply_in_radius. object_advance_timers
   handles recharge, delayed destruction and pending deaths. object_heal and object_start_shield_overcharge
   restore health and charge shields. object_get_damage_owner finds who gets credit for a hit.
   damage_advance_region_level tests stages after a hit. damage_destroy_region forces a region
   to full damage. damage_apply_constraint_changes breaks and loosens joints and lets detached parts go.
   damage_apply_aftermath handles reactions, impulses and scoring.

   In distributed play the host decides the outcome. A distributed client plays local effects
   and receives damage reports and region changes from the host. In synchronous play each
   machine works out the damage. */

#include "collision_flags.h"
#include "object_kinds.h"
#include "object_region_choices.h"
#include "object_drawing_state.h"
#include "unit_request_dispatch.h"
#include "base_definitions.h"
#include "layout_checks.h"
#include "model_tag.h"
#include "damage_report.h"
#include "damage.h"
#include "game_allegiances.h"
#include "damage_event.h"
#include "material_impact_response.h"
#include "character_tag_accessors.h"
#include "creature_datum.h"
#include "player_datum.h"
#include "unit_record.h"
#include "player_queries.h"
#include "bit_vector.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include "random_fraction.h"
#include "effects.h"
#include "effect_instances.h"
#include "object_tag_definitions.h"
#include "units.h"
#include "object_markers.h"
#include "object_queries.h"
#include "script_object_list.h"
#include "vector_products.h"
#include "unit_weapon_views.h"
#include "impacts.h"
#include "unit_requests.h"
#include <math.h>
#include <string.h>
#include "record_pool.h"

#include "hud_messages.h"
#include "actor_datum.h"
#include "collision_test_points.h"
#include "collision_result.h"
#include "object_lifecycle.h"
#include "object_memory_and_update.h"
#include "object_function_lookup.h"
#include "simulation_object_state.h"
#include "simulation_unit_events.h"
#include "unit_object_type.h"
#include "x87_round.h"
#include "game_loop.h"
#include "physics_model_body_assembly.h"
#include "physics_model_body_groups.h"
#include "physlib_body_states.h"
#include "physics_constraint_iterator.h"
#include "unit_accessors.h"
#include "object_script_values.h"
#include "bitstream_vectors.h"
#include "string_handles.h"
#include "vector_magnitudes.h"
#include "value_limits.h"
#include "ai_team_sides.h"
#include "port_differences.h"

// A tag is a named block of game data in the map.
// The casts select the damage view of an object record and the record for each tag type.
// Unit, biped and vehicle casts expose fields outside the damage view. Pool data starts as bytes.
// object_get_damage_info, character_vitality_settings_get and the region choice lookup give addresses as longs.
// Effects and damage use the same layout for the player, object and team credited with a hit.
#define DAMAGE_OBJECT(index) ((s_damage_object *)OBJECT_DATUM_AT(index))
// Read the type from the slot header even when the object is at hand.
#define DAMAGE_OBJECT_TYPE_FLAG(index) \
	(1 << ((s_object_header_datum *)g_object_headers->data)[(index) & k_object_pool_index_mask].type)

// Some table walks need byte strides to match the original code, including in their callers.
// These model arrays use an unsigned stride. TABLE_ENTRY uses a signed stride.
#define DAMAGE_MODEL_ENTRY(type, array, index) ((type *)((byte *)(array) + (index) * sizeof(type)))

enum
{
	_region_shield_depleted_bit = 2,
	_seat_reveal_occupant_bit = 19,
	k_reveal_occupant_damage_state = 3,
	k_damage_pair_count = 2,
	_damage_effect_object_marker = 2,
	k_damage_effect_marker_count = 3,
	k_permanent_shield_stun = 0x7fff,
	k_damage_timer_limit = 0x7f,
	k_melee_recharge_stun_ticks = 10,
	/* Rows of the difficulty table. The first two are for game_get_campaign_modifier,
	   the other three for game_get_allegiance_modifier. */
	_campaign_enemy_damage = 0,
	_campaign_creature_survival = 8,
	_allegiance_body_capacity = 1,
	_allegiance_shield_capacity = 2,
	_allegiance_recharge = 3
};

#define k_forced_death_base_damage 3.4028235e38f
#define k_overcharged_shield 3.0f
#define k_overcharge_gain 2.0f
#define k_overcharge_seconds 2.0f
#define k_overcharge_drain_seconds 90.0f
#define k_initial_overcharge_shield 0.01f
#define k_default_damage_fade_seconds 2.0f
#define k_blast_surface_tolerance 0.05f
#define k_biped_blast_effect_threshold 10.0f
#define k_vehicle_exit_minimum_vitality 0.25f
#define k_impulse_threshold 0.001f
#define k_item_detonation_scale_threshold 0.5f
#define k_campaign_impulse_multiplier 3.0f
#define k_blast_impulse_lift 0.15f
#define k_extra_throw_lift 0.3f
#define k_heavy_object_impulse_threshold 0.3f
#define k_creature_survival_scale 0.5f
#define k_damage_level_scale 255.0f

// The first two are bits of ai_combat_flags, the others of a vehicle's damage_flags. Destruction stages set them all.
// The effects of _combat_restriction_2_bit and of the four numbered vehicle bits are unknown.
enum
{
	_combat_restriction_2_bit = 2,
	_drop_both_weapons_bit = 3,
	_vehicle_damage_0_bit = 0,
	_vehicle_damage_1_bit = 1,
	_vehicle_damage_2_bit = 2,
	_vehicle_damage_3_bit = 3,
	_vehicle_reduce_acceleration_bit = 4,
	_vehicle_halve_acceleration_bit = 5
};

// What a damage stage does to joints (s_damage_info_stage::constraint_action)
enum
{
	_constraint_action_none,
	_constraint_break_one,
	_constraint_break_group,
	_constraint_loosen_one,
	_constraint_loosen_group
};

// The four starting points around a blast from which damage_path_is_blocked looks for a unit behind cover
enum
{
	_blast_ray_side,
	_blast_ray_opposite_side,
	_blast_ray_up,
	_blast_ray_down,
	k_blast_ray_count
};

template <typename t_element>
struct s_tag_block_of
{
	long count;
	t_element *elements;
};

/* The damage table of the game globals: for each damage group, the factor for each armor type. Both lists are
   sorted for binary search. */
struct s_armor_modifier
{
	long armor;
	real multiplier;
};

struct s_damage_group
{
	long name;
	s_tag_block_of<s_armor_modifier> armor_modifiers;
};

struct s_damage_table
{
	s_tag_block_of<s_damage_group> damage_groups;
};

/* Records damage, recovery and pending death. With damage info, object_advance_timers clears
   all three kill requests and makes one attempt, which distributed clients skip.
   Overcharge aims for triple shield strength. A seated rider can defer vehicle death.
   last_rider_died triggers depletion on a later tick. A living rider's exit can cancel deferral.
   For positive body damage, cannot_die keeps vitality at or above 0.0001. */
struct s_damage_object_flags
{
	word unknown0 : 1;
	word shield_damaged : 1;
	word body_depleted : 1;
	word shield_depleted : 1;
	word shield_is_overcharging : 1;
	word kill_requested : 1;
	word reactionless_kill_requested : 1;
	word is_invulnerable : 1;
	word body_recharging : 1;
	word shield_recharging : 1;
	word unscored_kill_requested : 1;
	word overrides_shield_damage_decay : 1;
	word defers_vehicle_death : 1;
	word last_rider_died : 1;
	word cannot_die : 1;
};

enum e_damage_object_flag
{
	_damage_object_flag_shield_damaged_bit = 1,
	_damage_object_flag_shield_depleted_bit = 3,
	_damage_object_flag_shield_is_overcharging_bit = 4,
	_damage_object_flag_kill_requested_bit = 5,
	_damage_object_flag_reactionless_kill_requested_bit = 6,
	_damage_object_flag_body_recharging_bit = 8,
	_damage_object_flag_unscored_kill_requested_bit = 10,
	_damage_object_flag_last_rider_died_bit = 13
};

/* The part of an object record that the damage code uses. Only units have the fields
   from actor_index onward. Body and shield vitality are fractions of their
   maxima. An overcharged shield can reach 3. Recent and lingering damage normally peak at 1 and fade.
   Stun delays recharge. A shield stun of k_permanent_shield_stun never counts down. Destruction stages can set bits 0 to 3
   of ai_combat_flags. */
struct s_damage_object
{
	long tag_index;
	union
	{
		byte flags[4];
		dword flags_word;
		struct
		{
			dword unknown0 : 26;
			dword is_variant_child : 1;
			dword : 5;
		} object_flags;
	};
	byte unknown08[4];
	long next_sibling_index;
	long first_child_object_index;
	long parent_object_index;
	byte attached_node_index; /* node on the parent */
	byte ai_combat_flags;
	byte unknown1a[0x30 - 0x1a];
	point3f bounds_center;
	real bounds_radius;
	byte unknown40[0xaa - 0x40];
	byte type;
	byte unknownab[0xb4 - 0xab];
	long physlib_component_index;
	byte unknownb8[0xc2 - 0xb8];
	short owner_team;
	long owner_player_index;
	long owner_object_index;
	byte unknowncc[0xd4 - 0xcc];
	long replication_index;
	byte unknownd8[0xe0 - 0xd8];
	word broken_constraint_mask;
	word loosened_constraint_mask;
	real maximum_body_vitality;
	real maximum_shield_vitality;
	real body_vitality;
	real shield_vitality;
	real recent_shield_damage;
	real recent_body_damage;
	real lingering_shield_damage;
	real lingering_body_damage;
	short shield_stun_ticks;
	short body_stun_ticks;
	byte shield_damage_ticks;
	byte body_damage_ticks;
	union
	{
		s_damage_object_flags damage_flags;
		word damage_flags_word;
	};
	byte unknown10c[0x120 - 0x10c];
	short region_states_size;
	short region_states_offset; /* byte offset from this object to its s_object_region_state array */
	byte unknown124[0x12c - 0x124];
	long actor_index;
	byte unknown130[0x138 - 0x130];
	short team;
	byte unknown13a[2];
	long player_index;
	byte unknown140[0x168 - 0x140];
	vector3f aim_direction;
	byte unknown174[0x1fc - 0x174];
	short parent_seat_index;
	byte unknown1fe[0x248 - 0x1fe];
	long driver_index;
};
CHECK_OFFSET(s_damage_object, ai_combat_flags, 0x19);

extern short g_surface_material_none;

extern s_damage_owner const g_damage_empty_owner = { NONE, NONE, NONE };
s_damage_owner const *g_damage_owner_none = &g_damage_empty_owner;

/* Collects what a hit or a destroyed region does to one object: the damage left to spend, the
   shares taken from shield and body, the joints to break or loosen and the outcome flags
   (k_damage_result_ in damage_report.h).
   Each object starts with the damage left by its parent. Body and shield damage are fractions
   of their respective capacities. After both, an object with physics applies its joint changes
   to the original target. Body depletion handles its own joint changes separately. */
struct s_damage_object_result
{
	s_model_surface_material *hit_material;
	s_damage_info *damage_info;
	short reaction_animation_index;
	byte unknown0a[2];
	long hit_region_index;
	long hit_node_index;
	long impact_normal_address; /* zero if the hit supplied no normal vector */
	real base_damage;
	real damage;
	real shield_damage;
	real other_damage;  /* Stays zero but counts when choosing which vitality to report. */
	real body_damage;
	// The joint selectors and bit setters treat both shorts as unsigned masks.
	short constraints_to_break;
	short constraints_to_loosen;
	dword flags;
};

/* The hit calculation uses the part of s_damage_definition beginning at side_effect. */
struct s_damage_effect_tag
{
	byte unknown00[offsetof(s_damage_definition, side_effect)];
	s_damage_effect_definition definition;
};
CHECK_SIZE(s_damage_object_result, 0x34);
CHECK_OFFSET(s_damage_object_result, damage, 0x1c);
CHECK_OFFSET(s_damage_effect_tag, definition, 0x10);

// What a damage stage requires and does (s_damage_info_stage::flags in model_tag.h). The two that deplete the body
// differ in who prevents it: any rider for the first, a player riding along in the campaign for the second.
enum
{
	k_damage_stage_deplete_if_empty = 0x1,
	k_damage_stage_restrict_melee = 0x2,
	k_damage_stage_block_firing = 0x4,
	k_damage_stage_combat_restriction_2 = 0x8,
	k_damage_stage_drop_both_weapons = 0x10,
	_damage_stage_disable_first_barrel_bit = 5,
	k_damage_stage_disable_first_barrel = 1 << _damage_stage_disable_first_barrel_bit,
	k_damage_stage_disable_second_barrel = 0x40,
	k_damage_stage_delete_object = 0x80,
	_damage_stage_damage_first_barrel_bit = 8,
	k_damage_stage_damage_first_barrel = 1 << _damage_stage_damage_first_barrel_bit,
	k_damage_stage_damage_second_barrel = 0x200,
	k_damage_stage_vehicle_bit_0 = 0x400,
	k_damage_stage_vehicle_bit_1 = 0x800,
	k_damage_stage_vehicle_bit_2 = 0x1000,
	k_damage_stage_vehicle_bit_3 = 0x2000,
	k_damage_stage_reduce_acceleration = 0x4000,
	k_damage_stage_halve_acceleration = 0x8000,
	k_damage_stage_deplete_unless_campaign_player = 0x10000,
	k_damage_stage_detonate = 0x20000,
	k_damage_stage_deplete_variant_children = 0x80000,
	_damage_stage_unattached_effect_bit = 20,
	k_damage_stage_unattached_effect = 1 << _damage_stage_unattached_effect_bit,
	k_damage_stage_at_most_threshold = 0x200000,
	k_damage_stage_select = 0x400000,
	k_damage_stage_requires_selection = 0x800000,
	k_damage_stage_excludes_selection = 0x1000000
};

// How hits, death and repair affect a damage region (s_damage_info_region::flags)
enum
{
	k_damage_region_absorbs_hit = 0x1,
	k_damage_region_destroy_on_depletion = 0x2,
	k_damage_region_wait_for_riders = 0x4,
	k_damage_region_destroy_with_object = 0x8,
	k_damage_region_restorable = 0x10,
	k_damage_region_lethal = 0x80,
	k_damage_region_unshielded = 0x100
};

// How hits pass between an object and its children, and what is protected (s_damage_info::flags)
enum
{
	k_damage_info_shield_covers_children = 0x1,
	k_damage_info_body_covers_children = 0x2,
	k_damage_info_blast_hits_children = 0x8,
	_damage_info_skip_parent_body_bit = 4,
	k_damage_info_skip_parent_body = 1 << _damage_info_skip_parent_body_bit,
	k_damage_info_protected_body = 0x20,
	_damage_info_skip_parent_shield_bit = 6,
	k_damage_info_skip_parent_shield = 1 << _damage_info_skip_parent_shield_bit,
	k_damage_info_cannot_die = 0x80,
	k_damage_info_attached_shot_hits_riders = 0x100
};

struct s_damage_node
{
	short reaction_animation_index;
	byte unknown02[0x10 - 2];
};
CHECK_SIZE(s_damage_node, 0x10);


/* Creature-only area damage requires this flag in s_creature_definition. */
enum { k_creature_accepts_creature_only_damage = 1 << 1 };

#ifndef CEILING
#define CEILING(n,ceiling) ((n)>(ceiling)?(ceiling):(n))
#endif
#ifndef FLOOR
#define FLOOR(n,floor) ((n)<(floor)?(floor):(n))
#endif

enum
{
	k_maximum_area_of_effect_objects = 64
};

real game_get_campaign_modifier(short row);
real random_draw_fraction(dword *seed);

void object_wake_with_parents(long object_index);
void __stdcall object_request_deletion(long object_index);
void object_refresh_cluster_record(long object_index);
/* This declaration order keeps physlib_evict_object, physlib_memory_relieve_pressure and
   physlib_enforce_entity_limit consistent with the original's code. */
void __stdcall damage_apply_constraint_changes(long object_index, short break_mask, short loosen_mask);
void damage_apply_default_kill(long object_index, s_damage_owner const *owner, bool suppress_reaction, bool unscored,
	bool team_change_kill);
void __stdcall damage_destroy_region(s_damage_info *info, long object_index, s_damage_owner const *owner, long region_index,
	s_damage_object_result *accumulator);
void __stdcall damage_destroy_region_stage(long stage_index, s_damage_info *info, long object_index,
	s_damage_owner const *owner,
	long region_index, s_damage_object_result *accumulator);
void damage_start_stage_effect(long object_index, long marker_name, long effect_index, s_damage_owner const *owner,
	bool is_unattached);
void simulation_event_send_section_damage(long object_index, long region_index, long stage_index, long delay_effect_only);
void __stdcall biped_spawn_characters_on_death(long object_index);
long effect_start_at_object_position(long object_index, s_effect_owner const *owner, real scale_a, long tag_index,
	real scale_b, point3f const *tint_color, vector3f const *direction);
void __stdcall object_set_region_state_flag(long object_index, long region_index, long bit_index, long bit_mask);
short __stdcall objects_search_by_radius(long partition_mask, dword type_mask, void const *location, point3f const *position,
	real radius, long *objects, short maximum_count);
void __stdcall damage_apply_area_to_object(s_damage_event *event, long object_index, bool child);
real vector3f_normalize_get_length(vector3f *vector);
void object_find_surface_point(long object_index, point3f const *origin, point3f *surface_point, vector3f *normal);
bool damage_path_is_blocked(long object_index, point3f const *point, s_damage_event const *event);
long unit_get_player_index(long unit_index);
void __stdcall camera_effects_on_damage(long user_index, long definition_index, void *owner, void *direction, long unused,
	real flash_scale, real feedback_scale, bool lights_indicators);
bool physlib_component_has_fixed_body(s_physlib_component const *component);

void __stdcall breakable_surface_apply_area_damage(s_damage_event const *event);

real game_get_allegiance_modifier(short row, short team);
bool object_dispatch_parent_destroyed(long object_index);
void simulation_entity_mark_changed(long index, dword mask);
void simulation_object_mark_changed(long object_index, dword mask);

typedef long (__stdcall *t_bsearch_compare_function)(const void *, const void *, const void *);
long binary_search_elements(const void *key, const void *base, long count, long element_size,
	t_bsearch_compare_function compare, const void *context);
long __stdcall cache_tag_group_compare(void const *left, void const *right, void const *context);

// Multiplies the factors of the damage table for both damage groups against both armor types. A pair that the
// table does not have counts as 1.
// @retail 0xd5bc0
real damage_get_armor_multiplier(long group_a, long group_b, long armor_a, long armor_b)
{
	s_damage_table *table = g_globals_tag->damage_table;
	real result = 1.0f;
	long groups[k_damage_pair_count] = { group_a, group_b };
	long armors[k_damage_pair_count] = { armor_a, armor_b };

	for (dword i = 0; i < NUMBEROF(groups); i++)
	{
		long group_key = groups[i];
		long group_index = binary_search_elements(&group_key, table->damage_groups.elements, table->damage_groups.count,
			sizeof(s_damage_group), cache_tag_group_compare, NULL);

		if (group_index == NONE)
			continue;

		s_damage_group *group = &table->damage_groups.elements[group_index];
		for (dword j = 0; j < NUMBEROF(armors); j++)
		{
			long armor_key = armors[j];
			long modifier_index = binary_search_elements(&armor_key, group->armor_modifiers.elements, group->armor_modifiers.count,
				sizeof(s_armor_modifier), cache_tag_group_compare, NULL);

			if (modifier_index != NONE)
				result *= group->armor_modifiers.elements[modifier_index].multiplier;
		}
	}
	return result;
}

/* Sets body and shield maxima from damage info or zero. Each non-null argument overrides
   its maximum. Only a positive maximum starts full.
   The inline keyword is there to match the original's code. */
// @retail 0xd5c90
inline void object_set_vitality_limits(
	long object_index, real *maximum_body_vitality, real *maximum_shield_vitality)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);
	real maximum_body = 0.0f;
	real maximum_shield = 0.0f;

	if (info)
	{
		maximum_body = info->maximum_body_vitality;
		maximum_shield = info->maximum_shield_vitality;
	}
	if (maximum_body_vitality)
		maximum_body = *maximum_body_vitality;
	if (maximum_shield_vitality)
		maximum_shield = *maximum_shield_vitality;

	object->maximum_body_vitality = maximum_body;
	object->maximum_shield_vitality = maximum_shield;
	object->body_vitality = maximum_body > 0.0f ? 1.0f : 0.0f;
	object->shield_vitality = maximum_shield > 0.0f ? 1.0f : 0.0f;
}

// Returns the maximum vitality of an object's body. For a unit the difficulty's factor for its team applies,
// unless ignore_difficulty is set.
// @retail 0xd5d20
real object_body_capacity(long object_index, bool ignore_difficulty)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	real result = object->maximum_body_vitality;

	if (!ignore_difficulty && ((1 << object->type) & k_object_unit_mask))
	{
		/* Written this way to match the original's code. */
		short team = object->team;
		result = game_get_allegiance_modifier(_allegiance_body_capacity, team) * result;
	}
	return result;
}

// Returns the maximum vitality of an object's shield. For a unit the difficulty's factor for its team applies,
// unless ignore_difficulty is set.
// @retail 0xd5d80
real object_shield_capacity(long object_index, bool ignore_difficulty)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	real result = object->maximum_shield_vitality;

	if (!ignore_difficulty && ((1 << object->type) & k_object_unit_mask))
	{
		short team = object->team;
		result = game_get_allegiance_modifier(_allegiance_shield_capacity, team) * result;
	}
	return result;
}

/* Sets up a hit for a damage tag in the loaded structure with no owner, no material and full scale.
   Stores the material through a pointer to match the original's code. */
// @retail 0xd6660
void damage_event_initialize(s_damage_event *event, long definition_index)
{
	memset(event, 0, sizeof(*event));
	event->definition_index = definition_index;
	short *material = &event->material_index.m_index;
	*material = g_surface_material_none;
	event->owner.object_index = NONE;
	event->owner.player_index = NONE;
	event->owner.team = NONE;
	event->owner_object_index = NONE;
	event->leaf_index = NONE;
	event->cluster_index = NONE;
	event->bsp_index = g_scenario_loaded_structure;
	event->ignored_object_index = NONE;
	event->scale = 1.0f;
	event->feedback_scale = 1.0f;
	event->damage_multiplier = 1.0f;
	event->shot_identifier = NONE;
	event->damage_kind = false;
}

// Heals a damaged body completely, unless it is depleted, and returns whether it did.
// @retail 0xd6790
bool object_heal(long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	bool result = false;

	if (!TEST_FIELD_BIT(object->damage_flags.body_depleted) && object->body_vitality < 1.0f)
	{
		object->body_vitality = 1.0f;
		s_damage_object *damage = DAMAGE_OBJECT(object_index);
		if (damage->replication_index != NONE)
			simulation_entity_mark_changed(damage->replication_index, k_object_body_vitality_flag);
		result = true;
	}
	return result;
}

// Requests a charge to triple shield strength. Returns true at or below normal strength,
// even if already charging. object_advance_timers adds charge only with damage settings,
// a positive shield maximum and a body that has not been depleted.
// @retail 0xd6af0
bool object_start_shield_overcharge(long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	bool result = object->shield_vitality <= 1.0f;

	if (result)
	{
		object->damage_flags.shield_is_overcharging = true;
		if (object->shield_vitality == 0.0f)
			object->shield_vitality = k_initial_overcharge_shield;
		object->shield_stun_ticks = 0;
	}
	return result;
}

// Tells the objects attached to an object that it is destroyed, and those attached to them in turn. Where one
// handles this itself, the objects attached to it are not told.
// @retail 0xd6b60
void __stdcall object_notify_children_of_destruction(long object_index)
{
	long child_index = DAMAGE_OBJECT(object_index)->first_child_object_index;

	while (child_index != NONE)
	{
		long next_index = DAMAGE_OBJECT(child_index)->next_sibling_index;

		if (!object_dispatch_parent_destroyed(child_index))
			object_notify_children_of_destruction(child_index);
		child_index = next_index;
	}
}

/* Writes the player, object and team credited with an object's actions. NONE gives an empty owner.
   For a unit with a driver, follow the driver and apply the same rules again.
   A unit without a driver gets credit itself if an actor or player controls it.
   Otherwise copy the owner stored in the object. */
// @retail 0xd66d0
void __stdcall object_get_damage_owner(long object_index, s_damage_owner *owner)
{
	if (object_index != NONE)
	{
		s_damage_object *object = DAMAGE_OBJECT(object_index);

		if ((1 << object->type) & k_object_unit_mask)
		{
			if (object->driver_index != NONE)
			{
				object_get_damage_owner(object->driver_index, owner);
				/* The test changes nothing. Written this way to match the original's code. */
				if (object->driver_index != NONE)
					return;
				return;
			}
			if (object->actor_index != NONE || object->player_index != NONE)
			{
				owner->object_index = object_index;
				owner->player_index = object->player_index;
				owner->team = object->team;
				return;
			}
		}
		owner->object_index = object->owner_object_index;
		owner->player_index = object->owner_player_index;
		owner->team = object->owner_team;
	}
	else
	{
		*owner = *g_damage_owner_none;
	}
}

// Marks the shield depleted once and requests its effect if the shield has a positive maximum and damage settings.
// _region_shield_depleted_bit can change the appearance of each model region.
// @retail 0xd6a70
void object_mark_shield_depleted(long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);

	if (!TEST_FIELD_BIT(object->damage_flags.shield_depleted))
	{
		s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);

		if (info && object->maximum_shield_vitality > 0.0f)
			effect_start_at_object_position(object_index, (s_effect_owner const *)g_damage_owner_none, 0.0f,
				info->shield_depleted_effect, 0.0f, NULL, NULL);
		object->recent_shield_damage = 0.0f;
		word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_depleted_bit, true);
		object_set_region_state_flag(object_index, NONE, _region_shield_depleted_bit, NONE);
	}
}

/* Marks body and shield depleted once. Except on distributed clients, it destroys flagged regions
   using stage_selected from the hit and requests outright kills for bipeds seated directly in the dying vehicle.
   Destroyed regions can request deletion of the object.
   Distributed clients also skip parent notification. Elsewhere, notify_parent can trigger
   the parent vehicle's deferred death when no other seated unit remains. That test includes
   riders on variant children. */
// @retail 0xd6800 standard
void __stdcall object_mark_body_depleted(long object_index, s_damage_owner const *owner, bool notify_parent, bool stage_selected)
{
	s_object_header_datum *datum =
		&((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
	s_damage_object *object = (s_damage_object *)datum->object;
	s_damage_object_result accumulator;

	if (TEST_FIELD_BIT(DAMAGE_OBJECT(object_index)->damage_flags.body_depleted))
		return;

	object->damage_flags.body_depleted = true;
	object_refresh_cluster_record(object_index);
	memset(&accumulator, 0, sizeof(accumulator));
	dword flags = accumulator.flags;

	if (stage_selected)
		flags |= k_damage_result_stage_selected;
	else
		flags &= ~k_damage_result_stage_selected;

	s_damage_object *notified = DAMAGE_OBJECT(object_index);

	accumulator.flags = flags;
	if (notified->replication_index != NONE)
		simulation_entity_mark_changed(notified->replication_index, k_object_dead_flag);

	// Set regions tied to body depletion to full damage and run or schedule eligible stages at zero vitality.
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);

		if (info)
		{
			for (long i = 0; i < info->region_count; i++)
			{
				if (info->regions[i].flags & k_damage_region_destroy_on_depletion)
					damage_destroy_region(info, object_index, owner, i, &accumulator);
			}
		}
	}

	// Request an outright kill for each biped seated directly in the dying vehicle.
	if (g_current_game->simulation_mode != _simulation_distributed_client && object->type == _object_kind_vehicle)
	{
		for (long child_index = object->first_child_object_index; child_index != NONE;)
		{
			s_damage_object *child = DAMAGE_OBJECT(child_index);

			if (child->type == _object_kind_biped && child->parent_seat_index != NONE)
				damage_apply_default_kill(child_index, owner, false, false, false);
			child_index = child->next_sibling_index;
		}
	}

	object_mark_shield_depleted(object_index);

	// Wake the parent to complete its deferred death if no other seated unit remains, alive or dead.
	if (g_current_game->simulation_mode != _simulation_distributed_client && object->parent_object_index != NONE && notify_parent)
	{
		s_damage_object *parent = DAMAGE_OBJECT(object->parent_object_index);

		if (TEST_FIELD_BIT(DAMAGE_OBJECT(object->parent_object_index)->damage_flags.defers_vehicle_death) &&
			((1 << parent->type) & k_object_vehicle_flag))
		{
			s_object_child_iterator iterator;
			bool last = true;

			unit_rider_iterator_begin(&iterator, object->parent_object_index);
			while (unit_rider_iterator_next(&iterator))
			{
				if (iterator.parent_seat_index != NONE && iterator.child_index != object_index)
					last = false;
			}
			if (last)
			{
				parent->damage_flags.last_rider_died = true;
				object_wake_with_parents(object->parent_object_index);
			}
		}
	}

	// Apply the constraint and deletion requests left by the destroyed regions.
	if (accumulator.constraints_to_break || accumulator.constraints_to_loosen)
		damage_apply_constraint_changes(object_index, accumulator.constraints_to_break, accumulator.constraints_to_loosen);
	if ((accumulator.flags & k_damage_result_delete_object) && g_current_game->simulation_mode != _simulation_distributed_client)
		object_request_deletion(object_index);
}

// Marks the body depleted, destroys flagged regions, lets a biped spawn characters,
// notifies attached objects and requests deletion.
// @retail 0xd6bc0
void __stdcall damage_destroy_object(long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_object_result accumulator;

	object_mark_body_depleted(object_index, g_damage_owner_none, true, false);

	s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);

	memset(&accumulator, 0, sizeof(accumulator));
	if (info)
	{
		for (long i = 0; i < info->region_count; i++)
		{
			if (info->regions[i].flags & k_damage_region_destroy_with_object)
				damage_destroy_region(info, object_index, g_damage_owner_none, i, &accumulator);
		}
	}
	if (object->type == _object_kind_biped)
		biped_spawn_characters_on_death(object_index);
	object_notify_children_of_destruction(object_index);
	object_request_deletion(object_index);
}

/* Tests whether a damage event can affect an object. The player-only test skips the normal owner,
   hostility and campaign exclusions. Hidden objects and objects pending deletion fail both tests. */
// @retail 0xd72e0
bool damage_can_affect_object(long object_index, s_damage_event const *event)
{
	s_object_header_datum *datum =
		&((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
	s_damage_definition *definition =
		(s_damage_definition *)g_tag_instances[event->definition_index & k_tag_index_mask].bytes;
	s_damage_object *object = (s_damage_object *)datum->object;
	bool result = false;

	if (!(datum->flags & k_object_header_pending_deletion) && !(object->flags[0] & k_object_hidden_flag))
	{
		if (definition->area_flags & k_area_players_only)
		{
			s_damage_object *unit = (s_damage_object *)object_try_get(object_index, k_object_unit_mask);
			long player_index = NONE;

			if (unit)
				player_index = unit->player_index;
			result = player_index != NONE;
		}
		else
		{
			dword flags = definition->hit_rules;

			if (!((flags & k_hit_rule_exclude_owner) && object_index == event->owner.object_index))
			{
				if (!((1 << object->type) & k_object_unit_mask))
					result = true;
				else if (!((flags & k_hit_rule_exclude_campaign_players) &&
					g_current_game->game_mode == _game_mode_campaign_level && object->player_index != NONE))
				{
					if (!(flags & k_hit_rule_enemies_only) || game_is_team_hostile(object->team, event->owner.team))
						result = true;
				}
			}
		}
	}
	return result;
}

// Returns whether any rigid body of the physics component is fixed. If so, the blast uses the object's
// bounds center to aim the impulse.
// @retail 0xd74b0 standard
bool physlib_component_has_fixed_body(s_physlib_component const *component)
{
	bool result = false;
	long count = component->rigid_bodies.size;

	for (long i = 0; i < count; i++)
	{
		if (component->rigid_bodies.data[i].rigid_body->m_fixed)
		{
			result = true;
			break;
		}
	}
	return result;
}

// Returns the first unit's player on the way from the object up its parent chain, or NONE
// if there is no unit or that unit has no player.
// @retail 0xd7ae0
long damage_get_target_player(long object_index)
{
	long result = NONE;

	while (object_index != NONE)
	{
		s_object_header_datum *datum = (s_object_header_datum *)datum_get_inlined(g_object_headers, object_index);

		if (datum && ((1 << datum->type) & k_object_unit_mask) && datum->object)
		{
			s_damage_object *unit = (s_damage_object *)object_try_get(object_index, k_object_unit_mask);

			long player_index = NONE;

			if (unit)
				player_index = unit->player_index;
			result = player_index;
			break;
		}
		object_index = DAMAGE_OBJECT(object_index)->parent_object_index;
	}
	return result;
}

/* Returns true if an eligible creature-only hit passes the target and survival tests.
   Failure clears *eligible. Under the single-creature rule, an earlier hit on this event spares the creature.
   Other damage returns false and leaves *eligible unchanged. */
// @retail 0xd73c0
bool damage_check_creature_hit(long object_index, s_damage_event const *event, bool *eligible)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_definition *definition =
		(s_damage_definition *)g_tag_instances[event->definition_index & k_tag_index_mask].bytes;
	bool result = false;

	if (*eligible && (definition->hit_rules & k_hit_rule_creatures_only))
	{
		*eligible = result;
		if (((1 << object->type) & k_object_creature_flag) &&
			TEST_FIELD_BIT(((s_creature_definition *)
				g_tag_instances[object->tag_index & k_tag_index_mask].bytes)->flags & k_creature_accepts_creature_only_damage) &&
			object_index != event->owner.object_index)
		{
			real survival_modifier = game_get_campaign_modifier(_campaign_creature_survival);

			*eligible = true;
			if ((definition->hit_rules & k_hit_rule_single_creature) && (event->flag_bytes[0] & k_damage_creature_hit))
				*eligible = false;
			if (survival_modifier > 0.0f &&
				random_draw_fraction(&g_random_seeds->deterministic_seed) < survival_modifier * k_creature_survival_scale)
				*eligible = false;
			else if (*eligible)
				result = true;
		}
	}
	return result;
}

/* Returns the outermost parent, or the object itself if it has no parent. NONE gives NONE.
   This is object_get_root written out here to match the original's code. */
PRIVATE inline long damage_object_root(long object_index)
{
	long root = NONE;

	while (object_index != NONE)
	{
		root = object_index;
		object_index = DAMAGE_OBJECT(object_index)->parent_object_index;
	}
	return root;
}

// Returns the squared distance between points, adding the terms in the original order.
static inline real damage_distance_squared3d(point3f const *first, point3f const *second)
{
	real dx = first->x - second->x;
	real dy = first->y - second->y;
	real dz = first->z - second->z;

	return dz * dz + dy * dy + dx * dx;
}

/* Applies a blast to the objects around the event's position and returns one of them, or NONE if none was tested.
   The first unit qualifies immediately. A later unit replaces it only if it still has a player
   after its test. With no units, the last object tested wins. Cover does not affect the choice.
   The function sets k_damage_blast on the caller's event.
   The search lists up to 64 objects, including players in the wider feedback radius.
   ignore_object_index skips a list entry. Hits can still reach it through attachments or seats.
   event->ignored_object_index excludes an object from cover tests and hits passed to riders. */
// @retail 0xd6c80
long __stdcall damage_apply_in_radius(s_damage_event *event, long ignore_object_index)
{
	// Search once at the largest radius apart from player feedback.
	s_damage_definition *definition =
		(s_damage_definition *)g_tag_instances[event->definition_index & k_tag_index_mask].bytes;
	real radius = MAX(definition->maximum_radius, MAX(definition->ai_impulse_radius, definition->shield_bypass_radius));
	point3f const *position = &event->position;
	long objects[k_maximum_area_of_effect_objects];
	// A zero type mask includes every type. A zero search mask includes both partitions
	// (collidable and noncollidable objects).
	long type_mask = (definition->area_flags & k_area_players_only) ? k_object_unit_mask : 0;
	long object_count = objects_search_by_radius(0, type_mask, &event->location, position, radius, objects,
		k_maximum_area_of_effect_objects);
	long last_object_index = NONE;
	long preferred_unit_index = NONE;

	event->flags |= k_damage_blast;

	// Add players whose root bounds reach only the wider feedback sphere.
	if (definition->player_radius > radius)
	{
		s_player_iterator iterator;

		iterator.data = g_player_records;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		// The three fields starting at data form the pool iterator.
		while ((iterator.player = (s_player_datum *)data_iterator_next_inlined((s_record_pool_iterator *)&iterator.data)) != NULL)
		{
			if (iterator.player->unit_index == NONE)
				continue;

			s_damage_object *root = DAMAGE_OBJECT(damage_object_root(iterator.player->unit_index));

			if (object_count >= k_maximum_area_of_effect_objects)
				continue;

			real inner = root->bounds_radius + radius;
			if (damage_distance_squared3d(&root->bounds_center, position) <= inner * inner)
				continue;

			real outer = definition->player_radius + root->bounds_radius;
			if (damage_distance_squared3d(&root->bounds_center, position) <= outer * outer)
				objects[object_count++] = iterator.player->unit_index;
		}
	}

	/* The test before the loop repeats the loop's own to match the original's code. */
	long i = 0;

	if (0 < object_count)
	{
		for (; i < object_count; i++)
		{
			long object_index = objects[i];

			if (definition->area_flags & k_area_players_only)
			{
				s_damage_object *unit = (s_damage_object *)object_try_get(object_index, k_object_unit_mask);
				if (!unit || unit->player_index == NONE)
					continue;
			}
			if (object_index == ignore_object_index)
				continue;

			// Copy the event so falloff and hit flags stay local to this target and its attachments.
			s_damage_object *unit = (s_damage_object *)object_try_get(object_index, k_object_unit_mask);
			s_damage_event copy = *event;

			damage_apply_area_to_object(&copy, object_index, false);
			last_object_index = object_index;

			// Prefer a player unit for the return value, even if cover blocked the blast.
			if (unit)
			{
				if (preferred_unit_index == NONE)
				{
					preferred_unit_index = object_index;
				}
				else
				{
					// The second lookup checks the same unit after the blast.
					s_damage_object *rechecked_unit = (s_damage_object *)object_try_get(object_index, k_object_unit_mask);
					if (rechecked_unit && rechecked_unit->player_index != NONE)
						preferred_unit_index = object_index;
				}
			}
		}
	}

	// Distributed clients leave breakable surfaces to the host.
	if (g_current_game->simulation_mode != _simulation_distributed_client)
		breakable_surface_apply_area_damage(event);

	return preferred_unit_index != NONE ? preferred_unit_index : last_object_index;
}

/* Applies a blast to one object, scaling by distance to its surface and angle within the cone.
   The model can pass the same event to attached objects. Child calls skip cover and visit
   siblings. Distributed clients apply only local player feedback. */
// @retail 0xd74e0
void __stdcall damage_apply_area_to_object(s_damage_event *event, long object_index, bool child)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	bool affects = damage_can_affect_object(object_index, event);
	bool creature_hit = damage_check_creature_hit(object_index, event, &affects);

	if (affects)
	{
		s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);
		s_damage_definition *definition =
			(s_damage_definition *)g_tag_instances[event->definition_index & k_tag_index_mask].bytes;
		point3f surface_point;
		vector3f surface_normal;
		bool outside = false;
		real scale;

		point3f const *origin = &event->origin;
		vector3f *direction = &event->direction;

		// Use the surface point with the smallest signed separation among nonfixed bodies.
		// The fallback is the bounds center with an upward normal.
		object_find_surface_point(object_index, origin, &surface_point, &surface_normal);
		vector3d_from_points3d(origin, &surface_point, direction);
		event->distance = vector3f_normalize_get_length(direction);

		// Blend the surface direction with the direction to the first body's center of mass or the bounds center.
		if (object->physlib_component_index == NONE)
		{
			event->node_direction = event->direction;
		}
		else
		{
			s_physlib_component *component = (s_physlib_component *)(g_physlib_components->data +
				(object->physlib_component_index & k_record_pool_index_mask) * (long)sizeof(s_physlib_component));
			point3f node_center;
			if (component && component->rigid_bodies.size && !physlib_component_has_fixed_body(component))
			{
				point3f *body_center = &component->rigid_bodies.data[0].rigid_body->m_motion->m_center_of_mass;

				real_point3d_set(&node_center, body_center->x, body_center->y, body_center->z);
			}
			else
			{
				node_center = object->bounds_center;
			}

			vector3d_from_points3d(origin, &node_center, &event->node_direction);
			vector3f_normalize_get_length(&event->node_direction);

			real dx = origin->x - surface_point.x;
			real dy = origin->y - surface_point.y;
			real dz = origin->z - surface_point.z;
			// Within 0.05 units, subtract the surface normal from the center direction without normalizing again.
			if (k_blast_surface_tolerance * k_blast_surface_tolerance > dz * dz + dy * dy + dx * dx)
			{
				surface_normal.i = 0.0f - surface_normal.i;
				surface_normal.j = 0.0f - surface_normal.j;
				surface_normal.k = 0.0f - surface_normal.k;
				vector3f_add(&event->node_direction, &surface_normal, &event->node_direction);
			}
			else
			{
				vector3f_add(&event->node_direction, direction, &event->node_direction);
				vector3f_normalize_get_length(&event->node_direction);
			}
		}

		// With a unit cone direction, angular falloff replaces the multiplier between the cones.
		if (definition->cone_outer_angle != 0.0f)
		{
			vector3f *cone = &event->cone_direction;

			if (!(fabs(1.0f - (cone->i * cone->i + cone->j * cone->j + cone->k * cone->k)) > k_real_epsilon))
			{
				real dot = cone->k * direction->k + cone->j * direction->j + cone->i * direction->i;
				real angle = (real)acos(PIN(dot, -1.0f, 1.0f));

				if (!(definition->cone_inner_angle + k_real_epsilon > angle))
				{
					if (definition->cone_outer_angle > angle)
					{
						real cone_scale = 1.0f - (angle - definition->cone_inner_angle) /
							(definition->cone_outer_angle - definition->cone_inner_angle);

						event->damage_multiplier = PIN(cone_scale, 0.0f, 1.0f);
					}
					else
					{
						scale = 0.0f;
						outside = true;
					}
				}
			}
		}

		// Distance scales the damage roll unless k_area_preserve_scale is set.
		// The separate cone multiplier drops to zero outside the blast.
		if (!outside)
		{
			real falloff = 1.0f;

			if (definition->maximum_radius - definition->minimum_radius > 0.0f)
			{
				falloff = 1.0f - (event->distance - definition->minimum_radius) / (definition->maximum_radius - definition->minimum_radius);
				if (0.0f > falloff)
				{
					outside = true;
					falloff = 0.0f;
				}
				else if (falloff > 1.0f)
				{
					falloff = 1.0f;
				}
			}
			scale = falloff;
		}

		event->distance_scale = scale;
		event->feedback_scale = scale;
		if (outside)
		{
			event->damage_multiplier = 0.0f;
			event->flags |= k_damage_outside_blast;
		}
		if (!(definition->area_flags & k_area_preserve_scale))
			event->scale = scale;

		// Player feedback can extend past the damaging part of the blast.
		if (definition->player_radius > 0.0f)
		{
			s_damage_object *unit = (s_damage_object *)object_try_get(object_index, k_object_unit_mask);

			if (unit && unit->player_index != NONE)
				event->feedback_scale = 1.0f - PIN(event->distance / definition->player_radius, 0.0f, 1.0f);
			else
				event->feedback_scale = 0.0f;
		}

		// Check cover only for targets reached directly from the search.
		event->in_shield_bypass_radius = definition->shield_bypass_radius > event->distance;
		if (scale > 0.0f || event->in_shield_bypass_radius || event->feedback_scale > 0.0f)
		{
			if (!child && damage_path_is_blocked(object_index, &surface_point, event))
				return;

			// Distributed clients use full flash and feedback scales without a directional indicator.
			if (g_current_game->simulation_mode == _simulation_distributed_client)
			{
				if (((1 << object->type) & k_object_unit_mask) && event->definition_index != NONE)
				{
					s_damage_object *unit = DAMAGE_OBJECT(object_index);

					if (unit_get_player_index(object_index) != NONE)
					{
						long player_index = unit_get_player_index(object_index);
						long user_index = PLAYER_DATUM_AT(player_index)->user_index;

						if (user_index != NONE)
						{
							s_damage_owner owner = { NONE, NONE, NONE };
							vector3f unit_direction = { 0.0f };

							unit_direction.i = 0.0f - unit->aim_direction.i;
							unit_direction.j = 0.0f - unit->aim_direction.j;
							unit_direction.k = 0.0f - unit->aim_direction.k;
							// The unused argument before the two scales is zero.
							camera_effects_on_damage(user_index, event->definition_index, &owner, &unit_direction, 0, 1.0f, 1.0f, 0);
						}
					}
				}
			}
			else
			{
				damage_apply_to_object(event, object_index, NONE, NONE, NONE, NULL);
				if (creature_hit)
					event->flags |= k_damage_creature_hit;
				if (info && (info->flags_low & k_damage_info_blast_hits_children) && object->first_child_object_index != NONE)
					damage_apply_area_to_object(event, object->first_child_object_index, true);
			}
		}
	}

	// A child visit continues along the sibling list.
	if (child && object->next_sibling_index != NONE)
		damage_apply_area_to_object(event, object->next_sibling_index, true);
}

// Writes the model slot's global surface material and returns the material pointer.
// An object index of NONE or a missing model gives g_surface_material_none. The slot must be in range.
// @retail 0xd8ae0
short *object_lookup_model_material(long object_index, long model_material_index, short *material)
{
	/* Written this way to match the original's code. */
	struct s_default_material
	{
		signed short material_index : 16;
	};
	s_default_material result;
	result.material_index = g_surface_material_none;

	if (object_index != NONE)
	{
		long model_index =
			((s_object_definition *)g_tag_instances[DAMAGE_OBJECT(object_index)->tag_index & k_tag_index_mask].bytes)->model_tag_index;

		if (model_index != NONE)
		{
			s_model_surface_material *materials =
				((s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes)->materials;

			*material = materials[model_material_index].material_index;
			return material;
		}
	}
	*material = result.material_index;
	return material;
}

// Selects every unmasked constraint in the named group.
// In both selectors, stage points to an s_damage_info_stage. Its constraint_name names the group.
// Both selectors need the byte address of constraint_name when the compiler inlines them.
// @retail 0xdaa50
void damage_select_constraint_group(s_damage_info const *info, byte const *stage, word excluded, word *selected)
{
	for (long i = 0; i < info->joint_count; i++)
	{
		s_damage_constraint const *entry =
			TABLE_ENTRY_BY(byte const, s_damage_constraint const, info->constraints, i);

		if (entry->group_name == *(long const *)(stage + offsetof(s_damage_info_stage, constraint_name)) &&
			!(excluded & (1 << i)))
			*selected |= (word)(1 << i);
	}
}

/* Fades recent and lingering damage by one tick, each after a delay of its own. Returns true if
   the timer was running, including on its last tick. The timer counts ticks since the last damage
   that restarted it, up to 127. It returns to NONE when both amounts are zero. Without actor settings, recent damage
   starts to fade at once and lingering damage after two seconds. Reset clears recent damage
   only while the timer runs. */
// @retail 0xd8b50
bool damage_decay_recent_amounts(bool reset, real *recent_damage, real *lingering_damage, char *timer,
	s_character_vitality_settings const *settings)
{
	bool result = false;

	if (*timer != NONE)
	{
		// The actor's vitality settings give each delay and fade time in seconds.
		real recent_delay = 0.0f;
		real recent_fade = k_default_damage_fade_seconds;
		real lingering_delay = k_default_damage_fade_seconds;
		real lingering_fade = k_default_damage_fade_seconds;

		if (settings)
		{
			recent_delay = settings->recent_damage_delay;
			recent_fade = settings->recent_damage_fade_time;
			lingering_delay = settings->lingering_damage_delay;
			lingering_fade = settings->lingering_damage_fade_time;
		}

		*timer = (char)MIN(*timer + 1, k_damage_timer_limit);

		// Start each fade after its own delay, rounded to whole ticks.
		if (*recent_damage > 0.0f)
		{
			real delay_ticks = g_game_time_globals->ticks_per_second * recent_delay;
			long ticks;

			__asm
			{
				fld delay_ticks
				fistp ticks
			}
			if (*timer >= ticks)
			{
				if (recent_fade > k_real_epsilon)
				{
					*recent_damage -= 1.0f / (g_game_time_globals->ticks_per_second * recent_fade);
					*recent_damage = FLOOR(*recent_damage, 0.0f);
				}
				else
				{
					*recent_damage = 0.0f;
				}
			}
		}

		if (*lingering_damage > 0.0f)
		{
			real delay_ticks = g_game_time_globals->ticks_per_second * lingering_delay;
			long ticks;

			__asm
			{
				fld delay_ticks
				fistp ticks
			}
			if (*timer >= ticks)
			{
				if (lingering_fade > k_real_epsilon)
				{
					*lingering_damage -= 1.0f / (g_game_time_globals->ticks_per_second * lingering_fade);
					*lingering_damage = FLOOR(*lingering_damage, 0.0f);
				}
				else
				{
					*lingering_damage = 0.0f;
				}
			}
		}

		// Set the timer to NONE only when both amounts are zero.
		if (reset)
			*recent_damage = 0.0f;
		if ((reset || *recent_damage == 0.0f) && *lingering_damage == 0.0f)
			*timer = NONE;
		result = true;
	}
	return result;
}

/* Randomly selects up to one unmasked constraint from the named group by weight.
   A zero draw picks the first eligible constraint even at zero weight. The seed advances even if none qualify.
   stage points to the whole s_damage_info_stage.
   Both passes use the byte offset of constraint_name to match the inlined code. */
// @retail 0xda860
void damage_choose_weighted_constraint(s_damage_info const *info, byte const *stage, word excluded, word *selected)
{
	real total = 0.0f;

	for (long i = 0; i < info->joint_count; i++)
	{
		s_damage_constraint const *entry =
			TABLE_ENTRY_BY(byte const, s_damage_constraint const, info->constraints, i);

		if (!(excluded & (1 << i)) && entry->group_name == *(long const *)(stage + offsetof(s_damage_info_stage,
			constraint_name)))
			total = entry->weight + total;
	}

	real fraction = (real)random_next(&g_random_seeds->deterministic_seed) * (1.f / k_random_word_maximum_real);
	real choice = fraction * total;
	long count = info->joint_count;
	real sum = 0.0f;

	for (long i = 0; i < count; i++)
	{
		s_damage_constraint const *entry =
			TABLE_ENTRY_BY(byte const, s_damage_constraint const, info->constraints, i);

		if (!(excluded & (1 << i)) && entry->group_name == *(long const *)(stage + offsetof(s_damage_info_stage,
			constraint_name)))
		{
			sum += entry->weight;
			if (sum >= choice)
			{
				*selected |= (word)(1 << i);
				return;
			}
		}
	}
}

/* Returns the multiplier for damage left by the carrier on a direct hit to the rider.
   Multiplies the first matching seat's direct factor by the damage tag's. Returns 1 if either
   object is not a unit, no seat label matches or the hit rules bypass the multiplier. */
// @retail 0xdc230
real damage_get_rider_multiplier(long rider_index, long vehicle_index, s_damage_event const *event)
{
	real result = 1.0f;
	s_damage_definition *definition =
		(s_damage_definition *)g_tag_instances[event->definition_index & k_tag_index_mask].bytes;
	s_damage_object *rider = DAMAGE_OBJECT(rider_index);
	s_damage_object *vehicle = DAMAGE_OBJECT(vehicle_index);
	s_damage_info *info = (s_damage_info *)object_get_damage_info(vehicle_index);
	long seat_index;

	if (info && ((1 << rider->type) & k_object_unit_mask) && ((1 << vehicle->type) & k_object_unit_mask) &&
		!(definition->hit_rules & k_hit_rule_skip_direct_rider_multiplier) &&
		(seat_index = rider->parent_seat_index) != NONE)
	{
		// This seat lookup adds the byte offset first to match the original code.
		s_unit_seat_definition *seat = (s_unit_seat_definition *)(seat_index * (long)sizeof(s_unit_seat_definition) +
			(byte *)((s_unit_definition *)
				g_tag_instances[vehicle->tag_index & k_tag_index_mask].bytes)->unit.seats.address);
		long count = info->seat_count;

		for (long i = 0; i < count; i++)
		{
			s_damage_seat *entry = &info->seats[i];

			if (entry->label == seat->label)
			{
				result = entry->direct_multiplier * definition->direct_rider_multiplier;
				break;
			}
		}
	}
	return result;
}

/* Requests an outright kill with the default kill damage from the game globals unless the body is
   already depleted or the default kill damage is missing. The owner can be null. An unscored outright
   kill also skips notifying the parent. The game passes team_change_kill for an unscored kill when a
   player changes teams. It only sets k_damage_team_change_kill, whose effect is unknown. */
// @retail 0xdbfb0
void damage_apply_default_kill(long object_index, s_damage_owner const *owner, bool suppress_reaction, bool unscored,
	bool team_change_kill)
{
	if (TEST_FIELD_BIT(DAMAGE_OBJECT(object_index)->damage_flags.body_depleted))
		return;

	/* Written this way to match the original's code. */
	byte *settings_bytes = g_globals_tag->falling_damage;
	byte *const &falling_damage = settings_bytes;
	long definition_index = ((s_falling_damage_settings *)falling_damage)->default_kill_damage_index;
	if (definition_index == NONE)
		return;

	s_damage_event event;

	damage_event_initialize(&event, definition_index);
	event.scale = 1.0f;
	if (owner)
		event.owner = *owner;

	dword flags = event.flags | k_damage_kill_outright;
	if (suppress_reaction)
		flags |= k_damage_no_reaction;
	else
		flags &= ~k_damage_no_reaction;
	if (unscored)
		flags |= k_damage_unscored;
	else
		flags &= ~k_damage_unscored;
	if (team_change_kill)
		flags |= k_damage_team_change_kill;
	else
		flags &= ~k_damage_team_change_kill;
	event.flags = flags;
	damage_apply_to_object(&event, object_index, NONE, NONE, NONE, NULL);
}

/* Returns true if a vehicle in the attachment tree leads to a matching seated unit.
   Only vehicles start a rider search. players_only counts only units that a player controls.
   walk_siblings also searches the objects that follow this one in its parent's list, and what is
   attached to them. A vehicle can be a variant child of another unit. Its search then starts at
   the root unit and includes the riders of the root and of the root's variant child units. */
// @retail 0xdb110
bool __stdcall damage_object_has_riders(long object_index, bool players_only, bool walk_siblings)
{
	s_object_header_datum *datum =
		&((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
	s_damage_object *object = (s_damage_object *)datum->object;
	bool result = false;
	s_object_child_iterator iterator;

	if ((1 << datum->type) & k_object_vehicle_flag)
	{
		unit_rider_iterator_begin(&iterator, object_index);
		if (unit_rider_iterator_next(&iterator))
		{
			do
			{
				if (iterator.parent_seat_index == NONE)
					continue;
				if (players_only)
				{
					s_damage_object *unit = (s_damage_object *)object_try_get(iterator.child_index, k_object_unit_mask);
					if (!unit || unit->player_index == NONE)
						continue;
				}
				result = true;
				break;
			} while (unit_rider_iterator_next(&iterator));
		}
	}

	if (object->first_child_object_index != NONE)
		result = result || damage_object_has_riders(object->first_child_object_index, players_only, true);
	if (object->next_sibling_index != NONE && walk_siblings)
		result = result || damage_object_has_riders(object->next_sibling_index, players_only, true);
	return result;
}

// Returns the body damage after applying the armor factors of the event's material, if valid.
// Invulnerability blocks body damage. A protected body admits only penetrating hits.
// @retail 0xd9020
real damage_apply_body_resistance(long object_index, s_damage_object_result const *accumulator,
	s_damage_effect_definition const *definition, s_damage_event const *event)
{
	real result = accumulator->damage;

	if (TEST_FIELD_BIT(DAMAGE_OBJECT(object_index)->damage_flags.is_invulnerable))
		result = 0.0f;
	if ((accumulator->damage_info->flags_low & k_damage_info_protected_body) &&
		!(definition->flags_low & k_hit_rule_penetrate_protection))
		result = 0.0f;

	if (global_material_get(event->material_index.m_index))
	{
		// The short-index lookup returns bytes. Both armor groups come from the same material.
		// The separate lookups preserve the original order of the calls.
		s_global_material *material_for_armor_b = (s_global_material *)global_material_get(event->material_index.m_index);
		s_global_material *material_for_armor_a = (s_global_material *)global_material_get(event->material_index.m_index);

		result = damage_get_armor_multiplier(definition->damage_group, definition->damage_group_b,
			material_for_armor_a->armor_group, material_for_armor_b->armor_group_b) * result;
	}
	return result;
}

/* Destroys a damage region. Runs or schedules its eligible stages with a zero vitality threshold and sets the
   region to full damage even if none qualifies. Starting a delay first completes any different pending stage.
   When the delay expires, object_advance_timers rechecks the model region's damage state. */
// @retail 0xdae60
void __stdcall damage_destroy_region(s_damage_info *info, long object_index, s_damage_owner const *owner, long region_index,
	s_damage_object_result *accumulator)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_info_region *region = &info->regions[region_index];
	s_object_region_state *state = (s_object_region_state *)((byte *)object + object->region_states_offset) + region_index;

	// Test zero-vitality stages with a hit worth the region's full vitality (1.0).
	for (long i = 0; i < region->stage_count; i++)
	{
		if (state->spent_stages & (1 << i))
			continue;

		s_damage_info_stage *stage = &region->stages[i];

		if (stage->vitality_threshold != 0.0f)
			continue;

		if (stage->skip_chance != 0.0f &&
			stage->skip_chance > (real)random_next(&g_random_seeds->deterministic_seed) * (1.f / k_random_word_maximum_real))
			continue;
		// Equality passes either test here. For ordinary damage it passes only the at-most test.
		if (1.0f > stage->damage_threshold && (stage->flags & k_damage_stage_at_most_threshold))
			continue;
		if (stage->damage_threshold > 1.0f && !(stage->flags & k_damage_stage_at_most_threshold))
			continue;

		if ((accumulator->flags & k_damage_result_stage_selected) && (stage->flags & k_damage_stage_excludes_selection))
			continue;
		if (!(accumulator->flags & k_damage_result_stage_selected) && (stage->flags & k_damage_stage_requires_selection))
			continue;

		// Finish a different pending stage before starting another delay.
		if (stage->delay > 0.0f)
		{
			if ((state->pending & k_pending_ticks_mask) && (state->pending & k_pending_stage_mask) != i)
				damage_destroy_region_stage(state->pending & k_pending_stage_mask, info, object_index, owner,
					region_index, accumulator);

			state->pending = (state->pending & k_pending_ticks_mask) | (i & k_pending_stage_mask);

			real unrounded_ticks = g_game_time_globals->ticks_per_second * stage->delay;
			long ticks;

			__asm
			{
				fld unrounded_ticks
				fistp ticks
			}
			state->pending = (word)((state->pending & k_pending_stage_mask) | (ticks << k_pending_ticks_shift));

			if (stage->effect_index != NONE)
			{
				damage_start_stage_effect(object_index, stage->delay_effect_marker, stage->effect_index, owner,
					(stage->flags >> _damage_stage_unattached_effect_bit) & 1);
				simulation_event_send_section_damage(object_index, region_index, i, true);
			}
		}
		else
		{
			damage_destroy_region_stage(i, info, object_index, owner, region_index, accumulator);
		}
	}
	state->damage_level = k_full_damage_level;
}

/* Returns true if the stage would raise the damage state of its model region. A stage without a valid region passes.
   This test does not check whether the model offers a permutation for the requested state. */
// @retail 0xd9f70
bool damage_stage_can_advance_state(long region_index, long stage_index, s_damage_info *info, long object_index)
{
	s_damage_info_stage *stage = &info->regions[region_index].stages[stage_index];
	byte *current_permutations;
	long region_count;
	long saved_permutations;
	long region_choices;
	bool result = true;

	object_get_region_arrays(object_index, &region_count, &current_permutations, &saved_permutations, &region_choices);
	if (stage->affected_part_index >= 0 && stage->affected_part_index < region_count)
	{
		// The damage view reads the model's state byte as signed.
		if ((short)((s_damage_region_choice *)region_choices)[stage->affected_part_index].damage_state >=
			stage->damage_state)
			result = false;
	}
	return result;
}

/* Applies the hit to the shield and passes overflow to the body.
   Overcharging protects both, though blasts and collisions can still damage regions through markers.
   Otherwise, invulnerability leaves the hit unchanged. Inside the bypass radius the body keeps
   the full hit plus any overflow. Strong hits, damage through an empty shield and a drain
   inside the radius can delay recharge. */
// @retail 0xd9110
void damage_apply_to_shield(long object_index, s_damage_effect_definition const *definition, s_damage_event *event,
	s_damage_object_result *accumulator)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	real body_damage = accumulator->damage;
	real shield_damage = MAX(body_damage, 0.0f);

	real vitality = MAX(object->shield_vitality, 0.0f);
	object->shield_vitality = vitality;
	if (vitality == 0.0f)
		shield_damage = 0.0f;

	// Overcharging protects the body. Invulnerability skips shield loss.
	if (TEST_FIELD_BIT(object->damage_flags.shield_is_overcharging))
	{
		body_damage = 0.0f;
	}
	else if (!TEST_FIELD_BIT(object->damage_flags.is_invulnerable))
	{
		/* Written this way to match the original's code. */
		bool ignore_difficulty = definition->category == _damage_category_ignore_capacity_difficulty;
		real maximum_shield = object_shield_capacity(object_index, ignore_difficulty);
		real inverse_maximum_shield = maximum_shield > 0.0f ? 1.0f / maximum_shield : 0.0f;
		s_global_material *material = global_material_get_by_index(accumulator->damage_info->shield_material_index);
		real multiplier = 1.0f;

		// Inside the bypass radius the body keeps its original damage.
		if (!event->in_shield_bypass_radius)
			body_damage -= shield_damage;
		if (shield_damage > 0.0f && material)
		{
			multiplier = damage_get_armor_multiplier(definition->damage_group, definition->damage_group_b,
				material->armor_group, material->armor_group_b);
		}

		shield_damage = multiplier * shield_damage;
		real shield_damage_fraction = inverse_maximum_shield * shield_damage;
		accumulator->shield_damage = shield_damage_fraction;
		object->shield_vitality -= shield_damage_fraction;
		if (object->shield_vitality > 0.0f && definition->side_effect == _damage_side_effect_drain_shield &&
			event->in_shield_bypass_radius)
			object->shield_vitality = 0.0f;

		// Undo the armor factor on overflow before passing it to the body.
		if (object->shield_vitality <= 0.0f)
		{
			if (object->shield_vitality < 0.0f)
			{
				real overflow = (0.0f - object->shield_vitality) * maximum_shield;

				if (overflow > 0.0f && multiplier > k_real_epsilon)
					body_damage += overflow * (1.0f / multiplier);
				object->shield_vitality = 0.0f;
			}
			if (!TEST_FIELD_BIT(object->damage_flags.shield_depleted))
			{
				object_mark_shield_depleted(object_index);
				bit_vector_set(&accumulator->flags, _damage_result_shield_depleted_bit, true);
			}
		}

		// Play the low shield effect only once until recharge clears the flag.
		if (!TEST_FIELD_BIT(object->damage_flags.shield_damaged))
		{
			s_damage_info *info = accumulator->damage_info;
			if (info->shield_damaged_threshold > object->shield_vitality)
			{
				effect_start_at_object_position(object_index, (s_effect_owner const *)&event->owner, 0.0f,
					info->shield_damaged_effect, 0.0f, NULL, NULL);
				word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_damaged_bit, true);
			}
		}

		{
			// A strong hit, damage through an empty shield or a nearby drain can delay recharge.
			s_damage_info *info = accumulator->damage_info;
			if (shield_damage > info->shield_stun_damage_threshold ||
				object->shield_vitality == 0.0f && body_damage > k_real_epsilon ||
				definition->side_effect == _damage_side_effect_drain_shield && event->in_shield_bypass_radius)
			{
				// Actor vitality settings can override the model's shield stun time.
				real stun_time = info->shield_stun_time;

				if ((1 << object->type) & k_object_unit_mask)
				{
					long actor_index = object->actor_index;
					if (actor_index != NONE)
					{
						s_character_vitality_settings *settings =
							(s_character_vitality_settings *)character_vitality_settings_get(
								((s_actor_view *)g_actors->data)[actor_index & k_record_pool_index_mask].character_index);

						if (settings)
							stun_time = settings->shield_stun_time;
					}
				}
				if (object->shield_stun_ticks != k_permanent_shield_stun)
				{
					// Convert stun time to ticks using the processor's current rounding mode, as in the original.
					object->shield_stun_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * stun_time);
				}
			}
		}
	}

	s_damage_object *damaged = DAMAGE_OBJECT(object_index);
	if (damaged->replication_index != NONE)
		simulation_entity_mark_changed(damaged->replication_index, k_object_shield_vitality_flag);
	accumulator->damage = body_damage;
}

/* Advances a region's damage level and tests its stages at the next vitality threshold.
   Skipped or blocked stages count as spent unless riders alone postpone a final stage.
   For delayed stages, object_advance_timers rechecks only the model region's damage state. */
// @retail 0xdaaa0
void damage_advance_region_level(s_damage_info *info, long object_index, s_damage_owner const *owner, long region_index,
	real damage, s_damage_object_result *accumulator)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_info_region *region = &info->regions[region_index];

	if (region_index >= 0 && region_index < (long)((dword)(long)object->region_states_size / sizeof(s_object_region_state)))
	{
		s_object_region_state *state = (s_object_region_state *)((byte *)object + object->region_states_offset) + region_index;
		real previous_threshold = 1.0f;
		real next_threshold = 0.0f;
		long i;
		s_damage_info_stage *stage;

		// Find the gap between the last spent threshold and the next available one.
		for (i = 0; i < region->stage_count; i++)
		{
			stage = &region->stages[i];

			if (!(state->spent_stages & (1 << i)))
			{
				next_threshold = stage->vitality_threshold;
				break;
			}
			previous_threshold = stage->vitality_threshold;
		}

		bool final_threshold = next_threshold == 0.0f;

		// Convert the fraction of that gap into the byte stored on the object.
		real fraction = damage / MAX(previous_threshold - next_threshold, 1.0f / k_damage_level_scale);

		if (fraction > 0.0f)
		{
			long level = (long)(fraction * k_damage_level_scale + (real)state->damage_level);

			state->damage_level = (byte)PIN(level, 0, k_full_damage_level);

			real unrounded_ticks = g_game_time_globals->ticks_per_second * region->damage_level_delay;
			long ticks;

			__asm
			{
				fld unrounded_ticks
				fistp ticks
			}
			state->damage_level_ticks = (short)ticks;
		}

		// When the level fills, test unspent stages up to the next change in threshold.
		if (state->damage_level == k_full_damage_level)
		{
			state->damage_level = 0;

			bool have_threshold = false;
			real threshold = 0.0f;

			for (i = 0; i < region->stage_count; i++)
			{
				if (state->spent_stages & (1 << i))
					continue;

				stage = &region->stages[i];

				bool blocked = false;

				if (!have_threshold)
				{
					have_threshold = true;
					threshold = stage->vitality_threshold;
				}
				else if (stage->vitality_threshold != threshold)
				{
					break;
				}

				// Riders can postpone a zero-vitality stage. Any other failed test consumes it.
				bool destroy = true;

				if (final_threshold && (region->flags & k_damage_region_wait_for_riders) &&
					damage_object_has_riders(object_index, false, false))
					destroy = false;
				if (!damage_stage_can_advance_state(region_index, i, info, object_index))
				{
					destroy = false;
					blocked = true;
				}
				if (damage > stage->damage_threshold)
				{
					if (stage->flags & k_damage_stage_at_most_threshold)
					{
						destroy = false;
						blocked = true;
					}
				}
				else if (!(stage->flags & k_damage_stage_at_most_threshold))
				{
					destroy = false;
					blocked = true;
				}
				if (accumulator->flags & k_damage_result_stage_selected)
				{
					if (stage->flags & k_damage_stage_excludes_selection)
					{
						destroy = false;
						blocked = true;
					}
				}
				else if (stage->flags & k_damage_stage_requires_selection)
				{
					destroy = false;
					blocked = true;
				}

				if (!(stage->skip_chance != 0.0f &&
					stage->skip_chance > (real)random_next(&g_random_seeds->deterministic_seed) * (1.f / k_random_word_maximum_real)))
				{
					if (destroy)
					{
						// A delayed stage can play a warning effect before the timer runs out.
						if (stage->delay > 0.0f)
						{
							if (state->pending_ticks && state->pending_stage_index != i)
								damage_destroy_region_stage(state->pending_stage_index, info, object_index, owner,
									region_index, accumulator);

							state->pending_stage_index = i;

							real unrounded_ticks = g_game_time_globals->ticks_per_second * stage->delay;
							long ticks;

							__asm
							{
								fld unrounded_ticks
								fistp ticks
							}
							state->pending_ticks = ticks;

							if (stage->effect_index != NONE)
							{
								damage_start_stage_effect(object_index, stage->delay_effect_marker,
									stage->effect_index, owner,
									(stage->flags >> _damage_stage_unattached_effect_bit) & 1);
								simulation_event_send_section_damage(object_index, region_index, i, true);
							}
						}
						else
						{
							damage_destroy_region_stage(i, info, object_index, owner, region_index, accumulator);
						}
						continue;
					}
					if (!blocked)
						continue;
				}
				state->spent_stages |= 1 << i;
			}
		}
	}
}

/* Applies region damage and returns the incoming damage, or zero if the region absorbs it.
   The material selects the region. Without a material the model supplies the default.
   scale converts damage to a share of body capacity. Even a region with zero vitality can absorb a hit. */
// @retail 0xdb090
real damage_route_hit_to_region(s_damage_info *info, s_model_surface_material const *hit_material, long object_index, s_damage_owner const *owner,
	real damage, real scale, s_damage_object_result *accumulator)
{
	real region_damage = damage * scale;
	long region_index = info->default_region_index;

	if (hit_material)
		region_index = hit_material->damage_region_index;
	if (region_index >= 0 && region_index < info->region_count)
	{
		s_damage_info_region *region = &info->regions[region_index];

		if (region->vitality > 0.0f)
			damage_advance_region_level(info, object_index, owner, region_index, region_damage / region->vitality, accumulator);
		if (region->flags & k_damage_region_absorbs_hit)
			damage = 0.0f;
	}
	return damage;
}

// Returns true for a valid region marked for lethal hits.
static inline bool damage_region_is_lethal(s_damage_info const *info, long region_index)
{
	return region_index >= 0 && region_index < info->region_count && (info->regions[region_index].flags & k_damage_region_lethal);
}

/* Applies the damage that reaches the body. The armor factors come first, then the damage region,
   then body vitality. A lethal region can first empty the body, except on campaign player bipeds.
   An object that cannot die then keeps k_real_epsilon (0.0001) of its vitality. Riders can delay
   death. Damage above the stun threshold after region absorption delays recharge. */
// @retail 0xd8cb0
void damage_apply_to_body(long object_index, s_damage_effect_definition const *definition, s_damage_event *event,
	s_damage_object_result *accumulator)
{
	s_damage_info *info = accumulator->damage_info;
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	real damage = damage_apply_body_resistance(object_index, accumulator, definition, event);

	if (damage > 0.0f)
	{
		bool ignore_difficulty = definition->category == _damage_category_ignore_capacity_difficulty;
		real maximum_body = object_body_capacity(object_index, ignore_difficulty);
		real inverse_maximum_body = maximum_body > 0.0f ? 1.0f / maximum_body : 0.0f;

		s_model_surface_material *entry = accumulator->hit_material;

		// A lethal region can zero body vitality except on player bipeds in campaign.
		if (info && entry)
		{
			if (damage_region_is_lethal(info, entry->damage_region_index) && (definition->flags & k_hit_rule_lethal_regions))
			{
				if (g_current_game->game_mode != _game_mode_campaign_level || object->type != _object_kind_biped ||
					DAMAGE_OBJECT(object_index)->player_index == NONE)
				{
					event->damage_kind = (event->damage_kind & k_damage_reporting_mask) | k_damage_lethal_region;
					object->body_vitality = 0.0f;
					accumulator->flags |= (k_damage_result_killed_outright | k_damage_result_lethal_region | k_damage_result_force_reaction);
				}
			}
		}

		// An absorbing region skips the ordinary body loss and leaves the damage for the next object in the chain.
		damage = damage_route_hit_to_region(info, accumulator->hit_material, object_index, &event->owner, damage, inverse_maximum_body,
			accumulator);

		real body_damage = inverse_maximum_body * damage;

		object->body_vitality -= body_damage;
		if ((char)(info->flags & k_damage_info_cannot_die) != 0 || TEST_FIELD_BIT(object->damage_flags.cannot_die))
		{
			if (k_real_epsilon > object->body_vitality)
				object->body_vitality = k_real_epsilon;
		}
		s_damage_object *damaged = DAMAGE_OBJECT(object_index);
		if (damaged->replication_index != NONE)
			simulation_entity_mark_changed(damaged->replication_index, k_object_body_vitality_flag);
		accumulator->body_damage = body_damage;
	}

	// Recheck capacity after region effects. Even an occupied child vehicle can defer depletion.
	s_damage_object *current = DAMAGE_OBJECT(object_index);
	real body_vitality = current->body_vitality;
	real maximum_body_vitality = current->maximum_body_vitality;

	if ((1 << current->type) & k_object_unit_mask)
	{
		short team = current->team;
		maximum_body_vitality = game_get_allegiance_modifier(_allegiance_body_capacity, team) * maximum_body_vitality;
	}
	if (maximum_body_vitality * body_vitality <= 0.0f)
	{
		if (damage_object_has_riders(object_index, false, false))
		{
			object->damage_flags.defers_vehicle_death = true;
		}
		else if (!TEST_FIELD_BIT(object->damage_flags.body_depleted))
		{
			object_mark_body_depleted(object_index, &event->owner, true,
				(accumulator->flags >> _damage_result_stage_selected_bit) & 1);
			accumulator->flags |= k_damage_result_body_depleted;
		}
	}

	// An actor can supply its own recovery time after a strong hit.
	if (damage > accumulator->damage_info->body_stun_damage_threshold)
	{
		real stun_time = accumulator->damage_info->body_stun_time;

		if (((1 << object->type) & k_object_unit_mask) && object->actor_index != NONE)
		{
			s_character_vitality_settings *settings =
				(s_character_vitality_settings *)character_vitality_settings_get(
					((s_actor_view *)g_actors->data)[object->actor_index & k_record_pool_index_mask].character_index);

			if (settings)
				stun_time = settings->body_stun_time;
		}

		real unrounded_ticks = g_game_time_globals->ticks_per_second * stun_time;
		long ticks;

		__asm
		{
			fld unrounded_ticks
			fistp ticks
		}
		object->body_stun_ticks = (short)ticks;
	}

	if ((event->flag_bytes[0] & k_damage_blast) && object->type == _object_kind_biped)
	{
		// A blast triggers the biped effect on depletion, an outright kill or over 10 damage left for a live body.
		long effect_index =
			((s_biped_definition const *)g_tag_instances[object->tag_index & k_tag_index_mask].bytes)->biped.area_damage_effect.tag_index;

		if (effect_index != NONE &&
			(!TEST_FIELD_BIT(object->damage_flags.body_depleted) && damage > k_biped_blast_effect_threshold ||
				(accumulator->flags & (k_damage_result_body_depleted | k_damage_result_killed_outright))))
		{
			effect_start_at_object_position(object_index, (s_effect_owner const *)&event->owner, 0.0f, effect_index, 0.0f, NULL, NULL);
		}
	}
	accumulator->damage -= damage;
}

void effect_start_at_named_marker(s_effect_owner const *owner, long object_index, long marker_name, real scale_a,
	long tag_index, short node_index, real scale_b, point3f const *tint_color, vector3f const *direction);
void effect_new_at_markers_with_velocity(s_effect_owner const *owner, vector3f const *velocity, long marker_count,
	s_effect_marker *markers, long tag_index, long marker_name, real scale_a, real scale_b, point3f const *tint_color,
	vector3f const *direction, long mode);
void effect_markers_set_vertical(point3f const *point, s_effect_marker *markers);

/* Starts a stage effect at the requested marker or, failing that, the object's first node.
   The effect stays attached unless is_unattached is set, when it inherits the root's velocity
   and uses _marker_effect_node_zero_fallback for an empty name. Parameter order matches the original. */
// @retail 0xd9d60
void damage_start_stage_effect(long object_index, long marker_name, long effect_index, s_damage_owner const *owner,
	bool is_unattached)
{
	if (!is_unattached)
	{
		effect_start_at_named_marker((s_effect_owner const *)owner, object_index, marker_name, 1.0f, effect_index, NONE,
			1.0f, NULL, NULL);
	}
	else
	{
		s_object_marker marker;
		vector3f velocity;
		s_effect_marker markers[k_damage_effect_marker_count];

		if (!marker_name)
			marker_name = _marker_effect_node_zero_fallback;
		object_find_markers(object_index, marker_name, &marker, 1, false);
		object_root_read_velocities(object_index, &velocity, NULL);
		// The first two markers point down and up. The third uses the direction returned by object_find_markers.
		effect_markers_set_vertical(&marker.matrix.position, markers);
		markers[_damage_effect_object_marker].name = marker_name;
		markers[_damage_effect_object_marker].position = marker.matrix.position;
		markers[_damage_effect_object_marker].forward = marker.matrix.forward;
		effect_new_at_markers_with_velocity((s_effect_owner const *)owner, &velocity, (long)NUMBEROF(markers), markers,
			effect_index, marker_name, 1.0f, 1.0f,
			NULL, NULL, _effect_mode_force_creation);
	}
}

/* Applies a blast at the requested marker and reports it under damage_kind.
   A missing marker cancels the blast unless marker_name is zero or NONE,
   in which case the object's first node supplies its position and direction. */
// @retail 0xd9e70
void damage_apply_area_at_marker(long object_index, s_damage_owner const *owner, long definition_index, long marker_name,
	byte damage_kind)
{
	s_object_marker marker;
	long marker_count = object_find_markers(object_index, marker_name, &marker, 1, false);

	if (marker_name == NONE || marker_name == 0 || marker_count)
	{
		s_damage_event event;

		damage_event_initialize(&event, definition_index);
		event.owner = *owner;
		event.damage_kind = damage_kind;
		event.scale = 1.0f;
		object_get_root_location(object_index, &event.location);
		event.origin = marker.matrix.position;
		event.position = marker.matrix.position;
		event.direction = marker.matrix.forward;
		event.ignored_object_index = object_index;
		damage_apply_in_radius(&event, NONE);
	}
}

/* Destroys every variant child whose tag appears at the named marker in any model variant.
   This includes children that object_create_variant_objects put at another marker. */
// @retail 0xd9ff0
void damage_destroy_variant_children(long object_index, long parent_marker_name)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	long model_index =
		((s_object_definition *)g_tag_instances[object->tag_index & k_tag_index_mask].bytes)->model_tag_index;

	if (model_index != NONE)
	{
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;
		long variant_count = model->variant_count;

		for (long i = 0; i < variant_count; i++)
		{
			s_model_variant *variant = DAMAGE_MODEL_ENTRY(s_model_variant, model->variants, i);
			long child_count = variant->child_count;

			for (long j = 0; j < child_count; j++)
			{
				s_model_variant_child *child_definition =
					DAMAGE_MODEL_ENTRY(s_model_variant_child, variant->children, j);

				if (child_definition->parent_marker_name == parent_marker_name)
				{
					long child_tag_index = child_definition->child_tag_index;

					if (child_tag_index != NONE)
					{
						long child_index = object->first_child_object_index;

						while (child_index != NONE)
						{
							s_damage_object *child = DAMAGE_OBJECT(child_index);
							long next_index = child->next_sibling_index;

							if (TEST_FIELD_BIT(child->object_flags.is_variant_child) && child->tag_index == child_tag_index)
								damage_destroy_object(child_index);
							child_index = next_index;
						}
					}
				}
			}
		}
	}
}

void __stdcall object_set_physics_at_rest(long object_index, bool at_rest);
void object_hide_or_show(long object_index, bool hide);
void __stdcall object_region_change_damage_state(long object_index, long region_index, long state, bool force);
bool object_root_is_in_clusters(long object_index);
bool weapon_barrel_disable(long weapon_index, long barrel_index);
bool weapon_barrel_set_damaged(long weapon_index, long barrel_index);
void item_start_detonation(long object_index);
void __stdcall projectile_trigger_explosion(long projectile_index, bool advance_contrail, real remaining_seconds);

// The immediate vehicle exit slot belongs to g_unit_request_definition_table.
// This view names its first callback handle and takes the request as a void pointer.
// The dispatcher calls that callback as s_unit_request_definition::perform (unit_request_ticks.h).
// No other code names the pointer below. The exits in this file go through unit_request_dispatch.
struct s_unit_event_handler
{
	bool (__stdcall *handle)(long unit_index, void *event);
};

struct s_unit_request_definition;
extern s_unit_request_definition g_unit_request_vehicle_exit_immediate;

s_unit_event_handler *g_unit_request_exit_immediate_slot = (s_unit_event_handler *)&g_unit_request_vehicle_exit_immediate;

/* Marks the stage destroyed, requests any model change and applies its effects.
   Requests exit from the named seat and records constraint changes in the accumulator.
   Distributed clients hide objects marked for deletion until the host removes them. */
// @retail 0xda110
void __stdcall damage_destroy_region_stage(long stage_index, s_damage_info *info, long object_index,
	s_damage_owner const *owner,
	long region_index, s_damage_object_result *accumulator)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_info_region *region = &info->regions[region_index];
	s_damage_info_stage *stage = &region->stages[stage_index];

	// The host reports stages it owns. All machines mark the stage spent before further damage.
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		simulation_event_send_section_damage(object_index, region_index, stage_index, false);
		simulation_object_mark_changed(object_index, k_object_regions_flag);
		simulation_object_mark_changed(object_index, k_object_constraints_flag);
	}

	s_object_region_state *region_states = (s_object_region_state *)((byte *)object + object->region_states_offset);
	word_flags_set(&region_states[region_index].spent_stages, stage_index, true);

	// Changing the visible part can uncover a seated rider.
	if (stage->affected_part_index != NONE && stage->damage_state != NONE)
	{
		object_set_physics_at_rest(object_index, false);
		object_region_change_damage_state(object_index, stage->affected_part_index, stage->damage_state, false);
		if (((1 << object->type) & k_object_unit_mask) && stage->damage_state >= k_reveal_occupant_damage_state)
		{
			s_unit_definition *definition =
				(s_unit_definition *)g_tag_instances[object->tag_index & k_tag_index_mask].bytes;
			s_unit_child_iterator iterator;

			attached_unit_iterator_begin(object_index, &iterator);
			while (attached_unit_iterator_next(&iterator))
			{
				if (iterator.seat_index != NONE)
				{
					// The tag block stores the seat array as an untyped address.
					s_unit_seat_definition *seat = (s_unit_seat_definition *)definition->unit.seats.address + iterator.seat_index;

					bool reveal_occupant = bit_vector_test(&seat->flag_bits, _seat_reveal_occupant_bit);

					if (reveal_occupant && seat->affected_part_index == stage->affected_part_index)
						object_hide_or_show(iterator.unit_index, false);
				}
			}
		}
	}

	// The destruction effect and the secondary blast have separate markers.
	if (stage->destruction_effect_index != NONE)
	{
		bool is_unattached = bit_vector_test(&stage->flags, _damage_stage_unattached_effect_bit);

		damage_start_stage_effect(object_index, stage->effect_marker_name,
			stage->destruction_effect_index, owner, is_unattached);
	}
	if (g_current_game->simulation_mode != _simulation_distributed_client && stage->area_damage_index != NONE)
	{
		byte damage_source = info->damage_source & k_damage_reporting_mask;

		damage_apply_area_at_marker(object_index, owner, stage->area_damage_index, stage->damage_marker_name,
			damage_source);
	}

	// Copy the combat restrictions. The effect of _combat_restriction_2_bit is unknown.
	// A stage with k_damage_stage_select sets a flag in the accumulator. Later stages can require that flag
	// or be excluded by it.
	if (stage->flags & k_damage_stage_restrict_melee)
		byte_flags_set(&object->ai_combat_flags, _unit_restrict_melee_bit, true);
	if (stage->flags & k_damage_stage_block_firing)
		byte_flags_set(&object->ai_combat_flags, _unit_forbids_fire_bit, true);
	if (stage->flags & k_damage_stage_combat_restriction_2)
		byte_flags_set(&object->ai_combat_flags, _combat_restriction_2_bit, true);
	if (stage->flags & k_damage_stage_drop_both_weapons)
		byte_flags_set(&object->ai_combat_flags, _drop_both_weapons_bit, true);
	if (stage->flags & k_damage_stage_select)
		bit_vector_set(&accumulator->flags, _damage_result_stage_selected_bit, true);

	// For a unit, apply barrel damage to the weapon in its current slot.
	if (stage->flags & (k_damage_stage_disable_first_barrel | k_damage_stage_disable_second_barrel))
	{
		long barrel_index = !((stage->flags >> _damage_stage_disable_first_barrel_bit) & 1);

		if (DAMAGE_OBJECT_TYPE_FLAG(object_index) & k_object_unit_mask)
		{
			long weapon_index = unit_weapon_in_slot(unit_weapon_view_get(object_index),
				unit_weapon_view_get(object_index)->primary_weapon_slot);

			if (weapon_index != NONE)
				weapon_barrel_disable(weapon_index, barrel_index);
		}
		else if (DAMAGE_OBJECT_TYPE_FLAG(object_index) & k_object_weapon_flag)
		{
			weapon_barrel_disable(object_index, barrel_index);
		}
	}
	if (stage->flags & (k_damage_stage_damage_first_barrel | k_damage_stage_damage_second_barrel))
	{
		long barrel_index = !((stage->flags >> _damage_stage_damage_first_barrel_bit) & 1);

		if (DAMAGE_OBJECT_TYPE_FLAG(object_index) & k_object_unit_mask)
		{
			long weapon_index = unit_weapon_in_slot(unit_weapon_view_get(object_index),
				unit_weapon_view_get(object_index)->primary_weapon_slot);

			if (weapon_index != NONE)
				weapon_barrel_set_damaged(weapon_index, barrel_index);
		}
		else if (DAMAGE_OBJECT_TYPE_FLAG(object_index) & k_object_weapon_flag)
		{
			weapon_barrel_set_damaged(object_index, barrel_index);
		}
	}

	// Start the item's detonation timer if idle or detonate a live projectile immediately.
	if (stage->flags & k_damage_stage_detonate)
	{
		if (DAMAGE_OBJECT_TYPE_FLAG(object_index) & k_object_item_mask)
			item_start_detonation(object_index);
		else if (DAMAGE_OBJECT_TYPE_FLAG(object_index) & k_object_projectile_flag)
			projectile_trigger_explosion(object_index, false, 0.0f);
	}

	// Copy the stage's vehicle bits into the vehicle's damage flags. The effects of the four numbered bits are
	// unknown. The other two slow a skating vehicle: one halves its acceleration, else the other cuts it by 10 percent.
	if (DAMAGE_OBJECT_TYPE_FLAG(object_index) & k_object_vehicle_flag)
	{
		s_vehicle_record *vehicle = (s_vehicle_record *)DAMAGE_OBJECT(object_index);

		if (stage->flags & k_damage_stage_vehicle_bit_0)
			word_flags_set(&vehicle->damage_flags, _vehicle_damage_0_bit, true);
		if (stage->flags & k_damage_stage_vehicle_bit_1)
			word_flags_set(&vehicle->damage_flags, _vehicle_damage_1_bit, true);
		if (stage->flags & k_damage_stage_vehicle_bit_2)
			word_flags_set(&vehicle->damage_flags, _vehicle_damage_2_bit, true);
		if (stage->flags & k_damage_stage_vehicle_bit_3)
			word_flags_set(&vehicle->damage_flags, _vehicle_damage_3_bit, true);
		if (stage->flags & k_damage_stage_reduce_acceleration)
			word_flags_set(&vehicle->damage_flags, _vehicle_reduce_acceleration_bit, true);
		if (stage->flags & k_damage_stage_halve_acceleration)
			word_flags_set(&vehicle->damage_flags, _vehicle_halve_acceleration_bit, true);
	}

	// Two stage flags deplete the body. Any rider prevents the first. Only a player riding along
	// in the campaign prevents the second.
	bool body_depleted_by_stage = false;

	if (stage->flags & k_damage_stage_deplete_if_empty)
	{
		if (damage_object_has_riders(object_index, false, false))
		{
			body_depleted_by_stage = false;
		}
		else
		{
			object->body_vitality = 0.0f;
			object_mark_body_depleted(object_index, owner, true, false);
			body_depleted_by_stage = true;
		}
	}
	else if (stage->flags & k_damage_stage_deplete_unless_campaign_player)
	{
		if (g_current_game->game_mode == _game_mode_campaign_level && damage_object_has_riders(object_index, true, false))
		{
			body_depleted_by_stage = false;
		}
		else
		{
			object->body_vitality = 0.0f;
			object_mark_body_depleted(object_index, owner, true, false);
			body_depleted_by_stage = true;
		}
	}
	if (body_depleted_by_stage)
		bit_vector_set(&accumulator->flags, _damage_result_body_depleted_bit, true);

	// The client hides the object until the host confirms deletion.
	if (stage->flags & k_damage_stage_delete_object)
	{
		if (g_current_game->simulation_mode == _simulation_distributed_client)
		{
			s_damage_object *current = DAMAGE_OBJECT(object_index);

			bool already_hidden = bit_vector_test(&current->flags_word, _object_hidden_bit);

			if (!already_hidden)
			{
				if (object_root_is_in_clusters(object_index))
					object_relink_attached_lights(object_index, k_remove_attached_lights, 0, 0, false);
				bit_vector_set(&current->flags_word, _object_hidden_bit, true);
				object_refresh_cluster_record(object_index);
			}
		}
		else
		{
			bit_vector_set(&accumulator->flags, _damage_result_delete_object_bit, true);
		}
	}

	// Deplete the variant children attached to this object.
	if (stage->flags & k_damage_stage_deplete_variant_children)
	{
		for (long child_index = object->first_child_object_index; child_index != NONE; )
		{
			s_damage_object *child = DAMAGE_OBJECT(child_index);

			bool is_variant_child = bit_vector_test(&child->flags_word, _object_variant_child_bit);

			if (is_variant_child)
				object_mark_body_depleted(child_index, owner, true, false);
			child_index = child->next_sibling_index;
		}
	}

	// A single named joint takes precedence over a group with the same name.
	long constraint_name = stage->constraint_name;

	if (constraint_name && constraint_name != NONE)
	{
		long constraint_index = NONE;

		for (long i = 0; i < info->joint_count; i++)
		{
			if (info->constraints[i].name == constraint_name)
			{
				constraint_index = i;
				break;
			}
		}
		if (constraint_index != NONE)
		{
			long action = stage->constraint_action;

			if (action)
			{
				if (action > _constraint_break_group)
					word_flags_set((word *)&accumulator->constraints_to_loosen, constraint_index, true);
				else
					word_flags_set((word *)&accumulator->constraints_to_break, constraint_index, true);
			}
		}
		else
		{
			// Select all eligible joints or pick one by weight.
			switch (stage->constraint_action)
			{
			case _constraint_action_none:
				break;
			case _constraint_break_group:
				damage_select_constraint_group(info, (byte const *)stage,
					object->broken_constraint_mask, (word *)&accumulator->constraints_to_break);
				break;
			case _constraint_loosen_group:
				damage_select_constraint_group(info, (byte const *)stage,
					object->loosened_constraint_mask, (word *)&accumulator->constraints_to_loosen);
				break;
			case _constraint_break_one:
				damage_choose_weighted_constraint(info, (byte const *)stage,
					object->broken_constraint_mask, (word *)&accumulator->constraints_to_break);
				break;
			case _constraint_loosen_one:
				damage_choose_weighted_constraint(info, (byte const *)stage,
					object->loosened_constraint_mask, (word *)&accumulator->constraints_to_loosen);
				break;
			default:
				__assume(0);
			}
		}
	}

	// Request an immediate exit for the occupant of the named seat.
	long seat_name = stage->seat_name;

	if (seat_name && seat_name != NONE && ((1 << object->type) & k_object_unit_mask))
	{
		s_unit_definition *definition =
			(s_unit_definition *)g_tag_instances[object->tag_index & k_tag_index_mask].bytes;
		long seat_count = definition->unit.seats.count;
		long seat_index;

		for (seat_index = 0; seat_index < seat_count; ++seat_index)
		{
			if (((s_unit_seat_definition const *)definition->unit.seats.address)[seat_index].label == seat_name)
				break;
		}
		if (seat_index != seat_count)
		{
			s_unit_child_iterator iterator;

			attached_unit_iterator_begin(object_index, &iterator);
			while (attached_unit_iterator_next(&iterator))
			{
				if (iterator.seat_index == seat_index)
				{
					s_unit_request request;

					memset(&request, 0, sizeof(request));
					request.type = _unit_request_vehicle_exit_immediate;
					unit_request_dispatch(iterator.unit_index, &request);
				}
			}
		}
	}

	// Destroy every variant child whose tag appears at this marker in any variant, wherever the child is attached.
	long parent_marker_name = stage->child_attachment_marker;

	if (parent_marker_name != NONE && parent_marker_name)
		damage_destroy_variant_children(object_index, parent_marker_name);
}

bool ai_scale_outgoing_damage(
	long actor_index, real *damage, s_damage_event const *source);
real game_engine_damage_scale_between_players(long attacker_index, long victim_index);
bool bit_vector_has_bit(const dword *flags, long bit);

// Draws a damage value between the bounds from the deterministic random sequence.
PRIVATE inline real damage_random_range(real lower, real upper)
{
	real random = random_next_real(&g_random_seeds->deterministic_seed, __FILE__, __LINE__);

	return (upper - lower) * random + lower;
}

/* Returns true if the two teams are enemies under the campaign rules used by game_is_team_hostile.
   A team number outside the allegiance table counts as hostile. */
PRIVATE inline bool damage_teams_hostile(short team_a, short team_b)
{
	bool result = true;

	if (team_a >= 0 && team_a < k_allegiance_team_count && team_b >= 0 && team_b < k_allegiance_team_count)
		result = !bit_vector_has_bit(g_game_allegiance_globals->peace_bits, team_a *
			k_allegiance_team_count + team_b);
	return result;
}

/* Returns the damage of a hit before armor. This is a random amount between the tag's two bounds,
   blended with the minimum by event->scale and scaled by event, actor and game modifiers.
   Equal bounds skip the random draw. Initialize *is_campaign_enemy_attacker to false.
   It becomes true when campaign difficulty scales an attack from a team hostile to the players' team.
   definition_bytes points at side_effect in the damage tag. A multiplayer scale of zero clears
   the event's shield bypass. */
// @retail 0xd9b60
real damage_calculate_base_amount(s_damage_event *event, byte const *definition_bytes, long object_index,
	bool *is_campaign_enemy_attacker)
{
	s_damage_effect_definition const *definition = (s_damage_effect_definition const *)definition_bytes;
	real amount = definition->damage_lower;

	if (amount == definition->damage_upper)
		amount = definition->damage_lower;
	else
		amount = damage_random_range(definition->damage_lower, definition->damage_upper);

	// Apply the event multiplier before the owner's outgoing damage modifier. A gunner takes the owner's place here.
	real damage = ((1.0f - event->scale) * definition->minimum_damage + amount * event->scale) *
		event->damage_multiplier;

	if (event->owner.object_index != NONE)
	{
		s_unit_record *owner = (s_unit_record *)object_try_get(event->owner.object_index, k_object_unit_mask);

		if (owner)
		{
			if (owner->gunner_index != NONE)
				owner = (s_unit_record *)DAMAGE_OBJECT(owner->gunner_index);
			if (owner->actor_index != NONE)
				ai_scale_outgoing_damage(owner->actor_index, &damage, event);

			if (g_current_game->game_mode == _game_mode_campaign_level)
			{
				s_damage_object *object = DAMAGE_OBJECT(object_index);

				if (((1 << object->type) & k_object_unit_mask) &&
					(bool)((((s_unit_record *)object)->state_flags >> _unit_only_hurt_by_player_team_bit) & 1) &&
					owner->team != k_ai_player_team)
				{
					damage = 0.0f;
				}
			}
		}
	}

	// Multiplayer scales by player pair. Campaign uses the attacking team.
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		real scale = game_engine_damage_scale_between_players(event->owner.player_index, damage_get_target_player(object_index));

		damage = scale * damage;
		if (scale == 0.0f)
			event->in_shield_bypass_radius = false;
	}
	else
	{
		short team = event->owner.team;

		if (team != NONE && g_current_game->game_mode == _game_mode_campaign_level && damage_teams_hostile(team,
			k_ai_player_team))
		{
			damage = game_get_campaign_modifier(_campaign_enemy_damage) * damage;
			*is_campaign_enemy_attacker = true;
		}
	}
	return damage;
}

void unit_set_reaction_to_damage(long unit_index, dword damage_result_flags, s_damage_event const *event, s_damage_report *report);
void creature_controller_on_death(long object_index, word damage_type, long attacker_index);

/* The pragma is there to match the original's code. */
#pragma inline_depth(0)
/* Handles a creature's death on body depletion and notifies its swarm or flock if it has one.
   If either death time is positive, destruction starts after a random delay between the two bounds in seconds.
   A delay that rounds to zero ticks leaves the destruction timer off. */
// @retail 0x119280
void creature_on_lethal_damage(long object_index, dword flags, s_damage_report const *report)
{
	s_creature_datum *creature = CREATURE_GET(object_index);
	if (flags & k_damage_result_body_depleted)
	{
		s_creature_definition *tag =
			(s_creature_definition *)g_tag_instances[creature->definition_index & k_tag_index_mask].bytes;

		if ((tag->minimum_death_time > tag->maximum_death_time ? tag->minimum_death_time : tag->maximum_death_time) > 0.0f)
		{
			real maximum_time = tag->maximum_death_time;
			real minimum_time = tag->minimum_death_time;
			// The seed step is written out here to match the original's code.
			real ticks = ((maximum_time - minimum_time) * ((real)((g_random_seeds->deterministic_seed =
				g_random_seeds->deterministic_seed * k_object_random_multiplier +
				k_object_random_increment) >> (long)k_object_random_shift) * (1.f / k_random_word_maximum_real)) + minimum_time) *
				g_game_time_globals->ticks_per_second;
			long countdown;
			__asm
			{
				fld ticks
				fistp countdown
			}
			creature->destruction_ticks = (short)countdown;
		}
		if (creature->controller_type != NONE)
		{
			s_damage_definition *damage_effect_tag =
				(s_damage_definition *)g_tag_instances[report->definition_index & k_tag_index_mask].bytes;
			creature_controller_on_death(object_index, damage_effect_tag->unsigned_category, report->owner.object_index);
		}
	}
}
#pragma inline_depth(255)

/* Fills in the report of the damage to an object, and lets a unit choose its reaction or a dead creature
   start its countdown. The order of the parameters matches the original's code. */
// @retail 0xd9490
void damage_build_object_report(s_damage_event const *event, s_damage_object_result const *accumulator, s_damage_report *report,
	long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);

	report->flags = 0;
	report->definition_index = event->definition_index;
	report->body_damage = accumulator->body_damage;
	report->shield_damage = accumulator->shield_damage;
	report->origin = event->origin;
	report->owner = event->owner;
	report->scale = event->damage_multiplier * event->scale;
	report->feedback_scale = event->feedback_scale;
	report->reaction_animation_index = accumulator->reaction_animation_index;
	report->hit_node_index = (short)accumulator->hit_node_index;
	report->distance = event->distance;
	report->reaction_type = _unit_reaction_none;
	if (event->flag_bytes[0] & k_damage_blast)
		report->direction = event->node_direction;
	else
		report->direction = event->direction;
	report->damage_kind = event->damage_kind;

	// Combine the event flags and the outcome for this object. The network sends only some of these flags.
	if (accumulator->flags & k_damage_result_body_depleted)
		report->flags |= k_damage_report_body_depleted;
	if (accumulator->flags & k_damage_result_delete_object)
		report->flags |= k_damage_report_delete_object;
	if (accumulator->flags & k_damage_result_shield_depleted)
		report->flags |= k_damage_report_shield_depleted;
	if (event->flag_bytes[0] & k_damage_unscored)
		report->flags |= k_damage_report_unscored;
	if (event->flag_bytes[0] & k_damage_blast)
		report->flags |= k_damage_report_blast;
	if (accumulator->flags & k_damage_result_nonhostile)
		report->flags |= k_damage_report_nonhostile;
	if (event->flag_bytes[0] & k_damage_no_reaction)
		report->flags |= k_damage_report_no_reaction;
	if (accumulator->flags & k_damage_result_killed_outright)
		report->flags |= k_damage_report_killed_outright;
	if (accumulator->flags & k_damage_result_lethal_region)
		report->flags |= k_damage_report_lethal_region;
	if (event->flags & k_damage_outside_blast)
		report->flags |= k_damage_report_outside_blast;
	if (accumulator->flags & k_damage_result_direct_target)
		report->flags |= k_damage_report_direct_target;
	if (accumulator->base_damage > 0.0f)
		report->flags |= k_damage_report_positive_base_damage;

	// Units choose a reaction now. Dead creatures can start a destruction countdown.
	if ((1 << object->type) & k_object_unit_mask)
		unit_set_reaction_to_damage(object_index, accumulator->flags, event, report);
	else if ((1 << object->type) & k_object_creature_flag)
		creature_on_lethal_damage(object_index, accumulator->flags, report);
}

long unit_inventory_weapon_index(long unit_index, short equipped_slot_index);
void weapon_drain_battery_on_kill(long weapon_index, long victim_unit_index);
void __stdcall object_apply_impulse(long object_index, long node_index, point3f const *point,
	vector3f const *velocity_change, vector3f const *spin);
void projectile_apply_impulse(long projectile_index, vector3f const *impulse);
void item_apply_impulse(vector3f const *impulse, long item_index, bool can_start_countdown);
void __stdcall biped_apply_damage_impulse(long biped_object_index, vector3f const *impulse);
void creature_apply_impulse(long creature_index, vector3f const *impulse);
struct s_statborg;
s_statborg *game_engine_get_statborg();
void __stdcall game_engine_score_unit_death(s_statborg *score_table, long object_index, long player_index, word team, byte kind);
void player_hint_on_enemy_kill(long player_index, long object_index, byte kind);
void __stdcall unit_on_damaged(long unit_index, s_damage_report const *report);
void simulation_event_send_damage_aftermath(long object_index, s_damage_report const *report);

/* Records recent damage, applies impulses and triggers unit reactions.
   Scoring requires a score table and a report of a unit's body depletion.
   Distributed clients and unscored kills skip scoring.
   Some melee kills drain the equipped weapon. The campaign melee recharge modifier
   gives an armed player one full shield for an ordinary melee kill, up to triple strength.
   Destroys the object if the report requests deletion. Passes the report to the network
   code, which decides whether to send it. */
// @retail 0xd9640
void damage_apply_aftermath(s_damage_report const *report, long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_object_definition *object_definition =
		(s_object_definition *)g_tag_instances[object->tag_index & k_tag_index_mask].bytes;
	s_damage_definition *definition =
		(s_damage_definition *)g_tag_instances[report->definition_index & k_tag_index_mask].bytes;
	real body_damage = report->body_damage;

	// Count depletion as at least one full body of recent damage.
	if ((report->flags & k_damage_report_body_depleted) && !(body_damage > 1.0f))
		body_damage = 1.0f;
	if (body_damage > k_real_epsilon)
	{
		object->lingering_body_damage = CEILING(body_damage + object->lingering_body_damage, 1.0f);
		object->recent_body_damage = CEILING(object->recent_body_damage + body_damage, 1.0f);
		object->body_damage_ticks = 0;
	}

	// An armed attacker can spend battery or regain shield on a kill.
	if ((report->flags & k_damage_report_body_depleted) && report->owner.object_index != NONE)
	{
		s_damage_object *owner = (s_damage_object *)object_try_get(report->owner.object_index, k_object_unit_mask);

		if (owner)
		{
			long weapon_index = unit_inventory_weapon_index(report->owner.object_index,
				((s_unit_record *)DAMAGE_OBJECT(report->owner.object_index))->primary_weapon_slot);

			if (weapon_index != NONE)
			{
				byte kind = report->damage_kind & k_damage_reporting_mask;

				if (kind == _damage_melee_battery_drain)
				{
					weapon_drain_battery_on_kill(weapon_index, object_index);
				}
				else if (owner->player_index != NONE && g_current_game->game_mode == _game_mode_campaign_level &&
					g_campaign_modifiers_active[_campaign_modifier_shields_by_melee] && kind == _damage_melee_ordinary)
				{
					owner->shield_vitality += 1.0f;
					if (owner->shield_vitality > k_overcharged_shield)
						owner->shield_vitality = k_overcharged_shield;
				}
			}
		}
	}

	// A scripted shield fade owns its timer until the override ends.
	real shield_damage = report->shield_damage;

	if (!TEST_FIELD_BIT(object->damage_flags.overrides_shield_damage_decay))
	{
		if ((report->flags & k_damage_report_shield_depleted) && !(shield_damage > 1.0f))
			shield_damage = 1.0f;
		if (shield_damage > k_real_epsilon)
		{
			object->lingering_shield_damage = CEILING(shield_damage + object->lingering_shield_damage, 1.0f);
			object->recent_shield_damage = CEILING(object->recent_shield_damage + shield_damage, 1.0f);
			object->shield_damage_ticks = 0;
		}
	}

	// Only direct targets, including riders hit separately, trigger an impulse.
	// An attached vehicle, machine or crate can pass it to the root.
	if (object_definition->acceleration_scale > k_impulse_threshold && (report->flags & k_damage_report_direct_target))
	{
		vector3f direction = report->direction;
		real scale = definition->impulse * object_definition->acceleration_scale;

		if (!(report->flags & k_damage_report_outside_blast) && scale > k_impulse_threshold)
		{
			long type = (char)object->type;
			dword type_mask = 1 << type;

			if (!(type_mask & k_object_projectile_flag))
			{
				object->owner_player_index = report->owner.player_index;
				object->owner_object_index = report->owner.object_index;
				object->owner_team = report->owner.team;
			}
			bool pushable = true;

			if (type_mask & k_object_unit_mask)
				pushable = !((((s_unit_record *)object)->state_flags >> _unit_ignore_reaction_bit) & 1);
			if (pushable)
			{
				bool can_trigger_item_detonation = report->scale > k_item_detonation_scale_threshold &&
					(definition->hit_rules & k_hit_rule_penetrate_protection);
				vector3f impulse;
				vector3f lifted_impulse;
				vector3f thrown_impulse;

				// The campaign impulse modifier scales both upward throws and the strength test but leaves the direct
				// impulse unchanged.
				impulse.i = direction.i * scale;
				impulse.j = direction.j * scale;
				impulse.k = direction.k * scale;
				if (g_current_game->game_mode == _game_mode_campaign_level &&
					g_campaign_modifiers_active[_campaign_modifier_triple_impulse])
					scale *= k_campaign_impulse_multiplier;

				direction.k += k_blast_impulse_lift;
				vector3f_normalize_get_length(&direction);
				lifted_impulse.i = direction.i * scale;
				lifted_impulse.j = direction.j * scale;
				lifted_impulse.k = direction.k * scale;
				direction.k += k_extra_throw_lift;
				vector3f_normalize_get_length(&direction);
				thrown_impulse.i = direction.i * scale;
				thrown_impulse.j = direction.j * scale;
				thrown_impulse.k = direction.k * scale;

				// Units, machines, crates and creatures require an adjusted scale above 0.3.
				// Test the adjusted scale even for objects that receive the original impulse.
				if (!(type_mask & k_object_units_machines_crates_creatures_mask) || scale > k_heavy_object_impulse_threshold)
				{
					switch (type)
					{
					case _object_kind_vehicle:
					case _object_kind_machine:
					case _object_kind_crate:
						if (report->flags & k_damage_report_blast)
							object_apply_impulse(object_index, NONE, &report->origin, &lifted_impulse, NULL);
						else
							object_apply_impulse(object_index, report->hit_node_index, &report->origin, &impulse, NULL);
						break;
					case _object_kind_projectile:
						projectile_apply_impulse(object_index, &thrown_impulse);
						break;
					case _object_kind_weapon:
					case _object_kind_equipment:
					case _object_kind_garbage:
						item_apply_impulse(&thrown_impulse, object_index, can_trigger_item_detonation);
						break;
					case _object_kind_biped:
						biped_apply_damage_impulse(object_index, &thrown_impulse);
						break;
					case _object_kind_creature:
						creature_apply_impulse(object_index, &thrown_impulse);
						break;
					}
				}
			}
		}
	}

	// Score eligible unit deaths and update local players' hints for enemy kills.
	if (g_current_game->simulation_mode != _simulation_distributed_client && !(report->flags & k_damage_report_unscored) &&
		((1 << object->type) & k_object_unit_mask) && (report->flags & k_damage_report_body_depleted))
	{
		if (game_engine_get_statborg())
		{
			game_engine_score_unit_death(game_engine_get_statborg(), object_index, report->owner.player_index, report->owner.team,
				report->damage_kind);
		}

		long player_index = report->owner.player_index;

		if (player_index != NONE && record_pool_lookup(g_player_records, player_index))
			player_hint_on_enemy_kill(player_index, object_index, report->damage_kind);
	}

	// Run local reactions before sending the report.
	if ((1 << object->type) & k_object_unit_mask)
		unit_on_damaged(object_index, report);
	if (report->flags & k_damage_report_delete_object)
		damage_destroy_object(object_index);
	simulation_event_send_damage_aftermath(object_index, report);
}

enum
{
	/* The console has room for 32 targets. The PC version has room for as many as a byte can number. */
	k_maximum_damage_targets = PORT_OR_CONSOLE(256, 32)
};

/* Damages regions by splitting a fresh blast or collision roll among eligible model targets.
   Falloff uses the distance from the marker minus the target radius. Targets without a valid region waste their share.
   Recursive calls for vulnerable variant children pass forwarded_damage along without using it. */
// @retail 0xd82e0
void __stdcall damage_distribute_across_markers(s_damage_event *event, real forwarded_damage, long object_index,
	s_damage_object_result *accumulator)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_object_definition *object_definition =
		(s_object_definition *)g_tag_instances[object->tag_index & k_tag_index_mask].bytes;
	s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);
	s_damage_definition *damage_tag =
		(s_damage_definition *)g_tag_instances[event->definition_index & k_tag_index_mask].bytes;
	// The full tag supplies the radii. The hit calculation takes the block starting at side_effect.
	s_damage_effect_definition *definition = &((s_damage_effect_tag *)damage_tag)->definition;

	if (info && object_definition->model_tag_index != NONE)
	{
		s_model_tag_view *model =
			(s_model_tag_view *)g_tag_instances[object_definition->model_tag_index & k_tag_index_mask].bytes;
		long eligible_target_count = 0;
		byte target_indices[k_maximum_damage_targets];
		real target_weights[k_maximum_damage_targets];

		// Record distance weights for targets in range whose marker cones contain the event origin.
		for (long i = 0; i < model->target_count; i++)
		{
			s_model_target *entry = &model->targets[i];
			short region_index = entry->damage_region_index;
			s_damage_info_region *region = NULL;

			if (region_index >= 0 && region_index < info->region_count)
				region = &info->regions[region_index];
			if (region && !(region->vitality > 0.0f))
				continue;

			s_object_marker marker;

			long marker_name = entry->marker_name;

			if (object_find_markers(object_index, marker_name, &marker, 1, false) == 1)
			{
				vector3f direction;

				direction.i = event->origin.x - marker.matrix.position.x;
				direction.j = event->origin.y - marker.matrix.position.y;
				direction.k = event->origin.z - marker.matrix.position.z;

				real distance = vector3f_normalize_get_length(&direction) - entry->radius;

				if (!(distance > 0.0f))
					distance = 0.0f;
				if (damage_tag->maximum_radius >= distance &&
					entry->maximum_facing_angle > acos(marker.matrix.forward.k * direction.k +
						marker.matrix.forward.j * direction.j + marker.matrix.forward.i * direction.i))
				{
					real range = damage_tag->maximum_radius - damage_tag->minimum_radius;
					real scale;

					if (range > 0.0f)
						scale = 1.0f - (distance - damage_tag->minimum_radius) / range;
					else
						scale = 1.0f;
					scale = PIN(scale, 0.0f, 1.0f);
					PORT_BREAK_WITH_NOTE_IF(i >= (long)NUMBEROF(target_indices),
						"this level has a model with more than 256 targets: a blast does not reach the rest");
					target_indices[eligible_target_count] = (byte)i;
					target_weights[eligible_target_count] = scale;
					eligible_target_count++;
				}
			}
		}

		// Roll once for this object and apply the material's armor factors.
		if (eligible_target_count > 0)
		{
			bool is_campaign_enemy_attacker = false;
			real amount = damage_calculate_base_amount(event, (byte const *)definition, object_index, &is_campaign_enemy_attacker);

			if (global_material_get(event->material_index.m_index))
			{
				amount = damage_get_armor_multiplier(definition->damage_group, definition->damage_group_b,
					global_material_get_by_index(event->material_index)->armor_group,
					global_material_get_by_index(event->material_index)->armor_group_b) * amount;
			}
			if (amount > 0.0f)
			{
				real total = 0.0f;
				// Marker hits skip the capacity adjustment when campaign difficulty already scaled the attack.
				real maximum_body = object_body_capacity(object_index, is_campaign_enemy_attacker);
				real scale = (maximum_body > 0.0f ? 1.0f / maximum_body : 0.0f) * amount;
				long i;

				// Split the fraction of body capacity by weight. Negligible total weight gives zero shares.
				for (i = 0; i < eligible_target_count; i++)
					total += target_weights[i];
				for (i = 0; i < eligible_target_count; i++)
				{
					s_model_target *entry = DAMAGE_MODEL_ENTRY(s_model_target, model->targets, target_indices[i]);
					real share = 0.0f;

					if (total > k_real_epsilon)
						share = target_weights[i] / total * scale;

					if (entry->damage_region_index >= 0 && entry->damage_region_index < info->region_count)
					{
						damage_advance_region_level(info, object_index, &event->owner, entry->damage_region_index,
							share / info->regions[entry->damage_region_index].vitality, accumulator);
					}
				}
			}
		}
	}

	// Each vulnerable variant child gets its own report and rolls damage if any markers qualify.
	for (long child_index = object->first_child_object_index; child_index != NONE; )
	{
		s_damage_object *child = DAMAGE_OBJECT(child_index);

		if (TEST_FIELD_BIT(child->object_flags.is_variant_child) && !TEST_FIELD_BIT(child->damage_flags.is_invulnerable))
		{
			s_damage_object_result child_accumulator;
			s_damage_report report;

			memset(&child_accumulator, 0, sizeof(child_accumulator));
			damage_distribute_across_markers(event, forwarded_damage, child_index, &child_accumulator);
			damage_build_object_report(event, &child_accumulator, &report, child_index);
			if (g_current_game->simulation_mode == _simulation_distributed_client)
				report.flags &= ~k_damage_report_body_depleted;
			damage_apply_aftermath(&report, child_index);
			if ((child_accumulator.flags & k_damage_result_delete_object) &&
				g_current_game->simulation_mode != _simulation_distributed_client)
				object_request_deletion(child_index);
		}
		child_index = child->next_sibling_index;
	}
}

bool __stdcall unit_is_facing_along_direction(long object_index, vector3f const *direction);
void __stdcall damage_propagate_to_riders(s_damage_event const *event, long vehicle_index);
void player_shot_log_credit_hit(long player_index, short shot_identifier, long target_player_index);

enum
{
	k_maximum_damage_objects_in_chain = 16
};

/* Applies a hit and reports damage for each object visited. The blast, outright kill and
   passed-to-rider flags skip carriers. Other hits pass from the outermost carrier to the target.
   The node, region and material indices belong to the original target. Each can be NONE.
   The impact normal can be NULL.
   The hit material selects the damage region, otherwise the model supplies the default.
   The hit can update the event's material and remaining vitality and consume its shot ID.
   The port limits the chain to 16 objects including the target. The console assumes it fits. */
// @retail 0xd7b80
void __stdcall damage_apply_to_object(s_damage_event *event, long object_index, short node_index, short hit_region_index,
	short model_material_index,
	vector3f const *impact_normal)
{
	bool allow_parent_body_damage = true;
	bool allow_parent_shield_damage = true;
	bool is_campaign_enemy_attacker = false;
	s_damage_effect_tag *tag = (s_damage_effect_tag *)g_tag_instances[event->definition_index & k_tag_index_mask].bytes;
	s_damage_effect_definition *definition = &tag->definition;
	real amount = damage_calculate_base_amount(event, (byte const *)&tag->definition, object_index, &is_campaign_enemy_attacker);
	real damage = amount;
	long objects[k_maximum_damage_objects_in_chain];
	long object_count = 0;
	bool recorded_vitality = false;

	// The chain starts at the target and grows outward through its parents unless a flag stops it.
	if ((event->flags & (k_damage_blast | k_damage_kill_outright)) || (event->flags & k_damage_passed_to_rider))
	{
		objects[0] = object_index;
		object_count = 1;
	}
	else
	{
		long index = object_index;
		while (index != NONE)
		{
			PORT_BREAK_WITH_NOTE_IF(object_count == NUMBEROF(objects),
				"this level has a chain of more than 16 attached objects: a hit does not reach the outer ones");
			objects[object_count++] = index;
			index = DAMAGE_OBJECT(index)->parent_object_index;
		}
	}

	// The target decides which kinds of protection its parents can provide.
	s_damage_info *target_damage_info = (s_damage_info *)object_get_damage_info(object_index);
	if (target_damage_info)
	{
		allow_parent_body_damage = !((target_damage_info->flags >> _damage_info_skip_parent_body_bit) & 1);
		allow_parent_shield_damage = !((target_damage_info->flags >> _damage_info_skip_parent_shield_bit) & 1);
	}

	// Visit the chain in reverse so each carrier gets first use of the remaining damage.
	for (long i = object_count - 1; i >= 0; i--)
	{
		long current_index = objects[i];
		s_damage_object *object = DAMAGE_OBJECT(current_index);
		s_damage_info *info = (s_damage_info *)object_get_damage_info(current_index);
		s_object_definition *object_definition =
			(s_object_definition *)g_tag_instances[object->tag_index & k_tag_index_mask].bytes;
		s_damage_object_result accumulator;

		memset(&accumulator, 0, sizeof(accumulator));
		accumulator.base_damage = amount;
		accumulator.damage = damage;
		accumulator.reaction_animation_index = NONE;
		if (i == 0)
			accumulator.flags |= k_damage_result_direct_target;

		// The first player-controlled unit consumes a player's shot ID even without credit.
		if (event->shot_identifier != NONE && event->owner.player_index != NONE && ((1 << object->type) & k_object_unit_mask) &&
			object->player_index != NONE)
		{
			player_shot_log_credit_hit(event->owner.player_index, event->shot_identifier, object->player_index);
			event->shot_identifier = NONE;
		}

		if (info && object_definition->model_tag_index != NONE)
		{
			s_model_tag_view *model =
				(s_model_tag_view *)g_tag_instances[object_definition->model_tag_index & k_tag_index_mask].bytes;
			bool unshielded_region = false;

			// Each carrier also tries the target's node for a reaction. Only the target has a hit material.
			accumulator.damage_info = info;
			if (node_index >= 0 && node_index < info->node_reaction_count)
				accumulator.reaction_animation_index =
					TABLE_ENTRY(s_damage_node, info->node_reactions, node_index)->reaction_animation_index;
			if (current_index == object_index)
			{
				if (model_material_index == NONE)
				{
					event->material_index.m_index = info->default_material_index;
				}
				else
				{
					s_model_surface_material *entry =
						DAMAGE_MODEL_ENTRY(s_model_surface_material, model->materials, model_material_index);

					event->material_index.m_index = entry->material_index;
					accumulator.hit_material = entry;
				}
			}
			else if (event->flags & k_damage_blast)
			{
				event->material_index.m_index = info->default_material_index;
			}

			// The supplied region and normal are stored here but do not select the damage region.
			if (i == 0)
			{
				accumulator.hit_region_index = hit_region_index;
				accumulator.hit_node_index = node_index;
				accumulator.impact_normal_address = (long)impact_normal;
			}
			else
			{
				accumulator.hit_region_index = NONE;
				accumulator.hit_node_index = NONE;
				accumulator.impact_normal_address = 0;
			}

			// An unshielded region can take a hit through a full shield.
			long region_index = accumulator.hit_material ? accumulator.hit_material->damage_region_index :
				info->default_region_index;

			if (region_index >= 0 && region_index < info->region_count &&
				(info->regions[region_index].flags & k_damage_region_unshielded))
				unshielded_region = true;

			if (damage == 0.0f && i == 0 && object->shield_vitality > 0.0f && !unshielded_region)
			{
				event->material_index = info->shield_material_index;
				event->remaining_vitality = object->shield_vitality;
			}

			// Record damage credit even for hits that only produce feedback.
			if (damage > 0.0f || event->in_shield_bypass_radius || event->feedback_scale > 0.0f)
			{
				bool kill = (event->flags >> _damage_kill_outright_bit) & 1;
				s_damage_object *current = DAMAGE_OBJECT(current_index);

				current->owner_object_index = event->owner.object_index;
				current->owner_player_index = event->owner.player_index;
				current->owner_team = event->owner.team;
				if (is_campaign_enemy_attacker)
					accumulator.flags |= k_damage_result_campaign_enemy;
				if (event->owner.team != NONE && ((1 << object->type) & k_object_unit_mask) &&
					!game_is_team_hostile(object->team, event->owner.team))
				{
					accumulator.flags |= k_damage_result_nonhostile;
				}

				// Kills from behind can bypass shields. Some animations waive the facing test.
				if (i == 0 && object->parent_object_index == NONE && !(event->flags & k_damage_passed_to_rider) &&
					definition->side_effect == _damage_side_effect_kill_from_behind &&
						unit_is_facing_along_direction(current_index, &event->direction) &&
					!TEST_FIELD_BIT(object->damage_flags.is_invulnerable))
				{
					if (!(DAMAGE_OBJECT_TYPE_FLAG(current_index) & k_object_unit_mask) ||
						game_is_team_hostile(event->owner.team, DAMAGE_OBJECT(current_index)->team))
					{
						kill = true;
						event->damage_kind = (event->damage_kind & k_damage_reporting_mask) | k_damage_from_behind_or_attachment;
					}
				}

				// Apply the seat multiplier at each step from carrier to rider before the kill test.
				if (i + 1 < object_count)
					accumulator.damage = damage_get_rider_multiplier(current_index, objects[i + 1], event) * damage;

				if (!(info->flags & k_damage_info_cannot_die) && !TEST_FIELD_BIT(object->damage_flags.cannot_die) && kill &&
					!TEST_FIELD_BIT(object->damage_flags.body_depleted))
				{
					object->shield_vitality = 0.0f;
					object_mark_shield_depleted(current_index);
					object->body_vitality = 0.0f;
					object_mark_body_depleted(current_index, &event->owner, !((event->flags >> _damage_unscored_bit) & 1), false);
					accumulator.flags |= (k_damage_result_body_depleted | k_damage_result_killed_outright);
				}

				// An eligible shield takes its share before the body. Riders roll their own damage from the
				// event, so what the shield absorbs does not spare them.
				if (!(event->flags & k_damage_skip_shield) && !(definition->flags & k_hit_rule_skip_shield) &&
					(!unshielded_region || event->in_shield_bypass_radius) &&
					object->maximum_shield_vitality > 0.0f)
				{
					if (i == 0 || allow_parent_shield_damage && (info->flags & k_damage_info_shield_covers_children))
						damage_apply_to_shield(current_index, definition, event, &accumulator);
				}

				if (g_current_game->simulation_mode != _simulation_distributed_client &&
					(DAMAGE_OBJECT_TYPE_FLAG(current_index) & k_object_vehicle_flag) && i == 0 &&
					accumulator.damage_info && (!(event->flags & k_damage_from_attached_projectile) ||
						(info->flags & k_damage_info_attached_shot_hits_riders)))
				{
					damage_propagate_to_riders(event, current_index);
				}

				if (!(definition->flags & k_hit_rule_skip_body) && (i == 0 || allow_parent_body_damage &&
					(accumulator.damage_info->flags & k_damage_info_body_covers_children)))
				{
					if ((event->flags & k_damage_blast) || (event->flags & k_damage_collision))
						damage_distribute_across_markers(event, accumulator.damage, current_index, &accumulator);
					damage_apply_to_body(current_index, definition, event, &accumulator);
				}

				// Record vitality at the first significant damage. The target can replace the material and, on a
				// zero-damage shield hit, the vitality too.
				if (!recorded_vitality &&
					(accumulator.shield_damage > k_real_epsilon || accumulator.other_damage > k_real_epsilon ||
						accumulator.body_damage > k_real_epsilon))
				{
					if (accumulator.shield_damage > MAX(accumulator.body_damage, accumulator.other_damage))
					{
						event->material_index = accumulator.damage_info->shield_material_index;
						event->remaining_vitality = object->shield_vitality;
					}
					else
					{
						event->remaining_vitality = PIN(object->body_vitality, 0.0f, 1.0f);
					}
					object_wake_with_parents(current_index);
					recorded_vitality = true;
				}
			}
		}

		// Joint changes go to the original target even when this report is for a carrier.
		if (object->physlib_component_index != NONE && (accumulator.constraints_to_break || accumulator.constraints_to_loosen))
			damage_apply_constraint_changes(object_index, accumulator.constraints_to_break, accumulator.constraints_to_loosen);

		s_damage_report report;

		// Deliver this report before passing the remaining damage to the next object.
		damage_build_object_report(event, &accumulator, &report, current_index);
		if (g_current_game->simulation_mode == _simulation_distributed_client)
			report.flags &= ~k_damage_report_body_depleted;
		damage_apply_aftermath(&report, current_index);
		if ((accumulator.flags & k_damage_result_delete_object) && g_current_game->simulation_mode != _simulation_distributed_client)
			object_request_deletion(current_index);
		damage = accumulator.damage;
	}
}

/* Passes a vehicle hit to eligible riders, scaling damage by seat and distance.
   The outer multiplier applies at the seat radius. Riders share one event copy.
   Attached vehicles inherit that copy as the last matching rider leaves it. */
// @retail 0xdb210
void __stdcall damage_propagate_to_riders(s_damage_event const *event, long vehicle_index)
{
	s_damage_definition *definition =
		(s_damage_definition *)g_tag_instances[event->definition_index & k_tag_index_mask].bytes;
	s_damage_object *vehicle = DAMAGE_OBJECT(vehicle_index);
	s_damage_info *info = (s_damage_info *)object_get_damage_info(vehicle_index);
	s_unit_definition *parent_unit_tag =
		(s_unit_definition *)g_tag_instances[vehicle->tag_index & k_tag_index_mask].bytes;
	s_damage_event rider_event = *event;
	s_unit_child_iterator iterator;

	attached_unit_iterator_begin(vehicle_index, &iterator);
	rider_event.flags |= k_damage_passed_to_rider;
	while (attached_unit_iterator_next(&iterator))
	{
		long unit_index = iterator.unit_index;
		s_damage_object *unit = DAMAGE_OBJECT(unit_index);
		real delta_x = unit->bounds_center.x - event->origin.x;
		real delta_y = unit->bounds_center.y - event->origin.y;
		real delta_z = unit->bounds_center.z - event->origin.z;
		real distance_squared = delta_z * delta_z + delta_y * delta_y + delta_x * delta_x;

		if (unit->parent_seat_index == NONE || unit_index == event->ignored_object_index)
			continue;
		if ((definition->hit_rules & k_hit_rule_exclude_owner) && unit_index == event->owner.object_index)
			continue;
		if ((definition->hit_rules & k_hit_rule_enemies_only) && !game_is_team_hostile(unit->team, event->owner.team))
			continue;

		s_unit_seat_definition *seat =
			TABLE_ENTRY(s_unit_seat_definition, parent_unit_tag->unit.seats.address, unit->parent_seat_index);

		// Match the occupied seat by label, then choose its multiplier by distance.
		for (long i = 0; i < info->seat_count; i++)
		{
			s_damage_seat *entry = TABLE_ENTRY(s_damage_seat, info->seats, i);

			if (entry->label == seat->label)
			{
				real radius = entry->radius;
				real scale;

				// Byte offsets preserve the order of the multiplier loads to match the original's code.
				if (radius * radius > distance_squared)
					scale =
						*(real *)((byte *)entry + offsetof(s_damage_seat, inner_multiplier)) * definition->inner_rider_multiplier;
				else
					scale =
						*(real *)((byte *)entry + offsetof(s_damage_seat, outer_multiplier)) * definition->outer_rider_multiplier;
				rider_event.damage_multiplier = event->damage_multiplier * scale;
				damage_apply_to_object(&rider_event, unit_index, NONE, NONE, NONE, NULL);
				break;
			}
		}
	}

	// Continue through vehicles carried by this vehicle.
	for (long child_index = vehicle->first_child_object_index; child_index != NONE; )
	{
		s_damage_object *child = DAMAGE_OBJECT(child_index);

		if (((1 << child->type) & k_object_vehicle_flag) && child_index != NONE && object_get_damage_info(child_index))
			damage_propagate_to_riders(&rider_event, child_index);
		child_index = child->next_sibling_index;
	}
}

/* Sets or clears invulnerability on each listed object and its direct variant children.
   This blocks ordinary body and shield damage. Outright kills and hits through markers can bypass it. */
// @retail 0xd87e0
void object_list_set_damage_enabled(long list_index, bool can_take_damage)
{
	long reference_index;
	// Without a list this stays NONE, and the loop below ends at once.
	long object_index = list_index;

	if (list_index != NONE)
	{
		reference_index =
			((s_script_object_list *)g_object_list_headers->data)[list_index & k_record_pool_index_mask].first_reference_index;
		object_index = object_list_advance_reference(&reference_index);
	}

	while (object_index != NONE)
	{
		s_damage_object *object = DAMAGE_OBJECT(object_index);

		if (!can_take_damage)
			object->damage_flags.is_invulnerable = true;
		else
			object->damage_flags.is_invulnerable = false;
		for (long child_index = object->first_child_object_index; child_index != NONE; )
		{
			s_damage_object *child = DAMAGE_OBJECT(child_index);

			if (TEST_FIELD_BIT(child->object_flags.is_variant_child))
			{
				if (!can_take_damage)
					child->damage_flags.is_invulnerable = true;
				else
					child->damage_flags.is_invulnerable = false;
			}
			child_index = child->next_sibling_index;
		}
		object_index = object_list_advance_reference_inlined(&reference_index);
	}
}

/* Counts model targets with the given name whose marker is missing on the object or its direct variant children.
   A parent or holder can supply the marker. An empty name falls back to the first node. */
// @retail 0xd88f0
short __stdcall damage_count_missing_markers(long object_index, long marker_name)
{
	short missing_count = 0;

	for (long index = object_index; index != NONE; )
	{
		s_object_header_datum *datum = (s_object_header_datum *)datum_get_inlined(g_object_headers, index);
		s_damage_object *object = NULL;

		if (datum && (1 << datum->type))
		{
			object = (s_damage_object *)datum->object;
			if (object && (object_index == index || TEST_FIELD_BIT(object->object_flags.is_variant_child)))
			{
				long model_index =
					((s_object_definition *)g_tag_instances[object->tag_index & k_tag_index_mask].bytes)->model_tag_index;

				if (model_index != NONE)
				{
					s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;
					long target_count = model->target_count;

					for (long i = 0; i < target_count; i++)
					{
						s_model_target *entry = &model->targets[i];

						if (entry->marker_name == marker_name)
						{
							s_object_marker marker;

							if (!object_find_markers(index, entry->marker_name, &marker, 1, false))
								missing_count++;
						}
					}
				}
			}
		}
		if (index == NONE)
			break;
		if (index == object_index)
			index = object->first_child_object_index;
		else
			index = object->next_sibling_index;
	}
	return missing_count;
}

/* Applies a script's damage to the first region with the given name. damage is a share of the region's vitality.
   A destruction stage can mark the object for deletion. */
// @retail 0xd8a40
void damage_apply_to_named_region(long object_index, long region_name, real damage)
{
	if (object_index != NONE)
	{
		s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);

		if (info && region_name && region_name != NONE)
		{
			long region_index;

			for (region_index = 0; region_index < info->region_count; region_index++)
			{
				if (info->regions[region_index].name == region_name)
					break;
			}
			if (region_index != info->region_count)
			{
				s_damage_object_result accumulator;

				memset(&accumulator, 0, sizeof(accumulator));
				damage_advance_region_level(info, object_index, g_damage_owner_none, region_index, damage, &accumulator);
				if (accumulator.constraints_to_break || accumulator.constraints_to_loosen)
					damage_apply_constraint_changes(object_index, accumulator.constraints_to_break,
						accumulator.constraints_to_loosen);
				if (accumulator.flags & k_damage_result_delete_object)
					damage_destroy_object(object_index);
			}
		}
	}
}

void camera_start_fall_spectator(long unit_index);

/* Replays a death reported by the host using the default kill tag and reports a full body and shield of damage.
   A fast fall can start the player's fall camera. An existing death animation suppresses the new reaction.
   The statement order matches the original's code. */
// @retail 0xdc0a0
void damage_force_object_death(long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);

	if (!TEST_FIELD_BIT(object->damage_flags.body_depleted))
	{
		s_falling_damage_settings *damage_globals = (s_falling_damage_settings *)g_globals_tag->falling_damage;

		if (damage_globals->default_kill_damage_index != NONE)
		{
			bool playing_death_animation = ((1 << object->type) & k_object_unit_mask) ? unit_is_playing_death_animation(object_index) : false;

			if ((1 << object->type) & k_object_biped_flag)
			{
				vector3f velocity;

				object_root_read_velocities(object_index, &velocity, NULL);
				if (((s_biped_record *)object)->physics_mode == _biped_physics_walking &&
					-velocity.k > damage_globals->fatal_fall_speed &&
					object->player_index != NONE)
				{
					camera_start_fall_spectator(object_index);
				}
			}

			object_mark_shield_depleted(object_index);
			object->body_vitality = 0.0f;
			object_mark_body_depleted(object_index, g_damage_owner_none, true, false);

			s_damage_event event;
			s_damage_object_result accumulator;
			s_damage_report report;

			damage_event_initialize(&event, damage_globals->default_kill_damage_index);
			memset(&accumulator, 0, sizeof(accumulator));
			event.scale = 1.0f;
			event.flags |= k_damage_kill_outright;
			accumulator.shield_damage = 1.0f;
			accumulator.body_damage = 1.0f;
			accumulator.reaction_animation_index = NONE;
			accumulator.flags = (k_damage_result_body_depleted | k_damage_result_shield_depleted | k_damage_result_killed_outright);
			accumulator.base_damage = k_forced_death_base_damage;
			damage_build_object_report(&event, &accumulator, &report, object_index);
			if (playing_death_animation)
				report.reaction_type = _unit_reaction_none;
			damage_apply_aftermath(&report, object_index);
		}
	}
}

vector3f *vector3f_get_any_perpendicular(vector3f const *vector, vector3f *perpendicular);
/* Returns true if cover blocks every ray tested between the blast and the target point.
   For units with ray_spread above 0.0001, all four rays must be blocked. Each starts up to
   ray_spread units to one side of the origin, stopping at intervening geometry.
   Other cases use one ray from the origin. */
// @retail 0xd6f90
bool damage_path_is_blocked(long object_index, point3f const *point, s_damage_event const *event)
{
	s_damage_definition *definition =
		(s_damage_definition *)g_tag_instances[event->definition_index & k_tag_index_mask].bytes;
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_collision_test_result collision;

	if (((1 << object->type) & k_object_unit_mask) && definition->ray_spread > k_real_epsilon)
	{
		vector3f offset;
		vector3f side;
		vector3f up;
		real side_scale;
		real up_i;
		real up_scale;
		bool result;

		// Build two perpendicular axes around the line to the target.
		vector3d_from_points3d(&event->origin, point, &offset);
		vector3f_normalize_get_length(vector3f_get_any_perpendicular(&offset, &side));
		cross3f(&offset, &side, &up);
		vector3f_normalize_get_length(&up);

		// Trace to each offset first so a ray cannot start on the far side of cover.
		for (long i = 0; i < k_blast_ray_count; i++)
		{
			collision.material_type = NONE;
			switch (i)
			{
			case _blast_ray_side:
				side_scale = definition->ray_spread;
				offset.i = side.i * side_scale;
				offset.j = side.j * side_scale;
				offset.k = side.k * side_scale;
				break;
			case _blast_ray_opposite_side:
				side_scale = -definition->ray_spread;
				offset.i = side.i * side_scale;
				offset.j = side.j * side_scale;
				offset.k = side.k * side_scale;
				break;
			case _blast_ray_up:
				up_i = up.i;
				up_scale = definition->ray_spread;
				offset.i = up_i * up_scale;
				offset.j = up.j * up_scale;
				offset.k = up.k * up_scale;
				break;
			case _blast_ray_down:
				up_i = up.i;
				up_scale = -definition->ray_spread;
				offset.i = up_i * up_scale;
				offset.j = up.j * up_scale;
				offset.k = up.k * up_scale;
				break;
			}

			// Stop at cover so the ray cannot start behind it.
			collision_trace_line(k_collision_damage_mask, &event->origin, &offset, damage_object_root(object_index),
				event->ignored_object_index,
				&collision);

			point3f start = collision.point;

			// One clear path lets the blast reach the unit.
			result = collision_test_points((k_collision_damage_mask | k_collision_any_hit_flag), &start, point,
				damage_object_root(object_index),
				event->ignored_object_index, &collision);
			if (!result)
				break;
		}
		return result;
	}
	else
	{
		collision.material_type = NONE;
		return collision_test_points((k_collision_damage_mask | k_collision_any_hit_flag), &event->origin, point,
			object_get_root(object_index), event->ignored_object_index,
			&collision);
	}
}

// Returns whether damage has broken the object's physics constraint of the given type and index.
// @retail 0xdb4c0
bool damage_constraint_is_broken(long object_index, long constraint_type, long constraint_index)
{
	s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	bool result = false;

	if (info)
	{
		for (long i = 0; i < info->joint_count; i++)
		{
			s_damage_constraint *constraint = &info->constraints[i];

			if (constraint->index == constraint_index && constraint->type == constraint_type)
			{
				result = (object->broken_constraint_mask & (1 << i)) != 0;
				break;
			}
		}
	}
	return result;
}

// Returns true if damage has loosened the first constraint matching the type and index.
// Another intact constraint on the same link can still hold the parts rigidly together.
// @retail 0xdb540
bool damage_constraint_is_loosened(long object_index, long constraint_type, long constraint_index)
{
	s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	bool result = false;

	if (info)
	{
		for (long i = 0; i < info->joint_count; i++)
		{
			s_damage_constraint *constraint = &info->constraints[i];

			if (constraint->index == constraint_index && constraint->type == constraint_type)
			{
				result = (object->loosened_constraint_mask & (1 << i)) != 0;
				break;
			}
		}
	}
	return result;
}

/* Clears damage flags, including pending kills, and resets restorable region stages.
   Pending stages survive. A part changes appearance only if the model offers a match.
   Vitality and partial region damage stay unchanged. A distributed client does nothing. */
// @retail 0xdb5c0
void object_restore_damage_state(long object_index)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		s_damage_object *object = DAMAGE_OBJECT(object_index);
		s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);

		object->damage_flags_word = 0;
		if (info)
		{
			s_object_region_state *states = (s_object_region_state *)((byte *)object + object->region_states_offset);

			for (long i = 0; i < info->region_count; i++)
			{
				s_damage_info_region *region = &info->regions[i];

				if (region->flags & k_damage_region_restorable)
				{
					states[i].spent_stages = 0;
					if (region->restored_part_index != NONE)
						object_region_change_damage_state(object_index, region->restored_part_index, k_default_region_damage_state, true);
				}
			}
		}
	}
}

/* Lets a vehicle recover once a unit has left it and no biped remains inside. Cancels its deferred death and
   gives it at least a quarter of its body vitality. The unit itself loses its partial region damage and the
   corresponding timers. Nothing happens if the unit's body is depleted or the rider search finds a biped, even
   outside a seat. The search starts at the root unit and includes riders of its variant children.
   If last_rider_died is already set, object_advance_timers still depletes the body. */
// @retail 0xdb670
void damage_on_vehicle_exit(long unit_index, long vehicle_index)
{
	s_damage_object *unit = DAMAGE_OBJECT(unit_index);

	if (!TEST_FIELD_BIT(unit->damage_flags.body_depleted))
	{
		bool no_bipeds = true;
		s_object_child_iterator iterator;

		unit_rider_iterator_begin(&iterator, vehicle_index);
		while (unit_rider_iterator_next(&iterator))
		{
			if ((1 << DAMAGE_OBJECT(iterator.child_index)->type) & k_object_biped_flag)
				no_bipeds = false;
		}
		if (no_bipeds)
		{
			s_damage_object *vehicle = DAMAGE_OBJECT(vehicle_index);

			vehicle->damage_flags.defers_vehicle_death = false;
			if (k_vehicle_exit_minimum_vitality > vehicle->body_vitality)
				vehicle->body_vitality = k_vehicle_exit_minimum_vitality;

			s_object_region_state *state = (s_object_region_state *)((byte *)unit + unit->region_states_offset);

			for (long i = (dword)(long)unit->region_states_size / sizeof(s_object_region_state); i > 0; i--, state++)
			{
				if (state->damage_level > 0)
				{
					state->damage_level = 0;
					state->damage_level_ticks = 0;
				}
			}
		}
	}
}

/* Replays the warning effect during a stage delay or runs the stage when the host reports its destruction.
   A stage can disable a weapon barrel even when it leaves the model's appearance unchanged. */
// @retail 0xdb760
void damage_apply_remote_stage(long region_index, long object_index, long stage_index, long mode)
{
	s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);

	if (info)
	{
		s_damage_owner owner = { 0 };

		owner.object_index = NONE;
		owner.player_index = NONE;
		owner.team = NONE;
		if (mode == _damage_section_delay_effect)
		{
			s_damage_info_stage *stage = &info->regions[region_index].stages[stage_index];

			damage_start_stage_effect(object_index, stage->delay_effect_marker, stage->effect_index, &owner,
				(stage->flags >> _damage_stage_unattached_effect_bit) & 1);
		}
		else
		{
			s_damage_object_result accumulator = { 0 };

			damage_destroy_region_stage(stage_index, info, object_index, &owner, region_index, &accumulator);
		}
	}
}

real game_engine_get_maximum_shield(long player_index, long limit_type);
void new_hud_lower_shown_shield(long player_index, real amount);
bool game_is_distributed_client();

/* Advances damage by one tick and returns true if the object should stay awake for more updates.
   Processes delayed stages, kill requests, recharge and damage decay. A delayed stage can mark
   the object for deletion. Actor settings can override the model's recharge rates and the default
   delays and fade times for recent and lingering damage. */
// @retail 0xd5de0
bool object_advance_timers(long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);
	bool keep_awake = false;

	// Melee recharge keeps normal player recharge stunned in campaign.
	if (((1 << object->type) & k_object_unit_mask) && g_current_game->game_mode == _game_mode_campaign_level &&
		g_campaign_modifiers_active[_campaign_modifier_shields_by_melee] && object->player_index != NONE)
		object->shield_stun_ticks = k_melee_recharge_stun_ticks;
	if (info)
	{
		s_character_vitality_settings *settings = NULL;

		// Count down each region's delayed stage and run it when the ticks are used up. Skip it if the
		// affected part has already reached or passed this damage state.
		if (info->region_count > 0)
		{
			long state_count = object->region_states_size / sizeof(s_object_region_state);
			s_object_region_state *state = (s_object_region_state *)((byte *)object + object->region_states_offset);

			for (long i = 0; i < state_count; i++, state++)
			{
				word pending = state->pending;

				if ((word)(pending >> k_pending_ticks_shift) > 0)
				{
					pending = (word)((((pending >> k_pending_ticks_shift) - 1) << k_pending_ticks_shift) | (pending & k_pending_stage_mask));
					keep_awake = true;
					state->pending = pending;
					if (!(pending & k_pending_ticks_mask))
					{
						s_damage_object *current = DAMAGE_OBJECT(object_index);
						s_damage_owner owner;

						owner.object_index = current->owner_object_index;
						owner.player_index = current->owner_player_index;
						owner.team = current->owner_team;

						if (damage_stage_can_advance_state(i, pending & k_pending_stage_mask, info, object_index))
						{
							s_damage_object_result accumulator;

							memset(&accumulator, 0, sizeof(accumulator));
							damage_destroy_region_stage(pending & k_pending_stage_mask, info, object_index, &owner, i,
								&accumulator);
							if (accumulator.constraints_to_break || accumulator.constraints_to_loosen)
								damage_apply_constraint_changes(object_index, accumulator.constraints_to_break,
									accumulator.constraints_to_loosen);
							if (accumulator.flags & k_damage_result_delete_object)
								damage_destroy_object(object_index);
						}
					}
				}
			}
		}

		if (((1 << object->type) & k_object_unit_mask) && object->actor_index != NONE)
			settings = (s_character_vitality_settings *)character_vitality_settings_get(
				((s_actor_view *)g_actors->data)[object->actor_index & k_record_pool_index_mask].character_index);

		// Resolve deferred deaths. Distributed clients discard pending kill requests.
		if (TEST_FIELD_BIT(object->damage_flags.last_rider_died))
		{
			s_damage_owner owner;

			object_get_damage_owner(object_index, &owner);
			object_mark_body_depleted(object_index, &owner, true, false);
			word_flags_set(&object->damage_flags_word, _damage_object_flag_last_rider_died_bit, false);
		}
		if (TEST_FIELD_BIT(object->damage_flags.kill_requested) || TEST_FIELD_BIT(object->damage_flags.reactionless_kill_requested) ||
			TEST_FIELD_BIT(object->damage_flags.unscored_kill_requested))
		{
			if (g_current_game->simulation_mode != _simulation_distributed_client)
			{
				damage_apply_default_kill(object_index, NULL, TEST_FIELD_BIT(object->damage_flags.reactionless_kill_requested),
					TEST_FIELD_BIT(object->damage_flags.unscored_kill_requested), false);
			}
			word_flags_set(&object->damage_flags_word, _damage_object_flag_kill_requested_bit, false);
			word_flags_set(&object->damage_flags_word, _damage_object_flag_reactionless_kill_requested_bit, false);
			word_flags_set(&object->damage_flags_word, _damage_object_flag_unscored_kill_requested_bit, false);
		}

		// The multiplayer rules set the shield limit for each player.
		long game_mode = g_current_game->game_mode;
		real maximum_shield = 1.0f;

		if (game_mode == _game_mode_multiplayer && ((1 << object->type) & k_object_unit_mask) && object->player_index != NONE)
			maximum_shield = game_engine_get_maximum_shield(object->player_index, k_player_shield_limit_selector);

		if (!TEST_FIELD_BIT(object->damage_flags.body_depleted) && object->maximum_shield_vitality > 0.0f)
		{
			// Overcharge adds one shield per second up to three. Multiplayer then drains excess at two per 90 seconds.
			if (TEST_FIELD_BIT(object->damage_flags.shield_is_overcharging))
			{
				object->shield_vitality += k_overcharge_gain / (g_game_time_globals->ticks_per_second * k_overcharge_seconds);
				if (object->shield_vitality >= k_overcharged_shield)
				{
					object->shield_vitality = k_overcharged_shield;
					word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_is_overcharging_bit, false);
					word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_recharging_bit, false);
				}
				else
				{
					word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_recharging_bit, true);
					keep_awake = true;
				}
			}
			else if (object->shield_vitality > maximum_shield && game_mode == _game_mode_multiplayer)
			{
				long player_index = unit_get_player_index(object_index);
				real drain = k_overcharge_gain / (g_game_time_globals->ticks_per_second * k_overcharge_drain_seconds);
				real excess;

				// The drain compares against one full shield even if the player's limit is lower.
				excess = object->shield_vitality - 1.0f;
				word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_recharging_bit, false);
				if (drain > excess)
				{
					object->shield_vitality = maximum_shield;
					if (player_index != NONE)
						new_hud_lower_shown_shield(player_index, excess);
				}
				else
				{
					object->shield_vitality -= drain;
					if (player_index != NONE)
						new_hud_lower_shown_shield(player_index, drain);
				}
				simulation_object_mark_changed(object_index, k_object_shield_vitality_flag);
				keep_awake = true;
			}
			else if (maximum_shield > object->shield_vitality)
			{
				// Ordinary recharge waits out stun and clears depletion when it starts.
				short stun_ticks = object->shield_stun_ticks;

				if (stun_ticks == 0)
				{
					real rate = settings ? settings->shield_recharge_rate : info->shield_recharge_rate;
					real recharge = g_game_time_globals->seconds_per_tick * rate;

					if ((1 << object->type) & k_object_unit_mask)
					{
						word team = object->team;

						recharge = game_get_allegiance_modifier(_allegiance_recharge, team) * recharge;
					}
					// Start the effect when recharge begins, even if the recharge rate is zero.
					if (TEST_FIELD_BIT(object->damage_flags.shield_depleted))
					{
						word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_depleted_bit, false);
						object_set_region_state_flag(object_index, NONE, _region_shield_depleted_bit, 0);
					}
					if (!TEST_FIELD_BIT(object->damage_flags.shield_recharging))
					{
						s_damage_owner owner;

						object_get_damage_owner(object_index, &owner);
						effect_start_at_object_position(object_index, (s_effect_owner const *)&owner, 0.0f,
							info->shield_recharge_effect, 0.0f,
							NULL, NULL);
					}
					word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_recharging_bit, true);
					object->shield_vitality += recharge;
					bool exceeded_recharge_limit = object->shield_vitality > maximum_shield;

					if (exceeded_recharge_limit)
					{
						object->shield_vitality = maximum_shield;
						word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_recharging_bit, false);
						word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_damaged_bit, false);
					}
					else
					{
						keep_awake = true;
					}
				}
				else
				{
					// Distributed clients wait for the host to end shield stun.
					if (!game_is_distributed_client() && stun_ticks != k_permanent_shield_stun)
					{
						object->shield_stun_ticks = stun_ticks - 1;
						keep_awake = true;
					}
					word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_recharging_bit, false);
				}
				simulation_object_mark_changed(object_index, k_object_shield_vitality_flag);
			}
			else
			{
				word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_recharging_bit, false);
			}
		}

		// Restore body vitality only up to the limit set by the actor or model.
		if (object->maximum_body_vitality > 0.0f && !TEST_FIELD_BIT(object->damage_flags.body_depleted))
		{
			real maximum_body;
			real rate;

			if (settings)
			{
				maximum_body = settings->body_recharge_limit;
				rate = settings->body_recharge_rate;
			}
			else
			{
				rate = info->body_recharge_rate;
				maximum_body = info->body_recharge_limit;
			}
			if (maximum_body > object->body_vitality && rate > 0.0f)
			{
				short stun_ticks = object->body_stun_ticks;

				if (stun_ticks == 0)
				{
					real recharge = g_game_time_globals->seconds_per_tick * rate;

					if ((1 << object->type) & k_object_unit_mask)
					{
						word team = object->team;

						recharge = game_get_allegiance_modifier(_allegiance_recharge, team) * recharge;
					}
					word_flags_set(&object->damage_flags_word, _damage_object_flag_body_recharging_bit, true);
					object->body_vitality += recharge;
					if (object->body_vitality > maximum_body)
					{
						object->body_vitality = maximum_body;
						word_flags_set(&object->damage_flags_word, _damage_object_flag_body_recharging_bit, false);
					}
					else
					{
						keep_awake = true;
					}
				}
				else if (stun_ticks != 0 && !game_is_distributed_client())
				{
					object->body_stun_ticks = stun_ticks - 1;
					keep_awake = true;
				}
				simulation_object_mark_changed(object_index, k_object_body_vitality_flag);
			}
		}

		// Fade partial region damage after the delay for each region.
		if (object->maximum_body_vitality > 0.0f && !TEST_FIELD_BIT(object->damage_flags.body_depleted))
		{
			long state_count = object->region_states_size / sizeof(s_object_region_state);
			s_object_region_state *states = (s_object_region_state *)((byte *)object + object->region_states_offset);

			for (long i = 0; i < state_count; i++)
			{
				if (states[i].damage_level > 0)
				{
					if (states[i].damage_level_ticks == 0 && info->region_count > i)
					{
						s_damage_info_region *region = &info->regions[i];

						if (region->damage_level_decay_rate > 0.0f)
						{
							real decay = g_game_time_globals->seconds_per_tick * region->damage_level_decay_rate *
								k_damage_level_scale;
							long amount;

							__asm
							{
								fld decay
								fistp amount
							}
							if ((long)states[i].damage_level > amount)
							{
								states[i].damage_level -= (byte)amount;
							}
							else
							{
								states[i].damage_level = 0;
								continue;
							}
							keep_awake = true;
						}
					}
					else
					{
						states[i].damage_level_ticks--;
						keep_awake = true;
					}
				}
			}
		}

		// Damage timers keep the object awake through their last tick. Scripted shield fades keep it awake until the
		// override clears.
		bool body_depleted = TEST_FIELD_BIT(object->damage_flags.body_depleted);

		// The signed reads let both decay timers use NONE for stopped.
		keep_awake |= damage_decay_recent_amounts(body_depleted, &object->recent_body_damage, &object->lingering_body_damage,
			(char *)&object->body_damage_ticks, settings);
		if (TEST_FIELD_BIT(object->damage_flags.overrides_shield_damage_decay))
		{
			// During a scripted fade, lingering_shield_damage holds the change per tick set by object_recent_shield_damage_fade_start.
			if ((char)object->shield_damage_ticks > 0)
			{
				object->shield_damage_ticks--;
				object->recent_shield_damage = object->lingering_shield_damage + object->recent_shield_damage;
			}
			keep_awake = true;
		}
		else
		{
			bool shield_depleted = TEST_FIELD_BIT(object->damage_flags.shield_depleted);

			keep_awake |= damage_decay_recent_amounts(shield_depleted, &object->recent_shield_damage,
				&object->lingering_shield_damage, (char *)&object->shield_damage_ticks, settings);
		}
	}
	return keep_awake;
}

enum
{
	k_no_physics_node_rank = 0x7fffffff,
	k_no_constraint_node = 0xffff
};

// The two node indices precede the joint frames. This walk reads them as unsigned words.
struct s_damage_joint
{
	byte unknown00[4];
	word node_a;
	word node_b;
};
CHECK_OFFSET(s_damage_joint, node_a, 4);
CHECK_OFFSET(s_damage_joint, node_b, 6);

long model_get_region_at(long model_index, long index);

// Returns the number of bodies on a node. NONE selects bodies without a listed node.
PRIVATE inline long damage_node_body_count(s_physics_node_body_lists *lists, long list_index)
{
	return list_index == NONE ? lists->unlisted.count : lists->lists[list_index].count;
}

// Returns the signed body index, with 0xff read as NONE.
PRIVATE inline long damage_node_body_index(s_physics_node_body_lists *lists, long list_index, long entry_index)
{
	return list_index == NONE ? (char)lists->unlisted.body_indices[entry_index] : (char)lists->lists[list_index].body_indices[entry_index];
}

/* Returns the region of a model for the number of a region in the physics model, as
   model_get_region_at does. Written out here to match the original's code. */
PRIVATE inline long damage_find_model_region(long model_index, short physics_region)
{
	s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;
	long result = NONE;

	for (long i = 0; i < model->region_count; i++)
	{
		if ((short)model->region_mappings[i].physics_index == physics_region)
		{
			result = i;
			break;
		}
	}
	return result;
}

/* Returns a mask of the starting region and all regions linked by unbroken joints, even loose ones.
   Both ends must map through node bodies to model regions. */
// @retail 0xdb810
dword damage_get_connected_regions(long object_index, long region_index)
{
	s_object_definition *object_definition =
		(s_object_definition *)g_tag_instances[DAMAGE_OBJECT(object_index)->tag_index & k_tag_index_mask].bytes;
	dword region_mask = 1 << region_index;
	long model_index = object_definition->model_tag_index;

	if (model_index != NONE)
	{
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;

		if (model->physics_model_index != NONE)
		{
			s_physics_node_body_lists lists;
			s_physics_model_tag *physics;
			bool changed;

			// Group the physics bodies by node, including bodies in inactive permutations.
			physics_model_build_node_body_lists(&lists, object_index, true);
			physics = (s_physics_model_tag *)g_tag_instances[model->physics_model_index & k_tag_index_mask].bytes;
			// The original sets the starting bit again even though it is already in the mask.
			region_mask |= 1 << region_index;

			// Repeat the walk because a later joint can make an earlier one reachable.
			do
			{
				s_physics_constraint_iterator iterator;

				changed = false;
				iterator.physics = g_tag_instances[model->physics_model_index & k_tag_index_mask].bytes;
				physics_model_constraint_iterator_begin(&iterator);
				for (;;)
				{
					long element_size;
					byte *constraint = physics_model_constraint_iterator_get_element(&iterator, &element_size);

					if (!constraint)
						break;
					if (!damage_constraint_is_broken(object_index, iterator.joint_key.type, iterator.joint_key.index))
					{
						word node_a = ((s_damage_joint *)constraint)->node_a;
						if (node_a != k_no_constraint_node)
						{
							word node_b = ((s_damage_joint *)constraint)->node_b;

							if ((short)node_b != NONE)
							{
								// A node can contain several bodies with different model regions.
								for (long i = 0; i < damage_node_body_count(&lists, (short)node_a); i++)
								{
									for (long j = 0; j < damage_node_body_count(&lists, (short)node_b); j++)
									{
										long body_index_a = damage_node_body_index(&lists, (short)node_a, i);
										long body_index_b = damage_node_body_index(&lists, (short)node_b, j);

										if (body_index_a != NONE && body_index_b != NONE)
										{
											s_physics_rigid_body *rigid_bodies = physics->rigid_bodies;
											s_physics_rigid_body *body_a =
												TABLE_ENTRY(s_physics_rigid_body, rigid_bodies, body_index_a);
											s_physics_rigid_body *body_b =
												TABLE_ENTRY(s_physics_rigid_body, rigid_bodies, body_index_b);
											long region_a = damage_find_model_region(object_definition->model_tag_index,
												body_a->region);
											long region_b = damage_find_model_region(object_definition->model_tag_index,
												body_b->region);

											if (region_a != NONE && region_b != NONE)
											{
												dword bit_b = 1 << region_b;
												dword bit_a = 1 << region_a;

												// Extend the connected set when exactly one endpoint is already in it.
												if (((region_mask & bit_a) != 0) ^ ((region_mask & bit_b) != 0))
												{
													region_mask |= bit_a | bit_b;
													changed = true;
												}
											}
										}
									}
								}
							}
						}
					}
					physics_model_constraint_iterator_advance(&iterator);
				}
			} while (changed);
		}
	}
	return region_mask;
}

// The part of s_physlib_component_rigid_body that starts at model_body_indices. The loop below steps from that field
// of one component body to that of the next, to match the original's code.
struct s_damage_model_body_list
{
	char *model_body_indices;
	long model_body_count;
};
CHECK_OFFSET(s_physlib_component_rigid_body, model_body_indices, 0x48);
CHECK_OFFSET(s_physlib_component_rigid_body, model_body_count, 0x4c);
CHECK_OFFSET(s_damage_model_body_list, model_body_count, 4);

/* Returns the model region that stays with the object when joints break.
   The first model body with the lowest node index wins. A body without a node takes precedence.
   Returns NONE if the winning body's region has no mapping, or k_no_physics_node_rank if no model body is visited. */
// @retail 0xdbb40
long damage_find_physics_root_region(long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	long result = k_no_physics_node_rank;
	long lowest_node_index = k_no_physics_node_rank;
	/* Written this way to match the original's code. */
	byte *tag_bytes = g_tag_instances[object->tag_index & k_tag_index_mask].bytes;
	byte *const &object_tag = tag_bytes;
	long model_index = ((s_object_definition *)object_tag)->model_tag_index;

	if (model_index != NONE && object->physlib_component_index != NONE)
	{
		long physics_index =
			((s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes)->physics_model_index;

		if (physics_index != NONE)
		{
			s_physics_model_tag *physics =
				(s_physics_model_tag *)g_tag_instances[physics_index & k_tag_index_mask].bytes;
			s_physlib_component *component = (s_physlib_component *)(g_physlib_components->data +
				(object->physlib_component_index & k_record_pool_index_mask) * (long)sizeof(s_physlib_component));
			long rigid_body_count = component->rigid_bodies.size;

			// Each component body can represent several bodies from the physics model.
			if (rigid_body_count > 0)
			{
				byte *model_body_list = (byte *)&component->rigid_bodies.data->model_body_indices;

				for (long i = rigid_body_count; i > 0; i--, model_body_list += (long)sizeof(s_physlib_component_rigid_body))
				{
					long body_count = ((s_damage_model_body_list *)model_body_list)->model_body_count;
					long j = 0;

					if (body_count > 0)
					{
						s_physics_rigid_body *rigid_bodies = physics->rigid_bodies;
						char *body_indices = ((s_damage_model_body_list *)model_body_list)->model_body_indices;

						do
						{
							s_physics_rigid_body *body =
								TABLE_ENTRY(s_physics_rigid_body, rigid_bodies, body_indices[j]);
							long node_index = body->node_index;

							if (node_index < lowest_node_index)
							{
								lowest_node_index = node_index;
								result = model_get_region_at(model_index, body->region);
							}
						} while (++j < body_count);
					}
				}
			}
		}
	}
	return result;
}

void object_placement_set_defaults(void *placement, long tag_index, long creator_index, s_effect_owner const *owner);
point3f *object_get_world_position(long object_index, point3f *result);
long __stdcall object_new_from_placement(void *creation);
void __stdcall physlib_object_rebuild_component(long object_index, dword flags);
extern s_record_pool *g_physlib_components;

/* View of s_object_placement_data for a detached piece. The constraint masks are unsigned here
   and the cluster and BSP are copied together. */
struct s_damage_object_creation
{
	byte unknown00[0x1c];
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear_velocity;
	vector3f angular_velocity;
	byte unknown58[0xac - 0x58];
	dword hidden_region_mask;
	word broken_constraint_mask;
	word loosened_constraint_mask;
	byte unknownb4[4];
	bool has_location;
	byte unknownb9[3];
	long leaf_index;
	long cluster_and_bsp_indices;
};
CHECK_SIZE(s_damage_object_creation, 0xc4);
CHECK_OFFSET(s_damage_object_creation, hidden_region_mask, 0xac);
CHECK_OFFSET(s_damage_object_creation, broken_constraint_mask, 0xb0);
CHECK_OFFSET(s_damage_object_creation, loosened_constraint_mask, 0xb2);
CHECK_OFFSET(s_damage_object_creation, has_location, 0xb8);

/* Breaks and loosens joints of an object. Breaking joints releases parts that lose their connection to the root.
   Each detached group of regions vanishes from the object and, with a crate tag, can become a moving object of its
   own. The masks have one bit per joint. They are recorded even without a physics component to rebuild.
   The volatile read matches the original. */
// @retail 0xdbc80
void __stdcall damage_apply_constraint_changes(long object_index, short break_mask, short loosen_mask)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_object_definition *object_definition =
		(s_object_definition *)g_tag_instances[object->tag_index & k_tag_index_mask].bytes;
	s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);

	// Update both masks before testing which regions still connect to the root.
	if (info)
	{
		long joint_count = info->joint_count;

		for (long i = 0; i < joint_count; i++)
		{
			if ((1 << i) & (word)break_mask)
				object->broken_constraint_mask |= 1 << i;
			if ((1 << i) & *(word const volatile *)&loosen_mask)
				object->loosened_constraint_mask |= 1 << i;
		}
	}

	dword attached_regions = damage_get_connected_regions(object_index, damage_find_physics_root_region(object_index));

	if (object_definition->model_tag_index != NONE && object->physlib_component_index != NONE)
	{
		s_physlib_component *component = (s_physlib_component *)(g_physlib_components->data +
			(object->physlib_component_index & k_record_pool_index_mask) * (long)sizeof(s_physlib_component));
		s_physlib_body_states states;

		// Save poses and velocities so detached pieces and the rebuilt object can restore bodies by their first model
		// body index.
		physlib_component_body_states_get(component, &states);
		if (break_mask)
		{
			char *current_permutations;
			long region_count;
			long region_choices;
			long i;
			long detached_regions = 0;

			// The lookup supplies bytes. Here a hidden permutation reads as the signed value NONE.
			object_get_region_arrays(object_index, &region_count, (byte **)&current_permutations, NULL, &region_choices);

			// Hide detached regions and clear their effect indices without stopping the effects.
			for (i = 0; i < region_count; i++)
			{
				if (current_permutations[i] != NONE)
				{
					if (!(attached_regions & (1 << i)))
					{
						s_damage_region_choice *region = &((s_damage_region_choice *)region_choices)[i];

						current_permutations[i] = NONE;
						region->variant_permutation_index = NONE;
						region->damage_state = k_default_region_damage_state;
						region->state_flags = k_region_state_flags_clear;
						region->effect_index = NONE;
						detached_regions |= 1 << i;
					}
				}
			}

			// Try to make one crate per group connected by unbroken joints.
			if (detached_regions > 0 && object_definition->crate_object.tag_index != NONE)
			{
				while (detached_regions != 0)
				{
					long first_region = NONE;
					s_damage_object_creation creation;

					for (i = 0; i < region_count; i++)
					{
						if (detached_regions & (1 << i))
						{
							first_region = i;
							break;
						}
					}

					dword piece_regions = damage_get_connected_regions(object_index, first_region);

					detached_regions &= ~piece_regions;

					// Give the piece the object's position and root's velocities. Hide regions outside the group.
					object_placement_set_defaults(&creation, object_definition->crate_object.tag_index, object_index, 0);
					// The common object record supplies the location and axes omitted by the damage view.
					creation.leaf_index = ((s_object_common_datum *)object)->leaf_index;
					creation.cluster_and_bsp_indices = ((s_object_common_datum *)object)->cluster_and_bsp;
					creation.has_location = true;
					object_get_world_position(object_index, &creation.position);
					creation.up = ((s_object_common_datum *)object)->up;
					creation.forward = ((s_object_common_datum *)object)->forward;
					object_root_read_velocities(object_index, &creation.linear_velocity, &creation.angular_velocity);
					creation.hidden_region_mask = ~piece_regions;
					creation.broken_constraint_mask = object->broken_constraint_mask;
					creation.loosened_constraint_mask = object->loosened_constraint_mask;

					long piece_index = object_new_from_placement(&creation);

					if (piece_index != NONE)
					{
						s_damage_object *piece = DAMAGE_OBJECT(piece_index);

						if (piece->physlib_component_index != NONE)
						{
							physlib_component_body_states_set(
								(s_physlib_component *)(g_physlib_components->data + (piece->physlib_component_index & k_record_pool_index_mask) *
									(long)sizeof(s_physlib_component)), &states);
						}
					}
				}
			}
		}

		// Rebuild the original object's physics and restore matching bodies.
		physlib_object_rebuild_component(object_index, 0);
		physlib_component_body_states_set(component, &states);
	}
}
