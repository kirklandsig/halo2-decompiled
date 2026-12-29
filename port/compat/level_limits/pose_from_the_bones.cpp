// Tests how a pose is worked out from the places of an object's bones. An object that is drawn with more bones than its
// model says has a place for each, but the model gives parents only for its own bones. So only those get a pose.

#include "../../../src/objects/object_transforms.cpp"
#include "record_pool_test.h"

enum { DEFINITION, MODEL, TAGS, PLACES = 8 };

s_record_pool *g_object_headers;
s_tag_instance *g_tag_instances;

/* The numbers of the pose do not matter here. Only its scale tells that a bone has one. */
void __fastcall matrix4x3_invert(transform4x3f const *, transform4x3f *) {}
int __fastcall matrix4x3_concatenate(transform4x3f const *, transform4x3f const *, transform4x3f *) { return 0; }
quaternionf *__fastcall quaternion_from_matrix3x3(matrix3x3 const *, quaternionf *out) { return out; }
void __fastcall orientation_from_matrix4x3(transform4x3f const *, rigid_transform_scaled *out) { out->scale = 1.0f; }

/* The object's record with the places of its bones and the pose behind it. */
static struct s_made_object
{
	byte object[sizeof(s_object_common_datum)];
	transform4x3f matrices[PLACES];
	rigid_transform_scaled pose[PLACES];
} made;

/* Works out the pose of an object with 8 places whose model has this many bones. Returns how many bones get one. */
static long posed(long bones)
{
	s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[MODEL].bytes;
	long result = 0;

	model->node_count = bones;
	model->nodes = (s_model_node_name_view *)memory_before_a_wall(bones * sizeof(s_model_node_name_view));
	for (long i = 0; i < bones; i++)
		model->nodes[i].parent_node_index = NONE;
	memset(made.pose, 0, sizeof(made.pose));
	object_orientations_from_matrices(0, 0);
	while (result < PLACES && made.pose[result].scale == 1.0f)
		result++;
	return result;
}

static void port_test(void)
{
	static s_tag_instance tags[TAGS];
	static s_object_header_datum header;
	s_object_common_datum *object = (s_object_common_datum *)made.object;
	s_object_definition *definition = (s_object_definition *)memory_before_a_wall(sizeof(s_object_definition));

	header.object = object;
	g_object_headers = pool_of(&header);
	object->parent_index = NONE;
	object->node_matrices_offset = offsetof(s_made_object, matrices);
	object->orientations_offset = offsetof(s_made_object, pose);
	object->orientations_size = sizeof(made.pose);
	definition->model_tag_index = MODEL;
	tags[DEFINITION].bytes = (byte *)definition;
	tags[MODEL].bytes = memory_before_a_wall(sizeof(s_model_tag_view));
	g_tag_instances = tags;

	limit_check(posed(PLACES) == PLACES, "each of 8 bones gets its pose");
	limit_check(posed(5) == 5, "of a model with 5 bones these 5 get one");
}
