/* What a map is for, and how the game asks for its copy on the utility drive. */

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

/* What map_location_progress_get tells about the copy of a map on the utility drive. A copy has failed after
   three attempts. */
enum e_map_copy_state
{
	_map_copy_missing = 0,
	_map_copy_pending,
	_map_copy_ready,
	_map_copy_failed
};

/* How map_request_and_wait asks for a map. The first two return at once. The third waits with the loading screen, and
   any other number waits as well but does not tell of a failure. */
enum e_map_request_mode
{
	_map_request_in_background = 0,
	_map_request_soon,
	_map_request_wait_required
};

/* A waiting request can stop the current copy if its priority is equal or higher. The game asks for what every level
   needs before the level itself, unless that is waited for already. */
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
