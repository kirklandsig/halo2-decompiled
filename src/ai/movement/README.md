# Movement: finding a way and following it

This folder takes an actor, the mind of a character, from where it stands to its goal. The surface of a level is divided
into sectors, patches that paths cross. A link leads from one sector to the next, over an edge or by a special move such
as a jump or a climb. An actor on foot steers its body. A driver steers the vehicle. Flight routes need no sectors.
For some destinations a flyer can go around walls through flight points, places marked in the air in the level.

## How it works

1. **The goal.** A behavior sets it through [actor_movement_goals.cpp](actor_movement_goals.cpp): a point, a firing
   position, a perch or a prop, the [shared record of an object or swarm](../README.md).
2. **The plan.** [`actor_plan_path`](actor_path_planning.cpp) makes a route for the ground or for the air.
   [`actor_build_path_settings`](actor_path_settings.cpp) says which links, jumps and obstacles the actor may cross.
3. **On the ground.** [`path_search_run`](path.cpp) explores sector after sector from the start, the lowest estimated
   cost first. [`path_finalize_actor_route`](path.cpp) turns the result into at most four steps. It drops needless turns
   ([`path_smooth_steps`](path_obstacles_and_smoothing.cpp)) and leads around objects, which count as circles on the
   ground ([`avoidance_build_path_steps`](avoidance_search.cpp)). An obstacle can also be jumped, vaulted, climbed,
   struck or shot.
4. **In the air.** [`path_build_flight_route`](actor_flight_paths.cpp) tries the straight line first. For a firing
   position in the level it can go around through flight points.
5. **Following.** Each tick [`actor_update_path_following`](actor_path_following.cpp) checks for arrival and points the
   actor at its next step. At the last step of a partial route, `actor_path_advance` stops the actor and marks the
   route incomplete. The separate check for reaching the goal can report arrival even on a partial route.
6. **Steering.** [`actor_update_movement`](actor_movement.cpp) picks the steering for the body: on foot, up a wall, in
   flight, in a vehicle that turns or in one that slides sideways. When an actor following a path gets stuck, it
   changes which links the next search may use.

A new goal can start a path search at once. For a periodic retry,
[`actor_schedule_periodic_updates`](../actor_lifecycle.cpp) gives at most one actor a turn per tick. Its wait must
exceed half a second and the longest wait among eligible actors passed over last tick.
A lift carries the path points bound to it
([path_node_bindings.cpp](path_node_bindings.cpp)).

## Where to start

- [path.cpp](path.cpp) shows the search through the sectors.
  [Path search and obstacle markers](../../../docs/notes/paths.md) explains its order and its costs.
- [pathfinding_surfaces.h](../../../include/ai/movement/pathfinding_surfaces.h) shows what a sector, an edge and a link
  are.
- [actor_biped_steering.cpp](actor_biped_steering.cpp) shows how an actor walks, turns and jumps. See also
  [Walking and jumping](../../../docs/notes/walking.md).
- [path_transitions.cpp](path_transitions.cpp) shows the parts of a path that are not walked: jumps, climbs and vaults.
- [actor_vehicle_turns.cpp](actor_vehicle_turns.cpp) shows how a driver decides between forward and reverse.
- [fighting_places](../fighting_places/README.md) chooses most of the places to go to. The body that walks is in
  [characters](../../characters/README.md), vehicles are in [vehicles](../../vehicles/README.md).

## The files

### Goals and plans

| File | What it holds |
| --- | --- |
| [actor_movement_goals.cpp](actor_movement_goals.cpp) [.h](../../../include/ai/movement/actor_movement_goals.h) | Sets routes to targets, cover, firing positions or perches and estimates braking distance |
| [actor_path_settings.cpp](actor_path_settings.cpp) [.h](../../../include/ai/movement/actor_path_settings.h) | Combines character abilities, orders and vehicle limits to choose permitted routes |
| [actor_path_planning.cpp](actor_path_planning.cpp) [.h](../../../include/ai/movement/actor_path_planning.h) | Plans ground and flight routes and records arrival or failure |

### Searching for a way over the ground

| File | What it holds |
| --- | --- |
| [path.cpp](path.cpp) [.h](../../../include/ai/movement/path.h) | Searches connected sectors for a low-cost route and builds steps for actors |
| [path_search_heap.cpp](path_search_heap.cpp) | Sets up a search and keeps its open nodes ordered by estimated cost |
| [path_sector_traces.cpp](path_sector_traces.cpp) [.h](../../../include/ai/movement/path_sector_traces.h) | Traces straight routes across sectors, finds obstructions and locates the ground below |
| [path_obstacles_and_smoothing.cpp](path_obstacles_and_smoothing.cpp) [.h](../../../include/ai/movement/path_obstacles_and_smoothing.h) | Groups nearby obstacles, finds routes around corners and removes unnecessary walking steps |
| [avoidance_search.cpp](avoidance_search.cpp) [.h](../../../include/ai/movement/avoidance_search.h) | Finds detours around obstacles and identifies actions for actors facing blocked paths |
| [path_transitions.cpp](path_transitions.cpp) [.h](../../../include/ai/movement/path_transitions.h) | Checks jumps, climbs and vaults and finds where each starts and ends |

### Sectors, ground points and moving ground

| File | What it holds |
| --- | --- |
| [pathfinding_surfaces.cpp](pathfinding_surfaces.cpp) [.h](../../../include/ai/movement/pathfinding_surfaces.h) | Finds the sector at a point of contact, walks around its edges and tells which way it faces |
| [ai_path_locations.cpp](ai_path_locations.cpp) [.h](../../../include/ai/movement/ai_path_locations.h) | Updates the ground point and sector of each actor and of the objects that it observes |
| [path_ground_point.cpp](path_ground_point.cpp) [.h](../../../include/ai/movement/path_ground_point.h) | Attaches a path point to an object when possible, otherwise keeps it in world coordinates |
| [path_node_bindings.cpp](path_node_bindings.cpp) [.h](../../../include/ai/movement/path_node_bindings.h) | Ties path points to a moving part of an object, such as a lift |
| [path_machine_removal.cpp](path_machine_removal.cpp) [.h](../../../include/ai/movement/path_machine_removal.h) | Clears the bindings of path points to the parts of a deleted machine |
| [pathfinding_object_owners.cpp](pathfinding_object_owners.cpp) [.h](../../../include/ai/movement/pathfinding_object_owners.h) | Connects placed scenery and machines to the pathfinding surfaces that belong to them |

### Walking, jumping and climbing

| File | What it holds |
| --- | --- |
| [actor_path_following.cpp](actor_path_following.cpp) [.h](../../../include/ai/movement/actor_path_following.h) | Advances through waypoints, detects arrival and schedules pauses and idle animations |
| [actor_movement.cpp](actor_movement.cpp) [.h](../../../include/ai/movement/actor_movement.h) | Steers actors along routes, detects when they get stuck and chooses crouching |
| [actor_biped_steering.cpp](actor_biped_steering.cpp) [.h](../../../include/ai/movement/actor_biped_steering.h) | Chooses how actors walk, turn, jump, climb and vault along their paths |
| [actor_path_maneuvers.cpp](actor_path_maneuvers.cpp) [.h](../../../include/ai/movement/actor_path_maneuvers.h) | Chooses evasive moves, jumps, climbs and vaults and adjusts vehicle speed and turns |
| [vehicle_approach.cpp](vehicle_approach.cpp) [.h](../../../include/ai/movement/vehicle_approach.h) | Finds the next point on a route around or over a vehicle, for example on the way to a seat |

### Flying

| File | What it holds |
| --- | --- |
| [actor_flight_paths.cpp](actor_flight_paths.cpp) [.h](../../../include/ai/movement/actor_flight_paths.h) | Finds direct flights or detours and prepares approaches to perches and landing sites |
| [actor_flight_movement.cpp](actor_flight_movement.cpp) [.h](../../../include/ai/movement/actor_flight_movement.h) | Switches between forward flight and hovering to negotiate turns, obstacles and waypoints |
| [actor_forward_flight.cpp](actor_forward_flight.cpp) [.h](../../../include/ai/movement/actor_forward_flight.h) | Steers aircraft around obstacles and keeps them flying past waypoints |
| [actor_flight_turning.cpp](actor_flight_turning.cpp) [.h](../../../include/ai/movement/actor_flight_turning.h) | Limits flight turns and lets hovering actors face independently of their travel direction |
| [actor_flight_avoidance.cpp](actor_flight_avoidance.cpp) [.h](../../../include/ai/movement/actor_flight_avoidance.h) | Steers flying actors around obstacles and slows them near surfaces |

### Driving

| File | What it holds |
| --- | --- |
| [actor_vehicle_turns.cpp](actor_vehicle_turns.cpp) [.h](../../../include/ai/movement/actor_vehicle_turns.h) | Chooses forward or reverse turns around obstacles to reach waypoints |
| [actor_vehicle_strafing.cpp](actor_vehicle_strafing.cpp) [.h](../../../include/ai/movement/actor_vehicle_strafing.h) | Steers toward waypoints while allowing drivers to face another direction |

### Records and declarations

| File | What it holds |
| --- | --- |
| [actor_path_movement.h](../../../include/ai/movement/actor_path_movement.h) | Movement and route records and calls for following waypoints and detecting arrival |
| [path_point_positions.h](../../../include/ai/movement/path_point_positions.h) | World and object-relative path points, scenario point sets and distance calculations |
