/* port/runtime/saves_test_power.h: track what a simulated power cut can lose
   in saves_test.cpp. power_goes() in saves_test_watch.h applies the losses.

   With "power", replace the contents of each file with unflushed writes
   with zeros. Keep its length and name.
   With "power names", also undo name changes since the last folder flush.
   Only Linux has the folder flush this test needs. */

static bool g_power, g_power_names;
enum { MOST_PATHS = 16, PATH_SIZE = 1200 };
static char g_open_path[MOST_PATHS][PATH_SIZE];   /* the path of each file in g_open_file, at the same index */
static int g_open_file[MOST_PATHS], g_folder_file; /* descriptors plus 1, 0 for none: the save files open for writing, and the save folder opened last */
static char g_behind[MOST_PATHS][PATH_SIZE];      /* files with bytes that are not on the disk */
/* An empty from means creation, an empty to means deletion, and both names mean a rename.
   kept names the backup of any file the change removes or replaces. */
struct s_name_change { char from[PATH_SIZE], to[PATH_SIZE], kept[PATH_SIZE]; };
static s_name_change g_names[MOST_PATHS];
static int g_name_count;
static void power_goes();

static char *path_of(int file)
{
	for (int i = 0; i < MOST_PATHS; i++)
		if (g_open_file[i] == file + 1)
			return g_open_path[i];
	return NULL;
}

/* Mark a path as having unflushed bytes, or clear that mark. */
static void set_behind(const char *path, bool unflushed)
{
	int place = -1;
	for (int i = 0; i < MOST_PATHS; i++)
	{
		if (test_same(g_behind[i], path))
			place = i;
		else if (place < 0 && unflushed && !g_behind[i][0])
			place = i;
	}
	if (place >= 0)
		test_copy(g_behind[place], unflushed ? path : "");
}

static bool is_behind(const char *path)
{
	for (int i = 0; i < MOST_PATHS; i++)
		if (test_same(g_behind[i], path))
			return true;
	return false;
}
