/* Type descriptors of its classes, and the tables of callbacks that the descriptors use to make objects
   from descriptions and to write objects back into descriptions. */

#ifndef HAVOK_CLASS_DESCRIPTORS_H
#define HAVOK_CLASS_DESCRIPTORS_H

struct s_havok_object_class_descriptor;
struct s_havok_volume_class;

/* Returns the base class descriptor shared by entities and query volumes. */
s_havok_object_class_descriptor *__cdecl havok_world_object_get_class();

/* Returns the base class descriptor for volumes that track overlaps. */
s_havok_volume_class *__cdecl havok_query_volume_get_class();

/* Returns the query shape class descriptor that includes a transform field. */
s_havok_object_class_descriptor *__cdecl havok_placed_shape_get_class();

extern s_havok_object_class_descriptor g_havok_world_object_type;
extern s_havok_object_class_descriptor g_havok_placed_shape_type;
extern s_havok_object_class_descriptor g_havok_entity_type;

#endif
