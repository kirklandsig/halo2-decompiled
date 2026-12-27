/* What a map is for, and how the game asks for its copy on the utility drive (a part of the hard disk). */

#ifndef MAP_TYPES_H
#define MAP_TYPES_H

/* What a map is for (s_cache_header::type, s_loaded_scenario::type). Other maps use data of the last two. */
enum e_map_type
{
	_map_type_campaign,
	_map_type_multiplayer,
	_map_type_main_menu,
	_map_type_shared,
	_map_type_campaign_shared,

	k_map_type_count
};

/* What map_location_progress_get reports for one map. A queued or active copy is pending.
   Three failed copies of the same map give _map_copy_failed. */
enum e_map_copy_state
{
	_map_copy_missing = 0,
	_map_copy_pending,
	_map_copy_ready,
	_map_copy_failed
};

/* The first two modes of map_request_and_wait return immediately. All other modes wait for the copy.
   Only _map_request_wait_required returns false if the copy has failed. */
enum e_map_request_mode
{
	_map_request_in_background = 0,
	_map_request_soon,
	_map_request_wait_required
};

/* Priorities run from lowest to highest. A waiting request of equal or higher priority stops the current
   copy. The main menu and shared maps take priority even over a level the loading screen is waiting for. */
enum e_map_copy_priority
{
	_map_copy_priority_next_level = 0,     /* _map_request_in_background too */
	_map_copy_priority_soon,
	_map_copy_priority_waited_for,
	_map_copy_priority_campaign_shared,
	_map_copy_priority_introduction,       /* the first level, while the main menu shows */
	_map_copy_priority_shared,
	_map_copy_priority_main_menu,

	k_map_copy_priority_count
};

#endif
