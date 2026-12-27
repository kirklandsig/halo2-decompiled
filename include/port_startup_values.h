/* Values that the original's start-up code stores, for the PC version. The files that define these variables leave them
   out, so without this header the PC version would run with zeros. view_limits.cpp includes it, once in the program. */

#ifndef PORT_STARTUP_VALUES_H
#define PORT_STARTUP_VALUES_H

#if GAME_BUILD

#include <xtl.h>
#include "frustum_projection.h"
#include "tag_groups.h"
#include "tag_links.h"
#include "slot_handler.h"
#include "pending_messages.h"

// actor_behavior_get_state_mask selects one alert bit and one movement bit.
// A handler accepts an actor only when its mask contains both.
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
// g_actor_behavior_keep_distance keeps an actor away from its target prop. A prop represents an object or swarm known to
// the actor's group. The mask allows this behavior only for actors on foot in alert states 7 through 9.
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
static c_slot_mask_initializer actor_keep_distance_initialize_mask(
	g_actor_behavior_keep_distance.head.mask, g_actor_behavior_prop_spacing_mask);
static c_slot_mask_initializer actor_smash_obstacle_initialize_mask(
	g_actor_behavior_smash_obstacle.mask, g_actor_behavior_smash_obstacle_mask);

// Each class of ground detail fades over the last third of its draw distance.
// The fade is bias minus distance times scale.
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

/* A batch stays in the draw list while the near edge of its bounding sphere is within its class's draw distance.
   For each class, the fade starts at two thirds of that distance and ends at the full distance.
   The scale is 1 / (end - start) and the bias is end / (end - start). */
extern real g_placement_draw_distance_table[k_detail_distance_class_count];
extern real g_placement_fade_scale_table[k_detail_distance_class_count];
extern real g_placement_fade_bias_table[k_detail_distance_class_count];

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

/* The response of a projectile to a material that has none, nor any of its parents: it detonates.
   The three effect references have an effect group and no tag index. Everything else is zero. */
struct s_projectile_response_effects_view
{
	byte unknown00[4];
	s_tag_reference response_effect;
	byte unknown0c[0x2c - 0x0c];
	s_tag_reference potential_effect;
	byte unknown34[0x40 - 0x34];
	s_tag_reference third_effect;
};
CHECK_OFFSET(s_projectile_response_effects_view, response_effect, 0x04);
CHECK_OFFSET(s_projectile_response_effects_view, potential_effect, 0x2c);
CHECK_OFFSET(s_projectile_response_effects_view, third_effect, 0x40);

struct s_projectile_material_response;
extern s_projectile_material_response g_projectile_impact_fallback;
struct c_default_response_initializer
{
	c_default_response_initializer()
	{
		s_projectile_response_effects_view *response =
			(s_projectile_response_effects_view *)&g_projectile_impact_fallback;
		response->response_effect.group_tag = _tag_code_effect;
		response->response_effect.tag_index = NONE;
		response->potential_effect.group_tag = _tag_code_effect;
		response->potential_effect.tag_index = NONE;
		response->third_effect.group_tag = _tag_code_effect;
		response->third_effect.tag_index = NONE;
	}
};
static c_default_response_initializer initialize_default_response;

/* All four requests for online files start with the flag set. */
extern s_pending_request g_network_configuration_online_file, g_matchmaking_hopper_request;
extern s_pending_request g_bungienet_user_settings_request, g_online_daily_message_request;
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

/* Every minimum of the empty bounds is the largest number and every maximum the lowest, so that the first point added
   sets both. */
extern s_bounds3d g_math_empty_bounds;
extern real const g_real_math_lowest_float, g_real_math_highest_float;
struct c_empty_bounds_initializer
{
	c_empty_bounds_initializer()
	{
		g_math_empty_bounds.x0 = g_math_empty_bounds.y0 = g_math_empty_bounds.z0 = g_real_math_highest_float;
		g_math_empty_bounds.x1 = g_math_empty_bounds.y1 = g_math_empty_bounds.z1 = g_real_math_lowest_float;
	}
};
static c_empty_bounds_initializer initialize_empty_bounds;

/* The upload port is 1000 in network byte order. */
extern word g_online_result_upload_port;
struct c_upload_port_initializer
{
	c_upload_port_initializer() { g_online_result_upload_port = htons(1000); }
};
static c_upload_port_initializer initialize_upload_port;

/* The original's start-up code also points g_voice_processing_mode_table at four objects of the voice
   library. The library is not in this source, and its replacement on the PC takes any mode, so the table
   stays empty. */

#endif

#endif
