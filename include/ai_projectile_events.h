/* The AI groups nearby projectile impacts and explosions to limit repeated alerts. */

#ifndef AI_PROJECTILE_EVENTS_H
#define AI_PROJECTILE_EVENTS_H

/* Callers pass 1 for unused. */
void __stdcall ai_report_projectile_event(
	long projectile_index, void const *event_position, short event_kind, short noise_type, long unused);

#endif
