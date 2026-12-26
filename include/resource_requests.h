/* Local cameras blend between commands and use their positions to predict which resources to load. */

#ifndef RESOURCE_REQUESTS_H
#define RESOURCE_REQUESTS_H

#include "base_definitions.h"

struct s_structure_geometry_resource;
struct s_camera_command_defaults_view;
struct s_cluster_visibility_bits_view;
struct s_geometry_part_list;
struct s_predicted_resource_block;
struct s_bitmap_tag_reference_list;

/* Returns the sections directly when the geometry cache is absent. With a cache, returns zero if the block
   is unavailable. */
long __fastcall structure_geometry_get_sections(s_structure_geometry_resource *resource);

/* Clears a camera command and gives it the default axes and field of view. */
void __fastcall camera_command_set_defaults(s_camera_command_defaults_view *state);

/* Outside multiplayer, a request gives geometry and texture loads priority for three frames. The last
   frame waits for the selected loads. A full wait takes precedence when both requests are pending. */
void __fastcall resource_loading_start_requested_waits(void);

/* Locates each active camera in the new structure. After play starts, a change outside a cutscene also
   requests a short wait for geometry and textures. */
void camera_observer_cameras_enter_level_part(void);

/* For clusters with doors, start with the doors shut and add visibility through open doors.
   Repeat until no more clusters appear, keeping only those in the starting cluster's ordinary row. */
void __fastcall cluster_get_visible_clusters(
	short start_cluster, s_cluster_visibility_bits_view const *table, dword *output);

/* NONE accepts any fog. The high bit of a fog reference selects a plane lookup instead of a
   direct index into the scenario palette. */
bool __fastcall cluster_contains_fog(long cluster_index, long fog_tag_index);

/* Resets the camera of one local player to the default view with no command yet. */
void __stdcall camera_observer_reset(void *observer_memory);

/* Resets the camera of every local player and forgets their clusters when a map starts. */
void camera_observer_cameras_reset_all(void);

/* Reports the matching part and the offset within it. A miss sets the part to NONE and leaves offset
   alone. zero always gets 0. */
void __fastcall geometry_part_list_find_index(
	long strip_index, s_geometry_part_list const *list, long *zero, long *range_index, long *offset);

enum e_predicted_resource_mode
{
	_predicted_resources_all = 0,
	_predicted_resources_without_bitmaps = 1,
	_predicted_resources_textures_only_predicted = 2,
	_predicted_resources_without_instances = 3,
};

/* Asks for the listed resources. Ordinary textures do not affect the result. All other requested resources must
   be ready. */
bool __fastcall predicted_resources_request(s_predicted_resource_block const *block, short mode);

/* Asks for the resources of a cluster or the geometry of an instance definition of the current structure. */
void __fastcall structure_bsp_request_resources(short bsp_index, long index, bool request_instance_definition);

/* A section index of NONE requests all sections. Consecutive requests for the same model skip the shader
   bitmaps and light transfer data. */
void __fastcall render_model_request_resources(long tag_index, long section_index);

/* Asks for the textures of every bitmap named in a list of tag references. */
void __fastcall bitmap_references_request_textures(s_bitmap_tag_reference_list const *block);

/* Builds collision shapes for instance definitions that have collision surfaces. */
void __fastcall structure_bsp_build_instance_shapes(long tag_index);

/* Updates each local view before predicting resources from its final position. */
void __stdcall camera_observer_update_all(real elapsed_seconds);

extern real g_camera_observer_time_step;

#endif
