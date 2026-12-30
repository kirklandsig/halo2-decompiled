/* port/runtime/windows/settings_change.h: the player's settings.txt as a program beside the game sees and changes it.

   Many players edit that file by hand. So only the lines of the settings that change are touched, and all others stay
   as they are, byte for byte: remarks, unknown names, empty lines, the encoding and the ends of the lines. What the
   game would not take from the file is refused here by the same code (../settings_text.h and ../settings_values.h).

   Nothing here opens a window or belongs to one system: settings_change.c builds on Linux too, where its test runs. */
#ifndef PORT_RUNTIME_SETTINGS_CHANGE_H
#define PORT_RUNTIME_SETTINGS_CHANGE_H

#include <stddef.h>

struct port_settings_file;

/* Reads the file at PATH. Returns NULL with errno's number in *ERROR when that fails: ENOENT where there is none (the
   game makes it, port_settings_start), EINVAL for one that is no plain file or longer than the game reads. */
struct port_settings_file *port_settings_open(const char *path, int *error);
void port_settings_close(struct port_settings_file *file);

enum port_settings_found
{
	PORT_FOUND_NONE,   /* no line sets it, or the last one is empty: the game's own value counts */
	PORT_FOUND_VALUE,  /* *VALUE counts */
	PORT_FOUND_UNUSABLE /* the last line has *VALUE, which the game does not take: its own value counts */
};

/* What the file says of the setting NAME. *VALUE is the text as the file has it, without its quotes, and "" with
   PORT_FOUND_NONE. It belongs to FILE and lasts until the next port_settings_find or port_settings_close with it. */
enum port_settings_found port_settings_find(struct port_settings_file *file, const char *name, const char **value);

/* Whether the game takes VALUE from the file for the setting NAME: 1 or 0. No value, NULL or "", is taken. 0 for a name
   that the file may not have. */
int port_settings_takes(const char *name, const char *value);

/* For a value that port_settings_takes refuses, words for the player that say why, for the caller to free. NULL for one
   it takes, and also without the memory for the words: they do not decide. */
char *port_settings_refusal(const char *name, const char *value);

struct port_setting_change
{
	const char *name;
	const char *value; /* NULL or "": no value of the player's, so that the game's own counts again */
};

/* Makes the changes in the file at PATH. It reads the file anew, so what the player has changed there by hand in the
   meantime stays. The new file is written beside the old one, as PATH.part, and takes its place when it is whole and on
   the disk. Returns 0, also where nothing had to change; else errno's number, and the file is as it was. EINVAL: a
   change that port_settings_takes refuses, or a file that cannot be kept byte for byte or would become longer than
   the game reads.

   Where a value goes: into the last line that sets the name, since that one counts. Else into the line that the game
   wrote for it (#NAME = its own value), without the #. Else into a new line, below a remark of the player's that begins
   with #NAME =, or at the end. Without a value the last line becomes the game's own again, and earlier ones that set
   the name get a # in front. */
int port_settings_change(const char *path, const struct port_setting_change *changes, size_t count);

#endif
