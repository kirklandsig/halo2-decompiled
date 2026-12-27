/* Builds geometry lists for the current view, lights and shadows. Also finds the camera's cluster (a region of the
   level), requests the resources of clusters, decides which lights to draw, prepares object models and draws decals.
   Start with render_view_build_visibility for what the camera sees, visible_geometry_collect for the lists and
   object_render_batch_prepare for the models. */

#ifndef RENDER_VISIBILITY_LISTS_H
#define RENDER_VISIBILITY_LISTS_H

#include "base_definitions.h"

/* Where the baked light of visible geometry comes from. It is also the shader variant of the lightmap stage. */
enum e_lightmap_kind
{
	_lightmap_kind_bitmap = 0,  /* a cluster or an instance of level geometry, from its lightmap */
	_lightmap_kind_vertex_colors = 1,
	_lightmap_kind_object = 2,
	_lightmap_kind_none = 3,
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

extern long g_placement_visible_node_count;
extern bool g_decal_color_pending;
extern byte g_decal_current_color[sizeof(dword)];  /* packed vertex color */
extern long g_render_world_view_count;
extern long g_render_layer_identifier;

/* Resets frame counters and each view's last cluster and leaf. Initializes draw lists and object render
   states. */
void render_globals_setup(void);

/* Writes the next set bit's zero-based index, removes that bit from the iterator and returns true.
   At the end it returns false without changing bit_index. */
bool __fastcall word_bit_iterator_next(s_word_bit_iterator *iterator, long *bit_index);

/* Finds the leaf of the level's tree that contains the point, writes its leaf and cluster indices and returns true.
   A miss returns false and keeps the previous pair if both indices are valid. Otherwise it sets both to NONE. */
bool __fastcall camera_find_cluster(point3f *point, long *cluster, long *leaf);

/* Builds visibility for the current camera and records the clusters it sees.
   local_user_index is a local user slot from 0 to 3, or NONE.
   In first person the query adds that user's unit if the search misses it and the object list
   has room before its last slot. Placed objects have a separate visibility test when enabled. */
void __fastcall render_view_build_visibility(long local_user_index);

/* Requests all predicted resources for the cluster and every cluster potentially visible from it. Skips NONE. */
void __fastcall cluster_predict_visible_resources(long cluster_index);

/* Requests resources other than bitmaps for the given cluster and nearby unseen clusters.
   The search starts at clusters already seen this frame. It requests an unseen neighbor
   only if that neighbor is potentially visible from the given cluster. Skips NONE. */
void __fastcall cluster_predict_adjacent_resources(long cluster_index);

/* Clears the visible nodes of placed objects when a new level section becomes active. */
void placement_visible_nodes_clear(void);

/* Each cell of the placement tree is a cube measured in world units. */
#define k_placement_cell_width 8.0f
#define k_placement_cell_half_width 4.0f

/* Decodes 10-bit x and y and 12-bit z into offsets from 0 to 8 world units within the cell. Returns out. */
point3f *__fastcall placement_unpack_position(dword packed_x, dword packed_y, dword packed_z, point3f *out);

/* Starts a new geometry list for the view. Light and shadow passes preserve the view entries. */
void __fastcall visible_geometry_reset(void);

/* Builds the list from visible clusters, instances and objects. With includes_children set,
   the renderer also visits attached objects unless the parent uses first-person models. */
void __stdcall visible_geometry_collect(bool includes_children);

/* Returns the s_geometry_part_summary of visible geometry entry index. A model uses its own section.
   For level geometry, instance selects an instance's definition instead of a cluster. */
void *__fastcall visible_geometry_get_section_info(short index, bool instance);

/* Marks the subparts of visible geometry entry index that either list names. leaf_indices always holds single
   subparts. With ranges set, each pair in enclosed gives the inclusive limits of a run in the visibility tree.
   Otherwise enclosed holds single subparts as well. */
void __fastcall visible_geometry_mark_subparts(
	short index, bool ranges, s_geometry_visibility_list const *enclosed,
	s_geometry_visibility_list const *leaf_indices);

/* Returns true if the part is visible. An entry that tests individual parts requires at least one
   marked subpart. Otherwise every part is visible. */
bool __fastcall visible_geometry_part_is_visible(dword const *mask, short index, long part_index);

/* Sets vertex decompression from the model's bounds and section flags. A part that skips the lightmap forces
   compressed positions. If the entry has no model or bounds, the shader uses unit scales and zero offsets. */
void __fastcall visible_geometry_set_vertex_bounds(s_visible_geometry_entry const *source, word const *part_type);

/* Returns the baked lighting source. With a render model tag, instance is the object's lightmap entry.
   With tag NONE, it is a level geometry instance. k_no_visible_instance selects ordinary object lighting
   or a cluster lightmap respectively. Without a matching level lightmap, only objects lit by script
   get object lighting. Others get _lightmap_kind_none. */
long __fastcall visible_geometry_get_lightmap_kind(long object_index, long tag, long instance);

/* Returns the value of the shader input switch selected by switch_index, which must be 0 through 7.
   Switches 0 and 1 count halvings of the light colors. Switches 2 and 3 come from the light tag.
   Switches 4 and 5 give the secondary color mode and material switch. Switch 6 tests for an enabled
   second color in the second-color stage of stage_mask. Switch 7 tests whether the light tag
   permits a second color. */
long __fastcall shader_external_index_get(long switch_index, dword stage_mask);

/* Empties the lists of first-person geometry and of the lights that fall on it, for a new view. */
void __fastcall first_person_geometry_reset(void);

/* Returns true if the camera is in first person and the local player controls the biped
   at the root of the object's attachment chain. */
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

/* Fills the transparent sort levels for the object's model regions. For a single model it copies
   the levels from the object's variant. Without a variant or with several models it sets every level to zero. */
void __fastcall object_get_variant_sort_levels(long object_index, s_object_render_batch *batch, long model_count);

/* Prepares sections, matrices and lighting for the object's drawable models.
   The first model can use a different detail level from the one initially requested.
   Later models must use the initially requested level.
   Skips models without usable sections or render memory. screen_size is the scaled diameter
   of the bounding sphere projected onto the screen, in pixels. Sky models use transformed nodes. */
void __fastcall object_render_batch_prepare(
	bool ignores_first_person, long query_mode, long object_index, real distance, real screen_size,
	s_object_render_batch *record, point3f const *center, bool is_in_sky);

/* Adds the light's carrier to the query as a lit object. With casts_shadow set, it also marks the carrier
   as a shadow caster. The search starts at object_index and follows parents until it reaches a biped
   or an object without a parent. NONE adds nothing. */
void __fastcall visibility_object_lists_add_light_carrier(
	s_visibility_query *query, bool casts_shadow, long object_index);

/* Returns true if the light's first-person and third-person restrictions allow it in this view.
   A light counts as first-person only if it has an attachment slot and its owner passes
   object_is_in_first_person_view. NONE returns false. */
bool __fastcall light_allowed_in_view_mode(long index);

/* Returns true if the light should be drawn and its shape is ready.
   A light bright enough and allowed in this view goes through shape preparation.
   Preparation and the view size and cluster tests must all pass. The cluster test accepts a light
   outside all clusters if its tag sets both the first-person and camera-following flags. */
bool __fastcall light_should_draw(long index, s_light_shape *shape);

/* Returns the render queue for a visible part. The view group always uses the view queue.
   Other groups use the lit queue if is_lit is set, then the shadow caster queue if
   casts_shadow is set. With neither flag set they get NONE. */
long __fastcall render_queue_choose(long group, bool is_lit, bool casts_shadow);

/* Returns the vertex memory of a decal cache block, marked as just used, for writing. */
void *__fastcall decal_vertex_cache_get_vertices(long index);

/* Draws the decals of one layer in all visible clusters. */
void __fastcall decals_draw_layer(long layer);

#endif
