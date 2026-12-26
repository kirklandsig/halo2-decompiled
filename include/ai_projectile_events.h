/* The AI groups nearby projectile impacts and explosions to limit repeated alerts. */

#ifndef AI_PROJECTILE_EVENTS_H
#define AI_PROJECTILE_EVENTS_H

union point3f;

/* With AI active and noise_type positive, group impacts or detonations of the same kind less than one
   world unit apart. Average their positions without another alert through the first second. Later hits
   replace the stored position and dispatch again with the original noise type and four-second expiry.
   The AI groups events by event_position. Listeners hear them at the projectile's position.
   Callers pass 1 for unused. */
void __stdcall ai_report_projectile_event(
	long projectile_index, point3f const *event_position, short event_kind, short noise_type, long unused);

#endif
