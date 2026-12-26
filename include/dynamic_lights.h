/* Lights placed by the level, attached to objects or created by effects. The renderer finds them
   by cluster, fades them with distance and draws their beams and lens flares. */

#ifndef DYNAMIC_LIGHTS_H
#define DYNAMIC_LIGHTS_H

#include "base_definitions.h"

struct s_light_settings;
struct s_light_shape;
struct s_light_frame;
struct s_planar_camera;
union point3f;
union vector3f;
struct s_record_pool;

extern s_record_pool *g_lights;

/* Empties the light pool and the light partition and sets the light globals back to their start values. */
void __fastcall lights_reset();

/* Connects to the map every light that hangs on no object. */
void __fastcall lights_connect_unattached();

/* Keeps only lights created as object attachments. Deletes scenario lights and all effect lights,
   including those that follow an object's node. */
void __fastcall lights_delete_except_attachments();

/* Deletes the lights that effects put on the nodes of an object that is being deleted. */
void __stdcall lights_on_object_deleted(long object_index);

/* Copies the kind and sizes of a light shape from the light definition. */
void __fastcall light_shape_from_definition(s_light_settings const *definition, s_light_shape *shape);

/* Returns how far the light switch that scripts set (hs_lights_set_switch) is on, from 0 to 1. A change
   takes one second. */
real __fastcall light_switch_get_fraction();

/* Marks a light as met in the current visibility pass and tells whether this was the first time. */
bool __fastcall light_mark_visited(long index);

/* A lit light needs radius and distance fade above 0.0001 and a squared RGB length above 0.05
   for at least one of its two colors. */
bool __fastcall light_is_bright_enough(long index);

/* Finds the light whose scenario placement has the given name index, or NONE. */
long __fastcall light_find_by_scenario_name(short name_index);

/* Returns the number of first-person lights listed, up to maximum. They must follow the camera and
   be allowed in this view. NONE for player_index returns zero. Other indices all use the same search. */
long __fastcall lights_collect_first_person(long player_index, long *indices, long maximum);

/* Works out the distance fades of every lit light for the current camera. */
void __fastcall lights_update_distance_fades();

/* Scales both sphere radii by frame->radius and uses the larger one for drawing.
   For directional lights, computes the origin, direction, slopes and near and far sizes.
   A bitmap multiplies the height-to-width ratio by its own height-to-width ratio. */
void __fastcall light_shape_compute_extents(
	s_light_frame const *frame, s_light_shape *shape, s_light_settings const *definition);

/* Leaves shape untouched and returns false for disabled or unlit lights. With respect_engine,
   a multiplayer game that started with seven or more players also suppresses lights unless marked
   always enabled. Otherwise fills shape and returns whether it has measurable extent. */
bool __fastcall light_prepare_for_render(long light_index, s_light_shape *shape, bool respect_engine);

/* For a lit light allowed in this view, queues its flare at the first matching marker or at the
   light itself when no marker is specified. Also submits its beam if defined. */
void __stdcall light_submit_lens_flare(long light_index, long unused);

/* Builds the projections of a light, each a camera of the visibility search: six for a sphere, one for each
   face of a cube round it, and one along its direction for the other kinds. */
void __stdcall light_shape_build_projections(
	s_light_frame const *frame, s_light_shape const *shape, s_planar_camera *entries,
	short *count);

/* Takes a lit light out of the cluster partition. */
void __fastcall light_remove_from_cluster_partition(long light_index);

/* Takes out of the cluster partition every connected light that hangs on no object. */
void __fastcall lights_disconnect_unattached();

/* Disconnects and frees a light. With clear_object_flag, the object that an effect put it on keeps its
   mark for such lights only if another one is left there. */
void __stdcall light_disconnect_and_release(long light_index, bool clear_object_flag);

/* Brings a lit light to the place of its marker or its node and enters it in the clusters that its sphere
   reaches. */
void __stdcall light_connect_to_map(long light_index);

/* Creates lights with valid scenario placements. An on-request placement needs a lens flare
   unless game_type is 4 or 5. A flare-only light always needs a lens flare. */
void __fastcall lights_create_from_scenario(long game_type);

/* Creates the pool of lights, the light globals and the partition of lights by cluster. */
void __fastcall lights_pool_create();

/* Takes the lights that effects put on an object out of the partition, connects them again, or both, and
   returns their number even when both switches are off. */
long __stdcall lights_reconnect_on_object(long object_index, byte remove_from_partition, byte update);

/* Returns the new attachment light's index or NONE. The object function named by function_name
   blends the colors and intensity. color_index selects an object tint.
   A flare-only light needs a lens flare. A game_type_restriction of 2 allows only game types 4 and 5. */
long __stdcall light_create_for_attachment(
	long tag_index, long object_index, short attachment_index, long function_name, short color_index);

/* Updates every light. One in the cluster partition is taken out and connected again if its object is
   updated after the physics, and one past its lifetime is deleted. */
void __fastcall lights_advance_tick();

/* Creates the light of an effect part, in the world or on a node of an object, and returns its index or
   NONE. With object_index NONE the position and axes are in world space, otherwise relative to the node.
   The scale sets the initial blend fraction. */
long __fastcall light_create_for_effect(
	long tag_index, long object_index, long node_index, point3f const *position, vector3f const *forward,
	vector3f const *up, real scale);

#endif
