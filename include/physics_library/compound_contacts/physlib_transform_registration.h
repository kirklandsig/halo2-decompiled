/* Registers the collision handlers for transform shapes on either side of a shape pair with the dispatcher,
   which looks up the handler of a pair by the two shape types. */

#ifndef PHYSLIB_TRANSFORM_REGISTRATION_H
#define PHYSLIB_TRANSFORM_REGISTRATION_H

struct s_physlib_collision_dispatcher;

/* Registers swapped handlers when the transform shape comes second, then ordinary handlers when it comes first.
   _physlib_shape_type_transform (21) selects the transform shape. The wildcard _physlib_shape_type_all (-1)
   matches types 1 through 31. Both names are in physlib_shape_type_names.h.
   Both registrations match a pair of transform shapes. The second gives that pair the ordinary handlers. */
void __cdecl physlib_transform_agent_register(s_physlib_collision_dispatcher *table);

#endif
