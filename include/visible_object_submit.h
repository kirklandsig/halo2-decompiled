/* The renderer uses each visible object's size on screen and fade to prepare its model and any
   shield or camouflage overlays for drawing. */

#ifndef VISIBLE_OBJECT_SUBMIT_H
#define VISIBLE_OBJECT_SUBMIT_H

struct s_visibility_query;

/* Submits the objects that the query found for drawing, first those whose models have vertex lighting data.
   includes_children also requests the objects attached to them.
   For a light, selecting first-person models triggers a second pass over the object. The first pass clears shadow
   casting and the second requests only a shadow from the ordinary model. */
void __fastcall visibility_submit_objects(s_visibility_query *query, bool includes_children);

/* Prepares the object at list_index in the query's object list. Its batch (s_object_render_batch) holds
   the models and overlays to draw together. only_casts_shadow requests the ordinary model's shadow alone.
   Returns whether the batch selected first-person models, even if no models are submitted. A fully faded object
   gets k_visible_item_is_faded_out_flag and is skipped. Light and shadow passes skip camouflaged batches.
   A depth group keeps transparent surfaces together in draw order. group_index gives the initial group or is NONE.
   Overlays can advance *group_counter. An object function sets the strength of a function overlay's material.
   includes_children requests attached objects. Function and camouflage overlays request them even when it is false.
   Shield overlays and first-person batches skip the walk through attachments. */
bool __fastcall visibility_submit_object(
	s_visibility_query *query, short list_index, bool only_casts_shadow, long *group_counter,
	long group_index, bool includes_children);

#endif
