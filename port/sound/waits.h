/* The sound while the game's thread stands still in the host's graphics
   driver. The game hands its music and its longer sounds on piece by piece,
   on its own thread, once a picture, three quarters of a second ahead at
   most. On the console a picture is never late by more than a moment. Here
   the driver can hold one draw for seconds, while it makes a shader for the
   first time, and the music would stop until the game is back.

   In waits of its own (a map being read, a save being written) the game
   calls a routine that keeps its sounds going. So whoever makes the game's
   thread wait says so, and past a moment the device's clock thread calls
   that same routine in the game's place, except in a campaign cutscene,
   until the game is back. The two
   never run at once: the game's thread comes back from
   sound_game_back only when no such call is under way.

   Any thread may call the two; only the thread that does the sound's work
   call counts, and pairs may lie in one another. They cost next to nothing.
   Host C. */
#ifndef PORT_SOUND_WAITS_H
#define PORT_SOUND_WAITS_H

/* the game's thread goes into a call that may last; it is back */
void sound_game_waits(void);
void sound_game_back(void);

/* the clock thread, once a tick of so many milliseconds (mixer.c) */
void sound_waits_tick(unsigned ms);

/* the sound's work call is made on this thread (common.c) */
void sound_waits_here(void);

/* how often the clock called sound_game_update_waiting (the tests) */
unsigned long sound_waits_kept(void);

#endif
