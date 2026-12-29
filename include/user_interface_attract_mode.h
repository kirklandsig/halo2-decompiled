/* After 75 seconds of inactivity on Press Start or the main menu, the game plays the attract movie.
   The attract, intro and credits movies share the same disc path format. */

#ifndef USER_INTERFACE_ATTRACT_MODE_H
#define USER_INTERFACE_ATTRACT_MODE_H

enum { k_movie_path_length = 256 };

/* Returns true when the attract movie is due on Press Start or the main menu.
   Idle time starts at the later of the last input and the last timer reset. For the configured silence interval
   before the movie is due, the check asks for silence, and the music player decides when to stop its loop.
   Map copying, an open movie or a party this machine has yet to start leaving blocks the check. */
bool __fastcall attract_movie_due(void);

/* Writes d:\bink\<name>_60.bik and returns true even if the file is missing.
   The caller supplies a buffer of k_movie_path_length bytes. */
bool __fastcall attract_mode_movie_path(char *path, char const *name);

/* Starts the attract movie. A random draw picks the movie, but its only possible result is the attract
   movie. If the movie does not open, the idle time starts again. */
void __fastcall attract_mode_play_movie(void);

#endif
