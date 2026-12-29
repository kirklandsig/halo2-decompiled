// @flags /O2 /GL- /GX
// The default sweep settings and type callbacks let the game create a swept shape
// from a description and read its settings back.
#include "physlib_referenced_objects.h"
#include "physlib_swept_shape_create.h"
#include "physlib_shape_descriptions.h"
#include "counted_reference_objects.h"

// Sets both speeds to their defaults and leaves the child address null.
// The caller must supply a child before creating a swept shape from these settings.
// @retail 0x2dc030
s_physlib_sweep_settings::s_physlib_sweep_settings()
{
	child = 0;
	speed_threshold = k_physlib_default_sweep_speed_threshold;
	speed_reduction = k_physlib_default_sweep_speed_reduction;
}

struct s_physlib_swept_shape_description;

// The factory uses this view of c_physlib_swept_shape to match the original's code.
// It supplies operator new, which allocates the block with the shape tag and records its size.
// The class in physlib_swept_shape.h supplies only operator delete.
#define c_physlib_swept_shape_allocation_view c_physlib_swept_shape
class c_physlib_swept_shape_allocation_view : public c_physlib_referenced_object
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_shape_memory_tag)

	char shape_fields_after_reference_header[0x38];

	c_physlib_swept_shape_allocation_view(s_physlib_swept_shape_description const &info);
};
#undef c_physlib_swept_shape_allocation_view

// Returns a new swept shape that wraps info.child, which must not be null.
// @retail 0x2dc060
c_physlib_swept_shape *__cdecl physlib_swept_shape_create_from_settings(s_physlib_swept_shape_description const &info)
{
	return new c_physlib_swept_shape(info);
}

// Copies the shape's settings to out.
// @retail 0x2dc0c0
void __cdecl physlib_swept_shape_export_settings(c_physlib_swept_shape_values_view const *object, s_physlib_swept_shape_values *out)
{
	object->physlib_swept_shape_get_settings(out);
}
