# Contacts of shapes made of parts

Many shapes are made of other shapes: a list of boxes, a tree over the surfaces of the level, a child moved and turned
by its parent, a set of spheres. The files here find which parts may touch the other body and test those parts for
contact. A *collision agent* is the object that keeps the contacts of one pair from step to step. A *shape key* is the
number that names a part within its parent. *Welding* drops contacts that a neighboring part hides.

## How it works

1. **The agent for the whole.** The [table of tests](../contacts/README.md#the-table-of-tests) chooses an agent by
   the two shape types. [`physlib_register_collision_agents`](../../physics/physlib_collision_dispatch.cpp) registers
   trees, lists, transform shapes and child wrappers against every shape type in both orders. Later registrations
   replace these tests for particular pairs.

2. **An agent for each part.** The agent for the whole describes a part as a small body of its own: the part's shape, its
   key, its placement and a link to the parent. The same table chooses the agent for that part.
   Trees use [`physlib_create_pair_agent`](../contacts/physlib_agent_queries.cpp) for the lookup. So a simple test does
   the measuring in the end, and a list inside a tree needs no code of its own. The agents that test parts share the
   contact manager of the pair, which gives out the contact IDs.

3. **Trees ask only nearby parts.** [`physlib_tree_agent_collect_contacts`](physlib_tree_agent_contacts_and_cast.cpp)
   first calls [`physlib_tree_agent_update_overlaps`](physlib_tree_agent.cpp). This function finds the other shape's
   bounding box in the tree's coordinates and adds a margin of 1.5 times the contact tolerance. The tree returns the
   keys of parts that may overlap the box. The library can reuse the keys for small changes to the box, but the game
   disables reuse each step. The agent keeps child agents for keys still present, creates them for new
   keys and releases them for missing keys. Rejected parts share an agent that does nothing. For contacts, lists and other
   collections without a tree test every part the filter accepts.

4. **One order for the work.** Most tests are written for one order of the two shapes. The files with `swapped`, `reverse`
   or `reversed` in their names serve the other order. They exchange the bodies and run the same test.
   For closest points and casts they adjust the positions and reverse the normals. For stored contacts they reverse
   only the new normals.

5. **Welding.** A body on a surface of many triangles also meets the edges and corners between them. For a tree inside a
   child wrapper, such as the level's shape, the welders drop an edge or corner contact that another contact hides.
   [`physlib_convex_welder_update_contacts`](physlib_convex_contact_welding.cpp) compares contacts from
   the general convex and swept pair agents.
   [`physlib_sphere_welder_update_contacts`](physlib_sphere_contact_welding.cpp) compares a sphere's contacts on
   triangles. Other shapes report their contacts directly.

6. **Special pairs.** A set of up to eight spheres asks about each sphere, and has its own test against triangles.
   A set of rays keeps one contact for each ray that hits a convex shape unless the manager rejects it.
   Above a speed threshold, [`process_contacts`](physlib_swept_pair_queries.cpp) extends a swept shape by one step of
   its body's motion.
   [`physlib_entity_can_sweep`](../../physics/physlib_collision_listeners.cpp) skips the sweep if a platform still
   on the game's carrier list carried the object this tick or last tick.

## Where to start

- [physlib_tree_agent.cpp](physlib_tree_agent.cpp) shows how a pair keeps agents for the parts nearby.
- [physlib_multisphere_agent_contacts.cpp](physlib_multisphere_agent_contacts.cpp) shows a short loop that asks each
  sphere's agent for contacts in turn.
- [physlib_transform_child_queries.cpp](physlib_transform_child_queries.cpp) shows how a child gets its place in the world
  from its parent.
- [physlib_convex_contact_welding.cpp](physlib_convex_contact_welding.cpp) explains when one contact hides another.
- [How the physics finds a contact](../contacts/README.md#how-does-the-physics-find-a-contact) follows the way from
  the world's step to an agent.
- [Shapes](../shapes/README.md) has the trees, lists and wrappers themselves.

## The files

### Collections and lists of shapes

| File | What it holds |
| --- | --- |
| [physlib_collection_agent.h](../../../include/physics_library/compound_contacts/physlib_collection_agent.h) | Agents and child records for testing a collection against another body |
| [physlib_collection_agent_setup.cpp](physlib_collection_agent_setup.cpp) | Creates and releases agents for accepted children of a collection |
| [physlib_collection_queries.cpp](physlib_collection_queries.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_collection_queries.h) | Tests the children of a collection, by their stored agents or without them |
| [physlib_collection_agent_filter.cpp](physlib_collection_agent_filter.cpp) | Adds, updates or removes child agents when the filter changes |
| [physlib_collection_swapped_agent.cpp](physlib_collection_swapped_agent.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_collection_swapped_agent.h) | Registers both orders and restores results when the collection comes second |
| [physlib_collection_swapped_cast.cpp](physlib_collection_swapped_cast.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_collection_swapped_cast.h) | Sweeps a shape against a collection and restores hit positions and normals |
| [physlib_keyed_child_agent.h](../../../include/physics_library/compound_contacts/physlib_keyed_child_agent.h) | Child keys and agents as collection and multisphere agents store them, with their cleanup |
| [physlib_shape_list_agent.h](../../../include/physics_library/compound_contacts/physlib_shape_list_agent.h) | Agents that pair each list child with another body |
| [physlib_shape_list_registration.cpp](physlib_shape_list_registration.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_shape_list_registration.h) | Registers list agents and queries for both body orders |
| [physlib_shape_list_agent_factory.cpp](physlib_shape_list_agent_factory.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_shape_list_agent_factory.h) | Creates a list agent whose children share one contact manager |
| [physlib_shape_list_agent_setup.cpp](physlib_shape_list_agent_setup.cpp) | Assigns agents to accepted children and empty agents to excluded children |
| [physlib_shape_list_agent_queries.cpp](physlib_shape_list_agent_queries.cpp) | Tests list children for overlaps, closest points, casts and contacts and updates filters |
| [physlib_shape_list_swapped.h](../../../include/physics_library/compound_contacts/physlib_shape_list_swapped.h) | Queries, contact updates and filter updates of the list agent for both orders of the bodies |
| [physlib_shape_list_swapped_queries.cpp](physlib_shape_list_swapped_queries.cpp) | Reports overlaps, closest points and contacts when the list comes second |
| [physlib_shape_list_swapped_cast.cpp](physlib_shape_list_swapped_cast.cpp) | Tests motion against a list supplied as the second shape |
| [physlib_shape_list_swapped_filter.cpp](physlib_shape_list_swapped_filter.cpp) | Updates child filters when the list comes second |
| [physlib_shape_list_agent_cleanup.cpp](physlib_shape_list_agent_cleanup.cpp) | Cleans up child agents before destroying the list agent |
| [physlib_shape_list_agent_destructor.cpp](physlib_shape_list_agent_destructor.cpp) | Only the addresses of the list agent's destructors |

### Trees of shapes

| File | What it holds |
| --- | --- |
| [physlib_tree_agent.cpp](physlib_tree_agent.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_tree_agent.h) | Registers tree agents and updates the set of nearby children as shapes move |
| [physlib_bounded_pair_agent.h](../../../include/physics_library/compound_contacts/physlib_bounded_pair_agent.h) | Agent for a shape against a tree, with one agent for each nearby child |
| [bounded_pair_queries.h](../../../include/physics_library/compound_contacts/bounded_pair_queries.h) | Agents for contact, distance, penetration and sweep queries against trees |
| [physlib_tree_agent_filter.h](../../../include/physics_library/compound_contacts/physlib_tree_agent_filter.h) | Child records, filters and agent factories for tree queries |
| [physlib_tree_agent_contacts_and_cast.cpp](physlib_tree_agent_contacts_and_cast.cpp) | Collects contacts and sweep hits against nearby tree children |
| [physlib_tree_overlap.cpp](physlib_tree_overlap.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_tree_overlap.h) | Finds tree children that penetrate another shape |
| [physlib_collector_stop_flag.cpp](physlib_collector_stop_flag.cpp) | Copies the collector's stop flag for the tree query to check |
| [physlib_tree_distance_and_cast.cpp](physlib_tree_distance_and_cast.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_tree_distance_and_cast.h) | Finds closest points and sweep hits against nearby tree children |
| [physlib_tree_swapped_distance_and_cast.cpp](physlib_tree_swapped_distance_and_cast.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_tree_swapped_distance_and_cast.h) | Reports closest points and sweep hits with the tree first |
| [physlib_tree_swapped_overlap.cpp](physlib_tree_swapped_overlap.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_tree_swapped_overlap.h) | Reports overlaps and closest points with the tree child first |
| [physlib_tree_agent_reuse.cpp](physlib_tree_agent_reuse.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_tree_agent_reuse.h) | Enables or disables reuse of previous tree overlap results |
| [physlib_tree_child_refresh.cpp](physlib_tree_child_refresh.cpp) | Updates child agents when the filter changes, and sorts child keys |
| [physlib_tree_agent_cleanup.cpp](physlib_tree_agent_cleanup.cpp) | Releases the agents for a tree's overlapping children |
| [physlib_reversed_agent_destruction.cpp](physlib_reversed_agent_destruction.cpp) | Only the address of the destructor for the tree agent with reversed body order |
| [physlib_mopp_registration.cpp](physlib_mopp_registration.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_mopp_registration.h) | Registers trees stored as commands (MOPPs) against all shapes. For two trees the agent searches the one with more command bytes, the first on a tie. Queries without an agent search the second |
| [physlib_mopp_cast.cpp](physlib_mopp_cast.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_mopp_cast.h) | Finds closest points with reversed bodies and sweeps shapes through MOPP trees |
| [physlib_mopp_swapped_overlap.cpp](physlib_mopp_swapped_overlap.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_mopp_swapped_overlap.h) | Reverses body order for overlap tests of trees and for all tests of transformed children |
| [physlib_mopp_swapped_queries.cpp](physlib_mopp_swapped_queries.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_mopp_swapped_queries.h) | Restores body order and contact directions after reversed MOPP queries |

### Shapes placed by a transform and swept shapes

| File | What it holds |
| --- | --- |
| [physlib_transform_registration.cpp](physlib_transform_registration.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_transform_registration.h) | Registers agents and queries for transformed shapes in both orders |
| [physlib_transform_agent.cpp](physlib_transform_agent.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_transform_agent.h) | Creates an agent and forwards queries to the transformed child |
| [physlib_transform_child_queries.cpp](physlib_transform_child_queries.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_transform_child_queries.h) | Places children in world coordinates for collision queries and filter updates |
| [physlib_transform_swapped_queries.cpp](physlib_transform_swapped_queries.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_transform_swapped_queries.h) | Reports overlaps and closest points with the transformed shape second |
| [physlib_transform_swapped_cast.cpp](physlib_transform_swapped_cast.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_transform_swapped_cast.h) | Reports sweep hits and initial contacts with the transformed shape second |
| [physlib_transform_agent_swapped_queries.cpp](physlib_transform_agent_swapped_queries.cpp) | Restores pair order for overlap and closest point results from transformed children |
| [physlib_transform_agent_swapped_cast.cpp](physlib_transform_agent_swapped_cast.cpp) | Reverses casts and restores hit positions and normals for transformed shapes |
| [physlib_transform_agent_swapped_contacts.cpp](physlib_transform_agent_swapped_contacts.cpp) | Reverses new contact normals when the transformed shape comes second |
| [physlib_transform_agent_swapped_filter.cpp](physlib_transform_agent_swapped_filter.cpp) | Updates filters when the transformed shape comes second |
| [physlib_transform_agent_cleanup.cpp](physlib_transform_agent_cleanup.cpp) | Releases the child agent before freeing its parent |
| [physlib_swept_pair_queries.cpp](physlib_swept_pair_queries.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_swept_pair_queries.h) | Registers swept pairs and updates contacts along fast bodies' paths |
| [physlib_swept_pair_create.cpp](physlib_swept_pair_create.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_swept_pair_create.h) | Creates an agent for one or two swept shapes |

### Bounding volumes and child wrappers

| File | What it holds |
| --- | --- |
| [physlib_bounding_volume_agents.h](../../../include/physics_library/compound_contacts/physlib_bounding_volume_agents.h) | Bounding volume agents, hit collectors and queries for either body order |
| [physlib_bounding_volume_agent.cpp](physlib_bounding_volume_agent.cpp) | Tests only outer bounds for penetration and checks enclosed shapes for other queries |
| [physlib_bounding_volume_registration.cpp](physlib_bounding_volume_registration.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_bounding_volume_registration.h) | Registers bounding volume tests for both body orders |
| [physlib_overlap_flag.cpp](physlib_overlap_flag.cpp) | Sets the collector's stop flag when a bounding volume overlaps another body |
| [physlib_wrapper_agents.h](../../../include/physics_library/compound_contacts/physlib_wrapper_agents.h) | Agents and queries for wrapped shapes in either pair position |
| [physlib_wrapped_child_agent.cpp](physlib_wrapped_child_agent.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_wrapped_child_agent.h) | Tests wrapped children for contacts, overlaps, closest points and sweeps |
| [physlib_wrapped_shape_queries.h](../../../include/physics_library/compound_contacts/physlib_wrapped_shape_queries.h) | Child records, parent links and nearest point collectors for wrapped shapes |

### Welding contacts of convex shapes

| File | What it holds |
| --- | --- |
| [physlib_convex_contact_welding.cpp](physlib_convex_contact_welding.cpp) | Combines contacts across convex parts and removes points hidden by other surfaces |
| [physlib_convex_welder_registration.cpp](physlib_convex_welder_registration.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_convex_welder_registration.h) | Registers contact welding for convex shapes and wrapped trees in both orders |
| [physlib_convex_welder_factory.cpp](physlib_convex_welder_factory.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_convex_welder_factory.h) | Creates an agent that filters hidden edge and vertex contacts on children |
| [physlib_reversed_welder_factory.cpp](physlib_reversed_welder_factory.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_reversed_welder_factory.h) | Creates a welding agent for a wrapped tree against a convex shape |
| [physlib_weld_contact_visibility.cpp](physlib_weld_contact_visibility.cpp) | Tests whether one contact hides another on a compound shape |
| [physlib_weld_contact_culling.cpp](physlib_weld_contact_culling.cpp) | Excludes edge and vertex contacts hidden by nearer contacts |
| [physlib_weld_entry.h](../../../include/physics_library/compound_contacts/physlib_weld_entry.h) | Candidate contact of one convex part and the tests that find and move hidden candidates |
| [welded_contact_entries.h](../../../include/physics_library/compound_contacts/welded_contact_entries.h) | Records for comparing possible contacts across convex parts of a shape |
| [physlib_weld_entry_append.cpp](physlib_weld_entry_append.cpp) | Reserves a contact record for each convex part tested |
| [physlib_weld_entry_copy.cpp](physlib_weld_entry_copy.cpp) | Copies contact geometry and flags while sharing the child shape and agent |
| [physlib_weld_array_release.cpp](physlib_weld_array_release.cpp) | Releases extra storage used for convex contact welding |
| [physlib_welded_contact_reversal.cpp](physlib_welded_contact_reversal.cpp) | Updates welded contacts and restores normals when body order reverses |
| [physlib_welder_casts.cpp](physlib_welder_casts.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_welder_casts.h) | Sweeps a body against eligible parts of a tree wrapped for welding |
| [physlib_welder_reverse_agent_cast.cpp](physlib_welder_reverse_agent_cast.cpp) | Reports sweep hits in caller order when the wrapped tree comes first |
| [physlib_welder_reverse_overlaps.cpp](physlib_welder_reverse_overlaps.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_welder_reverse_overlaps.h) | Reports overlapping pairs with the wrapped tree's part first |
| [physlib_welder_reverse_queries.cpp](physlib_welder_reverse_queries.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_welder_reverse_queries.h) | Restores contact positions and normals for reversed distance and sweep queries |
| [physlib_wrapper_child_queries.cpp](physlib_wrapper_child_queries.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_wrapper_child_queries.h) | Finds overlaps and closest points against children of a wrapped tree |
| [physlib_wrapper_proximity_filter.cpp](physlib_wrapper_proximity_filter.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_wrapper_proximity_filter.h) | Finds closest points and updates which child agents pass the filter |
| [physlib_reversed_wrapper_filter.cpp](physlib_reversed_wrapper_filter.cpp) | Updates child filters when the wrapped tree comes first |
| [physlib_welder_stack_buffers.cpp](physlib_welder_stack_buffers.cpp) | Supplies temporary child storage and tests overlaps and distances in reverse order |
| [physlib_weld_shape_arrays.h](../../../include/physics_library/compound_contacts/physlib_weld_shape_arrays.h) | Temporary child shape buffers used when welding contacts |
| [physlib_part_buffer_release.cpp](physlib_part_buffer_release.cpp) | Releases owned buffers used to build child shapes |

### Welding contacts of spheres

| File | What it holds |
| --- | --- |
| [physlib_sphere_contact_welding.cpp](physlib_sphere_contact_welding.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_sphere_contact_welding.h) | Keeps triangle face contacts and removes redundant sphere contacts along edges and corners |
| [physlib_triangle_contact_stack.cpp](physlib_triangle_contact_stack.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_triangle_contact_stack.h) | Holds a sphere's triangle contacts for a time, and tests a sphere against a wrapped tree |
| [physlib_sphere_welder_registration.cpp](physlib_sphere_welder_registration.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_sphere_welder_registration.h) | Registers sphere contact welding against wrapped collections in both orders |
| [physlib_sphere_weld_reversal.cpp](physlib_sphere_weld_reversal.cpp) | Restores contact normals when the collection comes before the sphere |
| [physlib_sphere_welder_agent_cast.cpp](physlib_sphere_welder_agent_cast.cpp) | Casts a sphere against a collection supplied first and restores hit orientation |
| [physlib_sphere_welder_reverse_penetrations.cpp](physlib_sphere_welder_reverse_penetrations.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_sphere_welder_reverse_penetrations.h) | Reports overlaps with the wrapped collection before the sphere |
| [physlib_sphere_welder_reverse_queries.cpp](physlib_sphere_welder_reverse_queries.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_sphere_welder_reverse_queries.h) | Returns closest points and cast hits in the original collection and sphere order |

### Sets of spheres

| File | What it holds |
| --- | --- |
| [physlib_multisphere_registration.cpp](physlib_multisphere_registration.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_multisphere_registration.h) | Registers default multisphere collision tests for every shape type in either order |
| [physlib_multisphere_agents.h](../../../include/physics_library/compound_contacts/physlib_multisphere_agents.h) | Multisphere agent creation, sweep settings and queries with reversed body order |
| [physlib_multisphere_agent_setup.cpp](physlib_multisphere_agent_setup.cpp) | Creates child agents and records the index of each accepted sphere |
| [physlib_multisphere_agent_contacts.cpp](physlib_multisphere_agent_contacts.cpp) | Collects contacts between individual spheres and the other shape |
| [physlib_multisphere_agent_distance.cpp](physlib_multisphere_agent_distance.cpp) | Finds closest points between each selected sphere and the other shape |
| [physlib_multisphere_agent_overlap.cpp](physlib_multisphere_agent_overlap.cpp) | Tests individual spheres for overlap until the collector requests a stop |
| [physlib_multisphere_agent_cast.cpp](physlib_multisphere_agent_cast.cpp) | Sweeps one sphere per stored entry, all with the first entry's agent |
| [physlib_multisphere_overlap.cpp](physlib_multisphere_overlap.cpp) | Tests each sphere for overlap without retaining an agent |
| [physlib_multisphere_distance.cpp](physlib_multisphere_distance.cpp) | Reports closest points against another body and identifies each sphere separately |
| [physlib_multisphere_cast.cpp](physlib_multisphere_cast.cpp) | Sweeps every sphere and reports starting contacts and path hits |
| [physlib_multisphere_swapped_agent.cpp](physlib_multisphere_swapped_agent.cpp) | Creates and releases multisphere agents and restores contact directions when spheres come second |
| [physlib_multisphere_swapped_queries.cpp](physlib_multisphere_swapped_queries.cpp) | Restores body order and contact directions for reversed multisphere queries and sweeps |
| [physlib_multisphere_query.h](../../../include/physics_library/compound_contacts/physlib_multisphere_query.h) | Sphere shapes, child agents and multisphere contact and distance queries |
| [physlib_multisphere_dispatch.h](../../../include/physics_library/compound_contacts/physlib_multisphere_dispatch.h) | Dispatch tables and multisphere overlap, distance and sweep queries |

### Sets of spheres against triangles

| File | What it holds |
| --- | --- |
| [physlib_multisphere_triangle_registration.cpp](physlib_multisphere_triangle_registration.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_multisphere_triangle_registration.h) | Registers collision tests for triangles and multispheres in either body order |
| [physlib_multisphere_triangle_creation.cpp](physlib_multisphere_triangle_creation.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_multisphere_triangle_creation.h) | Creates collision agents and prepares triangle geometry for repeated sphere distance tests |
| [physlib_multisphere_triangle_penetrations.cpp](physlib_multisphere_triangle_penetrations.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_multisphere_triangle_penetrations.h) | Reports the body pair once when any sphere penetrates the rounded triangle |
| [physlib_multisphere_triangle_query.cpp](physlib_multisphere_triangle_query.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_multisphere_triangle_query.h) | Reports nearby sphere contacts and signed distances from a rounded triangle without an agent |
| [physlib_multisphere_triangle_closest.cpp](physlib_multisphere_triangle_closest.cpp) | Finds the closest point on a rounded triangle for each sphere within tolerance |
| [physlib_multisphere_triangle_contacts.cpp](physlib_multisphere_triangle_contacts.cpp) | Updates sphere surface contacts while each sphere remains within tolerance of the triangle |
| [physlib_multisphere_triangle_cleanup.cpp](physlib_multisphere_triangle_cleanup.cpp) | Releases every active sphere contact before deleting the triangle collision agent |
| [physlib_triangle_multisphere_queries.cpp](physlib_triangle_multisphere_queries.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_triangle_multisphere_queries.h) | Reports the triangle first in overlapping pairs and moves closest points onto spheres |
| [physlib_triangle_multisphere_cast.cpp](physlib_triangle_multisphere_cast.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_triangle_multisphere_cast.h) | Reports closest points and sweep hits for a triangle against multiple spheres |
| [physlib_triangle_multisphere_contacts.cpp](physlib_triangle_multisphere_contacts.cpp) | Updates contacts for each sphere with normals pointing toward the triangle |
| [physlib_multisphere_triangle.h](../../../include/physics_library/compound_contacts/physlib_multisphere_triangle.h) | Multisphere and triangle agents with contact records for individual spheres |
| [physlib_multisphere_triangle_geometry.h](../../../include/physics_library/compound_contacts/physlib_multisphere_triangle_geometry.h) | Bodies, triangle corners and sphere centers as the tests of spheres against triangles read them |

### Sets of rays against convex shapes

| File | What it holds |
| --- | --- |
| [physlib_multiray_convex_registration.cpp](physlib_multiray_convex_registration.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_multiray_convex_registration.h) | Registers multiray and convex tests in both orders |
| [physlib_multiray_convex_creation.cpp](physlib_multiray_convex_creation.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_multiray_convex_creation.h) | Creates multiray agents and restores convex-first ordering for closest points |
| [physlib_multiray_convex_agent.cpp](physlib_multiray_convex_agent.cpp) | Prepares one contact per ray and reports no penetrations against convex shapes |
| [physlib_multiray_convex_queries.cpp](physlib_multiray_convex_queries.cpp) [.h](../../../include/physics_library/compound_contacts/physlib_multiray_convex_queries.h) | Finds ray hits and sweep contacts without retaining an agent |
| [physlib_multiray_convex_closest.cpp](physlib_multiray_convex_closest.cpp) | Reports where each ray hits a convex shape in world coordinates |
| [physlib_multiray_convex_contacts.cpp](physlib_multiray_convex_contacts.cpp) | Keeps a contact ID for each ray until that ray misses |
| [physlib_convex_multiray_contacts.cpp](physlib_convex_multiray_contacts.cpp) | Reverses contact normals when the convex shape comes first |
| [physlib_multiray_convex_cleanup.cpp](physlib_multiray_convex_cleanup.cpp) | Releases active ray contacts and deletes the agent |
| [physlib_multiray_agent_destruction.cpp](physlib_multiray_agent_destruction.cpp) | Destroys multiray agents and reverses casts when the convex shape comes first |
| [physlib_multiray_agents.h](../../../include/physics_library/compound_contacts/physlib_multiray_agents.h) | Multiray agents and individual ray contact records for either shape order |
| [physlib_multiray_agent_views.h](../../../include/physics_library/compound_contacts/physlib_multiray_agent_views.h) | Calls to report ray hits on convex shapes and release their contacts |

### Records and declarations

| File | What it holds |
| --- | --- |
| [physlib_reversed_collectors.h](../../../include/physics_library/compound_contacts/physlib_reversed_collectors.h) | Alternate names for the pair and point collectors in `physlib_flip_collectors.h` |
| [physlib_reversed_cast.h](../../../include/physics_library/compound_contacts/physlib_reversed_cast.h) | Cast queries that reverse travel when the shapes swap places |
