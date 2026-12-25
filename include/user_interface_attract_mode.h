/* The attract movie, which plays when nobody has touched the main menu for a while, and the paths of the
   attract, intro and credits movies. */

#ifndef USER_INTERFACE_ATTRACT_MODE_H
#define USER_INTERFACE_ATTRACT_MODE_H

/* In the main menu (state 3), screen 6 (main menu) or 9 (Press Start) must have focus. */
bool __fastcall attract_movie_due(void);

/* Writes the path of a movie on the disc into path, which has room for 256 characters. The file is looked
   for, but the answer is ignored: the result is always true. */
bool __fastcall attract_mode_movie_path(char *path, char const *name);

/* Plays the attract movie. The random type has a range of only one value, so it is always 0. If the movie
   does not open, the idle time starts again. */
void __fastcall attract_mode_play_movie(void);

#endif
