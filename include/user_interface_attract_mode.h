/* After 75 seconds of inactivity on Press Start or the main menu, the game plays the attract movie.
   The attract, intro and credits movies share the same disc path format. */

#ifndef USER_INTERFACE_ATTRACT_MODE_H
#define USER_INTERFACE_ATTRACT_MODE_H

enum { k_movie_path_length = 256 };

/* On Press Start or the main menu, count idle time from the later of the last input and timer reset.
   Disable menu music for the configured silence interval before the movie is due.
   Map copying, an open movie or a party this machine has yet to start leaving blocks the check. */
bool __fastcall attract_movie_due(void);

/* Writes d:\bink\<name>_60.bik into a buffer of k_movie_path_length bytes.
   Returns true even if the file is missing. */
bool __fastcall attract_mode_movie_path(char *path, char const *name);

/* Plays the attract movie. The random type has a range of only one value, so it is always 0. If the movie
   does not open, the idle time starts again. */
void __fastcall attract_mode_play_movie(void);

#endif
