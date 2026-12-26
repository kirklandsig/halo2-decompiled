/* The records of what actors know about the objects around them. A prop (g_props, up to 256) is an object as
   a group of actors knows it. A prop_ref (g_prop_references, up to 1024) is one actor's own knowledge of a
   prop; an actor's prop_refs are chained from its first_prop_ref_index. A tracking (g_prop_trackings, up to 100)
   is the detailed record of a prop that an actor follows closely. */

#ifndef PROPS_H
#define PROPS_H

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "slot_handler.h"
#include "object_queries.h"
#include "actor_props.h"
#include "layout_checks.h"

enum
{
	_facing_directly = 0,
	_facing_closely,
	_facing_toward,
	_facing_sideways,
	_facing_away
};

enum
{
	_detection_none = 0,
	_detection_faint,
	_detection_clear,
	_detection_high,
	k_detection_level_count
};

enum
{
	_prop_speed_still = 0,
	_prop_speed_slow,
	_prop_speed_moderate,
	_prop_speed_fast
};

enum
{
	_prop_distance_immediate = 0,
	_prop_distance_close,
	_prop_distance_medium,
	_prop_distance_far,
	_prop_distance_distant
};

// Only a report of sound makes the listener announce what it heard.
enum
{
	_knowledge_silent = 0,
	_knowledge_heard = 2,
	_knowledge_contact = 4
};

enum
{
	_prop_event_contact = 0,
	_prop_event_fired = 1,
	_prop_event_also_audible = 2,
	_prop_event_scripted = 3
};

enum { _dialogue_projectile_attached = 0xae };

// Bits copied into the prop from object vitality_flags and unit state_flags.
enum
{
	_prop_body_depleted_bit = 2,
	_unit_target_priority_bonus_bit = 8
};

enum
{
	_search_inactive = 0,
	_search_investigation_point = 1
};

enum
{
	_perception_full = 0,
	_perception_limited = 1,
	_perception_blocked = 4,
	_posture_2 = 2,
	k_fast_notice_tier = 2,
	k_clump_prop_limit = 50,
	k_actor_tracked_prop_limit = 8
};

// Types with shared observations can be noticed immediately or when the first member sees them.
enum
{
	_prop_share_immediately = 0,
	_prop_share_on_notice = 1,
	_prop_shared_observation = 0,
	_prop_observation_each_tick = 1,
	_prop_track_by_priority = 2,
	k_prop_no_priority = 0,
	k_prop_default_priority = 1,
	k_prop_high_priority = 3
};

// Indices in g_ai_prop_types_table.
enum
{
	_prop_enemy = 1,
	_prop_ally = 2,
	_prop_projectile = 3,
	_prop_vehicle_without_actor = 4,
	_prop_kind_5 = 5,
	_prop_enemy_body = 6,
	_prop_ally_body = 7,
	_prop_kind_8 = 8
};

enum
{
	_prop_unnoticed = 0,
	_prop_perceived = 1,
	_prop_just_lost = 2,
	_prop_remembered = 3,
	_prop_being_reacquired = 4
};

/* What is known about a prop's object at the last look: where it is, how it moves and what it is doing. */
struct s_actor_object_observation
{
	long sample_ticks;
	point3f position;
	point3f torso_marker_point;
	vector3f velocity;
	union
	{
		s_location location;
		struct { long leaf_index; long cluster_and_bsp; };
	};
	point3f sight_point;
	long vehicle_index;
	long excluded_object_index;
	long sector_index;
	union
	{
		s_path_node_position path_position;
		struct
		{
			point3f path_point;
			short output_index;
			byte unknown56[2];
		};
	};
	bool is_path_location_valid;
	byte unknown59[3];
	short depleted_body_ticks;
	bool has_depleted_body;
	bool has_just_died;
	bool is_below_combat_stance;
	bool is_engaged_in_combat;
	bool has_combat_behavior;
	bool has_fired_recently;
	bool is_flying;
	bool is_vehicle_gunner;
	bool drives_collision_hazard;
	bool has_target_priority_bonus;
	byte has_perception_update;
	bool is_submerged;
	byte unknown6a[2];
};
CHECK_SIZE(s_actor_object_observation, 0x6c);
CHECK_OFFSET(s_actor_object_observation, torso_marker_point, 0x10);
CHECK_OFFSET(s_actor_object_observation, velocity, 0x1c);
CHECK_OFFSET(s_actor_object_observation, location, 0x28);
CHECK_OFFSET(s_actor_object_observation, leaf_index, 0x28);
CHECK_OFFSET(s_actor_object_observation, cluster_and_bsp, 0x2c);
CHECK_OFFSET(s_actor_object_observation, location.cluster_index, 0x2c);
CHECK_OFFSET(s_actor_object_observation, sight_point, 0x30);
CHECK_OFFSET(s_actor_object_observation, vehicle_index, 0x3c);
CHECK_OFFSET(s_actor_object_observation, sector_index, 0x44);
CHECK_OFFSET(s_actor_object_observation, path_position, 0x48);
CHECK_OFFSET(s_actor_object_observation, output_index, 0x54);
CHECK_OFFSET(s_actor_object_observation, is_path_location_valid, 0x58);
CHECK_OFFSET(s_actor_object_observation, has_target_priority_bonus, 0x67);
CHECK_OFFSET(s_actor_object_observation, depleted_body_ticks, 0x5c);
CHECK_OFFSET(s_actor_object_observation, has_combat_behavior, 0x62);

/* How an actor sees a prop that it tracks: sight ratings and times, the target score, and after the prop is
   lost the remembered position and the progress of the search. visibility is the rating of the line of sight,
   with 0 clear, 1 partly clear and 2 through 4 blocked. Times are in game ticks, with NONE for never. */
struct s_prop_tracking_view
{
	short threat_level;
	short object_priority;
	short extra_priority;
	short visibility;
	short visible_ticks;
	byte unknown0a[2];
	long last_detection_time;
	long last_seen_time;
	long first_seen_time;
	byte last_seen_position[0x28 - 0x18];
	short attacker_age_ticks;
	bool is_recent_attacker;
	byte unknown2b;
	vector3f direction_to_object;
	char distance_category;
	char facing_category;
	char speed_category;
	byte approach_category;
	real target_score;
	real interest;
	byte unknown44[0x4c - 0x44];
	bool has_search_failed;
	byte unknown4d[3];
	long unreachable_time;
	real enemy_attention;
	real weighted_damage_taken;
	real unknown5c;
	real strength_advantage;
	bool is_approaching;
	byte unknown65;
	short approach_ticks;
	bool is_joint_search_complete;
	bool is_search_complete;
	byte unknown6a[2];
	bool needs_search_restart;
	bool needs_joint_search_restart;
	byte unknown6e[2];
	short search_mode;
	byte unknown72[0x88 - 0x72];
	bool is_last_position_checked;
	byte unknown89;
	short last_position_detection;
	short last_position_visibility;
	short memory_remaining_ticks;
	short position_check_ticks;
	byte unknown92[2];
	vector3f search_direction;
	short lost_sight_grace_ticks;
	bool has_remembered_position;
	byte unknowna3;
	point3f remembered_position;
	long contact_lost_time;
};
CHECK_SIZE(s_prop_tracking_view, 0xb4);
CHECK_OFFSET(s_prop_tracking_view, threat_level, 0x0);
CHECK_OFFSET(s_prop_tracking_view, object_priority, 0x2);
CHECK_OFFSET(s_prop_tracking_view, extra_priority, 0x4);
CHECK_OFFSET(s_prop_tracking_view, visible_ticks, 0x8);
CHECK_OFFSET(s_prop_tracking_view, last_detection_time, 0xc);
CHECK_OFFSET(s_prop_tracking_view, attacker_age_ticks, 0x28);
CHECK_OFFSET(s_prop_tracking_view, direction_to_object, 0x2c);
CHECK_OFFSET(s_prop_tracking_view, distance_category, 0x38);
CHECK_OFFSET(s_prop_tracking_view, speed_category, 0x3a);
CHECK_OFFSET(s_prop_tracking_view, approach_category, 0x3b);
CHECK_OFFSET(s_prop_tracking_view, target_score, 0x3c);
CHECK_OFFSET(s_prop_tracking_view, interest, 0x40);
CHECK_OFFSET(s_prop_tracking_view, enemy_attention, 0x54);

/* A prop. state is shared by the actors that know the prop. An actor that tracks the prop has a state of its
   own in the tracking, except for the prop types of kind 1 (allies and projectiles). */
struct s_ai_prop
{
	short salt;
	short type;
	short awareness_state;
	byte unknown06[2];
	long object_index;
	short shared_priority;
	byte unknown0e[2];
	long priority_override_end_time;
	long next_index;
	long first_node_index;
	long actor_index;
	short team;
	union { bool is_swarm; byte swarm_flag; };
	union { bool is_hostile; byte hostile_flag; };
	bool has_been_friendly;
	union { bool is_player_controlled; byte player_controlled_flag; };
	union { bool is_ignored; byte ignored_flag; };
	byte unknown27;
	real damage_taken;
	real damage_dealt;
	byte unknown30;
	byte was_gaze_acknowledged;
	bool was_search_start_announced;
	bool was_report_announced;
	bool was_search_outcome_announced;
	byte was_attacker_announced;
	bool is_body_claimed;
	byte unknown37;
	long last_attack_callout_time;
	bool is_allegiance_announcement_pending;
	byte unknown3d[0x58 - 0x3d];
	s_actor_object_observation state;
};
CHECK_OFFSET(s_ai_prop, team, 0x20);
CHECK_SIZE(s_ai_prop, 0xc4);
CHECK_OFFSET(s_ai_prop, type, 0x2);
CHECK_OFFSET(s_ai_prop, awareness_state, 0x4);
CHECK_OFFSET(s_ai_prop, object_index, 0x8);
CHECK_OFFSET(s_ai_prop, shared_priority, 0xc);
CHECK_OFFSET(s_ai_prop, next_index, 0x14);
CHECK_OFFSET(s_ai_prop, first_node_index, 0x18);
CHECK_OFFSET(s_ai_prop, actor_index, 0x1c);
CHECK_OFFSET(s_ai_prop, swarm_flag, 0x22);
CHECK_OFFSET(s_ai_prop, hostile_flag, 0x23);
CHECK_OFFSET(s_ai_prop, player_controlled_flag, 0x25);
CHECK_OFFSET(s_ai_prop, is_ignored, 0x26);
CHECK_OFFSET(s_ai_prop, ignored_flag, 0x26);
CHECK_OFFSET(s_ai_prop, damage_taken, 0x28);
CHECK_OFFSET(s_ai_prop, damage_dealt, 0x2c);
CHECK_OFFSET(s_ai_prop, was_gaze_acknowledged, 0x31);
CHECK_OFFSET(s_ai_prop, state.sample_ticks, 0x58);

/* A prop_ref. Its state is 0 while the actor has not noticed the prop, 1 while it perceives it, 2 for a
   moment after it lost it, 3 while it remembers it and 4 while it is finding it again. Detection normally
   builds notice_progress to 1, but shared awareness can skip the wait. Detection levels run from 0 to 3. */
struct s_prop_datum
{
	short salt;
	byte unknown02[2];
	long actor_index;
	long prop_index;
	short sight_check_priority;
	byte unknown0e[2];
	real notice_progress;
	long tracking_index;
	short type;
	short tracking_priority;
	short recent_event_type;
	short event_remaining_ticks;
	long object_index;
	short state;
	char detection_level;
	char visual_detection_level;
	real distance;
	long next_index;
	long previous_index;
	long next_for_prop;
	long previous_for_prop;
};
CHECK_SIZE(s_prop_datum, 0x3c);
CHECK_OFFSET(s_prop_datum, actor_index, 0x4);
CHECK_OFFSET(s_prop_datum, prop_index, 0x8);
CHECK_OFFSET(s_prop_datum, tracking_index, 0x14);
CHECK_OFFSET(s_prop_datum, recent_event_type, 0x1c);
CHECK_OFFSET(s_prop_datum, event_remaining_ticks, 0x1e);
CHECK_OFFSET(s_prop_datum, object_index, 0x20);
CHECK_OFFSET(s_prop_datum, state, 0x24);
CHECK_OFFSET(s_prop_datum, visual_detection_level, 0x27);
CHECK_OFFSET(s_prop_datum, distance, 0x28);
CHECK_OFFSET(s_prop_datum, next_index, 0x2c);
CHECK_OFFSET(s_prop_datum, previous_index, 0x30);
CHECK_OFFSET(s_prop_datum, next_for_prop, 0x34);
CHECK_OFFSET(s_prop_datum, previous_for_prop, 0x38);

/* The same record under the name that prop_view_get_from_node takes. */
struct s_prop_node : s_prop_datum
{
};

/* A tracking: the actor's own state of the prop, and how the actor sees it. */
struct s_prop_tracking
{
	short salt;
	byte unknown02[2];
	s_actor_object_observation state;
	s_prop_tracking_view view;
};

CHECK_SIZE(s_prop_tracking, 0x124);
CHECK_OFFSET(s_prop_tracking, state, 0x4);
CHECK_OFFSET(s_prop_tracking, view, 0x70);

/* A prop type, indexed by s_prop_datum::type. sight_priority_increment is the priority gained on ticks
   without a full sight check. A tracking_mode of 2 marks the types that need a tracking. */
struct s_prop_type_entry
{
	short id;
	short sight_priority_increment;
	short awareness_sharing_mode;
	short kind;
	short tracking_mode;
	short unknowna[3];
};

extern s_prop_type_entry g_ai_prop_types_table[9];

/* The fields of an actor (an element of g_actors) that the prop code reads. */
struct s_actor_prop_view
{
	byte unknown000[9];
	bool is_awake;
	byte unknown00a[0x44 - 0xa];
	bool is_tracking_update_due;
	byte unknown045[0x48 - 0x45];
	bool can_run_sight_check;
	byte unknown049[0x50 - 0x49];
	short sight_check_threshold;
	byte unknown052[0x58 - 0x52];
	long first_prop_ref_index;
	long tracked_prop_indices[k_actor_tracked_prop_limit];
	long clump_index;
	byte unknown080[0x338 - 0x80];
	long prop_ref_index;
	byte unknown33c[0x34c - 0x33c];
	bool has_detected_threat;
	byte unknown34d[0x350 - 0x34d];
	long lost_contact_ticks;
	byte unknown354[0x684 - 0x354];
	short override_priority;
	short override_ticks;
	short override_direction_type;
	byte unknown68a[2];
	long override_target_index;
	byte unknown690[0x888 - 0x690];
};

/* A macro and not a function, to match the original's code in actor_find_known_prop,
   actor_resolve_object_prop and clump_on_object_deleted. */
#define prop_get(prop_index) ((s_ai_prop *)(g_props->data + ((prop_index) & 0xffff) * sizeof(s_ai_prop)))

inline s_prop_datum *prop_ref_get(long prop_ref_index)
{
	return (s_prop_datum *)(g_prop_references->data + (prop_ref_index & 0xffff) * sizeof(s_prop_datum));
}

inline s_prop_tracking *tracking_get(long tracking_index)
{
	return (s_prop_tracking *)(g_prop_trackings->data + (tracking_index & 0xffff) * sizeof(s_prop_tracking));
}

inline s_actor_prop_view *actor_prop_view_get(long actor_index)
{
	return (s_actor_prop_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_prop_view));
}

s_actor_object_observation *prop_state_get_from_ref(s_prop_datum *datum);

#endif
