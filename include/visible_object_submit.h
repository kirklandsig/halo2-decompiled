/* Prepares the objects that a visibility query found for drawing: their size on the screen, their fade and
   their overlays for shields and camouflage. */

#ifndef VISIBLE_OBJECT_SUBMIT_H
#define VISIBLE_OBJECT_SUBMIT_H

struct s_bit_vector_pool;

/* For a light, selecting first-person models triggers a second pass over the object. The first pass clears
   shadow casting and the second requests only a shadow from the ordinary model. */
void __fastcall visibility_submit_objects(s_bit_vector_pool *query, bool includes_children);

/* Returns whether the batch selected first-person models, even if no models are submitted. A fully faded
   object gets list flag 1. Light and shadow passes skip camouflaged batches. group_counter counts the
   depth groups in use. */
bool __fastcall visibility_submit_object(
	s_bit_vector_pool *query, short list_index, bool only_casts_shadow, long *group_counter,
	long group_index, bool includes_children);

#endif
