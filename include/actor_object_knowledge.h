/* An actor can learn about an object from a report, a sound or the object itself. */

#ifndef ACTOR_OBJECT_KNOWLEDGE_H
#define ACTOR_OBJECT_KNOWLEDGE_H

/* Updates what the listener knows about an object. A prop is the record that a group of actors
   shares for a known object or swarm. Each actor has its own reference to that record.
   Pass the listener's reference or NONE to find or create it. The function returns false only
   if it cannot obtain a reference. A true result can leave the observation unchanged.
   A current or just-lost sighting takes precedence. For a prop the listener can remember,
   the listener copies a newer observation from source_prop_ref_index. If that index is NONE,
   it samples the object when the observation predates this tick.
   Pass a _knowledge_ value from props.h or NONE for knowledge_type. Only _knowledge_heard
   can prompt the listener to speak about the sound. reference_actor_index is unused. */
bool __stdcall actor_update_object_knowledge(
	long actor_index, long object_index, long knowledge_type, long listener_prop_ref_index,
	long reference_actor_index, long source_prop_ref_index);

#endif
