# The game's side of the physics

The [physics library](../physics_library/README.md), made by a third party, moves rigid bodies, solid things that keep their
shape. This folder is the game's part. It gives objects their bodies, turns the level into one fixed body, reacts when
things collide and tests what a line or a point meets in the level. A *component* links a game object to its bodies and
joints. A *phantom* is a region of a model that reports or pushes what enters it. A *BSP* is a tree of planes that divides
space, one for each section of the level and for parts of models. A *cluster* is one of the areas into which the level is
divided. A *tick* is one step of the game's clock.

## How it works

1. **The level becomes a body.** When a section of the level starts,
   [`physlib_start_structure_simulation`](physlib_bsp_lifecycle.cpp) starts the library, makes one body that never moves for
   the whole section ([`physlib_bsp_create_fixed_body`](physlib_bsp_rigid_body.cpp)) and creates the world
   ([`physlib_world_create`](physlib_world_creation.cpp)). The level's search tree returns *shape keys*, numbers that name
   parts of the level. [physlib_bsp_surface_shapes.cpp](physlib_bsp_surface_shapes.cpp) builds the shape of a polygon,
   a placed copy of a mesh or a piece of scenery only when a test asks for that part by key.
2. **Objects get bodies.** [`physlib_object_attach`](physlib_world.cpp) gives bipeds (characters on two legs), vehicles,
   machines, crates and creatures a component. [`physlib_component_build_for_object`](physlib_components.cpp) picks the
   way to build it. Most follow the object's physics model: model parts that hold together become one body
   ([physlib_component_model_bodies.cpp](physlib_component_model_bodies.cpp)), and joints connect the bodies
   ([physlib_component_constraints.cpp](physlib_component_constraints.cpp)). A biped on its feet normally has a single body
   that does not turn. A fallen one can be rebuilt from its model as a ragdoll.
3. **Every tick moves them.** During the objects' own updates,
   [`physlib_component_step_velocities`](physlib_components.cpp) limits the speeds of dynamic bodies even with gravity off.
   It applies gravity to awake dynamic bodies unless the component ignores gravity. The library's own gravity is zero. Then
   [`physlib_world_step`](physlib_world_step.cpp) lets the library take [one step](../physics_library/dynamics/README.md).
   For each body still awake or just gone to sleep, the game requests an update after physics for the object or its
   outermost parent. The component must still be in the world and the object receiving the request must be active.
   [`object_update_after_physics`](../objects/object_memory_and_update.cpp) copies motion from the bodies.
   [`physlib_component_update_node_matrices`](physlib_components.cpp) puts the model parts that follow the
   bodies in place.
4. **Collisions have effects.** Object bodies share one [listener](physlib_collision_listeners.cpp) for waking and sleeping.
   The game also registers it for contacts on dynamic bodies if the component tracks them. It keeps each component's
   list of contacts, links them to impacts, the records behind sounds and effects, and wakes objects.
   [`physlib_component_apply_collision_damage`](physlib_component_collision_damage.cpp) turns hard hits into damage.
5. **Tests against the level.** [`collision_trace_line`](collision_queries.cpp) keeps the nearest hit among the candidates it tests along a line segment.
   With `k_collision_any_hit_flag` it can stop at any hit. It walks the section's BSP first and then tests fog, placed
   meshes and objects in the clusters of the recorded leaves, as the flags request.
   If the trace visits more than 256 open leaves, it keeps only the first 255 and the last.
   [`collision_point_is_inside_solid`](collision_queries.cpp) tells whether a point lies in solid space. To find room
   for an upright capsule, the game [grows nearby surfaces and objects](collision_shape_construction.cpp) by the
   capsule's size. It then [tests the center of the capsule's lower end](collision_shape_tests.cpp).
6. **There are limits.** If the world already has 850 or more bodies when the game adds another,
   [`physlib_enforce_entity_limit`](physlib_world.cpp) tries to bring the count down to 846. It searches fixed and
   sleeping bodies before active ones. In each search it tries debris first, then crates, then bipeds and vehicles
   without a player. The port can add the new body even if the search fails. The game also removes objects when the
   library runs short of memory ([physlib_memory_pools.cpp](physlib_memory_pools.cpp)).

## Where to start

- [physlib_world_step.cpp](physlib_world_step.cpp) shows what the game does around one step of the library.
- [collision_queries.cpp](collision_queries.cpp) follows a line from the level to single objects.
- [physlib_world_creation.cpp](physlib_world_creation.cpp) lists which kinds of bodies pass through each other.
- [physlib_contact_properties.cpp](physlib_contact_properties.cpp) looks up friction and bounce for each surface.
  [physlib_material_pair.cpp](physlib_material_pair.cpp) combines the two values for each property.
- [Characters](../characters/README.md) walk by their own rules, and [vehicles](../vehicles/README.md) work out their own
  forces.
- The notes follow [joints](../../docs/notes/joints.md), [impacts](../../docs/notes/impacts.md),
  [the object tick](../../docs/notes/object_tick.md) and [poses from bodies](../../docs/notes/poses_from_bodies.md).

## The files

### The physics world and the object tick

| File | What it holds |
| --- | --- |
| [physlib_bsp_lifecycle.cpp](physlib_bsp_lifecycle.cpp) [.h](../../include/physics/physlib_bsp_lifecycle.h) | Starts and stops the level's physics world, listeners, memory pools and bodies |
| [physlib_world.cpp](physlib_world.cpp) [.h](../../include/physics/physlib_world.h) | Attaches components, applies impulses, tests clearance and chooses objects to evict |
| [physlib_world_creation.cpp](physlib_world_creation.cpp) [.h](../../include/physics/physlib_world_creation.h) | Sets world bounds, zero gravity, solver settings, collision groups and listeners |
| [physlib_world_step.cpp](physlib_world_step.cpp) [.h](../../include/physics/physlib_world_step.h) | Advances physics and requests late updates for active and newly sleeping bodies |
| [physlib_components.cpp](physlib_components.cpp) [.h](../../include/physics/physlib_components.h) | Builds and moves rigid bodies, tracks contacts and updates model poses |
| [physlib_component_insertion.cpp](physlib_component_insertion.cpp) [.h](../../include/physics/physlib_component_insertion.h) | Inserts volumes, bodies and joints, registers listeners and sets each body's sleep limits |
| [physlib_entity_insertion.cpp](physlib_entity_insertion.cpp) [.h](../../include/physics/physlib_entity_insertion.h) | Calls for eviction at 850 bodies, inserts one body and can request sleep |
| [physlib_component_removal.cpp](physlib_component_removal.cpp) [.h](../../include/physics/physlib_component_removal.h) | Removes bodies, joints and volumes, clears tracked contacts and wakes objects inside phantoms |
| [physlib_object_transform.cpp](physlib_object_transform.cpp) [.h](../../include/physics/physlib_object_transform.h) | Checks whether placement changes, rotation locks or forced updates permit moving the bodies |
| [physlib_component_reposition.cpp](physlib_component_reposition.cpp) [.h](../../include/physics/physlib_component_reposition.h) | Applies the object's change of pose to bodies or rebuilds world-anchored components |
| [physlib_body_deactivation.cpp](physlib_body_deactivation.cpp) | Tests motion, support, vehicle controls and ragdoll state before a body sleeps |
| [physlib_object_deactivation.cpp](physlib_object_deactivation.cpp) [.h](../../include/physics/physlib_object_deactivation.h) | Ends active ragdolls and rebuilds bodies when game objects become inactive |
| [physlib_object_teardown.cpp](physlib_object_teardown.cpp) [.h](../../include/physics/physlib_object_teardown.h) | Detaches components from game objects and advances the world one final step |

### Rigid bodies, ragdolls and joints

| File | What it holds |
| --- | --- |
| [physlib_component_model_bodies.cpp](physlib_component_model_bodies.cpp) [.h](../../include/physics/physlib_component_model_bodies.h) | Chooses motion modes, visits linked groups and selects the main body before joint construction |
| [physlib_component_biped_bodies.cpp](physlib_component_biped_bodies.cpp) [.h](../../include/physics/physlib_component_biped_bodies.h) | Chooses between a ragdoll and a single collision body for a biped |
| [physlib_component_body_creation.cpp](physlib_component_body_creation.cpp) [.h](../../include/physics/physlib_component_body_creation.h) | Creates one body per model group or a rotation-locked character body |
| [object_model_transforms.cpp](object_model_transforms.cpp) [.h](../../include/physics/object_model_transforms.h) | Gives the physics model the object's pose and the version that each region (part) shows |
| [physics_model_body_groups.cpp](physics_model_body_groups.cpp) [.h](../../include/physics/physics_model_body_groups.h) | Groups model bodies by node (a moving part) and finds the body that drives it |
| [physics_model_body_assembly.cpp](physics_model_body_assembly.cpp) [.h](../../include/physics/physics_model_body_assembly.h) | Combines bodies still linked after damage and calculates their mass and inertia |
| [physlib_rigid_body_factory.cpp](physlib_rigid_body_factory.cpp) [.h](../../include/physics/physlib_rigid_body_factory.h) | Creates rigid bodies and assigns motion modes and collision groups |
| [physlib_component_main_body.cpp](physlib_component_main_body.cpp) [.h](../../include/physics/physlib_component_main_body.h) | Checks that the main body index belongs to the component |
| [physlib_component_node_body.cpp](physlib_component_node_body.cpp) [.h](../../include/physics/physlib_component_node_body.h) | Searches model body indices for a simulated body to receive a node hit |
| [physics_model_blocks.cpp](physics_model_blocks.cpp) [.h](../../include/physics/physics_model_blocks.h) | Finds collision shapes and walks the six kinds of model joints |
| [physlib_component_constraints.cpp](physlib_component_constraints.cpp) [.h](../../include/physics/physlib_component_constraints.h) | Builds intact joints between bodies or between a body and the world |
| [physlib_joint_frames.cpp](physlib_joint_frames.cpp) | Sets the pivots and movement axes for hinges, ragdoll joints and sliders |
| [physlib_component_constraint_body_indices.cpp](physlib_component_constraint_body_indices.cpp) [.h](../../include/physics/physlib_component_constraint_body_indices.h) | Finds the bodies connected by a joint and identifies anchors to the world |
| [physlib_transform.cpp](physlib_transform.cpp) [.h](../../include/physics/physlib_transform.h) | Copies a game matrix's orientation and position into the physics library without scaling |
| [physlib_body_states.h](../../include/physics/physlib_body_states.h) | Poses and velocities of an object's bodies, saved while damage breaks or rebuilds them |

### The fixed level body

| File | What it holds |
| --- | --- |
| [physlib_structure_collision.cpp](physlib_structure_collision.cpp) | Starts fixed body construction and builds the optional tree for breakable surfaces |
| [physlib_bsp_rigid_body.cpp](physlib_bsp_rigid_body.cpp) [.h](../../include/physics/physlib_bsp_rigid_body.h) | Wraps the level shape and creates a fixed body with no object component |
| [physlib_bsp_shape_owner.cpp](physlib_bsp_shape_owner.cpp) [.h](../../include/physics/physlib_bsp_shape_owner.h) | Binds the level's stored search tree to its live surface collection |
| [physlib_bsp_surface_keys.cpp](physlib_bsp_surface_keys.cpp) [.h](../../include/physics/physlib_bsp_surface_keys.h) | Lists the active parts of the level's shape, and walks an object's collision trees |
| [physlib_bsp_surface_shapes.cpp](physlib_bsp_surface_shapes.cpp) [.h](../../include/physics/physlib_bsp_surface_shapes.h) | Builds collision polygons, finds nearby surfaces and identifies their materials |
| [physlib_bsp_contact_listener.cpp](physlib_bsp_contact_listener.cpp) | Requests a velocity adjustment when an eligible body touches a moving level surface |
| [structure_surface_velocity.cpp](structure_surface_velocity.cpp) [.h](../../include/physics/structure_surface_velocity.h) | Derives conveyor speed and direction from the movement of the surface texture |
| [physlib_scenery_map_setup.cpp](physlib_scenery_map_setup.cpp) [.h](../../include/physics/physlib_scenery_map_setup.h) | Reserves game state memory and indexes live scenery in the active level section |
| [physlib_scenery_map.cpp](physlib_scenery_map.cpp) [.h](../../include/physics/physlib_scenery_map.h) | Clears the scenery lookup table when a map starts |
| [physlib_bsp_references.cpp](physlib_bsp_references.cpp) [.h](../../include/physics/physlib_bsp_references.h) | Releases the level's fixed body and optional breakable surface tree |

### Collision shapes in map data

| File | What it holds |
| --- | --- |
| [map_physics_shapes.cpp](map_physics_shapes.cpp) [.h](../../include/physics/map_physics_shapes.h) | Makes the collision shapes usable in the map's records for models, bipeds, vehicles and creatures |
| [physics_model_shapes.cpp](physics_model_shapes.cpp) [.h](../../include/physics/physics_model_shapes.h) | Builds model shapes, looks up materials and reports phantom entry and exit |
| [collision_model_shapes.cpp](collision_model_shapes.cpp) [.h](../../include/physics/collision_model_shapes.h) | Builds a shape for each collision tree of a model |
| [level_collision_shape.cpp](level_collision_shape.cpp) [.h](../../include/physics/level_collision_shape.h) | Constructs a surface collection, search tree and wrapper for each nonempty collision BSP |
| [physics_part_tables.cpp](physics_part_tables.cpp) [.h](../../include/physics/physics_part_tables.h) | Prepares biped and creature collision shapes and tests their bounds and ray hits |
| [physlib_tree_shape_type.cpp](physlib_tree_shape_type.cpp) | Describes model tree shapes and forwards ray tests for model and level trees |
| [physlib_model_child_count.cpp](physlib_model_child_count.cpp) | Reports how many child shapes a physics model shape list contains |
| [physlib_shape_extents.cpp](physlib_shape_extents.cpp) [.h](../../include/physics/physlib_shape_extents.h) | Estimates radius and width limits across nested collision shapes |
| [physlib_convex_shape_test.cpp](physlib_convex_shape_test.cpp) [.h](../../include/physics/physlib_convex_shape_test.h) | Identifies convex shapes for sweeps and contact material lookup |

### Lines and points against the level and objects

| File | What it holds |
| --- | --- |
| [collision_queries.cpp](collision_queries.cpp) [.h](../../include/physics/collision_queries.h) | Tests lines and points against solids and fog, gathers solid shapes near spheres |
| [collision_bsp_queries.cpp](collision_bsp_queries.cpp) [.h](../../include/physics/collision_bsp_queries.h) | Finds surface outlines, first segment hits and bounded lists of sphere contacts |
| [collision_bsp2d.cpp](collision_bsp2d.cpp) [.h](../../include/physics/collision_bsp2d.h) | Finds a candidate surface for a point projected onto a collision plane |
| [collision_cluster_trace.cpp](collision_cluster_trace.cpp) [.h](../../include/physics/collision_cluster_trace.h) | Searches a cluster's instance tree and tests each candidate's geometry once per trace |
| [collision_instance_markers.cpp](collision_instance_markers.cpp) [.h](../../include/physics/collision_instance_markers.h) | Hands each placed mesh that a line may cross to a callback |
| [collision_model_segment_trace.cpp](collision_model_segment_trace.cpp) [.h](../../include/physics/collision_model_segment_trace.h) | Finds the nearest surface a line strikes in an object's current pose |
| [collision_object_containment.cpp](collision_object_containment.cpp) [.h](../../include/physics/collision_object_containment.h) | Tests whether a point lies inside an object in its current pose |

### Room for a capsule

| File | What it holds |
| --- | --- |
| [collision_bsp_shapes.cpp](collision_bsp_shapes.cpp) [.h](../../include/physics/collision_bsp_shapes.h) | Transforms nearby BSP features and collects obstacles for an upright capsule |
| [collision_shape_construction.cpp](collision_shape_construction.cpp) [.h](../../include/physics/collision_shape_construction.h) | Builds prisms, cylinders and spheres that stand for geometry grown by a capsule |
| [collision_shape_tests.cpp](collision_shape_tests.cpp) [.h](../../include/physics/collision_shape_tests.h) | Finds how deep a point lies in grown shapes and where a line hits them |

### Tests with the physics library

| File | What it holds |
| --- | --- |
| [physlib_component_closest_point.cpp](physlib_component_closest_point.cpp) [.h](../../include/physics/physlib_component_closest_point.h) | Finds the nearest point and surface normal on an object's nonfixed bodies |
| [physlib_contact_queries.cpp](physlib_contact_queries.cpp) [.h](../../include/physics/physlib_contact_queries.h) | Finds ground beneath vehicle suspension and closest points between physics components |
| [physlib_component_query_volumes.cpp](physlib_component_query_volumes.cpp) [.h](../../include/physics/physlib_component_query_volumes.h) | Builds vehicle bodies and optional query volumes, tests vertical offsets for clearance |

### Contacts, impacts and damage

| File | What it holds |
| --- | --- |
| [physlib_collision_dispatch.cpp](physlib_collision_dispatch.cpp) [.h](../../include/physics/physlib_collision_dispatch.h) | Registers collision routines for shape pairs and their alternative shape types |
| [physlib_collision_listeners.cpp](physlib_collision_listeners.cpp) [.h](../../include/physics/physlib_collision_listeners.h) | Updates game objects as contacts change and bodies wake or sleep |
| [physlib_component_listener.h](../../include/physics/physlib_component_listener.h) | The shared listener for waking, sleeping, contact time searches and optional contact reports |
| [physlib_contact_creation.cpp](physlib_contact_creation.cpp) [.h](../../include/physics/physlib_contact_creation.h) | Records contacts and links them to impacts for sounds and effects |
| [physlib_contact_properties.cpp](physlib_contact_properties.cpp) [.h](../../include/physics/physlib_contact_properties.h) | Finds the friction and bounce of a surface, and the speed of a point on a body |
| [physlib_material_pair.cpp](physlib_material_pair.cpp) [.h](../../include/physics/physlib_material_pair.h) | Combines two materials. A fast vehicle meets a biped without friction |
| [physlib_contact_mass_scaling.cpp](physlib_contact_mass_scaling.cpp) [.h](../../include/physics/physlib_contact_mass_scaling.h) | For extreme mass ratios, can reduce the inverse mass and inverse inertia of the first body only |
| [physlib_contact_impact.cpp](physlib_contact_impact.cpp) [.h](../../include/physics/physlib_contact_impact.h) | Records hard impacts using speed, contact angle and biped movement state |
| [physlib_component_impacts.cpp](physlib_component_impacts.cpp) [.h](../../include/physics/physlib_component_impacts.h) | Matches contacts to impacts and uses camera distance to choose which impacts to evict |
| [physlib_component_impact_list.cpp](physlib_component_impact_list.cpp) [.h](../../include/physics/physlib_component_impact_list.h) | Stores impact indices and drops references for individual vehicle friction points |
| [physlib_component_collision_damage.cpp](physlib_component_collision_damage.cpp) [.h](../../include/physics/physlib_component_collision_damage.h) | Uses contact impulses and recent impact speeds to damage objects and breakable surfaces |
| [physlib_phantom_forces.cpp](physlib_phantom_forces.cpp) [.h](../../include/physics/physlib_phantom_forces.h) | Accelerates and turns overlapping bodies according to the model's phantom rules |

### Fast bodies and shapes swept along their path

| File | What it holds |
| --- | --- |
| [physlib_component_shape_sweeps.cpp](physlib_component_shape_sweeps.cpp) [.h](../../include/physics/physlib_component_shape_sweeps.h) | Rebuilds shape trees with swept children and derives speed thresholds from shape width |
| [physlib_swept_shape_creation.cpp](physlib_swept_shape_creation.cpp) [.h](../../include/physics/physlib_swept_shape_creation.h) | Wraps one shape and sets speed reduction to one quarter of its threshold |
| [physlib_contact_speed_limiter.cpp](physlib_contact_speed_limiter.cpp) [.h](../../include/physics/physlib_contact_speed_limiter.h) | Slows swept bodies after qualifying impacts and removes bounce from the contact |
| [physlib_contact_listener_free.cpp](physlib_contact_listener_free.cpp) [.h](../../include/physics/physlib_contact_listener_free.h) | Returns the contact speed limiter's memory to the physics allocator |

### Gravity, air and water

| File | What it holds |
| --- | --- |
| [physics_globals.cpp](physics_globals.cpp) [.h](../../include/physics/physics_globals.h) | Sets gravity, air and water properties and ground adhesion timing for each map |
| [physics_medium_masses.cpp](physics_medium_masses.cpp) [.h](../../include/physics/physics_medium_masses.h) | Calculates the mass of air and water displaced by a unit sphere |
| [physics_point_motion.cpp](physics_point_motion.cpp) [.h](../../include/physics/physics_point_motion.h) | Moves antenna nodes and contrail points under gravity, wind, buoyancy and collisions |

### World boundaries and cleanup

| File | What it holds |
| --- | --- |
| [physlib_world_boundary_volumes.cpp](physlib_world_boundary_volumes.cpp) | Places six detection volumes around the world to catch bodies leaving its bounds |
| [physlib_boundary_exit.cpp](physlib_boundary_exit.cpp) | Deletes objects that leave the world, except a client's copies |
| [physlib_overlap_listener_destruction.cpp](physlib_overlap_listener_destruction.cpp) | Includes the boundary listener definition and identifies its compiler-generated destructor entries |
| [physlib_game_filter_destruction.cpp](physlib_game_filter_destruction.cpp) | Destroys the game's level collision filter and optionally frees its memory |

### Physics memory and limits

| File | What it holds |
| --- | --- |
| [physlib_memory_pools.cpp](physlib_memory_pools.cpp) [.h](../../include/physics/physlib_memory_pools.h) | Sets up the memory pools and removes objects or restarts physics when memory runs short |
| [game_physlib_memory.cpp](game_physlib_memory.cpp) [.h](../../include/physics/game_physlib_memory.h) | Supplies the physics library's memory from game pools, AI scratch space and the texture cache |
| [physlib_fixed_memory.cpp](physlib_fixed_memory.cpp) [.h](../../include/physics/physlib_fixed_memory.h) | Allocates and frees blocks in fixed physics pools and reports memory usage |
| [physlib_cache_residency.cpp](physlib_cache_residency.cpp) | Tells whether an address lies in the data of the loaded map |
| [physlib_overflow_usage.cpp](physlib_overflow_usage.cpp) [.h](../../include/physics/physlib_overflow_usage.h) | Counts overflow memory in use across the scratch and physical pools |
| [physlib_island_recovery.cpp](physlib_island_recovery.cpp) [.h](../../include/physics/physlib_island_recovery.h) | Deletes objects or freezes a client's copies when physics memory runs over |
| [physlib_making_room.h](../../include/physics/physlib_making_room.h) | Guard that keeps the search for objects to evict from nesting or running forever |

### Records and declarations

| File | What it holds |
| --- | --- |
| [collision_flags.h](../../include/physics/collision_flags.h) | Flags selecting collision targets, surface exclusions and kinds of hit |
| [collision_result.h](../../include/physics/collision_result.h) | Records for trace locations, struck objects, surfaces and materials |
| [collision_test_points.h](../../include/physics/collision_test_points.h) | Call to find obstructions between two points while ignoring selected objects |
| [collision_model_lookup.h](../../include/physics/collision_model_lookup.h) | Records and calls for finding an object's active collision regions and nodes |
| [game_physlib_world.h](../../include/physics/game_physlib_world.h) | Calls to attach game objects to the physics library, apply impulses and wake or remove bodies |
| [physics_constraint_iterator.h](../../include/physics/physics_constraint_iterator.h) | Joint records and calls to visit every constraint in a physics model |
| [counted_shape_collection.h](../../include/physics/counted_shape_collection.h) | Collection of level or model surfaces that supplies collision polygons to the physics library |
| [tag_shape_tree.h](../../include/physics/tag_shape_tree.h) | Physics model trees and calls to find shapes intersecting rays or volumes |
| [shape_child_list.h](../../include/physics/shape_child_list.h) | Child collision shapes and filters for physics models and vehicle friction spheres |
| [contact_shape.h](../../include/physics/contact_shape.h) | Body, shape and material records for identifying surfaces at contact points |
| [contact_rule_filter.h](../../include/physics/contact_rule_filter.h) | Collision filter that excludes selected shape materials from contact with level geometry |
| [shape_contact_listener.h](../../include/physics/shape_contact_listener.h) | Phantom material records and callbacks for bodies entering or leaving a phantom |
| [boundary_overlap_listener.h](../../include/physics/boundary_overlap_listener.h) | Callbacks that flag objects crossing the physics world boundary and request their removal |
| [physlib_reference.h](../../include/physics/physlib_reference.h) | Reference counts and release calls that preserve objects in map memory |
