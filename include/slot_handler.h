/* Actors choose and run behaviors through g_actor_behavior_handler_table. Start with the first five fields
   of s_slot_handler. All handlers share these fields. The kind field (_slot_trigger and the rest in
   actor_behavior.h) tells which record to read. A trigger (0) suggests a behavior. A group (1) chooses
   a child. An action (2) controls the actor itself. Groups and actions start with the whole s_slot_handler.
   Groups and actions for several actors at once are called joint. The handler is the same for all actors.
   Each actor keeps its running behaviors on a stack, one s_slot per level (slot_owner.h).
   A prop is an object the actor knows about. Nearby actors on the same team share the list of props.
   Each actor tracks what it has noticed through its own references (s_prop_node_view).
   The handlers also share the views below of the actor, its vehicle, nearby objects and the other participants. */

#ifndef SLOT_HANDLER_H
#define SLOT_HANDLER_H

#include "object_kinds.h"
#include "base_definitions.h"
#include "actor_datum.h"
#include "real_math_types.h"
#include "matrix_transform.h"
#include "globals.h"
#include "slot_owner.h"
#include "unit_requests.h"
#include "path_point_positions.h"
#include "ai_dialogue_requests.h"
#include "actor_movement_goals.h"
#include "actor_path_movement.h"
#include <math.h>
#include "actor_props.h"
#include "bit_vector.h"
#include "game_allegiances.h"
#include "x87_round.h"
#include "ai_clumps.h"
#include "layout_checks.h"
#include "port_differences.h"

/* Behavior types index the table of handlers and a set with one bit for each allowed type. */
enum
{
	k_slot_type_count = 0x83,
	k_maximum_joint_participants = 10
};

#define k_slot_random_scale (1.f / 65535.f)

/* Each behavior starts its own view of s_slot with this header, followed by its local variables. */
struct s_slot_header
{
	short type;
	short state;
	short child_index;
	byte unknown6[2];
	long time; /* game tick when the behavior started */
};

typedef short (__stdcall *t_slot_priority)(long actor_index);
/* The chooser passes the candidate slot address to the evaluator. On the console,
   the command script evaluator receives the low byte and ignores it.
   The port passes the whole address through t_slot_evaluate_argument. */
typedef short (__stdcall *t_slot_evaluate)(long actor_index, s_slot *slot, bool candidate_slot_byte);
typedef bool (__stdcall *t_slot_start)(long actor_index, s_slot *slot);
typedef void (__stdcall *t_slot_proc)(long actor_index, s_slot *slot);
typedef void (__stdcall *t_slot_notify)(long actor_index, s_slot *slot, bool dynamic_only);
/* Removal callbacks receive the removed index. Joint callbacks use the same word for the joint address. */
typedef void (__stdcall *t_slot_release)(long actor_index, s_slot *slot, long index_or_joint);

/* Joint behaviors share the participant list. Only formations use the steering fields after it. */
struct s_joint_control_view;
typedef void (__stdcall *t_slot_list)(long actor_index, s_slot *slot, s_joint_control_view *list);

/* The caller passes the new slot's address as the last argument of a choose callback.
   On PC a bool would preserve only one byte of the address that some evaluators need. */
typedef PORT_OR_CONSOLE(long, bool) t_slot_choice_argument;
typedef short (__stdcall *t_slot_choose)(long actor_index, short level, t_slot_choice_argument candidate_slot);

/* Stores two kinds of callbacks in the handler records. See the signatures used to call them
   in ai_joint_behaviors.cpp. The shared declaration uses 32-bit argument slots and omits return values.
   choose_child takes the stack level, candidate slot and joint after actor_index and returns a
   behavior choice. gather takes the joint index, behavior and invitation request in those places
   and returns the number of candidates gathered. */
typedef void (__stdcall *t_slot_proc4)(long actor_index, long stack_level_or_joint_index,
	long candidate_or_behavior, long joint_or_request);
typedef short (__stdcall *t_slot_trigger)(long actor_index, s_slot *slot);

/* The chooser passes its candidate slot to a trigger through query and to an evaluator through evaluate_argument.
   Evaluators such as vehicle collect fill the candidate there. */
typedef short (__stdcall *t_slot_query)(long actor_index, long candidate_slot);
typedef short (__stdcall *t_slot_evaluate_argument)(long actor_index, s_slot *slot, long candidate_slot);

/* A trigger (kind 0) returns the behavior to run now, or NONE. Its first five fields
   are shared with s_slot_handler. */
struct s_slot_trigger_handler
{
	short index; /* behavior type */
	short kind;
	long mask;
	long disabled_decision_stamp; /* skip this type during that decision */
	long running_stamp; /* last scan that found this type on the stack */
	union
	{
		t_slot_trigger trigger;
		t_slot_query query;
	};
};

/* At startup each initializer copies its mask into the zero-initialized handler field. */
struct c_slot_mask_initializer
{
	c_slot_mask_initializer(long &mask, long allowed_states)
	{
		mask = allowed_states;
	}
};

/* Groups and actions share this prefix in g_actor_behavior_handler_table. Triggers share only
   its first five fields. The mask selects the alertness and movement states in which the actor
   can run this behavior. */
struct s_slot_handler
{
	short index; /* behavior type */
	short kind;
	long mask;
	long disabled_decision_stamp; /* skip this type during that decision */
	long running_stamp; /* last scan that found this type on the stack */
	t_slot_priority priority;
	union
	{
		t_slot_evaluate evaluate;
		t_slot_evaluate_argument evaluate_argument;
	};
	t_slot_start start;
	t_slot_proc stop;
	short wanted_type; /* group type used to find the insertion level, or NONE */
	byte unknown22[2];
	t_slot_release on_actor_removed;
	t_slot_release on_prop_removed;
	t_slot_release on_object_deleted;
	t_slot_proc on_bsp_locations_cleared;
	t_slot_notify on_position_claims_released;
	long unknown38;
	long is_joint_behavior;
};

/* A group stores one per child. The chooser reads this as s_action_node and can link requests
   through next and order. A nonzero low byte of flags lets the child interrupt another. */
struct s_slot_child
{
	short type;
	short flags;
	short timer_index; /* NONE skips the timer, -2 allows only the group start tick, 0 to 13 index actor timers */
	byte unknown6[2];
	real delay_seconds; /* More than this must pass since the actor timer was last set. Even a losing child resets it. */
	long next; /* address of the next node */
	long order; /* For a linked request, the low short puts it before the child (0), in its place (1) or after it (2). */
};

/* A group (kind 1) chooses a child from its list and the requests for this actor. */
struct s_slot_group_handler
{
	s_slot_handler head;
	t_slot_choose choose;
	long child_count;
	s_slot_child *children;
};

/* A joint group chooses a child for each participant. Its create callback returns the joint index
   or NONE if creation fails. The shared callback types here omit return values. See
   s_joint_group_definition in ai_joint_behaviors.cpp for the signatures used to call them. */
struct s_slot_joint_group_handler
{
	s_slot_group_handler base;
	t_slot_proc create;
	t_slot_release leave;
	t_slot_proc4 choose_child;
	t_slot_proc4 gather;
	short minimum_participants;
	short maximum_participants;
	real invitation_seconds;
};

/* An action (kind 2) is a behavior without children. It makes decisions and controls the actor directly. */
struct s_slot_action_handler
{
	s_slot_handler head;
	t_slot_start on_decision; /* False fails this action for the current decision. */
	t_slot_proc on_behavior_tick;
	t_slot_proc on_control_update;
};

/* Several actors carry out a joint action together. The create callback returns the joint index
   or NONE if creation fails. The update callback returns true if the actor should continue.
   The shared callback types here omit these results. See s_joint_behavior_definition in
   ai_joint_behaviors.cpp for the signatures used to call them. */
struct s_slot_joint_action_handler
{
	s_slot_action_handler base;
	t_slot_proc create;
	t_slot_release leave;
	t_slot_release update;
	t_slot_release tick;
	t_slot_list update_controls;
	t_slot_proc4 gather;
	short minimum_participants;
	short maximum_participants;
	real invitation_seconds;
	long unknown6c; /* padding */
};

/* s_slot_joint_action_handler without the last four bytes. They are only padding behind the other handlers of this
   kind, but behind g_actor_behavior_vehicle_enter the next handler, g_actor_behavior_vehicle_exit, starts there. */
struct s_slot_joint_action_handler_unpadded
{
	s_slot_action_handler base;
	t_slot_proc create;
	t_slot_release leave;
	t_slot_release update;
	t_slot_release tick;
	t_slot_list update_controls;
	t_slot_proc4 gather;
	short minimum_participants;
	short maximum_participants;
	real invitation_seconds;
};
CHECK_SIZE(s_slot_joint_action_handler_unpadded, 0x6c);

/* Walks the actor's unexpired invitations to one behavior type, which is in reference.block_or_type.
   reference.entry_index is NONE before the first one. */
struct s_slot_entry_iterator
{
	long actor_index;
	s_reference reference;
};

/* Each entry starts four bytes before its joint_participant in joint_state. The first overlaps
   the salt (which distinguishes successive uses of the joint slot) and state. Later entries start
   with the preceding participant's score. */
struct s_joint_participant_view
{
	long header_or_previous_score;
	long actor_index;
	short status;
	short priority;
};

/* Formations read joint_state through the overlapping entries above. Their steering data
   starts at 0x80 where s_actor_joint_state reads the shared target. */
struct s_joint_control_view
{
	union
	{
		struct
		{
			short salt;
			short state;
		};
		s_joint_participant_view entries[k_maximum_joint_participants];
	};
	real last_score;
	short participant_count; /* includes accepted guests until they leave */
	byte unknown7e[2];
	bool is_ready_to_advance;
	byte unknown81;
	short mode;
	long start_point_index;
	long end_point_index;
};

/* The character tag stores one set of driving and flight settings per vehicle definition.
   Radii and distances are in world units. */
struct s_character_vehicle_entry
{
	byte unknown00[4];
	long key; /* vehicle definition tag index */
	byte unknown08[4];
	long tag_index; /* vehicle behavior style, or NONE to use the character's style */
	byte flags_low;
	byte unknown11[0x14 - 0x11];
	real clearance_radius;
	real arrival_radius;
	real slowdown_radius;
	real turn_radius;
	real minimum_tangent_distance;
	real waypoint_turn_radius;
	byte unknown2c[0x30 - 0x2c];
	real maximum_yaw; /* degrees */
	real maximum_yaw_change; /* degrees, converted to radians for steering */
	real yaw_scale;
	byte unknown3c[0x44 - 0x3c];
	real goal_facing_distance;
	real lookahead_distance;
	real minimum_flight_turn_scale;
	real maximum_throttle;
	real minimum_approach_scale;
	real minimum_turn_scale;
	real minimum_facing_scale;
	real maximum_throttle_increase;
	real previous_throttle_weight;
	real full_throttle_speed;
	real correction_gain;
	real aiming_angle; /* radians */
	real alignment_range;
	real alignment_range_override;
	real charge_cooldown_time; /* seconds */
	real closing_speed_scale;
	real charge_start_range;
	real charge_continuation_range;
	real ram_time; /* seconds */
	real ram_recovery_time; /* seconds */
	real cover_damage_threshold;
	real preferred_range;
	real distance_grace_time; /* seconds beyond preferred range */
	real minimum_boost_distance;
	real crouch_damage_threshold;
	real minimum_crouch_time; /* seconds */
	real maximum_crouch_time; /* seconds */
	short obstacle_ignore_priority;
	byte unknownb2[0xb4 - 0xb2];
};
CHECK_OFFSET(s_character_vehicle_entry, flags_low, 0x10);
CHECK_OFFSET(s_character_vehicle_entry, clearance_radius, 0x14);
CHECK_OFFSET(s_character_vehicle_entry, arrival_radius, 0x18);
CHECK_OFFSET(s_character_vehicle_entry, slowdown_radius, 0x1c);
CHECK_OFFSET(s_character_vehicle_entry, turn_radius, 0x20);
CHECK_OFFSET(s_character_vehicle_entry, minimum_tangent_distance, 0x24);
CHECK_OFFSET(s_character_vehicle_entry, waypoint_turn_radius, 0x28);
CHECK_OFFSET(s_character_vehicle_entry, maximum_yaw, 0x30);
CHECK_OFFSET(s_character_vehicle_entry, maximum_yaw_change, 0x34);
CHECK_OFFSET(s_character_vehicle_entry, yaw_scale, 0x38);
CHECK_OFFSET(s_character_vehicle_entry, goal_facing_distance, 0x44);
CHECK_OFFSET(s_character_vehicle_entry, lookahead_distance, 0x48);
CHECK_OFFSET(s_character_vehicle_entry, minimum_flight_turn_scale, 0x4c);
CHECK_OFFSET(s_character_vehicle_entry, maximum_throttle, 0x50);
CHECK_OFFSET(s_character_vehicle_entry, minimum_approach_scale, 0x54);
CHECK_OFFSET(s_character_vehicle_entry, minimum_turn_scale, 0x58);
CHECK_OFFSET(s_character_vehicle_entry, minimum_facing_scale, 0x5c);
CHECK_OFFSET(s_character_vehicle_entry, maximum_throttle_increase, 0x60);
CHECK_OFFSET(s_character_vehicle_entry, previous_throttle_weight, 0x64);
CHECK_OFFSET(s_character_vehicle_entry, full_throttle_speed, 0x68);
CHECK_OFFSET(s_character_vehicle_entry, correction_gain, 0x6c);
CHECK_OFFSET(s_character_vehicle_entry, aiming_angle, 0x70);
CHECK_OFFSET(s_character_vehicle_entry, alignment_range, 0x74);
CHECK_OFFSET(s_character_vehicle_entry, ram_time, 0x8c);
CHECK_OFFSET(s_character_vehicle_entry, ram_recovery_time, 0x90);
CHECK_OFFSET(s_character_vehicle_entry, preferred_range, 0x98);
CHECK_OFFSET(s_character_vehicle_entry, distance_grace_time, 0x9c);
CHECK_OFFSET(s_character_vehicle_entry, minimum_boost_distance, 0xa0);
CHECK_SIZE(s_character_vehicle_entry, 0xb4);

struct s_prop_datum;
struct s_actor_object_observation;

/* One reference in g_prop_references links an actor to an object it knows about.
   To find all observers of a prop, start at s_ai_prop::first_node_index and follow
   s_prop_datum::next_for_prop. Both records are in props.h. */
struct s_prop_node_view
{
	byte salt_and_gap[4];
	long actor_index;
	long prop_index;
	byte sight_check_and_notice[8];
	long tracking_index; /* index in g_prop_trackings, or NONE */
	short type;
	byte tracking_priority_and_event[6];
	long object_index;
	short state;
	char detection_level;
	char visual_detection_level; /* Higher means stronger visual detection. */
	real distance;
	long next_index; /* next reference, or NONE */
	byte remaining_link_bytes[0x3c - 0x30];
};
CHECK_SIZE(s_prop_node_view, 0x3c);
CHECK_OFFSET(s_prop_node_view, tracking_index, 0x14);
CHECK_OFFSET(s_prop_node_view, visual_detection_level, 0x27);

/* The actor keeps detection, threat and search information in g_prop_trackings.
   s_prop_tracking_view in props.h shows the separate detection levels for sounds and events
   and the categories for distance, facing, speed and approach. */
struct s_prop_view_fields
{
	short threat_level;
	byte auditory_and_event_detection_levels[0x6 - 0x2];
	short visibility; /* Line of sight, zero when clear. */
	byte visible_ticks_and_gap[4];
	long last_detection_time; /* game ticks */
	long last_seen_time; /* game ticks */
	byte first_seen_time_bytes[sizeof(long)]; /* game ticks */
	s_path_node_position last_seen_position;
	byte recent_attacker_bytes[0x2c - 0x28];
	vector3f direction_to_object;
	byte category_bytes[0x3c - 0x38];
	real target_score;
	byte interest_and_gap[0x4c - 0x40];
	bool has_search_failed;
	byte unreachable_time_and_gap[0x54 - 0x4d];
	real enemy_attention;
	byte damage_and_unused[0x60 - 0x58];
	real strength_advantage;
	byte approach_state[0x68 - 0x64];
	bool is_joint_search_complete;
	bool is_search_complete;
	byte search_flags[0x6d - 0x6a];
	bool needs_joint_search_restart;
	byte unknown6e[0x70 - 0x6e];
	short search_mode;
	short investigation_cluster_index;
	long investigation_sector_index;
	s_path_node_position investigation_destination;
	bool is_last_position_checked;
	byte unknown89[3];
	short last_position_visibility;
};
CHECK_OFFSET(s_prop_view_fields, visibility, 6);
CHECK_OFFSET(s_prop_view_fields, last_detection_time, 0xc);
CHECK_OFFSET(s_prop_view_fields, investigation_cluster_index, 0x72);
CHECK_OFFSET(s_prop_view_fields, investigation_sector_index, 0x74);
CHECK_OFFSET(s_prop_view_fields, investigation_destination.binding_index, 0x84);
CHECK_OFFSET(s_prop_view_fields, last_position_visibility, 0x8c);

/* This view of s_actor_object_observation in props.h skips the torso, velocity and location
   in the level partition tree (BSP). Swarms aim at the sight point. For suppressive fire, actors
   add its height above the target's position to the last position they saw. */
struct s_prop_state_view
{
	long sample_ticks;
	point3f position;
	byte torso_velocity_and_location[0x30 - 0x10];
	union
	{
		point3f sight_point;
		struct
		{
			real sight_point_xy[2];
			real sight_point_z;
		};
	};
	long vehicle_index;
	long excluded_object_index;
	long sector_index;
	s_path_node_position path_position;
};
CHECK_OFFSET(s_prop_state_view, sight_point, 0x30);
CHECK_OFFSET(s_prop_state_view, sight_point_z, 0x38);
CHECK_OFFSET(s_prop_state_view, excluded_object_index, 0x40);
CHECK_OFFSET(s_prop_state_view, sector_index, 0x44);
CHECK_OFFSET(s_prop_state_view, path_position, 0x48);

struct s_checkpoint_unit_view;

/* The object fields read by behaviors. Fields from actor_index onward describe units. */
struct s_slot_object_view
{
	long tag_index;
	byte unknown004[0xc - 0x4];
	long next_object_index;
	long first_child_index;
	long parent_index; /* NONE for an unattached object */
	char parent_node;
	byte unknown019[0x30 - 0x19];
	point3f bounds_center;
	real bounds_radius;
	byte unknown040[0x70 - 0x40];
	vector3f forward;
	byte up[0x88 - 0x7c];
	vector3f velocity;
	byte angular_velocity[0xaa - 0x94]; /* also covers scale, identifier and origin BSP */
	byte type;
	byte unknownab[0xb2 - 0xab];
	byte ai_flags;
	byte unknownb3[0xec - 0xb3];
	real body_vitality;
	real shield_vitality;
	byte unknownf4[0x100 - 0xf4];
	real lingering_body_damage;
	byte unknown104[0x116 - 0x104];
	short node_matrices_offset; /* bytes from the start of the object */
	byte unknown118[0x12c - 0x118];
	long actor_index;
	byte unknown130[0x138 - 0x130];
	short team;
	byte last_noise_priority_bytes[2];
	long player_index;
	byte unknown140[0x18c - 0x140];
	vector3f look_direction;
	byte unknown198[0x1fc - 0x198];
	short seat_index; /* NONE outside a seat */
	byte unknown1fe[0x34f - 0x1fe];
	byte contact_ticks;
	byte unknown350[0x3a0 - 0x350];
	long squad_index;
	byte unknown3a4[0x3b0 - 0x3a4];
	dword blocked_seats; /* one bit per seat */
	dword reserved_seats;
};

/* Participants share a target in the joint. A sighting can identify a prop or a point. */
struct s_actor_joint_target
{
	long object_or_leader_index;
	long partner_or_object_index;
	union
	{
		long prop_ref_index;
		point3f point;
	};
	short sighting_type;
	byte unknown16[2];
};

/* The leader is the first actor in joint_state::participants. This view reads a shared
   target where s_joint_control_view holds formation steering data. */
struct s_actor_joint_state
{
	byte unknown00[4];
	long leader_index;
	byte unknown08[0x80 - 0x8];
	s_actor_joint_target target;
	byte unknown98[0xbc - 0x98];
};

/* Start next_index at the clump's first_actor_index. Each call leaves the last actor found in index. */
struct s_clump_member_iterator
{
	long index;
	long next_index;
};

/* A clump groups nearby actors on the same team. actor_find_next_nearby filters clumps by team,
   then tests each member strictly inside the radius. */
struct s_actor_point_request
{
	byte unknown00[0x10];
	s_clump *clump;
	s_record_pool *pool;
	long datum_index; /* Clump slot with its salt, which distinguishes successive occupants. */
	long slot_index;  /* Slot number alone, used to find the next occupied slot. */
	long group_index;
	s_clump_member_iterator actors;
	short filter;
	short team;
	real radius;
	real radius_squared;
	long current_clump_index;
	point3f point;
	long result_index; /* last actor found, initially NONE */
	real squared_distance; /* from point to the last actor found */
};

CHECK_SIZE(s_actor_point_request, 0x50);
CHECK_OFFSET(s_actor_point_request, clump, 0x10);

extern s_slot_handler *g_actor_behavior_handler_table[k_slot_type_count];

/* Returns true if the actor can run this type of behavior now. The decision must not have disabled
   it, its mask must cover the actor's state and the type must be in the actor's allowed set.
   actor_behavior_get_allowed_types builds that set from the command script or squad when available
   and applies the vehicle or character style. */
inline bool slot_type_enabled(short type)
{
	s_slot_handler *handler = g_actor_behavior_handler_table[type];

	return handler->disabled_decision_stamp != g_actor_behavior_decision_stamp &&
		(handler->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
		(bool)((g_actor_behavior_allowed_types[type >> (long)k_bit_vector_dword_shift] >>
			(type & (long)k_bit_vector_dword_mask)) & 1);
}

/* Draw from the game's deterministic sequence. Both 0 and 1 are possible.
   The seed update is written out here to match the original's code. */
static inline real slot_random(void)
{
	dword *seed = &g_random_seeds->deterministic_seed;

	*seed = k_random_multiplier * *seed + k_random_increment;
	return (real)(*seed >> (long)k_random_result_shift) * k_slot_random_scale;
}

/* Draws a number from lower to upper. */
static inline real slot_random_range(real lower, real upper)
{
	return lower + (upper - lower) * slot_random();
}

/* Search the character and its parents for the vehicle definition. Return NULL if none has it. */
s_character_vehicle_entry *actor_get_character_vehicle_entry(long actor_index, long definition_index);

/* Advance to the next matching invitation whose expiration tick is still ahead, or return NULL. */
s_joint_invitation *joint_next_unexpired_invitation(s_slot_entry_iterator *iterator);

/* Returns true to let the behavior start without any setup. The other defaults below let
   behaviors skip work on stop, removal or a joint tick. The joint update returns true
   to let the actor continue. */
static bool __stdcall slot_start_true(long actor_index, s_slot *slot)
{
	return true;
}

static void __stdcall slot_proc_nothing(long actor_index, s_slot *slot)
{
}

static bool __stdcall slot_joint_update_continue(long actor_index, s_slot *slot, long joint_address)
{
	return true;
}

static void __stdcall slot_release_nothing(long actor_index, s_slot *slot, long index_or_joint)
{
}

/* Shared callbacks return fixed priorities or evaluation results. */
short __stdcall actor_behavior_priority_minimum(long actor_index);
short __stdcall actor_behavior_evaluate_continue(long actor_index, s_slot *slot, bool candidate_slot_byte);
short __stdcall actor_behavior_evaluate_finish(long actor_index, s_slot *slot, bool candidate_slot_byte);

/* Chooses a group's next behavior by priority. An earlier child needs priority above 1 to interrupt
   a child that continues or hands over to another behavior. If the child finishes, the whole list is
   tried. Returns a behavior type, -2 to continue or NONE if the group ends. An abort ends the group
   immediately. */
short __stdcall actor_behavior_choose_prioritized(
	long actor_index, short level, t_slot_choice_argument candidate_slot);

short __stdcall actor_behavior_priority_high(long actor_index);

/* Use the prop's current state for types observed each tick and for untracked props.
   Otherwise use the observation kept by this actor. */
s_actor_object_observation *prop_state_get_from_ref(s_prop_datum *datum);

/* Returns the tracking fields of a reference, found through its tracking_index, or NULL if it is not tracked. */
inline s_prop_view_fields *prop_view_fields_get(long prop_ref_index)
{
	return (s_prop_view_fields *)prop_view_get_by_index(prop_ref_index);
}

/* Returns prop_state_get_from_ref's observation of the object through the behavior view. */
inline s_prop_state_view *prop_node_state(s_prop_node_view *node)
{
	return (s_prop_state_view *)prop_state_get_from_ref((s_prop_datum *)node);
}

/* Return the object's header with object_header_get or the object itself with object_get.
   The index lookups below ignore the salt that distinguishes successive records in a slot.
   They also skip the check that the record is in use. Only unit_try_and_get checks both. */
inline s_object_header_view *object_header_get(long object_index)
{
	return &((s_object_header_view *)g_object_headers->data)[object_index & k_record_pool_index_mask];
}

inline s_slot_object_view *object_get(long object_index)
{
	return (s_slot_object_view *)((s_object_header_view *)g_object_headers->data)
		[object_index & k_record_pool_index_mask].object;
}

/* Return the biped or vehicle, or NULL if the object is gone or of another type. */
inline s_checkpoint_unit_view *unit_try_and_get(long object_index)
{
	s_object_header_view *header = (s_object_header_view *)datum_get_inlined(g_object_headers, object_index);
	s_checkpoint_unit_view *result = NULL;

	if (header && ((1 << header->type) & k_object_unit_mask))
		result = (s_checkpoint_unit_view *)header->object;
	return result;
}

/* Return the matrix for node_index in the object's array of transforms. */
inline transform4x3f *object_node_matrix(s_slot_object_view *object, long node_index)
{
	return (transform4x3f *)((byte *)object + object->node_matrices_offset) + node_index;
}

/* Write the object's forward vector in world space, using the parent node if attached. */
inline void object_get_forward(long object_index, vector3f *forward)
{
	s_slot_object_view *object = object_get(object_index);

	if (object->parent_index == NONE)
		*forward = object->forward;
	else
		matrix_transform_vector(object_node_matrix(object_get(object->parent_index), object->parent_node),
			&object->forward, forward);
}

/* Returns true if the two teams are enemies. NONE is hostile to everyone.
   Campaign teams are enemies unless at peace. The multiplayer game engine decides for itself.
   In other game types different teams are enemies.
   This copy of game_is_team_hostile matches the original's code. */
static inline bool team_is_enemy(short team_a, short team_b)
{
	bool result = true;

	if (team_a == NONE || team_b == NONE)
		return true;

	long mode = g_current_game->game_type;

	if (mode == _game_state_campaign)
	{
		if (team_a >= 0 && team_a < k_allegiance_team_count && team_b >= 0 && team_b < k_allegiance_team_count)
		{
			long bit = team_a * k_allegiance_team_count + team_b;
			result = !bit_vector_has_bit(g_game_allegiance_globals->peace_bits, bit);
		}
	}
	else if (mode == _game_state_multiplayer)
	{
		result = game_engine_is_opposing_team(team_a, team_b);
	}
	else
	{
		result = team_a != team_b;
	}
	return result;
}

/* Return the joint state, clump or prop reference at the given index. These lookups use only
   the slot number. The caller supplies a live index. */
inline s_actor_joint_state *joint_state_get(long joint_index)
{
	return (s_actor_joint_state *)(g_joint_states->data +
		(joint_index & k_record_pool_index_mask) * sizeof(s_actor_joint_state));
}

inline s_clump *clump_get_by_index(long clump_index)
{
	return (s_clump *)(g_clumps->data + (clump_index & k_record_pool_index_mask) * sizeof(s_clump));
}

inline s_prop_node_view *prop_node_get(long prop_ref_index)
{
	return (s_prop_node_view *)(g_prop_references->data +
		(prop_ref_index & k_record_pool_index_mask) * sizeof(s_prop_node_view));
}

/* Walk an actor's references through the behavior view. actor_advance_contact_walk returns the full datum. */
PRIVATE __forceinline s_prop_node_view *actor_next_prop(s_iterator *iterator)
{
	s_prop_node_view *node = NULL;
	long index = iterator->next;
	if (index != NONE)
	{
		node = prop_node_get(index);
		iterator->index = index;
		iterator->next = node->next_index;
	}
	return node;
}

/* Return the tracking fields for this reference, or NULL if the actor is not tracking it. */
inline s_prop_view_fields *prop_node_view(s_prop_node_view *node)
{
	return (s_prop_view_fields *)prop_view_get_from_node((s_prop_datum *)node);
}

/* Compare the two halves of an s_reference as one dword. */
#define REFERENCE_EQUAL(a, b) (*(long *)&(a) == *(long *)&(b))

/* Return the callback's slot or NULL. This form matches the original's code. */
inline s_slot *slot_state_get(s_slot *slot)
{
	if (slot)
		return slot;
	return NULL;
}

/* Returns the actor in a live slot without checking the salt in the high half of actor_index. */
inline s_actor_view *actor_get(long actor_index)
{
	return (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
}

/* Advance to the next actor, or return NULL at the end of the clump. */
inline s_actor_view *clump_next_member(s_clump_member_iterator *iterator)
{
	s_actor_view *member = 0;

	if (iterator->next_index != NONE)
	{
		member = actor_get(iterator->next_index);
		iterator->index = iterator->next_index;
		iterator->next_index = member->next_clump_actor_index;
	}
	return member;
}

/* Clears the actor's movement goal and its path, for the start of a behavior. The second lookup of the actor
   is there to match the original's code. */
inline void actor_reset_state(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_actor_view *movement_actor = actor_get(actor_index);

	actor->has_valid_path = false;
	actor->blocking_object_index = NONE;
	actor->obstacle_action = NONE;
	actor->path_exclusion_mask = 0;
	actor->saved_link_count = 0;
	movement_actor->goal_type = _goal_none;
	movement_actor->route_status = k_route_none;
}

/* Plans a path to the prop and returns true if planning succeeds. The actor ignores the prop
   or its vehicle as an obstacle. Movement of the prop beyond goal_radius in world units forces
   a new goal. Rebuilding the goal clears can_pass_through. Failure marks a tracked prop unreachable. */
bool __stdcall actor_set_prop_goal(long actor_index, long prop_ref_index, real goal_radius, bool can_pass_through);

#endif
