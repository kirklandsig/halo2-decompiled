/* port/runtime/settings_rows.h builds an array from settings_table.h for
   settings.c, windows/settings_change.c and windows/settings_pages.c.
   The first two also look up settings by name. */
#ifndef PORT_RUNTIME_SETTINGS_ROWS_H
#define PORT_RUNTIME_SETTINGS_ROWS_H

/* Each heading determines where the following settings may appear. */
enum
{
	PORT_ROW_GROUP,     /* Settings allowed in the file. */
	PORT_ROW_VARIABLES, /* Environment only, included in the report of differing settings in settings.c. */
	PORT_ROW_OUTSIDE,   /* Environment only, omitted from that report. */
	PORT_ROW_WORDS,     /* Description of the settings that follow. */
	PORT_ROW_SETTING    /* One named setting. */
};

struct port_setting_row
{
	int kind;
	const char *text; /* a group's title, a row's words, a setting's name */
	/* Both fields are NULL unless this is a PORT_ROW_SETTING. */
	const char *takes; /* Allowed values or patterns separated by |. */
	const char *usual; /* Default value, or "" if there is no single default. */
};

#define GROUP(title, folders) {PORT_ROW_GROUP, title, NULL, NULL},
#define GROUP_VARIABLES(title, folders) {PORT_ROW_VARIABLES, title, NULL, NULL},
#define GROUP_OUTSIDE(title, folders) {PORT_ROW_OUTSIDE, title, NULL, NULL},
#define ROW(words) {PORT_ROW_WORDS, words, NULL, NULL},
#define SETTING(name, takes, usual) {PORT_ROW_SETTING, name, takes, usual},
static const struct port_setting_row port_setting_rows[] = {
#include "settings_table.h"
};
#undef GROUP
#undef GROUP_VARIABLES
#undef GROUP_OUTSIDE
#undef ROW
#undef SETTING
#define PORT_SETTING_ROWS (sizeof(port_setting_rows) / sizeof(port_setting_rows[0]))

#define PORT_DRIVE_SETTING "HALO2_PORT_DRIVE_"

/* Return the row for NAME, or NULL for an unknown setting. Set *in_file
   to 1 if the file may contain this setting, or 0 for environment only.
   The caller must supply a non-NULL in_file.
   An exact match wins. Unlisted names from HALO2_PORT_DRIVE_A through
   HALO2_PORT_DRIVE_Z use the last HALO2_PORT_DRIVE_ row with *in_file
   set to 1. A NULL result also leaves *in_file set to 1. */
static __attribute__((unused)) const struct port_setting_row *port_setting_row(const char *name, int *in_file)
{
	const struct port_setting_row *drive = NULL;
	const size_t begins = sizeof(PORT_DRIVE_SETTING) - 1;
	size_t i;
	*in_file = 1;
	for (i = 0; i < PORT_SETTING_ROWS; i++)
	{
		const struct port_setting_row *row = &port_setting_rows[i];
		if (row->kind == PORT_ROW_VARIABLES || row->kind == PORT_ROW_OUTSIDE)
			*in_file = 0;
		else if (row->kind == PORT_ROW_GROUP)
			*in_file = 1;
		if (row->kind != PORT_ROW_SETTING)
			continue;
		if (strcmp(row->text, name) == 0)
			return row;
		if (strncmp(row->text, PORT_DRIVE_SETTING, begins) == 0)
			drive = row;
	}
	*in_file = 1;
	return strncmp(name, PORT_DRIVE_SETTING, begins) == 0 && name[begins] >= 'A' && name[begins] <= 'Z' &&
		!name[begins + 1] ? drive : NULL;
}

#endif
