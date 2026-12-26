/* port/runtime/saves_test_power.h: part of the test of the saves
   (saves_test.cpp): the PC's power.

   A program that ends leaves its files to the system, which writes them to
   the disk in its own time. When the power goes, that time does not come:
   what was written to a file since its last flush is lost (here: zeros, as
   the length is there already), while its new name may have come through.
   That is the host "power". With "power names" the names given, taken and
   made since the folder's last flush are lost as well. Windows has no flush
   of a folder, so that one is for Linux alone. */

static bool g_power, g_power_names;
enum { MOST_PATHS = 16, PATH_SIZE = 1200 };
static char g_open_path[MOST_PATHS][PATH_SIZE];   /* of the files being written, by g_open_file */
static int g_open_file[MOST_PATHS], g_folder_file; /* handles, plus 1 */
static char g_behind[MOST_PATHS][PATH_SIZE];      /* files with bytes that are not on the disk */
struct s_name_change { char from[PATH_SIZE], to[PATH_SIZE], kept[PATH_SIZE]; }; /* no TO: made or taken away; KEPT: the file that was there */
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

static void behind(const char *path, bool is)
{
	int place = -1;
	for (int i = 0; i < MOST_PATHS; i++)
	{
		if (test_same(g_behind[i], path))
			place = i;
		else if (place < 0 && is && !g_behind[i][0])
			place = i;
	}
	if (place >= 0)
		test_copy(g_behind[place], is ? path : "");
}

static bool is_behind(const char *path)
{
	for (int i = 0; i < MOST_PATHS; i++)
		if (test_same(g_behind[i], path))
			return true;
	return false;
}
