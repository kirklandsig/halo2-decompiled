/* The ball, its home position and scoring in Oddball. */

#ifndef TEAM_BALL_SCORING_H
#define TEAM_BALL_SCORING_H

union point3f;

/* Tells whether a ball has a home marker, and copies the marker's position if position is given. */
bool __fastcall oddball_get_home_position(point3f *position, long ball_index);

/* Creates a ball at its home marker, adds it to the objective items and announces the spawn. */
void __fastcall oddball_spawn_ball(long ball_index);

void __stdcall oddball_update_ball(long ball_index);

#endif
