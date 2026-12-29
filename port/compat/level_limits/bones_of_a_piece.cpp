// Tests how many matrices a piece of a model gets as it is drawn. A piece can have a list of the bones that move it, and the
// model says for each piece how many matrices to keep room for. A list that is longer loses its end. The list can
// name blends after the bones. The port can leave bones out when it loads a level. The first bone stands for
// an index past both the bones and the blends, or for a missing bone in a blend.
// @with src/rendering/render_model_matrices.cpp

#include "../../../src/rendering/render_model_matrix_set.cpp"
#include "../network_limits/limits.h"

enum { BONES = 4, LISTED = 200, MISSING_BONE = 200 };

s_tag_instance *g_tag_instances;
dword g_geometry_cache_memory;
static long told;
extern "C" void __cdecl port_game_note(char const *) { told++; }
int __fastcall matrix4x3_concatenate(transform4x3f const *bone, transform4x3f const *, transform4x3f *result)
{
	*result = *bone;
	return 0;
}

static s_render_model_section_geometry piece;
static s_model_section_record section;
static s_model_blend_list blends;
/* matrices_for puts bone i at x = i, so the first matrix's translation identifies the bone or blend. */
static real first_matrix_x;

/* Builds the matrices of the model with this many bones in the list of its piece and room for this many. Returns how many
   matrices the piece gets. */
static long matrices_for(long listed, long room)
{
	static transform4x3f bones[BONES];
	byte shown[k_model_region_limit] = { 0 };
	long count;

	piece.node_count = listed;
	section.info.own_node_count = (byte)room;
	told = 0;
	count = render_model_count_matrices(0, 0, shown);
	s_render_model_matrix_set *set = (s_render_model_matrix_set *)memory_before_a_wall(RENDER_MODEL_MATRIX_SET_SIZE(count));
	for (long i = 0; i < BONES; i++)
	{
		bones[i].scale = 1.0f;
		bones[i].position.x = (real)i;
	}
	render_model_build_matrix_set(NONE, 0, bones, shown, 0, true, set);
	first_matrix_x = set->transforms[set->region_matrix_ranges[0][_region_first_matrix]].rows[0][3];
	return set->region_matrix_ranges[0][_region_matrix_count];
}

static void port_test(void)
{
	static s_tag_instance tag;
	static s_render_model_tag_view model;
	static s_render_model_node nodes[BONES];
	static s_render_model_node_blend blend = { { 1, MISSING_BONE, k_no_blend_node, k_no_blend_node }, { 0.5f } };
	static byte list[LISTED];

	piece.nodes = list;
	section.geometry = &piece.geometry;
	model.nodes = nodes;
	model.node_count = BONES;
	model.blend_groups = &blends;
	model.sections = &section;
	model.region_count = 1;
	tag.bytes = (byte *)&model;
	g_tag_instances = &tag;

	limit_check(matrices_for(3, 3) == 3 && told == 0, "a piece gets a matrix for each bone in its list");
	limit_check(matrices_for(3, 5) == 3 && told == 0, "also with room for more");
	limit_check(matrices_for(LISTED, 3) == 3 && told == 1,
		"of a longer list it gets those that there is room for, and the log says so");
	limit_check(matrices_for(0, 0) == BONES && told == 0, "without a list it takes those of the model");
	list[0] = 2;
	limit_check(matrices_for(3, 3) == 3 && first_matrix_x == 2.0f, "a bone in the list gives its matrix");
	list[0] = MISSING_BONE;
	limit_check(matrices_for(3, 3) == 3 && first_matrix_x == 0.0f, "one that the model does not have gives that of the first");
	blends.blends = &blend;
	blends.blend_count = 1;
	list[0] = BONES;
	limit_check(matrices_for(3, 3) == 3 && first_matrix_x == 0.5f, "it stands for such a bone in a blend of two bones too");
}
