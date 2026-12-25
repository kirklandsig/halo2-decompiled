/* The state and attachments of dynamic lights. */

#ifndef DYNAMIC_LIGHTS_H
#define DYNAMIC_LIGHTS_H

#include "base_definitions.h"

struct s_light_definition_ab;
struct s_light_shape_ab;
struct s_light_frame_ab;
struct s_light_projection_ab;
union point3f;
union vector3f;
struct s_record_pool;

/* Empties the light pool and the light partition and sets the light globals back to their start values. */
void __fastcall lights_reset();

/* Connects to the map every light that hangs on no object. */
void __fastcall lights_connect_unattached();

/* Deletes every light that is not an attachment of an object. */
void __fastcall lights_delete_except_attachments();

/* Deletes the lights that effects put on the nodes of an object that is being deleted. */
void __stdcall lights_on_object_deleted(long object_index);

/* Copies the kind and sizes of a light shape from the light definition. */
void __fastcall light_shape_from_definition(s_light_definition_ab const *definition, s_light_shape_ab *shape);

/* Returns how far the light switch that scripts set (hs_lights_set_switch) is on, from 0 to 1. A change
   takes one second. */
real __fastcall light_switch_get_fraction();

/* Marks a light as met in the current visibility pass and tells whether this was the first time. */
bool __fastcall light_mark_visited(long index);

/* Tells whether a light is lit, has a size, is not faded out and has a color bright enough to draw. */
bool __fastcall light_is_bright_enough(long index);

/* Finds the light whose scenario placement has the given name index, or NONE. */
long __fastcall light_find_by_scenario_name(short name_index);

long __fastcall lights_collect_first_person(long object_index, long *indices, long maximum);

/* Works out the distance fades of every lit light for the current camera. */
void __fastcall lights_update_distance_fades();

/* Works out the origin, direction, slopes and near and far sizes of a light shape from the frame of the
   light. The bitmap of the definition, if it has one, changes the height by its own proportions. */
void __fastcall light_shape_compute_extents(
	s_light_frame_ab const *frame, s_light_shape_ab *shape, s_light_definition_ab const *definition);

/* Fills in the shape of a lit light for drawing, and tells whether it is enabled and covers anything. */
bool __fastcall light_prepare_for_render(long light_index, s_light_shape_ab *shape, bool respect_engine);

/* Queues the flare (+0x94) at the first matching marker or, for lights without an attachment, at the light
   itself. */
void __stdcall light_submit_lens_flare(long light_index, long unused);

/* Builds the projections of a light, each a camera matrix with the outline of its view on the plane at
   distance 1: six for a sphere, one for each face of a cube round it, and one along its direction for
   the other kinds. */
void __stdcall light_shape_build_projections(
	s_light_frame_ab const *frame, s_light_shape_ab const *shape, s_light_projection_ab *entries,
	short *count);

/* Takes a lit light out of the cluster partition. */
void __fastcall light_remove_from_cluster_partition(long light_index);

/* Takes out of the cluster partition every connected light that hangs on no object. */
void __fastcall lights_disconnect_unattached();

/* Disconnects and frees a light. With clear_object_flag, the object that an effect put it on keeps its
   mark for such lights (bit 0x40) only if another one is left there. */
void __stdcall light_disconnect_and_release(long light_index, bool clear_object_flag);

/* Updates a lit light from its marker or parent node and adds its bounding sphere to the partition. */
void __stdcall light_connect_to_map(long light_index);

/* Tries each scenario placement with a valid palette tag. Game option states 4 and 5 set force in
   light_create_from_placement. */
void __fastcall lights_create_from_scenario(long mode);

/* Creates the pool of 350 lights, the light globals and the partition of lights by cluster. */
void __fastcall lights_pool_create();

/* Takes the lights that effects put on an object out of the partition, connects them again, or both, and
   returns their number. */
long __stdcall lights_reconnect_on_object(long object_index, byte remove_from_partition, byte update);

/* The attachment index is node_index. */
long __stdcall light_create_for_attachment(
	long tag_index, long object_index, short node_index, long name, short value);

/* Updates every light. One in the cluster partition is taken out and connected again if its object is
   updated after the physics (bit 0x4 of the object header's flags), and one past its lifetime is
   deleted. */
void __fastcall lights_advance_tick();

/* Creates the light of an effect part, in the world or on a node of an object, and returns its index or
   NONE. The position and axes are relative to the node when attached. The scale sets the initial blend
   fraction. */
long __fastcall light_create_for_effect(
	long tag_index, long object_index, long node_index, point3f const *position, vector3f const *forward,
	vector3f const *up, real scale);

extern s_record_pool *g_lights;

#endif
