/* Each actor behavior has a handler with callbacks that actor_behavior.cpp and
   aim_assist_and_behavior_choice.cpp use to choose and run it. The callbacks take the actor index first
   and use __stdcall. The behaviors share the views of actors, props, objects and joints defined here. */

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
#include <math.h>
#include "actor_props.h"
#include "object_baked_lighting.h"
#include "biped_airborne.h"
#include "game_allegiances.h"
#include "layout_checks.h"

/* the start of every behavior's slot; s_slot (slot_owner.h) is the whole slot of 0x40 bytes */
struct s_slot_header
{
	short type;
	short state;
	short child_index;
	byte unknown6[2];
	long time;
};

typedef short (__stdcall *t_slot_priority)(long actor_index);
typedef short (__stdcall *t_slot_evaluate)(long actor_index, s_slot *slot, bool active);
typedef bool (__stdcall *t_slot_start)(long actor_index, s_slot *slot);
typedef void (__stdcall *t_slot_proc)(long actor_index, s_slot *slot);
typedef void (__stdcall *t_slot_notify)(long actor_index, s_slot *slot, bool active);
typedef void (__stdcall *t_slot_release)(long actor_index, s_slot *slot, long index);
struct s_slot_target_list;
typedef void (__stdcall *t_slot_list)(long actor_index, s_slot *slot, s_slot_target_list *list);
/* The caller passes the new slot's address as the last argument of a choose callback.
   On PC a bool would preserve only one byte of the address that some evaluators need. */
#if GAME_BUILD
typedef long t_slot_choice_argument;
#else
typedef bool t_slot_choice_argument;
#endif
typedef short (__stdcall *t_slot_choose)(long actor_index, short level, t_slot_choice_argument candidate_slot);
typedef void (__stdcall *t_slot_proc4)(long actor_index, s_slot *slot, long a, long b);
typedef short (__stdcall *t_slot_trigger)(long actor_index, s_slot *slot);
/* trigger and evaluate as aim_assist_and_behavior_choice.cpp calls them, with the argument of the choose
   callback in place of the slot or the flag */
typedef short (__stdcall *t_slot_query)(long actor_index, long argument);
typedef short (__stdcall *t_slot_evaluate_argument)(long actor_index, s_slot *slot, long argument);

/* A handler of kind 0, a trigger: it does nothing itself, but its callback gives the type of the behavior to
   run now, or NONE. unknown8 and unknownc stand where s_slot_handler has its stamps. */
struct s_slot_handler_0
{
	short index;
	short kind;
	long mask;
	long unknown8;
	long unknownc;
	union
	{
		t_slot_trigger trigger;
		t_slot_query query;
	};
};

/* At startup each initializer copies its mask into the zero-initialized handler field. */
struct c_slot_mask_initializer
{
	c_slot_mask_initializer(long &mask, long value)
	{
		mask = value;
	}
};

/* The start of every handler of kind 1 or 2, to which g_actor_behavior_handler_table points. index is the
   behavior type, mask holds the actor states in which it may run, and wanted_type is the type of the group
   it belongs to (actor_behavior_get_insert_level). */
struct s_slot_handler
{
	short index;
	short kind;
	long mask;
	long disabled_decision_stamp;
	long running_stamp;
	t_slot_priority priority;
	union
	{
		t_slot_evaluate evaluate;
		t_slot_evaluate_argument evaluate_argument;
	};
	t_slot_start start;
	t_slot_proc stop;
	short wanted_type;
	byte unknown22[2];
	t_slot_release on_actor_removed;
	t_slot_release on_prop_removed;
	t_slot_release on_object_deleted;
	t_slot_proc on_bsp_locations_cleared;
	t_slot_notify on_position_claims_released;
	long unknown38;
	long is_joint_behavior;
};

/* the handlers by behavior type (actor_behavior.cpp) */
enum
{
	k_slot_type_count = 0x83
};

extern s_slot_handler *g_actor_behavior_handler_table[k_slot_type_count];

/* Tells whether a behavior type may run now: its handler is not marked with the decision stamp, its mask
   covers the actor's state, and its bit in g_actor_behavior_allowed_types is set (globals.h). */
inline bool slot_type_enabled(short type)
{
	s_slot_handler *handler = g_actor_behavior_handler_table[type];

	return handler->disabled_decision_stamp != g_actor_behavior_decision_stamp &&
		(handler->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
		(bool)((g_actor_behavior_allowed_types[type >> 5] >> (type & 31)) & 1);
}

/* the next value, from 0 to 1, of the game's deterministic random sequence (g_random_seeds) */
static inline real slot_random(void)
{
	dword *seed = &g_random_seeds->deterministic_seed;

	*seed = 1664525 * *seed + 1013904223;
	return (real)(*seed >> 16) * (1.f / 65535.f);
}

static inline real slot_random_range(real lower, real upper)
{
	return lower + (upper - lower) * slot_random();
}

#include "x87_round.h"

/* The settings of a character for one vehicle (0xb4 bytes). key is the tag index of the vehicle's definition,
   by which actor_get_character_vehicle_entry (character_tag_accessors.cpp) finds them. */
struct s_tag_element
{
	byte unknown00[4];
	long key;
	byte unknown08[4];
	long tag_index;
	byte flags_low;
	byte unknown11[0x14 - 0x11];
	real clearance_radius;
	real arrival_radius;
	real slowdown_radius;
	real turn_radius;
	real minimum_tangent_distance;
	real waypoint_turn_radius;
	byte unknown2c[0x30 - 0x2c];
	real maximum_yaw;
	real maximum_yaw_change;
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
	real aiming_angle;
	real alignment_range;
	real alignment_range_override;
	real charge_cooldown_time;
	real closing_speed_scale;
	real charge_start_range;
	real charge_continuation_range;
	real ram_time;
	real ram_recovery_time;
	real cover_damage_threshold;
	real preferred_range;
	real distance_grace_time;
	real minimum_boost_distance;
	real crouch_damage_threshold;
	real minimum_crouch_time;
	real maximum_crouch_time;
	short obstacle_ignore_priority;
	byte unknownb2[0xb4 - 0xb2];
};
CHECK_OFFSET(s_tag_element, flags_low, 0x10);
CHECK_OFFSET(s_tag_element, clearance_radius, 0x14);
CHECK_OFFSET(s_tag_element, arrival_radius, 0x18);
CHECK_OFFSET(s_tag_element, slowdown_radius, 0x1c);
CHECK_OFFSET(s_tag_element, turn_radius, 0x20);
CHECK_OFFSET(s_tag_element, minimum_tangent_distance, 0x24);
CHECK_OFFSET(s_tag_element, waypoint_turn_radius, 0x28);
CHECK_OFFSET(s_tag_element, maximum_yaw, 0x30);
CHECK_OFFSET(s_tag_element, maximum_yaw_change, 0x34);
CHECK_OFFSET(s_tag_element, yaw_scale, 0x38);
CHECK_OFFSET(s_tag_element, goal_facing_distance, 0x44);
CHECK_OFFSET(s_tag_element, lookahead_distance, 0x48);
CHECK_OFFSET(s_tag_element, minimum_flight_turn_scale, 0x4c);
CHECK_OFFSET(s_tag_element, maximum_throttle, 0x50);
CHECK_OFFSET(s_tag_element, minimum_approach_scale, 0x54);
CHECK_OFFSET(s_tag_element, minimum_turn_scale, 0x58);
CHECK_OFFSET(s_tag_element, minimum_facing_scale, 0x5c);
CHECK_OFFSET(s_tag_element, maximum_throttle_increase, 0x60);
CHECK_OFFSET(s_tag_element, previous_throttle_weight, 0x64);
CHECK_OFFSET(s_tag_element, full_throttle_speed, 0x68);
CHECK_OFFSET(s_tag_element, correction_gain, 0x6c);
CHECK_OFFSET(s_tag_element, aiming_angle, 0x70);
CHECK_OFFSET(s_tag_element, alignment_range, 0x74);
CHECK_OFFSET(s_tag_element, ram_time, 0x8c);
CHECK_OFFSET(s_tag_element, ram_recovery_time, 0x90);
CHECK_OFFSET(s_tag_element, preferred_range, 0x98);
CHECK_OFFSET(s_tag_element, distance_grace_time, 0x9c);
CHECK_OFFSET(s_tag_element, minimum_boost_distance, 0xa0);
CHECK_SIZE(s_tag_element, 0xb4);

s_tag_element *actor_get_character_vehicle_entry(long owner_index, long key);

/* A child of a group has the layout of s_action_node (aim_assist_and_behavior_choice.h). A nonzero low
   byte of flags lets it interrupt a running child. For a timer index from 0 to 13 in unknown4, the child
   can run if the timer in s_actor_view::times is unset or more than unknown8 seconds have passed.
   NONE skips the timer check and -2 allows only the tick when the group starts. */
struct s_slot_child
{
	short type;
	short flags;
	short unknown4;
	byte unknown6[2];
	real unknown8;
	long unknownc;
	long unknown10;
};

/* a handler of kind 1, a group: choose picks one of its children */
struct s_slot_handler_1
{
	s_slot_handler head;
	t_slot_choose choose;
	long child_count;
	s_slot_child *children;
};

/* A group that several actors run together, built on joint_initiate_b, joint_leave and joint_choose_behavior.
   The added fields are those of s_joint_group_definition (ai_joint_behaviors.cpp): unknown5c and
   unknown5e are the fewest and the most participants, unknown60 is how many seconds an invitation holds. */
struct s_slot_handler_1x
{
	s_slot_handler_1 base;
	t_slot_proc update4c;
	t_slot_release release50;
	t_slot_proc4 proc54;
	t_slot_proc4 proc58;
	short unknown5c;
	short unknown5e;
	real unknown60;
};

/* a handler of kind 2, a behavior without children: the callbacks at its end let the actor act */
struct s_slot_handler_2
{
	s_slot_handler head;
	t_slot_proc on_decision;
	t_slot_proc on_behavior_tick;
	t_slot_proc on_control_update;
};

/* A behavior without children that several actors carry out together, built on joint_initiate, joint_leave,
   joint_update, joint_activate and joint_deactivate. The added fields are those of
   s_joint_behavior_definition (ai_joint_behaviors.cpp): unknown64 and unknown66 are the fewest and the most
   participants, unknown68 is how many seconds an invitation holds. */
struct s_slot_handler_2x
{
	s_slot_handler_2 base;
	t_slot_proc update4c;
	t_slot_release release50;
	t_slot_release release54;
	t_slot_release release58;
	t_slot_list list5c;
	t_slot_proc4 proc60;
	short unknown64;
	short unknown66;
	real unknown68;
	long unknown6c;
};

/* The same without the last four bytes. They are only padding behind the other handlers of this kind, but
   behind g_actor_behavior_vehicle_enter the next handler, g_actor_behavior_vehicle_exit, starts there. */
struct s_slot_handler_2x_6c
{
	s_slot_handler_2 base;
	t_slot_proc update4c;
	t_slot_release release50;
	t_slot_release release54;
	t_slot_release release58;
	t_slot_list list5c;
	t_slot_proc4 proc60;
	short unknown64;
	short unknown66;
	real unknown68;
};
CHECK_SIZE(s_slot_handler_2x_6c, 0x6c);

/* Walks the actor's unexpired invitations to one behavior type, which is in reference.block_or_type.
   reference.entry_index is NONE before the first one. */
struct s_slot_entry_iterator
{
	long actor_index;
	s_reference reference;
};

s_slot_memory_entry *joint_next_unexpired_invitation(s_slot_entry_iterator *iterator);

/* A joint has one entry per participant, with the leader first. entry_count counts current participants. */
struct s_slot_target_entry
{
	long unknown0;
	long actor_index;
	short status;
	byte unknown0a[2];
};

struct s_slot_target_list
{
	union
	{
		struct
		{
			short unknown0;
			short state;
		};
		s_slot_target_entry entries[10];
	};
	byte unknown78[4];
	short entry_count;
	byte unknown7e[2];
	bool is_ready_to_advance;
	byte unknown81;
	short mode;
	long start_point_index;
	long end_point_index;
};

/* trivial callbacks for the handlers */
static bool __stdcall slot_start_true(long actor_index, s_slot *slot)
{
	return true;
}

static void __stdcall slot_proc_nothing(long actor_index, s_slot *slot)
{
}

static bool __stdcall slot_release_true(long actor_index, s_slot *slot, long index)
{
	return true;
}

static void __stdcall slot_release_nothing(long actor_index, s_slot *slot, long index)
{
}

/* callbacks shared by several handlers */
short __stdcall actor_behavior_priority_minimum(long actor_index);
short __stdcall actor_behavior_evaluate_continue(long actor_index, s_slot *slot, bool active);
short __stdcall actor_behavior_evaluate_finish(long actor_index, s_slot *slot, bool active);
short __stdcall actor_behavior_choose_prioritized(long actor_index, short level, t_slot_choice_argument candidate_slot);
short __stdcall actor_behavior_priority_high(long actor_index);

/* The props of an actor (actor_props.cpp): s_prop_node_view is an element of g_prop_references, and
   s_prop_view_fields is what the actor keeps about a prop that it tracks (part of an element of
   g_prop_trackings). prop_view_get_from_node returns NULL for a prop that is not tracked. */
struct s_prop_tracking_view;
struct s_prop_node;

struct s_prop_datum;
struct s_actor_object_observation;
s_actor_object_observation *prop_state_get_from_ref(s_prop_datum *datum);

struct s_prop_node_view
{
	byte unknown00[4];
	long actor_index;
	long prop_index;
	byte unknown0c[8];
	long view_index;
	short type;
	byte unknown1a[6];
	long object_index;
	short state;
	char perception_priority;
	char visibility;
	real distance;
	long next_index;
	byte unknown30[0x3c - 0x30];
};

struct s_prop_view_fields
{
	short threat_level;
	byte unknown02[0x6 - 0x2];
	short visibility_rating;
	byte unknown08[4];
	long last_detection_time;
	long last_seen_time;
	byte unknown14[0x18 - 0x14];
	s_path_node_position last_seen_position;
	byte unknown28[0x2c - 0x28];
	vector3f direction_to_prop;
	byte unknown38[0x3c - 0x38];
	real target_score;
	byte unknown40[0x4c - 0x40];
	bool has_search_failed;
	byte unknown4d[0x54 - 0x4d];
	real enemy_attention;
	byte unknown58[0x60 - 0x58];
	real strength_advantage;
	byte unknown64[0x68 - 0x64];
	bool is_joint_search_finished;
	bool is_search_finished;
	byte search_flags[0x6d - 0x6a];
	bool needs_joint_search_restart;
	byte unknown6e[0x70 - 0x6e];
	short search_mode;
	short investigation_cluster_index;
	long investigation_sector_index;
	s_path_node_position investigation_destination;
	bool is_last_position_checked;
	byte unknown89[3];
	short last_position_sight;
};
CHECK_OFFSET(s_prop_view_fields, last_detection_time, 0xc);
CHECK_OFFSET(s_prop_view_fields, investigation_cluster_index, 0x72);
CHECK_OFFSET(s_prop_view_fields, investigation_sector_index, 0x74);
CHECK_OFFSET(s_prop_view_fields, investigation_destination.output_index, 0x84);

struct s_prop_state_view
{
	long observation_time;
	point3f position;
	byte unknown10[0x38 - 0x10];
	real sight_point_z;
	long vehicle_index;
	long excluded_object_index;
	long sector_index;
	s_path_node_position location;
};
CHECK_OFFSET(s_prop_state_view, excluded_object_index, 0x40);
CHECK_OFFSET(s_prop_state_view, sector_index, 0x44);
CHECK_OFFSET(s_prop_state_view, location, 0x48);

inline s_prop_view_fields *prop_view_fields_get(long index)
{
	return (s_prop_view_fields *)prop_view_get_by_index(index);
}

inline s_prop_state_view *prop_node_state(s_prop_node_view *node)
{
	return (s_prop_state_view *)prop_state_get_from_ref((s_prop_datum *)node);
}

/* the header of an object, an element of g_object_headers */
struct s_object_header_view
{
	short salt;
	byte flags;
	byte type;
	byte unknown04[4];
	byte *object;
};

struct s_slot_object_view
{
	long tag_index;
	byte unknown004[0xc - 0x4];
	long next_object_index;
	long first_child_index;
	long parent_index;
	char parent_node;
	byte unknown019[0x30 - 0x19];
	point3f bounds_center;
	real bounds_radius;
	byte unknown040[0x70 - 0x40];
	vector3f forward;
	byte up[0x88 - 0x7c];
	vector3f velocity;
	byte angular_velocity[0xaa - 0x94];
	byte type;
	byte unknownab[0xb2 - 0xab];
	byte ai_flags;
	byte unknownb3[0xec - 0xb3];
	real body_vitality;
	real shield_vitality;
	byte unknownf4[0x100 - 0xf4];
	real recent_body_damage;
	byte unknown104[0x116 - 0x104];
	short node_matrices_offset;
	byte unknown118[0x12c - 0x118];
	long actor_index;
	byte unknown130[0x138 - 0x130];
	short team;
	byte unknown13a[2];
	long player_index;
	byte unknown140[0x18c - 0x140];
	vector3f look_direction;
	byte unknown198[0x1fc - 0x198];
	short seat_index;
	byte unknown1fe[0x34f - 0x1fe];
	byte contact_ticks;
	byte unknown350[0x3a0 - 0x350];
	long squad_index;
	byte unknown3a4[0x3b0 - 0x3a4];
	dword blocked_seats;
	dword reserved_seats;
};

inline s_object_header_view *object_header_get(long object_index)
{
	return &((s_object_header_view *)g_object_headers->data)[object_index & 0xffff];
}

inline s_slot_object_view *object_get(long object_index)
{
	return (s_slot_object_view *)((s_object_header_view *)g_object_headers->data)[object_index & 0xffff].object;
}

struct s_checkpoint_unit_view;

/* the unit with this object index, or NULL when the object is gone or is not a unit (type 0 or 1) */
inline s_checkpoint_unit_view *unit_try_and_get(long object_index)
{
	s_object_header_view *header = (s_object_header_view *)datum_get_inlined(g_object_headers, object_index);
	s_checkpoint_unit_view *result = NULL;

	if (header && ((1 << header->type) & k_object_unit_mask))
		result = (s_checkpoint_unit_view *)header->object;
	return result;
}

/* the node matrices of an object start node_matrices_offset bytes into it */
inline transform4x3f *object_node_matrix(s_slot_object_view *object, long node)
{
	return (transform4x3f *)((byte *)object + object->node_matrices_offset) + node;
}

/* the object's forward vector in world space */
inline void object_get_forward(long object_index, vector3f *forward)
{
	s_slot_object_view *object = object_get(object_index);

	if (object->parent_index == NONE)
		*forward = object->forward;
	else
		matrix_transform_vector(object_node_matrix(object_get(object->parent_index), object->parent_node), &object->forward, forward);
}

/* the relations between teams (game_allegiances.cpp) */

struct s_game_allegiance_globals;
extern s_game_allegiance_globals *g_game_allegiance_globals;

/* the part of g_game_allegiance_globals that team_is_enemy reads: a bit for each pair of teams at peace */
struct s_allegiance_view
{
	byte unknown00[0xc4];
	dword peace_bits[8];
};

/* The same test as game_is_team_hostile, in a copy of its own to match the original's code. In the campaign
   (state 1) teams are enemies unless they are at peace, in multiplayer (state 2) the game engine decides. A
   team that is NONE is everyone's enemy. */
static inline bool team_is_enemy(short team_a, short team_b)
{
	bool result = true;

	if (team_a == NONE || team_b == NONE)
		return true;

	long mode = g_current_game->game_type;

	if (mode == 1)
	{
		if (team_a >= 0 && team_a < 16 && team_b >= 0 && team_b < 16)
		{
			long bit = team_a * 16 + team_b;
			result = !bit_vector_has_bit(((s_allegiance_view *)g_game_allegiance_globals)->peace_bits, bit);
		}
	}
	else if (mode == 2)
	{
		result = game_engine_is_opposing_team(team_a, team_b);
	}
	else
	{
		result = team_a != team_b;
	}
	return result;
}

/* the target that the actors of a joint share */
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

/* a joint (an element of g_joint_states), as the behaviors read its leader and target */
struct s_actor_joint_state
{
	byte unknown00[4];
	long leader_index;
	byte unknown08[0x80 - 0x8];
	s_actor_joint_target target;
	byte unknown98[0xbc - 0x98];
};

#include "ai_clumps.h"
inline s_actor_joint_state *joint_state_get(long index)
{
	return (s_actor_joint_state *)(g_joint_states->data + (index & 0xffff) * sizeof(s_actor_joint_state));
}

inline s_clump *clump_get_by_index(long index)
{
	return (s_clump *)(g_clumps->data + (index & 0xffff) * sizeof(s_clump));
}

inline s_prop_node_view *prop_node_get(long index)
{
	return (s_prop_node_view *)(g_prop_references->data + (index & 0xffff) * sizeof(s_prop_node_view));
}

inline s_prop_view_fields *prop_node_view(s_prop_node_view *node)
{
	return (s_prop_view_fields *)prop_view_get_from_node((s_prop_node *)node);
}

/* whether two references are the same (compared as one dword) */
#define REFERENCE_EQUAL(a, b) (*(long *)&(a) == *(long *)&(b))

/* the slot whose state a callback works on, or NULL; written this way to match the original's code */
inline s_slot *slot_state_get(s_slot *slot)
{
	if (slot)
		return slot;
	return NULL;
}

inline s_actor_view *actor_get(long actor_index)
{
	return (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
}

/* walks the actors of a clump: next_index starts as the clump's first_actor_index, and index is the actor
   that clump_next_member returned last */
struct s_clump_member_iterator
{
	long index;
	long next_index;
};

struct s_clump;

// A radius search walks one clump at a time, then tests its members individually.
struct s_actor_point_request
{
	byte unknown00[0x10];
	s_clump *clump;
	s_record_pool *pool;
	long iterator_index;
	long datum_index;
	long group_index;
	s_clump_member_iterator actors;
	short filter;
	short team;
	real radius;
	real radius_squared;
	long current_clump_index;
	point3f point;
	long result_index;
	real squared_distance;
};

CHECK_SIZE(s_actor_point_request, 0x50);
CHECK_OFFSET(s_actor_point_request, clump, 0x10);

inline s_actor_view *clump_next_member(s_clump_member_iterator *iterator)
{
	s_actor_view *member = 0;

	if (iterator->next_index != NONE)
	{
		member = actor_get(iterator->next_index);
		iterator->index = iterator->next_index;
		iterator->next_index = member->next_index;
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
	movement_actor->goal_type = 0;
	movement_actor->route_status = 0;
}

bool __stdcall actor_set_prop_goal(long actor_index, long prop_ref_index, real distance, bool can_pass_through);

#endif
