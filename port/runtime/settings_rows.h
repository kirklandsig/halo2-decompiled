/* port/runtime/settings_rows.h: settings_table.h as an array, and the row of a setting by its name.
   settings.c includes it, and windows/settings_change.c, which changes the player's file for a program beside the game. */

enum { PORT_ROW_GROUP, PORT_ROW_VARIABLES, PORT_ROW_OUTSIDE, PORT_ROW_WORDS, PORT_ROW_SETTING };

struct port_setting_row
{
	int kind;
	const char *text; /* a group's title, a row's words, a setting's name */
	const char *takes, *usual;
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

/* a setting's row, and whether it may stand in the file; NULL for a name
   nobody knows. The drives' letters are all one row, but for those that have
   their own */
static const struct port_setting_row *port_setting_row(const char *name, int *in_file)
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
