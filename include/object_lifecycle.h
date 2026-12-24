/* OBJECT_LIFECYCLE.H: the list of object type definitions the initialize runs
   through (g_4e0330, defined in object_lifecycle.cpp) */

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

extern s_callback_node *g_4e0330;

struct s_record_pool;

struct s_cluster_partition
{
	long *cluster_first_data_references;
	s_record_pool *data_references;
	s_record_pool *cluster_references;
};

extern s_cluster_partition g_4e0310_partition;


#endif
