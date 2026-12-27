// Tests which part of an object a guided shot aims at. The shot carries an index into the model's
// list of targets. The message can name index 31, but most models have only a few targets.
// A missing index or one past the list must select the body.

#include "../../../src/projectiles.cpp"
#include "limits.h"

enum { TARGET_OBJECT_INDEX = 0x10000, MODEL_TARGET_COUNT = 2, FIRST_NAME = 100 };

s_record_pool *g_object_headers;
s_tag_instance *g_tag_instances;

/* The game looks for the part by its name. */
static long asked;
short object_find_markers(long, long name, s_object_marker *marker, short, bool)
{
	marker->matrix.position = {};
	asked = name;
	return 1;
}

static long name_for(short index)
{
	s_projectile_target target;
	point3f point;

	target.object_index = TARGET_OBJECT_INDEX;
	target.marker_index = index;
	asked = 0;
	projectile_get_target_point(&target, &point);
	return asked;
}

static void port_test(void)
{
	static s_record_pool objects;
	static s_object_header_datum header;
	static s_tag_instance tags[2];
	static s_model_tag_view model;
	s_model_target *targets = (s_model_target *)memory_before_a_wall(MODEL_TARGET_COUNT * sizeof(s_model_target));

	/* One object, its definition (tag 0) and the definition's model (tag 1). */
	header.object = (s_object_common_datum *)memory_before_a_wall(sizeof(s_object_common_datum));
	objects.data = (byte *)&header;
	g_object_headers = &objects;
	tags[0].bytes = memory_before_a_wall(sizeof(s_object_definition));
	((s_object_definition *)tags[0].bytes)->model_tag_index = 1;
	tags[1].bytes = (byte *)&model;
	g_tag_instances = tags;
	model.target_count = MODEL_TARGET_COUNT;
	model.targets = targets;
	for (long i = 0; i < MODEL_TARGET_COUNT; i++)
		targets[i].marker_name = FIRST_NAME + i;

	limit_check(name_for(0) == FIRST_NAME && name_for(1) == FIRST_NAME + 1, "a shot flies to the part that it names");
	limit_check(name_for(NONE) == (long)_marker_unit_body, "one that names none flies to the body");
	limit_check(name_for(MODEL_TARGET_COUNT) == (long)_marker_unit_body, "so does one that names a part past the last");
	limit_check(name_for(31) == (long)_marker_unit_body, "and one that names the last the bits can say");
}
