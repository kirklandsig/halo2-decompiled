/* The list of object type definitions whose callbacks run when the object system starts, stops or changes
   map, and the table that tells which lights reach which clusters of the map. */

#ifndef OBJECT_LIFECYCLE_H
#define OBJECT_LIFECYCLE_H

#include "base_definitions.h"

// An object type definition, seen as a link of g_object_type_list; callback runs at shut down.
struct s_callback_node
{
	byte unknown00[0x14];
	void (*callback)(void);
	byte unknown18[0xac];
	s_callback_node *next;
};

extern s_callback_node *g_object_type_list;

struct s_record_pool;

// Links clusters with the things in them, both ways: the first link of each cluster, and the pools that hold
// the links from a cluster to its things and from a thing to its clusters.
struct s_cluster_partition
{
	long *cluster_first_data_references;
	s_record_pool *data_references;
	s_record_pool *cluster_references;
};

extern s_cluster_partition g_light_visibility_clusters;

#endif
