/* port/runtime/windows/settings_folder.h: what the settings window does with the files beside it: the version of the game's
   program there, and the starts of the game and of update.cmd. */
#ifndef PORT_RUNTIME_SETTINGS_FOLDER_H
#define PORT_RUNTIME_SETTINGS_FOLDER_H

#include <stddef.h>
#include "report.h"

/* Puts "Version: " and the build name of the game's program beside this one in WORDS, up to SIZE bytes.
   A buffer of PORT_BUILD_NAME_SIZE + sizeof("Version: ") bytes (from report.h) holds any name.
   Returns 1 if it finds a build name, or 0 if there is no such program or it has no name,
   as one that somebody built without the release tools. */
int port_version_words(char *words, size_t size);

/* Return 1 if the file beside this program opens for reading, or 0 otherwise.
   port_play_there checks halo2-port.exe. port_update_there checks update.cmd. */
int port_play_there(void);
int port_update_there(void);

/* Start the game or run update.cmd in this program's folder, each in its own text window as after a double click.
   Return 1 if Windows starts the game or the command interpreter that runs update.cmd. Return 0 otherwise.
   On success, close this program because an update may replace its file. */
int port_play_start(void);
int port_update_start(void);

#endif
