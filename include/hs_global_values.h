/* Script globals share a pool of eight-byte slots. */

#ifndef HS_GLOBAL_VALUES_H
#define HS_GLOBAL_VALUES_H

#include "hs_scheduler.h"
#include "layout_checks.h"

enum
{
	k_hs_external_global_flag = 0x8000,
	k_hs_global_index_mask = 0x7fff,
	_hs_object_referenced_bit = 28,
	k_hs_object_referenced_flag = 1 << _hs_object_referenced_bit
};

// Engine globals occupy the first slots. Scenario indices start at zero again.
// Pass an index without side effects. The test and the selected arm both read it.
#define HS_GLOBAL_SLOT(index) \
	(((index) & k_hs_external_global_flag) ? ((index) & k_hs_global_index_mask) : \
		((index) & k_hs_global_index_mask) + k_hs_engine_global_count)

// The slot holds a full word even when the script type uses only one or two bytes.
struct s_hs_global_value
{
	byte unknown00[4];
	script_value value;
};
CHECK_SIZE(s_hs_global_value, 8);
CHECK_OFFSET(s_hs_global_value, value, 4);

// An unbound global has a type but no engine address.
struct s_hs_external_global
{
	short type;
	byte unknown02[2];
	void *address;
};
CHECK_SIZE(s_hs_external_global, 8);
CHECK_OFFSET(s_hs_external_global, address, 4);

/* Bit 15 of the global index selects an external global. Each read refreshes its slot from the engine. */
long __fastcall hs_global_get_value(short global_index);

/* An unbound global reads as zero, an empty string or NONE, depending on its type. */
void __fastcall hs_global_refresh_external(short global_index);

/* A write updates the engine if the global has external storage. */
void __fastcall hs_global_commit_value(short global_index);

#endif
