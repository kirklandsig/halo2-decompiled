// Tests which part of an object a guided shot aims at. The shot carries an index into the model's
// list of targets. The message can name index 31, but most models have only a few targets.
// A missing index or one past the list must select the body.

#include "../../../src/weapons/projectiles.cpp"
#include "../../../include/network/simulation/simulation_event_shots.h"
#include "limits.h"

enum { TARGET_OBJECT_INDEX = 1 << k_record_pool_salt_shift, MODEL_TARGET_COUNT = 2, FIRST_NAME = 100 };

s_record_pool *g_object_headers;
s_tag_instance *g_tag_instances;

/* Stands in for the game's search for a marker, a named point on the model. It keeps the name that the game asks for,
   which tells the test the part that the game chose. */
static long requested_marker_name;
short object_find_markers(long, long name, s_object_marker *marker, short, bool)
{
	marker->matrix.position = {};
	requested_marker_name = name;
	return 1;
}

/* Return the marker name the game requests for this target, or zero if it requests none. */
static long marker_name_for_target_index(short index)
{
	s_projectile_target target;
	point3f point;

	target.object_index = TARGET_OBJECT_INDEX;
	target.marker_index = index;
	requested_marker_name = 0;
	projectile_get_target_point(&target, &point);
	return requested_marker_name;
}

static void port_test(void)
{
	enum { LAST_MARKER_INDEX = (1 << k_projectile_target_marker_bits) - 1 };
	static s_record_pool objects;
	static s_object_header_datum header;
	static s_tag_instance tags[2];
	static s_model_tag_view model;
	s_model_target *targets = (s_model_target *)memory_before_a_wall(MODEL_TARGET_COUNT * sizeof(s_model_target));

	/* The low 16 bits of TARGET_OBJECT_INDEX select the only object header, at slot zero.
	   Tag 0 defines the object. Tag 1 defines its model. */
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

	limit_check(marker_name_for_target_index(0) == FIRST_NAME && marker_name_for_target_index(1) == FIRST_NAME + 1,
		"a shot flies to the part that it names");
	limit_check(marker_name_for_target_index(NONE) == (long)_marker_unit_body, "one that names none flies to the body");
	limit_check(marker_name_for_target_index(MODEL_TARGET_COUNT) == (long)_marker_unit_body,
		"so does one that names a part past the last");
	limit_check(marker_name_for_target_index(LAST_MARKER_INDEX) == (long)_marker_unit_body,
		"and one that names the last the bits can say");
}
