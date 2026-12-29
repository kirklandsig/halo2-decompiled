/* Manages lights placed by the level, attached to objects or created by effects.
   An attachment follows a marker, a named position and orientation on a model node.
   A weapon, parent or holder can supply the marker. A failed world search uses the object's first node.
   An effect light can follow a node without becoming an attachment.
   The light partition lists the lights that reach each cluster, a region of the level.
   The renderer uses these lists to find lights for drawing, including their beams and lens flares.
   It computes distance fades for every lit light in the pool. */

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

/* Connects every lit light that hangs on no object to the map. A light can be connected
   even if it gets no links in the light partition. */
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

/* Returns true if the light is lit, its radius and distance fade exceed 0.0001
   and at least one color has a squared RGB length above 0.05. */
bool __fastcall light_is_bright_enough(long index);

/* Returns the index of the light whose scenario placement has the given name index, or NONE. */
long __fastcall light_find_by_scenario_name(short name_index);

/* Lists the lights that follow the camera in first person and are allowed in this view, and returns
   their number, at most maximum. The interface view (NONE) returns zero.
   All numbered views use the same search. */
long __fastcall lights_collect_first_person(long view_index, long *indices, long maximum);

/* Works out the distance fades of every lit light for the current camera. */
void __fastcall lights_update_distance_fades();

/* Fills in the drawing part of a shape from the light's frame. A sphere has both radii scaled by
   frame->radius_scale and is drawn with the larger one. Other shapes get their direction, slopes,
   near and far distances and the sizes at the light and at the far distance. A bitmap multiplies
   their height-to-width ratio by its own. The origin lies at the light. For a light that widens
   from a width of its own, the origin moves behind the light if the horizontal slope exceeds 0.0001. */
void __fastcall light_shape_compute_extents(
	s_light_frame const *frame, s_light_shape *shape, s_light_settings const *definition);

/* Fills shape for drawing and returns true if the radius, or both the far distance
   and far diagonal, exceed 0.0001. Leaves shape untouched and returns false if the
   light is not lit, a script has turned off the rendering of lights or the game
   suppresses the light. With respect_engine, multiplayer games starting with seven
   or more players suppress lights unless marked always enabled. */
bool __fastcall light_prepare_for_render(long light_index, s_light_shape *shape, bool respect_engine);

/* Requests the flare and beam of a lit light allowed in this view, ignoring the requested visibility flags.
   An attachment's flare needs a marker and uses the first match. A weapon with a parent tries first-person markers
   first. A zero marker name allows the first node as a fallback. Other flares and all beams start at the light. */
void __stdcall light_submit_lens_flare(long light_index, long unused_requested_flags);

/* Builds cameras to find the clusters visible from the light and writes the camera count to count.
   Provide space in cameras for six of them for a sphere, one for each face of a cube around it.
   Other shapes need one camera looking along the light. For these shapes, a zero origin_offset
   causes a division by zero when computing the camera bounds. */
void __stdcall light_shape_build_projections(
	s_light_frame const *frame, s_light_shape const *shape, s_planar_camera *cameras,
	short *count);

/* Takes a lit light out of the cluster partition. */
void __fastcall light_remove_from_cluster_partition(long light_index);

/* Takes out of the cluster partition every connected light that hangs on no object. */
void __fastcall lights_disconnect_unattached();

/* Disconnects and frees a light. With clear_object_flag, the object that an effect put it on keeps its
   mark for such lights only if another one is left there. */
void __stdcall light_disconnect_and_release(long light_index, bool clear_object_flag);

/* Updates a lit light from its marker or node, if any, and tries to link it to
   up to 256 clusters reached by its sphere. It counts as connected even without links. */
void __stdcall light_connect_to_map(long light_index);

/* Creates lights with valid scenario placements. A flare-only light needs a lens flare. So does a
   placement for creation on request, unless game_mode is 4 or 5, which have no name in
   e_game_mode. */
void __fastcall lights_create_from_scenario(long game_mode);

/* Allocates the light pool and globals. A successful pool allocation sets up the cluster partition. */
void __fastcall lights_pool_create();

/* Takes the lit effect lights on an object out of the cluster partition, connects them to the map,
   or does both in that order, as the two switches ask. Returns the number of all effect lights on
   the object, lit or not, even with both switches off. */
long __stdcall lights_reconnect_on_object(long object_index, byte remove_from_partition, byte connect);

/* Creates an attachment light and returns its index or NONE. The named object function
   blends colors and intensity. The object tint selected by color_index has no effect.
   Flare-only attachments require a lens flare and start disabled. A game_mode_restriction
   of 2 allows only game modes 4 and 5, unnamed in e_game_mode. */
long __stdcall light_create_for_attachment(
	long tag_index, long object_index, short attachment_index, long function_name, short color_index);

/* Updates every light and deletes lights past their lifetime. If an object's late update flag
   requests an update after physics, removes its connected lights from the cluster partition
   and connects them again. */
void __fastcall lights_advance_tick();

/* Creates an effect light and returns its index or NONE. With object_index NONE,
   supply world position and axes. Otherwise supply a valid object node index and
   position and axes relative to that node. The scale sets the initial blend fraction. */
long __fastcall light_create_for_effect(
	long tag_index, long object_index, long node_index, point3f const *position, vector3f const *forward,
	vector3f const *up, real scale);

#endif
