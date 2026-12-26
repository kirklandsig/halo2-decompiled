/* Oddball home markers, loose balls and possession time. A ball index selects an objective slot. */

#ifndef TEAM_BALL_SCORING_H
#define TEAM_BALL_SCORING_H

union point3f;

/* Tells whether a ball has a home marker, and copies the marker's position if position is given. */
bool __fastcall oddball_get_home_position(point3f *position, long ball_index);

/* Spawning needs both the ball tag and a home marker. Register and announce the ball only if created. */
void __fastcall oddball_spawn_ball(long ball_index);

/* Skip missing balls. Return a loose ball after 40 seconds away or a fall below the kill plane.
   Each second of possession can earn a point. Announce every fifth uninterrupted interval. */
void __stdcall oddball_update_ball(long ball_index);

#endif
