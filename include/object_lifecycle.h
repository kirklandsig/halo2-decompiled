/* OBJECT_LIFECYCLE.H: the list of object type definitions the initialize runs
   through (g_object_type_list, defined in object_lifecycle.cpp) */

#ifndef OBJECT_LIFECYCLE_H
#define OBJECT_LIFECYCLE_H

#include "base_definitions.h"

struct s_callback_node
{
	byte unknown00[0x14];
	void (*callback)(void);
	byte unknown18[0xac];
	s_callback_node *next;
};

extern s_callback_node *g_object_type_list;

struct s_record_pool;

struct s_cluster_partition
{
	long *cluster_first_data_references;
	s_record_pool *data_references;
	s_record_pool *cluster_references;
};

extern s_cluster_partition g_light_visibility_clusters;


#endif
