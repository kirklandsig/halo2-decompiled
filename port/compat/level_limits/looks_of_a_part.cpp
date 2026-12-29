// Tests how the game picks the pieces to draw for the parts of a model. An object keeps the number of the look that each of
// its parts shows. The model that is drawn can have fewer parts than the object, and a part of it fewer looks or none.
// Missing parts and parts without looks show nothing. If the requested look is missing, the previous one can still show.
// The game calls a part a region, a look a permutation and a piece a section.
// @with src/rendering/object_render_cache.cpp src/rendering/structures.cpp src/objects/object_regions.cpp

#include "../../../src/rendering/render_visibility_lists.cpp"
#include "../../../include/physics/collision_model_lookup.h"
#include "../../../include/physics/collision_result.h"
#include "../../../include/rendering/structures.h"
#include "record_pool_test.h"

enum { DEFINITION, MODEL, TAGS };
enum { OBJECT_PARTS = 4, MODEL_PARTS = 2, SHOWN_PIECE = 3, MISSING_LOOK = 100, NOT_SET = 77 };

s_record_pool *g_object_headers;
s_tag_instance *g_tag_instances;
bool __stdcall render_model_get_lightmap_triangle(s_collision_test_result const *collision, long model_index,
	s_structure_lightmap_triangle *triangle);
static s_object_drawing_state drawn_before;	/* what the renderer keeps of the object, with the looks that it showed */
static signed char *const looks_drawn_before = drawn_before.permutations[0];

long __stdcall object_cached_state_acquire(long) { return 0; }
bool __fastcall geometry_cache_block_acquire(s_geometry_block_info *block, dword) { return block->block_size > 0; }
/* The search for the triangle that was hit ends here, once the piece is known. */
bool s_collision_model_lookup::initialize(long) { return false; }

static s_model_section_record pieces[SHOWN_PIECE + 1];
static s_render_model_permutation_sections part_looks[1];
static s_render_model_region_sections parts[MODEL_PARTS];
static s_render_model_tag_view model;

/* An object with 4 parts and the look that each of them shows. */
static struct s_made_object
{
	byte object[sizeof(s_object_common_datum)];
	byte looks[OBJECT_PARTS * k_region_permutation_bytes];
} made;

/* Returns the piece for the first part when the choice of loaded pieces agrees with the list of pieces shown.
   Returns NONE if both find no piece and NOT_SET if they disagree. The part has look_count looks and shows look. */
static long piece_for(long look_count, signed char look)
{
	signed char sections[k_model_region_limit];
	bool fallback;

	memset(sections, NOT_SET, sizeof(sections));
	parts[0].permutation_count = look_count;
	looks_drawn_before[0] = look;
	made.looks[0] = (byte)look;
	render_model_choose_loaded_sections(MODEL, made.looks, looks_drawn_before, 0, false, sections, &fallback);
	long chosen = sections[0];
	render_model_get_shown_sections(0, MODEL, sections, 0);
	return chosen == sections[0] ? chosen : (long)NOT_SET;
}

/* Returns the number of object parts the game considers when it chooses a level of detail.
   The count includes parts that have no piece to show. */
static long parts_drawn(void)
{
	signed char sections[k_model_region_limit];
	short level = 0;
	bool fallback;
	long result = NONE;

	object_choose_loaded_detail_level(&result, 0, false, MODEL, &level, NONE, sections, &fallback);
	return result;
}

/* Returns true if a hit on this part of the object finds the piece that it shows. The part shows the given look. The count
   of looks is that of the model's first part, whichever part is hit. */
static bool is_hit(long part, long look_count, byte look)
{
	s_collision_test_result hit;
	s_structure_lightmap_triangle triangle;

	memset(&hit, 0, sizeof(hit));
	hit.region_index = (char)part;
	parts[0].permutation_count = look_count;
	made.looks[part] = look;
	render_model_get_lightmap_triangle(&hit, MODEL, &triangle);
	return triangle.section_index == SHOWN_PIECE;
}

static void port_test(void)
{
	static s_tag_instance tags[TAGS];
	static s_object_header_datum header;
	s_object_common_datum *object = (s_object_common_datum *)made.object;

	header.object = object;
	g_object_headers = pool_of(&header);
	object->region_permutations_offset = offsetof(s_made_object, looks);
	object->region_permutations_size = sizeof(made.looks);
	g_object_lighting_cache_pool = pool_of(&drawn_before);
	tags[MODEL].bytes = (byte *)&model;
	g_tag_instances = tags;
	for (long level = 0; level < k_render_model_level_count; level++)
		part_looks[0].section_indices[level] = SHOWN_PIECE;
	model.regions = parts;
	model.region_count = MODEL_PARTS;
	model.sections = pieces;
	model.section_count = NUMBEROF(pieces);
	parts[0].permutations = parts[1].permutations =
		(s_render_model_permutation_sections *)(memory_before_a_wall(sizeof(part_looks)));
	memcpy(parts[0].permutations, part_looks, sizeof(part_looks));
	parts[1].permutation_count = 1;
	pieces[SHOWN_PIECE].block.block_size = 1;

	limit_check(piece_for(1, 0) == SHOWN_PIECE, "the look that a part shows picks its piece");
	limit_check(piece_for(1, NONE) == NONE, "a part without a look shows nothing");
	limit_check(piece_for(0, 0) == NONE, "so does one that has no looks");
	parts[0].permutation_count = 1;
	limit_check(parts_drawn() == MODEL_PARTS, "of an object with 4 parts the 2 are drawn that its model has");
	limit_check(is_hit(0, 1, 0), "a hit finds the piece that the part shows");
	limit_check(!is_hit(0, 1, MISSING_LOOK) && !is_hit(0, 0, 0), "but none for a look that is not there");
	limit_check(!is_hit(OBJECT_PARTS - 1, 1, 0), "nor for a part that is not drawn");
	looks_drawn_before[0] = MISSING_LOOK;
	made.looks[0] = MISSING_LOOK;
	limit_check(parts_drawn() == MODEL_PARTS, "a part with a look that is not there does no harm");
}
