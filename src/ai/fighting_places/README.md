# Firing positions: where an actor fights, hides and searches from

A firing position is a place from which an actor, the mind of a character, can fight. Most are placed in the level. A
zone holds areas, and each area groups positions. A squad uses its target's areas, the areas of its order or, without
either, its starting zone. During play the game also makes sets of positions around objects, in rings or at cover markers. An actor claims one position at a time, and no two
actors own the same one.

## How it works

1. A behavior fills in a request that says what the place is for, such as combat, retreat, cover, a lost target or a
   hazard to avoid. It calls [`actor_find_firing_position`](actor_firing_position_request.cpp).
2. [`firing_position_search_prepare`](firing_position_search.cpp) fills in the target and the travel limit. A limit of
   zero selects the default. The route must be shorter than 80 world units for a driver, 30 for other flyers and
   15 otherwise.
3. [`firing_position_collect_candidates`](firing_position_search.cpp) lists up to 512 positions: first those of the
   squad's areas, then those from the actor's set around an object. A squad area search can skip the second set.
   A teammate's position counts only if the teammate is at least one unit from it and at least twice as far from it
   as the actor.
4. [`firing_position_select_best_candidate`](firing_position_selection.cpp) measures routes to positions within the
   straight-line limit. One search from the actor serves all ground routes.
   [`firing_position_score_candidates`](firing_position_scoring.cpp) applies the rules that need no sight test.
   Valid positions come first, then those without a warning flag. Higher scores break ties. In that order the search
   checks the view ([`firing_position_classify_visibility`](firing_position_scoring.cpp)) and flight access where
   needed. The highest positive total wins.
5. [`actor_adopt_firing_position`](firing_position_ownership.cpp) claims the winner and can set it as the actor's goal.
   The actor remembers up to four positions, and most searches pass over them. A repeat keeps its old slot.

### What makes a good hiding place

Two tables near the end of [firing_position_scoring.cpp](firing_position_scoring.cpp) say which rules serve which
search. For cover these matter most:

- **Hidden** ([`firing_position_score_concealment`](firing_position_scoring.cpp)): a blocked view earns 12 points if
  the obstacle is near the position, 4 near the target and 10 elsewhere. A clear view rules the position out. A partial
  view needs the cover flag. Perches have their own scores and earn 6 points even in plain view.
- **Near** ([`firing_position_score_squad_spacing`](firing_position_scoring.cpp)): up to 12 points for a short way. The
  rule also favors places close to allies and out of their lines of fire.
- **A safe way** ([`firing_position_score_threat_clearance`](firing_position_scoring.cpp)): 8 points if the route
  stays at least 80 percent of the actor's present distance from the target, fewer as it comes closer. Below 40 percent
  the search rejects the position. See also [how the game can misjudge that distance](../../../docs/notes/original_faults.md#characters-controlled-by-the-game).
- **An edge to lean on** ([`firing_position_score_cover_edges`](firing_position_scoring.cpp)): 4 points for a usable corner
  or a cover marker with a side to lean from. The marker's up axis must point away from the target.

If there are candidates but none within the travel limit, the cover search clears the actor's position history and
tries one candidate at random. It can win beyond the limit or with a score of zero or less. The other rules still apply.

## Where to start

- [actor_firing_position_request.cpp](actor_firing_position_request.cpp) shows the whole search in one short function.
- [firing_position_scoring.cpp](firing_position_scoring.cpp) shows why a place wins.
- [actor_firing_position_update.cpp](actor_firing_position_update.cpp) handles moves during a ranged attack.
- [`actor_behavior_cover_tick`](../behaviors/actor_behavior_take_cover.cpp) decides when to leave cover.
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
| [firing_position_ownership.cpp](firing_position_ownership.cpp) [.h](../../../include/ai/fighting_places/firing_position_ownership.h) | Claims a position for one actor and remembers up to four |
| [dynamic_firing_points.cpp](dynamic_firing_points.cpp) [.h](../../../include/ai/fighting_places/dynamic_firing_points.h) | Makes positions around an object, in rings or at its cover markers, and shares them among actors |
| [actor_firing_position_cleanup.cpp](actor_firing_position_cleanup.cpp) [.h](../../../include/ai/fighting_places/actor_firing_position_cleanup.h) | Releases the table of firing position claims when AI shuts down |

### Ways to a place

| File | What it holds |
| --- | --- |
| [firing_position_approaches.cpp](firing_position_approaches.cpp) [.h](../../../include/ai/fighting_places/firing_position_approaches.h) | Checks routes to cover animation starts and gathers flight points linked to firing areas |
| [firing_position_arrival.cpp](firing_position_arrival.cpp) | Finds perch and landing points and alignment directions for flying actors |
| [flight_path_reachability.cpp](flight_path_reachability.cpp) [.h](../../../include/ai/fighting_places/flight_path_reachability.h) | Checks direct flight to firing positions and tests linked waypoints when blocked |
