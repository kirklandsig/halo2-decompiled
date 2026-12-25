/* How an actor learns about an object that it does not perceive itself: from another actor, from a sound
   or from the state of the object. */

#ifndef ACTOR_OBJECT_KNOWLEDGE_H
#define ACTOR_OBJECT_KNOWLEDGE_H

/* Outside states 1 and 2, copy a newer shared observation or sample the object if no reference was
   supplied. */
bool __stdcall actor_update_object_knowledge(
	long actor_index, long object_index, long type, long prop_ref_argument, long reference_actor_index,
	long reference_index);

#endif
