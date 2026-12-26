/* Builds geometry lists for the current view, lights and shadows. */

#ifndef RENDER_VISIBILITY_LISTS_H
#define RENDER_VISIBILITY_LISTS_H

#include "base_definitions.h"

class c_havok_block_release_view;
struct s_visible_geometry_entry;
struct s_word_bit_iterator;
struct s_bit_vector_pool;
union point3f;
struct s_geometry_visibility_list;
struct s_light_shape;
struct s_object_render_batch;

/* Returns the vertex memory of a decal cache block, marked as just used, for writing. */
void *__fastcall decal_vertex_cache_get_vertices(long index);

/* Supplies the bounds the vertex shader uses to unpack compressed model vertices. */
void __fastcall visible_geometry_set_vertex_bounds(s_visible_geometry_entry const *source, word const *type);

c_havok_block_release_view *__fastcall havok_get_memory_allocator(void);

/* Returns the cached first-person model count, or checks for a render model on the object. */
short __fastcall object_get_render_model_count(long object_index, bool uses_first_person_models);

/* Gives the number of the next set bit in an array of words, or false at the end. */
bool __fastcall word_bit_iterator_next(s_word_bit_iterator *iterator, long *out);

/* Clears the visible nodes of placed objects when a new level section becomes active. */
void placement_visible_nodes_clear(void);

/* Adds the object that carries a light to those that the light shines on, and with casts_shadow to those that
   cast a shadow in it. It is the biped, or else the topmost object, that the light's own object is attached
   to. */
void __fastcall visibility_object_lists_add_light_carrier(
	s_bit_vector_pool *query, bool casts_shadow, long object_index);

/* Empties the lists of first-person geometry and of the lights that fall on it, for a new view. */
void __fastcall first_person_geometry_reset(void);

/* Selects queue 0 for the view, 1 for lit geometry or 2 for shadow casters. NONE skips the entry. */
long __fastcall render_queue_choose(long index, bool first, bool second);

/* Asks for the resources of a cluster and of every cluster that may be seen from it. */
void __fastcall cluster_predict_visible_resources(long cluster_index);

/* Requests resources for the given cluster and for unseen neighbors potentially visible from it. */
void __fastcall cluster_predict_adjacent_resources(long cluster_index);

/* Where the baked light of visible geometry comes from. It is also the shader variant of the lightmap stage. */
enum e_lightmap_kind
{
	_lightmap_kind_bitmap = 0,  /* a cluster or an instance of level geometry, from its lightmap */
	_lightmap_kind_vertex_colors = 1,
	_lightmap_kind_object = 2,
	_lightmap_kind_none = 3,
};

/* Selects baked lighting for a cluster, individual vertices or an object, or disables it. */
long __fastcall visible_geometry_get_lightmap_kind(long object_index, long tag, long instance);

/* Asks for the geometry of the chosen sections of a model and tells whether all of it is loaded. */
bool __fastcall render_model_sections_are_loaded(long tag, byte const *indices);

/* Gives the value of a switch of the shader inputs, from the light or the material that is drawn. */
long __fastcall shader_external_index_get(long switch_index, dword stage_mask);

/* Finds the leaf and cluster containing the point. A miss preserves the previous pair if both are valid. */
bool __fastcall camera_find_cluster(point3f *point, long *cluster, long *leaf);

/* Checks whether the root object belongs to the local player in first-person view. */
bool __fastcall object_is_in_first_person_view(long object_index);

/* Tells whether a light may be seen, as some shine only in first person and some only in third person. */
bool __fastcall light_allowed_in_view_mode(long index);

/* Fills in the sort levels of the transparent parts of an object drawn as one model: for each region that of
   the object's variant. Without a variant, and for several models, all are 0. */
void __fastcall object_get_variant_sort_levels(long object_index, s_object_render_batch *batch, long model_count);

/* Resets frame counters and each view's last cluster and leaf. Initializes draw lists and object render
   states. */
void render_globals_setup(void);

/* Turns the packed whole-number position of a placed object into its place within an 8-unit cell. */
point3f *__fastcall placement_unpack_position(dword a, dword b, dword c, point3f *out);

/* Starts a new geometry list for the view. Light and shadow passes preserve the view entries. */
void __fastcall visible_geometry_reset(void);

/* Locates the section for a model, a cluster or an instance of level geometry. */
void *__fastcall visible_geometry_get_section_info(short index, bool instance);

/* Marks visible subparts. Only the first list can use pairs of indices to specify inclusive ranges. */
void __fastcall visible_geometry_mark_subparts(
	short index, bool ranges, s_geometry_visibility_list const *first,
	s_geometry_visibility_list const *second);

/* Builds the visible geometry list from the visible clusters, instanced pieces and objects. */
void __stdcall visible_geometry_collect(bool enabled);

/* Includes the viewer's unit in the first-person camera query and records the clusters seen. Placed
   objects have a separate visibility test when enabled. */
void __fastcall render_view_build_visibility(long local_player_index);

/* Where the parts of an entry are tested, a part needs at least one marked subpart. Otherwise it is always
   visible. */
bool __fastcall visible_geometry_part_is_visible(dword const *mask, short index, long part_index);

/* Prepares the shape of a light and tells whether to draw it: if it is bright enough and may be seen in this
   view. */
bool __fastcall light_should_draw(long index, s_light_shape *shape);

/* Fills in the models to draw for an object: their sections, their matrices and their light. screen_size is the
   size of the object on the screen in pixels. */
void __fastcall object_render_batch_prepare(
	bool ignores_first_person, long query_mode, long object_index, real distance, real screen_size,
	s_object_render_batch *record, point3f const *center, bool is_in_sky);

/* Draws the decals of one layer in all visible clusters. */
void __fastcall decals_draw_layer(long layer);

extern void *g_placement_visible_node_count;
extern bool g_decal_color_pending;
extern byte g_decal_current_color[4];
extern long g_render_world_view_count;
extern long g_render_layer_identifier;

#endif
