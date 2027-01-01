# The physics world and one step of it

This folder holds the physics library's *world* and the *rigid bodies* in it, solid things that keep their shape, such as
crates, vehicles, fallen characters and the level itself. A *constraint* limits how two bodies move relative to each
other. It can be a joint or a contact that keeps them apart. A *motion* holds a body's place, speed and mass.

An *island* is a group of bodies that the world solves together and puts to sleep together. Constraints, actions
that act on several bodies and overlaps that pass the collision filter link movable bodies into islands. Fixed bodies share a
separate island.

## How it works


On each running tick, the game's [`physlib_world_step`](../../physics/physlib_world_step.cpp) calls
[`physlib_world_simulate_step`](physlib_world_step_sequence.cpp), which makes two passes over the islands that are awake.
The first, [`physlib_world_detect_collisions`](physlib_world_simulation_step.cpp), finds the contacts:

1. **Islands.** The world merges islands whose bodies became linked. Then each island in turn does steps 2 to 4 in
   [`physlib_island_detect_collisions`](physlib_island_narrow_phase.cpp).
2. **Overlaps.** [`physlib_broad_phase_sweep_island`](physlib_island_broad_phase.cpp) hands the slightly enlarged bounding
   boxes of the bodies to the [sweep](../overlaps/README.md), which reports overlaps that begin or end. New pairs must
   pass the [collision filter](../overlaps/README.md#who-may-touch). A [query volume](../query_volumes/README.md)
   keeps track of overlapping bodies without pushing them.
   
   For two bodies, [`physlib_island_add_pair`](physlib_overlap_pair_merge.cpp) wakes the other island if it is asleep,
   except for the fixed island.
   If that island cannot yet take the pair, it gets the pair on its next sweep. Otherwise, if both bodies can move
   and their islands differ, the world queues a merge. The bodies' response types choose a contact manager to handle
   their contacts. Their shape types choose a collision agent to test the shapes.
3. **Contacts.** The island skips pairs without an agent. Agents test simple shapes in [contacts](../contacts/README.md)
   and shapes with several parts in [compound_contacts](../compound_contacts/README.md). If two bodies overlap too deeply or
   the contact threshold listener rejects a contact, [`physlib_pair_search_contact_time`](physlib_contact_time_search.cpp)
   can try earlier moments of their motion.
4. **Response.** If either body ignores contacts, the manager discards them. Otherwise it reports new contacts to
   listeners. For bodies that push each other apart, the manager [adds the point to a constraint](../constraints/physlib_constraint_contact_insertion.cpp)
   before calling the listeners. If a listener rejects the point, the manager removes it.

After the last island the world carries out waiting merges and removals. The second pass,
[`physlib_world_integrate_islands`](physlib_world_simulation_step.cpp), moves the bodies:

5. **Sleep.** After any pending merges, the world carries out queued requests to put islands to sleep. When automatic sleep
   is enabled, [`physlib_island_can_deactivate`](physlib_island_deactivation_tests.cpp) periodically asks every body
   in each active island whether it has kept still. The island sleeps after six strict tests or one relaxed test in which
   all bodies agree. A failed strict test leaves the count unchanged.
6. **Solver.** [`physlib_island_integrate`](physlib_island_integration.cpp) first runs the island's actions, effects that
   repeat in every step. If the island has constraints, the [solver](../constraints/README.md) then changes the
   velocities of its bodies to fit them.
7. **Integration.** Each body moves and turns by its velocity. An island without constraints skips the solver, and its
   bodies move one by one.
8. **Cleanup.** After integration, if the world uses separate islands,
   [`physlib_world_split_disconnected_islands`](physlib_island_splitting.cpp) checks active islands marked for a split
   and separates disconnected groups. The world carries out queued removals and tells listeners that the step is over.

The game [sets the world's gravity to zero](../../physics/physlib_world_creation.cpp). Before the step,
[`physlib_component_step_velocities`](../../physics/physlib_components.cpp) applies gravity to awake dynamic bodies
unless the object ignores gravity.

## Where to start

- [physlib_world_simulation_step.cpp](physlib_world_simulation_step.cpp) shows both passes.
- [physlib_overlap_pair_merge.cpp](physlib_overlap_pair_merge.cpp) shows what happens when two boxes begin to overlap.
- [physlib_body_motion_selection.cpp](physlib_body_motion_selection.cpp) shows how a body is built and how it switches
  between dynamic, keyframed and fixed motion. A keyframed body follows given velocities.
- [physlib_island_connectivity.cpp](physlib_island_connectivity.cpp) shows which links hold an island together.
- [The game's side of the physics](../../physics/README.md) gives objects their bodies and reads the results back. See
  also the notes on [joints](../../../docs/notes/joints.md) and [impacts](../../../docs/notes/impacts.md).
- [The library's own tools](../base/README.md) explain the memory, arrays and vectors used here.

## The files

### The world and one simulation step

| File | What it holds |
| --- | --- |
| [physlib_world_construction.cpp](physlib_world_construction.cpp) | Builds the collision system, solver settings, fixed island and anchor body |
| [physlib_world_step_sequence.cpp](physlib_world_step_sequence.cpp) | Runs collision detection before advancing bodies over the same interval |
| [physlib_world_simulation_step.cpp](physlib_world_simulation_step.cpp) | Steps active islands, processes deferred changes and calls listeners after each pass |
| [physlib_step_timing.h](../../../include/physics_library/dynamics/physlib_step_timing.h) | Length of a step and of one solver iteration, with their reciprocals |
| [physlib_island_step.h](../../../include/physics_library/dynamics/physlib_island_step.h) | Three views of an island: finding contacts, testing for sleep and advancing its bodies |
| [physlib_island_integration.cpp](physlib_island_integration.cpp) | Runs actions and advances bodies directly or through the constraint solver |
| [physlib_island_step_events.cpp](physlib_island_step_events.cpp) [.h](../../../include/physics_library/dynamics/physlib_island_step_events.h) | Reports each island's collision and integration passes to listeners |
| [physlib_world_post_collision.cpp](physlib_world_post_collision.cpp) [.h](../../../include/physics_library/dynamics/physlib_world_post_collision.h) | Reports step timing after collision detection, island merges and removals |
| [physlib_world_post_simulation.cpp](physlib_world_post_simulation.cpp) [.h](../../../include/physics_library/dynamics/physlib_world_post_simulation.h) | Calls simulation listeners in reverse order, then the optional final listener |
| [physlib_world_body_access.cpp](physlib_world_body_access.cpp) [.h](../../../include/physics_library/dynamics/physlib_world_body_access.h) | Retrieves the fixed body, saved motion and pair filter and releases entity storage |
| [physlib_world_destruction.cpp](physlib_world_destruction.cpp) | Removes volumes and bodies, notifies listeners and releases the collision system |
| [physlib_world_memory_release.cpp](physlib_world_memory_release.cpp) | Returns world storage to the allocator if construction fails |

### World settings and contents

| File | What it holds |
| --- | --- |
| [physlib_world_defaults.cpp](physlib_world_defaults.cpp) | Sets default gravity, bounds, collision tolerances, solver settings and sleep intervals |
| [physlib_world_settings.h](../../../include/physics_library/dynamics/physlib_world_settings.h) | What a new world is built from: gravity, bounds, solver scales, contact and sleep limits |
| [physlib_world_factory.cpp](physlib_world_factory.cpp) [.h](../../../include/physics_library/dynamics/physlib_world_factory.h) | Builds a world from its settings for the library's table of types |
| [physlib_world_class_descriptor.cpp](physlib_world_class_descriptor.cpp) | Defines the world type and its creation, settings and reference callbacks |
| [physlib_world_description_callbacks.cpp](physlib_world_description_callbacks.cpp) [.h](../../../include/physics_library/dynamics/physlib_world_description_callbacks.h) | Forwards the world type's read and write callbacks to the settings methods |
| [physlib_world_settings_export.cpp](physlib_world_settings_export.cpp) | Copies gravity, bounds, collision settings, solver settings and sleep intervals into a description |
| [physlib_world_settings_import.cpp](physlib_world_settings_import.cpp) | Changes gravity, solver parameters and sleep intervals in a running world |
| [physlib_world_and_body_callbacks.cpp](physlib_world_and_body_callbacks.cpp) [.h](../../../include/physics_library/dynamics/physlib_world_and_body_callbacks.h) | Initializes world settings and copies settings between bodies and descriptions |
| [physlib_world_reference_collection.cpp](physlib_world_reference_collection.cpp) [.h](../../../include/physics_library/dynamics/physlib_world_reference_collection.h) | Lists what a world refers to, except the anchor, contacts and links of the fixed island |
| [physlib_world_object_dispatch.cpp](physlib_world_object_dispatch.cpp) [.h](../../../include/physics_library/dynamics/physlib_world_object_dispatch.h) | Adds objects to the world or installs a collision filter according to type |
| [physlib_world_set_collision_filter.cpp](physlib_world_set_collision_filter.cpp) | Sets the collision filter shared by queries and simulation |
| [physlib_world_refresh_pairs.cpp](physlib_world_refresh_pairs.cpp) [.h](../../../include/physics_library/dynamics/physlib_world_refresh_pairs.h) | Rebuilds body pairs and rechecks volume overlaps after a filter change |
| [physlib_world_pair_filter_replacement.cpp](physlib_world_pair_filter_replacement.cpp) | Replaces the filter that selects pairs for contact time searches |
| [physlib_world_option.h](../../../include/physics_library/dynamics/physlib_world_option.h) | One-byte yes or no passed when the world installs a collision filter or contact threshold |
| [physlib_world_view.h](../../../include/physics_library/dynamics/physlib_world_view.h) | The part of the world's class that installs its filters and listeners |

### Bodies entering and leaving the world

| File | What it holds |
| --- | --- |
| [physlib_world_entity_insertion.cpp](physlib_world_entity_insertion.cpp) | Assigns IDs and islands, checks shaped bodies for overlaps and notifies listeners |
| [physlib_entity_island_assignment.cpp](physlib_entity_island_assignment.cpp) | Places incoming bodies in the fixed island or individual or shared active islands |
| [physlib_world_constraint_insertion.cpp](physlib_world_constraint_insertion.cpp) | Assigns a constraint to an island and queues merges between connected movable bodies |
| [physlib_world_island_membership.cpp](physlib_world_island_membership.cpp) | Detaches entities, deletes empty islands and connects islands through actions |
| [physlib_world_entity_removal.cpp](physlib_world_entity_removal.cpp) | Ends overlaps and removes an entity, deferring removal while the world is locked |
| [physlib_entity_transfer_constraints.cpp](physlib_entity_transfer_constraints.cpp) | Moves eligible constraints and actions to the fixed island when a body becomes fixed |
| [physlib_entity_extract_constraints.cpp](physlib_entity_extract_constraints.cpp) | Saves a body's constraints before it leaves the fixed island |
| [physlib_constraint_stack_storage.cpp](physlib_constraint_stack_storage.cpp) [.h](../../../include/physics_library/dynamics/physlib_constraint_stack_storage.h) | Holds constraint pointers temporarily while a fixed body becomes movable |
| [physlib_entity_constraint_insertion.cpp](physlib_entity_constraint_insertion.cpp) | Restores constraints and actions and queues island merges when a body becomes movable |
| [physlib_entity_reinsertion.h](../../../include/physics_library/dynamics/physlib_entity_reinsertion.h) | Calls that take a body out of the world and put it back when its motion changes |

### Islands joining and splitting

| File | What it holds |
| --- | --- |
| [physlib_simulation_island_init.cpp](physlib_simulation_island_init.cpp) | Starts an empty, awake island ready to accept collision pairs |
| [physlib_simulation_island.h](../../../include/physics_library/dynamics/physlib_simulation_island.h) | The whole record of an island: members, overlapping pairs, sleep timers and solver memory totals |
| [physlib_island_membership.h](../../../include/physics_library/dynamics/physlib_island_membership.h) | The world's queue of island merges and calls to detach bodies or add actions |
| [physlib_island_member_insertion.cpp](physlib_island_member_insertion.cpp) | Adds bodies, constraints and actions to islands and queues new overlaps |
| [physlib_island_solver_usage.cpp](physlib_island_solver_usage.cpp) | Tracks body and constraint storage totals and the largest individual constraint requirement |
| [physlib_island_merge_requests.cpp](physlib_island_merge_requests.cpp) | Queues two bodies whose islands need to join |
| [physlib_pending_island_merges.cpp](physlib_pending_island_merges.cpp) | Looks up queued bodies' current islands and merges those still separate |
| [physlib_island_merging.cpp](physlib_island_merging.cpp) | Combines two islands' bodies, actions, constraints, collision pairs and solver storage totals |
| [physlib_island_entity_removal.cpp](physlib_island_entity_removal.cpp) | Removes bodies and constraints and marks the island for a split check |
| [physlib_island_action_removal.cpp](physlib_island_action_removal.cpp) | Detaches an action and marks its island for a split check |
| [physlib_island_splitting.cpp](physlib_island_splitting.cpp) | Deletes empty islands and separates disconnected groups of bodies |
| [physlib_island_connectivity.cpp](physlib_island_connectivity.cpp) | Lists movable bodies linked by actions, constraints or overlaps |
| [physlib_island_grouping.cpp](physlib_island_grouping.cpp) | Joins linked bodies under their lowest index and exports each group's members |
| [physlib_island_groups.h](../../../include/physics_library/dynamics/physlib_island_groups.h) | Parent table and group lists with which an island split finds connected bodies |
| [physlib_island_group_cleanup.cpp](physlib_island_group_cleanup.cpp) | Frees temporary lists of body indices after a split |
| [physlib_simulation_island_cleanup.cpp](physlib_simulation_island_cleanup.cpp) | Receives changes to overlapping pairs and frees island storage on destruction |

### Waking and sleeping

| File | What it holds |
| --- | --- |
| [physlib_world_island_transitions.cpp](physlib_world_island_transitions.cpp) [.h](../../../include/physics_library/dynamics/physlib_world_island_transitions.h) | Moves islands between the active and the sleeping list and works off waiting requests |
| [physlib_body_island_activation.cpp](physlib_body_island_activation.cpp) | Wakes a body's island, queues sleep requests and removes constraint listeners |
| [physlib_body_simulation_state.cpp](physlib_body_simulation_state.cpp) | Reports whether a rigid body belongs to an awake island |
| [physlib_island_deactivation_tests.cpp](physlib_island_deactivation_tests.cpp) | Times both sleep tests and counts unanimous strict passes across failures |
| [physlib_island_activation_events.cpp](physlib_island_activation_events.cpp) [.h](../../../include/physics_library/dynamics/physlib_island_activation_events.h) | Notifies world listeners before body listeners when an island wakes or sleeps |
| [physlib_entity_deactivator_selection.cpp](physlib_entity_deactivator_selection.cpp) | Chooses whether a body stays awake or sleeps when its motion subsides |
| [physlib_deactivator_construction.cpp](physlib_deactivator_construction.cpp) [.h](../../../include/physics_library/dynamics/physlib_deactivator_construction.h) | Sets motion limits, body radius and reference poses for sleep tests |
| [physlib_motion_deactivator.h](../../../include/physics_library/dynamics/physlib_motion_deactivator.h) | Sleep limits, reference poses and the two tests that decide when a body may sleep |
| [physlib_deactivator_description.cpp](physlib_deactivator_description.cpp) [.h](../../../include/physics_library/dynamics/physlib_deactivator_description.h) | The constructor of the empty base for descriptions of sleep settings |
| [physlib_deactivator_factory.cpp](physlib_deactivator_factory.cpp) [.h](../../../include/physics_library/dynamics/physlib_deactivator_factory.h) | Creates a body sleep controller from saved motion limits and radius |
| [physlib_shared_deactivator_queries.cpp](physlib_shared_deactivator_queries.cpp) | Returns false for both sleep tests to keep the island awake |
| [physlib_shared_deactivator_lifetime.cpp](physlib_shared_deactivator_lifetime.cpp) [.h](../../../include/physics_library/dynamics/physlib_shared_deactivator_lifetime.h) | Constructs and destroys the shared and individually allocated controllers that prevent sleep |
| [physlib_shared_deactivator_defaults.cpp](physlib_shared_deactivator_defaults.cpp) [.h](../../../include/physics_library/dynamics/physlib_shared_deactivator_defaults.h) | Constructs shared sleep settings in storage supplied by the caller |
| [physlib_shared_deactivator_descriptor.cpp](physlib_shared_deactivator_descriptor.cpp) [.h](../../../include/physics_library/dynamics/physlib_shared_deactivator_descriptor.h) | Stores and returns the shared sleep controller's type descriptor |

### Finding overlapping pairs and contacts

| File | What it holds |
| --- | --- |
| [physlib_island_broad_phase.cpp](physlib_island_broad_phase.cpp) | Sweeps body bounding boxes and dispatches overlaps that begin or end |
| [physlib_overlap_pair_merge.cpp](physlib_overlap_pair_merge.cpp) | Adds pairs in ID order, selects collision agents, wakes islands and queues merges |
| [physlib_overlap_pair.h](../../../include/physics_library/dynamics/physlib_overlap_pair.h) | Pairs of addresses for overlapping bodies and for islands that wait to merge |
| [physlib_pair_cache_removal.cpp](physlib_pair_cache_removal.cpp) | Cancels pending pairs or ends the collision agents of active pairs |
| [physlib_island_narrow_phase.cpp](physlib_island_narrow_phase.cpp) | Tests overlapping shapes for contacts and marks islands whose use of borrowed memory changes |
| [physlib_contact_time_search.cpp](physlib_contact_time_search.cpp) | Tries intermediate body poses to find contacts within the allowed penetration |
| [world_pair_filter.h](../../../include/physics_library/dynamics/world_pair_filter.h) | Filter that selects body pairs for a search for the time of first contact |
| [physlib_contact_stack_storage.cpp](physlib_contact_stack_storage.cpp) [.h](../../../include/physics_library/dynamics/physlib_contact_stack_storage.h) | Supplies temporary contact storage for an island's collision search |
| [physlib_contact_threshold_listener_setup.cpp](physlib_contact_threshold_listener_setup.cpp) | Constructs the world listener that tests new contacts against a separation threshold |
| [physlib_contact_threshold_test.cpp](physlib_contact_threshold_test.cpp) | Rejects new contacts whose signed separation falls below the threshold |
| [physlib_world_listener_cleanup.cpp](physlib_world_listener_cleanup.cpp) | Removes the threshold listener when the world disables the test |
| [physlib_island_pair_recording.cpp](physlib_island_pair_recording.cpp) | Records overlap changes on movable bodies' islands when fixed bodies enter or leave |
| [physlib_island_pair_removal_queue.cpp](physlib_island_pair_removal_queue.cpp) | Queues ended overlaps on affected islands when a fixed body leaves |
| [physlib_island_recorder_destruction.cpp](physlib_island_recorder_destruction.cpp) | Frees extra storage when the recorder lists more than four affected islands |
| [physlib_pair_recorder_destruction.cpp](physlib_pair_recorder_destruction.cpp) | Runs the pair recorder's deleting destructor through its storage base |
| [physlib_pair_motion_filter.cpp](physlib_pair_motion_filter.cpp) | Checks for fixed bodies or keyframed bodies whose motion ignores forces |

### What a contact does

| File | What it holds |
| --- | --- |
| [physlib_contact_factory_registration.cpp](physlib_contact_factory_registration.cpp) | Selects which response pairs ignore contacts, report them or push bodies apart |
| [physlib_contact_factories.cpp](physlib_contact_factories.cpp) [.h](../../../include/physics_library/dynamics/physlib_contact_factories.h) | Associates the factory for contact constraints with its world |
| [physlib_simple_contact_addition.cpp](physlib_simple_contact_addition.cpp) | Reports new contacts and closing speeds to the world and both bodies |
| [physlib_simple_contact_manager.cpp](physlib_simple_contact_manager.cpp) [.h](../../../include/physics_library/dynamics/physlib_simple_contact_manager.h) | Reports removals at once. The shorter body delay sets how many calls to skip between updates |
| [physlib_persistent_contact_refresh.cpp](physlib_persistent_contact_refresh.cpp) | Updates stored contact positions and normals and notifies world and body listeners |
| [physlib_null_contact_factory.cpp](physlib_null_contact_factory.cpp) | Supplies a shared contact manager when either body requests no response |
| [physlib_null_contact_manager.cpp](physlib_null_contact_manager.cpp) | Discards contacts and returns contact ID zero |
| [physlib_null_contact_factory_destruction.cpp](physlib_null_contact_factory_destruction.cpp) | Destroys the shared contact manager before its factory's base |
| [physlib_null_contact_factory_deletion.cpp](physlib_null_contact_factory_deletion.cpp) | Frees the factory and its embedded contact manager together |
| [physlib_contact_reference_destruction.cpp](physlib_contact_reference_destruction.cpp) | Defines empty destructor bodies for the null factory and shared reference base |
| [physlib_contact_manager_release.cpp](physlib_contact_manager_release.cpp) | Returns contact manager storage to the physics allocator |

### World and body callbacks

| File | What it holds |
| --- | --- |
| [physlib_world_listener_registration.cpp](physlib_world_listener_registration.cpp) | Registers world listeners, enables contact tests and coordinates constraint removal |
| [physlib_world_membership_events.cpp](physlib_world_membership_events.cpp) [.h](../../../include/physics_library/dynamics/physlib_world_membership_events.h) | Reports action insertion and the arrival and removal of entities, volumes and constraints |
| [physlib_world_contact_events.cpp](physlib_world_contact_events.cpp) [.h](../../../include/physics_library/dynamics/physlib_world_contact_events.h) | Reports contact creation, removal, processing and world destruction |
| [physlib_entity_contact_events.cpp](physlib_entity_contact_events.cpp) [.h](../../../include/physics_library/dynamics/physlib_entity_contact_events.h) | Sends a shared contact event to each body's listeners |
| [physlib_entity_lifetime_events.cpp](physlib_entity_lifetime_events.cpp) [.h](../../../include/physics_library/dynamics/physlib_entity_lifetime_events.h) | Sets contact defaults and tells listeners, constraints and actions about removal and destruction |
| [physlib_entity_listener_registration.cpp](physlib_entity_listener_registration.cpp) | Registers constraints, activation listeners and contact observers and applies entity settings |
| [physlib_entity_observer_detachment.cpp](physlib_entity_observer_detachment.cpp) | Detaches a contact observer and exports the entity's settings |
| [physlib_body_activation_listener_removal.cpp](physlib_body_activation_listener_removal.cpp) | Clears a rigid body's listener slot for waking and sleeping |
| [physlib_entity_list_compaction.cpp](physlib_entity_list_compaction.cpp) | Closes gaps in listener, constraint and action lists without changing callback order |
| [physlib_world_callback_removal.cpp](physlib_world_callback_removal.cpp) | Unregisters a listener for islands waking or sleeping |
| [physlib_world_contact_listener_removal.cpp](physlib_world_contact_listener_removal.cpp) | Unregisters a listener from world contact events |
| [physlib_world_destruction_listener_removal.cpp](physlib_world_destruction_listener_removal.cpp) | Unregisters a listener from world destruction events |

### Building and controlling a rigid body

| File | What it holds |
| --- | --- |
| [physlib_body_motion_selection.cpp](physlib_body_motion_selection.cpp) | Builds rigid bodies and switches between dynamic, keyframed and fixed motion |
| [physlib_rigid_body_defaults.cpp](physlib_rigid_body_defaults.cpp) | Starts body descriptions at rest with unit mass and identity rotation and inertia |
| [physlib_rigid_body_descriptor.cpp](physlib_rigid_body_descriptor.cpp) [.h](../../../include/physics_library/dynamics/physlib_rigid_body_descriptor.h) | Links the rigid body type to its parent entity type and callbacks |
| [physlib_body_descriptor_factory.cpp](physlib_body_descriptor_factory.cpp) [.h](../../../include/physics_library/dynamics/physlib_body_descriptor_factory.h) | Creates a rigid body from its shape and motion settings |
| [physlib_body_description_export.cpp](physlib_body_description_export.cpp) | Copies pose, properties and motion settings into a body description |
| [physlib_body_and_volume_descriptions.cpp](physlib_body_and_volume_descriptions.cpp) | Applies collision and motion settings while preserving the body's shape and pose |
| [physlib_body_apply_motion.cpp](physlib_body_apply_motion.cpp) | Applies settings by motion type, limiting fixed bodies to friction and bounce |
| [physlib_body_motion_control.cpp](physlib_body_motion_control.cpp) [.h](../../../include/physics_library/dynamics/physlib_body_motion_control.h) | Wakes sleeping bodies before setting velocity or applying an impulse at a point |
| [physlib_body_drive_to_pose.cpp](physlib_body_drive_to_pose.cpp) [.h](../../../include/physics_library/dynamics/physlib_body_drive_to_pose.h) | Aims velocities at a target pose and ignores turns below 0.001 radians |
| [physlib_body_mass.cpp](physlib_body_mass.cpp) [.h](../../../include/physics_library/dynamics/physlib_body_mass.h) | Recovers mass from inverse mass and returns zero for zero inverse mass |
| [physlib_mass_and_inertia.cpp](physlib_mass_and_inertia.cpp) [.h](../../../include/physics_library/dynamics/physlib_mass_and_inertia.h) | Combines the volume, mass, center of mass and inertia of body parts |
| [physlib_body_description_and_destruction.cpp](physlib_body_description_and_destruction.cpp) [.h](../../../include/physics_library/dynamics/physlib_body_description_and_destruction.h) | Initializes descriptions and destroys rigid bodies with their current and saved motions |
| [physlib_body_properties_cleanup.cpp](physlib_body_properties_cleanup.cpp) | Frees property lists owned by body and query volume descriptions |

### Motion shared by bodies

| File | What it holds |
| --- | --- |
| [physlib_motion_initialization.cpp](physlib_motion_initialization.cpp) | Starts a motion at rest with both sweep endpoints at the supplied position |
| [physlib_motion_kinds.h](../../../include/physics_library/dynamics/physlib_motion_kinds.h) | The seven kinds of motion that a body's description can request |
| [physlib_motion_accessors.cpp](physlib_motion_accessors.cpp) [.h](../../../include/physics_library/dynamics/physlib_motion_accessors.h) | Updates mass, pose and velocities and advances keyframed bodies |
| [physlib_motion_state_copy.cpp](physlib_motion_state_copy.cpp) | Copies motion and updates orientation and center of mass from a transform |
| [physlib_motion_bounding_sphere.cpp](physlib_motion_bounding_sphere.cpp) | Computes a sweep radius around the center of mass and initializes sphere motion |
| [physlib_motion_point_velocity.cpp](physlib_motion_point_velocity.cpp) | Adds the velocity from rotation to the center's velocity at a given point |
| [physlib_motion_linear_impulse.cpp](physlib_motion_linear_impulse.cpp) | Changes linear velocity by the impulse multiplied by inverse mass |
| [physlib_motion_memory_release.cpp](physlib_motion_memory_release.cpp) | Returns a discarded motion's storage to the physics allocator |

### Motion with different inertia along each axis

| File | What it holds |
| --- | --- |
| [physlib_diagonal_motion_init.cpp](physlib_diagonal_motion_init.cpp) | Starts motion at the supplied pose with no accumulated force or torque |
| [physlib_diagonal_motion_inertia.cpp](physlib_diagonal_motion_inertia.cpp) | Sets mass and inertia, expresses inertia in world axes and accumulates force and torque |
| [physlib_diagonal_motion_mass.cpp](physlib_diagonal_motion_mass.cpp) | Stores inverse mass with the center of mass and the inverse moments of inertia |
| [physlib_diagonal_inertia_matrix.cpp](physlib_diagonal_inertia_matrix.cpp) | Returns the local inertia matrix and the solver's motion record size |
| [physlib_diagonal_inverse_inertia.cpp](physlib_diagonal_inverse_inertia.cpp) | Returns the inverse inertia matrix in body coordinates |
| [physlib_diagonal_motion_impulses.cpp](physlib_diagonal_motion_impulses.cpp) | Applies impulses, forces, gravity and damping and prepares velocities for the solver |
| [physlib_diagonal_pose_integration.cpp](physlib_diagonal_pose_integration.cpp) | Saves sweep velocities and advances the body's position and rotation |
| [physlib_diagonal_motion_sweep.cpp](physlib_diagonal_motion_sweep.cpp) | Places a body at any fraction of its last step from the velocities it had in that step |
| [physlib_diagonal_motion_dispatch.cpp](physlib_diagonal_motion_dispatch.cpp) | Selects how to apply solver results and sets diagonal inertia |
| [physlib_diagonal_motion.cpp](physlib_diagonal_motion.cpp) [.h](../../../include/physics_library/dynamics/physlib_diagonal_motion.h) | Advances at mean velocities and keeps final velocities for the next step |
| [physlib_mean_velocity_integration.cpp](physlib_mean_velocity_integration.cpp) | Advances the body at the solver's mean velocities and keeps those velocities |
| [physlib_mean_velocity_motion_kind.cpp](physlib_mean_velocity_motion_kind.cpp) | Identifies the motion type that retains the solver's mean velocities |

### Motion with equal inertia about every axis

| File | What it holds |
| --- | --- |
| [physlib_quaternion_sphere_motion.cpp](physlib_quaternion_sphere_motion.cpp) | Starts the sphere motion that keeps the solver's mean velocities |
| [physlib_sphere_inertia_fit.cpp](physlib_sphere_inertia_fit.cpp) | Uses the largest diagonal inertia for all three axes |
| [physlib_sphere_inverse_inertia_fit.cpp](physlib_sphere_inverse_inertia_fit.cpp) | Uses the smallest diagonal inverse inertia for all three axes |
| [physlib_sphere_inertia_matrix.cpp](physlib_sphere_inertia_matrix.cpp) | Returns a sphere's inertia matrix in local or world coordinates |
| [physlib_sphere_world_inverse_inertia.cpp](physlib_sphere_world_inverse_inertia.cpp) | Returns the same inverse inertia matrix in local and world coordinates |
| [physlib_sphere_point_impulse.cpp](physlib_sphere_point_impulse.cpp) | Changes velocity and spin from an impulse at a point |
| [physlib_sphere_angular_impulse.cpp](physlib_sphere_angular_impulse.cpp) | Changes spin under angular impulses and accumulates applied forces |
| [physlib_sphere_force_integration.cpp](physlib_sphere_force_integration.cpp) | Updates velocities from forces, torque, gravity and damping |
| [physlib_sphere_motion_integration.cpp](physlib_sphere_motion_integration.cpp) | Advances position and rotation and saves velocities for interpolation |
| [physlib_sphere_solver_output.cpp](physlib_sphere_solver_output.cpp) | Applies forces, torque, gravity and damping before writing velocities for the solver |
| [physlib_sphere_solver_results.cpp](physlib_sphere_solver_results.cpp) | Replays saved motion and distinguishes spheres that retain mean or final velocities |
| [physlib_sphere_motion_delete.cpp](physlib_sphere_motion_delete.cpp) | Destroys sphere motion and frees its storage when requested |

### Keyframed and fixed motion

| File | What it holds |
| --- | --- |
| [physlib_keyframed_motion.cpp](physlib_keyframed_motion.cpp) | Starts keyframed motion with zero inverse mass, zero inverse inertia and no saved motion |
| [physlib_fixed_motion_init.cpp](physlib_fixed_motion_init.cpp) | Sets up a stationary body and skips its solver result without moving it |
| [physlib_fixed_motion_solver_state.cpp](physlib_fixed_motion_solver_state.cpp) | Supplies stationary solver records and copies sweeps into keyframed motion |
| [physlib_fixed_motion_snapshot.cpp](physlib_fixed_motion_snapshot.cpp) | Copies a stationary body's pose and sweep with zero velocities |
| [physlib_fixed_motion_destructor.cpp](physlib_fixed_motion_destructor.cpp) | Runs the base motion cleanup for a stationary body |
| [physlib_fixed_motion_delete.cpp](physlib_fixed_motion_delete.cpp) | Destroys fixed motion and returns its storage to the allocator |

### Entities, shapes and properties

| File | What it holds |
| --- | --- |
| [physlib_world_object_construction.cpp](physlib_world_object_construction.cpp) | Initializes a world object and takes a reference to its collision shape |
| [physlib_world_object_defaults.cpp](physlib_world_object_defaults.cpp) | Sets initial shape, filter, broad phase type and properties for object descriptions |
| [physlib_world_object_properties.cpp](physlib_world_object_properties.cpp) | Exports shape and collision settings, applies filters and properties, preserves existing keys on insertion |
| [physlib_entity_lifetime.cpp](physlib_entity_lifetime.cpp) | Initializes entities, registers names, notifies destruction listeners and releases references |
| [physlib_entity_property_removal.cpp](physlib_entity_property_removal.cpp) | Removes the first matching property and returns its previous value |
| [physlib_object_property_array_release.cpp](physlib_object_property_array_release.cpp) | Frees property arrays owned by world objects |
| [physlib_object_description_cleanup.cpp](physlib_object_description_cleanup.cpp) [.h](../../../include/physics_library/dynamics/physlib_object_description_cleanup.h) | Releases description properties and cleans up transformed query volumes |
| [physlib_world_object_destruction.cpp](physlib_world_object_destruction.cpp) | Releases shape references and properties when world objects are destroyed |
| [physlib_shape_owner_deletion.cpp](physlib_shape_owner_deletion.cpp) | Releases a shape owner's collision shape, properties and storage |
| [physlib_entity_deletion.cpp](physlib_entity_deletion.cpp) | Returns a destroyed entity's storage to the physics allocator |

### Records and declarations

| File | What it holds |
| --- | --- |
| [physlib_world_object.h](../../../include/physics_library/dynamics/physlib_world_object.h) | Common base, properties and broad phase records for entities and query volumes |
| [physlib_world_object_descriptions.h](../../../include/physics_library/dynamics/physlib_world_object_descriptions.h) | Collision settings, properties and placement records for entities and query volumes |
| [physlib_shape_owner.h](../../../include/physics_library/dynamics/physlib_shape_owner.h) | World objects with collision shapes, broad phase information and properties |
| [physlib_body_motion_entity.h](../../../include/physics_library/dynamics/physlib_body_motion_entity.h) | Rigid body, its shape, motion, simulation island and activation call |
| [physlib_entity.h](../../../include/physics_library/dynamics/physlib_entity.h) | Entity allocation, construction, destruction and name registry declarations |
| [physlib_entity_registry.h](../../../include/physics_library/dynamics/physlib_entity_registry.h) | Calls for naming entities and identifying their types |
| [physlib_constraint_entities.h](../../../include/physics_library/dynamics/physlib_constraint_entities.h) | A body's lists of listeners, constraints and actions, with one view for each operation |
| [physlib_event_listeners.h](../../../include/physics_library/dynamics/physlib_event_listeners.h) | Contact events and listeners for body and world changes |
| [physlib_motion_base.h](../../../include/physics_library/dynamics/physlib_motion_base.h) | Shared motion records and calls for movement, forces and solver updates |
| [physlib_motion_description.h](../../../include/physics_library/dynamics/physlib_motion_description.h) | Body motion settings and calls to read, apply and change them |
| [physlib_motion_force_view.h](../../../include/physics_library/dynamics/physlib_motion_force_view.h) | Stored velocities, forces and torque with calls for force application and interpolation |
| [physlib_motion_integration.h](../../../include/physics_library/dynamics/physlib_motion_integration.h) | Calculations that advance position and orientation from linear and angular velocities |
| [motion_dispatch.h](../../../include/physics_library/dynamics/motion_dispatch.h) | Step and body records that supply velocities, inertia and axes to the solver |
| [sphere_motion.h](../../../include/physics_library/dynamics/sphere_motion.h) | Motion classes for bodies with equal rotational inertia about every axis |
| [physlib_shared_deactivator.h](../../../include/physics_library/dynamics/physlib_shared_deactivator.h) | Shared controller that rejects both sleep tests |
| [contact_threshold_listener.h](../../../include/physics_library/dynamics/contact_threshold_listener.h) | World listener that rejects new contacts below a minimum separation |
| [physlib_null_contacts.h](../../../include/physics_library/dynamics/physlib_null_contacts.h) | Factory and shared contact manager for bodies that ignore collision response |
| [physlib_pair_recorder.h](../../../include/physics_library/dynamics/physlib_pair_recorder.h) | Finds the other body and lists each affected island once |
| [pair_island_recorder.h](../../../include/physics_library/dynamics/pair_island_recorder.h) | Pair listener with room for four island pointers before allocating extra storage |
