/* The physics world accepts rigid bodies, query volumes, constraints, actions and collision filters
   through one entry point. */

#ifndef HAVOK_WORLD_OBJECT_DISPATCH_H
#define HAVOK_WORLD_OBJECT_DISPATCH_H

struct s_havok_volume_class;
struct s_havok_filter_class;

extern s_havok_volume_class g_havok_query_volume_type;
extern s_havok_filter_class g_havok_filter_type;

#endif
