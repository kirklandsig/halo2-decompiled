/* The AI groups nearby projectile impacts and explosions to limit repeated alerts. */

#ifndef AI_PROJECTILE_EVENTS_H
#define AI_PROJECTILE_EVENTS_H

union point3f;

/* Report projectile impacts and detonations to nearby AI when AI is active and noise_type is positive.
   event_kind is _ai_stimulus_projectile_impact or _ai_stimulus_detonation (ai_dialogue_requests.h).
   noise_type selects the hearing range in actor_rate_audibility.
   A new event stores its kind, sound type and event_position in the history and goes through a hearing test.
   The dispatcher gives actors a reaction to detonations only.
   A repeat has the same kind and an event_position less than one world unit from the stored position.
   Through the first second, repeats update the average position without another alert. Later repeats
   replace the stored position and dispatch again with the original noise type. The entry expires four
   seconds after creation. Listeners hear the event at the projectile's position.
   Callers pass 1 for unused. */
void __stdcall ai_report_projectile_event(
	long projectile_index, point3f const *event_position, short event_kind, short noise_type, long unused);

#endif
