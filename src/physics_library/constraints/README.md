# Joints, contacts and the solver

A *constraint* is a rule for how two rigid bodies can move relative to each other. A joint is one, such as a hinge, which
leaves two bodies free to turn about one axle. A contact that keeps two bodies apart is another. The *solver* changes the
velocities of the bodies to fit all constraints as well as it can. It handles one *island* at a time, a group of bodies
linked by constraints, actions or overlapping bounding boxes. An *impulse* is a push that changes a body's velocity at once.

## How it works

1. Joints come from the game. [`physlib_component_build_constraints`](../../physics/physlib_component_constraints.cpp) turns
   unbroken joints in an object's physics model into hinges, limited hinges, ragdoll joints, springs, ball joints and
   sliders. A joint connects a movable first body to a different body or to the fixed world. When either body leaves
   the world, the [`c_physlib_constraint`](physlib_rigid_constraint.cpp) asks its island to remove the constraint.
2. Contacts come from the [collision tests](../contacts/README.md). Two bodies that have to be kept apart get one manager
   with one constraint for all their contact points, 251 at most. The manager's
   [`add`](physlib_constraint_contact_insertion.cpp) takes the geometric mean of the two friction values and
   likewise of the two bounce values. Listeners on the world and both bodies can change these values or reject
   the point. The first point puts the constraint into the world, and
   [removing](physlib_contact_manager_operations.cpp) the last one takes it out again.
3. For each active island with constraints, [`physlib_island_integrate`](../dynamics/physlib_island_integration.cpp)
   calls [`physlib_island_solve_constraints`](physlib_island_constraint_solver.cpp) to set up the solver's memory.
   Each body records its velocities, inverse mass and inverse inertia. Then each constraint's `build` writes *rows*. A row
   is one direction in which the two bodies act on each other, with the error that is still to be corrected. A ball joint
   has three rows and a [hinge](physlib_hinge_solver.cpp) five, which leaves only the turn about its axle free. Contacts have
   a row for each point. With a positive friction limit, the bodies also share two rows against sliding and, if the
   points lie far enough apart, one against spinning ([`physlib_contact_build`](physlib_solver_rows.cpp)).
4. [`physlib_solver_execute_constraints`](physlib_iterative_constraint_solver.cpp) works through the rows, sometimes
   solving two together. A contact only pushes, never pulls. Friction stops at a limit. An impulse can undo part of
   an earlier correction, so the solver makes several iterations. [The game sets eight](../../physics/physlib_world_creation.cpp).
5. The solver stores each row's total impulse and remaining error with its joint or contact. For the next step,
   [`physlib_contact_build`](physlib_solver_rows.cpp) multiplies the sum of the normal impulses by the mean friction
   coefficient of the points. That gives the pair's friction limit. An unusable normal or tangent can
   reduce it to zero. Bodies move at the mean velocities over the iterations.

## Where to start

- [physlib_hinge_solver.cpp](physlib_hinge_solver.cpp) shows a whole joint in five rows.
- [physlib_solver_rows.h](../../../include/physics_library/constraints/physlib_solver_rows.h) explains rows and the
  operations that tell the solver how to use them.
- [physlib_iterative_constraint_solver.cpp](physlib_iterative_constraint_solver.cpp) shows the solver's passes, listed at
  the top of the file.
- [physlib_constraint_contact_insertion.cpp](physlib_constraint_contact_insertion.cpp) shows how a new contact gets its
  friction and bounce.
- [physlib_contact_modifiers.cpp](physlib_contact_modifiers.cpp) shows how contacts treat moving surfaces and very unequal
  masses.
- [The physics world](../dynamics/README.md) shows where the solver stands in a step, and the note on
  [bodies and joints](../../../docs/notes/joints.md) covers the joints of the game's models.

## The files

### The solver

| File | What it holds |
| --- | --- |
| [physlib_island_constraint_solver.cpp](physlib_island_constraint_solver.cpp) | One step of an island: lays out the solver's memory, solves and moves the bodies |
| [physlib_iterative_constraint_solver.cpp](physlib_iterative_constraint_solver.cpp) | Solves the rows of joints and contacts several times over for the bodies' velocities |
| [physlib_solver_rows.cpp](physlib_solver_rows.cpp) [.h](../../../include/physics_library/constraints/physlib_solver_rows.h) | Builds rows for joint corrections, limits, contact separation and friction |
| [physlib_solver_operation_writers.cpp](physlib_solver_operation_writers.cpp) [.h](../../../include/physics_library/constraints/physlib_solver_operation_writers.h) | Writes joint headers, contact modifiers and callbacks, and replaces the spring row's correction |
| [physlib_solver_workspace_factory.cpp](physlib_solver_workspace_factory.cpp) | Creates the solver's fixed 16 KiB workspace |

### What joints and contacts share

| File | What it holds |
| --- | --- |
| [physlib_rigid_constraint.cpp](physlib_rigid_constraint.cpp) | Retains both bodies and asks the island to remove joints when either leaves |
| [physlib_constraint_base.cpp](physlib_constraint_base.cpp) | Exports both bodies and priority, and restores priority without changing bodies |
| [physlib_rigid_constraint_description.cpp](physlib_rigid_constraint_description.cpp) | Inherits null bodies and zero priority from the base description |
| [physlib_entity_listeners.cpp](physlib_entity_listeners.cpp) | Supplies default constraint callbacks that ignore body events |

### Joint equations

| File | What it holds |
| --- | --- |
| [physlib_ball_and_spring_solver.cpp](physlib_ball_and_spring_solver.cpp) | Holds ball joint pivots together or spring anchors a set distance apart |
| [physlib_hinge_solver.cpp](physlib_hinge_solver.cpp) | Keeps pivots together and axles aligned while allowing rotation about the axle |
| [physlib_limited_hinge_solver.cpp](physlib_limited_hinge_solver.cpp) | Corrects angle jumps greater than half a turn and adds limits and optional friction |
| [physlib_ragdoll_solver.cpp](physlib_ragdoll_solver.cpp) | Joins pivots, limits swing and twist, and adds optional friction about three axes |
| [physlib_prismatic_joint_solver.cpp](physlib_prismatic_joint_solver.cpp) | Locks relative orientation, prevents sideways drift and limits travel along the slide axis |

### Hinge and ragdoll descriptions

| File | What it holds |
| --- | --- |
| [physlib_joint_description_factories.cpp](physlib_joint_description_factories.cpp) [.h](../../../include/physics_library/constraints/physlib_joint_description_factories.h) | Sets hinge and ragdoll defaults and creates joints from descriptions |
| [physlib_hinge_construction.cpp](physlib_hinge_construction.cpp) | Builds free and limited hinges from the two bodies' pivots and axes |
| [physlib_constraint_field_import.cpp](physlib_constraint_field_import.cpp) | Copies hinge settings and resets the limited hinge's previous angle |
| [physlib_limited_hinge_import.cpp](physlib_limited_hinge_import.cpp) [.h](../../../include/physics_library/constraints/physlib_limited_hinge_import.h) | Imports hinge descriptions and reports five free hinge results or seven limited hinge results |
| [physlib_ragdoll_construction.cpp](physlib_ragdoll_construction.cpp) | Builds a ragdoll joint from its bodies, pivots, axes and limits |
| [physlib_ragdoll_constraint.cpp](physlib_ragdoll_constraint.cpp) [.h](../../../include/physics_library/constraints/physlib_ragdoll_constraint.h) | Imports ragdoll settings and reserves three extra rows for nonzero friction |
| [physlib_constraint_validity.cpp](physlib_constraint_validity.cpp) | Checks hinge and ragdoll axes and angular limits |
| [physlib_joint_description_export.cpp](physlib_joint_description_export.cpp) [.h](../../../include/physics_library/constraints/physlib_joint_description_export.h) | Exports hinge and ragdoll settings and updates solver space when ragdoll friction changes |

### Ball joints, springs, sliders and sleep settings

| File | What it holds |
| --- | --- |
| [physlib_joint_factories.cpp](physlib_joint_factories.cpp) [.h](../../../include/physics_library/constraints/physlib_joint_factories.h) | Creates ball and socket joints, springs and sliders from saved descriptions |
| [physlib_pivot_joint_construction.cpp](physlib_pivot_joint_construction.cpp) | Copies pivots, spring length and slider settings into new joints |
| [physlib_stiff_spring.cpp](physlib_stiff_spring.cpp) | Stores local spring anchors and measures their initial distance in world coordinates |
| [physlib_prismatic_description_defaults.cpp](physlib_prismatic_description_defaults.cpp) [.h](../../../include/physics_library/constraints/physlib_prismatic_description_defaults.h) | Constructs a default slider description in memory supplied by the caller |
| [physlib_joint_and_deactivator_defaults.cpp](physlib_joint_and_deactivator_defaults.cpp) [.h](../../../include/physics_library/constraints/physlib_joint_and_deactivator_defaults.h) | Sets default joint pivots, spring length and body sleep limits |
| [physlib_joint_and_deactivator_settings.cpp](physlib_joint_and_deactivator_settings.cpp) [.h](../../../include/physics_library/constraints/physlib_joint_and_deactivator_settings.h) | Sets slider defaults, imports and exports joints, reports solver space and tests sleep |

### Contact points and their lifetime

| File | What it holds |
| --- | --- |
| [physlib_contact_constraint_lifetime.cpp](physlib_contact_constraint_lifetime.cpp) | Creates a pair's manager and removes its constraint on destruction if points remain |
| [physlib_constraint_contact_insertion.cpp](physlib_constraint_contact_insertion.cpp) | Adds a point, combines friction and bounce, and lets listeners reject it |
| [physlib_contact_constraint_insertion.cpp](physlib_contact_constraint_insertion.cpp) | Allocates point storage and pairs adjacent normal rows for the solver |
| [physlib_contact_constraint_sizes.cpp](physlib_contact_constraint_sizes.cpp) [.h](../../../include/physics_library/constraints/physlib_contact_constraint_sizes.h) | Counts normal and friction rows and reuses the highest free point identifier |
| [physlib_contact_id_lookup.cpp](physlib_contact_id_lookup.cpp) | Finds points and properties by identifier and lists the live identifiers |
| [physlib_contact_manager_operations.cpp](physlib_contact_manager_operations.cpp) | Creates managers for reports only and notifies listeners before removing constrained points |
| [physlib_contact_constraint_removal.cpp](physlib_contact_constraint_removal.cpp) | Shifts properties and remaps identifiers, leaving point geometry for the next refresh |
| [physlib_contact_point_storage_release.cpp](physlib_contact_point_storage_release.cpp) | Includes the destructor that frees owned point storage in 32-byte units |

### Contact response and its modifiers

| File | What it holds |
| --- | --- |
| [physlib_contact_constraint_build.cpp](physlib_contact_constraint_build.cpp) | Builds the rows of a contact and notes how to recognize its three kinds |
| [physlib_contact_response.h](../../../include/physics_library/constraints/physlib_contact_response.h) | The three responses when bodies touch: keep them apart, only report it or ignore it |
| [physlib_contact_modifiers.cpp](physlib_contact_modifiers.cpp) [.h](../../../include/physics_library/constraints/physlib_contact_modifiers.h) | Selects one mass or velocity adjustment and projects surface velocity onto friction axes |
| [physlib_contact_mass_solver.cpp](physlib_contact_mass_solver.cpp) | Scales inverse mass and inertia during construction and schedules matching solver callbacks |
| [physlib_contact_mass_callbacks.cpp](physlib_contact_mass_callbacks.cpp) | Scales and restores both bodies' inverse mass and inertia during a contact |
| [physlib_contact_velocity_solver.cpp](physlib_contact_velocity_solver.cpp) | Schedules a callback when body A has surface velocity and friction rows exist |
| [physlib_contact_modifier_sizes.cpp](physlib_contact_modifier_sizes.cpp) | Counts extra operation bytes for mass scaling and surface velocity callbacks |
| [physlib_contact_modifier_lifetime.cpp](physlib_contact_modifier_lifetime.cpp) | Constructs both modified contact types and releases their shared contact storage |

### Records and declarations

| File | What it holds |
| --- | --- |
| [physlib_constraint_types.h](../../../include/physics_library/constraints/physlib_constraint_types.h) | Common constraint interface, solver results, hinge and ragdoll descriptions and live joints |
| [physlib_constraint_info.h](../../../include/physics_library/constraints/physlib_constraint_info.h) | Row bytes, operation bytes, peak storage and result count for one constraint |
| [physlib_solver_dispatch.h](../../../include/physics_library/constraints/physlib_solver_dispatch.h) | Step settings, body velocities, operation headers and the solver entry point |
| [physlib_solver_workspace.h](../../../include/physics_library/constraints/physlib_solver_workspace.h) | Temporary storage for an island's solver records and the call that creates it |
| [physlib_constraint_builders.h](../../../include/physics_library/constraints/physlib_constraint_builders.h) | Joint frames and calls for spring errors, contact modifiers and solver callbacks |
| [physlib_joint_solver.h](../../../include/physics_library/constraints/physlib_joint_solver.h) | Body transforms and calculations for hinge and ragdoll axes and angles |
| [physlib_joint_descriptions.h](../../../include/physics_library/constraints/physlib_joint_descriptions.h) | Default descriptions for free hinges, limited hinges and ragdoll joints |
| [physlib_joint_types.h](../../../include/physics_library/constraints/physlib_joint_types.h) | Ball and socket joints, springs and sliders with their descriptions and solver calls |
| [physlib_constraint_manager.h](../../../include/physics_library/constraints/physlib_constraint_manager.h) | A pair's contact constraint and calls to add, remove, refresh and report points |
| [physlib_contact_constraints.h](../../../include/physics_library/constraints/physlib_contact_constraints.h) | Contact constraints for ordinary collisions, scaled masses and moving surfaces |
| [contact_array_storage.h](../../../include/physics_library/constraints/contact_array_storage.h) | Point and identifier arrays with destructors that leave borrowed storage alone |
| [physlib_contact_row_builder.h](../../../include/physics_library/constraints/physlib_contact_row_builder.h) | Call that turns contact points into separation and friction rows |
