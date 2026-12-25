/* Builds geometry lists for the current view, lights and shadows. */

#ifndef RENDER_VISIBILITY_LISTS_H
#define RENDER_VISIBILITY_LISTS_H

#include "base_definitions.h"

class c_havok_block_release_view;
struct s_word_bit_iterator;
struct s_bit_vector_pool;
union point3f;
struct s_geometry_visibility_list;
struct s_light_shape;
struct s_object_render_request;

/* Returns the vertex memory of a decal cache block, marked as just used, for writing. */
void *__fastcall decal_vertex_cache_get_vertices(long index);

/* Supplies the bounds the vertex shader uses to unpack compressed model vertices. */
void __fastcall visible_geometry_set_vertex_bounds(dword const *source, word const *type);

c_havok_block_release_view *__fastcall havok_get_memory_allocator(void);

/* Returns the cached first-person model count, or checks for a render model on the object. */
short __fastcall object_get_render_model_count(long object_index, bool uses_first_person_models);

/* Gives the number of the next set bit in an array of words, or false at the end. */
bool __fastcall word_bit_iterator_next(s_word_bit_iterator *iterator, long *out);

/* Clears the visible nodes of placed objects when a new level section becomes active. */
void placement_visible_nodes_clear(void);

/* Follows attachments up to the object to light. The alternate flag also marks it as a shadow caster. */
void __fastcall visibility_object_lists_add_light_carrier(
	s_bit_vector_pool *data, bool alternate, long object_index);

/* Empties the lists of first-person geometry and of the lights that fall on it, for a new view. */
void __fastcall first_person_geometry_reset(void);

/* Selects queue 0 for the view, 1 for lit geometry or 2 for shadow casters. NONE skips the entry. */
long __fastcall render_queue_choose(long index, bool first, bool second);

/* Asks for the resources of a cluster and of every cluster that may be seen from it. */
void __fastcall cluster_predict_visible_resources(long cluster_index);

/* Requests resources for the given cluster and for unseen neighbors potentially visible from it. */
void __fastcall cluster_predict_adjacent_resources(long cluster_index);

/* Selects baked lighting for a cluster, individual vertices or an object, or disables it. */
long __fastcall visible_geometry_get_lightmap_kind(long object_index, long tag, long instance);

/* Asks for the geometry of the chosen sections of a model and tells whether all of it is loaded. */
bool __fastcall render_model_sections_are_loaded(long tag, byte const *indices);

/* Selects an integer shader input. Modes 0 and 1 both return the number of light color halvings. */
long __fastcall shader_external_index_get(long mode, dword flags);

/* Finds the leaf and cluster containing the point. A miss preserves the previous pair if both are valid. */
bool __fastcall camera_find_cluster(point3f *point, long *cluster, long *leaf);

/* Checks whether the root object belongs to the local player in first-person view. */
bool __fastcall object_is_in_first_person_view(long object_index);

/* Flag 0x20 requires the attached object to be in first-person view. Flag 0x40 excludes that view. */
bool __fastcall light_allowed_in_view_mode(long index);

/* Mode 1 copies a value for each model region, using zero for missing entries. Other modes and objects
   without a variant get all zeros. */
void __fastcall object_get_variant_region_values(long object_index, byte *output, long mode);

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

/* With render flag 0x40, a part needs at least one marked subpart. Otherwise it is always visible. */
bool __fastcall visible_geometry_part_is_visible(dword const *mask, short index, long part_index);

/* Checks brightness and view restrictions before preparing the light's shape. A light with flag 0x400 can
   only draw in frame mode 2. */
bool __fastcall light_should_draw(long index, s_light_shape *shape);

/* Builds one batch slot per model. Cached matrices can be reused only for the same frame, view and detail
   level, with no fallback to other sections. */
void __fastcall object_render_batch_prepare(
	bool force, long override, long object_index, real distance, real priority,
	s_object_render_request *record, point3f const *center, bool project_nodes);

/* Draws the decals of one layer in all visible clusters. */
void __fastcall decals_draw_layer(long mode);

extern void *g_placement_visible_node_count;
extern bool g_decal_color_pending;
extern byte g_decal_current_color[4];
extern long g_render_world_view_count;
extern long g_render_layer_identifier;

#endif
