# Query volumes

A query volume is a region of the physics world that keeps a list of bodies whose boxes overlap its own. It pushes nothing. The
game uses such volumes to find the ground under a vehicle, to look for room for a body, to wake what lies near an
object and to notice bodies that leave the world. A *phantom* is related but different: it is a part of a body's shape that
tells a listener what enters and leaves it.

## How it works

1. **Two kinds.** A box volume has two corners and lies along the axes of the world. A placed volume has a
   collision shape and a transform that places it. Many file names call the two bounds volumes and transform volumes.

2. **Entering the world.** [`add`](physlib_world_query_volumes.cpp) puts the volume's box into the same [broad
   phase](../overlaps/README.md) as the bodies, the quick search for overlapping boxes. The world has a table of listeners
   for pairs of objects. A new pair with a volume that passes the [collision filter](../overlaps/README.md#who-may-touch)
   goes to [`pair_added`](physlib_volume_pair_notifications.cpp), which tells the volume. No contact comes of it.

3. **The list.** The volume asks its listeners, the newest first, whether to reject the body, in
   [`physlib_volume_is_overlap_rejected`](physlib_overlap_admission.cpp). The volume adds accepted bodies unless it detects a duplicate.
   A placed volume takes only bodies with a shape. The list says that the *boxes* overlap. Whether the shapes touch is a
   question for step 5.

4. **Moving.** [`query_shape_set_transform`](physlib_query_shape_placement.cpp) moves a placed volume in a world and
   [`physlib_bounds_volume_set_corners`](physlib_query_volume_bounds_update.cpp) changes a box. Both end in
   [`physlib_volume_update_overlaps`](physlib_volume_overlap_update.cpp), which moves the box in the broad phase and
   reports the overlaps that begin or end only if the volume belongs to a world.

5. **Asking.** A box volume can [cast a ray](physlib_bounded_ray_cast.cpp) at the bodies in its list. A placed volume can
   find the [closest points or the overlaps](physlib_volume_pair_queries.cpp) between its shape and theirs, or [move its
   shape along a path](physlib_volume_linear_cast.cpp) and report what it hits. The two shape types choose the test from the
   table in [contacts](../contacts/README.md). A cast leaves the shape at the start but its box covers the whole path.

6. **Phantoms.** A phantom in a physics model pairs a shape for its bounds with a listener, which counts as a shape too. So
   a body that reaches the bounds gets an agent, the object that follows a pair of shapes.
   [`physlib_phantom_agent_create`](physlib_phantom_agent.cpp) tells the listener that the body has entered, and the agent's
   cleanup tells it that the body has left.

## Where to start

- [physlib_world_query_volumes.cpp](physlib_world_query_volumes.cpp) shows how a volume enters and leaves the world.
- [placed_query_shape.h](../../../include/physics_library/query_volumes/placed_query_shape.h) declares both kinds of
  volume.
- [physlib_component_query_volumes.cpp](../../physics/physlib_component_query_volumes.cpp) builds the volumes of a
  vehicle and looks for a clear height for a body.
- [physlib_contact_queries.cpp](../../physics/physlib_contact_queries.cpp) asks them for the ground under wheels and hover
  points. [Wheels and hover points](../../../docs/notes/wheels_and_hover_points.md) tells what the vehicle does with
  the answer.
- [physlib_world_boundary_volumes.cpp](../../physics/physlib_world_boundary_volumes.cpp) puts six volumes around the world
  to catch bodies that leave it.
- [physlib_phantom_forces.cpp](../../physics/physlib_phantom_forces.cpp) pushes the bodies inside a phantom.

## The files

### Volumes in the world

| File | What it holds |
| --- | --- |
| [physlib_world_query_volumes.cpp](physlib_world_query_volumes.cpp) | Adds and removes query volumes and reports changes in their overlaps |
| [physlib_volume_pair_notifications.cpp](physlib_volume_pair_notifications.cpp) | Notifies each query volume when a broad phase overlap begins or ends |
| [physlib_volume_overlap_update.cpp](physlib_volume_overlap_update.cpp) | Reports overlaps that begin or end when a query volume changes bounds |
| [physlib_volume_overlap_refilter.cpp](physlib_volume_overlap_refilter.cpp) | Rechecks volume overlaps after the world's collision filter changes |
| [physlib_volume_overlap_listeners.cpp](physlib_volume_overlap_listeners.cpp) [.h](../../../include/physics_library/query_volumes/physlib_volume_overlap_listeners.h) | Registers listeners for bodies entering and leaving query volumes |
| [physlib_overlap_admission.cpp](physlib_overlap_admission.cpp) | Asks listeners whether to reject a body that overlaps a volume |
| [physlib_volume_overlap_notifications.cpp](physlib_volume_overlap_notifications.cpp) | Reports departing bodies and copies out a box volume's corners and settings |
| [physlib_overlap_listeners.h](../../../include/physics_library/query_volumes/physlib_overlap_listeners.h) | Calls that ask listeners about an entering body and tell them about a leaving one |
| [physlib_volume_notifications.h](../../../include/physics_library/query_volumes/physlib_volume_notifications.h) | Overlap pairs and callbacks for bodies entering or leaving query volumes |
| [physlib_pair_notifier_destruction.cpp](physlib_pair_notifier_destruction.cpp) | Releases the listener that reports volume entries and exits |
| [placed_query_shape.h](../../../include/physics_library/query_volumes/placed_query_shape.h) | Classes of the box volume, the placed volume and the base that both share |
| [observed_query_volume.h](../../../include/physics_library/query_volumes/observed_query_volume.h) | Base classes for overlap volumes and listeners that receive destruction events |
| [physlib_query_volume_defaults.cpp](physlib_query_volume_defaults.cpp) | Gives new volume descriptions the default world object settings |
| [physlib_query_volume_destruction.cpp](physlib_query_volume_destruction.cpp) | Notifies listeners before releasing a volume's shape and listener lists |
| [physlib_query_volume_deallocation.cpp](physlib_query_volume_deallocation.cpp) | Returns query volume storage to the allocator |

### Asking a volume about its bodies

| File | What it holds |
| --- | --- |
| [physlib_bounded_ray_cast.cpp](physlib_bounded_ray_cast.cpp) | Casts a ray against bodies overlapping a box query volume |
| [physlib_bounded_ray.h](../../../include/physics_library/query_volumes/physlib_bounded_ray.h) | Ray record and the calls that cast it against the bodies in a box volume |
| [physlib_volume_pair_queries.cpp](physlib_volume_pair_queries.cpp) | Finds closest points and penetrations among bodies overlapping a query volume |
| [physlib_volume_linear_cast.cpp](physlib_volume_linear_cast.cpp) | Finds contacts along a query shape's path and at its starting position |
| [physlib_query_collector.h](../../../include/physics_library/query_volumes/physlib_query_collector.h) | Collectors that take the contacts of a query, one of them into an array |
| [physlib_query_volume_access.h](../../../include/physics_library/query_volumes/physlib_query_volume_access.h) | Lets the game allocate volumes, read their bodies and ask for overlapping pairs |
| [physlib_contact_presence.h](../../../include/physics_library/query_volumes/physlib_contact_presence.h) | Query callback that only records whether any body counts as a hit |

### Box volumes

| File | What it holds |
| --- | --- |
| [physlib_bounds_volume_construction.cpp](physlib_bounds_volume_construction.cpp) | Builds a box query volume from its corners and filter |
| [physlib_bounds_volume_body_insertion.cpp](physlib_bounds_volume_body_insertion.cpp) | Adds overlapping bodies to a box volume when its listeners accept them |
| [physlib_bounds_volume_body_removal.cpp](physlib_bounds_volume_body_removal.cpp) | Notifies listeners and removes departing bodies from a box volume |
| [physlib_query_volume_bounds_update.cpp](physlib_query_volume_bounds_update.cpp) | Ignores corner changes within 0.0001 when importing settings but accepts direct changes |
| [physlib_bounds_volume_corners.cpp](physlib_bounds_volume_corners.cpp) | Returns the lower and upper world corners of a box volume |
| [physlib_bounds_volume_destruction.cpp](physlib_bounds_volume_destruction.cpp) | Releases a box volume's body list and notifies listeners of destruction |
| [physlib_bounds_volume.h](../../../include/physics_library/query_volumes/physlib_bounds_volume.h) | Box query volume, its settings, overlapping bodies and listener calls |
| [physlib_bounds_description.h](../../../include/physics_library/query_volumes/physlib_bounds_description.h) | Settings from which a box volume is built and the call that reads them back |
| [physlib_world_query_bounds.h](../../../include/physics_library/query_volumes/physlib_world_query_bounds.h) | Settings of a box volume with the game's own vector types |
| [physlib_box_volume_factory.cpp](physlib_box_volume_factory.cpp) [.h](../../../include/physics_library/query_volumes/physlib_box_volume_factory.h) | Creates a box query volume that tracks overlapping bodies |
| [physlib_box_volume_defaults.cpp](physlib_box_volume_defaults.cpp) [.h](../../../include/physics_library/query_volumes/physlib_box_volume_defaults.h) | Starts both corners of a box volume description at the origin |
| [physlib_box_volume_descriptor.cpp](physlib_box_volume_descriptor.cpp) | Defines the box volume type and its two corner fields |
| [physlib_box_volume_callbacks.cpp](physlib_box_volume_callbacks.cpp) [.h](../../../include/physics_library/query_volumes/physlib_box_volume_callbacks.h) | Forwards box settings callbacks to the description reader and writer |

### Placed volumes

| File | What it holds |
| --- | --- |
| [physlib_transform_volume_construction.cpp](physlib_transform_volume_construction.cpp) | Creates a placed volume, computes its bounds and replaces its shape |
| [physlib_transform_volume_body_insertion.cpp](physlib_transform_volume_body_insertion.cpp) | Checks shaped bodies with listeners and optionally prevents duplicate entries |
| [physlib_transform_volume_body_removal.cpp](physlib_transform_volume_body_removal.cpp) | Reports whether a departing shaped body was present and removes its last occurrence |
| [physlib_query_shape_placement.cpp](physlib_query_shape_placement.cpp) | Moves a placed volume and works out its bounds. Also a constructor for bodies |
| [physlib_placed_shape_replacement.cpp](physlib_placed_shape_replacement.cpp) | Replaces a volume's shape and refreshes its bounds and overlaps |
| [physlib_transform_volume_destruction.cpp](physlib_transform_volume_destruction.cpp) | Frees the overlapping body list before notifying destruction listeners |
| [physlib_transform_volume_deletion.cpp](physlib_transform_volume_deletion.cpp) | Returns a deleted transform volume's storage to the allocator |
| [physlib_transform_query_volume.h](../../../include/physics_library/query_volumes/physlib_transform_query_volume.h) | Placed volume with its list of bodies, for code that builds one or moves it |
| [contact_volume_slots.h](../../../include/physics_library/query_volumes/contact_volume_slots.h) | Calls to track overlapping bodies and test distance, penetration and motion |
| [physlib_query_shape_construction.cpp](physlib_query_shape_construction.cpp) | Builds a placed volume from its shape, filter and transform |
| [physlib_query_shape_description.cpp](physlib_query_shape_description.cpp) | Applies the filter and properties and changes the transform if any coordinate differs by more than 0.0001 |
| [physlib_placed_shape_defaults.cpp](physlib_placed_shape_defaults.cpp) | Starts a placed query volume at the origin with no rotation |
| [physlib_placed_shape_settings.cpp](physlib_placed_shape_settings.cpp) [.h](../../../include/physics_library/query_volumes/physlib_placed_shape_settings.h) | Callbacks that copy the settings of a placed volume out and in |
| [physlib_transform_volume_factory.cpp](physlib_transform_volume_factory.cpp) [.h](../../../include/physics_library/query_volumes/physlib_transform_volume_factory.h) | Creates a query volume from a collision shape and its placement |
| [physlib_transform_volume_descriptor.cpp](physlib_transform_volume_descriptor.cpp) | Defines the volume type and its creation and settings callbacks |
| [physlib_transform_volume_settings.cpp](physlib_transform_volume_settings.cpp) [.h](../../../include/physics_library/query_volumes/physlib_transform_volume_settings.h) | Initializes default placement, shape and collision filter for a volume |

### Phantoms

| File | What it holds |
| --- | --- |
| [physlib_phantom_agent.cpp](physlib_phantom_agent.cpp) [.h](../../../include/physics_library/query_volumes/physlib_phantom_agent.h) | Reports when bodies enter and leave phantom shapes without creating physical contacts |
| [physlib_contact_listener_bounds.cpp](physlib_contact_listener_bounds.cpp) | Sets both corners to zero and ignores rays for phantom listener shapes |
| [physlib_contact_listener_type.cpp](physlib_contact_listener_type.cpp) | Defines the phantom contact listener's shape type and parent |
