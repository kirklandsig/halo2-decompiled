/* Steps of an actor's search for a firing position, a place from which to fight. They prepare the request,
   measure and test individual positions and look for a squad position near a given point. */

#ifndef FIRING_POSITION_SEARCH_H
#define FIRING_POSITION_SEARCH_H

#include "base_definitions.h"

struct s_reference;
/* s_firing_position_search and s_firing_position_request are two views of the same search request. */
struct s_firing_position_search;
struct s_firing_position_candidate_view;
struct s_path_node_position;
struct s_firing_position_request;

/* Returns true if the filters and selection rules choose this position when it is the only candidate.
   A scenario position counts as preferred here regardless of the squad's area orders.
   Random fallback clears the actor's position history. */
bool __fastcall firing_position_is_suitable(long actor_index, s_reference reference, s_firing_position_search *search);

/* Stores the straight distance from the target to a candidate, and the direction if the search asks for
   it. It stands in for a path length where the actor flies. A candidate 20 units away or more is left
   as it is. */
void __fastcall firing_position_measure_target_offset(
	s_firing_position_candidate_view *entry, s_firing_position_request const *request);

/* Tests a fallback position afresh and returns whether it survives the rules, even with a nonpositive score.
   The fallback is a random candidate when nothing is in range, or the position the actor already claims
   when the search finds none.
   Before testing the position, it clears both scores, sets is_valid and clears is_flagged.
   A position that breaks a search rule can be flagged again. Perch and landing flags survive.
   A position outside the pathfinding sectors fails immediately unless the search uses flight paths. */
bool __fastcall firing_position_evaluate_fallback(
	long actor_index, s_firing_position_search *search, s_firing_position_candidate_view *entry);

/* Returns true if a firing position in the squad's areas lies strictly inside the radius
   and passes the route test. Ground actors need a valid starting sector.
   A positive path_distance also requires a shorter ground route. Both distances are in world units.
   Flyers instead need clear flight from 0.1 units above the point. */
bool __fastcall squad_has_nearby_firing_position(
	long actor_index, s_path_node_position const *point, long sector, real radius, real path_distance);

/* Sets up a request before the search: the target, how far the actor may travel and what the scoring needs to know
   about both. A zero travel limit becomes 80 world units for the driver of a vehicle (a positive steering mode),
   otherwise 30 for a flying actor or 15 for other actors.
   Squad area searches have no target. Otherwise an explicit point takes precedence over the retreat
   threat or current target. */
void __stdcall firing_position_search_prepare(long actor_index, s_firing_position_request *request);

#endif
