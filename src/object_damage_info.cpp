// @flags /O2 /arch:SSE /Gr
/* The damage settings in the model of an object. The function has a file of its own for its flags: with the /Ob1 of
   damage.cpp its callers do not take it in line where the original does. */

#include "base_definitions.h"
#include "globals.h"
#include "damage.h"
#include "object_datum.h"
#include "object_tag_definitions.h"
#include "model_tag.h"
#include "tag_links.h"

// Gets the address of the damage info in the model of an object, or 0 when it has none.
// @retail 0xd5b60
long object_get_damage_info(long object_index)
{
	long result = 0;

	if (object_index != NONE)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		s_object_definition *definition =
			(s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;

		if (definition->model_tag_index != NONE)
		{
			s_model_tag_view *tag =
				(s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
			if (tag->damage_info_count > 0)
				result = (long)tag->damage_info;
		}
	}
	return result;
}
