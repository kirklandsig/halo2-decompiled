/* These records describe what AI actors know about objects and swarms, called props.
   Start with s_prop_ref, one actor's reference to a prop. It is not the prop itself, which is s_ai_prop.
   The actor's list of references starts at first_prop_ref_index. Each reference links to an s_ai_prop shared
   by the group of actors (the clump). For an object the actor follows closely, it also links to an
   s_prop_tracking that holds the actor's own observations. */

#ifndef PROPS_H
#define PROPS_H

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "slot_handler.h"
#include "object_queries.h"
#include "actor_props.h"
#include "layout_checks.h"

/* How directly the observed object faces the actor (prop_classify_facing). */
enum
{
	_facing_directly = 0,
	_facing_closely,
	_facing_toward,
	_facing_sideways,
	_facing_away
};

/* How clearly the actor sees or hears a prop */
enum
{
	_detection_none = 0,
	_detection_faint,
	_detection_clear,
	_detection_high,
	k_detection_level_count
};

/* How fast an observed object moves. prop_ref_update_tracking draws the lines at 0.1, 0.5 and 1 unit per second. */
enum
{
	_prop_speed_still = 0,
	_prop_speed_slow,
	_prop_speed_moderate,
	_prop_speed_fast
};

/* How far from the actor an observed object is, with lines at 1, 6, 10 and 30 units. */
enum
{
	_prop_distance_immediate = 0,
	_prop_distance_close,
	_prop_distance_medium,
	_prop_distance_far,
	_prop_distance_distant
};

/* How word of an object reaches an actor (actor_update_object_knowledge). Only a report of sound
   makes the listener announce what it heard. */
enum
{
	_knowledge_silent = 0,
	_knowledge_heard = 2,
	_knowledge_contact = 4
};

/* The recent event that drew attention to a prop (s_prop_ref::recent_event_type).
   Unless the listener's squad is deaf, prop_rate_audibility gives _prop_event_also_audible
   the same top rating as gunfire.
   Nothing in src/ sets that value. */
enum
{
	_prop_event_contact = 0,
	_prop_event_fired = 1,
	_prop_event_also_audible = 2,
	_prop_event_scripted = 3
};

/* The spoken line of a character to whom a grenade or other shot has stuck */
enum { _dialogue_projectile_attached = 0xae };

/* A bit copied into the prop from the object's vitality_flags. The prop copies _unit_target_priority_bonus_bit
   (unit_record.h) of a unit too. */
enum { _prop_body_depleted_bit = 2 };

/* Values of s_prop_tracking_view::search_mode */
enum
{
	_search_last_known_position = 0,
	_search_investigation_point = 1
};

/* The line of sight to an object, as ai_rate_line_of_sight returns it. Values 2 to 4 all block the view. */
enum
{
	_perception_full = 0,
	_perception_limited = 1,
	_perception_blocked = 4
};

enum
{
	_posture_full_sight_range = 2, /* The target's posture does not shorten the observer's sight. */
	k_fast_notice_tier = 2, /* The quickest of the actor's three tiers of alertness for noticing props */
	k_clump_prop_limit = 50, /* The most props the clump selects during a regular update. */
	k_actor_tracked_prop_limit = 8
};

/* Types with shared observations can be noticed immediately or when the first member sees them. */
enum
{
	_prop_share_immediately = 0,
	_prop_share_on_notice = 1
};

/* Values of s_prop_type_entry::observation_mode. actor_props.cpp has the third, a private observation. */
enum
{
	_prop_shared_observation = 0,
	_prop_observation_each_tick = 1
};

/* A value of s_prop_type_entry::tracking_mode and the priorities a clump gives its props */
enum
{
	_prop_track_by_priority = 2,
	k_prop_no_priority = 0,
	k_prop_default_priority = 1,
	k_prop_high_priority = 3
};

/* Indices in g_ai_prop_types_table. No object gets type 5 or 8. They stand only in the table and in
   actor_get_prop_notice_increment, and their names say how that function times the notice. */
enum
{
	_prop_enemy = 1,
	_prop_ally = 2,
	_prop_projectile = 3,
	_prop_vehicle_without_actor = 4,
	_prop_kind_body_timing = 5,
	_prop_enemy_body = 6,
	_prop_ally_body = 7,
	_prop_kind_immediate_notice = 8
};

/* What an actor knows of a prop (s_prop_ref::state) */
enum
{
	_prop_unnoticed = 0,
	_prop_perceived = 1,
	_prop_just_lost = 2,
	_prop_remembered = 3,
	_prop_being_reacquired = 4
};

/* The clump and individual trackers keep snapshots of the object. The position, sight
   point and torso marker belong to the object itself. Its outermost parent supplies
   the velocity and the location in the level.
   s_prop_observation_view in slot_handler.h is a view of this record without the torso, velocity
   and location. */
struct s_actor_object_observation
{
	long sample_ticks; /* Game tick of the last sample, NONE before the first. */
	point3f position;
	point3f torso_marker_point;
	vector3f velocity;
	union
	{
		s_location location;
		struct
		{
			long leaf_index;
			long cluster_and_bsp;
		};
	};
	point3f sight_point;
	long vehicle_index; /* Vehicle carrying the unit, or NONE. */
	long excluded_object_index; /* Parent unit of an attached object, or NONE for a rider or free object. */
	long sector_index; /* Ground sector, or NONE if unknown. */
	union
	{
		s_path_node_position path_position;
		struct
		{
			point3f path_point;
			short binding_index; /* Selects the object node the point follows, or NONE for world coordinates. */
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
	byte has_perception_update; /* Set on notice, a perception check, contact or heard gunfire. */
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
CHECK_OFFSET(s_actor_object_observation, binding_index, 0x54);
CHECK_OFFSET(s_actor_object_observation, is_path_location_valid, 0x58);
CHECK_OFFSET(s_actor_object_observation, has_target_priority_bonus, 0x67);
CHECK_OFFSET(s_actor_object_observation, depleted_body_ticks, 0x5c);
CHECK_OFFSET(s_actor_object_observation, has_combat_behavior, 0x62);

/* The actor scores each tracked target and remembers where to search after losing sight.
   Visibility is 0 for a clear line of sight, 1 for partial cover and 2 through 4 for a blocked view.
   Times are in game ticks. The sighting, lost contact and unreachable times start at NONE.
   last_detection_time starts at zero and records the last detection at level clear or higher.
   s_prop_view_fields in slot_handler.h reads the last seen position as a path point. */
struct s_prop_tracking_view
{
	short threat_level;
	short auditory_detection_level; /* Detection from sound. */
	short event_detection_level; /* Detection from the recent event. */
	short visibility;
	short visible_ticks; /* Consecutive ticks with at least faint visual detection. */
	byte unknown0a[2];
	long last_detection_time;
	long last_seen_time;
	long first_seen_time;
	s_path_node_position last_seen_position; /* Ground point of the root at last sight. */
	short attacker_age_ticks; /* NONE after the recent attack expires. */
	bool is_recent_attacker;
	byte unknown2b;
	vector3f direction_to_object;
	char distance_category;
	char facing_category;
	char speed_category;
	byte approach_category; /* Radial speed, from fast recession to fast approach. */
	real target_score;
	real interest;
	byte unknown44[0x4c - 0x44];
	bool has_search_failed;
	byte unknown4d[3];
	long unreachable_time; /* Tick of the failed approach, NONE when clear. */
	real enemy_attention;
	real weighted_damage_from_prop; /* Damage the actor takes from this prop. Hits from players count one fifth as much. */
	real unused_tracking_value; /* Set to zero when tracking starts, never read. */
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
	/* s_sighting_view copies the mode and investigation point together. */
	short search_mode;
	/* An investigation point can move with an object. Only a world point keeps its cluster. */
	short investigation_cluster_index;
	long investigation_sector_index;
	s_path_node_position investigation_destination;
	bool is_last_position_checked;
	byte unknown89;
	short last_position_detection;
	short last_position_visibility;
	short memory_remaining_ticks; /* Starts at 30 seconds. The current target loses none until the search ends. */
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
CHECK_OFFSET(s_prop_tracking_view, auditory_detection_level, 0x2);
CHECK_OFFSET(s_prop_tracking_view, event_detection_level, 0x4);
CHECK_OFFSET(s_prop_tracking_view, visible_ticks, 0x8);
CHECK_OFFSET(s_prop_tracking_view, last_detection_time, 0xc);
CHECK_OFFSET(s_prop_tracking_view, last_seen_position, 0x18);
CHECK_OFFSET(s_prop_tracking_view, attacker_age_ticks, 0x28);
CHECK_OFFSET(s_prop_tracking_view, direction_to_object, 0x2c);
CHECK_OFFSET(s_prop_tracking_view, distance_category, 0x38);
CHECK_OFFSET(s_prop_tracking_view, speed_category, 0x3a);
CHECK_OFFSET(s_prop_tracking_view, approach_category, 0x3b);
CHECK_OFFSET(s_prop_tracking_view, target_score, 0x3c);
CHECK_OFFSET(s_prop_tracking_view, interest, 0x40);
CHECK_OFFSET(s_prop_tracking_view, enemy_attention, 0x54);
CHECK_OFFSET(s_prop_tracking_view, investigation_cluster_index, 0x72);
CHECK_OFFSET(s_prop_tracking_view, investigation_sector_index, 0x74);
CHECK_OFFSET(s_prop_tracking_view, investigation_destination, 0x78);
CHECK_OFFSET(s_prop_tracking_view, search_direction, 0x94);

enum { k_search_area_history_count = 5 };

/* The areas that a clump searched last for one object, each as a pair of zone (entry_index)
   and area (block_or_type). A clump copies all five together in s_prop_copy_view. */
struct s_prop_search_history
{
	s_reference areas[k_search_area_history_count];
};
CHECK_SIZE(s_prop_search_history, 0x14);

/* One of 256 shared observations in g_props. The clump shares search history and callouts
   so that another actor can pick up the search without repeating them. */
struct s_ai_prop
{
	short salt;
	short type;
	short awareness_state; /* _prop_perceived once the clump itself has noticed the prop, else _prop_unnoticed. A new reference starts in this state. */
	byte unknown06[2];
	long object_index;
	short shared_priority;
	byte unknown0e[2];
	long priority_override_end_time; /* Game tick when the override expires, or NONE. */
	long next_index; /* Next prop in this clump, or NONE. */
	long first_ref_index; /* The first s_prop_ref of this prop, or NONE. The others follow through next_for_prop. */
	long actor_index; /* Actor controlling the observed object, or NONE. */
	short team;
	union
	{
		bool is_swarm;
		byte swarm_flag;
	};
	union
	{
		bool is_hostile;
		byte hostile_flag;
	};
	bool has_been_friendly;
	union
	{
		bool is_player_controlled;
		byte player_controlled_flag;
	};
	union
	{
		bool is_ignored;
		byte ignored_flag;
	};
	byte unknown27;
	real damage_from_clump; /* Damage the prop takes from members of the clump. */
	real damage_to_clump; /* Damage the prop deals to members of the clump. Each report adds at most 1. */
	byte was_enemy_seen;
	byte was_gaze_acknowledged;
	bool was_search_start_announced;
	bool was_report_announced;
	bool was_search_outcome_announced;
	byte was_attacker_callout_requested;
	bool is_body_claimed;
	byte unknown37;
	long last_attack_callout_time; /* Game tick, NONE before the first callout. */
	bool is_allegiance_announcement_pending;
	byte unknown3d;
	s_prop_search_history history;
	char history_index; /* Next slot to overwrite. */
	char history_count;
	s_reference current_area; /* A zone and an area, both NONE between searches. */
	s_actor_object_observation observation;
};
CHECK_OFFSET(s_ai_prop, history, 0x3e);
CHECK_OFFSET(s_ai_prop, history_index, 0x52);
CHECK_OFFSET(s_ai_prop, history_count, 0x53);
CHECK_OFFSET(s_ai_prop, current_area, 0x54);
CHECK_OFFSET(s_ai_prop, team, 0x20);
CHECK_SIZE(s_ai_prop, 0xc4);
CHECK_OFFSET(s_ai_prop, type, 0x2);
CHECK_OFFSET(s_ai_prop, awareness_state, 0x4);
CHECK_OFFSET(s_ai_prop, object_index, 0x8);
CHECK_OFFSET(s_ai_prop, shared_priority, 0xc);
CHECK_OFFSET(s_ai_prop, next_index, 0x14);
CHECK_OFFSET(s_ai_prop, first_ref_index, 0x18);
CHECK_OFFSET(s_ai_prop, actor_index, 0x1c);
CHECK_OFFSET(s_ai_prop, swarm_flag, 0x22);
CHECK_OFFSET(s_ai_prop, hostile_flag, 0x23);
CHECK_OFFSET(s_ai_prop, player_controlled_flag, 0x25);
CHECK_OFFSET(s_ai_prop, is_ignored, 0x26);
CHECK_OFFSET(s_ai_prop, ignored_flag, 0x26);
CHECK_OFFSET(s_ai_prop, damage_from_clump, 0x28);
CHECK_OFFSET(s_ai_prop, damage_to_clump, 0x2c);
CHECK_OFFSET(s_ai_prop, was_gaze_acknowledged, 0x31);
CHECK_OFFSET(s_ai_prop, was_enemy_seen, 0x30);
CHECK_OFFSET(s_ai_prop, observation.sample_ticks, 0x58);

/* One of 1024 references in g_prop_references. Each belongs to two lists, one for the actor
   and one for the shared prop. NONE ends each list or marks a detached reference.
   Behaviors read the actor's list and the detection levels through s_prop_node_view in slot_handler.h. */
struct s_prop_ref
{
	short salt;
	byte unknown02[2];
	long actor_index;
	long prop_index;
	short sight_check_priority; /* Grows until the actor selects this prop for a sight check. Selection resets it to zero. */
	byte unknown0e[2];
	real notice_progress; /* Reaching 1 triggers notice. Shared awareness can skip the wait. */
	long tracking_index; /* NONE when the actor has no private tracking record. */
	short type;
	short tracking_priority;
	short recent_event_type; /* NONE once event_remaining_ticks runs out. */
	short event_remaining_ticks;
	long object_index;
	short state; /* _prop_unnoticed through _prop_being_reacquired. */
	char detection_level; /* Strongest of sight, sound and event, raised from faint to clear after notice. */
	char visual_detection_level;
	real distance; /* World units from the actor, FLT_MAX before linking. */
	/* References of the same actor. */
	long next_index;
	long previous_index;
	/* References of the same prop. */
	long next_for_prop;
	long previous_for_prop;
};
CHECK_SIZE(s_prop_ref, 0x3c);
CHECK_OFFSET(s_prop_ref, actor_index, 0x4);
CHECK_OFFSET(s_prop_ref, prop_index, 0x8);
CHECK_OFFSET(s_prop_ref, tracking_index, 0x14);
CHECK_OFFSET(s_prop_ref, recent_event_type, 0x1c);
CHECK_OFFSET(s_prop_ref, event_remaining_ticks, 0x1e);
CHECK_OFFSET(s_prop_ref, object_index, 0x20);
CHECK_OFFSET(s_prop_ref, state, 0x24);
CHECK_OFFSET(s_prop_ref, visual_detection_level, 0x27);
CHECK_OFFSET(s_prop_ref, distance, 0x28);
CHECK_OFFSET(s_prop_ref, next_index, 0x2c);
CHECK_OFFSET(s_prop_ref, previous_index, 0x30);
CHECK_OFFSET(s_prop_ref, next_for_prop, 0x34);
CHECK_OFFSET(s_prop_ref, previous_for_prop, 0x38);

/* One of 100 records in g_prop_trackings. The actor can keep its own observation after losing sight. */
struct s_prop_tracking
{
	short salt;
	byte unknown02[2];
	s_actor_object_observation observation;
	s_prop_tracking_view view;
};

CHECK_SIZE(s_prop_tracking, 0x124);
CHECK_OFFSET(s_prop_tracking, observation, 0x4);
CHECK_OFFSET(s_prop_tracking, view, 0x70);

/* A prop type, indexed by s_prop_ref::type. The actor adds sight_priority_increment each tick
   it does not select this prop for a sight check. The current target gets an extra increase.
   Types with tracking_mode _prop_track_by_priority compete for the actor's eight tracking slots. */
struct s_prop_type_entry
{
	short id;
	short sight_priority_increment;
	/* The values without a name in this header are in actor_props.cpp, beside the table. */
	short awareness_sharing_mode; /* _prop_share_immediately, _prop_share_on_notice or _prop_individual_notice */
	short observation_mode; /* _prop_shared_observation, _prop_observation_each_tick or _prop_private_observation */
	short tracking_mode; /* _prop_optional_tracking or _prop_track_by_priority */
	short unknowna[3];
};

/* The prop code views an actor in g_actors through these parts of s_actor_view. */
struct s_actor_prop_view
{
	byte unknown000[9];
	bool is_awake;
	byte unknown00a[0x44 - 0xa];
	bool is_tracking_update_due;
	byte unknown045;
	short tracking_update_ticks;
	bool can_run_sight_check;
	byte unknown049[3];
	long creation_time; /* Game tick. */
	short sight_check_threshold;
	byte unknown052[2];
	long character_index;
	long first_prop_ref_index; /* NONE if the actor has no references. */
	long tracked_prop_ref_indices[k_actor_tracked_prop_limit]; /* Reference indices, NONE in free slots. */
	long clump_index;
	byte unknown080[0x338 - 0x80];
	long current_target_prop_ref_index; /* NONE without a target. */
	long target_marker;
	bool has_checked_target_marker;
	byte unknown341[3];
	long threat_prop_ref_index;
	long sight_blocker_index;
	bool has_detected_threat;
	byte unknown34d[0x350 - 0x34d];
	long low_threat_ticks; /* Reset by current contact. NONE stops the count. */
	byte unknown354[0x684 - 0x354];
	/* For override_ticks the actor can override its idle or requested gaze and, below alert activity, its aim.
	   Cover takes precedence. While the actor aims to fire, an override needs a priority of at least 1.
	   Firing at the target can also take precedence over the aim override.
	   A new request takes over unless the running one has a higher priority. */
	short override_priority;
	short override_ticks;
	short override_direction_type; /* _actor_direction_prop, _actor_direction_object or _actor_direction_hazard */
	byte unknown68a[2];
	long override_target_index; /* override_direction_type selects a prop reference or an object index.
	                               The hazard direction ignores this field. */
	byte unknown690[0x888 - 0x690];
};

CHECK_SIZE(s_actor_prop_view, sizeof(s_actor_view));

extern s_prop_type_entry g_ai_prop_types_table[_prop_kind_immediate_notice + 1];

/* These four lookups return a pointer to a shared prop, an actor's reference to it,
   a tracking record or the part of an actor record used by the prop code.
   Each requires a live index. They use only the slot number in its low half and skip the
   salt and range checks of record_pool_lookup.
   prop_get is a macro rather than a function to match the original's code in actor_find_known_prop,
   actor_resolve_object_prop and clump_on_object_deleted. */
#define prop_get(prop_index) \
	((s_ai_prop *)(g_props->data + ((prop_index) & k_record_pool_index_mask) * sizeof(s_ai_prop)))

inline s_prop_ref *prop_ref_get(long prop_ref_index)
{
	return (s_prop_ref *)(g_prop_references->data +
		(prop_ref_index & k_record_pool_index_mask) * sizeof(s_prop_ref));
}

inline s_prop_tracking *tracking_get(long tracking_index)
{
	return (s_prop_tracking *)(g_prop_trackings->data +
		(tracking_index & k_record_pool_index_mask) * sizeof(s_prop_tracking));
}

inline s_actor_prop_view *actor_prop_view_get(long actor_index)
{
	return (s_actor_prop_view *)(g_actors->data +
		(actor_index & k_record_pool_index_mask) * sizeof(s_actor_prop_view));
}

/* Returns the clump's observation for allies, projectiles and untracked objects.
   For other tracked objects it returns this actor's own observation. */
s_actor_object_observation *prop_observation_get_from_ref(s_prop_ref *datum);

#endif
