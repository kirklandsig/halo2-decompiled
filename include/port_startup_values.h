/* Sets the PC version's startup values for variables that the original initializes at startup.
   The files that define the variables omit these assignments. Without them the affected values
   stay zero. They are, in this order, the states in which six actor behaviors may run, the fading
   of ground detail, a projectile's default response, a flag of four online requests, empty bounds
   and the port for uploading results. This header defines the objects that make the assignments, so
   only view_limits.cpp includes it. */

#ifndef PORT_STARTUP_VALUES_H
#define PORT_STARTUP_VALUES_H

#if GAME_BUILD

#include <xtl.h>
#include "frustum_projection.h"
#include "tag_groups.h"
#include "projectile_impact_rules.h"
#include "slot_handler.h"
#include "pending_messages.h"

// Each behavior of an actor has a handler with a mask of the states in which the behavior may run.
// actor_behavior_get_state_mask gives one bit for the actor's alert state, from 0 (inactive) to 9, and one for how it
// moves. A handler accepts the actor only when its mask contains both.
// actor_datum.h names the alert states at which the masks below begin: 2 is k_alert_hazard, 3 is k_alert_fast_notice
// and 7 is k_actor_combat_alertness, the level at which an actor enters combat.
enum
{
	k_behavior_alert_0_to_9 = 0x3ff,
	k_behavior_alert_2_to_9 = 0x3fc,
	k_behavior_alert_3_to_9 = 0x3f8,
	k_behavior_alert_7_to_9 = 0x380,
	k_behavior_on_foot = 1 << 10,
	k_behavior_driver = 1 << 11,
	k_behavior_passenger = 1 << 12
};

extern s_slot_group_handler g_actor_behavior_default;
extern s_slot_joint_action_handler g_actor_behavior_formation;
extern s_slot_joint_action_handler g_actor_behavior_share_sightings;
extern s_slot_group_handler g_actor_behavior_wait;
extern s_slot_action_handler g_actor_behavior_keep_distance;
extern s_slot_trigger_handler g_actor_behavior_smash_obstacle;
long g_actor_behavior_default_mask = k_behavior_alert_2_to_9 | k_behavior_on_foot | k_behavior_driver | k_behavior_passenger;
long g_actor_behavior_formation_mask = k_behavior_alert_0_to_9 | k_behavior_on_foot;
long g_actor_behavior_share_sightings_mask = k_behavior_alert_2_to_9 | k_behavior_on_foot;
long g_actor_behavior_wait_mask = k_behavior_alert_2_to_9 | k_behavior_on_foot | k_behavior_passenger;
// The next mask is the one of g_actor_behavior_keep_distance, though its name in config/globals.csv says prop spacing.
// Despite both names this is the close approach (_behavior_close_approach). The actor walks up to its target prop, an
// object or swarm known to its group, and favors close firing positions away from nearby enemies. Only actors on foot in
// alert states 7 through 9 qualify.
long g_actor_behavior_prop_spacing_mask = k_behavior_alert_7_to_9 | k_behavior_on_foot;
long g_actor_behavior_smash_obstacle_mask = k_behavior_alert_3_to_9 | k_behavior_on_foot;

static c_slot_mask_initializer actor_default_initialize_mask(
	g_actor_behavior_default.head.mask, g_actor_behavior_default_mask);
static c_slot_mask_initializer actor_formation_initialize_mask(
	g_actor_behavior_formation.base.head.mask, g_actor_behavior_formation_mask);
static c_slot_mask_initializer actor_share_sightings_initialize_mask(
	g_actor_behavior_share_sightings.base.head.mask, g_actor_behavior_share_sightings_mask);
static c_slot_mask_initializer actor_wait_initialize_mask(
	g_actor_behavior_wait.head.mask, g_actor_behavior_wait_mask);
static c_slot_mask_initializer actor_close_approach_initialize_mask(
	g_actor_behavior_keep_distance.head.mask, g_actor_behavior_prop_spacing_mask);
static c_slot_mask_initializer actor_smash_obstacle_initialize_mask(
	g_actor_behavior_smash_obstacle.mask, g_actor_behavior_smash_obstacle_mask);

// Ground detail is the placed models, flat shapes and quads that render_lights_shadows_sky.cpp queues.
// It fades over the last third of its draw distance.
// The shader uses bias minus distance times scale. Models also have their own alpha.
enum
{
	_detail_near,
	_detail_middle,
	_detail_far,
	k_detail_distance_class_count
};

#define k_detail_near_distance 8.0f
#define k_detail_middle_distance 16.0f
#define k_detail_far_distance 24.0f

extern real g_placement_draw_distance_table[k_detail_distance_class_count];
extern real g_placement_fade_scale_table[k_detail_distance_class_count];
extern real g_placement_fade_bias_table[k_detail_distance_class_count];

/* Sets each ground detail class's draw distance and fade.
   A batch stays in the draw list while the near edge of its bounding sphere is within that distance.
   The fade starts at two thirds of the draw distance and ends at the full distance.
   Scale is 1 / (end - start) and bias is end / (end - start). */
struct c_detail_distance_initializer
{
	c_detail_distance_initializer()
	{
		g_placement_draw_distance_table[_detail_near] = k_detail_near_distance;
		g_placement_draw_distance_table[_detail_middle] = k_detail_middle_distance;
		g_placement_draw_distance_table[_detail_far] = k_detail_far_distance;
		g_placement_fade_scale_table[_detail_near] = 0.37500003f;
		g_placement_fade_scale_table[_detail_middle] = 0.18750001f;
		g_placement_fade_scale_table[_detail_far] = 0.125f;
		g_placement_fade_bias_table[_detail_near] = 3.0000002f;
		g_placement_fade_bias_table[_detail_middle] = 3.0000002f;
		g_placement_fade_bias_table[_detail_far] = 3.0f;
	}
};
static c_detail_distance_initializer initialize_detail_distances;

/* Sets up the response of a projectile that hits a material without one of its own or its parents'.
   The three effect references have an effect group and no tag index. Everything else stays zero, and a response
   of zero detonates the projectile. */
struct c_default_response_initializer
{
	c_default_response_initializer()
	{
		s_projectile_material_response *response = &g_projectile_impact_fallback;
		response->response_effect.group_tag = _tag_code_effect;
		response->response_effect.tag_index = NONE;
		response->potential_effect.group_tag = _tag_code_effect;
		response->potential_effect.tag_index = NONE;
		response->third_effect.group_tag = _tag_code_effect;
		response->third_effect.tag_index = NONE;
	}
};
static c_default_response_initializer initialize_default_response;

extern s_pending_request g_network_configuration_online_file, g_matchmaking_hopper_request;
extern s_pending_request g_bungienet_user_settings_request, g_online_daily_message_request;

/* Sets the initialized flag on all four requests for online files at startup. */
struct c_online_files_initializer
{
	c_online_files_initializer()
	{
		g_network_configuration_online_file.flags |= (long)_pending_request_initialized_flag;
		g_bungienet_user_settings_request.flags |= (long)_pending_request_initialized_flag;
		g_online_daily_message_request.flags |= (long)_pending_request_initialized_flag;
		g_matchmaking_hopper_request.flags |= (long)_pending_request_initialized_flag;
	}
};
static c_online_files_initializer initialize_online_files;

extern s_bounds3d g_math_empty_bounds;
extern real const g_real_math_lowest_float, g_real_math_highest_float;

/* Sets up empty bounds so the first point added sets both limits on each axis.
   Each minimum starts at the largest float and each maximum at the lowest. */
struct c_empty_bounds_initializer
{
	c_empty_bounds_initializer()
	{
		g_math_empty_bounds.x0 = g_math_empty_bounds.y0 = g_math_empty_bounds.z0 = g_real_math_highest_float;
		g_math_empty_bounds.x1 = g_math_empty_bounds.y1 = g_math_empty_bounds.z1 = g_real_math_lowest_float;
	}
};
static c_empty_bounds_initializer initialize_empty_bounds;

enum { k_online_result_upload_port = 1000 };
extern word g_online_result_upload_port;

/* Sets the port to which the results of a game are sent. The connection takes it in network byte order. */
struct c_upload_port_initializer
{
	c_upload_port_initializer() { g_online_result_upload_port = htons(k_online_result_upload_port); }
};
static c_upload_port_initializer initialize_upload_port;

/* The original's start-up code also points g_voice_processing_mode_table at four objects of the voice
   library. The library is not in this source, and its replacement on the PC takes any mode, so the table
   stays empty. */

#endif

#endif
