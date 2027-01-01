# The broad phase and the collision filter

Testing every pair of shapes for contact at every step would take too long. The physics world first runs the
*broad phase*, a quick search for bodies whose bounding boxes overlap. Only these pairs go on to the exact
tests, the *narrow phase*. The broad phase here is a *sweep*: it keeps the ends of all boxes in one sorted
list for each axis. The *collision filter* says which bodies may touch at all. An *island* is a group of
bodies that wake and sleep together.

## How it works

### How does the physics find a contact?

1. **The step.** The [world looks for contacts before moving the bodies](../dynamics/README.md#how-it-works).
   [`physlib_world_detect_collisions`](../dynamics/physlib_world_simulation_step.cpp) calls
   [`physlib_island_detect_collisions`](../dynamics/physlib_island_narrow_phase.cpp) for each active island.
2. **The boxes.** [`physlib_broad_phase_sweep_island`](../dynamics/physlib_island_broad_phase.cpp) asks the
   shape of each body for its box in world coordinates. It asks for half the world's `contact_margin` on each side.
   [`physlib_sweep_move_boxes`](physlib_sweep_move_boxes.cpp) slides the ends of these boxes through the three
   lists. When a lower end passes an upper end and the boxes overlap on the other two axes, an overlap
   begins or ends.
3. **The pairs.** [`physlib_island_update_pairs`](../dynamics/physlib_island_broad_phase.cpp) sorts two lists by
   object ID, one for overlaps that began and one for overlaps that ended. The first list includes pairs that
   other islands queued for this sweep. [`physlib_broadphase_dispatch_pair_changes`](physlib_broadphase_pair_dispatch.cpp)
   skips pairs in both lists. It reports new pairs that pass the filter and all remaining pairs that ended.
   The two kinds of object determine which listener gets the report. For two bodies the listener is the island.
4. **The agent.** [`physlib_island_add_pair`](../dynamics/physlib_overlap_pair_merge.cpp) can queue the pair for
   the other island's next sweep. When the pair is ready, the bodies' response types choose a contact manager
   and the shape types choose a *collision agent*. The agent tests the shapes and keeps track of their contacts
   from step to step. When the boxes part, [`physlib_island_remove_pair`](../dynamics/physlib_pair_cache_removal.cpp)
   ends the agent or cancels the queued pair.
5. **The contact.** The game normally uses [`physlib_narrow_phase_search_pairs`](../dynamics/physlib_contact_time_search.cpp),
   which can try earlier poses from the last step for selected pairs. With the contact threshold disabled,
   [`physlib_narrow_phase_collide_pairs`](../dynamics/physlib_island_narrow_phase.cpp) tests only the current poses.
   [Where two shapes touch](../contacts/README.md) shows how an agent finds a contact and what the manager does with it.

### Who may touch

Each body has a 32-bit filter key. [`c_physlib_collision_group_filter`](physlib_mask_filter.cpp) uses the low
five bits of the first key to select one of 32 masks. The low five bits of the second key select the bit in
that mask that allows the pair. The game calls these 32 groups *collision layers*.

Matching nonzero upper halves rule out a pair whatever the mask says. The game calls the upper 16 bits the
*filter group*. [`physlib_component_create_rigid_body`](../../physics/physlib_rigid_body_factory.cpp) normally
puts the object's slot number plus one there, so the bodies of one object pass through each other. Bodies
created in the fallen character layer all share one filter group.

The library uses the same key test for rays and parts of shapes. The [game's filter](../../physics/physlib_world.cpp)
can also exclude a part by its material when testing against the fixed body of the level. Otherwise its test for
a part uses the keys of the two whole bodies.

### Bodies that come and go

[`physlib_broadphase_insert_entity`](physlib_entity_broadphase_insertion.cpp) puts the box of a new body into
the sweep and hands its overlaps to the islands. It skips bodies without shapes and pairs of fixed bodies.
[`physlib_broadphase_remove_entity`](physlib_entity_broadphase_removal.cpp) does the opposite. Query volumes,
regions that track bodies by box overlap, have their boxes in the same sweep.

## Where to start

- [physlib_broadphase_pair_dispatch.cpp](physlib_broadphase_pair_dispatch.cpp) shows how an overlap gets from
  the sweep past the filter to its listener.
- [physlib_sweep_move_boxes.cpp](physlib_sweep_move_boxes.cpp) shows which crossings begin or end an overlap.
- [physlib_axis_sweep.h](../../../include/physics_library/overlaps/physlib_axis_sweep.h) explains the boxes, the
  sorted ends and the grid along x that shortens searches.
- [physlib_mask_filter.cpp](physlib_mask_filter.cpp) shows how two filter keys allow or exclude a pair.
- [physlib_world_creation.cpp](../../physics/physlib_world_creation.cpp) lists the groups that pass through each
  other in the game.
- [The world and its islands](../dynamics/README.md), [the exact tests](../contacts/README.md) and
  [query volumes](../query_volumes/README.md) have pages of their own.

## The files

### From bodies to overlapping pairs

| File | What it holds |
| --- | --- |
| [physlib_broadphase_pair_dispatch.cpp](physlib_broadphase_pair_dispatch.cpp) | Sorts overlap changes, filters new pairs and notifies listeners |
| [physlib_entity_broadphase_insertion.cpp](physlib_entity_broadphase_insertion.cpp) | Finds overlaps for an incoming body and sends new pairs to islands |
| [physlib_entity_broadphase_removal.cpp](physlib_entity_broadphase_removal.cpp) | Ends a departing body's overlaps and reports lost pairs to islands |
| [physlib_pair_listener_table.cpp](physlib_pair_listener_table.cpp) | Sets every broad phase pair type to ignore overlap changes initially |
| [physlib_pair_dispatch_deallocation.cpp](physlib_pair_dispatch_deallocation.cpp) | Releases broad phase listeners, listener tables and simulation islands |
| [physlib_broadphase_pairs.h](../../../include/physics_library/overlaps/physlib_broadphase_pairs.h) | Broad phase endpoints, pair ordering and the filter for new overlaps |
| [physlib_pair_dispatch.h](../../../include/physics_library/overlaps/physlib_pair_dispatch.h) | Broad phase listener table indexed by the two collidable types |
| [physlib_overlap_dispatcher.h](../../../include/physics_library/overlaps/physlib_overlap_dispatcher.h) | Sends each overlap that begins or ends to the listener for its kinds of object |

### The three-axis sweep

| File | What it holds |
| --- | --- |
| [physlib_axis_sweep_create.cpp](physlib_axis_sweep_create.cpp) | Creates the world's three-axis sweep and releases its grid on destruction |
| [physlib_axis_sweep.cpp](physlib_axis_sweep.cpp) [.h](../../../include/physics_library/overlaps/physlib_axis_sweep.h) | Sets up the three axes and temporary storage for finding overlapping boxes |
| [physlib_sweep_move_boxes.cpp](physlib_sweep_move_boxes.cpp) | Moves box endpoints and reports changes in overlaps and grid membership |
| [physlib_sweep_box_membership.cpp](physlib_sweep_box_membership.cpp) | Adds or removes individual boxes and records changes in overlaps and grid membership |
| [physlib_sweep_batches.cpp](physlib_sweep_batches.cpp) [.h](../../../include/physics_library/overlaps/physlib_sweep_batches.h) | Adds or removes groups of boxes and updates owner indices and grid cells |
| [physlib_sweep_batch_pairs.cpp](physlib_sweep_batch_pairs.cpp) | Finds overlaps gained or lost when a batch of boxes changes |
| [physlib_sweep_queries.cpp](physlib_sweep_queries.cpp) | Finds overlapping boxes, prepares endpoint lists for casts and reorders boxes |
| [physlib_sweep_casts.cpp](physlib_sweep_casts.cpp) | Finds possible collisions along rays and the paths of moving boxes |
| [physlib_sweep_all_bounds.cpp](physlib_sweep_all_bounds.cpp) | Returns world bounds for every sweep box or one owner |
| [physlib_sweep_box_bounds.cpp](physlib_sweep_box_bounds.cpp) | Recovers world bounds from stored endpoints and sizes the buffer for casts |
| [physlib_axis_sweep_delete.cpp](physlib_axis_sweep_delete.cpp) | Only the address of the sweep's destructor |
| [physlib_sweep_search.h](../../../include/physics_library/overlaps/physlib_sweep_search.h) | Searches for overlapping boxes and pairs of their owners |

### The sorted lists of box ends

| File | What it holds |
| --- | --- |
| [physlib_sweep_axis_insert.cpp](physlib_sweep_axis_insert.cpp) | Inserts both ends of a box into one sorted axis |
| [physlib_sweep_axis_merge.cpp](physlib_sweep_axis_merge.cpp) | Merges or removes batches of endpoints along one axis |
| [physlib_sweep_box_slots.cpp](physlib_sweep_box_slots.cpp) | Updates endpoint positions when a box enters or leaves the sweep |
| [physlib_array_remove_two.cpp](physlib_array_remove_two.cpp) | Removes both endpoints of a box from a sorted axis |
| [physlib_sweep_sorting.cpp](physlib_sweep_sorting.cpp) [.h](../../../include/physics_library/overlaps/physlib_sweep_sorting.h) | Sorts list positions, box ends by coordinate and boxes by their lower x |
| [physlib_sweep_origin_shift.cpp](physlib_sweep_origin_shift.cpp) | Moves the origin of the sweep's coordinates and shifts every box end to match |
| [physlib_sweep_shift_endpoints.cpp](physlib_sweep_shift_endpoints.cpp) | Shifts endpoints and reports owners that reach coordinate limits |
| [physlib_sweep_array_storage.cpp](physlib_sweep_array_storage.cpp) | Initializes empty axes and releases owned index storage |
| [physlib_sweep_quantization.h](../../../include/physics_library/overlaps/physlib_sweep_quantization.h) | Compact box coordinates and calls to convert bounds and test overlaps |
| [sweep_index_updater.h](../../../include/physics_library/overlaps/sweep_index_updater.h) | Calls to adjust endpoint positions when boxes enter or leave a sweep |
| [physlib_sweep_index_arrays.h](../../../include/physics_library/overlaps/physlib_sweep_index_arrays.h) | Arrays of box indices and endpoint positions for sweeps |

### The filter by collision groups

| File | What it holds |
| --- | --- |
| [physlib_mask_filter.cpp](physlib_mask_filter.cpp) | Tests collision group rules for bodies, child shapes and rays |
| [pair_filter_class.h](../../../include/physics_library/overlaps/pair_filter_class.h) | Group filters deciding which bodies, shape parts and rays may collide |
| [physlib_mask_filter_groups.cpp](physlib_mask_filter_groups.cpp) | Enables collisions between sets of groups or disables individual group pairs |
| [physlib_mask_filter_factory.cpp](physlib_mask_filter_factory.cpp) [.h](../../../include/physics_library/overlaps/physlib_mask_filter_factory.h) | Creates a filter from a table of allowed group pairs |
| [physlib_mask_filter_defaults.cpp](physlib_mask_filter_defaults.cpp) [.h](../../../include/physics_library/overlaps/physlib_mask_filter_defaults.h) | Default settings enable all bits in mask zero and clear the other 31 masks. The filter's default constructor enables all 32 masks |
| [physlib_mask_filter_settings.cpp](physlib_mask_filter_settings.cpp) | Copies the 32 group masks between a filter and its settings |
| [physlib_mask_filter_callbacks.cpp](physlib_mask_filter_callbacks.cpp) [.h](../../../include/physics_library/overlaps/physlib_mask_filter_callbacks.h) | Connects the type system's settings callbacks to the filter's getter and setter |
| [physlib_mask_filter_descriptor.cpp](physlib_mask_filter_descriptor.cpp) | Shares one type record between the group filter and the level collision filter |

### The default filter and other filters

| File | What it holds |
| --- | --- |
| [physlib_default_filter_construction.cpp](physlib_default_filter_construction.cpp) | Creates the default filter for worlds without custom collision rules |
| [physlib_default_filter_queries.cpp](physlib_default_filter_queries.cpp) | Allows every collision and ray hit against bodies and children |
| [physlib_default_filter_deletion.cpp](physlib_default_filter_deletion.cpp) | Destroys the default filter and optionally frees its storage |
| [physlib_default_filter.h](../../../include/physics_library/overlaps/physlib_default_filter.h) | Default collision filter and tests for bodies, child shapes and rays |
| [physlib_filter_methods.h](../../../include/physics_library/overlaps/physlib_filter_methods.h) | Name and type methods of the default filter in the port |
| [physlib_collision_filter_destruction.cpp](physlib_collision_filter_destruction.cpp) [.h](../../../include/physics_library/overlaps/physlib_collision_filter_destruction.h) | Destroys the bases of the default filter |
| [physlib_filter_destructors.cpp](physlib_filter_destructors.cpp) | Only the addresses of the destructors for the group filter and its bases |
