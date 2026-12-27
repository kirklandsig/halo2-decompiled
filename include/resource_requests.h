/* Local cameras blend between commands and predict what the game will need to draw and play.
   Visibility, fog and open doors affect the view. Tags list geometry, lighting, textures and sounds.
   Also declares geometry part lookup (geometry_part_list_find_index) and structure instance collision
   shape construction (structure_bsp_build_instance_shapes).
   camera_observer_update_all does the work of a frame. */

#ifndef RESOURCE_REQUESTS_H
#define RESOURCE_REQUESTS_H

#include "base_definitions.h"

/* These modes change which parts of a tag's prediction list the game requests. */
enum e_predicted_resource_mode
{
	_predicted_resources_all = 0,
	/* Skip ordinary and lightmap bitmaps. Use only the first detail level of each version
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

/* Returns the address of the section's s_draw_geometry, or zero if the geometry cache does not hold it. Marks its
   block as used. Without a cache the geometry is always there. */
long __fastcall structure_geometry_get_address(s_structure_geometry_resource *resource);

/* Clears a camera command and gives it the default axes and field of view. */
void __fastcall camera_command_set_defaults(s_camera_command_defaults_view *state);

/* Starts the waits for loading that were requested, and clears both requests. Outside multiplayer, a request starts
   a three-frame countdown for geometry and textures. Matching loads are urgent and wait on the last frame. A full
   wait takes precedence over one for the structure alone. */
void __fastcall resource_loading_start_requested_waits(void);

/* Locates each active camera in the new structure. After play starts, a change outside a cutscene also
   requests a short wait for geometry and textures. */
void camera_observer_cameras_enter_level_part(void);

/* Finds the clusters that may be seen from a starting cluster with the doors as they stand. Writes one bit per
   cluster, rounded up to whole dwords. Without doors, copies the starting cluster's
   visibility row. Otherwise starts with doors shut and adds what open doors reveal within that row
   until stable. If the table has no closed-door rows, uses the ordinary rows for both. */
void __fastcall cluster_get_visible_clusters(
	short start_cluster, s_cluster_visibility_bits_view const *table, dword *output);

/* Returns true if the cluster has the requested fog or the global fog override accepts the cluster.
   The cluster can name the fog directly in the palette or through a fog plane.
   A fog_tag_index of NONE accepts any fog. The override (g_fog_cluster_flags.all_clusters)
   accepts any valid cluster. A missing scenario, structure or cluster always fails. */
bool __fastcall cluster_contains_fog(long cluster_index, long fog_tag_index);

/* Resets one local camera to the default view and marks it as awaiting its first command.
   Leaves the command pointer and blend derivatives intact. */
void __stdcall camera_observer_reset(void *observer_memory);

/* Resets every local camera, forgets the saved structure and clusters and marks the next update
   for a full prediction. */
void camera_observer_cameras_reset_all(void);

/* Finds the first part containing strip_index and its offset within the part. A miss sets part_index
   to NONE and leaves part_offset alone. The separate zero_out always receives zero. */
void __fastcall geometry_part_list_find_index(
	long strip_index, s_geometry_part_list const *list, long *zero_out, long *part_index, long *part_offset);

/* Requests the resources selected by the mode from a tag's list and returns true if all the geometry,
   lighting and sound checks pass. Ordinary textures do not count. Lightmap bitmaps do.
   Geometry counts as ready only if already linked to a cache block. For sound, checks the first
   chunk of each variation, called a permutation, without starting a read.
   Processes the whole list in any case. */
bool __fastcall predicted_resources_request(s_predicted_resource_block const *block, short mode);

/* Requests the cluster's list without instance geometry, or just one instance definition's geometry.
   Ignores other structures and indices outside the selected list, including NONE. */
void __fastcall structure_bsp_request_resources(short bsp_index, long resource_index, bool request_instance_definition);

/* Requests the geometry of one section of a render model. A tag of NONE does nothing and a section of NONE requests
   all sections. On a change of model, also predicts every shader bitmap and requests the first light transfer block,
   even for an invalid section. That block holds lighting weights for the model's vertices. */
void __fastcall render_model_request_resources(long tag_index, long section_index);

/* Requests the texture of every bitmap in each referenced tag, skipping references to NONE. */
void __fastcall bitmap_references_request_textures(s_bitmap_tag_reference_list const *block);

/* Builds collision shapes for instance definitions that have collision surfaces. */
void __fastcall structure_bsp_build_instance_shapes(long tag_index);

/* Moves the camera of every local player by one frame and requests the resources that it will need soon. Even a zero
   time step accepts new commands. After camera effects, the frame that follows a reset requests all resources of the
   camera's cluster and of those that it can potentially see. Later frames skip bitmaps. They cover the camera's
   cluster and unseen clusters that it can potentially see, found through the portals of the clusters seen in the last
   draw and of the clusters just requested. Cutscenes leave these requests out but still use up the reset.
   camera_observer_build_view makes requests of its own when a camera enters another cluster, in cutscenes too. */
void __stdcall camera_observer_update_all(real elapsed_seconds);

#endif
