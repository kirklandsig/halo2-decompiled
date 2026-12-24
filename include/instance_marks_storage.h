#ifndef INSTANCE_MARKS_STORAGE_H
#define INSTANCE_MARKS_STORAGE_H

#include "cluster_marks_storage.h"

/* the instance marks of the visibility pass: a flag set while the instance
   walk (visibility_gather_clusters_and_instances) runs, the current stamp, and each instance's last stamp.
   Retail keeps them in one block, so LTCG sees the flag's stores as reaching
   the walk's reads; that block is the tail of the cluster marks' block
   (cluster_marks_storage.h, at +0x808) */

#endif
