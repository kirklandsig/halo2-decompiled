/* Cluster partitions, which tell what is where in a level: for each cluster a list of the things in it,
   and for each thing a list of the clusters it touches. */

#ifndef CLUSTER_REFERENCE_LISTS_H
#define CLUSTER_REFERENCE_LISTS_H

struct s_cluster_partition;

/* Takes a thing out of every cluster it touches and releases the links in both directions. */
void __fastcall cluster_partition_remove(
	s_cluster_partition *partition, long data_index, long *first_cluster_reference);

/* Copies a thing's new payload to its link in each cluster that it touches. reference_index is the first
   link of the thing's own list. */
void __fastcall cluster_partition_update_payload(
	s_cluster_partition *partition, long reference_index, long data_index, long payload_size,
	void const *payload);

/* Reserves the heads of the lists of 512 clusters, and a pool of 2048 links for each direction. */
void __fastcall cluster_partition_initialize(
	s_cluster_partition *partition, char const *name, long payload_size);

#endif
