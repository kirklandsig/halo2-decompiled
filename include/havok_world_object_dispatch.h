/* The physics world checks these base types to decide whether to add a query volume or install a
   collision filter. Installing a filter also rechecks existing pairs and overlaps. */

#ifndef HAVOK_WORLD_OBJECT_DISPATCH_H
#define HAVOK_WORLD_OBJECT_DISPATCH_H

struct s_havok_volume_class;
struct s_havok_filter_class;

extern s_havok_volume_class g_havok_query_volume_type;
extern s_havok_filter_class g_havok_filter_type;

#endif
