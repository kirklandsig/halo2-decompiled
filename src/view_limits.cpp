/* Startup sets the camera limits here. The PC version also initializes behavior masks, detail model
   distances, the default projectile response and online file flags. */

#include "tag_groups.h"
#include "base_definitions.h"
#include "view_limits.h"

#define k_camera_default_fov_radians 1.22173047f
#define k_camera_minimum_fov_radians 0.0174532924f
#define k_camera_maximum_fov_radians 1.91986215f
#define k_camera_maximum_distance 50000.0f

/* The field of view defaults to 70 degrees and ranges from 1 to 110 degrees, stored in radians.
   The distance limit applies to the distance from the camera to what it follows. */
real g_camera_default_fov;
real g_camera_minimum_fov;
real g_camera_maximum_fov;
real g_camera_maximum_distance;

struct c_view_limits_initializer
{
	c_view_limits_initializer()
	{
		g_camera_default_fov = k_camera_default_fov_radians;
		g_camera_minimum_fov = k_camera_minimum_fov_radians;
		g_camera_maximum_fov = k_camera_maximum_fov_radians;
		g_camera_maximum_distance = k_camera_maximum_distance;
	}
};

static c_view_limits_initializer initialize_view_limits;

#if GAME_BUILD
/* Values that the original's start-up code stores. The files that define these variables leave them out, so
   without this part the PC version would run with zeros. */
#include "slot_handler.h"
#include "pending_messages.h"

/* The masks of six behaviors. Each is copied from a variable of its own into the handler of the behavior, as
   c_slot_mask_initializer does for the others in their own files. */
extern s_slot_handler_1 g_actor_behavior_default;
extern s_slot_handler_2x g_actor_behavior_formation;
extern s_slot_handler_2x g_actor_behavior_share_sightings;
extern s_slot_handler_1 g_actor_behavior_wait;
extern s_slot_handler_2 g_actor_behavior_keep_distance;
extern s_slot_handler_0 g_actor_behavior_smash_obstacle;
long g_actor_behavior_default_mask = 0x1ffc;
long g_actor_behavior_formation_mask = 0x7ff;
long g_actor_behavior_share_sightings_mask = 0x7fc;
long g_actor_behavior_wait_mask = 0x17fc;
long g_actor_behavior_prop_spacing_mask = 0x780;
long g_actor_behavior_smash_obstacle_mask = 0x7f8;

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

/* The three classes of ground detail begin fading at 5 1/3, 10 2/3 and 16 units and finish at 8, 16 and
   24 units respectively. A batch stays in the draw list while the near edge of its bounding sphere is
   within the far distance. The fade scale is 1 / (far - near) and the bias is far / (far - near). */
extern real g_placement_draw_distance_table[3], g_placement_fade_scale_table[3], g_placement_fade_bias_table[3];
struct c_detail_distance_initializer
{
	c_detail_distance_initializer()
	{
		g_placement_draw_distance_table[0] = 8.0f;
		g_placement_draw_distance_table[1] = 16.0f;
		g_placement_draw_distance_table[2] = 24.0f;
		g_placement_fade_scale_table[0] = 0.375000030f;
		g_placement_fade_scale_table[1] = 0.187500015f;
		g_placement_fade_scale_table[2] = 0.125f;
		g_placement_fade_bias_table[0] = 3.00000024f;
		g_placement_fade_bias_table[1] = 3.00000024f;
		g_placement_fade_bias_table[2] = 3.0f;
	}
};
static c_detail_distance_initializer initialize_detail_distances;

/* If neither the material nor any of its parents has a response, the projectile defaults to detonation.
   The three effect references have an effect group and no tag index. Everything else is zero. */
struct s_projectile_material_response;
extern s_projectile_material_response g_projectile_impact_fallback;
struct c_default_response_initializer
{
	c_default_response_initializer()
	{
		long *response = (long *)&g_projectile_impact_fallback;
		response[0x04 / 4] = _tag_code_effect;
		response[0x08 / 4] = NONE;
		response[0x2c / 4] = _tag_code_effect;
		response[0x30 / 4] = NONE;
		response[0x40 / 4] = _tag_code_effect;
		response[0x44 / 4] = NONE;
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

/* The original's start-up code also points g_voice_processing_mode_table at four objects of the voice
   library. The library is not in this source, and its replacement on the PC takes any mode, so the table
   stays empty. */
#endif
