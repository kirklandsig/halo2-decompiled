// @flags /O2 /GL-
// Havok (third-party physics library): creating, from a description, an
// object holding a value and a reference to a child object.
#include "allocated_shape_queries.h"
#include "unknown_1c3b70.h"

struct info_2fc040 : shape_info_2de750
{
	referenced_2d88a0 *child;
};

inline c_1c5910::c_1c5910(info_2fc040 const &info)
	: c_shape_query_base(info), field_c((c_havok_reference_counted *)info.child)
{
	field_c->reference_count++;
}

typedef c_1c5910 child_holder_2fc040;

// @retail 0x2fc040
child_holder_2fc040 *__cdecl function_2fc040(info_2fc040 const &info)
{
	return new child_holder_2fc040(info);
}
