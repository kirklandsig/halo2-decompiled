/* Read and edit the player's settings.txt from a program beside the game.

   Many players edit the file by hand. A save preserves the encoding, line endings and other lines byte for byte,
   including comments, unknown names and empty lines. It removes trailing null characters that a power cut can
   leave behind. The editor uses the game's own checks for names and values
   (../settings_text.h and ../settings_values.h).

   These calls open no window. The tests run on Linux and Windows. */
#ifndef PORT_RUNTIME_SETTINGS_CHANGE_H
#define PORT_RUNTIME_SETTINGS_CHANGE_H

#include <stddef.h>

struct port_settings_file;

/* Reads the file at PATH. On failure returns NULL with an error number in *ERROR. ENOENT means the file is missing
   (port_settings_start can make it). EINVAL covers a failed status check, a nonregular file or one too long. */
struct port_settings_file *port_settings_open(const char *path, int *error);
void port_settings_close(struct port_settings_file *file);

enum port_settings_found
{
	PORT_FOUND_NONE,   /* no line sets it, the last is empty or copying the value failed */
	PORT_FOUND_VALUE,  /* the file gives a usable *VALUE */
	PORT_FOUND_UNUSABLE /* the last line has *VALUE, which the file cannot set */
};

/* What the file says of the setting NAME. *VALUE is the text as the file has it, without its quotes, and "" with
   PORT_FOUND_NONE. It belongs to FILE and lasts until the next port_settings_find or port_settings_close with it. */
enum port_settings_found port_settings_find(struct port_settings_file *file, const char *name, const char **value);

/* Return 1 if the file can set NAME to VALUE, or 0 otherwise.
   For an allowed name, NULL and "" are both accepted requests to clear the setting.
   A name the file cannot contain always returns 0. */
int port_settings_takes(const char *name, const char *value);

/* Return a message explaining a refusal to the player. The caller frees it.
   Return NULL on acceptance or if allocation fails. Use port_settings_takes
   to decide whether the value is accepted. */
char *port_settings_refusal(const char *name, const char *value);

struct port_setting_change
{
	const char *name;
	const char *value; /* NULL or "" clears the setting in the file */
};

/* Makes the changes in the file at PATH. It reads the file anew, so hand edits to other settings stay.
   It flushes a separate copy, checks the original again before renaming and retries once on EAGAIN.
   Returns 0 on success or when nothing changed. On failure it returns an error number. EINVAL can mean a
   refused change, a failed check of the edited values, or a file that cannot be kept byte for byte or would
   become longer than the game reads.

   Where a value goes: into the last line that sets the name, since that one counts. Else into the line that the game
   wrote for it (#NAME = its own value), without the #. Else into a new line, below a remark of the player's that begins
   with #NAME =, or at the end. Without a value the last line becomes the game's own again, and earlier ones that set
   the name get a # in front. */
int port_settings_change(const char *path, const struct port_setting_change *changes, size_t count);

#endif
