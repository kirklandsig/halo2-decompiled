/* Local cameras blend between commands and predict what the game will need to draw and play.
   Start at camera_observer_update_all for a frame and at predicted_resources_request for the list of geometry,
   lighting, textures and sounds that a tag (a map asset) predicts.
   The level (the structure) is divided into clusters, such as rooms. Portals are the openings between them, and
   doors in portals affect which clusters can be seen (cluster_get_visible_clusters).
   Also declares a fog test, the lookup of a geometry part and collision shapes for structure instances, which are
   repeated pieces of level geometry. */

#ifndef RESOURCE_REQUESTS_H
#define RESOURCE_REQUESTS_H

#include "base_definitions.h"

/* These modes change which parts of a tag's prediction list the game requests. */
enum e_predicted_resource_mode
{
	_predicted_resources_all = 0,
	/* Skip ordinary and lightmap bitmaps. Use only the farthest detail level of each version
	   of each model region. Each version is called a permutation. */
	_predicted_resources_without_bitmaps = 1,
	/* Request ordinary textures at full size and raised priority without waiting. Other requests still run. */
	_predicted_resources_prioritize_textures = 2,
	/* Skip structure instance geometry but still request its lighting. */
	_predicted_resources_without_instances = 3,
};

struct s_structure_geometry_resource;
struct s_camera_command_defaults_view;
struct s_cluster_visibility_bits_view;
struct s_geometry_part_list;
struct s_predicted_resource_block;
struct s_bitmap_tag_reference_list;

/* Elapsed seconds multiplied by the camera time scale for this update. */
extern real g_camera_observer_time_step;

/* Returns the address of the section's s_draw_geometry. With a cache, marks an existing block as used and
   returns zero until its data is ready. Starts no read. Without a cache, returns the stored address unchecked. */
long __fastcall structure_geometry_get_address(s_structure_geometry_resource *resource);

/* Clears a camera command and gives it the default axes and field of view. */
void __fastcall camera_command_set_defaults(s_camera_command_defaults_view *command);

/* Starts requested waits for geometry and textures outside multiplayer. Clears both requests.
   For three frames, loads covered by the wait can also evict blocks that were in use a few frames ago, and on the
   last frame the game waits for them. A full wait takes precedence. A structure wait covers structure and
   lightmap geometry and k_cache_format_awaited_with_structure textures. Neither covers optional geometry
   reads or textures that are requested at full size only. */
void __fastcall resource_loading_start_requested_waits(void);

/* Locates each active camera in the new structure. After play starts, a change outside a cutscene also
   requests a short wait for geometry and textures. */
void camera_observer_cameras_enter_level_part(void);

/* Finds the clusters that may be seen from a starting cluster with the doors as they stand. Writes one bit per
   cluster, rounded up to whole dwords. Without doors, copies the starting cluster's
   visibility row. Otherwise starts with doors shut and adds what open doors reveal within that row
   until stable. If the table has no closed-door rows, uses the ordinary rows for both. */
void __fastcall cluster_get_visible_clusters(
	short start_cluster, s_cluster_visibility_bits_view const *structure, dword *output);

/* Returns true if the cluster has the requested fog or g_fog_cluster_flags.all_clusters is set.
   Fog references select palette entries directly or through a plane. A fog_tag_index of NONE accepts any reference.
   A cluster index of NONE or a missing scenario or structure always returns false. */
bool __fastcall cluster_contains_fog(long cluster_index, long fog_tag_index);

/* Resets one local camera to the default view and marks it as awaiting its first command.
   Leaves the command pointer and blend derivatives intact. Does not request full prediction. */
void __stdcall camera_observer_reset(void *observer_memory);

/* Resets all local cameras and forgets the saved structure and clusters. Only the next update
   requests full prediction, and a cutscene or missing cluster can prevent it. */
void camera_observer_cameras_reset_all(void);

/* Finds the first part of a mesh containing strip_index, a position among the mesh's vertex indices, and the
   offset within the part. A miss sets part_index to NONE and leaves part_offset alone. The separate zero_out
   always receives zero. */
void __fastcall geometry_part_list_find_index(
	long strip_index, s_geometry_part_list const *list, long *zero_out, long *part_index, long *part_offset);

/* Requests the whole list as the mode (e_predicted_resource_mode) allows. Returns true if all selected geometry,
   lighting and sound checks pass. Ordinary textures do not count. Missing or mismatched lightmaps pass.
   Geometry and vertex colors need valid blocks already linked to cache slots. The cache sets their pointers
   after the read ends without checking the byte count. An assigned lightmap bitmap needs a finished full-size
   read and an open texture request pool. Sound checks the first chunk of each variation without starting
   reads. A read that brought too few bytes counts as finished. */
bool __fastcall predicted_resources_request(s_predicted_resource_block const *block, short mode);

/* Requests the cluster's list without instance geometry, or just one instance definition's geometry.
   Ignores other structures and indices outside the selected list, including NONE. */
void __fastcall structure_bsp_request_resources(short bsp_index, long resource_index, bool request_instance_definition);

/* Requests one model section's geometry. A tag of NONE does nothing. A section of NONE requests all.
   On a model change, even for an invalid section, predicts every shader bitmap and requests
   the first light transfer block, if present. It holds vertex lighting weights. */
void __fastcall render_model_request_resources(long tag_index, long section_index);

/* Requests the texture of every bitmap in each referenced tag, skipping references to NONE. */
void __fastcall bitmap_references_request_textures(s_bitmap_tag_reference_list const *block);

/* Builds collision shapes for instance definitions that have collision surfaces. */
void __fastcall structure_bsp_build_instance_shapes(long tag_index);

/* Moves each local camera for one frame and requests what it may show next. A zero time step still accepts
   commands but leaves the blend where it is. Outside cutscenes, the first update after a new map or a loaded
   game requests full lists for the final camera cluster and all potentially visible clusters. A cutscene uses up
   this first update without those requests. Later updates skip bitmaps and request the camera's own cluster.
   They search from clusters seen in the last draw through the portals of those clusters and newly requested ones
   for unseen clusters that are potentially visible from the camera's cluster.
   Building a view can request resources in cutscenes too: when the camera enters another cluster, or near the
   saved cluster of a player who has no unit. */
void __stdcall camera_observer_update_all(real elapsed_seconds);

#endif
