# Objects: what all things in a level have in common, doors and scenery

Characters, vehicles, weapons, projectiles, doors, switches, crates and scenery are all *objects*.
An object's *types* build on each other. A door is a machine, a machine is a device, and a device is an object.
Each type has a table of callbacks, functions the game calls to create, update and remove objects of that type.
A model's *nodes* are its joints. Their positions and orientations make up its *pose*.
A level consists of *clusters*, regions joined by *portals*. The game normally updates only objects in clusters that are active.
This folder has the common part and the simple types. [Characters](../characters/README.md),
[vehicles](../vehicles/README.md) and [weapons](../weapons/README.md) have folders of their own.

## How it works

1. **Creation.** The scenario, the level's main record, lists the objects that are placed in it, and
   [`object_create_from_scenario`](object_attachment.cpp) creates one of them. [`object_new_from_placement`](object_creation.cpp)
   also creates objects that appear during play, such as bullets. It allocates memory, calls the creation callbacks
   starting with the base type, builds the pose and adds the object to the clusters if a section is loaded. If the object has a physics
   component, it adds that component to the physics world.
2. **Storage.** [`object_allocate`](object_memory_and_update.cpp) takes a slot in `g_object_headers` and a
   [block of memory](../memory/README.md#where-an-object-fits) for the object. The slot holds a pointer to the block.
   If the block grows it can move. Use the live index to read the pointer again with
   [`OBJECT_DATUM_AT`](../../include/objects/object_datum.h). If the slot could have changed hands, use
   [`object_try_get`](object_search.cpp) to check the index and type.
3. **The tick.** A tick is one step of the simulation. [`objects_run_tick_updates`](object_lifecycle.cpp) updates active, awake
   objects, platforms first. Deferred objects wait for `objects_finish_tick`. After [physics moves the bodies](../physics/README.md#how-it-works),
   [`objects_update_after_physics`](object_lifecycle.cpp) visits objects due for another update.
   [`object_copy_physics_motion`](object_attachment.cpp) copies position and velocity from the bodies that drive the object.
   For a single object, see [`object_tick_before_physics`](object_memory_and_update.cpp). An object with nothing to do falls asleep.
4. **Parents.** [`object_attach_by_markers`](object_attachment.cpp) hangs a child on a *marker*, a named point of its parent's
   model. [`object_nodes_build_from_pose`](object_transforms.cpp) then takes the parent into account in the child's pose.

### One projectile from creation to removal

1. **Make it.** For a [shot from a weapon](../weapons/README.md#how-does-a-bullet-hit),
   [`weapon_barrel_create_projectiles`](../weapons/weapons.cpp) gives [`object_new_from_placement`](object_creation.cpp) a placement,
   a record with the starting position, direction and other initial values.
2. **Move it.** A projectile traces its own path. [`projectile_advance_flight`](../weapons/projectiles.cpp)
   checks for a hit along the way. In free flight it calls [`object_set_position_and_axes`](object_transforms.cpp)
   to move and turn the shot.
3. **Mark it.** In solo play, after `projectile_trigger_explosion`, `projectile_advance_flight` continues into the `_projectile_remove` case.
   [`object_request_deletion`](object_deletion.cpp) marks the header and hides the shot. Its storage is still there.
4. **Free it.** [`objects_finish_tick`](object_lifecycle.cpp) runs delayed updates and fires pending shots first.
   For each marked object it calls `object_prepare_for_freeing`, then [`object_free_with_children`](object_attachment.cpp).
   [`object_free`](object_memory_and_update.cpp) releases the block and the header slot. The index is now invalid.

### How does a door open?

1. A door and its switch share a *position group*. This device group holds the target position, 0 for closed and 1 for open.
2. When a character or vehicle uses the switch, [`control_activate`](device_control.cpp) asks
   [`device_group_request_value`](devices.cpp) for a new target.
   A script can also ask the door to open by passing the door and `1.0` to
   [built-in 256](../scripts/hs_evaluation.cpp), [`hs_device_request_position`](../scripts/hs_game_evaluators.cpp).
3. [`device_advance_tick`](devices.cpp) moves the door toward the target after any opening delay.
   The door's power sets its speed and acceleration.
4. [`machine_tick`](machine_object_type.cpp) checks an automatic door every fourth tick for nearby characters and vehicles
   that can open it. [`objects_search_by_radius`](object_transforms.cpp) tests the distance. In a distributed game the
   host makes this check. An accepted request changes the target at once. Motion can start on the next device update.
5. `machine_tick` also moves the door's physics bodies. If the door can move and its target is above zero,
   the game can see through its portals even before it moves. They stay open until the door closes.
   The door's position sets how much sound the portals block.
6. [`device_adjust_node_orientations`](devices.cpp) samples the door's animations.
   [`object_nodes_build_from_pose`](object_transforms.cpp) combines child transforms with their parents to place the joints.

### How does a lift carry somebody?

[`platform_mark_carried_objects`](moving_platforms.cpp) finds the riders before physics, and
[`platform_update_motion`](moving_platforms.cpp) records the platform's motion after it. Items and projectiles follow through
[`object_move_with_platform`](moving_platforms.cpp) when their turn comes in `objects_finish_tick`.
For a walking character, [`character_physics_step_walker`](../characters/character_physics_walking.cpp)
works out the step relative to the platform, then adds the platform's velocity back.

## Where to start

- [object_lifecycle.cpp](object_lifecycle.cpp) shows the passes of a tick over all objects.
- [object_memory_and_update.cpp](object_memory_and_update.cpp) shows one object's turn and what keeps it awake.
- [object_transforms.cpp](object_transforms.cpp) shows how to place and move objects and search by radius.
- [object_search.cpp](object_search.cpp) shows how to look up one object or walk over many.
- [devices.cpp](devices.cpp) shows how doors, lifts and switches move, also by script.

Notes: [the object tick](../../docs/notes/object_tick.md), [object storage](../../docs/notes/object_memory.md),
[positions and parents](../../docs/notes/object_positions.md), [switches](../../docs/notes/devices.md),
[crates](../../docs/notes/crates_and_pickups.md).

## The files

### Object storage, creation and the tick

| File | What it holds |
| --- | --- |
| [object_lifecycle.cpp](object_lifecycle.cpp) [.h](../../include/objects/object_lifecycle.h) | Sets up object storage, tracks active clusters, orders object updates and reports weapon noise |
| [object_creation.cpp](object_creation.cpp) [.h](../../include/objects/object_creation.h) | Allocates model data, runs creation callbacks and unwinds failed placements |
| [object_memory_and_update.cpp](object_memory_and_update.cpp) [.h](../../include/objects/object_memory_and_update.h) | Allocates objects, reclaims space and updates objects and children before and after physics |
| [object_deletion.cpp](object_deletion.cpp) [.h](../../include/objects/object_deletion.h) | Marks objects for deletion and releases names, carrier entries and network records |
| [object_search.cpp](object_search.cpp) | Looks up one object, walks over all of a type and finds parents and objects in clusters |
| [object_base_type.cpp](object_base_type.cpp) [.h](../../include/objects/object_base_type.h) | Supplies shared values, chooses colors, links simulation entities and schedules cleanup |
| [object_type_linking.cpp](object_type_linking.cpp) [.h](../../include/objects/object_type_linking.h) | Builds the startup list, adjusts placements and announces map section changes |
| [object_dispatch_sse.cpp](object_dispatch_sse.cpp) [.h](../../include/objects/object_dispatch_sse.h) | Runs lifecycle callbacks base first and stops queries at the first answer |
| [object_dispatch.cpp](object_dispatch.cpp) [.h](../../include/objects/object_dispatch.h) | Notifies types of movement, pose changes, sound, physics detachment and parent destruction |

### Positions, parents and motion

| File | What it holds |
| --- | --- |
| [object_transforms.cpp](object_transforms.cpp) [.h](../../include/objects/object_transforms.h) | Places and moves objects, builds the matrices of their nodes and finds objects nearby |
| [object_set_placement.cpp](object_set_placement.cpp) [.h](../../include/objects/object_set_placement.h) | Checks world coordinates and applies position and orientation changes to physics and clusters |
| [object_attachment.cpp](object_attachment.cpp) [.h](../../include/objects/object_attachment.h) | Links children to parents, starts attachments and adjusts the active garbage count |
| [object_attachments.cpp](object_attachments.cpp) [.h](../../include/objects/object_attachments.h) | Finds children near markers, reattaches children by node and toggles object physics |
| [object_queries.cpp](object_queries.cpp) [.h](../../include/objects/object_queries.h) | Reads node positions, inherited visibility and the root object's location and motion |
| [object_nodes_access.cpp](object_nodes_access.cpp) [.h](../../include/objects/object_nodes_access.h) | Returns a pointer to the stored node matrices and their count |
| [object_bounds.cpp](object_bounds.cpp) [.h](../../include/objects/object_bounds.h) | Copies the bounding sphere's center and the raw bits of its radius |
| [object_velocity_change.cpp](object_velocity_change.cpp) [.h](../../include/objects/object_velocity_change.h) | Sets velocities and wakes the object and parents above a speed threshold |
| [object_velocities.h](../../include/objects/object_velocities.h) | Stores an object's velocities without marking them for a network update |

### Moving platforms and riders

| File | What it holds |
| --- | --- |
| [object_carrier_list.cpp](object_carrier_list.cpp) [.h](../../include/objects/object_carrier_list.h) | Tracks up to 32 platforms and wakes active items and bipeds on removal |
| [moving_platforms.cpp](moving_platforms.cpp) [.h](../../include/objects/moving_platforms.h) | Claims nearby riders, samples platform motion and applies the change to riders |
| [moving_platform_velocity.cpp](moving_platform_velocity.cpp) [.h](../../include/objects/moving_platform_velocity.h) | Calculates how platform movement and rotation affect velocity at a rider's position |

### Machines, switches and light fixtures

| File | What it holds |
| --- | --- |
| [devices.cpp](devices.cpp) [.h](../../include/objects/devices.h) | Moves doors, lifts and other devices toward the targets of their groups or along a script |
| [device_control.cpp](device_control.cpp) [.h](../../include/objects/device_control.h) | Translates button presses and switch toggles into requests to device groups |
| [device_position_snap.cpp](device_position_snap.cpp) [.h](../../include/objects/device_position_snap.h) | Sets the position group instantly and forces an update on the selected device |
| [machine_object_type.cpp](machine_object_type.cpp) [.h](../../include/objects/machine_object_type.h) | Checks door proximity, turns gears, drives physics bodies and updates portal visibility and sound |
| [machine_door_automation.cpp](machine_door_automation.cpp) [.h](../../include/objects/machine_door_automation.h) | Switches automatic door opening and closing independently and wakes affected machines |
| [machine_portals.cpp](machine_portals.cpp) [.h](../../include/objects/machine_portals.h) | Gives doors the portals that they control and sets which are open |
| [machine_portal_storage.cpp](machine_portal_storage.cpp) [.h](../../include/objects/machine_portal_storage.h) | Reserves game state memory to record which machine-controlled portals are open |
| [machine_portal_cleanup.cpp](machine_portal_cleanup.cpp) [.h](../../include/objects/machine_portal_cleanup.h) | Clears each machine's references to portals when a section of the level unloads |
| [machine_pathfinding_policy.h](../../include/objects/machine_pathfinding_policy.h) | Says if path searches go around a placed machine, walk on it or ignore it |
| [scenario_light_fixtures.cpp](scenario_light_fixtures.cpp) [.h](../../include/objects/scenario_light_fixtures.h) | Applies scenario color, intensity and cone angles to newly placed light fixtures |

### Scenery, crates and debris

| File | What it holds |
| --- | --- |
| [scenery.cpp](scenery.cpp) [.h](../../include/objects/scenery.h) | Sets pathfinding and lighting policies, advances animations and maintains collision surface lookups |
| [scenery_animation.cpp](scenery_animation.cpp) [.h](../../include/objects/scenery_animation.h) | Starts scenery animations and tells whether an animation graph fits a model |
| [crates.cpp](crates.cpp) [.h](../../include/objects/crates.h) | Requires a physics body, applies forces and records the last tick in which a crate moved |
| [garbage.cpp](garbage.cpp) [.h](../../include/objects/garbage.h) | Sets up temporary debris for [garbage collection](../../docs/notes/object_memory.md#dead-bodies-and-cleanup) |
| [sound_emitter.cpp](sound_emitter.cpp) [.h](../../include/objects/sound_emitter.h) | Disables shadows and copies sound range, height, cone angles and outer gain |

### Models, appearance and lighting

| File | What it holds |
| --- | --- |
| [object_regions.cpp](object_regions.cpp) [.h](../../include/objects/object_regions.h) | Chooses the look of each model region, as when damage changes it, and keeps the colors |
| [object_region_choices.h](../../include/objects/object_region_choices.h) | Remembers how each region's version was chosen, for the next change |
| [render_model_nodes_and_permutations.cpp](render_model_nodes_and_permutations.cpp) [.h](../../include/objects/render_model_nodes_and_permutations.h) | Builds poses and chooses weighted alternatives for model parts as damage changes |
| [model_name_lookup.cpp](model_name_lookup.cpp) [.h](../../include/objects/model_name_lookup.h) | Finds model variants, regions and alternative versions of a region by name |
| [object_baked_lighting.cpp](object_baked_lighting.cpp) [.h](../../include/objects/object_baked_lighting.h) | Finds the baked light of placed objects. Also sets shields and has helpers for flags |
| [object_shadow_flag.cpp](object_shadow_flag.cpp) | Turns shadows on or off when the object's definition permits it |
| [drawn_node_count.h](../../include/objects/drawn_node_count.h) | Reserves enough nodes for a drawn model that has more than its object's record (PC version only) |

### Named values and script changes

| File | What it holds |
| --- | --- |
| [object_function_lookup.cpp](object_function_lookup.cpp) [.h](../../include/objects/object_function_lookup.h) | Finds a named value: a script's, a constant, a function's or the parent's |
| [object_function_evaluate.cpp](object_function_evaluate.cpp) [.h](../../include/objects/object_function_evaluate.h) | Applies curves, scaling, thresholds and enabling conditions to object inputs |
| [object_interpolated_values.cpp](object_interpolated_values.cpp) [.h](../../include/objects/object_interpolated_values.h) | Blends existing values over ticks and starts new names at their targets |
| [object_interpolated_values_setup.cpp](object_interpolated_values_setup.cpp) [.h](../../include/objects/object_interpolated_values_setup.h) | Allocates the shared table and frees all 32 slots at map start |
| [object_value_fades.cpp](object_value_fades.cpp) [.h](../../include/objects/object_value_fades.h) | Clears scripted blends and sets the rate and duration of shield damage fades |
| [holidays.cpp](holidays.cpp) [.h](../../include/objects/holidays.h) | Recognizes six local dates, four of which change the seasonal object value |

### Objects and lights in map clusters

| File | What it holds |
| --- | --- |
| [cluster_partition_insertion.cpp](cluster_partition_insertion.cpp) [.h](../../include/objects/cluster_partition_insertion.h) | Adds links in both directions using a cluster mask or a sphere search |
| [cluster_reference_lists.cpp](cluster_reference_lists.cpp) [.h](../../include/objects/cluster_reference_lists.h) | Allocates link pools, updates stored cluster records and removes paired links |
| [object_cluster_walk.cpp](object_cluster_walk.cpp) [.h](../../include/objects/object_cluster_walk.h) | Starts a walk over the clusters occupied by an object's topmost parent |

### Records and declarations

| File | What it holds |
| --- | --- |
| [object_datum.h](../../include/objects/object_datum.h) | Shared object records for identity, family links, position, motion, health and attachments |
| [object_kinds.h](../../include/objects/object_kinds.h) | Object types and groups used for searches, interaction and round cleanup |
| [object_tag_definitions.h](../../include/objects/object_tag_definitions.h) | Shared object definitions and additional fields for units, bipeds and creatures |
| [model_tag.h](../../include/objects/model_tag.h) | Model records linking visible parts, attachments, animation, collision, physics and damage |
| [object_placement_data.h](../../include/objects/object_placement_data.h) | Creation record specifying position, motion, ownership, appearance and initial physics state |
| [placement_identifier.h](../../include/objects/placement_identifier.h) | Shared identifier and comparison for matching live objects to scenario placements |
| [object_placement_flags.h](../../include/objects/object_placement_flags.h) | Flags that say whether an object is out of the level, in its clusters or active in physics |
| [object_markers.h](../../include/objects/object_markers.h) | Marker records and calls to find named positions and orientations on object models |
| [object_iterator.h](../../include/objects/object_iterator.h) | Cursor and calls for visiting objects that match selected types and flags |
| [object_search_marks.h](../../include/objects/object_search_marks.h) | Search marks that prevent counting an object in several clusters twice |
| [partition_colliding_storage.h](../../include/objects/partition_colliding_storage.h) | Cluster links for objects that can collide |
| [partition_noncolliding_storage.h](../../include/objects/partition_noncolliding_storage.h) | Cluster links for objects without collision |
| [object_script_values.h](../../include/objects/object_script_values.h) | Records and calls for scripted object value blends and shield damage fades |
