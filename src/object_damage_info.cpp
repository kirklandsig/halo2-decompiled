// @flags /O2 /arch:SSE /Gr
/* Finds the damage settings in the model of an object. The function has a file of its own because it needs other
   compiler flags than damage.cpp. With the /Ob1 of that file, some callers call it where the original has it inlined. */

#include "base_definitions.h"
#include "globals.h"
#include "damage.h"
#include "object_datum.h"
#include "object_tag_definitions.h"
#include "model_tag.h"
#include "tag_links.h"

// Returns the address of the s_damage_info in the model of an object, as a long.
// Returns 0 for an index of NONE, an object without a model or a model without damage info.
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
