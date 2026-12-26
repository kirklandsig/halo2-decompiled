/* An actor can learn about an object from a report, a sound or the object itself. */

#ifndef ACTOR_OBJECT_KNOWLEDGE_H
#define ACTOR_OBJECT_KNOWLEDGE_H

/* Use the listener's prop reference or pass NONE to look it up or create it. Only failure to
   obtain a reference returns false. The source prop, when supplied, identifies the observation
   without using reference_actor_index. A current or just-lost sighting takes precedence. */
bool __stdcall actor_update_object_knowledge(
	long actor_index, long object_index, long knowledge_type, long listener_prop_ref_index,
	long reference_actor_index, long source_prop_ref_index);

#endif
