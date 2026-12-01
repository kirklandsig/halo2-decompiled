#ifndef INSTANCE_MARKS_STORAGE_H
#define INSTANCE_MARKS_STORAGE_H

#include "cluster_marks_storage.h"

/* the instance marks of the visibility pass: a flag set while the instance
   walk (0x134390) runs, the current stamp, and each instance's last stamp.
   Retail keeps them in one block, so LTCG sees the flag's stores as reaching
   the walk's reads; that block is the tail of the cluster marks' block
   (cluster_marks_storage.h, at +0x808) */
#define g_4e7c18 (g_cluster_marks_storage.field_808)
#define g_4e7c1c (g_cluster_marks_storage.field_80c)
#define g_4e7c20 (g_cluster_marks_storage.field_810)

#endif
