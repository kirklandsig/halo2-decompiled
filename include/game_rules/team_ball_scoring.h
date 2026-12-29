/* The balls of an Oddball match: spawning one at its home marker, returning it there and scoring the time that a
   player carries it. Ball indices select objective slots 0 through 2. */

#ifndef TEAM_BALL_SCORING_H
#define TEAM_BALL_SCORING_H

union point3f;

/* Tells whether a ball has a home marker, and copies the marker's position if position is given. */
bool __fastcall oddball_get_home_position(point3f *position, long ball_index);

/* Creates a ball at its home marker, then registers and announces it. Does nothing without the ball's tag or a
   home marker. */
void __fastcall oddball_spawn_ball(long ball_index);

/* Runs one tick of a ball: returns it home when it was lost, and scores the time that a player carries it.
   A ball counts as lost when nobody has carried it for 40 consecutive seconds and it was more than half a world
   unit from home all that time. It also counts as lost when it falls below the kill plane, a height that the map
   sets. To be returned it must also be unattached,
   uncarried and in a cluster, a region of the level.
   Each second of possession can earn a point during an active round. The game announces a completed
   scoring interval when the ball's one-byte interval count is divisible by five, even if the round
   prevents scoring. The count can wrap. It resets when an update finds no player carrying the ball.
   Does nothing if the ball is missing. */
void __stdcall oddball_update_ball(long ball_index);

#endif
