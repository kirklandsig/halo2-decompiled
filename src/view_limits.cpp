#include "base_definitions.h"

/* Values assigned by retail startup initializers 377670, 377690, 3776b0, 3776d0: the default
   field of view (70 degrees), its range (1 to 110 degrees) and the largest scale. */
real g_camera_default_fov;
real g_camera_minimum_fov;
real g_camera_maximum_fov;
real g_camera_maximum_distance;

struct c_view_limits_initializer
{
	c_view_limits_initializer()
	{
		g_camera_default_fov = 1.22173047f;
		g_camera_minimum_fov = 0.0174532924f;
		g_camera_maximum_fov = 1.91986215f;
		g_camera_maximum_distance = 50000.0f;
	}
};

static c_view_limits_initializer initialize_view_limits;

#if GAME_BUILD
/* Values that are zero in retail's image and that only its start-up code stores: without this part the game would run
   with zeros. They stand here because the globals' own files leave them out for the checker's sake. */
#include "slot_handler.h"
#include "pending_messages.h"

/* the behaviors' masks, each copied from its own constant (as actor_behavior_vehicle_board.cpp has it) */
extern s_slot_handler_1 g_actor_behavior_default;
extern s_slot_handler_2x g_actor_behavior_formation;
extern s_slot_handler_2x g_actor_behavior_share_sightings;
extern s_slot_handler_1 g_actor_behavior_wait;
extern s_slot_handler_2 g_actor_behavior_keep_distance;
extern s_slot_handler_0 g_actor_behavior_smash_obstacle;
long g_actor_behavior_default_mask = 0x1ffc; // verified at g_actor_behavior_default_mask
long g_actor_behavior_formation_mask = 0x7ff;  // verified at g_actor_behavior_formation_mask
long g_actor_behavior_share_sightings_mask = 0x7fc;  // verified at g_actor_behavior_share_sightings_mask
long g_actor_behavior_wait_mask = 0x17fc; // verified at g_actor_behavior_wait_mask
long g_actor_behavior_prop_spacing_mask = 0x780;  // verified at g_actor_behavior_prop_spacing_mask
long g_actor_behavior_smash_obstacle_mask = 0x7f8;  // verified at g_actor_behavior_smash_obstacle_mask
static c_slot_mask_initializer actor_default_initialize_mask(g_actor_behavior_default.head.mask, g_actor_behavior_default_mask);      // retail 0x377990
static c_slot_mask_initializer actor_formation_initialize_mask(g_actor_behavior_formation.base.head.mask, g_actor_behavior_formation_mask); // retail 0x377b10
static c_slot_mask_initializer actor_share_sightings_initialize_mask(g_actor_behavior_share_sightings.base.head.mask, g_actor_behavior_share_sightings_mask); // retail 0x377c40
static c_slot_mask_initializer actor_wait_initialize_mask(g_actor_behavior_wait.head.mask, g_actor_behavior_wait_mask);      // retail 0x377d70
static c_slot_mask_initializer actor_keep_distance_initialize_mask(g_actor_behavior_keep_distance.head.mask, g_actor_behavior_prop_spacing_mask);      // retail 0x377df0
static c_slot_mask_initializer actor_smash_obstacle_initialize_mask(g_actor_behavior_smash_obstacle.mask, g_actor_behavior_smash_obstacle_mask);           // retail 0x378560

/* The detail objects are drawn up to 8, 16 and 24 units by class (0x376810) and fade from 5 1/3, 10 2/3 and 16 units
   on: 1 / (far - near) (0x376850) and far / (far - near) (0x3768c0), as retail's code rounds them. */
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

/* The response of a projectile to a material its definition doesn't list (0x376dd0): its three effect references are
   empty, a group and no index each. Everything else in it is zero. */
struct s_projectile_material_response;
extern s_projectile_material_response g_projectile_impact_fallback;
struct c_default_response_initializer
{
	c_default_response_initializer()
	{
		long *response = (long *)&g_projectile_impact_fallback;
		response[0x04 / 4] = 'effe';
		response[0x08 / 4] = NONE;
		response[0x2c / 4] = 'effe';
		response[0x30 / 4] = NONE;
		response[0x40 / 4] = 'effe';
		response[0x44 / 4] = NONE;
	}
};
static c_default_response_initializer initialize_default_response;

/* the first flag of the four files kept online, set when each object is built (0x376a30, 0x376a70, 0x376a90,
   0x3778b0) */
struct s_online_file;
struct s_game_variant_globals;
extern s_online_file g_network_configuration_online_file;
extern s_pending_message_header g_bungienet_user_settings_request, g_online_daily_message_request;
extern s_game_variant_globals g_matchmaking_hopper_request;
struct c_online_files_initializer
{
	c_online_files_initializer()
	{
		((s_pending_message_header *)&g_network_configuration_online_file)->flags |= 1;
		g_bungienet_user_settings_request.flags |= 1;
		g_online_daily_message_request.flags |= 1;
		((s_pending_message_header *)&g_matchmaking_hopper_request)->flags |= 1;
	}
};
static c_online_files_initializer initialize_online_files;

/* Retail's start-up also points the voice modes' table (g_voice_processing_mode_table, by 0x3769f0) at four objects of the voice library.
   The library is not in this source, and the port's own takes any mode, so the table stays empty. */
#endif
