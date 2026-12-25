// @flags /O2 /Ob1 /arch:SSE /Gr
/* A hit can pass through several carriers before reaching its target. A blast instead
   tests each nearby object for distance, direction and cover. Both paths build a report
   for each object that took the hit. */

#include "collision_flags.h"
#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "base_definitions.h"
#include "model_tag.h"
#include "damage_report.h"
#include "damage.h"
#include "character_tag_accessors.h"
#include "creature_datum.h"
#include "player_datum.h"
#include "unit_record.h"
#include "player_queries.h"
#include "bit_vector.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include "effects.h"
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
#include "game_loop.h"
#include "physics_model_body_assembly.h"
#include "physics_constraint_iterator.h"
#include "object_surface_lighting.h"
#include "object_script_values.h"
#include "bitstream_vectors.h"
#include "string_handles.h"

#define DAMAGE_OBJECT(index) ((s_damage_object *)OBJECT_DATUM_AT(index))

// Masks used by simulation_object_state_take_over.
enum
{
	k_death_changed = 1,
	k_body_changed = 0x40,
	k_shield_changed = 0x80,
	k_regions_changed = 0x100,
	k_constraints_changed = 0x200
};

enum
{
	_object_hidden_bit = 0,
	k_object_hidden_flag = 1 << _object_hidden_bit,
	_object_permutation_child_bit = 26,
	k_object_pending_deletion_flag = 0x10,
	_region_shield_depleted_bit = 2,
	_seat_reveal_occupant_bit = 19,
	k_reveal_occupant_damage_state = 3,
	_unit_ignore_reaction_bit = 19,
	_unit_require_team_one_damage_bit = 31,
	_unit_reaction_none = 0,
	_damage_melee_3 = 3,
	_damage_melee_14 = 0x14,
	k_player_shield_limit = 2,
	k_permanent_shield_stun = 0x7fff,
	k_damage_timer_limit = 0x7f,
	k_melee_recharge_stun_ticks = 10,
	k_maximum_game_teams = 16,
	k_campaign_reference_team = 1,
	_campaign_modifier_melee_recharge = 8,
	_campaign_modifier_stronger_impulses = 10,
	_campaign_enemy_damage = 0,
	_campaign_creature_survival = 8,
	_allegiance_body_capacity = 1,
	_allegiance_shield_capacity = 2,
	_allegiance_recharge = 3
};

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
#define k_large_item_hit_threshold 0.5f
#define k_campaign_impulse_multiplier 3.0f
#define k_blast_impulse_lift 0.15f
#define k_extra_throw_lift 0.3f
#define k_heavy_object_impulse_threshold 0.3f
#define k_creature_survival_scale 0.5f
#define k_damage_level_scale 255.0f

enum
{
	k_pending_stage_mask = 7,
	k_pending_ticks_shift = 3,
	k_pending_ticks_mask = 0xfff8,
	k_full_damage_level = 255,
	_damage_delay_effect_only = 1
};

enum
{
	_restrict_melee_bit = 0,
	_block_firing_bit = 1,
	_combat_restriction_2_bit = 2,
	_drop_both_weapons_bit = 3,
	_vehicle_damage_0_bit = 0,
	_vehicle_damage_1_bit = 1,
	_vehicle_damage_2_bit = 2,
	_vehicle_damage_3_bit = 3,
	_vehicle_reduce_acceleration_bit = 4,
	_vehicle_halve_acceleration_bit = 5
};

enum
{
	_constraint_action_none,
	_constraint_break_one,
	_constraint_break_group,
	_constraint_loosen_one,
	_constraint_loosen_group
};

enum
{
	_blast_ray_side,
	_blast_ray_opposite_side,
	_blast_ray_up,
	_blast_ray_down,
	k_blast_ray_count
};

// Only the armor pair of each global material enters the damage table.
struct s_damage_material
{
	byte unknown00[0x10];
	long armor;
	long armor_b;
};
CHECK_SIZE(s_damage_material, 0x18);
CHECK_OFFSET(s_damage_material, armor, 0x10);
CHECK_OFFSET(s_damage_material, armor_b, 0x14);

// The last array returned by object_get_region_arrays records the displayed choices.
struct s_damage_region_choice
{
	char permutation_index;
	char damage_state;
	char state_flags;
	byte unknown03;
	long effect_index;
};
CHECK_SIZE(s_damage_region_choice, 8);
CHECK_OFFSET(s_damage_region_choice, effect_index, 4);

struct s_damage_vehicle
{
	byte unknown00[0x352];
	word damage_flags;
};
CHECK_OFFSET(s_damage_vehicle, damage_flags, 0x352);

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

/* object_advance_timers clears all three kill requests and applies them outside client mode.
   shield_is_overcharging marks a shield charging to triple strength. defers_vehicle_death delays death
   while riders remain. last_rider_died triggers it on a later tick. In damage_apply_to_body, cannot_die
   keeps body vitality at or above 0.0001. */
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
	_damage_object_flag_shield_recharging_bit = 9,
	_damage_object_flag_unscored_kill_requested_bit = 10,
	_damage_object_flag_last_rider_died_bit = 13
};

/* Only units have the fields from actor_index onward. Body and shield vitality are fractions of their
   maxima. An overcharged shield can reach 3. Recent and lingering damage normally peak at 1 and fade.
   Stun delays recharge. A shield stun of 0x7fff never counts down. Destruction stages can set bits 0 to 3
   of ai_combat_flags. */
struct s_damage_object
{
	long tag_index;
	union
	{
		byte flags[4];
		struct
		{
			dword unknown0 : 26;
			dword permutation_child : 1;
			dword : 5;
		} object_flags;
	};
	byte unknown08[4];
	long next_object_index;
	long first_child_object_index;
	long parent_object_index;
	byte unknown18;
	byte ai_combat_flags;
	byte unknown1a[0x30 - 0x1a];
	point3f bounds_center;
	real bounds_radius;
	byte unknown40[0xaa - 0x40];
	byte type;
	byte unknownab[0xb4 - 0xab];
	long havok_component_index;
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
	short region_states_offset;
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

/* A blast searches around position and measures distance from origin. The scale interpolates from the
   minimum at 0 to the rolled amount at 1. damage_multiplier scales that result. feedback_scale controls
   screen effects. in_unknown_radius allows the hit through the shield inside shield_bypass_radius.
   remaining_vitality records the shield or body fraction left after a hit. */
struct s_damage_event
{
	long definition_index;
	union
	{
		byte flag_bytes[4];
		dword flags;
	};
	s_damage_owner owner;
	long owner_object_index;
	long ignored_object_index;
	long leaf_index;
	short cluster_index;
	short bsp_index;
	point3f position;
	point3f origin;
	vector3f direction;
	vector3f node_direction;
	real scale;
	real feedback_scale;
	real damage_multiplier;
	real distance;
	real distance_scale;
	bool in_unknown_radius;
	byte unknown69[3];
	vector3f cone_direction;
	real remaining_vitality;
	c_surface_material_index material_index; /* This type starts at NONE to match the original. */
	short shot_identifier;
	void const *material_response;
#if GAME_BUILD
	/* The PC version uses a byte so copies preserve all eight bits of the category and its flags. */
	byte attack_category;
#else
	bool attack_category;
#endif
	byte unknown85[3];
};
CHECK_SIZE(s_damage_event, 0x88);
CHECK_OFFSET(s_damage_event, ignored_object_index, 0x18);
CHECK_OFFSET(s_damage_event, leaf_index, 0x1c);
CHECK_OFFSET(s_damage_event, material_index, 0x7c);
CHECK_OFFSET(s_damage_event, shot_identifier, 0x7e);
CHECK_OFFSET(s_damage_event, material_response, 0x80);
CHECK_OFFSET(s_damage_event, attack_category, 0x84);

extern short g_surface_material_none;

extern s_damage_owner const g_damage_empty_owner = { NONE, NONE, NONE };
s_damage_owner const *g_damage_owner_none = &g_damage_empty_owner;

struct s_damage_info;

enum
{
	_damage_result_body_depleted_bit = 0,
	k_damage_result_body_depleted = 1 << _damage_result_body_depleted_bit,
	_damage_result_delete_object_bit = 2,
	k_damage_result_delete_object = 1 << _damage_result_delete_object_bit,
	_damage_result_shield_depleted_bit = 3,
	k_damage_result_shield_depleted = 1 << _damage_result_shield_depleted_bit,
	k_damage_result_nonhostile = 0x10,
	k_damage_result_campaign_enemy = 0x20,
	k_damage_result_killed_outright = 0x40,
	k_damage_result_lethal_region = 0x80,
	k_damage_result_force_reaction = 0x100,
	k_damage_result_direct_target = 0x200,
	_damage_result_stage_selected_bit = 10,
	k_damage_result_stage_selected = 1 << _damage_result_stage_selected_bit
};

/* Each carrier starts with the damage left by its parent. Body and shield damage are
   fractions of their respective capacities. Constraint changes wait until both are done. */
struct s_damage_region_accumulator
{
	s_model_material *region_entry;
	s_damage_info *vitality_settings;
	short reaction_animation_index;
	byte unknown0a[2];
	long hit_region_index;
	long hit_node_index;
	long impact_normal;
	real base_damage;
	real damage;
	real shield_damage;
	real unknown24;
	real body_damage;
	short constraints_to_break;
	short constraints_to_loosen;
	dword flags;
};

struct s_damage_effect_tag
{
	byte unknown00[0x10];
	s_damage_effect_definition definition;
};
CHECK_SIZE(s_damage_region_accumulator, 0x34);
CHECK_OFFSET(s_damage_region_accumulator, damage, 0x1c);
CHECK_OFFSET(s_damage_effect_tag, definition, 0x10);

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
	k_damage_stage_spare_campaign_riders = 0x10000,
	k_damage_stage_detonate = 0x20000,
	k_damage_stage_deplete_variant_children = 0x80000,
	_damage_stage_unattached_effect_bit = 20,
	k_damage_stage_unattached_effect = 1 << _damage_stage_unattached_effect_bit,
	k_damage_stage_at_most_threshold = 0x200000,
	k_damage_stage_select = 0x400000,
	k_damage_stage_requires_selection = 0x800000,
	k_damage_stage_excludes_selection = 0x1000000
};

/* One stage in the destruction of a region (0x50 bytes). It comes when the damage has brought the region from
   1 down to vitality_threshold. It puts the model region affected_part_index into damage_state. With a delay,
   in seconds, effect_index plays first and the stage follows after it. */
struct s_damage_info_permutation
{
	short unknown00;
	word constraint_action;
	dword flags;
	real vitality_threshold;
	byte unknown0c[4];
	long destruction_effect_index;
	byte unknown14[4];
	long area_damage_index;
	byte unknown1c[4];
	short damage_state;
	short affected_part_index;
	long effect_marker_name;
	long damage_marker_name;
	real delay;
	byte unknown30[4];
	long effect_index;
	long delay_effect_marker;
	long constraint_name;
	long seat_name;
	real skip_chance;
	long child_permutation_name;
	real body_threshold;
};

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

/* Vitality is a fraction of the body's maximum. The damage level starts to fall
   after damage_level_delay seconds. */
struct s_damage_info_region
{
	long name;
	dword flags;
	real vitality;
	long permutation_count;
	s_damage_info_permutation *permutations;
	byte unknown14[0x24 - 0x14];
	real damage_level_delay;
	byte unknown28[4];
	real damage_level_decay_rate;
	byte unknown30[4];
	short restored_part_index;
	byte unknown36[2];
};

/* The state of one damage region of an object (8 bytes, from region_states_offset on). damage_level goes from
   0 to 255 on the way to the next stage. pending holds a delayed stage and the ticks until it comes. */
struct s_object_region_state
{
	word destroyed_permutations;
	byte damage_level;
	byte unknown03;
	union
	{
		word pending;
		struct
		{
			word pending_permutation : 3;
			word pending_ticks : 13;
		};
	};
	short damage_level_ticks;
};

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

// Model damage settings govern the object and which hits it takes for its children.
struct s_damage_info
{
	union
	{
		dword flags;
		byte flags_low;
	};
	byte unknown04[4];
	short default_region_index;
	byte unknown0a[7];
	byte damage_source;
	byte unknown12[0x28 - 0x12];
	real maximum_body_vitality;
	real body_stun_damage_threshold;
	real body_stun_time;
	byte unknown34[4];
	real body_recharge_limit;
	byte unknown3c[0x8c - 0x3c];
	real maximum_shield_vitality;
	byte unknown90[4];
	real shield_stun_damage_threshold;
	real shield_stun_time;
	byte unknown9c[4];
	real shield_damaged_threshold;
	byte unknowna4[4];
	long shield_damaged_effect;
	byte unknownac[4];
	long shield_depleted_effect;
	byte unknownb4[4];
	long shield_recharge_effect;
	long region_count;
	s_damage_info_region *regions;
	long node_count;
	byte *nodes;
	c_surface_material_index shield_material;
	short default_material_index;
	real shield_recharge_rate;
	real body_recharge_rate;
	long seat_count;
	s_damage_seat *seats;
	long joint_count;
	s_damage_constraint *constraints;
};
CHECK_SIZE(s_damage_info_region, 0x38);
CHECK_OFFSET(s_damage_info_region, damage_level_decay_rate, 0x2c);
CHECK_OFFSET(s_damage_info_permutation, constraint_name, 0x3c);
CHECK_SIZE(s_damage_info, 0xe8);
CHECK_OFFSET(s_damage_info, maximum_body_vitality, 0x28);
CHECK_OFFSET(s_damage_info, body_recharge_limit, 0x38);
CHECK_OFFSET(s_damage_info, maximum_shield_vitality, 0x8c);
CHECK_OFFSET(s_damage_info, shield_depleted_effect, 0xb0);
CHECK_OFFSET(s_damage_info, shield_recharge_effect, 0xb8);
CHECK_OFFSET(s_damage_info, nodes, 0xc8);
CHECK_OFFSET(s_damage_info, shield_recharge_rate, 0xd0);
CHECK_OFFSET(s_damage_info, body_recharge_rate, 0xd4);
CHECK_OFFSET(s_damage_info, seat_count, 0xd8);
CHECK_OFFSET(s_damage_info, seats, 0xdc);
CHECK_OFFSET(s_damage_info, joint_count, 0xe0);
CHECK_OFFSET(s_damage_info, constraints, 0xe4);
CHECK_SIZE(s_damage_info_permutation, 0x50);
CHECK_SIZE(s_object_region_state, 8);

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
bool game_is_team_hostile(short team_a, short team_b);

/* damage_can_instant_kill_creature checks bit 1 of the tag flags for creatures. */
struct s_damage_object_definition
{
	byte unknown00[0xbc];
	struct
	{
		dword unknown0 : 1;
		dword can_be_instant_killed : 1;
	} flags;
};

#ifndef MAX
#define MAX(a,b) ((a)>(b)?(a):(b))
#endif
#ifndef MIN
#define MIN(a,b) ((a)>(b)?(b):(a))
#endif
#ifndef CEILING
#define CEILING(n,ceiling) ((n)>(ceiling)?(ceiling):(n))
#endif
#ifndef FLOOR
#define FLOOR(n,floor) ((n)<(floor)?(floor):(n))
#endif
#ifndef PIN
#define PIN(n,floor,ceiling) ((n)<(floor) ? (floor) : CEILING((n),(ceiling)))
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
/* This declaration order keeps havok_evict_object, havok_memory_relieve_pressure and
   havok_enforce_entity_limit consistent with the original's code. */
void __stdcall damage_apply_constraint_changes(long object_index, short break_mask, short loosen_mask);
void damage_apply_default_kill(long object_index, s_damage_owner const *owner, bool suppress_reaction, bool unscored,
	bool kill_option_11);
void __stdcall damage_destroy_region(s_damage_info *info, long object_index, s_damage_owner const *owner, long region_index,
	s_damage_region_accumulator *accumulator);
void __stdcall damage_destroy_region_permutation(long permutation_index, s_damage_info *info, long object_index,
	s_damage_owner const *owner,
	long region_index, s_damage_region_accumulator *accumulator);
void damage_start_permutation_effect(long object_index, long marker_name, long effect_index, s_damage_owner const *owner,
	bool at_marker);
void simulation_event_send_section_damage(long object_index, long region_index, long permutation_index, long delay_effect_only);
void __stdcall biped_spawn_characters_on_death(long object_index);
long effect_start_at_object_position(long object_index, s_effect_owner const *owner, real scale_a, long tag_index,
	real scale_b, point3f const *tint_color, vector3f const *direction);
void __stdcall object_set_region_state_flag(long object_index, long region_index, long bit_index, long bit_mask);
short __stdcall objects_search_by_radius(long mask, dword type_mask, void const *location, point3f const *position, real radius,
	long *objects, short maximum_count);
void __stdcall damage_apply_area_to_object(s_damage_event *event, long object_index, bool child);
real vector3f_normalize_get_length(vector3f *vector);
void object_find_surface_point(long object_index, point3f const *origin, point3f *surface_point, vector3f *normal);
bool damage_path_is_blocked(long object_index, point3f const *point, s_damage_event const *event);
long unit_get_player_index(long unit_index);
void __stdcall camera_effects_on_damage(long user_index, long definition_index, void *owner, void *direction, long unused,
	real scale, real priority, bool directional);
bool havok_component_has_fixed_body(byte const *component);

void __stdcall breakable_surface_apply_area_damage(s_damage_event const *event);

long object_get_damage_info(long object_index);
real game_get_allegiance_modifier(short kind, short team);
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
	long groups[2] = { group_a, group_b };
	long armors[2] = { armor_a, armor_b };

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

/* Sets the maximum vitality of an object's body and shield from its damage info, or from the arguments where
   they are given, and fills both. The inline keyword is there to match the original's code. */
// @retail 0xd5c90
inline void object_set_vitality_limits(long object_index, real *body_vitality, real *shield_vitality)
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
	if (body_vitality)
		maximum_body = *body_vitality;
	if (shield_vitality)
		maximum_shield = *shield_vitality;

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

// The same for the shield.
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

/* Sets up an event for a damage tag: no owner, no material, full scale, in the loaded structure. The material
   is stored through a pointer to match the original's code. */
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
	event->attack_category = false;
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
			simulation_entity_mark_changed(damage->replication_index, k_body_changed);
		result = true;
	}
	return result;
}

// Starts to charge a shield to three times its normal strength (object_advance_timers does the rest). Returns
// false for a shield that is above its normal strength already.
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
		long next_index = DAMAGE_OBJECT(child_index)->next_object_index;

		if (!object_dispatch_parent_destroyed(child_index))
			object_notify_children_of_destruction(child_index);
		child_index = next_index;
	}
}

/* Gets who is responsible for what an object does: the driver of a vehicle, the unit itself if an actor or a
   player controls it, and else the owner noted in the object. */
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

// Marks a shield as depleted and plays the effect for it, once. State flag 2 of the object's regions, which
// is set here, can change how they look.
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
		word_flags_set((word *)&object->damage_flags, _damage_object_flag_shield_depleted_bit, true);
		object_set_region_state_flag(object_index, NONE, _region_shield_depleted_bit, NONE);
	}
}

/* Marks body and shield depleted. Outside client mode, this destroys flagged regions and kills seated
   bipeds in a dying vehicle. stage_selected carries the hit's stage selection into those regions.
   With notify_parent, the last rider's death can trigger the parent vehicle's deferred death. */
// @retail 0xd6800 standard
void __stdcall object_mark_body_depleted(long object_index, s_damage_owner const *owner, bool notify_parent, bool stage_selected)
{
	s_object_header_datum *datum = &((s_object_header_datum *)g_object_headers->data)[object_index & 0xffff];
	s_damage_object *object = (s_damage_object *)datum->object;
	s_damage_region_accumulator accumulator;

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
		simulation_entity_mark_changed(notified->replication_index, k_death_changed);

	// The host destroys regions tied to body depletion.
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

	// A dying vehicle also kills its seated bipeds.
	if (g_current_game->simulation_mode != _simulation_distributed_client && object->type == _object_kind_vehicle)
	{
		for (long child_index = object->first_child_object_index; child_index != NONE;)
		{
			s_damage_object *child = DAMAGE_OBJECT(child_index);

			if (child->type == _object_kind_biped && child->parent_seat_index != NONE)
				damage_apply_default_kill(child_index, owner, false, false, false);
			child_index = child->next_object_index;
		}
	}

	object_mark_shield_depleted(object_index);

	// Wake a parent waiting for its last rider to die.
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
				if (iterator.child_short != NONE && iterator.child_index != object_index)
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

// Destroys an object for good: depletes its body, destroys the regions marked for it, lets a biped spawn its
// characters, tells the attached objects and deletes the object.
// @retail 0xd6bc0
void __stdcall damage_destroy_object(long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_region_accumulator accumulator;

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

/* The player-only test skips the normal owner, hostility and campaign exclusions.
   Hidden objects and objects pending deletion fail both tests. */
// @retail 0xd72e0
bool damage_can_affect_object(long object_index, s_damage_event const *event)
{
	s_object_header_datum *datum = &((s_object_header_datum *)g_object_headers->data)[object_index & 0xffff];
	s_damage_definition *definition = (s_damage_definition *)g_tag_instances[event->definition_index & 0xffff].bytes;
	s_damage_object *object = (s_damage_object *)datum->object;
	bool result = false;

	if (!(datum->flags & k_object_pending_deletion_flag) && !(object->flags[0] & k_object_hidden_flag))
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
					g_current_game->game_type == _game_state_campaign && object->player_index != NONE))
				{
					if (!(flags & k_hit_rule_enemies_only) || game_is_team_hostile(object->team, event->owner.team))
						result = true;
				}
			}
		}
	}
	return result;
}

// A single fixed body makes the blast use the bounds center for the entire component.
// @retail 0xd74b0 standard
bool havok_component_has_fixed_body(byte const *component)
{
	bool result = false;
	long count = ((s_havok_component const *)component)->rigid_bodies.size;

	for (long i = 0; i < count; i++)
	{
		if (*(byte const *)&((s_havok_component const *)component)->rigid_bodies.data[i].rigid_body->m_fixed)
		{
			result = true;
			break;
		}
	}
	return result;
}

// Returns the player of the first unit among an object and those that carry it, or -1 if that unit has none.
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

/* For creature-only damage, narrow the original target test to susceptible creatures.
   A previous hit on this event or the campaign survival roll can spare the creature. */
// @retail 0xd73c0
bool damage_can_instant_kill_creature(long object_index, s_damage_event const *event, bool *eligible)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_definition *definition = (s_damage_definition *)g_tag_instances[event->definition_index & 0xffff].bytes;
	bool result = false;

	if (*eligible && (definition->hit_rules & k_hit_rule_creatures_only))
	{
		*eligible = result;
		if (((1 << object->type) & k_object_creature_flag) &&
			TEST_FIELD_BIT(((s_damage_object_definition *)g_tag_instances[object->tag_index & 0xffff].bytes)->flags.can_be_instant_killed) &&
			object_index != event->owner.object_index)
		{
			real chance = game_get_campaign_modifier(_campaign_creature_survival);

			*eligible = true;
			if ((definition->hit_rules & k_hit_rule_single_creature) && (event->flag_bytes[0] & k_damage_creature_hit))
				*eligible = false;
			if (chance > 0.0f && random_draw_fraction((dword *)g_random_seeds) < chance * k_creature_survival_scale)
				*eligible = false;
			else if (*eligible)
				result = true;
		}
	}
	return result;
}

/* The topmost parent of an object, as object_get_root returns it. Written out here to match the original's
   code. */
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

static inline real damage_distance_squared3d(point3f const *first, point3f const *second)
{
	real dx = first->x - second->x;
	real dy = first->y - second->y;
	real dz = first->z - second->z;

	return dz * dz + dy * dy + dx * dx;
}

/* Searches for up to 64 targets, including players in the wider feedback radius. Each gets a copy of
   the event. Outside client mode the blast also hits breakable surfaces. Returns the last player unit
   tested, otherwise the first unit, the last object or NONE, even if cover blocked the blast. */
// @retail 0xd6c80
long __stdcall damage_apply_in_radius(s_damage_event *event, long ignore_object_index)
{
	// Search once for the largest radius that can affect an object.
	s_damage_definition *definition = (s_damage_definition *)g_tag_instances[event->definition_index & 0xffff].bytes;
	real radius = MAX(definition->maximum_radius, MAX(definition->ai_impulse_radius, definition->shield_bypass_radius));
	point3f const *position = &event->position;
	long objects[k_maximum_area_of_effect_objects];
	long type_mask = (definition->area_flags & k_area_players_only) ? k_object_unit_mask : 0;
	long object_count = objects_search_by_radius(0, type_mask, &event->leaf_index, position, radius, objects,
		k_maximum_area_of_effect_objects);
	long last_object_index = NONE;
	long preferred_unit_index = NONE;

	*(dword *)event->flag_bytes |= k_damage_blast;

	// Add players who can feel the blast beyond the ordinary search radius.
	if (definition->player_radius > radius)
	{
		s_player_iterator iterator;

		iterator.data = g_player_records;
		iterator.index = NONE;
		iterator.datum_index = NONE;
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

			// Give each target its own event so its falloff and hit flags stay local.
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
					s_damage_object *other = (s_damage_object *)object_try_get(object_index, k_object_unit_mask);
					if (other && other->player_index != NONE)
						preferred_unit_index = object_index;
				}
			}
		}
	}

	// Only the host can break surfaces.
	if (g_current_game->simulation_mode != _simulation_distributed_client)
		breakable_surface_apply_area_damage(event);

	return preferred_unit_index != NONE ? preferred_unit_index : last_object_index;
}

/* Scales a blast by distance to the surface and angle within the cone, then checks for cover.
   The model can pass the same event to attached objects. Child calls skip cover and visit
   siblings. In client mode only the camera effect for player units runs. */
// @retail 0xd74e0
void __stdcall damage_apply_area_to_object(s_damage_event *event, long object_index, bool child)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	bool affects = damage_can_affect_object(object_index, event);
	bool creature_hit = damage_can_instant_kill_creature(object_index, event, &affects);

	if (affects)
	{
		s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);
		s_damage_definition *definition = (s_damage_definition *)g_tag_instances[event->definition_index & 0xffff].bytes;
		point3f surface_point;
		vector3f surface_normal;
		bool outside = false;
		real scale;

		point3f const *origin = &event->origin;
		vector3f *direction = &event->direction;

		// Measure distance to the surface, even when the impulse aims at the center of mass.
		object_find_surface_point(object_index, origin, &surface_point, &surface_normal);
		vector3d_from_points3d(origin, &surface_point, direction);
		event->distance = vector3f_normalize_get_length(direction);

		// Blend the surface direction with the direction to the moving body or its bounds.
		if (object->havok_component_index == NONE)
		{
			event->node_direction = event->direction;
		}
		else
		{
			s_havok_component *component = (s_havok_component *)(g_havok_components->data +
				(object->havok_component_index & 0xffff) * (long)sizeof(s_havok_component));
			point3f node_center;
			if (component && component->rigid_bodies.size && !havok_component_has_fixed_body((byte const *)component))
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

		// A normalized cone direction enables angular falloff between the inner and outer cones.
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

		// Distance falloff controls the damage roll separately from the cone multiplier.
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
			*(dword *)event->flag_bytes |= k_damage_outside_blast;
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

		// Check cover only for the first object in an attachment tree.
		event->in_unknown_radius = definition->shield_bypass_radius > event->distance;
		if (scale > 0.0f || event->in_unknown_radius || event->feedback_scale > 0.0f)
		{
			if (!child && damage_path_is_blocked(object_index, &surface_point, event))
				return;

			// Clients apply local camera feedback while the host resolves the hit.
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
							camera_effects_on_damage(user_index, event->definition_index, &owner, &unit_direction, 0, 1.0f, 1.0f, 0);
						}
					}
				}
			}
			else
			{
				damage_apply_to_object(event, object_index, NONE, NONE, NONE, NULL);
				if (creature_hit)
					*(dword *)event->flag_bytes |= k_damage_creature_hit;
				if (info && (info->flags_low & k_damage_info_blast_hits_children) && object->first_child_object_index != NONE)
					damage_apply_area_to_object(event, object->first_child_object_index, true);
			}
		}
	}

	// A child visit continues along the sibling list.
	if (child && object->next_object_index != NONE)
		damage_apply_area_to_object(event, object->next_object_index, true);
}

/* Gets the material of a part of an object's model by the part's index, or no material if the object has no
   model. */
// @retail 0xd8ae0
short *object_lookup_model_material(long object_index, long region_index, short *material)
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
		long model_index = ((s_object_definition *)g_tag_instances[DAMAGE_OBJECT(object_index)->tag_index & 0xffff].bytes)->model_tag_index;

		if (model_index != NONE)
		{
			s_model_material *materials = ((s_model_tag_view *)g_tag_instances[model_index & 0xffff].bytes)->materials;

			*material = materials[region_index].material_index;
			return material;
		}
	}
	*material = result.material_index;
	return material;
}

// Select every unmasked constraint in the named group.
// Both selectors need the byte address of constraint_name when the compiler inlines them.
// @retail 0xdaa50
void damage_select_constraint_group(byte const *info, byte const *stage, word excluded, word *selected)
{
	for (long i = 0; i < ((s_damage_info const *)info)->joint_count; i++)
	{
		s_damage_constraint const *entry = (s_damage_constraint const *)(
			(byte const *)((s_damage_info const *)info)->constraints + i * (long)sizeof(s_damage_constraint));

		if (entry->group_name == *(long const *)(stage + offsetof(s_damage_info_permutation, constraint_name)) &&
			!(excluded & (1 << i)))
			*selected |= (word)(1 << i);
	}
}

/* Recent and lingering damage fade on separate schedules. The timer saturates at 127 ticks and
   returns to NONE when both amounts are gone. A reset clears only recent damage. */
// @retail 0xd8b50
bool damage_decay_recent_amounts(bool reset, real *recent_damage, real *lingering_damage, char *timer, byte const *settings)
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
			recent_delay = ((s_character_vitality_settings const *)settings)->recent_damage_delay;
			recent_fade = ((s_character_vitality_settings const *)settings)->recent_damage_fade_time;
			lingering_delay = ((s_character_vitality_settings const *)settings)->lingering_damage_delay;
			lingering_fade = ((s_character_vitality_settings const *)settings)->lingering_damage_fade_time;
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

		// Stop counting only after both amounts have cleared.
		if (reset)
			*recent_damage = 0.0f;
		if ((reset || *recent_damage == 0.0f) && *lingering_damage == 0.0f)
			*timer = NONE;
		result = true;
	}
	return result;
}

/* The same as damage_select_constraint_group for one constraint of the group, picked at random by weight. */
// @retail 0xda860
void damage_choose_weighted_constraint(byte const *info, byte const *stage, word excluded, word *selected)
{
	real total = 0.0f;

	for (long i = 0; i < ((s_damage_info const *)info)->joint_count; i++)
	{
		s_damage_constraint const *entry = (s_damage_constraint const *)(
			(byte const *)((s_damage_info const *)info)->constraints + i * (long)sizeof(s_damage_constraint));

		if (!(excluded & (1 << i)) && entry->group_name == *(long const *)(stage + offsetof(s_damage_info_permutation,
			constraint_name)))
			total = entry->weight + total;
	}

	real fraction = (real)random_next(&g_random_seeds->deterministic_seed) * (1.f / 65535.f);
	real choice = fraction * total;
	long count = ((s_damage_info const *)info)->joint_count;
	real sum = 0.0f;

	for (long i = 0; i < count; i++)
	{
		s_damage_constraint const *entry = (s_damage_constraint const *)(
			(byte const *)((s_damage_info const *)info)->constraints + i * (long)sizeof(s_damage_constraint));

		if (!(excluded & (1 << i)) && entry->group_name == *(long const *)(stage + offsetof(s_damage_info_permutation,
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

/* Returns the share of the damage left by a vehicle that its rider takes when the rider is the one hit: the
   direct factor of the seat in the vehicle's damage info times the one of the damage tag. Without such a
   seat, or when the hit rules bypass the seat multiplier, the rider takes the full remainder. */
// @retail 0xdc230
real damage_get_rider_multiplier(long rider_index, long vehicle_index, s_damage_event const *event)
{
	real result = 1.0f;
	s_damage_definition *definition = (s_damage_definition *)g_tag_instances[event->definition_index & 0xffff].bytes;
	s_damage_object *rider = DAMAGE_OBJECT(rider_index);
	s_damage_object *vehicle = DAMAGE_OBJECT(vehicle_index);
	s_damage_info *info = (s_damage_info *)object_get_damage_info(vehicle_index);
	long seat_index;

	if (info && ((1 << rider->type) & k_object_unit_mask) && ((1 << vehicle->type) & k_object_unit_mask) &&
		!(definition->hit_rules & k_hit_rule_skip_rider_multiplier) &&
		(seat_index = rider->parent_seat_index) != NONE)
	{
		s_unit_seat_definition *seat = (s_unit_seat_definition *)(seat_index * (long)sizeof(s_unit_seat_definition) +
			(byte *)((s_unit_definition *)g_tag_instances[vehicle->tag_index & 0xffff].bytes)->unit.seats.address);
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

/* Uses the default kill tag unless the body is already depleted. The owner can be null.
   The game sets bit 11 on some unscored kills but does not test it here. */
// @retail 0xdbfb0
void damage_apply_default_kill(long object_index, s_damage_owner const *owner, bool suppress_reaction, bool unscored,
	bool kill_option_11)
{
	if (TEST_FIELD_BIT(DAMAGE_OBJECT(object_index)->damage_flags.body_depleted))
		return;

	/* Written this way to match the original's code. */
	byte *pointer = g_globals_tag->falling_damage;
	byte *const &kept = pointer;
	long definition_index = ((s_falling_damage_settings *)kept)->default_kill_damage_index;
	if (definition_index == NONE)
		return;

	s_damage_event event;

	damage_event_initialize(&event, definition_index);
	event.scale = 1.0f;
	if (owner)
		event.owner = *owner;

	dword flags = *(dword *)event.flag_bytes | k_damage_kill_outright;
	if (suppress_reaction)
		flags |= k_damage_no_reaction;
	else
		flags &= ~k_damage_no_reaction;
	if (unscored)
		flags |= k_damage_unscored;
	else
		flags &= ~k_damage_unscored;
	if (kill_option_11)
		flags |= k_damage_kill_option_11;
	else
		flags &= ~k_damage_kill_option_11;
	*(dword *)event.flag_bytes = flags;
	damage_apply_to_object(&event, object_index, NONE, NONE, NONE, NULL);
}

/* Whether a unit, or with players_only a player's unit, sits in a vehicle or in a vehicle attached to it.
   walk_siblings is set in the recursion, to go on to the other objects attached to the same parent. */
// @retail 0xdb110
bool __stdcall damage_object_has_riders(long object_index, bool players_only, bool walk_siblings)
{
	s_object_header_datum *datum = &((s_object_header_datum *)g_object_headers->data)[object_index & 0xffff];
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
				if (iterator.child_short == NONE)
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
	if (object->next_object_index != NONE && walk_siblings)
		result = result || damage_object_has_riders(object->next_object_index, players_only, true);
	return result;
}

// A protected body admits only penetrating hits. Both armor types then modify the amount.
// @retail 0xd9020
real damage_apply_body_resistance(long object_index, s_damage_region_accumulator const *accumulator,
	s_damage_effect_definition const *definition, s_damage_event const *event)
{
	real result = accumulator->damage;

	if (TEST_FIELD_BIT(DAMAGE_OBJECT(object_index)->damage_flags.is_invulnerable))
		result = 0.0f;
	if ((accumulator->vitality_settings->flags_low & k_damage_info_protected_body) &&
		!(definition->flags_low & k_hit_rule_penetrate_protection))
		result = 0.0f;

	if (global_material_get(event->material_index.m_index))
	{
		s_damage_material *material_a = (s_damage_material *)global_material_get(event->material_index.m_index);
		s_damage_material *material_b = (s_damage_material *)global_material_get(event->material_index.m_index);

		result = damage_get_armor_multiplier(definition->damage_group, definition->damage_group_b,
			material_b->armor, material_a->armor_b) * result;
	}
	return result;
}

/* Tests remaining zero-threshold stages with damage 1. Equality with body_threshold passes either test.
   A delayed stage runs in object_advance_timers. Scheduling it first completes a different pending stage.
   The region ends at damage level 255 even if no stage qualifies. */
// @retail 0xdae60
void __stdcall damage_destroy_region(s_damage_info *info, long object_index, s_damage_owner const *owner, long region_index,
	s_damage_region_accumulator *accumulator)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_info_region *region = &info->regions[region_index];
	s_object_region_state *state = (s_object_region_state *)((byte *)object + object->region_states_offset) + region_index;

	// Only stages at zero vitality can run during destruction.
	for (long i = 0; i < region->permutation_count; i++)
	{
		if (state->destroyed_permutations & (1 << i))
			continue;

		s_damage_info_permutation *permutation = &region->permutations[i];

		if (permutation->vitality_threshold != 0.0f)
			continue;

		if (permutation->skip_chance != 0.0f &&
			permutation->skip_chance > (real)random_next(&g_random_seeds->deterministic_seed) * (1.f / 65535.f))
			continue;
		if (1.0f > permutation->body_threshold && (permutation->flags & k_damage_stage_at_most_threshold))
			continue;
		if (permutation->body_threshold > 1.0f && !(permutation->flags & k_damage_stage_at_most_threshold))
			continue;

		if ((accumulator->flags & k_damage_result_stage_selected) && (permutation->flags & k_damage_stage_excludes_selection))
			continue;
		if (!(accumulator->flags & k_damage_result_stage_selected) && (permutation->flags & k_damage_stage_requires_selection))
			continue;

		// Finish a different pending stage before starting another delay.
		if (permutation->delay > 0.0f)
		{
			if ((state->pending & k_pending_ticks_mask) && (state->pending & k_pending_stage_mask) != i)
				damage_destroy_region_permutation(state->pending & k_pending_stage_mask, info, object_index, owner,
					region_index, accumulator);

			state->pending = (state->pending & k_pending_ticks_mask) | (i & k_pending_stage_mask);

			real unrounded_ticks = g_game_time_globals->ticks_per_second * permutation->delay;
			long ticks;

			__asm
			{
				fld unrounded_ticks
				fistp ticks
			}
			state->pending = (word)((state->pending & k_pending_stage_mask) | (ticks << k_pending_ticks_shift));

			if (permutation->effect_index != NONE)
			{
				damage_start_permutation_effect(object_index, permutation->delay_effect_marker, permutation->effect_index, owner,
					(permutation->flags >> _damage_stage_unattached_effect_bit) & 1);
				simulation_event_send_section_damage(object_index, region_index, i, true);
			}
		}
		else
		{
			damage_destroy_region_permutation(i, info, object_index, owner, region_index, accumulator);
		}
	}
	state->damage_level = k_full_damage_level;
}

/* Whether a stage still changes the model: false when the model region it affects is already in its damage
   state or a later one. */
// @retail 0xd9f70
bool damage_permutation_can_advance_state(long region_index, long permutation_index, s_damage_info *info, long object_index)
{
	s_damage_info_permutation *permutation = &info->regions[region_index].permutations[permutation_index];
	byte *states;
	long state_count;
	long saved_states;
	long choices;
	bool result = true;

	object_get_region_arrays(object_index, &state_count, &states, &saved_states, &choices);
	if (permutation->affected_part_index >= 0 && permutation->affected_part_index < state_count)
	{
		if ((short)((s_damage_region_choice *)choices)[permutation->affected_part_index].damage_state >= permutation->damage_state)
			result = false;
	}
	return result;
}

struct s_globals_element;
s_globals_element *global_material_get_by_index(c_surface_material_index index);

/* Rounds to the nearest integer to match the original's code. */
static __forceinline long damage_real_to_long(real value)
{
	long result;

	__asm
	{
		fld value
		fistp result
	}
	return result;
}

/* Charging to triple strength blocks the hit. Otherwise a vulnerable shield passes overflow to the body.
   Inside the bypass radius the body keeps the full hit as well as any overflow. Strong hits, damage
   through an empty shield and a shield drain inside that radius can delay recharge. */
// @retail 0xd9110
void damage_apply_to_shield(long object_index, s_damage_effect_definition const *definition, s_damage_event *event,
	s_damage_region_accumulator *accumulator)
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
		bool ignore_difficulty = definition->category == _damage_category_ignore_difficulty;
		real maximum_shield = object_shield_capacity(object_index, ignore_difficulty);
		real inverse_maximum_shield = maximum_shield > 0.0f ? 1.0f / maximum_shield : 0.0f;
		s_damage_material *material = (s_damage_material *)global_material_get_by_index(accumulator->vitality_settings->shield_material);
		real multiplier = 1.0f;

		// Inside the bypass radius the body keeps its original damage.
		if (!event->in_unknown_radius)
			body_damage -= shield_damage;
		if (shield_damage > 0.0f && material)
		{
			multiplier = damage_get_armor_multiplier(definition->damage_group, definition->damage_group_b,
				material->armor, material->armor_b);
		}

		shield_damage = multiplier * shield_damage;
		real absorbed = inverse_maximum_shield * shield_damage;
		accumulator->shield_damage = absorbed;
		object->shield_vitality -= absorbed;
		if (object->shield_vitality > 0.0f && definition->side_effect == _damage_side_effect_drain_shield && event->in_unknown_radius)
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
			s_damage_info *info = accumulator->vitality_settings;
			if (info->shield_damaged_threshold > object->shield_vitality)
			{
				effect_start_at_object_position(object_index, (s_effect_owner const *)&event->owner, 0.0f,
					info->shield_damaged_effect, 0.0f, NULL, NULL);
				word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_damaged_bit, true);
			}
		}

		{
			// A strong hit, an exposed body or a shield drain can postpone recharge.
			s_damage_info *info = accumulator->vitality_settings;
			if (shield_damage > info->shield_stun_damage_threshold ||
				object->shield_vitality == 0.0f && body_damage > k_real_epsilon ||
				definition->side_effect == _damage_side_effect_drain_shield && event->in_unknown_radius)
			{
				// Actor vitality settings can override the model's shield stun time.
				real stun_time = info->shield_stun_time;

				if ((1 << object->type) & k_object_unit_mask)
				{
					long actor_index = object->actor_index;
					if (actor_index != NONE)
					{
						s_character_vitality_settings *settings =
							(s_character_vitality_settings *)character_vitality_settings_get(((s_actor_view *)g_actors->data)[actor_index & 0xffff].character_index);

						if (settings)
							stun_time = settings->shield_stun_time;
					}
				}
				if (object->shield_stun_ticks != k_permanent_shield_stun)
				{
					object->shield_stun_ticks = (short)damage_real_to_long(g_game_time_globals->ticks_per_second * stun_time);
				}
			}
		}
	}

	s_damage_object *damaged = DAMAGE_OBJECT(object_index);
	if (damaged->replication_index != NONE)
		simulation_entity_mark_changed(damaged->replication_index, k_shield_changed);
	accumulator->damage = body_damage;
}

/* Damage fills the gap between successive vitality thresholds. At 255 the level resets and only stages
   at the next threshold are considered. Skipped or blocked stages count as destroyed. A final stage
   held back only by riders stays available for another hit. Delayed stages run in object_advance_timers. */
// @retail 0xdaaa0
void damage_advance_region_level(s_damage_info *info, long object_index, s_damage_owner const *owner, long region_index,
	real damage, s_damage_region_accumulator *accumulator)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_info_region *region = &info->regions[region_index];

	if (region_index >= 0 && region_index < (long)((dword)(long)object->region_states_size / sizeof(s_object_region_state)))
	{
		s_object_region_state *state = (s_object_region_state *)((byte *)object + object->region_states_offset) + region_index;
		real previous_threshold = 1.0f;
		real next_threshold = 0.0f;
		long i;
		s_damage_info_permutation *permutation;

		// Find the gap between the last spent threshold and the next available one.
		for (i = 0; i < region->permutation_count; i++)
		{
			permutation = &region->permutations[i];

			if (!(state->destroyed_permutations & (1 << i)))
			{
				next_threshold = permutation->vitality_threshold;
				break;
			}
			previous_threshold = permutation->vitality_threshold;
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

		// When the level fills, process all stages at the new threshold together.
		if (state->damage_level == k_full_damage_level)
		{
			state->damage_level = 0;

			bool have_threshold = false;
			real threshold = 0.0f;

			for (i = 0; i < region->permutation_count; i++)
			{
				if (state->destroyed_permutations & (1 << i))
					continue;

				permutation = &region->permutations[i];

				bool blocked = false;

				if (!have_threshold)
				{
					have_threshold = true;
					threshold = permutation->vitality_threshold;
				}
				else if (permutation->vitality_threshold != threshold)
				{
					break;
				}

				// A rider can postpone the last stage. Other failed conditions consume it.
				bool destroy = true;

				if (final_threshold && (region->flags & k_damage_region_wait_for_riders) &&
					damage_object_has_riders(object_index, false, false))
					destroy = false;
				if (!damage_permutation_can_advance_state(region_index, i, info, object_index))
				{
					destroy = false;
					blocked = true;
				}
				if (damage > permutation->body_threshold)
				{
					if (permutation->flags & k_damage_stage_at_most_threshold)
					{
						destroy = false;
						blocked = true;
					}
				}
				else if (!(permutation->flags & k_damage_stage_at_most_threshold))
				{
					destroy = false;
					blocked = true;
				}
				if (accumulator->flags & k_damage_result_stage_selected)
				{
					if (permutation->flags & k_damage_stage_excludes_selection)
					{
						destroy = false;
						blocked = true;
					}
				}
				else if (permutation->flags & k_damage_stage_requires_selection)
				{
					destroy = false;
					blocked = true;
				}

				if (!(permutation->skip_chance != 0.0f &&
					permutation->skip_chance > (real)random_next(&g_random_seeds->deterministic_seed) * (1.f / 65535.f)))
				{
					if (destroy)
					{
						// A delayed stage can play a warning effect before the timer runs out.
						if (permutation->delay > 0.0f)
						{
							if (state->pending_ticks && state->pending_permutation != i)
								damage_destroy_region_permutation(state->pending_permutation, info, object_index, owner,
									region_index, accumulator);

							state->pending_permutation = i;

							real unrounded_ticks = g_game_time_globals->ticks_per_second * permutation->delay;
							long ticks;

							__asm
							{
								fld unrounded_ticks
								fistp ticks
							}
							state->pending_ticks = ticks;

							if (permutation->effect_index != NONE)
							{
								damage_start_permutation_effect(object_index, permutation->delay_effect_marker,
									permutation->effect_index, owner,
									(permutation->flags >> _damage_stage_unattached_effect_bit) & 1);
								simulation_event_send_section_damage(object_index, region_index, i, true);
							}
						}
						else
						{
							damage_destroy_region_permutation(i, info, object_index, owner, region_index, accumulator);
						}
						continue;
					}
					if (!blocked)
						continue;
				}
				state->destroyed_permutations |= 1 << i;
			}
		}
	}
}

/* Damages the region that the part of the model that was hit belongs to, or the default region. scale turns
   the damage into a share of the body's maximum vitality. Returns the damage left for the body, which is 0 if
   the region takes it in the body's place. */
// @retail 0xdb090
real damage_route_hit_to_region(s_damage_info *info, void const *region_entry, long object_index, s_damage_owner const *owner,
	real damage, real scale, s_damage_region_accumulator *accumulator)
{
	real region_damage = damage * scale;
	long region_index = info->default_region_index;

	if (region_entry)
		region_index = ((s_model_material const *)region_entry)->damage_region_index;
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

static inline bool damage_region_is_lethal(s_damage_info const *info, long region_index)
{
	return region_index >= 0 && region_index < info->region_count && (info->regions[region_index].flags & k_damage_region_lethal);
}

/* Applies armor and region damage before subtracting body vitality. Lethal hits on flagged regions
   can bypass normal damage, except on campaign player bipeds. Riders can delay death. A hit above the
   stun threshold delays recharge. */
// @retail 0xd8cb0
void damage_apply_to_body(long object_index, s_damage_effect_definition const *definition, s_damage_event *event,
	s_damage_region_accumulator *accumulator)
{
	s_damage_info *info = accumulator->vitality_settings;
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	real damage = damage_apply_body_resistance(object_index, accumulator, definition, event);

	if (damage > 0.0f)
	{
		bool ignore_difficulty = definition->category == _damage_category_ignore_difficulty;
		real maximum_body = object_body_capacity(object_index, ignore_difficulty);
		real inverse_maximum_body = maximum_body > 0.0f ? 1.0f / maximum_body : 0.0f;

		s_model_material *entry = accumulator->region_entry;

		// A lethal region can bypass the ordinary roll except on player bipeds in campaign.
		if (info && entry)
		{
			if (damage_region_is_lethal(info, entry->damage_region_index) && (definition->flags & k_hit_rule_lethal_regions))
			{
				if (g_current_game->game_type != _game_state_campaign || object->type != _object_kind_biped ||
					DAMAGE_OBJECT(object_index)->player_index == NONE)
				{
					*(byte *)&event->attack_category = (*(byte *)&event->attack_category & k_damage_reporting_mask) | k_damage_lethal_region;
					object->body_vitality = 0.0f;
					accumulator->flags |= (k_damage_result_killed_outright | k_damage_result_lethal_region | k_damage_result_force_reaction);
				}
			}
		}

		// Let the region absorb its share before reducing body vitality.
		damage = damage_route_hit_to_region(info, accumulator->region_entry, object_index, &event->owner, damage, inverse_maximum_body,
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
			simulation_entity_mark_changed(damaged->replication_index, k_body_changed);
		accumulator->body_damage = body_damage;
	}

	// Recheck capacity after region effects and defer death for occupied vehicles.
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
	if (damage > accumulator->vitality_settings->body_stun_damage_threshold)
	{
		real stun_time = accumulator->vitality_settings->body_stun_time;

		if (((1 << object->type) & k_object_unit_mask) && object->actor_index != NONE)
		{
			s_character_vitality_settings *settings =
				(s_character_vitality_settings *)character_vitality_settings_get(((s_actor_view *)g_actors->data)[object->actor_index & 0xffff].character_index);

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
		// A blast triggers the biped effect on depletion, an outright kill or over 10 damage to a live body.
		long effect_index = ((s_biped_definition const *)g_tag_instances[object->tag_index & 0xffff].bytes)->biped.area_damage_effect.tag_index;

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
	long tag_index, short unknown18, real scale_b, point3f const *tint_color, vector3f const *direction);
void effect_new_moving_at_markers(s_effect_owner const *owner, vector3f const *velocity, long marker_count,
	s_effect_marker *markers, long tag_index, long unknown30, real scale_a, real scale_b, point3f const *tint_color,
	vector3f const *direction, long mode);
void effect_markers_set_vertical(point3f const *point, s_effect_marker *markers);

/* Starts the effect of a stage of a region at a marker: attached to the object or, with at_marker, only at
   the marker's place and with the object's velocity. The order of the parameters matches the original. */
// @retail 0xd9d60
void damage_start_permutation_effect(long object_index, long marker_name, long effect_index, s_damage_owner const *owner,
	bool at_marker)
{
	if (!at_marker)
	{
		effect_start_at_named_marker((s_effect_owner const *)owner, object_index, marker_name, 1.0f, effect_index, NONE,
			1.0f, NULL, NULL);
	}
	else
	{
		s_object_marker marker;
		vector3f velocity;
		s_effect_marker markers[3];

		if (!marker_name)
			marker_name = _marker_effect_node_zero_fallback;
		object_find_markers(object_index, marker_name, &marker, 1, false);
		object_root_read_velocities(object_index, &velocity, NULL);
		effect_markers_set_vertical(&marker.matrix.position, markers);
		markers[2].name = marker_name;
		markers[2].position = marker.matrix.position;
		markers[2].forward = marker.matrix.forward;
		effect_new_moving_at_markers((s_effect_owner const *)owner, &velocity, (long)NUMBEROF(markers), markers,
			effect_index, marker_name, 1.0f, 1.0f,
			NULL, NULL, 1);
	}
}

/* The blast inherits the model's damage kind.
   A missing marker cancels the blast unless marker_name is zero or NONE. */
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
		*(byte *)&event.attack_category = damage_kind;
		event.scale = 1.0f;
		object_get_root_location(object_index, (s_location *)&event.leaf_index);
		event.origin = marker.matrix.position;
		event.position = marker.matrix.position;
		event.direction = marker.matrix.forward;
		event.ignored_object_index = object_index;
		damage_apply_in_radius(&event, NONE);
	}
}

/* Searches all model variants for attachments at the named marker. For each matching tag, destroys
   every variant child with that tag, even if object_create_variant_objects put it at another marker. */
// @retail 0xd9ff0
void damage_destroy_permutation_children(long object_index, long name)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	long model_index = ((s_object_definition *)g_tag_instances[object->tag_index & 0xffff].bytes)->model_tag_index;

	if (model_index != NONE)
	{
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & 0xffff].bytes;
		long variant_count = model->variant_count;

		for (long i = 0; i < variant_count; i++)
		{
			s_model_variant *variant = (s_model_variant *)((byte *)model->variants + i * sizeof(s_model_variant));
			long child_count = variant->child_count;

			for (long j = 0; j < child_count; j++)
			{
				s_model_variant_child *child_definition = (s_model_variant_child *)((byte *)variant->children + j *
					sizeof(s_model_variant_child));

				if (child_definition->name == name)
				{
					long child_tag_index = child_definition->child_tag_index;

					if (child_tag_index != NONE)
					{
						long child_index = object->first_child_object_index;

						while (child_index != NONE)
						{
							s_damage_object *child = DAMAGE_OBJECT(child_index);
							long next_index = child->next_object_index;

							if (TEST_FIELD_BIT(child->object_flags.permutation_child) && child->tag_index == child_tag_index)
								damage_destroy_object(child_index);
							child_index = next_index;
						}
					}
				}
			}
		}
	}
}

/* This iterator visits directly attached units and gives the seat of each one. */
struct s_unit_child_iterator
{
	long object_index;
	long unit_index;
	short seat_index;
	long next_index;
};

void attached_unit_iterator_begin(long object_index, s_unit_child_iterator *iterator);
s_damage_object *attached_unit_iterator_next(s_unit_child_iterator *iterator);
void __stdcall object_set_physics_at_rest(long object_index, bool disable);
void object_hide_or_show(long object_index, bool hide);
void __stdcall object_region_change_damage_state(long object_index, long region_index, long state, bool force);
bool object_root_is_in_clusters(long object_index);
void __stdcall object_relink_attached_lights(long object_index, long remove, long add, long siblings, bool own_flags);
bool weapon_barrel_disable(long weapon_index, long barrel_index);
bool weapon_barrel_set_damaged(long weapon_index, long barrel_index);
void item_start_detonation(long object_index);
void __stdcall projectile_trigger_explosion(long projectile_index, bool detach_contrail, real contrail_time);

struct s_unit_event_handler
{
	bool (__stdcall *handle)(long unit_index, void *event);
};

struct s_unit_request_definition;
extern s_unit_request_definition g_unit_request_vehicle_exit_immediate;

s_unit_event_handler *g_unit_request_exit_immediate_slot = (s_unit_event_handler *)&g_unit_request_vehicle_exit_immediate;

/* Marks the stage destroyed, changes the model and applies its effects.
   The occupant of the named seat receives an exit request. Constraint changes go in the accumulator.
   Clients hide objects marked for deletion until the host removes them. */
// @retail 0xda110
void __stdcall damage_destroy_region_permutation(long permutation_index, s_damage_info *info, long object_index,
	s_damage_owner const *owner,
	long region_index, s_damage_region_accumulator *accumulator)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_info_region *region = &info->regions[region_index];
	s_damage_info_permutation *permutation = &region->permutations[permutation_index];

	// Replicate the stage and mark it spent before triggering further damage.
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		simulation_event_send_section_damage(object_index, region_index, permutation_index, false);
		simulation_object_mark_changed(object_index, k_regions_changed);
		simulation_object_mark_changed(object_index, k_constraints_changed);
	}

	s_object_region_state *region_states = (s_object_region_state *)((byte *)object + object->region_states_offset);
	word_flags_set(&region_states[region_index].destroyed_permutations, permutation_index, true);

	// Changing the visible part can uncover a seated rider.
	if (permutation->affected_part_index != NONE && permutation->damage_state != NONE)
	{
		object_set_physics_at_rest(object_index, false);
		object_region_change_damage_state(object_index, permutation->affected_part_index, permutation->damage_state, false);
		if (((1 << object->type) & k_object_unit_mask) && permutation->damage_state >= k_reveal_occupant_damage_state)
		{
			s_unit_definition *definition = (s_unit_definition *)g_tag_instances[object->tag_index & 0xffff].bytes;
			s_unit_child_iterator iterator;

			attached_unit_iterator_begin(object_index, &iterator);
			while (attached_unit_iterator_next(&iterator))
			{
				if (iterator.seat_index != NONE)
				{
					s_unit_seat_definition *seat = (s_unit_seat_definition *)definition->unit.seats.address + iterator.seat_index;

					bool reveal_occupant = bit_vector_test(&seat->flag_bits, _seat_reveal_occupant_bit);

					if (reveal_occupant && seat->affected_part_index == permutation->affected_part_index)
						object_hide_or_show(iterator.unit_index, false);
				}
			}
		}
	}

	// The destruction effect and the secondary blast have separate markers.
	if (permutation->destruction_effect_index != NONE)
	{
		bool at_marker = bit_vector_test(&permutation->flags, _damage_stage_unattached_effect_bit);

		damage_start_permutation_effect(object_index, permutation->effect_marker_name,
			permutation->destruction_effect_index, owner, at_marker);
	}
	if (g_current_game->simulation_mode != _simulation_distributed_client && permutation->area_damage_index != NONE)
	{
		byte damage_source = info->damage_source & k_damage_reporting_mask;

		damage_apply_area_at_marker(object_index, owner, permutation->area_damage_index, permutation->damage_marker_name,
			damage_source);
	}

	// Copy the combat restrictions and carry the stage selection into later tests.
	if (permutation->flags & k_damage_stage_restrict_melee)
		byte_flags_set(&object->ai_combat_flags, _restrict_melee_bit, true);
	if (permutation->flags & k_damage_stage_block_firing)
		byte_flags_set(&object->ai_combat_flags, _block_firing_bit, true);
	if (permutation->flags & k_damage_stage_combat_restriction_2)
		byte_flags_set(&object->ai_combat_flags, _combat_restriction_2_bit, true);
	if (permutation->flags & k_damage_stage_drop_both_weapons)
		byte_flags_set(&object->ai_combat_flags, _drop_both_weapons_bit, true);
	if (permutation->flags & k_damage_stage_select)
		bit_vector_set(&accumulator->flags, _damage_result_stage_selected_bit, true);

	// For a unit, apply barrel damage to the weapon in its current slot.
	if (permutation->flags & (k_damage_stage_disable_first_barrel | k_damage_stage_disable_second_barrel))
	{
		long barrel_index = !((permutation->flags >> _damage_stage_disable_first_barrel_bit) & 1);

		if ((1 << ((s_object_header_datum *)g_object_headers->data)[object_index & 0xffff].type) & k_object_unit_mask)
		{
			long weapon_index = unit_weapon_in_slot(unit_weapon_view_get(object_index),
				unit_weapon_view_get(object_index)->current_weapon_index);

			if (weapon_index != NONE)
				weapon_barrel_disable(weapon_index, barrel_index);
		}
		else if ((1 << ((s_object_header_datum *)g_object_headers->data)[object_index & 0xffff].type) & k_object_weapon_flag)
		{
			weapon_barrel_disable(object_index, barrel_index);
		}
	}
	if (permutation->flags & (k_damage_stage_damage_first_barrel | k_damage_stage_damage_second_barrel))
	{
		long barrel_index = !((permutation->flags >> _damage_stage_damage_first_barrel_bit) & 1);

		if ((1 << ((s_object_header_datum *)g_object_headers->data)[object_index & 0xffff].type) & k_object_unit_mask)
		{
			long weapon_index = unit_weapon_in_slot(unit_weapon_view_get(object_index),
				unit_weapon_view_get(object_index)->current_weapon_index);

			if (weapon_index != NONE)
				weapon_barrel_set_damaged(weapon_index, barrel_index);
		}
		else if ((1 << ((s_object_header_datum *)g_object_headers->data)[object_index & 0xffff].type) & k_object_weapon_flag)
		{
			weapon_barrel_set_damaged(object_index, barrel_index);
		}
	}

	// Items start a detonation timer and projectiles explode immediately.
	if (permutation->flags & k_damage_stage_detonate)
	{
		if ((1 << ((s_object_header_datum *)g_object_headers->data)[object_index & 0xffff].type) & k_object_item_mask)
			item_start_detonation(object_index);
		else if ((1 << ((s_object_header_datum *)g_object_headers->data)[object_index & 0xffff].type) & k_object_projectile_flag)
			projectile_trigger_explosion(object_index, false, 0.0f);
	}

	// Copy the vehicle restrictions into their own word.
	if ((1 << ((s_object_header_datum *)g_object_headers->data)[object_index & 0xffff].type) & k_object_vehicle_flag)
	{
		s_damage_vehicle *vehicle = (s_damage_vehicle *)DAMAGE_OBJECT(object_index);

		if (permutation->flags & k_damage_stage_vehicle_bit_0)
			word_flags_set(&vehicle->damage_flags, _vehicle_damage_0_bit, true);
		if (permutation->flags & k_damage_stage_vehicle_bit_1)
			word_flags_set(&vehicle->damage_flags, _vehicle_damage_1_bit, true);
		if (permutation->flags & k_damage_stage_vehicle_bit_2)
			word_flags_set(&vehicle->damage_flags, _vehicle_damage_2_bit, true);
		if (permutation->flags & k_damage_stage_vehicle_bit_3)
			word_flags_set(&vehicle->damage_flags, _vehicle_damage_3_bit, true);
		if (permutation->flags & k_damage_stage_reduce_acceleration)
			word_flags_set(&vehicle->damage_flags, _vehicle_reduce_acceleration_bit, true);
		if (permutation->flags & k_damage_stage_halve_acceleration)
			word_flags_set(&vehicle->damage_flags, _vehicle_halve_acceleration_bit, true);
	}

	// Some stages spare the body while riders remain.
	bool destroyed = false;

	if (permutation->flags & k_damage_stage_deplete_if_empty)
	{
		if (damage_object_has_riders(object_index, false, false))
		{
			destroyed = false;
		}
		else
		{
			object->body_vitality = 0.0f;
			object_mark_body_depleted(object_index, owner, true, false);
			destroyed = true;
		}
	}
	else if (permutation->flags & k_damage_stage_spare_campaign_riders)
	{
		if (g_current_game->game_type == _game_state_campaign && damage_object_has_riders(object_index, true, false))
		{
			destroyed = false;
		}
		else
		{
			object->body_vitality = 0.0f;
			object_mark_body_depleted(object_index, owner, true, false);
			destroyed = true;
		}
	}
	if (destroyed)
		bit_vector_set(&accumulator->flags, _damage_result_body_depleted_bit, true);

	// The client hides the object until the host confirms deletion.
	if (permutation->flags & k_damage_stage_delete_object)
	{
		if (g_current_game->simulation_mode == _simulation_distributed_client)
		{
			s_damage_object *current = DAMAGE_OBJECT(object_index);

			bool already_set = bit_vector_test((dword *)current->flags, _object_hidden_bit);

			if (!already_set)
			{
				if (object_root_is_in_clusters(object_index))
					object_relink_attached_lights(object_index, 1, 0, 0, false);
				bit_vector_set((dword *)current->flags, _object_hidden_bit, true);
				object_refresh_cluster_record(object_index);
			}
		}
		else
		{
			bit_vector_set(&accumulator->flags, _damage_result_delete_object_bit, true);
		}
	}

	// Deplete the variant children attached to this object.
	if (permutation->flags & k_damage_stage_deplete_variant_children)
	{
		for (long child_index = object->first_child_object_index; child_index != NONE; )
		{
			s_damage_object *child = DAMAGE_OBJECT(child_index);

			bool is_child = bit_vector_test((dword *)child->flags, _object_permutation_child_bit);

			if (is_child)
				object_mark_body_depleted(child_index, owner, true, false);
			child_index = child->next_object_index;
		}
	}

	// A single named joint takes precedence over a group with the same name.
	long constraint_name = permutation->constraint_name;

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
			long action = permutation->constraint_action;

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
			switch (permutation->constraint_action)
			{
			case _constraint_action_none:
				break;
			case _constraint_break_group:
				damage_select_constraint_group((byte const *)info, (byte const *)permutation,
					object->broken_constraint_mask, (word *)&accumulator->constraints_to_break);
				break;
			case _constraint_loosen_group:
				damage_select_constraint_group((byte const *)info, (byte const *)permutation,
					object->loosened_constraint_mask, (word *)&accumulator->constraints_to_loosen);
				break;
			case _constraint_break_one:
				damage_choose_weighted_constraint((byte const *)info, (byte const *)permutation,
					object->broken_constraint_mask, (word *)&accumulator->constraints_to_break);
				break;
			case _constraint_loosen_one:
				damage_choose_weighted_constraint((byte const *)info, (byte const *)permutation,
					object->loosened_constraint_mask, (word *)&accumulator->constraints_to_loosen);
				break;
			default:
				__assume(0);
			}
		}
	}

	// Force the occupant of the named seat to exit.
	long seat_name = permutation->seat_name;

	if (seat_name && seat_name != NONE && ((1 << object->type) & k_object_unit_mask))
	{
		s_unit_definition *definition = (s_unit_definition *)g_tag_instances[object->tag_index & 0xffff].bytes;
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

	// Destroy the matching child of the model variant.
	long child_name = permutation->child_permutation_name;

	if (child_name != NONE && child_name)
		damage_destroy_permutation_children(object_index, child_name);
}

struct s_ai_scale_source;
bool ai_scale_outgoing_damage(long actor_index, real *damage, s_ai_scale_source const *source);
real game_engine_damage_scale_between_players(long player_index, long other_index);
bool bit_vector_has_bit(const dword *flags, long bit);
struct s_game_allegiance_globals;
struct s_damage_allegiance_view
{
	byte unknown00[0xc4];
	dword peace_bits[k_maximum_game_teams * k_maximum_game_teams / 32];
};
CHECK_OFFSET(s_damage_allegiance_view, peace_bits, 0xc4);
extern s_game_allegiance_globals *g_game_allegiance_globals;

PRIVATE inline real damage_random_range(real lower, real upper)
{
	real random = random_next_real(&g_random_seeds->deterministic_seed, __FILE__, __LINE__);

	return (upper - lower) * random + lower;
}

/* Whether two teams are enemies in a campaign, as game_is_team_hostile tests it there. */
PRIVATE inline bool damage_teams_hostile(short team_a, short team_b)
{
	bool result = true;

	if (team_a >= 0 && team_a < k_maximum_game_teams && team_b >= 0 && team_b < k_maximum_game_teams)
		result = !bit_vector_has_bit(((s_damage_allegiance_view const *)g_game_allegiance_globals)->peace_bits, team_a *
			k_maximum_game_teams + team_b);
	return result;
}

/* Interpolates between minimum and randomly rolled damage, then applies event, actor and game modifiers.
   In campaign, *is_campaign_enemy_attacker marks damage from a team hostile to team 1 that receives the difficulty factor.
   The definition pointer starts at +0x10 in the damage tag. */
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

	// Scale the roll before applying the owner's outgoing damage modifier.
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
				ai_scale_outgoing_damage(owner->actor_index, &damage, (s_ai_scale_source const *)event);

			if (g_current_game->game_type == _game_state_campaign)
			{
				s_damage_object *object = DAMAGE_OBJECT(object_index);

				if (((1 << object->type) & k_object_unit_mask) &&
					(bool)((((s_unit_record *)object)->state_flags >> _unit_require_team_one_damage_bit) & 1) &&
					owner->team != k_campaign_reference_team)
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
			event->in_unknown_radius = false;
	}
	else
	{
		short team = event->owner.team;

		if (team != NONE && g_current_game->game_type == _game_state_campaign && damage_teams_hostile(team,
			k_campaign_reference_team))
		{
			damage = game_get_campaign_modifier(_campaign_enemy_damage) * damage;
			*is_campaign_enemy_attacker = true;
		}
	}
	return damage;
}

void unit_set_reaction_to_damage(long unit_index, dword flags, s_damage_event const *event, s_damage_report const *report);
void creature_controller_on_death(long object_index, word damage_type, long attacker_index);

/* The pragma is there to match the original's code. */
#pragma inline_depth(0)
/* When the damage has depleted a creature's body, starts the countdown to its death, a random time between
   the two bounds of its tag in seconds, and tells its swarm or flock. */
// @retail 0x119280
void creature_on_lethal_damage(long object_index, dword flags, s_damage_report const *report)
{
	s_creature_datum *creature = CREATURE_GET(object_index);
	if (flags & k_damage_result_body_depleted)
	{
		s_creature_definition *tag = (s_creature_definition *)g_tag_instances[creature->definition_index & 0xffff].bytes;

		if ((tag->minimum_death_time > tag->maximum_death_time ? tag->minimum_death_time : tag->maximum_death_time) > 0.0f)
		{
			real maximum_time = tag->maximum_death_time;
			real minimum_time = tag->minimum_death_time;
			real ticks = ((maximum_time - minimum_time) * ((real)((g_random_seeds->deterministic_seed =
				g_random_seeds->deterministic_seed * 0x19660d + 0x3c6ef35f) >> 16) * (1.f / 65535.f)) + minimum_time) *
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
			s_damage_definition *damage_effect_tag = (s_damage_definition *)g_tag_instances[report->definition_index & 0xffff].bytes;
			creature_controller_on_death(object_index, damage_effect_tag->unsigned_category, report->owner.object_index);
		}
	}
}
#pragma inline_depth(255)

/* Fills in the report of the damage to an object, and lets a unit choose its reaction or a dead creature
   start its countdown. The order of the parameters matches the original's code. */
// @retail 0xd9490
void damage_build_object_report(s_damage_event const *event, s_damage_region_accumulator const *accumulator, s_damage_report *report,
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
	report->damage_kind = event->attack_category;

	// Translate the event and accumulated results into the flags sent to clients.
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
	if (*(dword const *)event->flag_bytes & k_damage_outside_blast)
		report->flags |= k_damage_report_outside_blast;
	if (accumulator->flags & k_damage_result_direct_target)
		report->flags |= k_damage_report_direct_target;
	if (accumulator->base_damage > 0.0f)
		report->flags |= k_damage_report_positive_base_damage;

	// Units choose a reaction now. Creatures can start a delayed death.
	if ((1 << object->type) & k_object_unit_mask)
		unit_set_reaction_to_damage(object_index, accumulator->flags, event, report);
	else if ((1 << object->type) & k_object_creature_flag)
		creature_on_lethal_damage(object_index, accumulator->flags, report);
}

long unit_inventory_weapon_index(long unit_index, short equipped_slot_index);
void weapon_drain_battery_on_hit(long weapon_index, long unit_index);
void __stdcall object_apply_impulse(long object_index, long node_index, point3f const *point, vector3f const *impulse,
	vector3f const *linear_velocity_change);
void projectile_apply_impulse(long projectile_index, vector3f const *impulse);
void item_apply_impulse(vector3f const *impulse, long item_index, bool trigger_effect);
void __stdcall biped_apply_damage_impulse(long biped_object_index, vector3f const *impulse);
void creature_apply_impulse(long creature_index, vector3f const *impulse);
struct s_statborg;
s_statborg *game_engine_get_statborg();
void __stdcall game_engine_score_unit_death(void *engine_globals, long object_index, long player_index, word team, byte kind);
void player_hint_on_enemy_kill(long player_index, long object_index, byte kind);
void __stdcall unit_on_damaged(long unit_index, s_damage_report const *report);
void simulation_event_send_damage_aftermath(long object_index, s_damage_report const *report);

/* Records recent damage, applies impulses, scores deaths, triggers unit reactions and sends the report.
   Some melee kills drain the equipped weapon. The campaign melee recharge modifier
   gives an armed player one shield for another kind of melee kill, up to triple strength. */
// @retail 0xd9640
void damage_apply_aftermath(s_damage_report const *report, long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_object_definition *object_definition = (s_object_definition *)g_tag_instances[object->tag_index & 0xffff].bytes;
	s_damage_definition *definition = (s_damage_definition *)g_tag_instances[report->definition_index & 0xffff].bytes;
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
				((s_unit_record *)DAMAGE_OBJECT(report->owner.object_index))->current_weapon_index);

			if (weapon_index != NONE)
			{
				byte kind = report->damage_kind & k_damage_reporting_mask;

				if (kind == _damage_melee_14)
				{
					weapon_drain_battery_on_hit(weapon_index, object_index);
				}
				else if (owner->player_index != NONE && g_current_game->game_type == _game_state_campaign &&
					g_campaign_modifiers_active[_campaign_modifier_melee_recharge] && kind == _damage_melee_3)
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

	// Only the original target receives the physical impulse.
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
				bool large = report->scale > k_large_item_hit_threshold && (definition->hit_rules & k_hit_rule_penetrate_protection);
				vector3f impulse;
				vector3f lifted_impulse;
				vector3f thrown_impulse;

				// Keep the direct impulse and build two progressively higher throws.
				impulse.i = direction.i * scale;
				impulse.j = direction.j * scale;
				impulse.k = direction.k * scale;
				if (g_current_game->game_type == _game_state_campaign &&
					g_campaign_modifiers_active[_campaign_modifier_stronger_impulses])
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

				// Units, machines, crates and creatures ignore small pushes.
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
						item_apply_impulse(&thrown_impulse, object_index, large);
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

	// Score the death once on the host and update the attacker's hints.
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
	k_maximum_damage_markers = 32
};

/* Splits a fresh damage roll among markers in range whose cones contain the origin, weighted by distance
   falloff. A target radius reduces the distance used for the falloff.
   The damage argument only passes through recursive calls for vulnerable variant children. */
// @retail 0xd82e0
void __stdcall damage_distribute_across_markers(s_damage_event *event, real damage, long object_index,
	s_damage_region_accumulator *accumulator)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_object_definition *object_definition = (s_object_definition *)g_tag_instances[object->tag_index & 0xffff].bytes;
	s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);
	s_damage_definition *blast = (s_damage_definition *)g_tag_instances[event->definition_index & 0xffff].bytes;
	s_damage_effect_definition *definition = &((s_damage_effect_tag *)blast)->definition;

	if (info && object_definition->model_tag_index != NONE)
	{
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[object_definition->model_tag_index & 0xffff].bytes;
		long marker_count = 0;
		byte marker_indices[k_maximum_damage_markers];
		real marker_scales[k_maximum_damage_markers];

		// Collect the targets that face the blast and record their distance weights.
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
				if (blast->maximum_radius >= distance &&
					entry->maximum_angle > acos(marker.matrix.forward.k * direction.k +
						marker.matrix.forward.j * direction.j + marker.matrix.forward.i * direction.i))
				{
					real range = blast->maximum_radius - blast->minimum_radius;
					real scale;

					if (range > 0.0f)
						scale = 1.0f - (distance - blast->minimum_radius) / range;
					else
						scale = 1.0f;
					scale = PIN(scale, 0.0f, 1.0f);
					marker_indices[marker_count] = (byte)i;
					marker_scales[marker_count] = scale;
					marker_count++;
				}
			}
		}

		// Roll once for this object and apply the material's armor factors.
		if (marker_count > 0)
		{
			bool is_campaign_enemy_attacker = false;
			real amount = damage_calculate_base_amount(event, (byte const *)definition, object_index, &is_campaign_enemy_attacker);

			if (global_material_get(event->material_index.m_index))
			{
				amount = damage_get_armor_multiplier(definition->damage_group, definition->damage_group_b,
					((s_damage_material *)global_material_get_by_index(event->material_index))->armor,
					((s_damage_material *)global_material_get_by_index(event->material_index))->armor_b) * amount;
			}
			if (amount > 0.0f)
			{
				real total = 0.0f;
				real maximum_body = object_body_capacity(object_index, is_campaign_enemy_attacker);
				real scale = (maximum_body > 0.0f ? 1.0f / maximum_body : 0.0f) * amount;
				long i;

				// Divide the roll in proportion to the weights of the surviving targets.
				for (i = 0; i < marker_count; i++)
					total += marker_scales[i];
				for (i = 0; i < marker_count; i++)
				{
					s_model_target *entry = (s_model_target *)((byte *)model->targets + marker_indices[i] * sizeof(s_model_target));
					real share = 0.0f;

					if (total > k_real_epsilon)
						share = marker_scales[i] / total * scale;

					if (entry->damage_region_index >= 0 && entry->damage_region_index < info->region_count)
					{
						damage_advance_region_level(info, object_index, &event->owner, entry->damage_region_index,
							share / info->regions[entry->damage_region_index].vitality, accumulator);
					}
				}
			}
		}
	}

	// Each vulnerable variant child gets its own roll and report.
	for (long child_index = object->first_child_object_index; child_index != NONE; )
	{
		s_damage_object *child = DAMAGE_OBJECT(child_index);

		if (TEST_FIELD_BIT(child->object_flags.permutation_child) && !TEST_FIELD_BIT(child->damage_flags.is_invulnerable))
		{
			s_damage_region_accumulator child_accumulator;
			s_damage_report report;

			memset(&child_accumulator, 0, sizeof(child_accumulator));
			damage_distribute_across_markers(event, damage, child_index, &child_accumulator);
			damage_build_object_report(event, &child_accumulator, &report, child_index);
			if (g_current_game->simulation_mode == _simulation_distributed_client)
				report.flags &= ~k_damage_report_body_depleted;
			damage_apply_aftermath(&report, child_index);
			if ((child_accumulator.flags & k_damage_result_delete_object) &&
				g_current_game->simulation_mode != _simulation_distributed_client)
				object_request_deletion(child_index);
		}
		child_index = child->next_object_index;
	}
}

bool __stdcall unit_is_facing_along_direction(long object_index, vector3f const *direction);
void __stdcall damage_propagate_to_riders(s_damage_event const *event, long vehicle_index);
void player_shot_log_credit_hit(long player_index, short identifier, long other_player_index);

enum
{
	k_maximum_damage_parents = 16
};

/* Direct hits visit carriers from the root down, passing on the remaining damage. Blasts, explicit kill
   requests and hits passed to riders skip carriers. Each object gets its own damage report.
   The hit node and model entry indices refer to the original target and may be NONE. */
// @retail 0xd7b80
void __stdcall damage_apply_to_object(s_damage_event *event, long object_index, short node_index, short hit_region_index,
	short region_entry_index,
	vector3f const *impact_normal)
{
	bool allow_parent_body_damage = true;
	bool allow_parent_shield_damage = true;
	bool is_campaign_enemy_attacker = false;
	s_damage_effect_tag *tag = (s_damage_effect_tag *)g_tag_instances[event->definition_index & 0xffff].bytes;
	s_damage_effect_definition *definition = &tag->definition;
	real amount = damage_calculate_base_amount(event, (byte const *)&tag->definition, object_index, &is_campaign_enemy_attacker);
	real damage = amount;
	long objects[k_maximum_damage_parents];
	long object_count = 0;
	bool recorded_vitality = false;

	// Only direct hits walk the chain from the target to its outermost carrier.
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
		s_object_definition *object_definition = (s_object_definition *)g_tag_instances[object->tag_index & 0xffff].bytes;
		s_damage_region_accumulator accumulator;

		memset(&accumulator, 0, sizeof(accumulator));
		accumulator.base_damage = amount;
		accumulator.damage = damage;
		accumulator.reaction_animation_index = NONE;
		if (i == 0)
			accumulator.flags |= k_damage_result_direct_target;

		// Consume the shot identifier at the first player hit.
		if (event->shot_identifier != NONE && event->owner.player_index != NONE && ((1 << object->type) & k_object_unit_mask) &&
			object->player_index != NONE)
		{
			player_shot_log_credit_hit(event->owner.player_index, event->shot_identifier, object->player_index);
			event->shot_identifier = NONE;
		}

		if (info && object_definition->model_tag_index != NONE)
		{
			s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[object_definition->model_tag_index & 0xffff].bytes;
			bool unshielded_region = false;

			// The node selects the reaction. Only the original target has a hit material.
			accumulator.vitality_settings = info;
			if (node_index >= 0 && node_index < info->node_count)
				accumulator.reaction_animation_index =
					((s_damage_node *)(info->nodes + node_index * (long)sizeof(s_damage_node)))->reaction_animation_index;
			if (current_index == object_index)
			{
				if (region_entry_index == NONE)
				{
					event->material_index.m_index = info->default_material_index;
				}
				else
				{
					s_model_material *entry = (s_model_material *)((byte *)model->materials + region_entry_index *
						sizeof(s_model_material));

					event->material_index.m_index = entry->material_index;
					accumulator.region_entry = entry;
				}
			}
			else if (event->flags & k_damage_blast)
			{
				event->material_index.m_index = info->default_material_index;
			}

			if (i == 0)
			{
				accumulator.hit_region_index = hit_region_index;
				accumulator.hit_node_index = node_index;
				accumulator.impact_normal = (long)impact_normal;
			}
			else
			{
				accumulator.hit_region_index = NONE;
				accumulator.hit_node_index = NONE;
				accumulator.impact_normal = 0;
			}

			// An unshielded region can take a hit through a full shield.
			long region_index = accumulator.region_entry ? accumulator.region_entry->damage_region_index :
				info->default_region_index;

			if (region_index >= 0 && region_index < info->region_count &&
				(info->regions[region_index].flags & k_damage_region_unshielded))
				unshielded_region = true;

			if (damage == 0.0f && i == 0 && object->shield_vitality > 0.0f && !unshielded_region)
			{
				event->material_index = info->shield_material;
				event->remaining_vitality = object->shield_vitality;
			}

			// Record damage credit even for hits that only produce feedback.
			if (damage > 0.0f || event->in_unknown_radius || event->feedback_scale > 0.0f)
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

				// A hit from behind can kill an unprotected target immediately.
				if (i == 0 && object->parent_object_index == NONE && !(event->flags & k_damage_passed_to_rider) &&
					definition->side_effect == _damage_side_effect_kill_from_behind &&
						unit_is_facing_along_direction(current_index, &event->direction) &&
					!TEST_FIELD_BIT(object->damage_flags.is_invulnerable))
				{
					if (!((1 << ((s_object_header_datum *)g_object_headers->data)[current_index & 0xffff].type) & k_object_unit_mask) ||
						game_is_team_hostile(event->owner.team, DAMAGE_OBJECT(current_index)->team))
					{
						kill = true;
						*(byte *)&event->attack_category = (*(byte *)&event->attack_category & k_damage_reporting_mask) | k_damage_from_behind_or_attachment;
					}
				}

				// Scale the remainder for a seated target before testing for an outright kill.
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

				// Let eligible shields absorb damage before passing the hit to riders and the body.
				if (!(event->flags & k_damage_skip_shield) && !(definition->flags & k_hit_rule_skip_shield) &&
					(!unshielded_region || event->in_unknown_radius) &&
					object->maximum_shield_vitality > 0.0f)
				{
					if (i == 0 || allow_parent_shield_damage && (info->flags & k_damage_info_shield_covers_children))
						damage_apply_to_shield(current_index, definition, event, &accumulator);
				}

				if (g_current_game->simulation_mode != _simulation_distributed_client &&
					((1 << ((s_object_header_datum *)g_object_headers->data)[current_index & 0xffff].type) & k_object_vehicle_flag) && i == 0 &&
					accumulator.vitality_settings && (!(event->flags & k_damage_to_projectile_host) ||
						(info->flags & k_damage_info_attached_shot_hits_riders)))
				{
					damage_propagate_to_riders(event, current_index);
				}

				if (!(definition->flags & k_hit_rule_skip_body) && (i == 0 || allow_parent_body_damage &&
					(accumulator.vitality_settings->flags & k_damage_info_body_covers_children)))
				{
					if ((event->flags & k_damage_blast) || (event->flags & k_damage_collision))
						damage_distribute_across_markers(event, accumulator.damage, current_index, &accumulator);
					damage_apply_to_body(current_index, definition, event, &accumulator);
				}

				// Keep the material and vitality of the first object to take damage.
				if (!recorded_vitality &&
					(accumulator.shield_damage > k_real_epsilon || accumulator.unknown24 > k_real_epsilon ||
						accumulator.body_damage > k_real_epsilon))
				{
					if (accumulator.shield_damage > MAX(accumulator.body_damage, accumulator.unknown24))
					{
						event->material_index = accumulator.vitality_settings->shield_material;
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

		// Apply joint changes, deliver the report and pass the remainder down the chain.
		if (object->havok_component_index != NONE && (accumulator.constraints_to_break || accumulator.constraints_to_loosen))
			damage_apply_constraint_changes(object_index, accumulator.constraints_to_break, accumulator.constraints_to_loosen);

		s_damage_report report;

		damage_build_object_report(event, &accumulator, &report, current_index);
		if (g_current_game->simulation_mode == _simulation_distributed_client)
			report.flags &= ~k_damage_report_body_depleted;
		damage_apply_aftermath(&report, current_index);
		if ((accumulator.flags & k_damage_result_delete_object) && g_current_game->simulation_mode != _simulation_distributed_client)
			object_request_deletion(current_index);
		damage = accumulator.damage;
	}
}

/* A vehicle hit uses the outer seat multiplier at the exact radius. One event copy serves
   successive riders, so changes from one hit carry over to the next.
   Attached vehicles inherit the event copy as left by the last rider. */
// @retail 0xdb210
void __stdcall damage_propagate_to_riders(s_damage_event const *event, long vehicle_index)
{
	s_damage_definition *definition = (s_damage_definition *)g_tag_instances[event->definition_index & 0xffff].bytes;
	s_damage_object *vehicle = DAMAGE_OBJECT(vehicle_index);
	s_damage_info *info = (s_damage_info *)object_get_damage_info(vehicle_index);
	s_unit_definition *parent_unit_tag = (s_unit_definition *)g_tag_instances[vehicle->tag_index & 0xffff].bytes;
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

		s_unit_seat_definition *seat = (s_unit_seat_definition *)((byte *)parent_unit_tag->unit.seats.address +
			unit->parent_seat_index * (long)sizeof(s_unit_seat_definition));

		// Match the occupied seat by label, then choose its multiplier by distance.
		for (long i = 0; i < info->seat_count; i++)
		{
			byte *entry = (byte *)info->seats + i * (long)sizeof(s_damage_seat);

			if (((s_damage_seat *)entry)->label == seat->label)
			{
				real radius = ((s_damage_seat *)entry)->radius;
				real scale;

				// Keep the multiplier loads relative to the byte pointer so the compiler preserves their order.
				if (radius * radius > distance_squared)
					scale = *(real *)(entry + offsetof(s_damage_seat, inner_multiplier)) * definition->inner_rider_multiplier;
				else
					scale = *(real *)(entry + offsetof(s_damage_seat, outer_multiplier)) * definition->outer_rider_multiplier;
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
		child_index = child->next_object_index;
	}
}

/* Makes the objects of an object list, and the attached objects of their model variants, invulnerable or lets
   them take damage again. */
// @retail 0xd87e0
void object_list_set_damage_enabled(long list_index, bool can_take_damage)
{
	long reference_index;
	long object_index = list_index;

	if (list_index != NONE)
	{
		reference_index = ((s_script_object_list *)g_object_list_headers->data)[list_index & 0xffff].first_reference_index;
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

			if (TEST_FIELD_BIT(child->object_flags.permutation_child))
			{
				if (!can_take_damage)
					child->damage_flags.is_invulnerable = true;
				else
					child->damage_flags.is_invulnerable = false;
			}
			child_index = child->next_object_index;
		}
		object_index = script_list_advance_reference(&reference_index);
	}
}

/* Counts the damage markers of a name that the model lists but that can no longer be found on the object,
   which shows how many parts of it are gone. The attached objects of the model variant count too. */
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
			if (object && (object_index == index || TEST_FIELD_BIT(object->object_flags.permutation_child)))
			{
				long model_index = ((s_object_definition *)g_tag_instances[object->tag_index & 0xffff].bytes)->model_tag_index;

				if (model_index != NONE)
				{
					s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & 0xffff].bytes;
					long marker_count = model->target_count;

					for (long i = 0; i < marker_count; i++)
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
			index = object->next_object_index;
	}
	return missing_count;
}

/* Damages the region of a name, for scripts. damage is a share of the region's vitality. */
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
				s_damage_region_accumulator accumulator;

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

bool unit_is_playing_death_animation(long unit_index);
void camera_start_fall_observer(long unit_index);

/* Replays a death reported by the host using the default kill tag. The report counts a full body
   and shield of damage. A fast fall can start the player's fall camera. An existing death animation
   suppresses the new reaction. The statement order matches the original's code. */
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
					camera_start_fall_observer(object_index);
				}
			}

			object_mark_shield_depleted(object_index);
			object->body_vitality = 0.0f;
			object_mark_body_depleted(object_index, g_damage_owner_none, true, false);

			s_damage_event event;
			s_damage_region_accumulator accumulator;
			s_damage_report report;

			damage_event_initialize(&event, damage_globals->default_kill_damage_index);
			memset(&accumulator, 0, sizeof(accumulator));
			event.scale = 1.0f;
			event.flags |= k_damage_kill_outright;
			accumulator.shield_damage = 1.0f;
			accumulator.body_damage = 1.0f;
			accumulator.reaction_animation_index = NONE;
			accumulator.flags = (k_damage_result_body_depleted | k_damage_result_shield_depleted | k_damage_result_killed_outright);
			accumulator.base_damage = 3.4028235e38f;
			damage_build_object_report(&event, &accumulator, &report, object_index);
			if (playing_death_animation)
				report.reaction_type = _unit_reaction_none;
			damage_apply_aftermath(&report, object_index);
		}
	}
}

struct s_collision_test_result
{
	byte unknown00[8];
	point3f point;
	byte unknown14[0x24 - 0x14];
	short surface_type_index;
	byte unknown26[0x5c - 0x26];
};

bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_test_result *result);
vector3f *vector3f_get_any_perpendicular(vector3f const *vector, vector3f *perpendicular);
/* Tests cover between the blast origin and the target point. For units with ray_spread above 0.0001,
   all four rays must be blocked. Each starts up to ray_spread units to one side of the origin, stopping
   at intervening geometry. Other cases use one ray from the origin. */
// @retail 0xd6f90
bool damage_path_is_blocked(long object_index, point3f const *point, s_damage_event const *event)
{
	s_damage_definition *definition = (s_damage_definition *)g_tag_instances[event->definition_index & 0xffff].bytes;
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
			collision.surface_type_index = NONE;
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

			collision_trace_line(k_collision_damage_mask, &event->origin, &offset, damage_object_root(object_index),
				event->ignored_object_index,
				&collision);

			point3f start = collision.point;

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
		collision.surface_type_index = NONE;
		return collision_test_points((k_collision_damage_mask | k_collision_any_hit_flag), &event->origin, point,
			object_get_root(object_index), event->ignored_object_index,
			&collision);
	}
}

// A broken constraint no longer connects its two regions.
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
			s_damage_constraint *section = &info->constraints[i];

			if (section->index == constraint_index && section->type == constraint_type)
			{
				result = (object->broken_constraint_mask & (1 << i)) != 0;
				break;
			}
		}
	}
	return result;
}

// The same for a constraint that is loosened: it no longer makes one rigid body of the parts that it joins.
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
			s_damage_constraint *section = &info->constraints[i];

			if (section->index == constraint_index && section->type == constraint_type)
			{
				result = (object->loosened_constraint_mask & (1 << i)) != 0;
				break;
			}
		}
	}
	return result;
}

/* Clears an object's damage flags and restores those of its regions that can be. The vitality stays as it is,
   and a network client does nothing. */
// @retail 0xdb5c0
void object_restore_damage_state(long object_index)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		s_damage_object *object = DAMAGE_OBJECT(object_index);
		s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);

		*(word *)&object->damage_flags = 0;
		if (info)
		{
			s_object_region_state *states = (s_object_region_state *)((byte *)object + object->region_states_offset);

			for (long i = 0; i < info->region_count; i++)
			{
				s_damage_info_region *region = &info->regions[i];

				if (region->flags & k_damage_region_restorable)
				{
					states[i].destroyed_permutations = 0;
					if (region->restored_part_index != NONE)
						object_region_change_damage_state(object_index, region->restored_part_index, 0, true);
				}
			}
		}
	}
}

/* When a living unit leaves and no biped remains, cancel the vehicle's deferred death and raise its
   body vitality to at least 0.25. Only the departing unit's region damage levels are cleared. */
// @retail 0xdb670
void damage_on_vehicle_exit(long object_index, long vehicle_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);

	if (!TEST_FIELD_BIT(object->damage_flags.body_depleted))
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

			s_object_region_state *state = (s_object_region_state *)((byte *)object + object->region_states_offset);

			for (long i = (dword)(long)object->region_states_size / sizeof(s_object_region_state); i > 0; i--, state++)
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

/* Replays the warning effect during a stage delay, or the destruction itself when the host
   reports that the stage has taken effect. */
// @retail 0xdb760
void damage_apply_remote_permutation(long region_index, long object_index, long permutation_index, long mode)
{
	s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);

	if (info)
	{
		s_damage_owner owner = { 0 };

		owner.object_index = NONE;
		owner.player_index = NONE;
		owner.team = NONE;
		if (mode == _damage_delay_effect_only)
		{
			s_damage_info_permutation *permutation = &info->regions[region_index].permutations[permutation_index];

			damage_start_permutation_effect(object_index, permutation->delay_effect_marker, permutation->effect_index, &owner,
				(permutation->flags >> _damage_stage_unattached_effect_bit) & 1);
		}
		else
		{
			s_damage_region_accumulator accumulator = { 0 };

			damage_destroy_region_permutation(permutation_index, info, object_index, &owner, region_index, &accumulator);
		}
	}
}

real game_engine_get_maximum_shield(long player_index, long mode);
void new_hud_lower_shown_shield(long player_index, real amount);
bool game_is_distributed_client();

/* Advances delayed stages, kill requests, recharge and damage decay by one tick. Returns whether
   updates should continue. Actor settings can override the recharge rates and damage decay
   times in the model. */
// @retail 0xd5de0
bool object_advance_timers(long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);
	bool changed = false;

	// Melee recharge keeps normal player recharge stunned in campaign.
	if (((1 << object->type) & k_object_unit_mask) && g_current_game->game_type == _game_state_campaign &&
		g_campaign_modifiers_active[_campaign_modifier_melee_recharge] && object->player_index != NONE)
		object->shield_stun_ticks = k_melee_recharge_stun_ticks;
	if (info)
	{
		s_character_vitality_settings *settings = NULL;

		// Complete delayed destruction only if the stage can still change the model.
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
					changed = true;
					state->pending = pending;
					if (!(pending & k_pending_ticks_mask))
					{
						s_damage_object *current = DAMAGE_OBJECT(object_index);
						s_damage_owner owner;

						owner.object_index = current->owner_object_index;
						owner.player_index = current->owner_player_index;
						owner.team = current->owner_team;

						if (damage_permutation_can_advance_state(i, pending & k_pending_stage_mask, info, object_index))
						{
							s_damage_region_accumulator accumulator;

							memset(&accumulator, 0, sizeof(accumulator));
							damage_destroy_region_permutation(pending & k_pending_stage_mask, info, object_index, &owner, i,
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
			settings = (s_character_vitality_settings *)character_vitality_settings_get(((s_actor_view *)g_actors->data)[object->actor_index & 0xffff].character_index);

		// Resolve deaths waiting for a rider and consume pending kill requests.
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
		long game_type = g_current_game->game_type;
		real maximum_shield = 1.0f;

		if (game_type == _game_state_multiplayer && ((1 << object->type) & k_object_unit_mask) && object->player_index != NONE)
			maximum_shield = game_engine_get_maximum_shield(object->player_index, k_player_shield_limit);

		if (!TEST_FIELD_BIT(object->damage_flags.body_depleted) && object->maximum_shield_vitality > 0.0f)
		{
			// Overcharge adds one full shield per second up to three. Multiplayer drains two in 90 seconds.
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
					changed = true;
				}
			}
			else if (object->shield_vitality > maximum_shield && game_type == _game_state_multiplayer)
			{
				long player_index = unit_get_player_index(object_index);
				real drain = k_overcharge_gain / (g_game_time_globals->ticks_per_second * k_overcharge_drain_seconds);
				real excess;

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
				simulation_object_mark_changed(object_index, k_shield_changed);
				changed = true;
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
					bool overcharged = object->shield_vitality > maximum_shield;

					if (overcharged)
					{
						object->shield_vitality = maximum_shield;
						word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_recharging_bit, false);
						word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_damaged_bit, false);
					}
					else
					{
						changed = true;
					}
				}
				else
				{
					if (!game_is_distributed_client() && stun_ticks != k_permanent_shield_stun)
					{
						object->shield_stun_ticks = stun_ticks - 1;
						changed = true;
					}
					word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_recharging_bit, false);
				}
				simulation_object_mark_changed(object_index, k_shield_changed);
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
						changed = true;
					}
				}
				else if (stun_ticks != 0 && !game_is_distributed_client())
				{
					object->body_stun_ticks = stun_ticks - 1;
					changed = true;
				}
				simulation_object_mark_changed(object_index, k_body_changed);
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
							changed = true;
						}
					}
					else
					{
						states[i].damage_level_ticks--;
						changed = true;
					}
				}
			}
		}

		// Recent and lingering damage keep the object active until both fade.
		bool body_depleted = TEST_FIELD_BIT(object->damage_flags.body_depleted);

		changed |= damage_decay_recent_amounts(body_depleted, &object->recent_body_damage, &object->lingering_body_damage,
			(char *)&object->body_damage_ticks, (byte const *)settings);
		if (TEST_FIELD_BIT(object->damage_flags.overrides_shield_damage_decay))
		{
			if ((char)object->shield_damage_ticks > 0)
			{
				object->shield_damage_ticks--;
				object->recent_shield_damage = object->lingering_shield_damage + object->recent_shield_damage;
			}
			changed = true;
		}
		else
		{
			bool shield_depleted = TEST_FIELD_BIT(object->damage_flags.shield_depleted);

			changed |= damage_decay_recent_amounts(shield_depleted, &object->recent_shield_damage,
				&object->lingering_shield_damage, (char *)&object->shield_damage_ticks, (byte const *)settings);
		}
	}
	return changed;
}

enum
{
	k_maximum_bodies_per_node = 64,
	k_maximum_physics_node_lists = 256,
	k_no_physics_node_rank = 0x7fffffff,
	k_no_constraint_node = 0xffff,
	k_maximum_saved_nodes = 64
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

// The final list holds the physics bodies without a node.
struct s_physics_node_body_list
{
	byte body_indices[k_maximum_bodies_per_node];
	long count;
};

struct s_physics_node_body_lists
{
	long count;
	s_physics_node_body_list lists[k_maximum_physics_node_lists];
	s_physics_node_body_list unlisted;
};

s_physics_node_body_lists *physics_model_build_node_body_lists(s_physics_node_body_lists *lists, long object_index,
	bool include_inactive_bodies);

long model_get_region_at(long model_index, long index);

PRIVATE inline long damage_section_list_size(s_physics_node_body_lists *lists, long list_index)
{
	return list_index == NONE ? lists->unlisted.count : lists->lists[list_index].count;
}

PRIVATE inline long damage_section_list_entry(s_physics_node_body_lists *lists, long list_index, long entry_index)
{
	return list_index == NONE ? (char)lists->unlisted.body_indices[entry_index] : (char)lists->lists[list_index].body_indices[entry_index];
}

/* Returns the region of a model for the number of a region in the physics model, as
   model_get_region_at does. Written out here to match the original's code. */
PRIVATE inline long damage_find_model_region(long model_index, short physics_region)
{
	s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & 0xffff].bytes;
	long result = NONE;

	for (long i = 0; i < model->region_count; i++)
	{
		if ((short)model->region_mappings[i].physics_region_index == physics_region)
		{
			result = i;
			break;
		}
	}
	return result;
}

/* Start with one region and follow intact constraints until no further region can be reached. */
// @retail 0xdb810
dword damage_get_connected_regions(long object_index, long region_index)
{
	s_object_definition *object_definition = (s_object_definition *)g_tag_instances[DAMAGE_OBJECT(object_index)->tag_index & 0xffff].bytes;
	dword region_mask = 1 << region_index;
	long model_index = object_definition->model_tag_index;

	if (model_index != NONE)
	{
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & 0xffff].bytes;

		if (model->physics_model_index != NONE)
		{
			s_physics_node_body_lists lists;
			byte *physics;
			bool changed;

			// Group the physics bodies by node, including bodies in inactive permutations.
			physics_model_build_node_body_lists(&lists, object_index, true);
			physics = g_tag_instances[model->physics_model_index & 0xffff].bytes;
			region_mask |= 1 << region_index;

			// Repeat the walk because a later joint can make an earlier one reachable.
			do
			{
				s_physics_constraint_iterator iterator;

				changed = false;
				iterator.physics = g_tag_instances[model->physics_model_index & 0xffff].bytes;
				physics_model_constraint_iterator_begin(&iterator);
				for (;;)
				{
					long element_size;
					byte *constraint = physics_model_constraint_iterator_get_element(&iterator, &element_size);

					if (!constraint)
						break;
					if (!damage_constraint_is_broken(object_index, iterator.type, iterator.index))
					{
						word list_a = ((s_damage_joint *)constraint)->node_a;
						if (list_a != k_no_constraint_node)
						{
							word list_b = ((s_damage_joint *)constraint)->node_b;

							if ((short)list_b != NONE)
							{
								// A node can contain several bodies with different model regions.
								for (long i = 0; i < damage_section_list_size(&lists, (short)list_a); i++)
								{
									for (long j = 0; j < damage_section_list_size(&lists, (short)list_b); j++)
									{
										long section_a = damage_section_list_entry(&lists, (short)list_a, i);
										long section_b = damage_section_list_entry(&lists, (short)list_b, j);

										if (section_a != NONE && section_b != NONE)
										{
											byte *rows = (byte *)((s_shape_block_table *)physics)->rigid_bodies;
											s_physics_rigid_body *row_a = (s_physics_rigid_body *)(rows + section_a *
												(long)sizeof(s_physics_rigid_body));
											s_physics_rigid_body *row_b = (s_physics_rigid_body *)(rows + section_b *
												(long)sizeof(s_physics_rigid_body));
											long region_a = damage_find_model_region(object_definition->model_tag_index,
												row_a->region);
											long region_b = damage_find_model_region(object_definition->model_tag_index,
												row_b->region);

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

// The loop steps from the nodes member of one component body to the next.
struct s_damage_body_nodes
{
	char *indices;
	long count;
};
CHECK_OFFSET(s_havok_component_rigid_body, nodes, 0x48);
CHECK_OFFSET(s_havok_component_rigid_body, node_count, 0x4c);
CHECK_OFFSET(s_damage_body_nodes, count, 4);

/* Chooses the model region of the lowest numbered physics node among the component's rigid bodies.
   This region stays with the object. Returns k_no_physics_node_rank if no node is visited, or NONE for no mapping. */
// @retail 0xdbb40
long damage_find_physics_root_region(long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	long result = k_no_physics_node_rank;
	long lowest_rank = k_no_physics_node_rank;
	/* Written this way to match the original's code. */
	byte *pointer = g_tag_instances[object->tag_index & 0xffff].bytes;
	byte *const &kept = pointer;
	long model_index = ((s_object_definition *)kept)->model_tag_index;

	if (model_index != NONE && object->havok_component_index != NONE)
	{
		long physics_index = ((s_model_tag_view *)g_tag_instances[model_index & 0xffff].bytes)->physics_model_index;

		if (physics_index != NONE)
		{
			byte *physics = g_tag_instances[physics_index & 0xffff].bytes;
			s_havok_component *component = (s_havok_component *)(g_havok_components->data +
				(object->havok_component_index & 0xffff) * (long)sizeof(s_havok_component));
			long rigid_body_count = component->rigid_bodies.size;

			// Each component body can represent several bodies from the physics model.
			if (rigid_body_count > 0)
			{
				byte *body_nodes = (byte *)&component->rigid_bodies.data->nodes;

				for (long i = rigid_body_count; i > 0; i--, body_nodes += (long)sizeof(s_havok_component_rigid_body))
				{
					long body_count = ((s_damage_body_nodes *)body_nodes)->count;
					long j = 0;

					if (body_count > 0)
					{
						byte *rows = (byte *)((s_shape_block_table *)physics)->rigid_bodies;
						char *body_indices = ((s_damage_body_nodes *)body_nodes)->indices;

						do
						{
							s_physics_rigid_body *row = (s_physics_rigid_body *)(rows + body_indices[j] *
								(long)sizeof(s_physics_rigid_body));
							long node_index = row->node_index;

							if (node_index < lowest_rank)
							{
								lowest_rank = node_index;
								result = model_get_region_at(model_index, row->region);
							}
						} while (++j < body_count);
					}
				}
			}
		}
	}
	return result;
}

/* Each bit in valid identifies a node with a saved transform and velocities. */
struct s_havok_node_states
{
	dword valid[k_maximum_saved_nodes / 32];
	transform4x3f matrices[k_maximum_saved_nodes];
	vector3f linear_velocities[k_maximum_saved_nodes];
	vector3f angular_velocities[k_maximum_saved_nodes];
};

void havok_component_node_states_get(s_havok_component *component, s_havok_node_states *states);
void havok_component_node_states_set(s_havok_component *component, s_havok_node_states const *states);
void object_placement_set_defaults(void *placement, long tag_index, long object_index, s_effect_owner const *owner);
point3f *object_get_world_position(long object_index, point3f *result);
long __stdcall object_new_from_placement(void *creation);
void __stdcall havok_object_rebuild_component(long object_index, dword flags);
extern s_record_pool *g_havok_components;

/* The settings for a new object, which object_placement_set_defaults fills in and object_new_from_placement
   reads. region_mask has the model regions to leave out; break_mask and loosen_mask are the constraints
   that are broken and loosened from the start. */
struct s_damage_object_creation
{
	byte unknown00[0x1c];
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear_velocity;
	vector3f angular_velocity;
	byte unknown58[0xac - 0x58];
	dword region_mask;
	word break_mask;
	word loosen_mask;
	byte unknownb4[4];
	bool has_location;
	byte unknownb9[3];
	long leaf_index;
	long cluster_and_bsp_indices;
};

/* Record broken and loosened constraints before rebuilding physics.
   Breaking constraints removes regions disconnected from the root. With a crate tag, each detached group
   can become an object with the original position and motion. The volatile read matches the original. */
// @retail 0xdbc80
void __stdcall damage_apply_constraint_changes(long object_index, short break_mask, short loosen_mask)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_object_definition *object_definition = (s_object_definition *)g_tag_instances[object->tag_index & 0xffff].bytes;
	s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);

	// Update both masks before testing which regions still connect to the root.
	if (info)
	{
		long section_count = info->joint_count;

		for (long i = 0; i < section_count; i++)
		{
			if ((1 << i) & (word)break_mask)
				object->broken_constraint_mask |= 1 << i;
			if ((1 << i) & *(word const volatile *)&loosen_mask)
				object->loosened_constraint_mask |= 1 << i;
		}
	}

	dword attached_regions = damage_get_connected_regions(object_index, damage_find_physics_root_region(object_index));

	if (object_definition->model_tag_index != NONE && object->havok_component_index != NONE)
	{
		s_havok_component *component = (s_havok_component *)(g_havok_components->data +
			(object->havok_component_index & 0xffff) * (long)sizeof(s_havok_component));
		s_havok_node_states states;

		// Keep the node poses and velocities across the physics rebuild.
		havok_component_node_states_get(component, &states);
		if (break_mask)
		{
			char *region_states;
			long region_count;
			long region_records;
			long i;
			long detached_regions = 0;

			object_get_region_arrays(object_index, &region_count, (byte **)&region_states, NULL, &region_records);

			// Clear the visible permutation and its effect for each detached region.
			for (i = 0; i < region_count; i++)
			{
				if (region_states[i] != NONE)
				{
					if (!(attached_regions & (1 << i)))
					{
						s_damage_region_choice *region = &((s_damage_region_choice *)region_records)[i];

						region_states[i] = NONE;
						region->permutation_index = NONE;
						region->damage_state = 0;
						region->state_flags = 0;
						region->effect_index = NONE;
						detached_regions |= 1 << i;
					}
				}
			}

			// Make one crate for each group still connected by intact joints.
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

					// Give the piece the original motion and hide every region outside its group.
					object_placement_set_defaults(&creation, object_definition->crate_object.tag_index, object_index, 0);
					creation.leaf_index = ((s_object_common_datum *)object)->leaf_index;
					creation.cluster_and_bsp_indices = ((s_object_common_datum *)object)->cluster_and_bsp;
					creation.has_location = true;
					object_get_world_position(object_index, &creation.position);
					creation.up = ((s_object_common_datum *)object)->up;
					creation.forward = ((s_object_common_datum *)object)->forward;
					object_root_read_velocities(object_index, &creation.linear_velocity, &creation.angular_velocity);
					creation.region_mask = ~piece_regions;
					creation.break_mask = object->broken_constraint_mask;
					creation.loosen_mask = object->loosened_constraint_mask;

					long piece_index = object_new_from_placement(&creation);

					if (piece_index != NONE)
					{
						s_damage_object *piece = DAMAGE_OBJECT(piece_index);

						if (piece->havok_component_index != NONE)
						{
							havok_component_node_states_set(
								(s_havok_component *)(g_havok_components->data + (piece->havok_component_index & 0xffff) *
									(long)sizeof(s_havok_component)), &states);
						}
					}
				}
			}
		}

		// Restore the surviving nodes after rebuilding the original object.
		havok_object_rebuild_component(object_index, 0);
		havok_component_node_states_set(component, &states);
	}
}
