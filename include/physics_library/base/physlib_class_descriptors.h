/* Physics type descriptors for world objects, entities and the volumes that track overlapping bodies. */

#ifndef PHYSLIB_CLASS_DESCRIPTORS_H
#define PHYSLIB_CLASS_DESCRIPTORS_H

struct s_physlib_object_class_descriptor;
struct s_physlib_volume_class;

extern s_physlib_object_class_descriptor g_physlib_world_object_type;
extern s_physlib_object_class_descriptor g_physlib_placed_shape_type;
extern s_physlib_object_class_descriptor g_physlib_entity_type;

/* Returns the base class descriptor shared by entities and query volumes. */
s_physlib_object_class_descriptor *__cdecl physlib_world_object_get_class();

/* Returns the base type descriptor shared by query volumes, which track overlapping bodies. */
s_physlib_volume_class *__cdecl physlib_query_volume_get_class();

/* Returns the query shape class descriptor that includes a transform field. */
s_physlib_object_class_descriptor *__cdecl physlib_placed_shape_get_class();

#endif
