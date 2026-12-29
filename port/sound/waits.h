/* The sound while the game's thread stands still in the host's graphics
   driver. The game hands its music and its longer sounds on piece by piece,
   on its own thread, once a picture, up to two packets ahead. Their
   duration depends on the sound. On the console a picture is never late
   by more than a moment. Here
   the driver can hold one draw for seconds, while it makes a shader for the
   first time, and the music would stop until the game is back.

   In waits of its own (a map being read, a save being written) the game
   calls a routine that keeps its sounds going. So whoever makes the game's
   thread wait says so, and past a moment the device's clock thread calls
   that same routine in the game's place until the game is back. It skips
   campaign cutscenes. On the Mac the clock thread cannot call the routine.
   The game and the clock thread never run the
   routine together. When the game's thread ends its outermost wait,
   sound_game_back waits for any call in progress to finish.

   Any thread may call sound_game_waits and sound_game_back. Only calls
   from the thread that does the sound's work call count. Pairs may nest.
   The calls cost next to nothing. Host C. */
#ifndef PORT_SOUND_WAITS_H
#define PORT_SOUND_WAITS_H

/* the game's thread goes into a call that may last; it is back */
void sound_game_waits(void);
void sound_game_back(void);

/* the clock thread, once a tick of so many milliseconds (mixer.c) */
void sound_waits_tick(unsigned ms);

/* Takes the calling thread for the game's, the one whose waits count.
   common.c calls it at every work call of the sound (DirectSoundDoWork).
   It does nothing while the clock thread is in the game's routine. */
void sound_waits_here(void);

/* how often the clock called sound_game_update_waiting (the tests) */
unsigned long sound_waits_kept(void);

#endif
