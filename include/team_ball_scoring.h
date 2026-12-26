/* Oddball home markers, loose balls and possession time. Ball indices select objective slots 0 through 2. */

#ifndef TEAM_BALL_SCORING_H
#define TEAM_BALL_SCORING_H

union point3f;

/* Tells whether a ball has a home marker, and copies the marker's position if position is given. */
bool __fastcall oddball_get_home_position(point3f *position, long ball_index);

/* Spawning needs both the ball tag and a home marker. Register and announce the ball only if created. */
void __fastcall oddball_spawn_ball(long ball_index);

/* Skip missing balls. Return an unattached, uncarried ball in a cluster after 40 consecutive seconds
   more than half a world unit from home or a fall below the kill plane.
   Each second of possession can earn a point during an active round. Announce every fifth
   uninterrupted interval even if the round prevents scoring. */
void __stdcall oddball_update_ball(long ball_index);

#endif
