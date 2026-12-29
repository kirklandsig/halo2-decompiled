# Firing positions: where an actor fights, hides and searches from

A firing position is a place from which an actor, the mind of a character, can fight. Most are placed in the level. A
zone holds areas, an area holds positions, and a squad's order names the areas for its members. The game makes others
during play around an object, in rings or at its cover markers. An actor claims one position at a time, and no two
actors own the same one.

## How it works

1. A behavior fills in a request that says what the place is for, such as combat, retreat, cover, a lost target or a
   hazard to avoid. It calls [`actor_find_firing_position`](actor_firing_position_request.cpp).
2. [`firing_position_search_prepare`](firing_position_search.cpp) adds the target and the limits. Unless the request
   says otherwise, the way may be 15 world units long on foot, 30 in flight and 80 at the wheel.
3. [`firing_position_collect_candidates`](firing_position_search.cpp) lists up to 512 positions: first those of the
   squad's areas, then those of the set that the actor uses. A teammate's position counts only if the teammate is still
   at least one unit away and twice as far from it as the actor.
4. [`firing_position_select_best_candidate`](firing_position_selection.cpp) measures the way to each of them, for ground
   troops with a single path search. [`firing_position_score_candidates`](firing_position_scoring.cpp) gives points for
   all that needs no view. In the order of their points the best are then tested for sight
   ([`firing_position_classify_visibility`](firing_position_scoring.cpp)) and rated by it. The highest total wins.
5. [`actor_adopt_firing_position`](firing_position_ownership.cpp) claims the winner and can set it as the actor's goal.
   The actor remembers its last four positions, and most searches pass over them.

### What makes a good hiding place

Two tables near the end of [firing_position_scoring.cpp](firing_position_scoring.cpp) say which rules serve which
search. For cover these matter most:

- **Hidden** ([`firing_position_score_concealment`](firing_position_scoring.cpp)): 12 points if something near the place
  blocks the view of the target, 4 if it stands near the target and 10 if it stands elsewhere. A place in plain view is
  out, except a perch for a flyer.
- **Near** ([`firing_position_score_squad_spacing`](firing_position_scoring.cpp)): up to 12 points for a short way. The
  rule also favors places close to allies and out of their lines of fire.
- **A safe way** ([`firing_position_score_threat_clearance`](firing_position_scoring.cpp)): up to 8 points if the way
  keeps its distance from the target. A way that leads too close to it rules the place out.
- **An edge to lean on** ([`firing_position_score_cover_edges`](firing_position_scoring.cpp)): 4 points for cover with a
  corner or a cover marker on the side of the target.

If no place is within reach, the search can try one at random, which still has to pass the rules.

## Where to start

- [actor_firing_position_request.cpp](actor_firing_position_request.cpp) shows the whole search in one short function.
- [firing_position_scoring.cpp](firing_position_scoring.cpp) shows why a place wins.
- [actor_firing_position_update.cpp](actor_firing_position_update.cpp) shows when an actor in a firefight leaves its
  place.
- [dynamic_firing_points.cpp](dynamic_firing_points.cpp) shows how places around an object are made and shared.
- [How an enemy decides to take cover](../behaviors/README.md#how-an-enemy-decides-to-take-cover) shows what comes
  before the search. [movement](../movement/README.md) finds the way to the winner.
- [scenario_squads.h](../../../include/ai/squads/scenario_squads.h) shows the zones, areas and positions as the level
  stores them.

## The files

### The search for a place

| File | What it holds |
| --- | --- |
| [actor_firing_position_request.cpp](actor_firing_position_request.cpp) [.h](../../../include/ai/fighting_places/actor_firing_position_request.h) | Prepares the search, collects up to 512 candidates and calls the selector |
| [firing_position_search.cpp](firing_position_search.cpp) [.h](../../../include/ai/fighting_places/firing_position_search.h) | Gathers eligible squad and dynamic firing positions and rechecks the actor's current claim |
| [firing_position_scoring.cpp](firing_position_scoring.cpp) [.h](../../../include/ai/fighting_places/firing_position_scoring.h) | Rates positions by cover, visibility, weapon range, travel distance and squad spacing |
| [firing_position_selection.cpp](firing_position_selection.cpp) [.h](../../../include/ai/fighting_places/firing_position_selection.h) | Chooses the best firing position by route length, score and visibility |
| [firing_position_geometry.cpp](firing_position_geometry.cpp) [.h](../../../include/ai/fighting_places/firing_position_geometry.h) | Determines which way firing positions face and finds usable corners along cover edges |

### Taking, keeping and leaving a place

| File | What it holds |
| --- | --- |
| [actor_firing_position_update.cpp](actor_firing_position_update.cpp) [.h](../../../include/ai/fighting_places/actor_firing_position_update.h) | Reconsiders firing positions when range, movement or a blocked shot prevents an attack |
| [actor_firing_position_selection.cpp](actor_firing_position_selection.cpp) [.h](../../../include/ai/fighting_places/actor_firing_position_selection.h) | Chooses a firing position or cover pose and checks whether shots can reach |
| [firing_position_ownership.cpp](firing_position_ownership.cpp) [.h](../../../include/ai/fighting_places/firing_position_ownership.h) | Claims a position for one actor and remembers its last four |
| [dynamic_firing_points.cpp](dynamic_firing_points.cpp) [.h](../../../include/ai/fighting_places/dynamic_firing_points.h) | Makes positions around an object, in rings or at its cover markers, and shares them among actors |
| [actor_firing_position_cleanup.cpp](actor_firing_position_cleanup.cpp) [.h](../../../include/ai/fighting_places/actor_firing_position_cleanup.h) | Releases the table of firing position claims when AI shuts down |

### Ways to a place

| File | What it holds |
| --- | --- |
| [firing_position_approaches.cpp](firing_position_approaches.cpp) [.h](../../../include/ai/fighting_places/firing_position_approaches.h) | Checks routes to cover animation starts and gathers flight points linked to firing areas |
| [firing_position_arrival.cpp](firing_position_arrival.cpp) | Finds perch and landing points and alignment directions for flying actors |
| [flight_path_reachability.cpp](flight_path_reachability.cpp) [.h](../../../include/ai/fighting_places/flight_path_reachability.h) | Checks direct flight to firing positions and tests linked waypoints when blocked |
