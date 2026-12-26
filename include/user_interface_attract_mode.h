/* The attract movie, which plays when nobody has touched the main menu for a while, and the paths of the
   attract, intro and credits movies. */

#ifndef USER_INTERFACE_ATTRACT_MODE_H
#define USER_INTERFACE_ATTRACT_MODE_H

enum { k_movie_path_length = 256 };

/* On Press Start or the main menu, count idle time from the later of the last input and timer reset.
   Silence menu music before the movie is due. Map copying, an active party or an open movie blocks the check. */
bool __fastcall attract_movie_due(void);

/* Writes d:\bink\<name>_60.bik into a buffer of k_movie_path_length bytes.
   Returns true even if the file is missing. */
bool __fastcall attract_mode_movie_path(char *path, char const *name);

/* Plays the attract movie. The random type has a range of only one value, so it is always 0. If the movie
   does not open, the idle time starts again. */
void __fastcall attract_mode_play_movie(void);

#endif
