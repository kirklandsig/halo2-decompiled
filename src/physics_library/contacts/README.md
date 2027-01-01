# Where two shapes touch

When two bodies' boxes overlap and the filter allows the pair, the physics looks for the places where their shapes meet. This
folder holds the tests for simple shapes (spheres, capsules, boxes, triangles and other *convex* shapes, which have no
dents) and the table that chooses the test for a pair. A *contact* records a point, a direction called the *normal*
and a signed gap. The gap is negative when the shapes overlap. A small positive gap can still count as a contact.
A *collision agent* tests one pair of shapes and keeps its contacts from step to step.

## How it works

### How does the physics find a contact?

1. **The step.** The [broad phase](../overlaps/README.md#how-does-the-physics-find-a-contact) finds pairs of
   bodies whose bounding boxes overlap. The collision filter decides which new pairs go on to the exact tests,
   the *narrow phase*.
2. **The pairs.** When a new pair is ready, [`physlib_island_add_pair`](../dynamics/physlib_overlap_pair_merge.cpp) looks
   up two things. The bodies' [response types](../../../include/physics_library/constraints/physlib_contact_response.h)
   choose a manager that keeps the bodies apart, only reports contacts or ignores them. The shape types choose the agent.
3. **The question.** [`physlib_island_detect_collisions`](../dynamics/physlib_island_narrow_phase.cpp) can test
   the bodies at their current positions alone. By default the game uses
   [`physlib_narrow_phase_search_pairs`](../dynamics/physlib_contact_time_search.cpp), which can also try earlier
   poses from the last step for some pairs if the overlap is too deep or the contact threshold listener rejects a point.
4. **The answer.** The agent for two spheres is the simplest.
   [`process_contacts`](physlib_sphere_sphere_contacts.cpp) subtracts the sum of the radii from the distance
   between the centers. The normal points from the second center to the first, or along the positive x axis
   if they coincide. If the gap is below the contact tolerance, the agent places a point halfway between the
   surfaces. It asks the manager for an ID for a new point. It discards the point if the manager refuses it.
   Otherwise it keeps the ID until the gap reaches the tolerance.
5. **The stored contact.** For bodies that push each other apart,
   [`add`](../constraints/physlib_constraint_contact_insertion.cpp) stores the point in the pair's contact
   constraint and tells the listeners, which can reject the point. After the agent finishes its tests,
   [`processed`](../dynamics/physlib_persistent_contact_refresh.cpp) uses each ID to update the point's position,
   signed gap and normal. The [report-only manager](../dynamics/physlib_simple_contact_addition.cpp) tells the
   listeners and returns ID zero even if a listener rejects the point. It stores no point.

### The table of tests

[`physlib_register_collision_agents`](../../physics/physlib_collision_dispatch.cpp) fills the table when the world is
created. For each ordered pair of shape types it has four functions: create an agent, test for overlap, find the closest
points, and a *linear cast*, which tests for hits along a straight path. A later registration replaces an
earlier one. [`physlib_register_default_alternate_types`](physlib_dispatcher_type_hierarchy.cpp) lets spheres, boxes
and capsules use the tests for convex shapes. A box and a capsule therefore need no test of their own.

### The general test for convex shapes

[`physlib_convex_find_closest_features`](physlib_convex_feature_search.cpp) looks for the nearest vertices, edges
or faces of the two shapes. An agent saves the vertex IDs for the next search. Queries without an agent
[start afresh](physlib_convex_search_initialization.cpp). If the search finds no separating direction or the separation
without the two radii is too small, [`physlib_shapes_compute_penetration`](physlib_shape_penetration_test.cpp)
tries to measure the depth of overlap. Queries that only ask whether the shapes overlap skip that measurement.

## Where to start

- [physlib_sphere_sphere_contacts.cpp](physlib_sphere_sphere_contacts.cpp) follows one contact from start to end.
- [physlib_agent_table.h](../../../include/physics_library/contacts/physlib_agent_table.h) explains the table and the
  alternate types.
- [physlib_convex_pair_queries.cpp](physlib_convex_pair_queries.cpp) serves any two convex shapes.
- [physlib_box_pair_collision.cpp](physlib_box_pair_collision.cpp) tests up to fifteen directions that can separate
  two boxes. [physlib_box_contact_generation.cpp](physlib_box_contact_generation.cpp) finds a corner against a face
  or two edges that meet. [physlib_box_contact_insertion.cpp](physlib_box_contact_insertion.cpp) adds the point.
- [physlib_pair_linear_cast.cpp](physlib_pair_linear_cast.cpp) turns a closest point test into a cast.
- [Shapes made of parts](../compound_contacts/README.md) use these tests for the parts they select.
- [The world and its islands](../dynamics/README.md) comes before the tests, [the solver](../constraints/README.md)
  after them.
- [Contact impacts](../../../docs/notes/impacts.md) tells what the game makes of a contact.

## The files

### Choosing a test for two shapes

| File | What it holds |
| --- | --- |
| [physlib_agent_table.h](../../../include/physics_library/contacts/physlib_agent_table.h) | Dispatcher tables, shape pair registrations and alternate shape types |
| [physlib_collision_dispatcher_setup.cpp](physlib_collision_dispatcher_setup.cpp) | Sets fallback factories, empty queries and initial shape type masks |
| [physlib_agent_table_register.cpp](physlib_agent_table_register.cpp) | Replaces the four collision callbacks for an ordered pair of shape types |
| [physlib_agent_table_install.cpp](physlib_agent_table_install.cpp) | Installs contact factories by response type and collision tests for shape types and their alternates |
| [physlib_dispatcher_type_hierarchy.cpp](physlib_dispatcher_type_hierarchy.cpp) [.h](../../../include/physics_library/contacts/physlib_dispatcher_type_hierarchy.h) | Says which shape types can use the tests for convex shapes, collections or trees |
| [physlib_dispatcher_alternate_types.cpp](physlib_dispatcher_alternate_types.cpp) | Adds an alternate type and reapplies existing pair registrations |
| [physlib_dispatcher_convex_test.cpp](physlib_dispatcher_convex_test.cpp) [.h](../../../include/physics_library/contacts/physlib_dispatcher_convex_test.h) | Checks whether two shape types use the general convex agent |
| [physlib_agent_queries.cpp](physlib_agent_queries.cpp) [.h](../../../include/physics_library/contacts/physlib_agent_queries.h) | Creates the collision agent chosen for a pair of shape types |
| [physlib_agent_table_reset.cpp](physlib_agent_table_reset.cpp) | Restores default tests and controls warnings about replacing more specific tests |
| [physlib_dispatcher_destruction.cpp](physlib_dispatcher_destruction.cpp) | Destroys the dispatcher and releases its references to contact factories |
| [physlib_registration_cleanup.cpp](physlib_registration_cleanup.cpp) | Only the address of the destructor for the dispatcher's registration list |
| [physlib_dispatcher_views.h](../../../include/physics_library/contacts/physlib_dispatcher_views.h) | Tables for shape pair queries, selection priorities and contact factories |

### What all agents share

| File | What it holds |
| --- | --- |
| [shape_pair_queries.h](../../../include/physics_library/contacts/shape_pair_queries.h) | Agent calls for overlaps, closest points, sweeps and contacts |
| [pair_agent_base.h](../../../include/physics_library/contacts/pair_agent_base.h) | Base classes for shape pair contacts and sweeps |
| [physlib_collidable_body.h](../../../include/physics_library/contacts/physlib_collidable_body.h) | One side of a collision: shape, placement, parent body and the shape's key in the parent collection |
| [physlib_pair_order.cpp](physlib_pair_order.cpp) [.h](../../../include/physics_library/contacts/physlib_pair_order.h) | Reports that a collision agent reverses the two bodies |
| [physlib_pair_agent_free.cpp](physlib_pair_agent_free.cpp) | Releases collision agents and supplies an empty filter update callback |
| [pair_agent_allocation.h](../../../include/physics_library/contacts/pair_agent_allocation.h) | Call to release memory used by a pair agent |
| [physlib_empty_agent_singleton.cpp](physlib_empty_agent_singleton.cpp) [.h](../../../include/physics_library/contacts/physlib_empty_agent_singleton.h) | Supplies the shared collision agent for excluded shape pairs |
| [physlib_empty_pair_agent.cpp](physlib_empty_pair_agent.cpp) | Returns no hits or contacts for excluded pairs |
| [physlib_empty_agent_destruction.cpp](physlib_empty_agent_destruction.cpp) | Only the address of the empty agent's destructor |
| [empty_pair_agent.h](../../../include/physics_library/contacts/empty_pair_agent.h) | Shared agent that reports no contacts for excluded pairs |
| [physlib_collision_cleanup.cpp](physlib_collision_cleanup.cpp) [.h](../../../include/physics_library/contacts/physlib_collision_cleanup.h) | Frees shapes, the sweep's storage and the bases of collision filters |

### Queries, casts and what they report

| File | What it holds |
| --- | --- |
| [physlib_pair_linear_cast.cpp](physlib_pair_linear_cast.cpp) [.h](../../../include/physics_library/contacts/physlib_pair_linear_cast.h) | Estimates the path fraction at contact through repeated closest point tests |
| [physlib_linear_cast_path.cpp](physlib_linear_cast_path.cpp) [.h](../../../include/physics_library/contacts/physlib_linear_cast_path.h) | Sets the displacement, travel distance and tolerance for a sweep |
| [physlib_placement_copy.cpp](physlib_placement_copy.cpp) | Copies a body's placement so a sweep leaves the original body unmoved |
| [physlib_query_side_bounds.cpp](physlib_query_side_bounds.cpp) | Finds stationary and swept bounds of one shape relative to another |
| [physlib_relative_bounds.h](../../../include/physics_library/contacts/physlib_relative_bounds.h) | Stationary and swept bounds in another body's coordinates |
| [physlib_query_transform.h](../../../include/physics_library/contacts/physlib_query_transform.h) | Placements of two shapes, moves of points between their frames and the settings of a query |
| [physlib_closest_hit_collector.cpp](physlib_closest_hit_collector.cpp) [.h](../../../include/physics_library/contacts/physlib_closest_hit_collector.h) | Keeps the nearest contact or deepest overlap |
| [physlib_contact_array.cpp](physlib_contact_array.cpp) [.h](../../../include/physics_library/contacts/physlib_contact_array.h) | Saves contact positions, normals, the two bodies and the keys of the parts that touch |
| [physlib_collision_output.h](../../../include/physics_library/contacts/physlib_collision_output.h) | Contact points and the shared list of collision results |
| [physlib_query_flags.cpp](physlib_query_flags.cpp) [.h](../../../include/physics_library/contacts/physlib_query_flags.h) | Flags of one byte, such as the one that stops a query |
| [physlib_contact_reversal.cpp](physlib_contact_reversal.cpp) | Restores body order, contact positions and normals after reversed queries |
| [physlib_body_pair_reversal.cpp](physlib_body_pair_reversal.cpp) | Restores the caller's body order when reporting overlapping pairs |
| [physlib_flip_collectors.h](../../../include/physics_library/contacts/physlib_flip_collectors.h) | Collectors that restore body order in overlap and contact results |
| [physlib_flip_forwarding.h](../../../include/physics_library/contacts/physlib_flip_forwarding.h) | Macros that restore the caller's body order when `GAME_BUILD` is set |

### Contacts kept from step to step

| File | What it holds |
| --- | --- |
| [physlib_contact_manifold_insertion.cpp](physlib_contact_manifold_insertion.cpp) [.h](../../../include/physics_library/contacts/physlib_contact_manifold_insertion.h) | Merges nearby contacts and keeps up to four points across touching surfaces |
| [physlib_contact_manifold_refresh.cpp](physlib_contact_manifold_refresh.cpp) [.h](../../../include/physics_library/contacts/physlib_contact_manifold_refresh.h) | Updates saved contacts and drops points that separate or slide too far |
| [physlib_contact_manifold.h](../../../include/physics_library/contacts/physlib_contact_manifold.h) | Four persistent contact points and calls to clear or reduce them |
| [single_contact_pair.h](../../../include/physics_library/contacts/single_contact_pair.h) | Collision agents that retain one contact between two shapes |
| [physlib_single_contact_cleanup.cpp](physlib_single_contact_cleanup.cpp) | Returns the saved contact ID before destroying a single contact agent |
| [physlib_three_contact_cleanup.cpp](physlib_three_contact_cleanup.cpp) | Releases up to three contacts of a capsule and deletes the agent |

### Two spheres

| File | What it holds |
| --- | --- |
| [physlib_sphere_sphere_contacts.cpp](physlib_sphere_sphere_contacts.cpp) | Keeps one accepted contact until the gap reaches the tolerance |
| [physlib_sphere_sphere_closest.cpp](physlib_sphere_sphere_closest.cpp) [.h](../../../include/physics_library/contacts/physlib_sphere_sphere_closest.h) | Creates sphere pair agents and finds the closest point on the second sphere |
| [physlib_sphere_sphere_penetrations.cpp](physlib_sphere_sphere_penetrations.cpp) [.h](../../../include/physics_library/contacts/physlib_sphere_sphere_penetrations.h) | Tests for strict overlap and registers the four sphere pair callbacks |
| [physlib_sphere_sphere_cleanup.cpp](physlib_sphere_sphere_cleanup.cpp) | Releases the sphere pair's contact and frees its agent |
| [sphere_pair_agent.h](../../../include/physics_library/contacts/sphere_pair_agent.h) | Agent for overlap, closest points, sweeps and contact between two spheres |

### Capsules against capsules and spheres

| File | What it holds |
| --- | --- |
| [physlib_capsule_capsule_registration.cpp](physlib_capsule_capsule_registration.cpp) [.h](../../../include/physics_library/contacts/physlib_capsule_capsule_registration.h) | Registers capsule pair creation, penetration tests, closest points and sweeps |
| [physlib_capsule_capsule_queries.cpp](physlib_capsule_capsule_queries.cpp) [.h](../../../include/physics_library/contacts/physlib_capsule_capsule_queries.h) | Finds the closest contact between two capsules and tests for penetration |
| [physlib_capsule_capsule_penetrations.cpp](physlib_capsule_capsule_penetrations.cpp) | Reports overlapping capsules through their agent |
| [physlib_capsule_capsule_contacts.cpp](physlib_capsule_capsule_contacts.cpp) [.h](../../../include/physics_library/contacts/physlib_capsule_capsule_contacts.h) | Finds and tracks up to three contacts between two capsules |
| [physlib_sphere_capsule_registration.cpp](physlib_sphere_capsule_registration.cpp) [.h](../../../include/physics_library/contacts/physlib_sphere_capsule_registration.h) | Registers sphere and capsule tests in both orders |
| [physlib_sphere_capsule_creation.cpp](physlib_sphere_capsule_creation.cpp) [.h](../../../include/physics_library/contacts/physlib_sphere_capsule_creation.h) | Creates agents that track one sphere and capsule contact |
| [physlib_sphere_capsule_queries.cpp](physlib_sphere_capsule_queries.cpp) [.h](../../../include/physics_library/contacts/physlib_sphere_capsule_queries.h) | Tracks contacts, finds closest points and tests sphere and capsule overlap |
| [physlib_capsule_sphere_queries.cpp](physlib_capsule_sphere_queries.cpp) | Tests overlap and reports closest points with the capsule first |
| [physlib_capsule_sphere_cast.cpp](physlib_capsule_sphere_cast.cpp) [.h](../../../include/physics_library/contacts/physlib_capsule_sphere_cast.h) | Returns closest points, sweep hits and contacts with the capsule first |
| [sphere_capsule_pair.h](../../../include/physics_library/contacts/sphere_capsule_pair.h) | Sphere and capsule agents for overlap, closest points and persistent contact |
| [physlib_pair_collector.h](../../../include/physics_library/contacts/physlib_pair_collector.h) | Sphere and capsule overlap test and its pair collector |

### Boxes against spheres

| File | What it holds |
| --- | --- |
| [physlib_sphere_box_registration.cpp](physlib_sphere_box_registration.cpp) [.h](../../../include/physics_library/contacts/physlib_sphere_box_registration.h) | Registers sphere and box tests in both orders |
| [physlib_sphere_box_creation.cpp](physlib_sphere_box_creation.cpp) [.h](../../../include/physics_library/contacts/physlib_sphere_box_creation.h) | Creates agents that track one sphere and box contact |
| [physlib_sphere_box_queries.cpp](physlib_sphere_box_queries.cpp) [.h](../../../include/physics_library/contacts/physlib_sphere_box_queries.h) | Finds closest points and detects overlap between a sphere and rounded box |
| [physlib_sphere_box_contacts.cpp](physlib_sphere_box_contacts.cpp) | Reuses one contact ID until the sphere misses the box's tolerance margin |
| [physlib_box_sphere_queries.cpp](physlib_box_sphere_queries.cpp) [.h](../../../include/physics_library/contacts/physlib_box_sphere_queries.h) | Tests penetration and reports closest points with the box first |
| [physlib_box_sphere_cast.cpp](physlib_box_sphere_cast.cpp) [.h](../../../include/physics_library/contacts/physlib_box_sphere_cast.h) | Returns closest points, sweep hits and contacts with the box first |
| [sphere_box_contact.h](../../../include/physics_library/contacts/sphere_box_contact.h) | Geometry and calculations for contact between a sphere and rounded box |
| [sphere_box_pair.h](../../../include/physics_library/contacts/sphere_box_pair.h) | Sphere and box agents for overlap, closest points and persistent contact |

### Boxes against boxes

| File | What it holds |
| --- | --- |
| [physlib_box_box_registration.cpp](physlib_box_box_registration.cpp) [.h](../../../include/physics_library/contacts/physlib_box_box_registration.h) | Registers box overlap and closest point tests with the general linear cast |
| [physlib_box_box_queries.cpp](physlib_box_box_queries.cpp) [.h](../../../include/physics_library/contacts/physlib_box_box_queries.h) | Tests box pairs, refreshes contacts and selects the general convex agent for thin boxes |
| [physlib_box_box_query_setup.cpp](physlib_box_box_query_setup.cpp) | Prepares box positions, sizes and tolerances for contact tests |
| [physlib_box_pair_collision.cpp](physlib_box_pair_collision.cpp) | Tests fifteen possible separating axes and selects touching box features |
| [physlib_box_contact_generation.cpp](physlib_box_contact_generation.cpp) | Finds face and edge contacts and adds points across facing surfaces |
| [physlib_box_face_support.cpp](physlib_box_face_support.cpp) | Finds the corner of one box reaching farthest toward another's face |
| [physlib_box_edge_normals.cpp](physlib_box_edge_normals.cpp) | Finds the separating direction of two edges in each box's coordinates |
| [physlib_box_edge_distance.cpp](physlib_box_edge_distance.cpp) | Finds the closest points on two box edges and tests for contact |
| [physlib_box_edge_contact.cpp](physlib_box_edge_contact.cpp) | Converts an edge contact point and normal to world coordinates |
| [physlib_box_contact_insertion.cpp](physlib_box_contact_insertion.cpp) | Registers new contacts and checks nearby corners for additional points |
| [physlib_box_contact_reconstruction.cpp](physlib_box_contact_reconstruction.cpp) | Rebuilds saved contacts as boxes move and removes those beyond tolerance |
| [physlib_box_feature_insertion.cpp](physlib_box_feature_insertion.cpp) | Records up to eight distinct pairs of touching box features |
| [physlib_box_feature_lookup.cpp](physlib_box_feature_lookup.cpp) | Checks whether two touching features already have a saved contact |
| [physlib_box_manifold_entries.cpp](physlib_box_manifold_entries.cpp) | Starts an empty contact set and removes individual entries |
| [physlib_box_manifold_completion.cpp](physlib_box_manifold_completion.cpp) | Decides whether two boxes need more contact points |
| [physlib_box_manifold_normal.cpp](physlib_box_manifold_normal.cpp) | Finds the shared normal for two touching boxes |
| [physlib_box_normal_drift.cpp](physlib_box_normal_drift.cpp) | Checks whether rotation has made the shared normal unreliable |
| [physlib_box_manifold_refresh.cpp](physlib_box_manifold_refresh.cpp) | Discards contacts whose normals differ too far from the shared normal |
| [physlib_box_box_cleanup.cpp](physlib_box_box_cleanup.cpp) | Returns remaining contact IDs and destroys the box pair agent |
| [physlib_box_pair_query.h](../../../include/physics_library/contacts/physlib_box_pair_query.h) | State of one query about two boxes, with their sizes, placements and tolerance |
| [physlib_box_contact_candidate.h](../../../include/physics_library/contacts/physlib_box_contact_candidate.h) | Steps of the search for a corner on a face or two edges that meet |
| [physlib_box_manifold.h](../../../include/physics_library/contacts/physlib_box_manifold.h) | Agent for two boxes, its set of up to eight saved contacts and their shared normal |
| [physlib_box_manifold_entry.h](../../../include/physics_library/contacts/physlib_box_manifold_entry.h) | One saved box contact: the two features that touch and the contact ID |

### Triangles against spheres and capsules

| File | What it holds |
| --- | --- |
| [physlib_triangle_distance_queries.cpp](physlib_triangle_distance_queries.cpp) [.h](../../../include/physics_library/contacts/physlib_triangle_distance_queries.h) | Measures distances and normals from points to triangle faces, edges and corners |
| [physlib_sphere_triangle_registration.cpp](physlib_sphere_triangle_registration.cpp) [.h](../../../include/physics_library/contacts/physlib_sphere_triangle_registration.h) | Registers sphere and triangle tests in both orders |
| [physlib_sphere_triangle_creation.cpp](physlib_sphere_triangle_creation.cpp) [.h](../../../include/physics_library/contacts/physlib_sphere_triangle_creation.h) | Creates agents and distinguishes triangle face contacts from edge and corner contacts |
| [physlib_sphere_triangle_closest.cpp](physlib_sphere_triangle_closest.cpp) [.h](../../../include/physics_library/contacts/physlib_sphere_triangle_closest.h) | Finds the closest point on a rounded triangle to a nearby sphere |
| [physlib_sphere_triangle_penetrations.cpp](physlib_sphere_triangle_penetrations.cpp) [.h](../../../include/physics_library/contacts/physlib_sphere_triangle_penetrations.h) | Reports spheres penetrating rounded triangles and excludes exact tangency |
| [physlib_sphere_triangle_contacts.cpp](physlib_sphere_triangle_contacts.cpp) | Updates or releases the contact between a sphere and triangle |
| [physlib_triangle_sphere_queries.cpp](physlib_triangle_sphere_queries.cpp) [.h](../../../include/physics_library/contacts/physlib_triangle_sphere_queries.h) | Reports overlap and closest points with the triangle first |
| [physlib_triangle_sphere_cast.cpp](physlib_triangle_sphere_cast.cpp) [.h](../../../include/physics_library/contacts/physlib_triangle_sphere_cast.h) | Returns closest points, sweep hits and contacts with the triangle first |
| [physlib_capsule_triangle_registration.cpp](physlib_capsule_triangle_registration.cpp) [.h](../../../include/physics_library/contacts/physlib_capsule_triangle_registration.h) | Registers capsule and triangle collision tests in both orders |
| [physlib_capsule_triangle_creation.cpp](physlib_capsule_triangle_creation.cpp) [.h](../../../include/physics_library/contacts/physlib_capsule_triangle_creation.h) | Creates an agent that saves triangle measurements for repeated capsule tests |
| [physlib_capsule_triangle_queries.cpp](physlib_capsule_triangle_queries.cpp) [.h](../../../include/physics_library/contacts/physlib_capsule_triangle_queries.h) | Tests overlap, finds closest points and tracks up to three contacts |
| [physlib_triangle_capsule_creation.cpp](physlib_triangle_capsule_creation.cpp) [.h](../../../include/physics_library/contacts/physlib_triangle_capsule_creation.h) | Creates an agent for up to three contacts with the triangle first |
| [physlib_triangle_capsule_queries.cpp](physlib_triangle_capsule_queries.cpp) [.h](../../../include/physics_library/contacts/physlib_triangle_capsule_queries.h) | Tests overlap and reports the nearest contact with the triangle first |
| [physlib_triangle_capsule_cast.cpp](physlib_triangle_capsule_cast.cpp) [.h](../../../include/physics_library/contacts/physlib_triangle_capsule_cast.h) | Reports closest points, sweep hits and contacts for a triangle against a capsule |
| [physlib_sphere_triangle.h](../../../include/physics_library/contacts/physlib_sphere_triangle.h) | Triangle corners and agents for both sphere and triangle orders |
| [physlib_capsule_triangle.h](../../../include/physics_library/contacts/physlib_capsule_triangle.h) | Capsule and triangle agents, triangle measurements and three contact slots |
| [physlib_triangle_distance.h](../../../include/physics_library/contacts/physlib_triangle_distance.h) | Point distance results, corner selection tables and the triangle distance query |
| [physlib_triangle_measures.h](../../../include/physics_library/contacts/physlib_triangle_measures.h) | Cached triangle edge and area measurements for capsule tests |

### Any two convex shapes

| File | What it holds |
| --- | --- |
| [physlib_convex_agent_registration.cpp](physlib_convex_agent_registration.cpp) [.h](../../../include/physics_library/contacts/physlib_convex_agent_registration.h) | Registers convex tests and reuses known separation for closest point queries |
| [physlib_convex_agent_setup.cpp](physlib_convex_agent_setup.cpp) | Starts tracking a convex pair and supports sweeping one shape past another |
| [physlib_convex_pair_queries.cpp](physlib_convex_pair_queries.cpp) [.h](../../../include/physics_library/contacts/physlib_convex_pair_queries.h) | Tests convex shapes for overlap, finds closest points and refreshes contacts |
| [physlib_convex_search_initialization.cpp](physlib_convex_search_initialization.cpp) | Gives the closest point search its first vertices |
| [physlib_convex_feature_search.cpp](physlib_convex_feature_search.cpp) | Finds closest features, separation direction and penetration between convex shapes |
| [physlib_convex_feature_reduction.cpp](physlib_convex_feature_reduction.cpp) [.h](../../../include/physics_library/contacts/physlib_convex_feature_reduction.h) | Selects the nearest vertex and face or pair of edges |
| [physlib_convex_triangle_tests.cpp](physlib_convex_triangle_tests.cpp) | Tests triangle crossings and narrows the search for closest edges and vertices |
| [physlib_segment_closest_points.cpp](physlib_segment_closest_points.cpp) [.h](../../../include/physics_library/contacts/physlib_segment_closest_points.h) | Finds the nearest points on two segments and identifies limiting endpoints |
| [physlib_convex_contact_extraction.cpp](physlib_convex_contact_extraction.cpp) | Converts the closest features into a contact point, normal and separation |
| [physlib_convex_agent_cleanup.cpp](physlib_convex_agent_cleanup.cpp) | Releases saved contact IDs when a convex pair stops tracking collisions |
| [physlib_convex_pair.h](../../../include/physics_library/contacts/physlib_convex_pair.h) | Convex pair agents, saved search state, contact records and queries |
| [physlib_convex_search.h](../../../include/physics_library/contacts/physlib_convex_search.h) | Vertex IDs saved between searches and calls for closest features and penetration |
| [convex_search_internal.h](../../../include/physics_library/contacts/convex_search_internal.h) | Internal records and tests for closest points and convex overlap |

### Measuring how deep shapes overlap

| File | What it holds |
| --- | --- |
| [physlib_shape_penetration_test.cpp](physlib_shape_penetration_test.cpp) [.h](../../../include/physics_library/contacts/physlib_shape_penetration_test.h) | Finds the contact point, direction and depth of penetration between convex shapes |
| [physlib_convex_penetration_query.cpp](physlib_convex_penetration_query.cpp) | Grows a hull of opposing point differences to measure penetration |
| [physlib_shape_pair_support.cpp](physlib_shape_pair_support.cpp) | Finds the extreme points of two shapes in opposite directions |
| [physlib_simplex_support_search.cpp](physlib_simplex_support_search.cpp) | Finds the first three vertices for the convex penetration search |
| [physlib_simplex_vertex_insertion.cpp](physlib_simplex_vertex_insertion.cpp) | Adds paired support points and their difference to the search |
| [physlib_hull_tetrahedron_initialization.cpp](physlib_hull_tetrahedron_initialization.cpp) | Starts a penetration hull from four pairs of opposing shape points |
| [physlib_hull_face_construction.cpp](physlib_hull_face_construction.cpp) | Builds the initial tetrahedron and joins new faces along the hull boundary |
| [physlib_hull_nearest_face.cpp](physlib_hull_nearest_face.cpp) | Finds the penetration hull face nearest the origin |
| [physlib_hull_face_traversal.cpp](physlib_hull_face_traversal.cpp) | Computes face planes and finds where to expand the penetration hull |
| [physlib_hull_horizon_search.cpp](physlib_hull_horizon_search.cpp) | Finds boundary edges between replaced and surviving hull faces |
| [physlib_hull_plane_clipping.cpp](physlib_hull_plane_clipping.cpp) | Sorts a hull's faces into those that a new point replaces and those that stay |
| [physlib_hull_face_allocation.cpp](physlib_hull_face_allocation.cpp) | Allocates faces and expands the penetration hull around a new vertex |
| [physlib_triangle_coordinates.cpp](physlib_triangle_coordinates.cpp) [.h](../../../include/physics_library/contacts/physlib_triangle_coordinates.h) | Computes triangle vertex weights to locate a penetration contact |
| [physlib_penetration_retry_offset.cpp](physlib_penetration_retry_offset.cpp) | Generates repeatable shape offsets for retries when finding penetration |
| [physlib_hull_face_array_release.cpp](physlib_hull_face_array_release.cpp) | Releases an array of hull faces, a helper that nothing calls |
| [physlib_hull_storage_release.cpp](physlib_hull_storage_release.cpp) | Frees the penetration hull's vertices, faces and face pointers |
| [physlib_penetration_hull.h](../../../include/physics_library/contacts/physlib_penetration_hull.h) | Vertices, edges and faces of the hull that the penetration search grows |
| [physlib_simplex_support_vertex.h](../../../include/physics_library/contacts/physlib_simplex_support_vertex.h) | Finds the farthest point of each shape in opposite directions and adds their difference |
