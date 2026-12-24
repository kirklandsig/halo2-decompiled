// @flags /O2 /Ob1 /arch:SSE /Gr
/* DAMAGE.CPP: object damage */

#include "base_definitions.h"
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
#include "bit_vector.h"
#include "unit_weapon_views.h"
#include "impacts.h"
#include "unit_requests.h"
#include <math.h>
#include <string.h>

typedef long string_handle;

/* a tag block: a count and the elements' address */
template <typename t_element>
struct s_tag_block_of
{
	long count;
	t_element *elements;
};

/* the damage table (the game globals' at +0xd4): per damage group, the
   multiplier each armor type applies */
struct s_armor_modifier
{
	string_handle armor;
	real multiplier;
};

struct s_damage_group
{
	string_handle name;
	s_tag_block_of<s_armor_modifier> armor_modifiers;
};

struct s_damage_table
{
	s_tag_block_of<s_damage_group> damage_groups;
};

/* the object fields the damage code reads (g_object_headers holds 12 byte headers
   with the object at +8) */
/* an object's damage flags, at +0x10a */
struct s_damage_object_flags
{
	word unknown0 : 1;
	word shield_damaged : 1;
	word body_depleted : 1;
	word shield_depleted : 1;
	word shield_double_charged : 1;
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

/* the bit numbers of those flags in the word that holds them */
enum e_damage_object_flag
{
	_damage_object_flag_shield_damaged_bit = 1,
	_damage_object_flag_shield_depleted_bit = 3,
	_damage_object_flag_shield_double_charged_bit = 4,
	_damage_object_flag_unknown5_bit = 5,
	_damage_object_flag_unknown6_bit = 6,
	_damage_object_flag_body_recharging_bit = 8,
	_damage_object_flag_shield_recharging_bit = 9,
	_damage_object_flag_unknown10_bit = 10,
	_damage_object_flag_unknown13_bit = 13
};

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
	byte combat_restrictions[0x30 - 0x18];
	point3f bounds_center;
	real bounds_radius;
	byte unknown40[0xaa - 0x40];
	byte type;
	byte unknownab[0xb4 - 0xab];
	long node_index;
	byte unknownb8[0xc2 - 0xb8];
	short owner_team;
	long owner_player_index;
	long owner_object_index;
	byte unknowncc[0xd4 - 0xcc];
	long replication_index;
	byte unknownd8[0xe0 - 0xd8];
	word severed_joint_mask;
	word released_joint_mask;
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

struct s_damage_object_header
{
	byte unknown00[8];
	s_damage_object *object;
};

#define DAMAGE_OBJECT(index) (((s_damage_object_header *)g_object_headers->data)[(index) & 0xffff].object)

/* who is responsible for damage */
struct s_damage_owner
{
	long player_index;
	long object_index;
	short team;
	short unknown0a;
};

/* a damage event (0x88 bytes) */
struct s_damage_event
{
	long definition_index;
	union
	{
		byte flag_bytes[4];
		dword flags;
	};
	s_damage_owner owner;
	long unknown14;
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
	c_surface_material_index material_index; /* the material; constructed NONE, the store retail has ahead of each damage_event_initialize call */
	short shot_identifier;
	byte unknown80[4];
#if GAME_BUILD
	/* the kind of damage in the low 6 bits, two flags above them: the console copies this byte whole, where another
	   compiler may copy a bool's lowest bit alone */
	byte attack_category;
#else
	bool attack_category;
#endif
	byte unknown85[3];
};

extern short g_surface_material_none;

extern s_damage_owner const g_damage_empty_owner = { NONE, NONE, NONE };
s_damage_owner const *g_damage_owner_none = &g_damage_empty_owner;

struct s_damage_info;

/* what damaging an object collects (0x34 bytes; damage_apply_to_object's
   per-object state, passed down to the shield, body and region code) */
struct s_damage_region_accumulator
{
	void *region_entry;
	s_damage_info *vitality_settings;
	short reaction_animation_index;
	byte unknown0a[2];
	long unknown0c;
	long hit_node_index;
	long unknown14;
	real base_damage;
	real damage;
	real shield_damage;
	real unknown24;
	real body_damage;
	short constraints_to_break;
	short constraints_to_loosen;
	dword flags;
};

/* the damage definition (a jpt! tag's fields from +0x10) */
struct s_damage_effect_definition
{
	short side_effect;
	short category;
	dword flags;
	byte unknown08[0x40 - 0x8];
	string_handle damage_group;
	string_handle damage_group_b;
};

/* the damage effect tag up to its definition */
struct s_damage_effect_tag
{
	byte unknown00[0x10];
	s_damage_effect_definition definition;
};

/* a damage info region (0x38 bytes) */
/* a damage info region's permutation (0x50 bytes) */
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
	string_handle constraint_name;
	string_handle seat_name;
	real skip_chance;
	string_handle child_permutation_name;
	real body_threshold;
};

struct s_damage_info_region
{
	string_handle name;
	dword flags;
	real vitality;
	long permutation_count;
	s_damage_info_permutation *permutations;
	byte unknown14[0x24 - 0x14];
	real damage_level_delay;
	byte unknown28[0x34 - 0x28];
	short restored_part_index;
	byte unknown36[2];
};

/* an object's per-region damage state (8 bytes, at object + object->+0x122) */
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

struct s_damage_info
{
	dword flags;
	byte unknown04[4];
	short default_region_index;
	byte unknown0a[7];
	byte damage_source;
	byte unknown12[0x2c - 0x12];
	real body_stun_damage_threshold;
	real body_stun_time;
	byte unknown34[0x94 - 0x34];
	real shield_stun_damage_threshold;
	real shield_stun_time;
	byte unknown9c[4];
	real shield_damaged_threshold;
	byte unknowna4[4];
	long shield_damaged_effect;
	byte unknownac[0xbc - 0xac];
	long region_count;
	s_damage_info_region *regions;
	long node_count;
	byte *nodes;
	c_surface_material_index shield_material;
	short default_material_index;
	byte unknownd0[8];
	long seat_count;
	byte *seats;
	long joint_count;
	byte *constraints;
};

/* the object child iterator (object_surface_lighting.cpp) */
struct s_object_child_iterator
{
	long root;
	long current;
	long next;
	long child_value;
	long child_index;
	short child_short;
};

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
bool game_is_team_hostile(short team_a, short team_b);

/* the object header data's elements (g_object_headers, 12 bytes) */
struct s_damage_object_datum
{
	short salt;
	byte flags;
	byte type;
	byte unknown04[4];
	s_damage_object *object;
};

/* the object definition tag fields read here */
struct s_damage_object_definition
{
	byte unknown00[0xbc];
	struct
	{
		dword unknown0 : 1;
		dword can_be_instant_killed : 1;
	} flags;
};

/* the damage definition tag (jpt!) fields read here */
struct s_damage_definition
{
	real minimum_radius;
	real maximum_radius;
	byte unknown08[4];
	dword area_flags;
	byte unknown10[4];
	dword hit_rules;
	real ray_spread;
	byte unknown1c[0x28 - 0x1c];
	real cone_inner_angle;
	real cone_outer_angle;
	byte unknown30[0x44 - 0x30];
	real direct_rider_multiplier;
	real inner_rider_multiplier;
	real outer_rider_multiplier;
	byte unknown50[0x58 - 0x50];
	real ai_impulse_radius;
	byte unknown5c[0x64 - 0x5c];
	real player_radius;
	real shield_bypass_radius;
};

/* the players (g_player_records, 0x21c byte elements): the unit at +0x2c */
struct s_damage_player
{
	byte unknown00[0x2c];
	long unit_index;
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

bool unit_rider_iterator_next(s_object_child_iterator *iterator);
void unit_rider_iterator_begin(s_object_child_iterator *iterator, long object_index);
void object_wake_with_parents(long object_index);
void __stdcall object_request_deletion(long a);
void object_refresh_cluster_record(long object_index);
/* damage_apply_constraint_changes stays declared ahead of damage_apply_default_kill: link-time code generation
   walks object_mark_body_depleted's callees in this order, and havok_evict_object,
   havok_memory_relieve_pressure and havok_enforce_entity_limit match only with it (see havok_evict_object's
   comment). __stdcall is retail's convention for it: every caller pushes the three arguments and it returns with `ret 0xc` */
void __stdcall damage_apply_constraint_changes(long object_index, short section_mask_a, short section_mask_b);
void damage_apply_default_kill(long object_index, s_damage_owner const *owner, bool a, bool b, bool c);
void __stdcall damage_destroy_region(s_damage_info *info, long object_index, s_damage_owner const *owner, long region_index,
	s_damage_region_accumulator *accumulator);
void __stdcall damage_destroy_region_permutation(long permutation_index, s_damage_info *info, long object_index, s_damage_owner const *owner,
	long region_index, s_damage_region_accumulator *accumulator);
void damage_start_permutation_effect(long object_index, long marker_name, long effect_index, s_damage_owner const *owner,
	bool at_marker);
void object_get_region_arrays(long object_index, long *state_count, byte **states, long *a, long *b);
void simulation_event_send_section_damage(long object_index, long region_index, long permutation_index, long a);
void __stdcall damage_apply_to_object(s_damage_event *data, long object_index, short node_index, short unknown0c, short region_entry_index,
	vector3f const *unknown14);
struct s_damage_report;
void damage_apply_aftermath(s_damage_report const *report, long object_index);
void __stdcall biped_spawn_characters_on_death(long object_index);
long effect_start_at_object_position(long object_index, s_effect_owner const *owner, real scale_a, long tag_index, real scale_b, point3f const *origin, vector3f const *direction);
void __stdcall object_set_region_state_flag(long object_index, long a, long b, long c);
short __stdcall objects_search_by_radius(long a, dword type_mask, void const *location, point3f const *position, real radius,
	long *objects, short maximum_count);
void __stdcall damage_apply_area_to_object(s_damage_event *data, long object_index, bool child);
real vector3f_normalize_get_length(vector3f *v);
void object_find_surface_point(long object_index, point3f const *origin, point3f *surface_point, vector3f *normal);
bool damage_path_is_blocked(long object_index, point3f const *point, s_damage_event const *data);
long unit_get_player_index(long unit_index);
void __stdcall camera_effects_on_damage(long team, long definition_index, void *a, void *b, long c, real d, real e, bool f);
bool havok_component_has_fixed_body(byte const *owner);

void __stdcall breakable_surface_apply_area_damage(s_damage_event const *data);

long object_get_damage_info(long object_index);
real game_get_allegiance_modifier(short kind, short team);
bool object_dispatch_parent_destroyed(long object_index);
void simulation_entity_mark_changed(long index, dword mask);
void simulation_object_mark_changed(long object_index, dword mask);

typedef long (__stdcall *t_bsearch_compare_function)(const void *, const void *, const void *);
long binary_search_elements(const void *key, const void *base, long count, long element_size, t_bsearch_compare_function compare, const void *context);
long __stdcall cache_tag_group_compare(void const *a, void const *b, void const *context);

// Multiplies the armor modifiers for each pairing of a damage group and an armor type.
// @retail 0xd5bc0
real damage_get_armor_multiplier(string_handle group_a, string_handle group_b, string_handle armor_a, string_handle armor_b)
{
	s_damage_table *table = g_globals_tag->damage_table;
	real result = 1.0f;
	string_handle groups[2] = { group_a, group_b };
	string_handle armors[2] = { armor_a, armor_b };

	for (dword i = 0; i < 2; i++)
	{
		string_handle group_key = groups[i];
		long group_index = binary_search_elements(&group_key, table->damage_groups.elements, table->damage_groups.count,
			sizeof(s_damage_group), cache_tag_group_compare, NULL);

		if (group_index == NONE)
			continue;

		s_damage_group *group = &table->damage_groups.elements[group_index];
		for (dword j = 0; j < 2; j++)
		{
			string_handle armor_key = armors[j];
			long modifier_index = binary_search_elements(&armor_key, group->armor_modifiers.elements, group->armor_modifiers.count,
				sizeof(s_armor_modifier), cache_tag_group_compare, NULL);

			if (modifier_index != NONE)
				result *= group->armor_modifiers.elements[modifier_index].multiplier;
		}
	}
	return result;
}

/* inline: retail inlines it into object_new_from_placement (src/object_creation.cpp) and calls it everywhere else; this file is
   built /Ob1, so without the keyword it is no candidate */
// @retail 0xd5c90
inline void object_set_vitality_limits(long object_index, real *body_vitality, real *shield_vitality)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	byte *field_4_2 = (byte *)object_get_damage_info(object_index);
	real maximum_body = 0.0f;
	real maximum_shield = 0.0f;

	if (field_4_2)
	{
		maximum_body = *(real *)(field_4_2 + 0x28);
		maximum_shield = *(real *)(field_4_2 + 0x8c);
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

// Returns maximum body vitality with optional difficulty scaling for units.
// @retail 0xd5d20
real object_body_capacity(long object_index, bool ignore_difficulty)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	real result = object->maximum_body_vitality;

	if (!ignore_difficulty && ((1 << object->type) & 3))
	{
		/* a short local: retail sign-extends it into eax and copies it to ecx */
		short team = object->team;
		result = game_get_allegiance_modifier(1, team) * result;
	}
	return result;
}

// Returns maximum shield vitality with optional difficulty scaling for units.
// @retail 0xd5d80
real object_shield_capacity(long object_index, bool ignore_difficulty)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	real result = object->maximum_shield_vitality;

	if (!ignore_difficulty && ((1 << object->type) & 3))
	{
		short team = object->team;
		result = game_get_allegiance_modifier(2, team) * result;
	}
	return result;
}

/* the material word is stored through a pointer to its field: as a plain field store the NONE
   constant is scheduled ahead of that store (retail stores it first, then loads the bsp index) */
// @retail 0xd6660
void damage_event_initialize(s_damage_event *data, long definition_index)
{
	memset(data, 0, sizeof(*data));
	data->definition_index = definition_index;
	short *material = &data->material_index.m_index;
	*material = g_surface_material_none;
	data->owner.object_index = NONE;
	data->owner.player_index = NONE;
	data->owner.team = NONE;
	data->unknown14 = NONE;
	data->leaf_index = NONE;
	data->cluster_index = NONE;
	data->bsp_index = g_scenario_loaded_structure;
	data->ignored_object_index = NONE;
	data->scale = 1.0f;
	data->feedback_scale = 1.0f;
	data->damage_multiplier = 1.0f;
	data->shot_identifier = NONE;
	data->attack_category = false;
}

// Restores a damaged body to full vitality unless depleted and returns whether it healed.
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
			simulation_entity_mark_changed(damage->replication_index, 0x40);
		result = true;
	}
	return result;
}

// Starts overcharging a shield at or below normal capacity and clears its stun timer.
// @retail 0xd6af0
bool object_start_shield_overcharge(long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	bool result = object->shield_vitality <= 1.0f;

	if (result)
	{
		object->damage_flags.shield_double_charged = true;
		if (object->shield_vitality == 0.0f)
			object->shield_vitality = 0.01f;
		object->shield_stun_ticks = 0;
	}
	return result;
}

// Notifies children of parent destruction and continues down each branch until a child responds.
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

/* who an object's damage is credited to */
// @retail 0xd66d0
void __stdcall object_get_damage_owner(long object_index, s_damage_owner *owner)
{
	if (object_index != NONE)
	{
		s_damage_object *object = DAMAGE_OBJECT(object_index);

		if ((1 << object->type) & 3)
		{
			if (object->driver_index != NONE)
			{
				object_get_damage_owner(object->driver_index, owner);
				/* always true here, so it compiles to nothing; without a test
				   after the call the compiler turns this tail call into a loop,
				   where retail jumps back to its own entry (and so keeps the
				   stack convention its callers use) */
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

// Marks the shield depleted, clears recent shield damage and plays the depletion effect once.
// @retail 0xd6a70
void object_mark_shield_depleted(long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);

	if (!TEST_FIELD_BIT(object->damage_flags.shield_depleted))
	{
		long field_4_2 = object_get_damage_info(object_index);

		if (field_4_2 && object->maximum_shield_vitality > 0.0f)
			effect_start_at_object_position(object_index, (s_effect_owner const *)g_damage_owner_none, 0.0f, *(long *)(field_4_2 + 0xb0), 0.0f, NULL, NULL);
		object->recent_shield_damage = 0.0f;
		word_flags_set((word *)&object->damage_flags, 3, true);
		object_set_region_state_flag(object_index, NONE, 2, NONE);
	}
}

/* Retail keeps the standard stack convention here. The body matches only with it: with this marker every byte agrees;
   without it (with or without `__stdcall`) LTCG's custom regime keeps the object index in EBP and reloads g_object_headers at each
   lookup (172, 600 bytes). Retail holds no reference to the address (no dword object_mark_body_depleted in the
   image), and its callers unit_apply_placement, object_advance_timers, damage_destroy_object,
   damage_apply_to_object, damage_apply_to_body, damage_destroy_region_permutation (two sites),
   damage_force_object_death and object_set_health_and_shield are all LTCG code that pushes all four arguments.
   Tried without the marker: a volatile read of the index parameter (162-203), a read through its address (184),
   a local pool pointer (162), the flag writes in byte and word forms (170-190). */
// @retail 0xd6800 standard
void __stdcall object_mark_body_depleted(long object_index, s_damage_owner const *owner, bool notify_parent, bool unknown)
{
	s_damage_object_datum *datum = &((s_damage_object_datum *)g_object_headers->data)[object_index & 0xffff];
	s_damage_object *object = datum->object;
	s_damage_region_accumulator accumulator;

	if (TEST_FIELD_BIT(DAMAGE_OBJECT(object_index)->damage_flags.body_depleted))
		return;

	object->damage_flags.body_depleted = true;
	object_refresh_cluster_record(object_index);
	memset(&accumulator, 0, sizeof(accumulator));
	dword flags = accumulator.flags;

	if (unknown)
		flags |= 0x400;
	else
		flags &= ~0x400;

	s_damage_object *notified = DAMAGE_OBJECT(object_index);

	accumulator.flags = flags;
	if (notified->replication_index != NONE)
		simulation_entity_mark_changed(notified->replication_index, 1);

	if (g_current_game_options->mode != 4)
	{
		s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);

		if (info)
		{
			for (long i = 0; i < info->region_count; i++)
			{
				if (info->regions[i].flags & 2)
					damage_destroy_region(info, object_index, owner, i, &accumulator);
			}
		}
	}

	if (g_current_game_options->mode != 4 && object->type == 1)
	{
		for (long child_index = object->first_child_object_index; child_index != NONE;)
		{
			s_damage_object *child = DAMAGE_OBJECT(child_index);

			if (child->type == 0 && child->parent_seat_index != NONE)
				damage_apply_default_kill(child_index, owner, false, false, false);
			child_index = child->next_object_index;
		}
	}

	object_mark_shield_depleted(object_index);

	if (g_current_game_options->mode != 4 && object->parent_object_index != NONE && notify_parent)
	{
		s_damage_object *parent = DAMAGE_OBJECT(object->parent_object_index);

		if (TEST_FIELD_BIT(DAMAGE_OBJECT(object->parent_object_index)->damage_flags.defers_vehicle_death) && ((1 << parent->type) & 2))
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

	if (accumulator.constraints_to_break || accumulator.constraints_to_loosen)
		damage_apply_constraint_changes(object_index, accumulator.constraints_to_break, accumulator.constraints_to_loosen);
	if ((accumulator.flags & 4) && g_current_game_options->mode != 4)
		object_request_deletion(object_index);
}

// Depletes the body, destroys designated regions, notifies children and removes the object from play.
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
			if (info->regions[i].flags & 8)
				damage_destroy_region(info, object_index, g_damage_owner_none, i, &accumulator);
		}
	}
	if (object->type == 0)
		biped_spawn_characters_on_death(object_index);
	object_notify_children_of_destruction(object_index);
	object_request_deletion(object_index);
}

/* whether a damage event can affect an object */
// @retail 0xd72e0
bool damage_can_affect_object(long object_index, s_damage_event const *data)
{
	s_damage_object_datum *datum = &((s_damage_object_datum *)g_object_headers->data)[object_index & 0xffff];
	s_damage_definition *definition = (s_damage_definition *)g_tag_instances[data->definition_index & 0xffff].bytes;
	s_damage_object *object = datum->object;
	bool result = false;

	if (!(datum->flags & 0x10) && !(object->flags[0] & 1))
	{
		if (definition->area_flags & 2)
		{
			s_damage_object *unit = (s_damage_object *)object_try_get(object_index, 3);
			long player_index = NONE;

			if (unit)
				player_index = unit->player_index;
			result = player_index != NONE;
		}
		else
		{
			dword flags = definition->hit_rules;

			if (!((flags & 1) && object_index == data->owner.object_index))
			{
				if (!((1 << object->type) & 3))
					result = true;
				else if (!((flags & 0x8000) && g_current_game_options->state == 1 && object->player_index != NONE))
				{
					if (!(flags & 8) || game_is_team_hostile(object->team, data->owner.team))
						result = true;
				}
			}
		}
	}
	return result;
}

/* whether any rigid body of the havok component (the 0x60 byte entries of the
   array at +0x70, counted at +0x74) is fixed: the byte at +0x40 of the Havok
   body each entry points to at +0x40 */
// @retail 0xd74b0 standard
bool havok_component_has_fixed_body(byte const *owner)
{
	bool result = false;
	long count = *(long const *)(owner + 0x74);

	for (long i = 0; i < count; i++)
	{
		if ((*(byte const *const *)(*(byte const *const *)(owner + 0x70) + i * 0x60 + 0x40))[0x40])
		{
			result = true;
			break;
		}
	}
	return result;
}

// Returns the player of the first unit in the chain from the target to its root, or -1.
// @retail 0xd7ae0
long damage_get_target_player(long object_index)
{
	long result = NONE;

	while (object_index != NONE)
	{
		s_damage_object_datum *datum = (s_damage_object_datum *)datum_get_inlined(g_object_headers, object_index);

		if (datum && ((1 << datum->type) & 3) && datum->object)
		{
			s_damage_object *unit = (s_damage_object *)object_try_get(object_index, 3);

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

/* the creature instant-kill roll: clears *instant_kill unless the damage may
   kill the object outright, and returns the outcome */
// @retail 0xd73c0
bool damage_can_instant_kill_creature(long object_index, s_damage_event const *data, bool *instant_kill)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_definition *definition = (s_damage_definition *)g_tag_instances[data->definition_index & 0xffff].bytes;
	bool result = false;

	if (*instant_kill && (definition->hit_rules & 0x1000))
	{
		*instant_kill = result;
		if (((1 << object->type) & 0x1000) &&
			TEST_FIELD_BIT(((s_damage_object_definition *)g_tag_instances[object->tag_index & 0xffff].bytes)->flags.can_be_instant_killed) &&
			object_index != data->owner.object_index)
		{
			real chance = game_get_campaign_modifier(8);

			*instant_kill = true;
			if ((definition->hit_rules & 0x400) && (data->flag_bytes[0] & 0x40))
				*instant_kill = false;
			if (chance > 0.0f && random_draw_fraction((dword *)g_random_seeds) < chance * 0.5f)
				*instant_kill = false;
			else if (*instant_kill)
				result = true;
		}
	}
	return result;
}

/* the root of an object's parents, as object_get_root (which is noinline): retail
   writes this walk out inline in damage_path_is_blocked's ray loop */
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

/* the squared distance between two points */
static inline real damage_distance_squared3d(point3f const *a, point3f const *b)
{
	real dx = a->x - b->x;
	real dy = a->y - b->y;
	real dz = a->z - b->z;

	return dz * dz + dy * dy + dx * dx;
}

/* damages everything in the damage's radius; returns the first player unit
   hit, else the last object hit */
// @retail 0xd6c80
long __stdcall damage_apply_in_radius(s_damage_event *data, long ignore_object_index)
{
	s_damage_definition *definition = (s_damage_definition *)g_tag_instances[data->definition_index & 0xffff].bytes;
	real radius = MAX(definition->maximum_radius, MAX(definition->ai_impulse_radius, definition->shield_bypass_radius));
	point3f const *position = &data->position;
	long objects[k_maximum_area_of_effect_objects];
	long type_mask = (definition->area_flags & 2) ? 3 : 0;
	long object_count = objects_search_by_radius(0, type_mask, &data->leaf_index, position, radius, objects,
		k_maximum_area_of_effect_objects);
	long last_object_index = NONE;
	long first_object_index = NONE;

	*(dword *)data->flag_bytes |= 1;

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

	/* the guard repeats the loop's own test: with it the three object lookups below stay calls, as in retail */
	long i = 0;

	if (0 < object_count)
	{
		for (; i < object_count; i++)
		{
			long object_index = objects[i];

			if (definition->area_flags & 2)
			{
				s_damage_object *unit = (s_damage_object *)object_try_get(object_index, 3);
				if (!unit || unit->player_index == NONE)
					continue;
			}
			if (object_index == ignore_object_index)
				continue;

			s_damage_object *unit = (s_damage_object *)object_try_get(object_index, 3);
			s_damage_event copy = *data;

			damage_apply_area_to_object(&copy, object_index, false);
			last_object_index = object_index;
			if (unit)
			{
				if (first_object_index == NONE)
				{
					first_object_index = object_index;
				}
				else
				{
					s_damage_object *other = (s_damage_object *)object_try_get(object_index, 3);
					if (other && other->player_index != NONE)
						first_object_index = object_index;
				}
			}
		}
	}

	if (g_current_game_options->mode != 4)
		breakable_surface_apply_area_damage(data);

	return first_object_index != NONE ? first_object_index : last_object_index;
}

/* damages one object of the radius (and its children and siblings): the geometry to it, then the damage */
// @retail 0xd74e0
void __stdcall damage_apply_area_to_object(s_damage_event *data, long object_index, bool child)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	bool affects = damage_can_affect_object(object_index, data);
	bool instant_kill = damage_can_instant_kill_creature(object_index, data, &affects);

	if (affects)
	{
		long field_4_2 = object_get_damage_info(object_index);
		s_damage_definition *definition = (s_damage_definition *)g_tag_instances[data->definition_index & 0xffff].bytes;
		point3f surface_point;
		vector3f surface_normal;
		bool outside = false;
		real scale;

		point3f const *origin = &data->origin;
		vector3f *direction = &data->direction;

		object_find_surface_point(object_index, origin, &surface_point, &surface_normal);
		vector3d_from_points3d(origin, &surface_point, direction);
		data->distance = vector3f_normalize_get_length(direction);

		if (object->node_index == NONE)
		{
			data->node_direction = data->direction;
		}
		else
		{
			byte *node = g_havok_components->data + (object->node_index & 0xffff) * 0xa0;
			point3f node_center;
			if (node && *(long *)(node + 0x74) && !havok_component_has_fixed_body(node))
			{
				point3f *body_center = (point3f *)(*(byte **)(*(byte **)(*(byte **)(node + 0x70) + 0x40) + 0x3c) + 0x70);

				real_point3d_set(&node_center, body_center->x, body_center->y, body_center->z);
			}
			else
			{
				node_center = object->bounds_center;
			}

			vector3d_from_points3d(origin, &node_center, &data->node_direction);
			vector3f_normalize_get_length(&data->node_direction);

			real dx = origin->x - surface_point.x;
			real dy = origin->y - surface_point.y;
			real dz = origin->z - surface_point.z;
			if (0.05f * 0.05f > dz * dz + dy * dy + dx * dx)
			{
				surface_normal.i = 0.0f - surface_normal.i;
				surface_normal.j = 0.0f - surface_normal.j;
				surface_normal.k = 0.0f - surface_normal.k;
				vector3f_add(&data->node_direction, &surface_normal, &data->node_direction);
			}
			else
			{
				vector3f_add(&data->node_direction, direction, &data->node_direction);
				vector3f_normalize_get_length(&data->node_direction);
			}
		}

		if (definition->cone_outer_angle != 0.0f)
		{
			vector3f *cone = &data->cone_direction;

			if (!(fabs(1.0f - (cone->i * cone->i + cone->j * cone->j + cone->k * cone->k)) > 0.0001f))
			{
				real dot = cone->k * direction->k + cone->j * direction->j + cone->i * direction->i;
				real angle = (real)acos(PIN(dot, -1.0f, 1.0f));

				if (!(definition->cone_inner_angle + 0.0001f > angle))
				{
					if (definition->cone_outer_angle > angle)
					{
						real cone_scale = 1.0f - (angle - definition->cone_inner_angle) /
							(definition->cone_outer_angle - definition->cone_inner_angle);

						data->damage_multiplier = PIN(cone_scale, 0.0f, 1.0f);
					}
					else
					{
						scale = 0.0f;
						outside = true;
					}
				}
			}
		}

		if (!outside)
		{
			real falloff = 1.0f;

			if (definition->maximum_radius - definition->minimum_radius > 0.0f)
			{
				falloff = 1.0f - (data->distance - definition->minimum_radius) / (definition->maximum_radius - definition->minimum_radius);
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

		data->distance_scale = scale;
		data->feedback_scale = scale;
		if (outside)
		{
			data->damage_multiplier = 0.0f;
			*(dword *)data->flag_bytes |= 0x2000;
		}
		if (!(definition->area_flags & 1))
			data->scale = scale;

		if (definition->player_radius > 0.0f)
		{
			s_damage_object *unit = (s_damage_object *)object_try_get(object_index, 3);

			if (unit && unit->player_index != NONE)
				data->feedback_scale = 1.0f - PIN(data->distance / definition->player_radius, 0.0f, 1.0f);
			else
				data->feedback_scale = 0.0f;
		}

		data->in_unknown_radius = definition->shield_bypass_radius > data->distance;
		if (scale > 0.0f || data->in_unknown_radius || data->feedback_scale > 0.0f)
		{
			if (!child && damage_path_is_blocked(object_index, &surface_point, data))
				return;

			if (g_current_game_options->mode == 4)
			{
				if (((1 << object->type) & 3) && data->definition_index != NONE)
				{
					s_damage_object *unit = DAMAGE_OBJECT(object_index);

					if (unit_get_player_index(object_index) != NONE)
					{
						long player_index = unit_get_player_index(object_index);
						long team = *(short *)(g_player_records->data + (player_index & 0xffff) * 0x21c + 0x28);

						if (team != NONE)
						{
							s_damage_owner owner = { NONE, NONE, NONE };
							vector3f unit_direction = { 0.0f };

							unit_direction.i = 0.0f - unit->aim_direction.i;
							unit_direction.j = 0.0f - unit->aim_direction.j;
							unit_direction.k = 0.0f - unit->aim_direction.k;
							camera_effects_on_damage(team, data->definition_index, &owner, &unit_direction, 0, 1.0f, 1.0f, 0);
						}
					}
				}
			}
			else
			{
				damage_apply_to_object(data, object_index, NONE, NONE, NONE, NULL);
				if (instant_kill)
					*(dword *)data->flag_bytes |= 0x40;
				if (field_4_2 && (*(byte *)field_4_2 & 8) && object->first_child_object_index != NONE)
					damage_apply_area_to_object(data, object->first_child_object_index, true);
			}
		}
	}

	if (child && object->next_object_index != NONE)
		damage_apply_area_to_object(data, object->next_object_index, true);
}

/* the material of one of an object's model regions */
// @retail 0xd8ae0
short *object_lookup_model_material(long object_index, long region_index, short *material)
{
	/* a 16-bit bit-field, as in object_resolve_damage_material: retail loads the default with a
	   16-bit move, where a plain short local is loaded as a dword */
	struct s_default_material { signed short value : 16; };
	s_default_material result;
	result.value = g_surface_material_none;

	if (object_index != NONE)
	{
		long model_index = *(long *)(g_tag_instances[DAMAGE_OBJECT(object_index)->tag_index & 0xffff].bytes + 0x38);

		if (model_index != NONE)
		{
			byte *regions = *(byte **)(g_tag_instances[model_index & 0xffff].bytes + 0x5c);

			*material = *(short *)(regions + region_index * 0x14 + 0x10);
			return material;
		}
	}
	*material = result.value;
	return material;
}

/* the bits of the entries (0x14 bytes, at +0xe4, counted at +0xe0) that
   match the target's value at +0x3c and are not masked */
// @retail 0xdaa50
void damage_select_constraint_group(byte const *owner, byte const *target, word mask, word *bits)
{
	for (long i = 0; i < *(long const *)(owner + 0xe0); i++)
	{
		byte const *entry = *(byte const *const *)(owner + 0xe4) + i * 0x14;

		if (*(long const *)(entry + 8) == *(long const *)(target + 0x3c) && !(mask & (1 << i)))
			*bits |= (word)(1 << i);
	}
}

/* recent damage fades: after its delay (in seconds, from the damage info at
   +0x30/+0x38) each accumulator decays to zero over its decay time
   (+0x34/+0x3c); the timer stops at NONE once both are zero */
// @retail 0xd8b50
bool damage_decay_recent_amounts(bool reset, real *recent_a, real *recent_b, char *timer, byte const *field_4_2)
{
	bool result = false;

	if (*timer != NONE)
	{
		real delay_a = 0.0f;
		real decay_a = 2.0f;
		real delay_b = 2.0f;
		real decay_b = 2.0f;

		if (field_4_2)
		{
			delay_a = *(real const *)(field_4_2 + 0x30);
			decay_a = *(real const *)(field_4_2 + 0x34);
			delay_b = *(real const *)(field_4_2 + 0x38);
			decay_b = *(real const *)(field_4_2 + 0x3c);
		}

		*timer = (char)MIN(*timer + 1, 0x7f);

		if (*recent_a > 0.0f)
		{
			real seconds = g_game_time_globals->ticks_per_second * delay_a;
			long ticks;

			__asm
			{
				fld seconds
				fistp ticks
			}
			if (*timer >= ticks)
			{
				if (decay_a > 0.0001f)
				{
					*recent_a -= 1.0f / (g_game_time_globals->ticks_per_second * decay_a);
					*recent_a = FLOOR(*recent_a, 0.0f);
				}
				else
				{
					*recent_a = 0.0f;
				}
			}
		}

		if (*recent_b > 0.0f)
		{
			real seconds = g_game_time_globals->ticks_per_second * delay_b;
			long ticks;

			__asm
			{
				fld seconds
				fistp ticks
			}
			if (*timer >= ticks)
			{
				if (decay_b > 0.0001f)
				{
					*recent_b -= 1.0f / (g_game_time_globals->ticks_per_second * decay_b);
					*recent_b = FLOOR(*recent_b, 0.0f);
				}
				else
				{
					*recent_b = 0.0f;
				}
			}
		}

		if (reset)
			*recent_a = 0.0f;
		if ((reset || *recent_a == 0.0f) && *recent_b == 0.0f)
			*timer = NONE;
		result = true;
	}
	return result;
}

/* a weighted random choice among the entries damage_select_constraint_group matches: sets
   the chosen entry's bit */
// @retail 0xda860
void damage_choose_weighted_constraint(byte const *owner, byte const *target, word mask, word *bits)
{
	real total = 0.0f;

	for (long i = 0; i < *(long const *)(owner + 0xe0); i++)
	{
		byte const *entry = *(byte const *const *)(owner + 0xe4) + i * 0x14;

		if (!(mask & (1 << i)) && *(long const *)(entry + 8) == *(long const *)(target + 0x3c))
			total = *(real const *)(entry + 0xc) + total;
	}

	real fraction = (real)random_next(&g_random_seeds->deterministic_seed) * (1.f / 65535.f);
	real choice = fraction * total;
	long count = *(long const *)(owner + 0xe0);
	real sum = 0.0f;

	for (long i = 0; i < count; i++)
	{
		byte const *entry = *(byte const *const *)(owner + 0xe4) + i * 0x14;

		if (!(mask & (1 << i)) && *(long const *)(entry + 8) == *(long const *)(target + 0x3c))
		{
			sum += *(real const *)(entry + 0xc);
			if (sum >= choice)
			{
				*bits |= (word)(1 << i);
				return;
			}
		}
	}
}

/* how much of a vehicle's damage reaches its rider: the rider's seat's
   entry in the vehicle's damage info, scaled by the definition */
// @retail 0xdc230
real damage_get_rider_multiplier(long rider_index, long vehicle_index, s_damage_event const *data)
{
	real result = 1.0f;
	s_damage_definition *definition = (s_damage_definition *)g_tag_instances[data->definition_index & 0xffff].bytes;
	s_damage_object *rider = DAMAGE_OBJECT(rider_index);
	s_damage_object *vehicle = DAMAGE_OBJECT(vehicle_index);
	byte *field_4_2 = (byte *)object_get_damage_info(vehicle_index);
	long seat_index;

	if (field_4_2 && ((1 << rider->type) & 3) && ((1 << vehicle->type) & 3) && !(definition->hit_rules & 0x2000) &&
		(seat_index = rider->parent_seat_index) != NONE)
	{
		byte *seat = seat_index * 0xb0 + *(byte **)(g_tag_instances[vehicle->tag_index & 0xffff].bytes + 0x1cc);
		long count = *(long *)(field_4_2 + 0xd8);

		for (long i = 0; i < count; i++)
		{
			byte *entry = *(byte **)(field_4_2 + 0xdc) + i * 0x14;

			if (*(long *)entry == *(long *)(seat + 4))
			{
				result = *(real *)(entry + 4) * definition->direct_rider_multiplier;
				break;
			}
		}
	}
	return result;
}

/* damages an object with the globals' default damage (from +0x144), credited
   to an owner if one is given */
// @retail 0xdbfb0
void damage_apply_default_kill(long object_index, s_damage_owner const *owner, bool a, bool b, bool c)
{
	if (TEST_FIELD_BIT(DAMAGE_OBJECT(object_index)->damage_flags.body_depleted))
		return;

	byte *pointer = *(byte **)((byte *)g_globals_tag + 0x144);
	byte *const &kept = pointer;
	long definition_index = *(long *)(kept + 0x14);
	if (definition_index == NONE)
		return;

	s_damage_event data;

	damage_event_initialize(&data, definition_index);
	data.scale = 1.0f;
	if (owner)
		data.owner = *owner;

	dword flags = *(dword *)data.flag_bytes | 4;
	if (a)
		flags |= 0x10;
	else
		flags &= ~0x10;
	if (b)
		flags |= 0x80;
	else
		flags &= ~0x80;
	if (c)
		flags |= 0x800;
	else
		flags &= ~0x800;
	*(dword *)data.flag_bytes = flags;
	damage_apply_to_object(&data, object_index, NONE, NONE, NONE, NULL);
}

/* whether an object, or anything seated in or attached to it, is a unit (a
   player's unit, if players_only) */
// @retail 0xdb110
bool __stdcall damage_object_has_riders(long object_index, bool players_only, bool walk_siblings)
{
	s_damage_object_datum *datum = &((s_damage_object_datum *)g_object_headers->data)[object_index & 0xffff];
	s_damage_object *object = datum->object;
	bool result = false;
	s_object_child_iterator iterator;

	if ((1 << datum->type) & 2)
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
					s_damage_object *unit = (s_damage_object *)object_try_get(iterator.child_index, 3);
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

/* the damage multiplier of a resistance against a source on a material: the
   resistance's scale (+0x1c), times the armor table's entry for the source's
   damage groups and the struck material's armor types */
// @retail 0xd9020
real damage_apply_body_resistance(long object_index, byte const *resistance, byte const *source, s_damage_event const *data)
{
	real result = *(real const *)(resistance + 0x1c);

	if (TEST_FIELD_BIT(DAMAGE_OBJECT(object_index)->damage_flags.is_invulnerable))
		result = 0.0f;
	if ((**(byte const *const *)(resistance + 4) & 0x20) && !(source[4] & 0x20))
		result = 0.0f;

	if (global_material_get(data->material_index.m_index))
	{
		byte *armor_a = global_material_get(data->material_index.m_index);
		byte *armor_b = global_material_get(data->material_index.m_index);

		result = damage_get_armor_multiplier(*(string_handle const *)(source + 0x40), *(string_handle const *)(source + 0x44),
			*(string_handle *)(armor_b + 0x10), *(string_handle *)(armor_a + 0x14)) * result;
	}
	return result;
}

/* destroys a damage region: picks the permutations whose chance and body
   threshold allow it, and destroys each now or schedules it after its
   delay */
// @retail 0xdae60
void __stdcall damage_destroy_region(s_damage_info *info, long object_index, s_damage_owner const *owner, long region_index,
	s_damage_region_accumulator *accumulator)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_info_region *region = &info->regions[region_index];
	s_object_region_state *state = (s_object_region_state *)((byte *)object + object->region_states_offset) + region_index;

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
		if (1.0f > permutation->body_threshold && (permutation->flags & 0x200000))
			continue;
		if (permutation->body_threshold > 1.0f && !(permutation->flags & 0x200000))
			continue;

		if ((accumulator->flags & 0x400) && (permutation->flags & 0x1000000))
			continue;
		if (!(accumulator->flags & 0x400) && (permutation->flags & 0x800000))
			continue;

		if (permutation->delay > 0.0f)
		{
			if ((state->pending & 0xfff8) && (state->pending & 7) != i)
				damage_destroy_region_permutation(state->pending & 7, info, object_index, owner, region_index, accumulator);

			state->pending = (state->pending & 0xfff8) | (i & 7);

			real seconds = g_game_time_globals->ticks_per_second * permutation->delay;
			long ticks;

			__asm
			{
				fld seconds
				fistp ticks
			}
			state->pending = (word)((state->pending & 7) | (ticks << 3));

			if (permutation->effect_index != NONE)
			{
				damage_start_permutation_effect(object_index, permutation->delay_effect_marker, permutation->effect_index, owner,
					(permutation->flags >> 20) & 1);
				simulation_event_send_section_damage(object_index, region_index, i, true);
			}
		}
		else
		{
			damage_destroy_region_permutation(i, info, object_index, owner, region_index, accumulator);
		}
	}
	state->damage_level = 0xff;
}

/* whether a permutation's model state allows it: false when its state index
   (+0x22) is in range and that region's chosen state (ba690's fifth array,
   8 bytes per region, state at +1) is at or above the permutation's (+0x20) */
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
		if ((short)(char)((byte *)choices)[permutation->affected_part_index * 8 + 1] >= permutation->damage_state)
			result = false;
	}
	return result;
}

struct s_globals_element;
s_globals_element *global_material_get_by_index(c_surface_material_index index);
long character_vitality_settings_get(long index);

/* rounds as the x87 does (fld/fistp) */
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

/* damages an object's shield, passes overflow to the body, and stuns shield recharge */
// @retail 0xd9110
void damage_apply_to_shield(long object_index, s_damage_effect_definition const *definition, s_damage_event *data,
	s_damage_region_accumulator *accumulator)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	real body_damage = accumulator->damage;
	real shield_damage = MAX(body_damage, 0.0f);

	real vitality = MAX(object->shield_vitality, 0.0f);
	object->shield_vitality = vitality;
	if (vitality == 0.0f)
		shield_damage = 0.0f;

	if (TEST_FIELD_BIT(object->damage_flags.shield_double_charged))
	{
		body_damage = 0.0f;
	}
	else if (!TEST_FIELD_BIT(object->damage_flags.is_invulnerable))
	{
		/* a bool local: retail stores it to a stack byte and pushes the whole dword */
		bool is_category_1 = definition->category == 1;
		real maximum_shield = object_shield_capacity(object_index, is_category_1);
		real inverse_maximum_shield = maximum_shield > 0.0f ? 1.0f / maximum_shield : 0.0f;
		byte *material = (byte *)global_material_get_by_index(accumulator->vitality_settings->shield_material);
		real multiplier = 1.0f;

		if (!data->in_unknown_radius)
			body_damage -= shield_damage;
		if (shield_damage > 0.0f && material)
		{
			multiplier = damage_get_armor_multiplier(definition->damage_group, definition->damage_group_b,
				*(string_handle *)(material + 0x10), *(string_handle *)(material + 0x14));
		}

		shield_damage = multiplier * shield_damage;
		real absorbed = inverse_maximum_shield * shield_damage;
		accumulator->shield_damage = absorbed;
		object->shield_vitality -= absorbed;
		if (object->shield_vitality > 0.0f && definition->side_effect == 3 && data->in_unknown_radius)
			object->shield_vitality = 0.0f;

		if (object->shield_vitality <= 0.0f)
		{
			if (object->shield_vitality < 0.0f)
			{
				real overflow = (0.0f - object->shield_vitality) * maximum_shield;

				if (overflow > 0.0f && multiplier > 0.0001f)
					body_damage += overflow * (1.0f / multiplier);
				object->shield_vitality = 0.0f;
			}
			if (!TEST_FIELD_BIT(object->damage_flags.shield_depleted))
			{
				object_mark_shield_depleted(object_index);
				bit_vector_set(&accumulator->flags, 3, true);
			}
		}

		if (!TEST_FIELD_BIT(object->damage_flags.shield_damaged))
		{
			s_damage_info *info = accumulator->vitality_settings;
			if (info->shield_damaged_threshold > object->shield_vitality)
			{
				effect_start_at_object_position(object_index, (s_effect_owner const *)&data->owner, 0.0f,
					info->shield_damaged_effect, 0.0f, NULL, NULL);
				word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_damaged_bit, true);
			}
		}

		{
			s_damage_info *info = accumulator->vitality_settings;
			if (shield_damage > info->shield_stun_damage_threshold ||
				object->shield_vitality == 0.0f && body_damage > 0.0001f ||
				definition->side_effect == 3 && data->in_unknown_radius)
			{
				real stun_time = info->shield_stun_time;

				if ((1 << object->type) & 3)
				{
					long actor_index = object->actor_index;
					if (actor_index != NONE)
					{
						byte *bounds = (byte *)character_vitality_settings_get(*(long *)(g_actors->data + (actor_index & 0xffff) * 0x888 + 0x54));

						if (bounds)
							stun_time = *(real *)(bounds + 0x48);
					}
				}
				if (object->shield_stun_ticks != 0x7fff)
				{
					object->shield_stun_ticks = (short)damage_real_to_long(g_game_time_globals->ticks_per_second * stun_time);
				}
			}
		}
	}

	s_damage_object *damaged = DAMAGE_OBJECT(object_index);
	if (damaged->replication_index != NONE)
		simulation_entity_mark_changed(damaged->replication_index, 0x80);
	accumulator->damage = body_damage;
}

/* damages a region: raises its damage level by the damage over the span to
   its next permutation's threshold, and when the level fills, destroys the
   permutations at that threshold */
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

		bool last_permutation = next_threshold == 0.0f;

		real fraction = damage / MAX(previous_threshold - next_threshold, 1.0f / 255.0f);

		if (fraction > 0.0f)
		{
			long level = (long)(fraction * 255.0f + (real)state->damage_level);

			state->damage_level = (byte)PIN(level, 0, 255);

			real seconds = g_game_time_globals->ticks_per_second * region->damage_level_delay;
			long ticks;

			__asm
			{
				fld seconds
				fistp ticks
			}
			state->damage_level_ticks = (short)ticks;
		}

		if (state->damage_level == 0xff)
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

				bool destroy = true;

				if (last_permutation && (region->flags & 4) && damage_object_has_riders(object_index, false, false))
					destroy = false;
				if (!damage_permutation_can_advance_state(region_index, i, info, object_index))
				{
					destroy = false;
					blocked = true;
				}
				if (damage > permutation->body_threshold)
				{
					if (permutation->flags & 0x200000)
					{
						destroy = false;
						blocked = true;
					}
				}
				else if (!(permutation->flags & 0x200000))
				{
					destroy = false;
					blocked = true;
				}
				if (accumulator->flags & 0x400)
				{
					if (permutation->flags & 0x1000000)
					{
						destroy = false;
						blocked = true;
					}
				}
				else if (permutation->flags & 0x800000)
				{
					destroy = false;
					blocked = true;
				}

				if (!(permutation->skip_chance != 0.0f &&
					permutation->skip_chance > (real)random_next(&g_random_seeds->deterministic_seed) * (1.f / 65535.f)))
				{
					if (destroy)
					{
						if (permutation->delay > 0.0f)
						{
							if (state->pending_ticks && state->pending_permutation != i)
								damage_destroy_region_permutation(state->pending_permutation, info, object_index, owner, region_index, accumulator);

							state->pending_permutation = i;

							real seconds = g_game_time_globals->ticks_per_second * permutation->delay;
							long ticks;

							__asm
							{
								fld seconds
								fistp ticks
							}
							state->pending_ticks = ticks;

							if (permutation->effect_index != NONE)
							{
								damage_start_permutation_effect(object_index, permutation->delay_effect_marker, permutation->effect_index, owner,
									(permutation->flags >> 20) & 1);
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

/* applies damage to the region a model region entry (or the damage info's
   default) belongs to; returns the damage left for the body, none if the
   region absorbs it */
// @retail 0xdb090
real damage_route_hit_to_region(s_damage_info *info, void const *region_entry, long object_index, s_damage_owner const *owner,
	real damage, real scale, s_damage_region_accumulator *accumulator)
{
	real region_damage = damage * scale;
	long region_index = info->default_region_index;

	if (region_entry)
		region_index = *(short const *)((byte const *)region_entry + 6);
	if (region_index >= 0 && region_index < info->region_count)
	{
		s_damage_info_region *region = &info->regions[region_index];

		if (region->vitality > 0.0f)
			damage_advance_region_level(info, object_index, owner, region_index, region_damage / region->vitality, accumulator);
		if (region->flags & 1)
			damage = 0.0f;
	}
	return damage;
}

/* whether the damaged region exists in the info and kills outright */
static inline bool damage_region_is_lethal(s_damage_info const *info, long region_index)
{
	return region_index >= 0 && region_index < info->region_count && (info->regions[region_index].flags & 0x80);
}

/* damages an object's body: scales the damage by the body's material,
   applies region damage, takes it off the body and depletes the body when
   it runs out */
// @retail 0xd8cb0
void damage_apply_to_body(long object_index, s_damage_effect_definition const *definition, s_damage_event *data,
	s_damage_region_accumulator *accumulator)
{
	s_damage_info *info = accumulator->vitality_settings;
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	real damage = damage_apply_body_resistance(object_index, (byte const *)accumulator, (byte const *)definition, data);

	if (damage > 0.0f)
	{
		bool ignore_difficulty = definition->category == 1;
		real maximum_body = object_body_capacity(object_index, ignore_difficulty);
		real inverse_maximum_body = maximum_body > 0.0f ? 1.0f / maximum_body : 0.0f;

		void *entry = accumulator->region_entry;

		if (info && entry)
		{
			if (damage_region_is_lethal(info, *(short *)((byte *)entry + 6)) && (definition->flags & 2))
			{
				if (g_current_game_options->state != 1 || object->type != 0 || DAMAGE_OBJECT(object_index)->player_index == NONE)
				{
					*(byte *)&data->attack_category = (*(byte *)&data->attack_category & 0x3f) | 0x40;
					object->body_vitality = 0.0f;
					accumulator->flags |= 0x1c0;
				}
			}
		}

		damage = damage_route_hit_to_region(info, accumulator->region_entry, object_index, &data->owner, damage, inverse_maximum_body,
			accumulator);

		real body_damage = inverse_maximum_body * damage;

		object->body_vitality -= body_damage;
		if ((char)(info->flags & 0x80) != 0 || TEST_FIELD_BIT(object->damage_flags.cannot_die))
		{
			if (0.0001f > object->body_vitality)
				object->body_vitality = 0.0001f;
		}
		s_damage_object *damaged = DAMAGE_OBJECT(object_index);
		if (damaged->replication_index != NONE)
			simulation_entity_mark_changed(damaged->replication_index, 0x40);
		accumulator->body_damage = body_damage;
	}

	s_damage_object *current = DAMAGE_OBJECT(object_index);
	real body_vitality = current->body_vitality;
	real maximum_body_vitality = current->maximum_body_vitality;

	if ((1 << current->type) & 3)
	{
		short team = current->team;
		maximum_body_vitality = game_get_allegiance_modifier(1, team) * maximum_body_vitality;
	}
	if (maximum_body_vitality * body_vitality <= 0.0f)
	{
		if (damage_object_has_riders(object_index, false, false))
		{
			object->damage_flags.defers_vehicle_death = true;
		}
		else if (!TEST_FIELD_BIT(object->damage_flags.body_depleted))
		{
			object_mark_body_depleted(object_index, &data->owner, true, (accumulator->flags >> 10) & 1);
			accumulator->flags |= 1;
		}
	}

	if (damage > accumulator->vitality_settings->body_stun_damage_threshold)
	{
		real stun_time = accumulator->vitality_settings->body_stun_time;

		if (((1 << object->type) & 3) && object->actor_index != NONE)
		{
			byte *bounds = (byte *)character_vitality_settings_get(*(long *)(g_actors->data + (object->actor_index & 0xffff) * 0x888 + 0x54));

			if (bounds)
				stun_time = *(real *)(bounds + 0x40);
		}

		real seconds = g_game_time_globals->ticks_per_second * stun_time;
		long ticks;

		__asm
		{
			fld seconds
			fistp ticks
		}
		object->body_stun_ticks = (short)ticks;
	}

	if ((data->flag_bytes[0] & 1) && object->type == 0)
	{
		long effect_index = ((s_biped_definition const *)g_tag_instances[object->tag_index & 0xffff].bytes)->biped.area_damage_effect.tag_index;

		if (effect_index != NONE &&
			(!TEST_FIELD_BIT(object->damage_flags.body_depleted) && damage > 10.0f || (accumulator->flags & 0x41)))
		{
			effect_start_at_object_position(object_index, (s_effect_owner const *)&data->owner, 0.0f, effect_index, 0.0f, NULL, NULL);
		}
	}
	accumulator->damage -= damage;
}

void effect_start_at_named_marker(s_effect_owner const *owner, long object_index, long marker_name, real scale_a, long tag_index, short unknown18, real scale_b, point3f const *origin, vector3f const *direction);
void effect_new_moving_at_markers(s_effect_owner const *owner, vector3f const *velocity, long marker_count,
	s_effect_marker *markers, long tag_index, long unknown30, real scale_a, real scale_b, point3f const *origin,
	vector3f const *direction, long mode);
void effect_markers_set_vertical(point3f const *point, s_effect_marker *markers);

/* starts a destroyed permutation's effect: attached to the object, or at
   the marker with the object's velocity; the flag is the last parameter because
   retail's four callers evaluate it before the owner and effect pushes */
// @retail 0xd9d60
void damage_start_permutation_effect(long object_index, long marker_name, long effect_index, s_damage_owner const *owner,
	bool at_marker)
{
	if (!at_marker)
	{
		effect_start_at_named_marker((s_effect_owner const *)owner, object_index, marker_name, 1.0f, effect_index, NONE, 1.0f, NULL, NULL);
	}
	else
	{
		s_object_marker marker;
		vector3f velocity;
		s_effect_marker markers[3];

		if (!marker_name)
			marker_name = 0x400054f;
		object_find_markers(object_index, marker_name, &marker, 1, false);
		object_root_read_velocities(object_index, &velocity, NULL);
		effect_markers_set_vertical(&marker.matrix.position, markers);
		markers[2].name = marker_name;
		markers[2].position = marker.matrix.position;
		markers[2].forward = marker.matrix.forward;
		effect_new_moving_at_markers((s_effect_owner const *)owner, &velocity, 3, markers, effect_index, marker_name, 1.0f, 1.0f,
			NULL, NULL, 1);
	}
}

/* a destroyed permutation's area damage, at its marker */
// @retail 0xd9e70
void damage_apply_area_at_marker(long object_index, s_damage_owner const *owner, long definition_index, long marker_name,
	byte unknown)
{
	s_object_marker marker;
	long marker_count = object_find_markers(object_index, marker_name, &marker, 1, false);

	if (marker_name == NONE || marker_name == 0 || marker_count)
	{
		s_damage_event data;

		damage_event_initialize(&data, definition_index);
		data.owner = *owner;
		*(byte *)&data.attack_category = unknown;
		data.scale = 1.0f;
		object_get_root_location(object_index, (s_location *)&data.leaf_index);
		data.origin = marker.matrix.position;
		data.position = marker.matrix.position;
		data.direction = marker.matrix.forward;
		data.ignored_object_index = object_index;
		damage_apply_in_radius(&data, NONE);
	}
}

/* destroys the child objects a destroyed permutation named: those attached
   for the model's permutations of that name */
// @retail 0xd9ff0
void damage_destroy_permutation_children(long object_index, string_handle name)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	long model_index = *(long *)(g_tag_instances[object->tag_index & 0xffff].bytes + 0x38);

	if (model_index != NONE)
	{
		byte *model = g_tag_instances[model_index & 0xffff].bytes;
		long region_count = *(long *)(model + 0x50);

		for (long i = 0; i < region_count; i++)
		{
			byte *region = *(byte **)(model + 0x54) + i * 0x38;
			long permutation_count = *(long *)(region + 0x1c);

			for (long j = 0; j < permutation_count; j++)
			{
				byte *permutation = *(byte **)(region + 0x20) + j * 0x10;

				if (*(string_handle *)permutation == name)
				{
					long child_tag_index = *(long *)(permutation + 0xc);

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

/* the units among an object's children, with their seats */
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
void object_hide_or_show(long object_index, bool flag);
void __stdcall object_region_change_damage_state(long object_index, long region_index, long state, bool flag);
bool object_root_is_in_clusters(long object_index);
void __stdcall object_relink_attached_lights(long object_index, long a, long b, long c, bool d);
bool weapon_barrel_disable(long weapon_index, long barrel_index);
bool weapon_barrel_set_damaged(long weapon_index, long barrel_index);
void item_start_detonation(long object_index);
void __stdcall projectile_trigger_explosion(long projectile_index, bool detach_contrail, real contrail_time); /* projectiles.cpp, projectile_trigger_explosion */
void damage_choose_weighted_constraint(byte const *owner, byte const *target, word mask, word *bits);
void damage_select_constraint_group(byte const *owner, byte const *target, word mask, word *bits);
struct s_time_entry;
void player_request_history_record(s_time_entry *entries, short a, byte b);
struct s_player_request_globals;
extern s_player_request_globals *g_player_request_globals;

/* the unit event handler (its first function takes a unit and an event) */
struct s_unit_event_handler
{
	bool (__stdcall *handle)(long unit_index, void *event);
};

struct s_unit_request_definition;
extern s_unit_request_definition g_unit_request_vehicle_exit_immediate;

s_unit_event_handler *g_unit_request_exit_immediate_slot = (s_unit_event_handler *)&g_unit_request_vehicle_exit_immediate;

/* destroys a permutation of a region: hides it, starts its effects and
   area damage, and applies its side effects to the object (depletes the
   body, drops weapons, ejects riders, destroys attached children) */
// @retail 0xda110
void __stdcall damage_destroy_region_permutation(long permutation_index, s_damage_info *info, long object_index, s_damage_owner const *owner,
	long region_index, s_damage_region_accumulator *accumulator)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_info_region *region = &info->regions[region_index];
	s_damage_info_permutation *permutation = &region->permutations[permutation_index];

	if (g_current_game_options->mode != 4)
	{
		simulation_event_send_section_damage(object_index, region_index, permutation_index, false);
		simulation_object_mark_changed(object_index, 0x100);
		simulation_object_mark_changed(object_index, 0x200);
	}

	s_object_region_state *region_states = (s_object_region_state *)((byte *)object + object->region_states_offset);
	word_flags_set(&region_states[region_index].destroyed_permutations, permutation_index, true);

	if (permutation->affected_part_index != NONE && permutation->damage_state != NONE)
	{
		object_set_physics_at_rest(object_index, false);
		object_region_change_damage_state(object_index, permutation->affected_part_index, permutation->damage_state, false);
		if (((1 << object->type) & 3) && permutation->damage_state >= 3)
		{
			s_unit_definition *definition = (s_unit_definition *)g_tag_instances[object->tag_index & 0xffff].bytes;
			s_unit_child_iterator iterator;

			attached_unit_iterator_begin(object_index, &iterator);
			while (attached_unit_iterator_next(&iterator))
			{
				if (iterator.seat_index != NONE)
				{
					byte *seat = (byte *)definition->unit.seats.address + iterator.seat_index * 0xb0;

					bool seat_ejects = bit_vector_test((dword *)seat, 19);

					if (seat_ejects && *(long *)(seat + 0xac) == permutation->affected_part_index)
						object_hide_or_show(iterator.unit_index, false);
				}
			}
		}
	}

	if (permutation->destruction_effect_index != NONE)
	{
		bool at_marker = bit_vector_test(&permutation->flags, 20);

		damage_start_permutation_effect(object_index, permutation->effect_marker_name, permutation->destruction_effect_index, owner, at_marker);
	}
	if (g_current_game_options->mode != 4 && permutation->area_damage_index != NONE)
	{
		byte damage_source = info->damage_source & 0x3f;

		damage_apply_area_at_marker(object_index, owner, permutation->area_damage_index, permutation->damage_marker_name, damage_source);
	}

	if (permutation->flags & 2)
		byte_flags_set(&object->combat_restrictions[1], 0, true);
	if (permutation->flags & 4)
		byte_flags_set(&object->combat_restrictions[1], 1, true);
	if (permutation->flags & 8)
		byte_flags_set(&object->combat_restrictions[1], 2, true);
	if (permutation->flags & 0x10)
		byte_flags_set(&object->combat_restrictions[1], 3, true);
	if (permutation->flags & 0x400000)
		bit_vector_set(&accumulator->flags, 10, true);

	if (permutation->flags & 0x60)
	{
		long barrel_index = !((permutation->flags >> 5) & 1);

		if ((1 << ((s_damage_object_datum *)g_object_headers->data)[object_index & 0xffff].type) & 3)
		{
			long weapon_index = unit_weapon_in_slot(unit_weapon_view_get(object_index),
				unit_weapon_view_get(object_index)->current_weapon_index);

			if (weapon_index != NONE)
				weapon_barrel_disable(weapon_index, barrel_index);
		}
		else if ((1 << ((s_damage_object_datum *)g_object_headers->data)[object_index & 0xffff].type) & 4)
		{
			weapon_barrel_disable(object_index, barrel_index);
		}
	}
	if (permutation->flags & 0x300)
	{
		long barrel_index = !((permutation->flags >> 8) & 1);

		if ((1 << ((s_damage_object_datum *)g_object_headers->data)[object_index & 0xffff].type) & 3)
		{
			long weapon_index = unit_weapon_in_slot(unit_weapon_view_get(object_index),
				unit_weapon_view_get(object_index)->current_weapon_index);

			if (weapon_index != NONE)
				weapon_barrel_set_damaged(weapon_index, barrel_index);
		}
		else if ((1 << ((s_damage_object_datum *)g_object_headers->data)[object_index & 0xffff].type) & 4)
		{
			weapon_barrel_set_damaged(object_index, barrel_index);
		}
	}
	if (permutation->flags & 0x20000)
	{
		if ((1 << ((s_damage_object_datum *)g_object_headers->data)[object_index & 0xffff].type) & 0x1c)
			item_start_detonation(object_index);
		else if ((1 << ((s_damage_object_datum *)g_object_headers->data)[object_index & 0xffff].type) & 0x20)
			projectile_trigger_explosion(object_index, false, 0.0f);
	}

	if ((1 << ((s_damage_object_datum *)g_object_headers->data)[object_index & 0xffff].type) & 2)
	{
		byte *vehicle = (byte *)DAMAGE_OBJECT(object_index);

		if (permutation->flags & 0x400)
			word_flags_set((word *)(vehicle + 0x352), 0, true);
		if (permutation->flags & 0x800)
			word_flags_set((word *)(vehicle + 0x352), 1, true);
		if (permutation->flags & 0x1000)
			word_flags_set((word *)(vehicle + 0x352), 2, true);
		if (permutation->flags & 0x2000)
			word_flags_set((word *)(vehicle + 0x352), 3, true);
		if (permutation->flags & 0x4000)
			word_flags_set((word *)(vehicle + 0x352), 4, true);
		if (permutation->flags & 0x8000)
			word_flags_set((word *)(vehicle + 0x352), 5, true);
	}

	bool destroyed = false;

	if (permutation->flags & 1)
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
	else if (permutation->flags & 0x10000)
	{
		if (g_current_game_options->state == 1 && damage_object_has_riders(object_index, true, false))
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
		bit_vector_set(&accumulator->flags, 0, true);

	if (permutation->flags & 0x80)
	{
		if (g_current_game_options->mode == 4)
		{
			s_damage_object *current = DAMAGE_OBJECT(object_index);

			bool already_set = bit_vector_test((dword *)current->flags, 0);

			if (!already_set)
			{
				if (object_root_is_in_clusters(object_index))
					object_relink_attached_lights(object_index, 1, 0, 0, false);
				bit_vector_set((dword *)current->flags, 0, true);
				object_refresh_cluster_record(object_index);
			}
		}
		else
		{
			bit_vector_set(&accumulator->flags, 2, true);
		}
	}

	if (permutation->flags & 0x80000)
	{
		for (long child_index = object->first_child_object_index; child_index != NONE; )
		{
			s_damage_object *child = DAMAGE_OBJECT(child_index);

			bool is_child = bit_vector_test((dword *)child->flags, 26);

			if (is_child)
				object_mark_body_depleted(child_index, owner, true, false);
			child_index = child->next_object_index;
		}
	}

	string_handle section_name = permutation->constraint_name;

	if (section_name && section_name != NONE)
	{
		long section_index = NONE;

		for (long i = 0; i < info->joint_count; i++)
		{
			if (*(string_handle *)(info->constraints + i * 0x14 + 4) == section_name)
			{
				section_index = i;
				break;
			}
		}
		if (section_index != NONE)
		{
			long kind = permutation->constraint_action;

			if (kind)
			{
				if (kind > 2)
					word_flags_set((word *)&accumulator->constraints_to_loosen, section_index, true);
				else
					word_flags_set((word *)&accumulator->constraints_to_break, section_index, true);
			}
		}
		else
		{
			switch (permutation->constraint_action)
			{
			case 0:
				break;
			case 2:
				damage_select_constraint_group((byte const *)info, (byte const *)permutation, object->severed_joint_mask, (word *)&accumulator->constraints_to_break);
				break;
			case 4:
				damage_select_constraint_group((byte const *)info, (byte const *)permutation, object->released_joint_mask, (word *)&accumulator->constraints_to_loosen);
				break;
			case 1:
				damage_choose_weighted_constraint((byte const *)info, (byte const *)permutation, object->severed_joint_mask, (word *)&accumulator->constraints_to_break);
				break;
			case 3:
				damage_choose_weighted_constraint((byte const *)info, (byte const *)permutation, object->released_joint_mask, (word *)&accumulator->constraints_to_loosen);
				break;
			default:
				__assume(0);
			}
		}
	}

	string_handle seat_name = permutation->seat_name;

	if (seat_name && seat_name != NONE && ((1 << object->type) & 3))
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
					request.type = 0x1e;
					unit_request_dispatch(iterator.unit_index, &request);
				}
			}
		}
	}

	string_handle child_name = permutation->child_permutation_name;

	if (child_name != NONE && child_name)
		damage_destroy_permutation_children(object_index, child_name);
}

struct s_ai_scale_source;
bool ai_scale_outgoing_damage(long actor_index, real *value, s_ai_scale_source const *source);
real game_engine_damage_scale_between_players(long player_index, long other_index);
bool bit_vector_has_bit(const dword *flags, long bit);
struct s_game_allegiance_globals;
extern s_game_allegiance_globals *g_game_allegiance_globals;

/* a random real in [lower, upper] */
PRIVATE inline real damage_random_range(real lower, real upper)
{
	real random = random_next_real(&g_random_seeds->deterministic_seed, __FILE__, __LINE__);

	return (upper - lower) * random + lower;
}

/* whether two teams are enemies in the campaign's allegiance table (the
   campaign arm of game_is_team_hostile, game_is_team_hostile) */
PRIVATE inline bool damage_teams_hostile(short team_a, short team_b)
{
	bool result = true;

	if (team_a >= 0 && team_a < 16 && team_b >= 0 && team_b < 16)
		result = !bit_vector_has_bit((dword const *)((byte *)g_game_allegiance_globals + 0xc4), team_a * 16 + team_b);
	return result;
}

/* the damage a damage event does to an object before armor: a random
   amount between the definition's bounds, scaled by the event, the owner's
   AI and the game engine; sets *friendly when the team scale applies */
// @retail 0xd9b60
real damage_calculate_base_amount(s_damage_event *data, byte const *definition, long object_index, bool *friendly)
{
	real amount = *(real const *)(definition + 0x10);

	if (amount == *(real const *)(definition + 0x14))
		amount = *(real const *)(definition + 0x10);
	else
		amount = damage_random_range(*(real const *)(definition + 0x10), *(real const *)(definition + 0x14));

	real damage = ((1.0f - data->scale) * *(real const *)(definition + 0xc) + amount * data->scale) *
		data->damage_multiplier;

	if (data->owner.object_index != NONE)
	{
		byte *owner = (byte *)object_try_get(data->owner.object_index, 3);

		if (owner)
		{
			if (*(long *)(owner + 0x24c) != NONE)
				owner = (byte *)DAMAGE_OBJECT(*(long *)(owner + 0x24c));
			if (*(long *)(owner + 0x12c) != NONE)
				ai_scale_outgoing_damage(*(long *)(owner + 0x12c), &damage, (s_ai_scale_source const *)data);
			if (g_current_game_options->state == 1)
			{
				s_damage_object *object = DAMAGE_OBJECT(object_index);

				if (((1 << object->type) & 3) && (bool)((*(dword *)((byte *)object + 0x134) >> 31) & 1) &&
					*(short *)(owner + 0x138) != 1)
				{
					damage = 0.0f;
				}
			}
		}
	}

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		real scale = game_engine_damage_scale_between_players(data->owner.player_index, damage_get_target_player(object_index));

		damage = scale * damage;
		if (scale == 0.0f)
			data->in_unknown_radius = false;
	}
	else
	{
		short team = data->owner.team;

		if (team != NONE && g_current_game_options->state == 1 && damage_teams_hostile(team, 1))
		{
			damage = game_get_campaign_modifier(0) * damage;
			*friendly = true;
		}
	}
	return damage;
}

/* what an object is told about the damage it took */
struct s_damage_report
{
	byte damage_kind;
	byte unknown01[3];
	dword flags;
	long definition_index;
	s_damage_owner owner;
	vector3f direction;
	point3f origin;
	byte unknown30[4];
	real scale;
	real feedback_scale;
	long reaction_animation_index;
	short hit_node_index;
	byte unknown42[2];
	real body_damage;
	real shield_damage;
	real distance;
	long reaction_type;
};

void unit_set_reaction_to_damage(long unit_index, dword flags, s_damage_event const *data, s_damage_report const *report);
void creature_controller_on_death(long arg_0, word arg_1, long arg_2);
void creature_on_lethal_damage(long object_index, dword flags, s_damage_report const *report);

/* the creature branch of the damage report: when the damage has depleted the
   creature's body, starts its death timer (a random time in the tag's range)
   and tells its controller the damage's category; see
   docs/creature_death_timer.md */
#pragma inline_depth(0)
// Starts a random death countdown and informs the creature controller of the fatal hit.
// @retail 0x119280
void creature_on_lethal_damage(long object_index, dword flags, s_damage_report const *report)
{
	s_damage_object *creature = DAMAGE_OBJECT(object_index);
	if (flags & 1)
	{
		byte *tag = g_tag_instances[creature->tag_index & 0xffff].bytes;

		if ((*(real *)(tag + 0x178) > *(real *)(tag + 0x17c) ? *(real *)(tag + 0x178) : *(real *)(tag + 0x17c)) > 0.0f)
		{
			real b = *(real *)(tag + 0x17c);
			real a = *(real *)(tag + 0x178);
			real ticks = ((b - a) * ((real)((g_random_seeds->deterministic_seed = g_random_seeds->deterministic_seed * 0x19660d + 0x3c6ef35f) >> 16) * (1.f / 65535.f)) + a) * g_game_time_globals->ticks_per_second;
			long countdown;
			__asm
			{
				fld ticks
				fistp countdown
			}
			*(short *)((byte *)creature + 0x206) = (short)countdown;
		}
		if (*(long *)((byte *)creature + 0x134) != NONE)
		{
			byte *damage_effect_tag = g_tag_instances[report->definition_index & 0xffff].bytes;
			creature_controller_on_death(object_index, *(word *)(damage_effect_tag + 0x12), report->owner.object_index);
		}
	}
}
#pragma inline_depth(255)

/* reports damage to the object it hit (units and type 12 objects); callers set up its register arguments
   last to first, and retail's damage_force_object_death leas the report, then the accumulator, then the data */
// @retail 0xd9490
void damage_build_object_report(s_damage_event const *data, s_damage_region_accumulator const *accumulator, s_damage_report *report,
	long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);

	report->flags = 0;
	report->definition_index = data->definition_index;
	report->body_damage = accumulator->body_damage;
	report->shield_damage = accumulator->shield_damage;
	report->origin = data->origin;
	report->owner = data->owner;
	report->scale = data->damage_multiplier * data->scale;
	report->feedback_scale = data->feedback_scale;
	report->reaction_animation_index = accumulator->reaction_animation_index;
	report->hit_node_index = (short)accumulator->hit_node_index;
	report->distance = data->distance;
	report->reaction_type = 0;
	if (data->flag_bytes[0] & 1)
		report->direction = data->node_direction;
	else
		report->direction = data->direction;
	report->damage_kind = data->attack_category;

	if (accumulator->flags & 1)
		report->flags |= 1;
	if (accumulator->flags & 4)
		report->flags |= 0x400;
	if (accumulator->flags & 8)
		report->flags |= 2;
	if (data->flag_bytes[0] & 0x80)
		report->flags |= 0x800;
	if (data->flag_bytes[0] & 1)
		report->flags |= 4;
	if (accumulator->flags & 0x10)
		report->flags |= 0x10;
	if (data->flag_bytes[0] & 0x10)
		report->flags |= 0x20;
	if (accumulator->flags & 0x40)
		report->flags |= 0x40;
	if (accumulator->flags & 0x80)
		report->flags |= 0x80;
	if (*(dword const *)data->flag_bytes & 0x2000)
		report->flags |= 0x200;
	if (accumulator->flags & 0x200)
		report->flags |= 0x100;
	if (accumulator->base_damage > 0.0f)
		report->flags |= 8;

	if ((1 << object->type) & 3)
		unit_set_reaction_to_damage(object_index, accumulator->flags, data, report);
	else if ((1 << object->type) & 0x1000)
		creature_on_lethal_damage(object_index, accumulator->flags, report);
}

long unit_inventory_weapon_index(long unit_index, short equipped_slot_index);
void weapon_add_heat_from_hit(long weapon_index, long unit_index);
void __stdcall object_apply_impulse(long object_index, long node_index, point3f const *point, vector3f const *impulse,
	vector3f const *angular_impulse);
void projectile_apply_impulse(long projectile_index, vector3f const *impulse); /* projectiles.cpp, projectile_apply_impulse */
void item_apply_impulse(vector3f const *impulse, long item_index, bool flag);
void __stdcall biped_apply_damage_impulse(long biped_object_index, vector3f const *impulse);
void creature_apply_impulse(long creature_index, vector3f const *impulse);
struct s_statborg;
s_statborg *game_engine_get_statborg();
void __stdcall game_engine_score_unit_death(void *engine_globals, long object_index, long player_index, word team, byte kind);
void player_hint_on_enemy_kill(long player_index, long object_index, byte kind);
void __stdcall unit_on_damaged(long unit_index, s_damage_report const *report);
void simulation_event_send_damage_aftermath(long object_index, s_damage_report const *report);

#include "hud_messages.h"

/* what follows damage: the recent damage the object took, the impulse the
   damage gives it, the game engine's and the players' notices, and the
   object's own response */
// @retail 0xd9640
void damage_apply_aftermath(s_damage_report const *report, long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	byte *object_definition = g_tag_instances[object->tag_index & 0xffff].bytes;
	byte *definition = g_tag_instances[report->definition_index & 0xffff].bytes;
	real body_damage = report->body_damage;

	if ((report->flags & 1) && !(body_damage > 1.0f))
		body_damage = 1.0f;
	if (body_damage > 0.0001f)
	{
		object->lingering_body_damage = CEILING(body_damage + object->lingering_body_damage, 1.0f);
		object->recent_body_damage = CEILING(object->recent_body_damage + body_damage, 1.0f);
		object->body_damage_ticks = 0;
	}

	if ((report->flags & 1) && report->owner.object_index != NONE)
	{
		s_damage_object *owner = (s_damage_object *)object_try_get(report->owner.object_index, 3);

		if (owner)
		{
			long weapon_index = unit_inventory_weapon_index(report->owner.object_index,
				*(char *)((byte *)DAMAGE_OBJECT(report->owner.object_index) + 0x212));

			if (weapon_index != NONE)
			{
				byte kind = report->damage_kind & 0x3f;

				if (kind == 0x14)
				{
					weapon_add_heat_from_hit(weapon_index, object_index);
				}
				else if (owner->player_index != NONE && g_current_game_options->state == 1 && g_campaign_modifiers_active[8] && kind == 3)
				{
					owner->shield_vitality += 1.0f;
					if (owner->shield_vitality > 3.0f)
						owner->shield_vitality = 3.0f;
				}
			}
		}
	}

	real shield_damage = report->shield_damage;

	if (!TEST_FIELD_BIT(object->damage_flags.overrides_shield_damage_decay))
	{
		if ((report->flags & 2) && !(shield_damage > 1.0f))
			shield_damage = 1.0f;
		if (shield_damage > 0.0001f)
		{
			object->lingering_shield_damage = CEILING(shield_damage + object->lingering_shield_damage, 1.0f);
			object->recent_shield_damage = CEILING(object->recent_shield_damage + shield_damage, 1.0f);
			object->shield_damage_ticks = 0;
		}
	}

	if (*(real *)(object_definition + 0x14) > 0.001f && (report->flags & 0x100))
	{
		vector3f direction = report->direction;
		real scale = *(real *)(definition + 0x40) * *(real *)(object_definition + 0x14);

		if (!(report->flags & 0x200) && scale > 0.001f)
		{
			long type = (char)object->type;
			dword type_mask = 1 << type;

			if (!(type_mask & 0x20))
			{
				object->owner_player_index = report->owner.player_index;
				object->owner_object_index = report->owner.object_index;
				object->owner_team = report->owner.team;
			}
			bool pushable = true;

			if (type_mask & 3)
				pushable = !((*(dword *)((byte *)object + 0x134) >> 19) & 1);
			if (pushable)
			{
				bool large = report->scale > 0.5f && (*(dword *)(definition + 0x14) & 0x20);
				vector3f impulse;
				vector3f lifted_impulse;
				vector3f thrown_impulse;

				impulse.i = direction.i * scale;
				impulse.j = direction.j * scale;
				impulse.k = direction.k * scale;
				if (g_current_game_options->state == 1 && g_campaign_modifiers_active[10])
					scale *= 3.0f;

				direction.k += 0.15f;
				vector3f_normalize_get_length(&direction);
				lifted_impulse.i = direction.i * scale;
				lifted_impulse.j = direction.j * scale;
				lifted_impulse.k = direction.k * scale;
				direction.k += 0.3f;
				vector3f_normalize_get_length(&direction);
				thrown_impulse.i = direction.i * scale;
				thrown_impulse.j = direction.j * scale;
				thrown_impulse.k = direction.k * scale;

				if (!(type_mask & 0x1883) || scale > 0.3f)
				{
					switch (type)
					{
					case 1:
					case 7:
					case 11:
						if (report->flags & 4)
							object_apply_impulse(object_index, NONE, &report->origin, &lifted_impulse, NULL);
						else
							object_apply_impulse(object_index, report->hit_node_index, &report->origin, &impulse, NULL);
						break;
					case 5:
						projectile_apply_impulse(object_index, &thrown_impulse);
						break;
					case 2:
					case 3:
					case 4:
						item_apply_impulse(&thrown_impulse, object_index, large);
						break;
					case 0:
						biped_apply_damage_impulse(object_index, &thrown_impulse);
						break;
					case 12:
						creature_apply_impulse(object_index, &thrown_impulse);
						break;
					}
				}
			}
		}
	}

	if (g_current_game_options->mode != 4 && !(report->flags & 0x800) && ((1 << object->type) & 3) && (report->flags & 1))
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
	if ((1 << object->type) & 3)
		unit_on_damaged(object_index, report);
	if (report->flags & 0x400)
		damage_destroy_object(object_index);
	simulation_event_send_damage_aftermath(object_index, report);
}

enum
{
	k_maximum_damage_markers = 32
};

/* damages an object's regions through the model's damage markers within
   the damage's radius and cone, then its attached children the same way */
// @retail 0xd82e0
void __stdcall damage_distribute_across_markers(s_damage_event *data, real damage, long object_index, s_damage_region_accumulator *accumulator)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_object_definition *object_definition = (s_object_definition *)g_tag_instances[object->tag_index & 0xffff].bytes;
	s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);
	s_damage_definition *jpt = (s_damage_definition *)g_tag_instances[data->definition_index & 0xffff].bytes;
	s_damage_effect_definition *definition = (s_damage_effect_definition *)((byte *)jpt + 0x10);

	if (info && object_definition->model_tag_index != NONE)
	{
		byte *model = g_tag_instances[object_definition->model_tag_index & 0xffff].bytes;
		long marker_count = 0;
		byte marker_indices[k_maximum_damage_markers];
		real marker_scales[k_maximum_damage_markers];

		for (long i = 0; i < *(long *)(model + 0x68); i++)
		{
			byte *entry = *(byte **)(model + 0x6c) + i * 0x1c;
			short region_index = *(short *)(entry + 0xc);
			s_damage_info_region *region = NULL;

			if (region_index >= 0 && region_index < info->region_count)
				region = &info->regions[region_index];
			if (region && !(region->vitality > 0.0f))
				continue;

			s_object_marker marker;

			long marker_name = *(long *)entry;

			if (object_find_markers(object_index, marker_name, &marker, 1, false) == 1)
			{
				vector3f direction;

				direction.i = data->origin.x - marker.matrix.position.x;
				direction.j = data->origin.y - marker.matrix.position.y;
				direction.k = data->origin.z - marker.matrix.position.z;

				real distance = vector3f_normalize_get_length(&direction) - *(real *)(entry + 4);

				if (!(distance > 0.0f))
					distance = 0.0f;
				if (jpt->maximum_radius >= distance &&
					*(real *)(entry + 8) > acos(marker.matrix.forward.k * direction.k +
						marker.matrix.forward.j * direction.j + marker.matrix.forward.i * direction.i))
				{
					real range = jpt->maximum_radius - jpt->minimum_radius;
					real scale;

					if (range > 0.0f)
						scale = 1.0f - (distance - jpt->minimum_radius) / range;
					else
						scale = 1.0f;
					scale = PIN(scale, 0.0f, 1.0f);
					marker_indices[marker_count] = (byte)i;
					marker_scales[marker_count] = scale;
					marker_count++;
				}
			}
		}

		if (marker_count > 0)
		{
			bool friendly = false;
			real amount = damage_calculate_base_amount(data, (byte const *)definition, object_index, &friendly);

			if (global_material_get(data->material_index.m_index))
			{
				amount = damage_get_armor_multiplier(definition->damage_group, definition->damage_group_b,
					*(string_handle *)((byte *)global_material_get_by_index(data->material_index) + 0x10),
					*(string_handle *)((byte *)global_material_get_by_index(data->material_index) + 0x14)) * amount;
			}
			if (amount > 0.0f)
			{
				real total = 0.0f;
				real maximum_body = object_body_capacity(object_index, friendly);
				real scale = (maximum_body > 0.0f ? 1.0f / maximum_body : 0.0f) * amount;
				long i;

				for (i = 0; i < marker_count; i++)
					total += marker_scales[i];
				for (i = 0; i < marker_count; i++)
				{
					byte *entry = *(byte **)(model + 0x6c) + marker_indices[i] * 0x1c;
					real share = 0.0f;

					if (total > 0.0001f)
						share = marker_scales[i] / total * scale;

					if (*(short *)(entry + 0xc) >= 0 && *(short *)(entry + 0xc) < info->region_count)
					{
						damage_advance_region_level(info, object_index, &data->owner, *(short *)(entry + 0xc),
							share / info->regions[*(short *)(entry + 0xc)].vitality, accumulator);
					}
				}
			}
		}
	}

	for (long child_index = object->first_child_object_index; child_index != NONE; )
	{
		s_damage_object *child = DAMAGE_OBJECT(child_index);

		if (TEST_FIELD_BIT(child->object_flags.permutation_child) && !TEST_FIELD_BIT(child->damage_flags.is_invulnerable))
		{
			s_damage_region_accumulator child_accumulator;
			s_damage_report report;

			memset(&child_accumulator, 0, sizeof(child_accumulator));
			damage_distribute_across_markers(data, damage, child_index, &child_accumulator);
			damage_build_object_report(data, &child_accumulator, &report, child_index);
			if (g_current_game_options->mode == 4)
				report.flags &= ~1;
			damage_apply_aftermath(&report, child_index);
			if ((child_accumulator.flags & 4) && g_current_game_options->mode != 4)
				object_request_deletion(child_index);
		}
		child_index = child->next_object_index;
	}
}

bool __stdcall unit_is_facing_along_direction(long object_index, vector3f const *direction);
void __stdcall damage_propagate_to_riders(s_damage_event const *data, long vehicle_index);
void player_shot_log_credit_hit(long player_index, short identifier, long other_player_index);

enum
{
	k_maximum_damage_parents = 16
};

/* damages an object, and the objects it rides in: for each, the shield
   first, then the body and regions, then the aftermath */
// @retail 0xd7b80
void __stdcall damage_apply_to_object(s_damage_event *data, long object_index, short node_index, short unknown0c, short region_entry_index,
	vector3f const *unknown14)
{
	bool body_children = true;
	bool shield_children = true;
	bool friendly = false;
	s_damage_effect_tag *tag = (s_damage_effect_tag *)g_tag_instances[data->definition_index & 0xffff].bytes;
	s_damage_effect_definition *definition = &tag->definition;
	real amount = damage_calculate_base_amount(data, (byte const *)&tag->definition, object_index, &friendly);
	real damage = amount;
	long objects[k_maximum_damage_parents];
	long object_count = 0;
	bool reported = false;

	if ((data->flags & 5) || (data->flags & 0x200))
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

	s_damage_info *target_damage_info = (s_damage_info *)object_get_damage_info(object_index);
	if (target_damage_info)
	{
		body_children = !((target_damage_info->flags >> 4) & 1);
		shield_children = !((target_damage_info->flags >> 6) & 1);
	}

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
			accumulator.flags |= 0x200;

		if (data->shot_identifier != NONE && data->owner.player_index != NONE && ((1 << object->type) & 3) &&
			object->player_index != NONE)
		{
			player_shot_log_credit_hit(data->owner.player_index, data->shot_identifier, object->player_index);
			data->shot_identifier = NONE;
		}

		if (info && object_definition->model_tag_index != NONE)
		{
			byte *model = g_tag_instances[object_definition->model_tag_index & 0xffff].bytes;
			bool region_absorbs = false;

			accumulator.vitality_settings = info;
			if (node_index >= 0 && node_index < info->node_count)
				accumulator.reaction_animation_index = *(short *)(info->nodes + node_index * 0x10);
			if (current_index == object_index)
			{
				if (region_entry_index == NONE)
				{
					data->material_index.m_index = info->default_material_index;
				}
				else
				{
					byte *entry = *(byte **)(model + 0x5c) + region_entry_index * 0x14;

					data->material_index.m_index = *(short *)(entry + 0x10);
					accumulator.region_entry = entry;
				}
			}
			else if (data->flags & 1)
			{
				data->material_index.m_index = info->default_material_index;
			}

			if (i == 0)
			{
				accumulator.unknown0c = unknown0c;
				accumulator.hit_node_index = node_index;
				accumulator.unknown14 = (long)unknown14;
			}
			else
			{
				accumulator.unknown0c = NONE;
				accumulator.hit_node_index = NONE;
				accumulator.unknown14 = 0;
			}

			long region_index = accumulator.region_entry ? *(short *)((byte *)accumulator.region_entry + 6) :
				info->default_region_index;

			if (region_index >= 0 && region_index < info->region_count && (info->regions[region_index].flags & 0x100))
				region_absorbs = true;

			if (damage == 0.0f && i == 0 && object->shield_vitality > 0.0f && !region_absorbs)
			{
				data->material_index = info->shield_material;
				data->remaining_vitality = object->shield_vitality;
			}

			if (damage > 0.0f || data->in_unknown_radius || data->feedback_scale > 0.0f)
			{
				bool kill = (data->flags >> 2) & 1;
				s_damage_object *current = DAMAGE_OBJECT(current_index);

				current->owner_object_index = data->owner.object_index;
				current->owner_player_index = data->owner.player_index;
				current->owner_team = data->owner.team;
				if (friendly)
					accumulator.flags |= 0x20;
				if (data->owner.team != NONE && ((1 << object->type) & 3) &&
					!game_is_team_hostile(object->team, data->owner.team))
				{
					accumulator.flags |= 0x10;
				}

				if (i == 0 && object->parent_object_index == NONE && !(data->flags & 0x200) &&
					definition->side_effect == 2 && unit_is_facing_along_direction(current_index, &data->direction) &&
					!TEST_FIELD_BIT(object->damage_flags.is_invulnerable))
				{
					if (!((1 << ((s_damage_object_datum *)g_object_headers->data)[current_index & 0xffff].type) & 3) ||
						game_is_team_hostile(data->owner.team, DAMAGE_OBJECT(current_index)->team))
					{
						kill = true;
						*(byte *)&data->attack_category = (*(byte *)&data->attack_category & 0x3f) | 0x80;
					}
				}

				if (i + 1 < object_count)
					accumulator.damage = damage_get_rider_multiplier(current_index, objects[i + 1], data) * damage;

				if (!(info->flags & 0x80) && !TEST_FIELD_BIT(object->damage_flags.cannot_die) && kill &&
					!TEST_FIELD_BIT(object->damage_flags.body_depleted))
				{
					object->shield_vitality = 0.0f;
					object_mark_shield_depleted(current_index);
					object->body_vitality = 0.0f;
					object_mark_body_depleted(current_index, &data->owner, !((data->flags >> 7) & 1), false);
					accumulator.flags |= 0x41;
				}

				if (!(data->flags & 0x20) && !(definition->flags & 0x200) && (!region_absorbs || data->in_unknown_radius) &&
					object->maximum_shield_vitality > 0.0f)
				{
					if (i == 0 || shield_children && (info->flags & 1))
						damage_apply_to_shield(current_index, definition, data, &accumulator);
				}

				if (g_current_game_options->mode != 4 &&
					((1 << ((s_damage_object_datum *)g_object_headers->data)[current_index & 0xffff].type) & 2) && i == 0 &&
					accumulator.vitality_settings && (!(data->flags & 0x1000) || (info->flags & 0x100)))
				{
					damage_propagate_to_riders(data, current_index);
				}

				if (!(definition->flags & 0x40) && (i == 0 || body_children && (accumulator.vitality_settings->flags & 2)))
				{
					if ((data->flags & 1) || (data->flags & 0x100))
						damage_distribute_across_markers(data, accumulator.damage, current_index, &accumulator);
					damage_apply_to_body(current_index, definition, data, &accumulator);
				}

				if (!reported &&
					(accumulator.shield_damage > 0.0001f || accumulator.unknown24 > 0.0001f || accumulator.body_damage > 0.0001f))
				{
					if (accumulator.shield_damage > MAX(accumulator.body_damage, accumulator.unknown24))
					{
						data->material_index = accumulator.vitality_settings->shield_material;
						data->remaining_vitality = object->shield_vitality;
					}
					else
					{
						data->remaining_vitality = PIN(object->body_vitality, 0.0f, 1.0f);
					}
					object_wake_with_parents(current_index);
					reported = true;
				}
			}
		}

		if (object->node_index != NONE && (accumulator.constraints_to_break || accumulator.constraints_to_loosen))
			damage_apply_constraint_changes(object_index, accumulator.constraints_to_break, accumulator.constraints_to_loosen);

		s_damage_report report;

		damage_build_object_report(data, &accumulator, &report, current_index);
		if (g_current_game_options->mode == 4)
			report.flags &= ~1;
		damage_apply_aftermath(&report, current_index);
		if ((accumulator.flags & 4) && g_current_game_options->mode != 4)
			object_request_deletion(current_index);
		damage = accumulator.damage;
	}
}

/* passes damage a vehicle takes on to its riders, scaled by their seats'
   entries in its damage info, and to the vehicles it carries */
// @retail 0xdb210
void __stdcall damage_propagate_to_riders(s_damage_event const *data, long vehicle_index)
{
	s_damage_definition *definition = (s_damage_definition *)g_tag_instances[data->definition_index & 0xffff].bytes;
	s_damage_object *vehicle = DAMAGE_OBJECT(vehicle_index);
	s_damage_info *info = (s_damage_info *)object_get_damage_info(vehicle_index);
	byte *parent_unit_tag = g_tag_instances[vehicle->tag_index & 0xffff].bytes;
	s_damage_event rider_data = *data;
	s_unit_child_iterator iterator;

	attached_unit_iterator_begin(vehicle_index, &iterator);
	rider_data.flags |= 0x200;
	while (attached_unit_iterator_next(&iterator))
	{
		long unit_index = iterator.unit_index;
		s_damage_object *unit = DAMAGE_OBJECT(unit_index);
		real delta_x = unit->bounds_center.x - data->origin.x;
		real delta_y = unit->bounds_center.y - data->origin.y;
		real delta_z = unit->bounds_center.z - data->origin.z;
		real distance_squared = delta_z * delta_z + delta_y * delta_y + delta_x * delta_x;

		if (unit->parent_seat_index == NONE || unit_index == data->ignored_object_index)
			continue;
		if ((definition->hit_rules & 1) && unit_index == data->owner.object_index)
			continue;
		if ((definition->hit_rules & 8) && !game_is_team_hostile(unit->team, data->owner.team))
			continue;

		byte *seat = *(byte **)(parent_unit_tag + 0x1cc) + unit->parent_seat_index * 0xb0;

		for (long i = 0; i < info->seat_count; i++)
		{
			byte *entry = info->seats + i * 0x14;

			if (*(long *)entry == *(long *)(seat + 4))
			{
				real radius = *(real *)(entry + 8);
				real scale;

				if (radius * radius > distance_squared)
					scale = *(real *)(entry + 0xc) * definition->inner_rider_multiplier;
				else
					scale = *(real *)(entry + 0x10) * definition->outer_rider_multiplier;
				rider_data.damage_multiplier = data->damage_multiplier * scale;
				damage_apply_to_object(&rider_data, unit_index, NONE, NONE, NONE, NULL);
				break;
			}
		}
	}

	for (long child_index = vehicle->first_child_object_index; child_index != NONE; )
	{
		s_damage_object *child = DAMAGE_OBJECT(child_index);

		if (((1 << child->type) & 2) && child_index != NONE && object_get_damage_info(child_index))
			damage_propagate_to_riders(&rider_data, child_index);
		child_index = child->next_object_index;
	}
}

/* sets or clears whether the objects of an object list, and their
   attached children, can't take damage */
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

/* how many of the model markers of a name an object and its attached
   children are missing */
// @retail 0xd88f0
short __stdcall damage_count_missing_markers(long object_index, long marker_name)
{
	short missing_count = 0;

	for (long index = object_index; index != NONE; )
	{
		s_damage_object_datum *datum = (s_damage_object_datum *)datum_get_inlined(g_object_headers, index);
		s_damage_object *object = NULL;

		if (datum && (1 << datum->type))
		{
			object = datum->object;
			if (object && (object_index == index || TEST_FIELD_BIT(object->object_flags.permutation_child)))
			{
				long model_index = *(long *)(g_tag_instances[object->tag_index & 0xffff].bytes + 0x38);

				if (model_index != NONE)
				{
					byte *model = g_tag_instances[model_index & 0xffff].bytes;
					long marker_count = *(long *)(model + 0x68);

					for (long i = 0; i < marker_count; i++)
					{
						byte *entry = *(byte **)(model + 0x6c) + i * 0x1c;

						if (*(string_handle *)entry == marker_name)
						{
							s_object_marker marker;

							if (!object_find_markers(index, *(string_handle *)entry, &marker, 1, false))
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

/* damages an object's region of a name */
// @retail 0xd8a40
void damage_apply_to_named_region(long object_index, string_handle region_name, real damage)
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
					damage_apply_constraint_changes(object_index, accumulator.constraints_to_break, accumulator.constraints_to_loosen);
				if (accumulator.flags & 4)
					damage_destroy_object(object_index);
			}
		}
	}
}

bool unit_is_playing_death_animation(long unit_index);
void camera_start_fall_observer(long unit_index);

/* kills an object outright with the globals' default damage (falling,
   for one), reporting it as maximum damage */
// Setting `data.flags |= 4` right after `data.unknown54 = 1.0f` (before the accumulator stores) puts the `or edx, 4`
// in retail's place. The `lea`s for damage_build_object_report come out in retail's order (report, accumulator, data) only with its
// parameters in the order data, accumulator, report.
// @retail 0xdc0a0
void damage_force_object_death(long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);

	if (!TEST_FIELD_BIT(object->damage_flags.body_depleted))
	{
		byte *damage_globals = *(byte **)((byte *)g_globals_tag + 0x144);

		if (*(long *)(damage_globals + 0x14) != NONE)
		{
			bool unknown = ((1 << object->type) & 3) ? unit_is_playing_death_animation(object_index) : false;

			if ((1 << object->type) & 1)
			{
				vector3f velocity;

				object_root_read_velocities(object_index, &velocity, NULL);
				if (*((byte *)object + 0x3dc) == 1 && -velocity.k > *(real *)(damage_globals + 0x5c) &&
					object->player_index != NONE)
				{
					camera_start_fall_observer(object_index);
				}
			}

			object_mark_shield_depleted(object_index);
			object->body_vitality = 0.0f;
			object_mark_body_depleted(object_index, g_damage_owner_none, true, false);

			s_damage_event data;
			s_damage_region_accumulator accumulator;
			s_damage_report report;

			damage_event_initialize(&data, *(long *)(damage_globals + 0x14));
			memset(&accumulator, 0, sizeof(accumulator));
			data.scale = 1.0f;
			data.flags |= 4;
			accumulator.shield_damage = 1.0f;
			accumulator.body_damage = 1.0f;
			accumulator.reaction_animation_index = NONE;
			accumulator.flags = 0x49;
			accumulator.base_damage = 3.4028235e38f;
			damage_build_object_report(&data, &accumulator, &report, object_index);
			if (unknown)
				report.reaction_type = 0;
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
vector3f *vector3f_get_any_perpendicular(vector3f const *v, vector3f *out);
long object_get_root(long object_index);

#include "collision_test_points.h"

/* whether the structure blocks damage from the damage's origin to a point
   on an object; around units, four rays offset sideways by the
   definition's spread must all be blocked */
// @retail 0xd6f90
bool damage_path_is_blocked(long object_index, point3f const *point, s_damage_event const *data)
{
	s_damage_definition *definition = (s_damage_definition *)g_tag_instances[data->definition_index & 0xffff].bytes;
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_collision_test_result collision;

	if (((1 << object->type) & 3) && definition->ray_spread > 0.0001f)
	{
		vector3f offset;
		vector3f side;
		vector3f up;
		real side_scale;
		real up_i;
		real up_scale;
		bool result;

		vector3d_from_points3d(&data->origin, point, &offset);
		vector3f_normalize_get_length(vector3f_get_any_perpendicular(&offset, &side));
		cross3f(&offset, &side, &up);
		vector3f_normalize_get_length(&up);

		for (long i = 0; i < 4; i++)
		{
			collision.surface_type_index = NONE;
			switch (i)
			{
			case 0:
				side_scale = definition->ray_spread;
				offset.i = side.i * side_scale;
				offset.j = side.j * side_scale;
				offset.k = side.k * side_scale;
				break;
			case 1:
				side_scale = -definition->ray_spread;
				offset.i = side.i * side_scale;
				offset.j = side.j * side_scale;
				offset.k = side.k * side_scale;
				break;
			case 2:
				up_i = up.i;
				up_scale = definition->ray_spread;
				offset.i = up_i * up_scale;
				offset.j = up.j * up_scale;
				offset.k = up.k * up_scale;
				break;
			case 3:
				up_i = up.i;
				up_scale = -definition->ray_spread;
				offset.i = up_i * up_scale;
				offset.j = up.j * up_scale;
				offset.k = up.k * up_scale;
				break;
			}

			collision_trace_line(0x4a08c2d, &data->origin, &offset, damage_object_root(object_index), data->ignored_object_index,
				&collision);

			point3f start = collision.point;

			result = collision_test_points(0x14a08c2d, &start, point, damage_object_root(object_index),
				data->ignored_object_index, &collision);
			if (!result)
				break;
		}
		return result;
	}
	else
	{
		collision.surface_type_index = NONE;
		return collision_test_points(0x14a08c2d, &data->origin, point, object_get_root(object_index), data->ignored_object_index,
			&collision);
	}
}

/* whether an object's damage section with these two keys is in the first
   (damage_constraint_is_broken) or second (damage_constraint_is_loosened) of its section masks */
// @retail 0xdb4c0
bool damage_constraint_is_broken(long object_index, long key_a, long key_b)
{
	s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	bool result = false;

	if (info)
	{
		for (long i = 0; i < info->joint_count; i++)
		{
			byte *section = info->constraints + i * 0x14;

			if (*(short *)(section + 0x12) == key_b && *(short *)(section + 0x10) == key_a)
			{
				result = (object->severed_joint_mask & (1 << i)) != 0;
				break;
			}
		}
	}
	return result;
}

// Checks whether damage prevents the given constraint from grouping parts into one rigid body.
// @retail 0xdb540
bool damage_constraint_is_loosened(long object_index, long key_a, long key_b)
{
	s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	bool result = false;

	if (info)
	{
		for (long i = 0; i < info->joint_count; i++)
		{
			byte *section = info->constraints + i * 0x14;

			if (*(short *)(section + 0x12) == key_b && *(short *)(section + 0x10) == key_a)
			{
				result = (object->released_joint_mask & (1 << i)) != 0;
				break;
			}
		}
	}
	return result;
}

/* restores an object's damage state: clears its damage flags and the
   destroyed permutations of its regions that can be restored */
// @retail 0xdb5c0
void object_restore_damage_state(long object_index)
{
	if (g_current_game_options->mode != 4)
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

				if (region->flags & 0x10)
				{
					states[i].destroyed_permutations = 0;
					if (region->restored_part_index != NONE)
						object_region_change_damage_state(object_index, region->restored_part_index, 0, true);
				}
			}
		}
	}
}

/* when no biped is left among a vehicle's children, lets it be destroyed
   again and clears its regions' damage levels */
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
			if ((1 << DAMAGE_OBJECT(iterator.child_index)->type) & 1)
				no_bipeds = false;
		}
		if (no_bipeds)
		{
			s_damage_object *vehicle = DAMAGE_OBJECT(vehicle_index);

			vehicle->damage_flags.defers_vehicle_death = false;
			if (0.25f > vehicle->body_vitality)
				vehicle->body_vitality = 0.25f;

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

/* a permutation destroyed elsewhere (over the network): starts its delayed
   effect, or destroys it here */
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
		if (mode == 1)
		{
			s_damage_info_permutation *permutation = &info->regions[region_index].permutations[permutation_index];

			damage_start_permutation_effect(object_index, permutation->delay_effect_marker, permutation->effect_index, &owner,
				(permutation->flags >> 20) & 1);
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

/* an object's damage per tick: delayed permutations, stun timers, shield
   and body recharge, the regions' damage levels and the recent damage;
   returns whether anything changed */
// @retail 0xd5de0
bool object_advance_timers(long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);
	bool changed = false;

	if (((1 << object->type) & 3) && g_current_game_options->state == 1 && g_campaign_modifiers_active[8] && object->player_index != NONE)
		object->shield_stun_ticks = 10;
	if (info)
	{
		byte *bounds = NULL;

		if (info->region_count > 0)
		{
			long state_count = object->region_states_size / sizeof(s_object_region_state);
			s_object_region_state *state = (s_object_region_state *)((byte *)object + object->region_states_offset);

			for (long i = 0; i < state_count; i++, state++)
			{
				word pending = state->pending;

				if ((word)(pending >> 3) > 0)
				{
					pending = (word)((((pending >> 3) - 1) << 3) | (pending & 7));
					changed = true;
					state->pending = pending;
					if (!(pending & 0xfff8))
					{
						s_damage_object *current = DAMAGE_OBJECT(object_index);
						s_damage_owner owner;

						owner.object_index = current->owner_object_index;
						owner.player_index = current->owner_player_index;
						owner.team = current->owner_team;

						if (damage_permutation_can_advance_state(i, pending & 7, info, object_index))
						{
							s_damage_region_accumulator accumulator;

							memset(&accumulator, 0, sizeof(accumulator));
							damage_destroy_region_permutation(pending & 7, info, object_index, &owner, i, &accumulator);
							if (accumulator.constraints_to_break || accumulator.constraints_to_loosen)
								damage_apply_constraint_changes(object_index, accumulator.constraints_to_break, accumulator.constraints_to_loosen);
							if (accumulator.flags & 4)
								damage_destroy_object(object_index);
						}
					}
				}
			}
		}

		if (((1 << object->type) & 3) && object->actor_index != NONE)
			bounds = (byte *)character_vitality_settings_get(*(long *)(g_actors->data + (object->actor_index & 0xffff) * 0x888 + 0x54));

		if (TEST_FIELD_BIT(object->damage_flags.last_rider_died))
		{
			s_damage_owner owner;

			object_get_damage_owner(object_index, &owner);
			object_mark_body_depleted(object_index, &owner, true, false);
			word_flags_set(&object->damage_flags_word, _damage_object_flag_unknown13_bit, false);
		}
		if (TEST_FIELD_BIT(object->damage_flags.kill_requested) || TEST_FIELD_BIT(object->damage_flags.reactionless_kill_requested) ||
			TEST_FIELD_BIT(object->damage_flags.unscored_kill_requested))
		{
			if (g_current_game_options->mode != 4)
			{
				damage_apply_default_kill(object_index, NULL, TEST_FIELD_BIT(object->damage_flags.reactionless_kill_requested),
					TEST_FIELD_BIT(object->damage_flags.unscored_kill_requested), false);
			}
			word_flags_set(&object->damage_flags_word, _damage_object_flag_unknown5_bit, false);
			word_flags_set(&object->damage_flags_word, _damage_object_flag_unknown6_bit, false);
			word_flags_set(&object->damage_flags_word, _damage_object_flag_unknown10_bit, false);
		}

		long state = g_current_game_options->state;
		real maximum_shield = 1.0f;

		if (state == 2 && ((1 << object->type) & 3) && object->player_index != NONE)
			maximum_shield = game_engine_get_maximum_shield(object->player_index, 2);

		if (!TEST_FIELD_BIT(object->damage_flags.body_depleted) && object->maximum_shield_vitality > 0.0f)
		{
			if (TEST_FIELD_BIT(object->damage_flags.shield_double_charged))
			{
				object->shield_vitality += 2.0f / (g_game_time_globals->ticks_per_second * 2.0f);
				if (object->shield_vitality >= 3.0f)
				{
					object->shield_vitality = 3.0f;
					word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_double_charged_bit, false);
					word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_recharging_bit, false);
				}
				else
				{
					word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_recharging_bit, true);
					changed = true;
				}
			}
			else if (object->shield_vitality > maximum_shield && state == 2)
			{
				long player_index = unit_get_player_index(object_index);
				real drain = 2.0f / (g_game_time_globals->ticks_per_second * 90.0f);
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
				simulation_object_mark_changed(object_index, 0x80);
				changed = true;
			}
			else if (maximum_shield > object->shield_vitality)
			{
				short stun_ticks = object->shield_stun_ticks;

				if (stun_ticks == 0)
				{
					real rate = bounds ? *(real *)(bounds + 0x6c) : *(real *)((byte *)info + 0xd0);
					real recharge = g_game_time_globals->rate * rate;

					if ((1 << object->type) & 3)
					{
						word team = object->team;

						recharge = game_get_allegiance_modifier(3, team) * recharge;
					}
					if (TEST_FIELD_BIT(object->damage_flags.shield_depleted))
					{
						word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_depleted_bit, false);
						object_set_region_state_flag(object_index, NONE, 2, 0);
					}
					if (!TEST_FIELD_BIT(object->damage_flags.shield_recharging))
					{
						s_damage_owner owner;

						object_get_damage_owner(object_index, &owner);
						effect_start_at_object_position(object_index, (s_effect_owner const *)&owner, 0.0f, *(long *)((byte *)info + 0xb8), 0.0f,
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
					if (!game_is_distributed_client() && stun_ticks != 0x7fff)
					{
						object->shield_stun_ticks = stun_ticks - 1;
						changed = true;
					}
					word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_recharging_bit, false);
				}
				simulation_object_mark_changed(object_index, 0x80);
			}
			else
			{
				word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_recharging_bit, false);
			}
		}

		if (object->maximum_body_vitality > 0.0f && !TEST_FIELD_BIT(object->damage_flags.body_depleted))
		{
			real maximum_body;
			real rate;

			if (bounds)
			{
				maximum_body = *(real *)(bounds + 0x14);
				rate = *(real *)(bounds + 0x68);
			}
			else
			{
				rate = *(real *)((byte *)info + 0xd4);
				maximum_body = *(real *)((byte *)info + 0x38);
			}
			if (maximum_body > object->body_vitality && rate > 0.0f)
			{
				short stun_ticks = object->body_stun_ticks;

				if (stun_ticks == 0)
				{
					real recharge = g_game_time_globals->rate * rate;

					if ((1 << object->type) & 3)
					{
						word team = object->team;

						recharge = game_get_allegiance_modifier(3, team) * recharge;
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
				simulation_object_mark_changed(object_index, 0x40);
			}
		}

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

						if (*(real *)((byte *)region + 0x2c) > 0.0f)
						{
							real decay = g_game_time_globals->rate * *(real *)((byte *)region + 0x2c) * 255.0f;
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

		/* retail passes the character's vitality properties ([esp+0x14] at
		   0xd6598, NULL for a unit no actor drives), not the damage info */
		bool body_depleted = TEST_FIELD_BIT(object->damage_flags.body_depleted);

		changed |= damage_decay_recent_amounts(body_depleted, &object->recent_body_damage, &object->lingering_body_damage, (char *)&object->body_damage_ticks, bounds);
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

			changed |= damage_decay_recent_amounts(shield_depleted, &object->recent_shield_damage, &object->lingering_shield_damage, (char *)&object->shield_damage_ticks, bounds);
		}
	}
	return changed;
}

/* an object's render model sections by list (physics_model_body_groups.cpp) */
struct s_section_list
{
	byte sections[0x40];
	long count;
};

struct s_section_lists
{
	long count;
	s_section_list lists[256];
	s_section_list unlisted;
};

s_section_lists *physics_model_build_node_section_lists(s_section_lists *lists, long object_index, bool all_sections);

#include "physics_constraint_iterator.h"
long render_model_find_marker_group(long render_model_index, long index);

PRIVATE inline long damage_section_list_size(s_section_lists *lists, long list_index)
{
	return list_index == NONE ? lists->unlisted.count : lists->lists[list_index].count;
}

PRIVATE inline long damage_section_list_entry(s_section_lists *lists, long list_index, long i)
{
	return list_index == NONE ? (char)lists->unlisted.sections[i] : (char)lists->lists[list_index].sections[i];
}

/* the model node a physics node belongs to (a copy of
   render_model_find_marker_group, 0x16d890) */
PRIVATE inline long model_find_physics_node(long model_index, short physics_node)
{
	byte *model = g_tag_instances[model_index & 0xffff].bytes;
	long result = NONE;

	for (long i = 0; i < *(long *)(model + 0x70); i++)
	{
		if ((short)*(char *)(*(byte **)(model + 0x74) + i * 0x10 + 5) == physics_node)
		{
			result = i;
			break;
		}
	}
	return result;
}

/* the model nodes still joined to a node through constraints that hold
   (those whose damage sections are intact) */
// @retail 0xdb810
dword damage_get_connected_nodes(long object_index, long node_index)
{
	byte *object_definition = g_tag_instances[DAMAGE_OBJECT(object_index)->tag_index & 0xffff].bytes;
	dword node_mask = 1 << node_index;
	long model_index = *(long *)(object_definition + 0x38);

	if (model_index != NONE)
	{
		byte *model = g_tag_instances[model_index & 0xffff].bytes;

		if (*(long *)(model + 0x24) != NONE)
		{
			s_section_lists lists;
			byte *physics;
			bool changed;

			physics_model_build_node_section_lists(&lists, object_index, true);
			physics = g_tag_instances[*(long *)(model + 0x24) & 0xffff].bytes;
			node_mask |= 1 << node_index;
			do
			{
				s_physics_constraint_iterator iterator;

				changed = false;
				iterator.physics = g_tag_instances[*(long *)(model + 0x24) & 0xffff].bytes;
				physics_model_constraint_iterator_begin(&iterator);
				for (;;)
				{
					long element_size;
					byte *constraint = damage_constraint_element(&iterator, &element_size);

					if (!constraint)
						break;
					if (!damage_constraint_is_broken(object_index, iterator.type, iterator.index))
					{
						word list_a = *(word *)(constraint + 4);
						if (list_a != 0xffff)
						{
							word list_b = *(word *)(constraint + 6);

							if ((short)list_b != NONE)
							{
								for (long i = 0; i < damage_section_list_size(&lists, (short)list_a); i++)
								{
									for (long j = 0; j < damage_section_list_size(&lists, (short)list_b); j++)
									{
										long section_a = damage_section_list_entry(&lists, (short)list_a, i);
										long section_b = damage_section_list_entry(&lists, (short)list_b, j);

										if (section_a != NONE && section_b != NONE)
										{
											byte *rows = *(byte **)(physics + 0x3c);
											byte *row_a = rows + section_a * 0x90;
											byte *row_b = rows + section_b * 0x90;
											long node_a = model_find_physics_node(*(long *)(object_definition + 0x38), *(short *)(row_a + 2));
											long node_b = model_find_physics_node(*(long *)(object_definition + 0x38), *(short *)(row_b + 2));

											if (node_a != NONE && node_b != NONE)
											{
												dword bit_b = 1 << node_b;
												dword bit_a = 1 << node_a;

												if (((node_mask & bit_a) != 0) ^ ((node_mask & bit_b) != 0))
												{
													node_mask |= bit_a | bit_b;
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
	return node_mask;
}

/* the model node of the object's lowest ranked physics node */
// @retail 0xdbb40
long damage_find_physics_root_node(long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	long result = 0x7fffffff;
	long lowest_rank = 0x7fffffff;
	byte *pointer = g_tag_instances[object->tag_index & 0xffff].bytes;
	byte *const &kept = pointer;
	long model_index = *(long *)(kept + 0x38);

	if (model_index != NONE && object->node_index != NONE)
	{
		long physics_index = *(long *)(g_tag_instances[model_index & 0xffff].bytes + 0x24);

		if (physics_index != NONE)
		{
			byte *physics = g_tag_instances[physics_index & 0xffff].bytes;
			byte *component = g_havok_components->data + (object->node_index & 0xffff) * 0xa0;
			long rigid_body_count = *(long *)(component + 0x74);

			if (rigid_body_count > 0)
			{
				byte *rigid_body = *(byte **)(component + 0x70) + 0x48;

				for (long i = rigid_body_count; i > 0; i--, rigid_body += 0x60)
				{
					long node_count = *(long *)(rigid_body + 4);
					long j = 0;

					if (node_count > 0)
					{
						byte *rows = *(byte **)(physics + 0x3c);
						char *node_indices = *(char **)rigid_body;

						do
						{
							byte *row = rows + node_indices[j] * 0x90;
							long rank = *(short *)row;

							if (rank < lowest_rank)
							{
								lowest_rank = rank;
								result = render_model_find_marker_group(model_index, *(short *)(row + 2));
							}
						} while (++j < node_count);
					}
				}
			}
		}
	}
	return result;
}

struct s_havok_component;

/* a havok component's node matrices and velocities (havok_components.cpp) */
struct s_havok_node_states
{
	dword valid[2];
	transform4x3f matrices[64];
	vector3f linear_velocities[64];
	vector3f angular_velocities[64];
};

void havok_component_node_states_get(s_havok_component *component, s_havok_node_states *states);
void havok_component_node_states_set(s_havok_component *component, s_havok_node_states const *states);
void object_placement_set_defaults(void *data, long tag_index, long object_index, s_effect_owner const *owner);
point3f *object_get_world_position(long object_index, point3f *result);
long __stdcall object_new_from_placement(void *creation);
void __stdcall havok_object_rebuild_component(long object_index, dword flags);
extern s_record_pool *g_havok_components;

/* what a new object is made from (b7930, b7b40) */
struct s_damage_object_creation
{
	byte unknown00[0x1c];
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear_velocity;
	vector3f angular_velocity;
	byte unknown58[0xac - 0x58];
	dword node_mask;
	word section_mask_a;
	word section_mask_b;
	byte unknownb4[4];
	bool has_location;
	byte unknownb9[3];
	long leaf_index;
	long cluster_and_bsp_indices;
};

/* marks damage sections destroyed, and splits off the model nodes no
   longer joined to the object's root as new objects */
// @retail 0xdbc80
void __stdcall damage_apply_constraint_changes(long object_index, short section_mask_a, short section_mask_b)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_object_definition *object_definition = (s_object_definition *)g_tag_instances[object->tag_index & 0xffff].bytes;
	s_damage_info *info = (s_damage_info *)object_get_damage_info(object_index);

	if (info)
	{
		long section_count = info->joint_count;

		for (long i = 0; i < section_count; i++)
		{
			if ((1 << i) & (word)section_mask_a)
				object->severed_joint_mask |= 1 << i;
			if ((1 << i) & *(word const volatile *)&section_mask_b)
				object->released_joint_mask |= 1 << i;
		}
	}

	dword attached_nodes = damage_get_connected_nodes(object_index, damage_find_physics_root_node(object_index));

	if (object_definition->model_tag_index != NONE && object->node_index != NONE)
	{
		s_havok_component *component = (s_havok_component *)(g_havok_components->data + (object->node_index & 0xffff) * 0xa0);
		s_havok_node_states states;

		havok_component_node_states_get(component, &states);
		if (section_mask_a)
		{
			char *node_states;
			long node_count;
			long node_records;
			long i;
			long detached_nodes = 0;

			object_get_region_arrays(object_index, &node_count, (byte **)&node_states, NULL, &node_records);

			for (i = 0; i < node_count; i++)
			{
				if (node_states[i] != NONE)
				{
					if (!(attached_nodes & (1 << i)))
					{
						char *node = (char *)node_records + i * 8;

						node_states[i] = NONE;
						node[0] = NONE;
						node[1] = 0;
						node[2] = 0;
						*(long *)(node + 4) = NONE;
						detached_nodes |= 1 << i;
					}
				}
			}
			if (detached_nodes > 0 && object_definition->crate_object.tag_index != NONE)
			{
				while (detached_nodes != 0)
				{
					long first_node = NONE;
					s_damage_object_creation creation;

					for (i = 0; i < node_count; i++)
					{
						if (detached_nodes & (1 << i))
						{
							first_node = i;
							break;
						}
					}

					dword piece_nodes = damage_get_connected_nodes(object_index, first_node);

					detached_nodes &= ~piece_nodes;
					object_placement_set_defaults(&creation, object_definition->crate_object.tag_index, object_index, 0);
					creation.leaf_index = *(long *)((byte *)object + 0x28);
					creation.cluster_and_bsp_indices = *(long *)((byte *)object + 0x2c);
					creation.has_location = true;
					object_get_world_position(object_index, &creation.position);
					creation.up = *(vector3f *)((byte *)object + 0x7c);
					creation.forward = *(vector3f *)((byte *)object + 0x70);
					object_root_read_velocities(object_index, &creation.linear_velocity, &creation.angular_velocity);
					creation.node_mask = ~piece_nodes;
					creation.section_mask_a = object->severed_joint_mask;
					creation.section_mask_b = object->released_joint_mask;

					long piece_index = object_new_from_placement(&creation);

					if (piece_index != NONE)
					{
						s_damage_object *piece = DAMAGE_OBJECT(piece_index);

						if (piece->node_index != NONE)
						{
							havok_component_node_states_set(
								(s_havok_component *)(g_havok_components->data + (piece->node_index & 0xffff) * 0xa0), &states);
						}
					}
				}
			}

		}
		havok_object_rebuild_component(object_index, 0);
		havok_component_node_states_set(component, &states);
	}
}
