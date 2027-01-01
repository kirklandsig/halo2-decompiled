# Levels, map files and their sections

A map file holds the data of a level or of the main menu. Some data comes from shared map files.
The records in a map are called tags.
One tag, the scenario, lists the sections of the level and the objects to place in them.
The game loads one section at a time. The code calls it a structure BSP. BSP stands for binary space partitioning.
Each branch in a tree divides space in two with a plane. The regions at the ends of the branches are leaves.
Leaves belong to *clusters*, each about the size of a room. Openings called *portals* connect clusters.

While you walk, the game can copy the next map to disk and [read ahead in the current section](#loading-as-you-walk).
Changing sections takes a separate request.

## How it works

1. **The copy.** [`cache_files_reset_and_open`](map_cache_startup.cpp) opens six slots on the hard disk: two for campaign levels, one
   for a multiplayer level, one for the menu and two for shared data. Each frame [`map_load_request_update`](loading.cpp)
   checks whether to request a copy. In the campaign [`campaign_get_next_map_path`](campaign_map_path.cpp) can name the next level.
   [`cache_copy_advance`](cache_copy_state_machine.cpp) copies a map piece by piece. It writes the header last, so an unfinished
   copy cannot pass for a good one.
2. **The request.** [`main_request_map_change`](main_map_resources.cpp) keeps the options of the next game. Early in each frame
   [`main_perform_pending_map_change`](main_map_transitions.cpp) checks for a request. Once pending save requests have finished
   and no lost connection dialog is open, it hands the options to [`main_change_map`](main_map_transitions.cpp).
   [`main_unload_current_map`](game_map_shutdown.cpp) releases the old map's caches, scenario and heap.
   [`game_memory_switch_stage`](main_map_resources.cpp) keeps the subsystems' allocations if the next map uses the same
   [memory budget](../memory/README.md#how-it-works).
3. **Loading.** [`main_load_from_options`](map_resource_startup.cpp) waits for the copy if it has to, with a loading screen or a movie.
   [`cache_files_load_map`](map_tags_and_load_progress.cpp) reads the tags and sets `g_tag_instances`, the table of all tags.
   It sets `g_scenario` and `g_globals_tag` if the scenario index is not `NONE`.
   Textures, sounds and other large data stay on the disk until a cache asks for them.
4. **The start.** [`main_start_loaded_map`](main_map_transitions.cpp) starts the subsystems, places objects and lights,
   adds player records and loads the starting section. In campaign and multiplayer games it then spawns squads
   unless this machine is a distributed client.
   If the map does not load or start, the game tries the menu once. If that fails too, no map is loaded.

### Loading as you walk

**Within a section**, [`camera_observer_update_all`](resource_requests.cpp) moves each camera and finds its
[cluster](#levels-map-files-and-their-sections), a region about the size of a room.
Outside cutscenes, the first frame after a reset of all cameras uses [`cluster_predict_visible_resources`](../rendering/render_visibility_lists.cpp)
to request data for that cluster and those it could see. Later frames use `cluster_predict_adjacent_resources`.
The search starts in clusters seen in the last picture. It looks through portals for neighbors still out of sight.
[`predicted_resources_request`](resource_requests.cpp) can start loading geometry and lighting.
It only checks whether sounds are ready. The later frames skip bitmaps in this search.

**At a section boundary**, follow the request across two [frames](../main/README.md). The code calls a section a BSP.

1. Late in a tick, [`players_late_update`](../players/player_lifecycle.cpp) calls
   [`trigger_volume_contains_object`](../scripts/trigger_volumes.cpp). It tests whether the center of the player's body
   is inside a *trigger volume*, a box marked in the map. [`main_ask_to_change_bsp`](../main/main_requests.cpp) records a valid new destination.
   Asking for the current section cancels a pending switch.
2. Before the next input, [`main_perform_change_bsp`](../main/main_quit_and_bsp_switch.cpp) calls
   [`structure_change`](scenario_structure_change.cpp). [`object_placement_on_bsp_change`](scenario_object_placement.cpp)
   decides which objects stay before the old section closes.
3. [`cache_files_load_structure_bsp`](map_tags_and_load_progress.cpp) waits for the new section's geometry,
   collision data and any lighting stored with it. [`game_bsp_begin`](../main/game_bsp_begin.cpp) calls the subsystems
   in [table order](../main/game_subsystem_callbacks.cpp). [`object_placement_on_bsp_load`](scenario_object_placement.cpp)
   creates missing objects unless a cutscene prevents it. Then [`players_relocate_after_bsp_load`](../players/player_creation.cpp)
   can bring the players together. Time spent switching does not count toward the new frame's ticks.

## Where to start

- [main_map_transitions.cpp](main_map_transitions.cpp) shows a change of map and a restart.
- [loading.cpp](loading.cpp) shows which map is copied next. [cache_copy_requests.cpp](cache_copy_requests.cpp) decides between requests.
- [map_tags_and_load_progress.cpp](map_tags_and_load_progress.cpp) shows how a file becomes a table of tags.
- [`location_find_for_position`](structure_location.cpp) finds a point's cluster through the leaves of the section's tree.
  [`structure_flood_from_sphere`](structure_cluster_portals.cpp) finds the clusters a sphere reaches through portals.
- [level_catalog.cpp](level_catalog.cpp) shows where the menus get their levels.
  [multiplayer_map_packages.cpp](multiplayer_map_packages.cpp) adds the downloaded ones.
- [scenario_object_placement.cpp](scenario_object_placement.cpp) shows what becomes of objects when the section changes. The notes on
  [crates and equipment](../../docs/notes/crates_and_pickups.md) and [switches and lights](../../docs/notes/devices.md) tell what a
  placement contains.
- [structure_geometry.h](../../include/maps/structure_geometry.h) has the records of a section. [Rendering](../rendering/README.md)
  decides what is drawn of it.
- [game_map_begin.cpp](../main/game_map_begin.cpp) in [main](../main/README.md) runs the subsystems' functions for a new map.

## The files

### Changing maps

| File | What it holds |
| --- | --- |
| [main_map_transitions.cpp](main_map_transitions.cpp) [.h](../../include/maps/main_map_transitions.h) | Starts, unloads and restarts maps and tries the menu after startup failures |
| [main_map_resources.cpp](main_map_resources.cpp) [.h](../../include/maps/main_map_resources.h) | Queues map changes, switches memory stages and opens or closes resource caches |
| [map_resource_startup.cpp](map_resource_startup.cpp) [.h](../../include/maps/map_resource_startup.h) | Waits for the copy, loads tags, builds physics shapes and starts resource caches |
| [main_map_copy_wait.cpp](main_map_copy_wait.cpp) [.h](../../include/maps/main_map_copy_wait.h) | Lends the copier a temporary texture cache while the game waits |
| [game_map_shutdown.cpp](game_map_shutdown.cpp) [.h](../../include/maps/game_map_shutdown.h) | Ends play and releases either a loaded map or the temporary texture cache |

### Choosing levels and installing map packs

| File | What it holds |
| --- | --- |
| [level_catalog.cpp](level_catalog.cpp) [.h](../../include/maps/level_catalog.h) | Looks up paths and sorts campaign and multiplayer lists by different keys |
| [campaign_map_path.cpp](campaign_map_path.cpp) [.h](../../include/maps/campaign_map_path.h) | Finds the next campaign level by map ID and returns its path |
| [multiplayer_map_packages.cpp](multiplayer_map_packages.cpp) [.h](../../include/maps/multiplayer_map_packages.h) | Checks package checksums, updates multiplayer entries and copies previews into existing textures |

### Copying maps to the hard disk

| File | What it holds |
| --- | --- |
| [loading.cpp](loading.cpp) [.h](../../include/maps/loading.h) | Chooses background copies and keeps network sessions active while required maps load |
| [cache_copy_requests.cpp](cache_copy_requests.cpp) [.h](../../include/maps/cache_copy_requests.h) | Finds cached maps, sets copy priorities and counts failures for each path |
| [cache_copy_state_machine.cpp](cache_copy_state_machine.cpp) [.h](../../include/maps/cache_copy_state_machine.h) | Copies maps in pieces, checks dependencies and checksums, and retries failed copies |
| [map_transfer_status.cpp](map_transfer_status.cpp) [.h](../../include/maps/map_transfer_status.h) | Reports pending copies and estimates progress from copy state and byte counts |
| [map_copy_pace.h](../../include/maps/map_copy_pace.h) | Takes more than one step of a map copy in a frame (PC version only) |
| [map_copy_signal.h](../../include/maps/map_copy_signal.h) | Lets the loading screen sleep until a step of the copy is done (PC version only) |

### Opening and reading the disk cache

| File | What it holds |
| --- | --- |
| [map_cache_startup.cpp](map_cache_startup.cpp) [.h](../../include/maps/map_cache_startup.h) | Opens the disk cache and discards copies after language or version changes |
| [cache_file_slots.cpp](cache_file_slots.cpp) [.h](../../include/maps/cache_file_slots.h) | Maps slots to drives and picks a replacement by type, size and timestamp |
| [cache_file_reads.cpp](cache_file_reads.cpp) [.h](../../include/maps/cache_file_reads.h) | Opens and resizes files, checks headers and reads current or shared map data |
| [cache_file_size_limits.cpp](cache_file_size_limits.cpp) [.h](../../include/maps/cache_file_size_limits.h) | Gives the largest permitted file size for each map type |
| [cache_file_cleanup.cpp](cache_file_cleanup.cpp) [.h](../../include/maps/cache_file_cleanup.h) | Waits for outstanding reads and deletes cached maps from both parts of the hard disk |

### Tags and resource requests

| File | What it holds |
| --- | --- |
| [map_tags_and_load_progress.cpp](map_tags_and_load_progress.cpp) [.h](../../include/maps/map_tags_and_load_progress.h) | Loads tags, structures and lightmaps and estimates copy progress including shared maps |
| [level_limits.h](../../include/maps/level_limits.h) | Checks a level against its memory and the game's tables (PC version only) |
| [level_data_fit.h](../../include/maps/level_data_fit.h) | Releases a level whose data the game cannot use, right after reading it (PC version only) |
| [cache_tag_instances.cpp](cache_tag_instances.cpp) [.h](../../include/maps/cache_tag_instances.h) | Finds a tag entry by slot and checks its full index |
| [resource_requests.cpp](resource_requests.cpp) [.h](../../include/maps/resource_requests.h) | Updates cameras, requests geometry, lighting and textures, and checks cached sound chunks |
| [tag_function.cpp](tag_function.cpp) [.h](../../include/maps/tag_function.h) | Evaluates and blends curves stored in tags to produce numbers and colors |

### Level sections, clusters and portals

| File | What it holds |
| --- | --- |
| [scenario_structure_change.cpp](scenario_structure_change.cpp) [.h](../../include/maps/scenario_structure_change.h) | Switches section geometry, collision data and baked lighting and notifies game subsystems |
| [structure_location.cpp](structure_location.cpp) [.h](../../include/maps/structure_location.h) | Finds the leaf and cluster of a point |
| [structure_cluster_portals.cpp](structure_cluster_portals.cpp) [.h](../../include/maps/structure_cluster_portals.h) | Finds leaves, follows portals through clusters and selects the sky for each cluster |
| [structure_cluster_lookup.cpp](structure_cluster_lookup.cpp) [.h](../../include/maps/structure_cluster_lookup.h) | Finds a leaf's cluster and tests potential visibility between clusters |
| [structure_point_cluster.cpp](structure_point_cluster.cpp) [.h](../../include/maps/structure_point_cluster.h) | Finds the cluster 0.1 world units above a point |
| [location_queries.cpp](location_queries.cpp) [.h](../../include/maps/location_queries.h) | Finds placed names, lifts points into the level and tests visibility and submersion |

### Scenario objects and markers

| File | What it holds |
| --- | --- |
| [scenario_object_placement.cpp](scenario_object_placement.cpp) [.h](../../include/maps/scenario_object_placement.h) | Creates scenario objects and hides, restores or removes them as sections change |
| [scenario_placement_setup.cpp](scenario_placement_setup.cpp) [.h](../../include/maps/scenario_placement_setup.h) | Keeps the number of the previous section |
| [scenario_named_objects.h](../../include/maps/scenario_named_objects.h) | The table of names in a scenario, each with the placement of its object |
| [marker_accessors.cpp](marker_accessors.cpp) [.h](../../include/maps/marker_accessors.h) | Reads spawn and teleporter positions and facing angles from the scenario |
| [marker_search.cpp](marker_search.cpp) [.h](../../include/maps/marker_search.h) | Finds the markers of flags, goals and teleporters by type, team, number, radius and height |

### Records and declarations

| File | What it holds |
| --- | --- |
| [map_types.h](../../include/maps/map_types.h) | Map categories, copy states, request modes and copy priorities |
| [map_file_path.h](../../include/maps/map_file_path.h) | Map names and paths used to compare requests with cached files |
| [cache_copy_globals.h](../../include/maps/cache_copy_globals.h) | Active and waiting requests, copy steps, file headers, progress and results |
| [cache_file_table.h](../../include/maps/cache_file_table.h) | Open map files, the current slot and failure counts for recent copies |
| [cache_file_record.h](../../include/maps/cache_file_record.h) | An open map file and its cached header |
| [level_definitions.h](../../include/maps/level_definitions.h) | Menu pictures and translated text, plus multiplayer paths, display order and team limits |
| [tag_groups.h](../../include/maps/tag_groups.h) | Four-character codes identifying types of map tags |
| [tag_links.h](../../include/maps/tag_links.h) | References between tags and arrays of elements within a tag |
| [tag_data.h](../../include/maps/tag_data.h) | A block of raw bytes within a tag, such as a curve, with its size |
| [tag_function_data.h](../../include/maps/tag_function_data.h) | Curve types, parameters, output limits and color palettes |
| [structure_geometry.h](../../include/maps/structure_geometry.h) | A section's clusters, portals, leaves and repeated pieces, for drawing and for collisions |
| [structure_cluster_visibility.h](../../include/maps/structure_cluster_visibility.h) | Tests potential visibility between clusters without checking whether doors are open |
| [cluster_marks_storage.h](../../include/maps/cluster_marks_storage.h) | Marks clusters and geometry instances already visited during a search |
| [location_zones.h](../../include/maps/location_zones.h) | A test for points under water |
