# Collision shapes

A collision shape is the simple solid that the physics tests in place of the visible model: a sphere, a box, a
hull around some points, or a tree over the surfaces of the level. A body has at most one shape, but a shape can be made
of others. This folder has the shapes themselves. The tests that compare two of them are in
[contacts](../contacts/README.md) and [compound_contacts](../compound_contacts/README.md).

## How it works

1. **Every shape answers the same questions.**
   [shape_query_base.h](../../../include/physics_library/shapes/shape_query_base.h) lists them: its type (`shape_kind`),
   the box around it (`get_bounds`), an upper bound on how far it goes in a direction (`reach`) and where a ray hits it (`cast_ray`,
   `collect_hit`). The first quick search for bodies that may touch needs just the box. The type chooses the test for a
   pair.

2. **Convex shapes** have no dents. A sphere, capsule, box, triangle or convex hull is a few vertices with a radius
   around them: a sphere has one vertex, a capsule two. The contact search asks them for the vertex farthest along
   a direction (`get_support`), which
   [`physlib_hull_get_support_vertex`](physlib_hull_support_vertices.cpp) finds for a hull.

3. **Collections** hold many child shapes. A *shape key* is the number that names a child within its parent.
   [`child_count`](physlib_shape_collection_count.cpp) walks from key to key until it gets -1. A list has its
   children in memory. The level's collection takes a key and builds the child it names in
   [`make_shape`](../../physics/physlib_bsp_surface_shapes.cpp).

4. **Trees** find the children near a place. A tree is a stream of byte commands that split space into cells.
   [`physlib_tree_query_bounds`](physlib_surface_tree_queries.cpp) follows only the branches that a box can touch and
   collects the keys at their ends. The source calls such a tree a MOPP. The renderer finds visible geometry with them
   too. [physlib_tree_commands.h](../../../include/physics_library/shapes/physlib_tree_commands.h) explains the commands.

5. **Wrappers** stand around other shapes. A transform shape moves and turns its child. A paired shape has two
   children, and the first is a quick screen for the second. Against a convex shape, a child wrapper around a tree
   selects the tests that clean up contacts where two parts meet. A swept shape's
   [`get_bounds`](physlib_swept_shape_bounds.cpp) extends the box by one step of its owner's linear motion if the owner
   belongs to a world. Contact tests extend the shape along that motion only above the speed threshold and when the body
   may sweep. Rays test the child at its original position.

6. **Where shapes come from.** When a map loads, [`physics_model_construct_shapes`](../../physics/physics_model_shapes.cpp)
   makes the shapes in the physics models usable where they lie, in the map's data.
   [`physlib_bsp_create_fixed_body`](../../physics/physlib_bsp_rigid_body.cpp) builds the shape of the level. Other shapes are
   built during play from a *description*, a record with the settings of one shape. Most kinds have a type record with
   callbacks that set the defaults, create a shape and copy its settings back.

## Where to start

- [convex_shape_queries.h](../../../include/physics_library/shapes/convex_shape_queries.h) explains what the contact search
  asks of a convex shape.
- [physlib_box_support_vertices.cpp](physlib_box_support_vertices.cpp) and
  [physlib_box_raycast.cpp](physlib_box_raycast.cpp) show the answers for a box.
- [physlib_surface_tree_raycast.cpp](physlib_surface_tree_raycast.cpp) shows how a ray finds a child of a tree.
- [physlib_shape_type_names.h](../../../include/physics_library/shapes/physlib_shape_type_names.h) lists the types of
  shape.
- [physlib_component_shape_sweeps.cpp](../../physics/physlib_component_shape_sweeps.cpp) decides which bodies get swept
  shapes.
- [Rigid bodies and joints](../../../docs/notes/joints.md) tells how model bodies become rigid bodies.

## The files

### What every shape has

| File | What it holds |
| --- | --- |
| [physlib_shape_type_names.cpp](physlib_shape_type_names.cpp) [.h](../../../include/physics_library/shapes/physlib_shape_type_names.h) | Supplies shape type names for diagnostic messages |
| [shape_query_base.h](../../../include/physics_library/shapes/shape_query_base.h) | Base shape and ray records with bounds, reach and ray tests |
| [physlib_shape_base.h](../../../include/physics_library/shapes/physlib_shape_base.h) | Base shapes with user values and rounded shapes with radii |
| [physlib_shape_user_value.cpp](physlib_shape_user_value.cpp) [.h](../../../include/physics_library/shapes/physlib_shape_user_value.h) | Defines the base shape type and reads and writes its user value |
| [physlib_shape_user_value_import.cpp](physlib_shape_user_value_import.cpp) [.h](../../../include/physics_library/shapes/physlib_shape_user_value_import.h) | Applies a description's user value to an existing shape |
| [shape_user_value.h](../../../include/physics_library/shapes/shape_user_value.h) | Shape record and calls to read and write its user value |
| [physlib_shape_descriptions.h](../../../include/physics_library/shapes/physlib_shape_descriptions.h) | Settings that all descriptions share and the speed settings of a swept shape |
| [physlib_shape_description_fields.cpp](physlib_shape_description_fields.cpp) | Copies a shape's user value with its radius or child, and clears both |
| [physlib_shape_export.h](../../../include/physics_library/shapes/physlib_shape_export.h) | Copies a shape's user value and its radius or child into a description |
| [allocated_shape_queries.h](../../../include/physics_library/shapes/allocated_shape_queries.h) | Shape constructor that sets the user value and initial reference count |
| [physlib_tag_shape_queries.h](../../../include/physics_library/shapes/physlib_tag_shape_queries.h) | Library queries that the spheres, capsules and transforms in the map's data call |
| [physlib_shape_method_bodies.h](../../../include/physics_library/shapes/physlib_shape_method_bodies.h) | Macros that send queries about shapes made at run time to the map's classes (PC version only) |

### Bounds, reach and ray hits

| File | What it holds |
| --- | --- |
| [physlib_point_array_bounds.cpp](physlib_point_array_bounds.cpp) [.h](../../../include/physics_library/shapes/physlib_point_array_bounds.h) | Finds the smallest axis-aligned box enclosing a set of points |
| [physlib_box_bounds.cpp](physlib_box_bounds.cpp) [.h](../../../include/physics_library/shapes/physlib_box_bounds.h) | Finds the axis-aligned bounds of a transformed box with an extra margin |
| [physlib_shape_bounds_reach.cpp](physlib_shape_bounds_reach.cpp) | Estimates a shape's reach in a direction from its bounding box |
| [shape_bounds_projection.h](../../../include/physics_library/shapes/shape_bounds_projection.h) | Bounds query and directional reach from the farthest box corner |
| [physlib_shape_hit_report.cpp](physlib_shape_hit_report.cpp) [.h](../../../include/physics_library/shapes/physlib_shape_hit_report.h) | Reports a ray hit with its shape key and world surface normal |
| [physlib_query_node_chain.cpp](physlib_query_node_chain.cpp) | Follows a collision hit's parent shapes to the root body |
| [query_node.cpp](query_node.cpp) [.h](../../../include/physics_library/shapes/query_node.h) | Finds a hit shape's parent or a tree shape's child collection |

### Convex shapes in general

| File | What it holds |
| --- | --- |
| [convex_shape_queries.h](../../../include/physics_library/shapes/convex_shape_queries.h) | Convex shape interfaces for bounds, farthest vertices and ray hits |
| [physlib_shape_vertex_layout.h](../../../include/physics_library/shapes/physlib_shape_vertex_layout.h) | How many vertices a convex shape has and who stores them |
| [physlib_convex_reach.cpp](physlib_convex_reach.cpp) | Measures how far a rounded convex shape extends in a direction |
| [physlib_convex_vertex_gather.cpp](physlib_convex_vertex_gather.cpp) | Retrieves convex vertices and forwards extent and ray queries |
| [physlib_rounded_shape_types.cpp](physlib_rounded_shape_types.cpp) [.h](../../../include/physics_library/shapes/physlib_rounded_shape_types.h) | Defines the common parent type for rounded shapes and multispheres |
| [physlib_convex_description_defaults.cpp](physlib_convex_description_defaults.cpp) | Sets the default user value of a convex shape to zero |
| [physlib_radius_description_defaults.cpp](physlib_radius_description_defaults.cpp) | Sets the default radius of convex shape descriptions to 0.05 |

### Spheres

| File | What it holds |
| --- | --- |
| [physlib_sphere_shape.cpp](physlib_sphere_shape.cpp) | Builds temporary query spheres that use the stored sphere's collision routines |
| [physlib_allocated_sphere.cpp](physlib_allocated_sphere.cpp) [.h](../../../include/physics_library/shapes/physlib_allocated_sphere.h) | Builds a heap sphere from a user value and radius |
| [physlib_sphere_vertices.cpp](physlib_sphere_vertices.cpp) | Calculates bounds and returns the center for every direction |
| [physlib_sphere_center_vertex.cpp](physlib_sphere_center_vertex.cpp) | Returns a sphere's center and radius as its single vertex |
| [physlib_sphere_ray_cast.cpp](physlib_sphere_ray_cast.cpp) | Finds where a ray enters a sphere and returns the outward normal |
| [physlib_sphere_cast.h](../../../include/physics_library/shapes/physlib_sphere_cast.h) | Ray segments, hit records and the test for entry into a sphere |
| [physlib_sphere_type.cpp](physlib_sphere_type.cpp) | Defines the sphere type and its creation and description callbacks |
| [physlib_sphere_type_defaults.cpp](physlib_sphere_type_defaults.cpp) [.h](../../../include/physics_library/shapes/physlib_sphere_type_defaults.h) | Sets the default radius and user value for a sphere description |
| [physlib_sphere_type_create.cpp](physlib_sphere_type_create.cpp) [.h](../../../include/physics_library/shapes/physlib_sphere_type_create.h) | Creates a sphere with the specified radius and user value |
| [physlib_sphere_copy_description.cpp](physlib_sphere_copy_description.cpp) | Copies a sphere's user value and radius into its description |
| [physlib_sphere_export.cpp](physlib_sphere_export.cpp) [.h](../../../include/physics_library/shapes/physlib_sphere_export.h) | Exports the sphere description through its type callback |

### Capsules

| File | What it holds |
| --- | --- |
| [physlib_allocated_capsule.cpp](physlib_allocated_capsule.cpp) [.h](../../../include/physics_library/shapes/physlib_allocated_capsule.h) | Builds a capsule from two endpoints and a radius |
| [physlib_temporary_capsule.cpp](physlib_temporary_capsule.cpp) | Builds a temporary capsule and supplies its collision queries |
| [physlib_capsule_ends.cpp](physlib_capsule_ends.cpp) | Sets capsule endpoints and finds the end farthest along a direction |
| [physlib_capsule_bounds.cpp](physlib_capsule_bounds.cpp) | Finds world bounds including the capsule radius and collision tolerance |
| [physlib_capsule_vertex_layout.cpp](physlib_capsule_vertex_layout.cpp) | Reports the number and spacing of capsule endpoints |
| [physlib_capsule_ray_cast.cpp](physlib_capsule_ray_cast.cpp) | Finds where a ray enters a capsule's side or rounded ends |
| [physlib_capsule_cast_note.cpp](physlib_capsule_cast_note.cpp) | Holds no code and points to the ray test in `physlib_capsule_ray_cast.cpp` |
| [physlib_capsule_type.cpp](physlib_capsule_type.cpp) | Defines the capsule type and its description callbacks |
| [physlib_capsule_type_defaults.cpp](physlib_capsule_type_defaults.cpp) [.h](../../../include/physics_library/shapes/physlib_capsule_type_defaults.h) | Sets the default capsule radius and endpoints along the X axis |
| [physlib_capsule_type_create.cpp](physlib_capsule_type_create.cpp) [.h](../../../include/physics_library/shapes/physlib_capsule_type_create.h) | Creates a capsule from its description |
| [physlib_capsule_copy_description.cpp](physlib_capsule_copy_description.cpp) | Copies a capsule's user value, radius and endpoints into a reusable description |
| [physlib_capsule_type_get_description.cpp](physlib_capsule_type_get_description.cpp) [.h](../../../include/physics_library/shapes/physlib_capsule_type_get_description.h) | Reads capsule settings through the type callback |
| [physlib_capsule_type_set_description.cpp](physlib_capsule_type_set_description.cpp) [.h](../../../include/physics_library/shapes/physlib_capsule_type_set_description.h) | Updates a capsule's ends and user value but not its own radius |
| [physlib_capsule_description.h](../../../include/physics_library/shapes/physlib_capsule_description.h) | Settings of a capsule and the calls that copy them out of a shape or apply them |

### Boxes

| File | What it holds |
| --- | --- |
| [box_shape.h](../../../include/physics_library/shapes/box_shape.h) | Convex box and calls for bounds, corners, support points and ray tests |
| [physlib_box_shape_construction.cpp](physlib_box_shape_construction.cpp) | Builds rounded boxes and supplies their collision queries |
| [physlib_box_shape_factory.cpp](physlib_box_shape_factory.cpp) [.h](../../../include/physics_library/shapes/physlib_box_shape_factory.h) | Creates a box from its half extents and rounding radius |
| [allocated_primitive_shapes.h](../../../include/physics_library/shapes/allocated_primitive_shapes.h) | A box and a set of spheres made at run time, with bounds and ray tests |
| [physlib_box_transformed_bounds.cpp](physlib_box_transformed_bounds.cpp) [.h](../../../include/physics_library/shapes/physlib_box_transformed_bounds.h) | Finds world bounds for a rotated box with an extra margin |
| [physlib_box_support_vertices.cpp](physlib_box_support_vertices.cpp) | Finds box bounds, corners and the corner farthest along a direction |
| [physlib_box_corners.h](../../../include/physics_library/shapes/physlib_box_corners.h) | Coordinate signs for all eight corners of a box |
| [physlib_box_vertex_layout.cpp](physlib_box_vertex_layout.cpp) | Describes the eight vertices and forwards ray tests to the box |
| [physlib_box_raycast.cpp](physlib_box_raycast.cpp) | Clips a ray against box faces, ignoring the rounding radius |
| [physlib_box_shape_type.cpp](physlib_box_shape_type.cpp) | Defines the box type and its available operations |
| [physlib_box_description_defaults.cpp](physlib_box_description_defaults.cpp) [.h](../../../include/physics_library/shapes/physlib_box_description_defaults.h) | Sets unit half extents and the default rounding radius |
| [physlib_box_description_fields.cpp](physlib_box_description_fields.cpp) | Copies the user value, rounding radius and half extents into a description |
| [physlib_box_description_export.cpp](physlib_box_description_export.cpp) [.h](../../../include/physics_library/shapes/physlib_box_description_export.h) | Reads back box settings through the type descriptor |
| [physlib_box_description.h](../../../include/physics_library/shapes/physlib_box_description.h) | Settings of a box and the call that copies them out of a shape |

### Triangles

| File | What it holds |
| --- | --- |
| [triangle_shape.h](../../../include/physics_library/shapes/triangle_shape.h) | Triangle vertices and calls for bounds, ray tests and farthest corners |
| [physlib_triangle_creation.cpp](physlib_triangle_creation.cpp) [.h](../../../include/physics_library/shapes/physlib_triangle_creation.h) | Builds triangle shapes from three corners, a radius and a user value |
| [physlib_triangle_raycast.cpp](physlib_triangle_raycast.cpp) | Tests both sides of the triangle while ignoring its collision radius |
| [physlib_triangle_support_vertex.cpp](physlib_triangle_support_vertex.cpp) | Finds the triangle corner farthest along a direction |
| [physlib_triangle_vertex_copy.cpp](physlib_triangle_vertex_copy.cpp) | Copies the three local corners and their collision radius |
| [physlib_triangle_vertex_layout.cpp](physlib_triangle_vertex_layout.cpp) | Reports the number and spacing of triangle vertices |
| [physlib_triangle_description_bounds.cpp](physlib_triangle_description_bounds.cpp) | Exports triangle settings and calculates bounds around the transformed corners |
| [physlib_triangle_type.cpp](physlib_triangle_type.cpp) | Defines the shared type description for triangles |
| [physlib_triangle_export.cpp](physlib_triangle_export.cpp) [.h](../../../include/physics_library/shapes/physlib_triangle_export.h) | Copies a triangle's vertices, radius and user value into a description |

### Convex hulls

| File | What it holds |
| --- | --- |
| [convex_hull_shape.h](../../../include/physics_library/shapes/convex_hull_shape.h) | Hull vertices, face planes and calls for bounds and ray tests |
| [allocated_hull_shape.h](../../../include/physics_library/shapes/allocated_hull_shape.h) | Heap hull storage, inline vertex blocks and allocation for copied face planes |
| [physlib_convex_hull_construction.cpp](physlib_convex_hull_construction.cpp) | Packs hull vertices into blocks, stores planes and calculates bounds |
| [physlib_convex_hull_factory.cpp](physlib_convex_hull_factory.cpp) [.h](../../../include/physics_library/shapes/physlib_convex_hull_factory.h) | Creates a hull with its own copies of the points and planes |
| [physlib_hull_transformed_bounds.cpp](physlib_hull_transformed_bounds.cpp) | Computes transformed hull bounds including radius and collision tolerance |
| [physlib_hull_ray_and_vertices.cpp](physlib_hull_ray_and_vertices.cpp) | Tests rays against hull planes and returns vertex positions |
| [physlib_hull_support_vertices.cpp](physlib_hull_support_vertices.cpp) | Searches packed coordinate blocks for extreme vertices and unpacks selected vertices |
| [physlib_hull_vertex_queries.h](../../../include/physics_library/shapes/physlib_hull_vertex_queries.h) | Hull vertices in blocks of four, with queries for the farthest vertex or for numbered ones |
| [physlib_hull_vertex_access.cpp](physlib_hull_vertex_access.cpp) | Reads the first vertex directly and forwards support and index queries |
| [physlib_hull_vertex_layout.cpp](physlib_hull_vertex_layout.cpp) | Reports vertex counts and spacing for hulls and boxes |
| [physlib_convex_hull_type.cpp](physlib_convex_hull_type.cpp) | Registers convex hulls as rounded shapes with their own callbacks |
| [physlib_hull_description_defaults.cpp](physlib_hull_description_defaults.cpp) [.h](../../../include/physics_library/shapes/physlib_hull_description_defaults.h) | Creates an empty hull description with the default convex radius |
| [physlib_hull_description_export.cpp](physlib_hull_description_export.cpp) | Copies hull vertices, planes, radius and user data into a description |
| [physlib_hull_export.cpp](physlib_hull_export.cpp) [.h](../../../include/physics_library/shapes/physlib_hull_export.h) | Supplies a hull description to the physics type system |
| [physlib_hull_description_cleanup.cpp](physlib_hull_description_cleanup.cpp) [.h](../../../include/physics_library/shapes/physlib_hull_description_cleanup.h) | Frees vertex and plane arrays owned by a hull description |
| [physlib_convex_hull_disposal.cpp](physlib_convex_hull_disposal.cpp) | Only the addresses of the hull's destructors |
| [physlib_hull_block_release.cpp](physlib_hull_block_release.cpp) | Frees vertex blocks owned by a convex hull |
| [physlib_hull_plane_storage_release.cpp](physlib_hull_plane_storage_release.cpp) | Frees copied face planes owned by a convex hull |

### Sets of spheres and of rays

| File | What it holds |
| --- | --- |
| [sphere_set_shape.h](../../../include/physics_library/shapes/sphere_set_shape.h) | Shape combining up to eight spheres, with bounds and ray queries |
| [physlib_multisphere_construction.cpp](physlib_multisphere_construction.cpp) | Builds a shape from sphere centers and radii and supplies its queries |
| [physlib_multisphere_factory.cpp](physlib_multisphere_factory.cpp) [.h](../../../include/physics_library/shapes/physlib_multisphere_factory.h) | Allocates a shape with its own copy of the supplied spheres |
| [physlib_multisphere_bounds.cpp](physlib_multisphere_bounds.cpp) | Encloses every transformed sphere in one box with the requested margin |
| [physlib_multisphere_layout.cpp](physlib_multisphere_layout.cpp) | Describes sphere storage and measures the shape's reach in a direction |
| [physlib_shape_vertex_storage.cpp](physlib_shape_vertex_storage.cpp) | Returns a capsule's ends or a sphere set's centers and radii |
| [physlib_multisphere_raycast.cpp](physlib_multisphere_raycast.cpp) | Finds the first sphere a ray enters and its surface normal |
| [physlib_multisphere_type.cpp](physlib_multisphere_type.cpp) | Describes the sphere array in the creation data shared by multisphere shapes |
| [physlib_multisphere_defaults.cpp](physlib_multisphere_defaults.cpp) [.h](../../../include/physics_library/shapes/physlib_multisphere_defaults.h) | Starts a multisphere description with no spheres and zero user value |
| [physlib_multisphere_vector_copy.cpp](physlib_multisphere_vector_copy.cpp) | Copies the user value and appends sphere centers and radii to a description |
| [physlib_multisphere_description_export.cpp](physlib_multisphere_description_export.cpp) [.h](../../../include/physics_library/shapes/physlib_multisphere_description_export.h) | Routes the type system's export callback to the sphere array copier |
| [physlib_multisphere_description_cleanup.cpp](physlib_multisphere_description_cleanup.cpp) [.h](../../../include/physics_library/shapes/physlib_multisphere_description_cleanup.h) | Releases owned sphere storage when the type system discards a description |
| [physlib_multisphere_array_release.cpp](physlib_multisphere_array_release.cpp) | Frees sphere storage owned by a multisphere description |
| [physlib_multiray_shape.h](../../../include/physics_library/shapes/physlib_multiray_shape.h) | Shape made of line segments, with the input and result of the cast of one segment |
| [physlib_multisphere_hit_collection.cpp](physlib_multisphere_hit_collection.cpp) | Reports the nearest ray hit with its sphere index and world normal |

### Collections and lists of shapes

| File | What it holds |
| --- | --- |
| [physlib_shape_collection.h](../../../include/physics_library/shapes/physlib_shape_collection.h) | Shape collections, child keys, bounding boxes and ray queries |
| [physlib_shape_collection_queries.cpp](physlib_shape_collection_queries.cpp) | Combines child bounds and projections and collects ray hits from accepted children |
| [physlib_shape_collection_raycast.cpp](physlib_shape_collection_raycast.cpp) | Tests accepted children and records the key of the child hit |
| [physlib_shape_collection_count.cpp](physlib_shape_collection_count.cpp) | Counts child shapes by following their keys |
| [physlib_shape_collection_descriptor.cpp](physlib_shape_collection_descriptor.cpp) [.h](../../../include/physics_library/shapes/physlib_shape_collection_descriptor.h) | Links the collection type to the base collision shape type |
| [physics_shape_list.h](../../../include/physics_library/shapes/physics_shape_list.h) | Compound shapes and calls to query children with individual filters |
| [physlib_shape_list_construction.cpp](physlib_shape_list_construction.cpp) | Builds a list from the children in an array or a description |
| [physlib_shape_list_factory.cpp](physlib_shape_list_factory.cpp) [.h](../../../include/physics_library/shapes/physlib_shape_list_factory.h) | Creates a shape list from its described children and filters |
| [physlib_shape_list_bounds.cpp](physlib_shape_list_bounds.cpp) | Starts with the first child's box and expands it around the remaining children |
| [physlib_shape_list_iteration.cpp](physlib_shape_list_iteration.cpp) | Advances through child keys and returns each child's filter |
| [physlib_shape_list_child_lookup.cpp](physlib_shape_list_child_lookup.cpp) | Returns the stored child without using the caller's temporary shape buffer |
| [physlib_shape_list_indexing.cpp](physlib_shape_list_indexing.cpp) | Reads a child pointer directly by list index |
| [physlib_shape_list_type.cpp](physlib_shape_list_type.cpp) | Defines the list type and callbacks for reading and writing settings |
| [physlib_shape_list_defaults.cpp](physlib_shape_list_defaults.cpp) [.h](../../../include/physics_library/shapes/physlib_shape_list_defaults.h) | Starts a list description with empty child and filter arrays |
| [physlib_shape_list_transfer.cpp](physlib_shape_list_transfer.cpp) | Imports and exports child shapes and their filters |
| [physlib_shape_list_export.cpp](physlib_shape_list_export.cpp) [.h](../../../include/physics_library/shapes/physlib_shape_list_export.h) | Routes the type system's export callback to the list's entry copier |
| [physlib_shape_list_import.cpp](physlib_shape_list_import.cpp) [.h](../../../include/physics_library/shapes/physlib_shape_list_import.h) | Routes the description callback to the existing list's filter update |
| [physlib_shape_list_settings.cpp](physlib_shape_list_settings.cpp) | Always updates user data and replaces filters only with one per child |
| [physlib_shape_list_description_cleanup.cpp](physlib_shape_list_description_cleanup.cpp) [.h](../../../include/physics_library/shapes/physlib_shape_list_description_cleanup.h) | Releases child and filter arrays owned by a list description |
| [physlib_shape_list_destruction.cpp](physlib_shape_list_destruction.cpp) | Releases references to every child when a shape list dies |

### Trees that find child shapes

| File | What it holds |
| --- | --- |
| [physlib_tree_shape.h](../../../include/physics_library/shapes/physlib_tree_shape.h) | Tree shapes, child collections, bounds queries, ray casts and volume searches |
| [physlib_tree_shape_construct.cpp](physlib_tree_shape_construct.cpp) | Builds a tree shape that retains its child collection and search tree |
| [physlib_tree_shape_bounds.cpp](physlib_tree_shape_bounds.cpp) | Finds the entire child collection's bounds in the requested frame |
| [physlib_tree_shape_key_queries.cpp](physlib_tree_shape_key_queries.cpp) [.h](../../../include/physics_library/shapes/physlib_tree_shape_key_queries.h) | Finds candidate child keys for spheres and boxes overlapping a tree |
| [physlib_surface_tree_queries.cpp](physlib_surface_tree_queries.cpp) | Finds candidate surfaces within boxes and spheres and retains shared trees |
| [physlib_tree_shape_ray_cast.cpp](physlib_tree_shape_ray_cast.cpp) | Starts a ray cast through a tree, for one hit or for a callback |
| [physlib_surface_tree_raycast.cpp](physlib_surface_tree_raycast.cpp) | Walks a surface tree along a ray and reports each hit or the last one |
| [physlib_tree_ray_cast_construct.cpp](physlib_tree_ray_cast_construct.cpp) | Starts a tree ray cast without a leaf filter |
| [physlib_shape_reference_descriptor.cpp](physlib_shape_reference_descriptor.cpp) [.h](../../../include/physics_library/shapes/physlib_shape_reference_descriptor.h) | Links the tree's child collection description to the base shape type |
| [physlib_tree_shape_creation.cpp](physlib_tree_shape_creation.cpp) [.h](../../../include/physics_library/shapes/physlib_tree_shape_creation.h) | Prepares empty tree descriptions and creates shapes from completed descriptions |
| [physlib_tree_shape_copy_description.cpp](physlib_tree_shape_copy_description.cpp) | Copies the user value, child collection and search tree into a description |
| [physlib_tree_shape_export.cpp](physlib_tree_shape_export.cpp) [.h](../../../include/physics_library/shapes/physlib_tree_shape_export.h) | Exports tree shape settings through the type callback |
| [physlib_tree_shape_release.cpp](physlib_tree_shape_release.cpp) | Releases the search tree when its shape dies |
| [physlib_counted_tree.h](../../../include/physics_library/shapes/physlib_counted_tree.h) | Search tree that several shapes share, with its size and reference count |
| [physlib_surface_tree_release.cpp](physlib_surface_tree_release.cpp) | Frees a shared surface tree when its last reference disappears |

### Tree commands, box sweeps and the visibility tree

| File | What it holds |
| --- | --- |
| [physlib_tree_commands.h](../../../include/physics_library/shapes/physlib_tree_commands.h) | The byte commands of a search tree: splits, jumps, key changes and leaves |
| [physlib_grid_sweep_setup.cpp](physlib_grid_sweep_setup.cpp) | Prepares a moving box's path and dimensions for a tree search |
| [physlib_grid_sweep_traversal.cpp](physlib_grid_sweep_traversal.cpp) | Walks tree commands to find and test shapes along a moving box's path |
| [physlib_grid_sweep.h](../../../include/physics_library/shapes/physlib_grid_sweep.h) | State of a box that moves along a path through the cells of a tree |
| [physlib_tree_visibility.cpp](physlib_tree_visibility.cpp) [.h](../../../include/physics_library/shapes/physlib_tree_visibility.h) | Collects the pieces of a geometry that a sphere or some planes may touch, for the renderer |
| [physlib_bounds_tree_volume_queries.cpp](physlib_bounds_tree_volume_queries.cpp) | Tests geometry boxes against a sphere or a volume bounded by planes |
| [physlib_tree_leaf_walks.cpp](physlib_tree_leaf_walks.cpp) | Finds the first and the last leaf of a branch in the renderer's visibility tree |

### Shapes placed by a transform

| File | What it holds |
| --- | --- |
| [child_transform.h](../../../include/physics_library/shapes/child_transform.h) | Child placement and calls for bounds, reach and ray tests |
| [physlib_transform_shape.h](../../../include/physics_library/shapes/physlib_transform_shape.h) | Transform shape that is built from a description and keeps a reference to its child |
| [physlib_transform_shape_construct.cpp](physlib_transform_shape_construct.cpp) | Retains a child shape and copies its local placement |
| [physlib_transform_shape_bounds.cpp](physlib_transform_shape_bounds.cpp) | Exports the child's placement and computes bounds in the caller's frame |
| [physlib_transform_shape_reach_and_casts.cpp](physlib_transform_shape_reach_and_casts.cpp) | Finds the child's reach and reports ray hits in the caller's frame |
| [physlib_transform_shape_kind.cpp](physlib_transform_shape_kind.cpp) | Identifies transformed shapes for collision dispatch |
| [physlib_transform_shape_type.cpp](physlib_transform_shape_type.cpp) | Defines the transformed shape type and its settings callbacks |
| [physlib_transform_type_create.cpp](physlib_transform_type_create.cpp) [.h](../../../include/physics_library/shapes/physlib_transform_type_create.h) | Creates transformed shapes and sets the default placement |
| [physlib_transform_type_get_description.cpp](physlib_transform_type_get_description.cpp) [.h](../../../include/physics_library/shapes/physlib_transform_type_get_description.h) | Copies the user value, child and placement into a description |
| [physlib_transform_shape_release.cpp](physlib_transform_shape_release.cpp) | Releases the transformed child and destroys it after its last reference |
| [child_transform_placement.h](../../../include/physics_library/shapes/child_transform_placement.h) | Short views of a placed child and a shape list |
| [child_transform_sizes.h](../../../include/physics_library/shapes/child_transform_sizes.h) | Sizes and allocation tags of the blocks for a placed child and a shape list |

### Pairs of shapes and child wrappers

| File | What it holds |
| --- | --- |
| [paired_shape.h](../../../include/physics_library/shapes/paired_shape.h) | Shape with separate children for bounds and detailed collision tests |
| [physlib_paired_shape_construction.cpp](physlib_paired_shape_construction.cpp) | Builds a paired shape and retains both child shapes |
| [physlib_paired_shape_kind.cpp](physlib_paired_shape_kind.cpp) | Identifies paired shapes for bounding volume tests before detailed contact checks |
| [physlib_paired_shape_type.cpp](physlib_paired_shape_type.cpp) | The paired shape's type and bounds, and the base shape's type descriptor and reach |
| [physlib_paired_shape_rays.cpp](physlib_paired_shape_rays.cpp) | Directs ray tests and hit collection to the second child shape |
| [physlib_paired_shape_description.cpp](physlib_paired_shape_description.cpp) [.h](../../../include/physics_library/shapes/physlib_paired_shape_description.h) | Creates an empty description or copies a paired shape's children and user value |
| [physlib_paired_shape_factory.cpp](physlib_paired_shape_factory.cpp) | Supplies the type system's allocation callback for paired shapes |
| [physlib_paired_shape_export.cpp](physlib_paired_shape_export.cpp) [.h](../../../include/physics_library/shapes/physlib_paired_shape_export.h) | Exports a paired shape's user value and children through its type descriptor |
| [physlib_child_shape_wrapper.cpp](physlib_child_shape_wrapper.cpp) | Uses the child's bounds and releases the child when the wrapper dies |
| [physlib_child_wrapper_factory.cpp](physlib_child_wrapper_factory.cpp) | Creates a wrapper that retains its child |
| [physlib_child_wrapper_rays.cpp](physlib_child_wrapper_rays.cpp) | Tests rays against the child and reports hits within the wrapper |
| [physlib_child_wrapper_descriptor.cpp](physlib_child_wrapper_descriptor.cpp) | Defines the type and description callbacks for a wrapper with one child |
| [physlib_child_wrapper_defaults.cpp](physlib_child_wrapper_defaults.cpp) [.h](../../../include/physics_library/shapes/physlib_child_wrapper_defaults.h) | Starts a wrapper description with no child and zero user value |
| [physlib_child_wrapper_export.cpp](physlib_child_wrapper_export.cpp) [.h](../../../include/physics_library/shapes/physlib_child_wrapper_export.h) | Copies the wrapper's user value and child into its description |

### Shapes extended along the motion of a body

| File | What it holds |
| --- | --- |
| [physlib_swept_shape.h](../../../include/physics_library/shapes/physlib_swept_shape.h) | Swept convex shapes, speed settings, bounds and collision queries |
| [physlib_swept_shape_from_child.cpp](physlib_swept_shape_from_child.cpp) | Builds a swept shape from a child, owning body and speed threshold |
| [physlib_swept_shape_bounds.cpp](physlib_swept_shape_bounds.cpp) | Extends child bounds by one step's motion when the owner belongs to a world |
| [physlib_swept_shape_support.cpp](physlib_swept_shape_support.cpp) | Finds the farthest vertex along a direction and retrieves displaced vertices |
| [physlib_swept_shape_first_vertex.cpp](physlib_swept_shape_first_vertex.cpp) | Returns the child's first vertex at the start of the sweep |
| [physlib_swept_shape_vertices.cpp](physlib_swept_shape_vertices.cpp) | Returns the child's vertex list and layout unchanged |
| [physlib_swept_shape_ray_queries.cpp](physlib_swept_shape_ray_queries.cpp) | Tests rays against the child at its original position |
| [physlib_swept_shape_type.cpp](physlib_swept_shape_type.cpp) | Defines the shared type description for swept convex shapes |
| [physlib_swept_shape_defaults.cpp](physlib_swept_shape_defaults.cpp) [.h](../../../include/physics_library/shapes/physlib_swept_shape_defaults.h) | Sets default sweep speeds and leaves the child unspecified |
| [physlib_swept_shape_create.cpp](physlib_swept_shape_create.cpp) [.h](../../../include/physics_library/shapes/physlib_swept_shape_create.h) | Sets default speeds, creates swept shapes and exports their settings |
| [physlib_swept_shape_from_settings.cpp](physlib_swept_shape_from_settings.cpp) | Builds a swept shape from settings using the child's radius |
| [physlib_swept_shape_configure.cpp](physlib_swept_shape_configure.cpp) [.h](../../../include/physics_library/shapes/physlib_swept_shape_configure.h) | Applies new speed settings and user data through the type callback |
| [physlib_swept_shape_settings.cpp](physlib_swept_shape_settings.cpp) | Updates sweep speed limits and user data while preserving the child |
| [physlib_swept_shape_export.cpp](physlib_swept_shape_export.cpp) | Copies the child, radius, user data and sweep speeds into a description |
| [physlib_swept_shape_destroy.cpp](physlib_swept_shape_destroy.cpp) | Releases the reference to the child and keeps children in the map's data alive |
| [physlib_swept_shape_delete.cpp](physlib_swept_shape_delete.cpp) | Only the address of the swept shape's destructor |
