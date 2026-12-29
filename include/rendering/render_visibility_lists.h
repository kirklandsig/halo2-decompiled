/* Builds geometry lists for the current view, lights and shadows. Also finds the camera's cluster (a region of the
   level), requests the resources of clusters, decides which lights to draw, prepares object models and draws decals.
   Smaller functions set up the renderer's counters, step through bit masks, unpack the positions of placements, and
   tell where geometry gets its light and which variants of the pixel shaders a light needs.
   Start with render_view_build_visibility for what the camera sees, visible_geometry_collect for the lists and
   object_render_batch_prepare for the models.
   An instance is one copy of a piece of level geometry that can stand in several places. A placement is a small
   model, quad or triangle that the level repeats in large numbers (placement_table.h). A section is a block of
   geometry that loads as one. It has parts by material, and a part has subparts, the smallest runs of triangles
   that are tested for visibility. */

#ifndef RENDER_VISIBILITY_LISTS_H
#define RENDER_VISIBILITY_LISTS_H

#include "base_definitions.h"

/* Where visible geometry takes its light from. It is also the shader variant of the lightmap stage. */
enum e_lightmap_kind
{
	_lightmap_kind_bitmap = 0,  /* a cluster or an instance of level geometry, from its lightmap */
	_lightmap_kind_vertex_colors = 1,  /* an instance or an object, from colors baked at its vertices */
	_lightmap_kind_object = 2,  /* an object, from the lights worked out for the whole of it (s_lighting_record) */
	_lightmap_kind_none = 3,  /* drawn without a lightmap */
};

struct s_visible_geometry_entry;

/* Walks through the set bits of an array of 32-bit values. To begin, point words at the array.
   Set count to the number of dword elements, index to zero and remaining to a copy of the first element. */
struct s_word_bit_iterator
{
	short count;
	short index;  /* the word that remaining comes from */
	dword remaining;  /* bits of that word still to come */
	dword const *words;
};

struct s_visibility_query;
union point3f;
struct s_geometry_visibility_list;
struct s_light_shape;
struct s_object_render_batch;

extern long g_placement_visible_node_count;  /* cells of the placement tree found in view */
extern bool g_decal_color_pending;  /* set for each layer: the first decal sends its color even if it is unchanged */
/* Last vertex color sent in this layer, or zero before the first, in BGRA order */
extern byte g_decal_current_color[sizeof(dword)];
extern long g_render_world_view_count;  /* counts the world views drawn, so that each draws a decal only once */
extern long g_render_layer_identifier;  /* counts the runs through a view's passes, one for each depth layer */

/* Resets frame counters and each view's last cluster and leaf. Initializes draw lists and object render
   states. */
void render_globals_setup(void);

/* Writes the next set bit's zero-based index, removes that bit from the iterator and returns true.
   At the end it returns false without changing bit_index. */
bool __fastcall word_bit_iterator_next(s_word_bit_iterator *iterator, long *bit_index);

/* Finds the leaf that contains the point, writes its leaf and cluster indices and returns true. A leaf is one of the
   spaces into which a tree of planes divides the level.
   The cluster index can be NONE. A miss returns false and keeps both indices if each is in range. Otherwise it sets
   both to NONE. */
bool __fastcall camera_find_cluster(point3f *point, long *cluster, long *leaf);

/* Builds visibility for the current camera and records the clusters it sees.
   local_user_index is a local user slot from 0 to 3, or NONE.
   In first person the query adds that user's unit if the search misses it and the object list
   has room before its last slot. The placements have a separate visibility test when enabled. */
void __fastcall render_view_build_visibility(long local_user_index);

/* Requests predicted resources for the cluster and all clusters potentially visible from it.
   For sounds, marks cached first chunks as used but starts no reads. Skips NONE. */
void __fastcall cluster_predict_visible_resources(long cluster_index);

/* Requests resources other than bitmaps for the given cluster and unseen clusters potentially visible from it.
   Each search starts at a cluster seen this frame. After each find it continues in the found cluster's portal
   list but still chooses the portal side using the starting cluster. It can miss neighbors or reach farther
   clusters. Skips NONE.
   For sounds, marks cached first chunks as used but starts no reads. For models, requests only the sections of the
   lowest detail level, in every version of each region. */
void __fastcall cluster_predict_adjacent_resources(long cluster_index);

/* Forgets which cells of the placement tree were in view when a new section of the level becomes active. */
void placement_visible_nodes_clear(void);

/* Each cell of the placement tree is a cube measured in world units. */
#define k_placement_cell_width 8.0f
#define k_placement_cell_half_width 4.0f

/* Decodes 10-bit x and y and 12-bit z into offsets from 0 to 8 world units within the cell. Returns out. */
point3f *__fastcall placement_unpack_position(dword packed_x, dword packed_y, dword packed_z, point3f *out);

/* Starts a new geometry list for the view. Light and shadow passes preserve the view entries. */
void __fastcall visible_geometry_reset(void);

/* Lists visible clusters, instances and objects. With includes_children set, the renderer also visits objects
   attached to a visible object. The overlays for camouflage and object functions visit them even without it.
   Shield overlays and objects shown by first-person models never do.
   If a light selects first-person models, it revisits the object to try to draw its ordinary model's shadow. */
void __stdcall visible_geometry_collect(bool includes_children);

/* Returns the s_geometry_part_summary of visible geometry entry index. A model uses its own section.
   For level geometry, is_instance selects an instance's definition instead of a cluster. */
void *__fastcall visible_geometry_get_section_info(short index, bool is_instance);

/* Marks the entry's subparts named in either list. Without ranges, both lists hold subpart numbers. Every caller
   sets ranges. Then each pair in enclosed names the first and last subparts of a run in the order of the visibility
   tree. The table at tree_indices + subpart_count (s_draw_geometry) turns each into a place in tree_indices, which
   holds the subpart numbers of the run. leaf_indices holds subpart numbers in both cases. */
void __fastcall visible_geometry_mark_subparts(
	short index, bool ranges, s_geometry_visibility_list const *enclosed,
	s_geometry_visibility_list const *leaf_indices);

/* Returns true if the part is visible. An entry that tests individual parts requires at least one
   marked subpart. Otherwise every part is visible. */
bool __fastcall visible_geometry_part_is_visible(dword const *mask, short index, long part_index);

/* Sets the shader constants that unpack compressed vertices, from the model's bounds and section flags. With bounds,
   positions in a part that skips the lightmap are unpacked whatever the flags say. The stored vertices do not change.
   Without a model or bounds, the shader uses unit scales and zero offsets. */
void __fastcall visible_geometry_set_vertex_bounds(s_visible_geometry_entry const *source, word const *part_type);

/* Returns the lighting source, or _lightmap_kind_none if none qualifies.
   With a model tag, instance is the object's lightmap entry. It gives vertex colors if its checksum matches the
   model's and the colors are loaded, otherwise none. With tag NONE, instance is a level geometry instance. It gives
   the bitmap or vertex colors, as the level says, but none until its vertex lighting is loaded.
   k_no_visible_instance selects object lighting or a cluster bitmap respectively.
   Without a matching level lightmap, only models of objects lit by script get lighting. */
long __fastcall visible_geometry_get_lightmap_kind(long object_index, long tag, long instance);

/* Returns the value of the shader input switch selected by switch_index, which must be 0 through 7.
   Switches 0 and 1 count halvings of the light colors. Switches 2 and 3 come from the light tag.
   Switches 4 and 5 give the secondary color mode and material switch.
   Switch 6 tests whether the light permits a second color, the view has one and stage_mask includes its stage.
   Switch 7 tests only whether the light permits a second color. */
long __fastcall shader_external_index_get(long switch_index, dword stage_mask);

/* Empties the lists of first-person geometry and of the lights that fall on it, for a new view. */
void __fastcall first_person_geometry_reset(void);

/* Returns true if the local user is in first person and the biped at the root of the object's
   attachment chain has the user's player index as its controller. Two NONE indices match. Object NONE returns
   false. */
bool __fastcall object_is_in_first_person_view(long object_index);

/* Returns the number of render models for the object. With uses_first_person_models set, it returns
   the cached first-person count. Otherwise the object must have a model tag. The count is 1 if
   that tag names a render model and 0 otherwise. */
short __fastcall object_get_render_model_count(long object_index, bool uses_first_person_models);

/* Requests the selected model sections and returns true if all of them are loaded.
   The cache normally skips the requested wait because g_geometry_cache_wait_disabled is set.
   It still waits for urgent reads on the last frame of the loading countdown.
   section_indices holds one section index per region of the render model tag.
   The function skips k_no_render_model_section. */
bool __fastcall render_model_sections_are_loaded(long tag, byte const *section_indices);

/* Sets the sort level of transparent parts in each model region. A single model uses the object's
   variant. Missing regions, a missing variant or multiple models give zero levels. */
void __fastcall object_get_variant_sort_levels(long object_index, s_object_render_batch *batch, long model_count);

/* Prepares sections, matrices and lighting for drawable models and packs them into record. Only the first model may
   depart from the initial detail level. A model drops out if section selection fails or render memory runs out
   for its matrices or for the light transfer (light worked out at each vertex from weights stored with the model).
   Section selection can succeed even if it leaves out every region.
   Zoom hides first-person models. query_mode is an e_visibility_query_mode.
   distance is the distance to the camera times the camera's scale. screen_size is the scaled diameter of the bounding
   sphere projected onto the screen in pixels. An attached object gets both, and center, from the object that the
   visibility query found. center only goes to the light transfer, which does not use it.
   With is_in_sky set, the renderer transforms the nodes into sky space before building new matrices. */
void __fastcall object_render_batch_prepare(
	bool ignores_first_person, long query_mode, long object_index, real distance, real screen_size,
	s_object_render_batch *record, point3f const *center, bool is_in_sky);

/* Adds the light's carrier as a lit object and, if casts_shadow is set, a shadow caster.
   Follows parents from object_index to the first biped or root. NONE adds nothing.
   A list with only its last slot free takes no more. A carrier that is listed already gets a second entry. */
void __fastcall visibility_object_lists_add_light_carrier(
	s_visibility_query *query, bool casts_shadow, long object_index);

/* Returns true if the light's first-person and third-person restrictions allow it in this view.
   A light counts as first-person only if it has an attachment slot and its owner passes
   object_is_in_first_person_view. NONE returns false. */
bool __fastcall light_allowed_in_view_mode(long index);

/* Returns true if the light should be drawn and its shape is ready. A light bright enough and allowed
   in this view must pass shape preparation. A light for small views (_view_mode_small) fails in all others.
   It must lie in a cluster unless its tag sets both the first-person and camera-following flags.
   After false, shape is untouched if the light is off, too dim or not allowed, and filled in if a later test fails. */
bool __fastcall light_should_draw(long index, s_light_shape *shape);

/* Returns the render queue for a visible part. The view group always uses the view queue.
   Other groups use the lit queue if is_lit is set, then the shadow caster queue if
   casts_shadow is set. With neither flag set they get NONE. */
long __fastcall render_queue_choose(long group, bool is_lit, bool casts_shadow);

/* Returns the vertex memory of a decal cache block, marked as just used, for writing. */
void *__fastcall decal_vertex_cache_get_vertices(long index);

/* Draws one decal layer (e_decal_layer) in visible clusters. A decal and its copies in neighboring clusters form a
   group, which is drawn at most once per view. */
void __fastcall decals_draw_layer(long layer);

#endif
