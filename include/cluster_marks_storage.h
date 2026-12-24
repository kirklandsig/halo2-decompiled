#ifndef CLUSTER_MARKS_STORAGE_H
#define CLUSTER_MARKS_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

/* the marks of the cluster flood (0x14a5b0): a flag set while a flood runs,
   the current stamp, and each cluster's last stamp. Retail keeps them in one
   block, so LTCG sees the flag's stores as reaching the flood's reads.
   The instance marks of the visibility pass (instance_marks_storage.h) follow
   them in the same block (0x4e7410 to 0x4e8c20): a store to a cluster's mark
   may then reach the instance stamp above it, which is why 0x16a440 loads that
   stamp afresh ahead of each cluster's instance walk */
struct s_cluster_marks_storage
{
	byte unknown_0;
	bool field_1;
	byte unknown_2[0x2];
	long field_4;
	long field_8[0x200];

	/* the instance marks */
	bool field_808;
	byte unknown_809[0x3];
	long field_80c;
	long field_810[0x400];
};

extern s_cluster_marks_storage g_cluster_marks_storage;
#define g_4e7411 (g_cluster_marks_storage.field_1)
#define g_4e7414 (g_cluster_marks_storage.field_4)
#define g_4e7418 (g_cluster_marks_storage.field_8)
typedef char assert_cluster_marks_offset_1[(offsetof(s_cluster_marks_storage, field_1) == 0x1) ? 1 : -1];
typedef char assert_cluster_marks_offset_4[(offsetof(s_cluster_marks_storage, field_4) == 0x4) ? 1 : -1];
typedef char assert_cluster_marks_offset_8[(offsetof(s_cluster_marks_storage, field_8) == 0x8) ? 1 : -1];
typedef char assert_cluster_marks_offset_808[(offsetof(s_cluster_marks_storage, field_808) == 0x808) ? 1 : -1];
typedef char assert_cluster_marks_offset_80c[(offsetof(s_cluster_marks_storage, field_80c) == 0x80c) ? 1 : -1];
typedef char assert_cluster_marks_offset_810[(offsetof(s_cluster_marks_storage, field_810) == 0x810) ? 1 : -1];

typedef char assert_cluster_marks_size[(sizeof(s_cluster_marks_storage) == 0x1810) ? 1 : -1];

#endif
