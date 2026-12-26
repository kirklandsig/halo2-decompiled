/* How an actor learns about an object that it does not perceive itself: from another actor, from a sound
   or from the state of the object. */

#ifndef ACTOR_OBJECT_KNOWLEDGE_H
#define ACTOR_OBJECT_KNOWLEDGE_H

// A current or just-lost sighting takes precedence over a report.
bool __stdcall actor_update_object_knowledge(
	long actor_index, long object_index, long knowledge_type, long prop_ref_argument, long reference_actor_index,
	long source_prop_ref_index);

#endif
