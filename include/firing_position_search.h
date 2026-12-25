/* Finding suitable firing positions relative to a target. */

#ifndef FIRING_POSITION_SEARCH_H
#define FIRING_POSITION_SEARCH_H

#include "base_definitions.h"

struct s_reference;
struct s_firing_position_search;
struct s_reference_candidate_view;
struct s_reference_direction_request;
struct s_firing_position_candidate_view;
struct s_path_node_position;
struct s_firing_position_request;

/* Runs the filters and selection rules on this position alone. A scenario position counts as preferred
   here regardless of the squad's area orders. */
bool __fastcall firing_position_is_suitable(long actor_index, s_reference reference, s_firing_position_search *search);

/* Stores the straight distance from the target to a candidate, and the direction if the search asks for
   it. It stands in for a path length where the actor flies. A candidate 20 units away or more is left
   as it is. */
void __fastcall firing_position_measure_target_offset(
	s_reference_candidate_view *entry, s_reference_direction_request const *request);

/* Scores a single fallback without comparing it with others. A position outside the pathfinding sectors
   fails immediately unless the search uses flight paths. */
bool __fastcall firing_position_evaluate_fallback(
	long actor_index, s_firing_position_search *search, s_firing_position_candidate_view *entry);

/* Tells whether the areas of the actor's squad hold a firing position within radius of the point. */
bool __fastcall squad_has_nearby_firing_position(
	long actor_index, s_path_node_position const *point, long sector, real radius, real path_distance);

/* Sets up the target, movement limits and lines of fire used to score positions. */
void __stdcall firing_position_search_prepare(long actor_index, s_firing_position_request const *request);

#endif
