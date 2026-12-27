// @flags /O2 /Ob1 /Gr
/* Turns the shadow of an object off and on. */

#include "base_definitions.h"
#include "globals.h"
#include "object_memory_and_update.h"
#include "object_datum.h"
#include "object_tag_definitions.h"

// Turns an object's shadow off or on. The object's definition can keep it off even when asked to enable it.
// @retail 0xb9d70
void object_set_shadow_disabled(long object_index, bool disabled)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	if (disabled)
		object->object_flags = object->object_flags | k_object_shadow_disabled;
	else if ((((s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes)->flags_low &
		k_definition_shadow_disabled))
		object->object_flags = object->object_flags | k_object_shadow_disabled;
	else
		object->object_flags = object->object_flags & ~k_object_shadow_disabled;
}
