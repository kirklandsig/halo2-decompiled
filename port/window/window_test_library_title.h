/* port/window/window_test_library_title.h: part of window_test_library.c.
   Checks when the title shows the loading message, the one for a disk that is
   away or the frame rate, including periods with no frames or only black frames. */

/* Advance the test clock in tenths of a second and handle window events
   without presenting a frame. */
static void answers(double seconds)
{
	long long until = clock_now + (long long)(seconds * 1e9);
	while (clock_now < until)
	{
		advance_test_clock(0.1);
		port_window_answer();
	}
}

static int title_says(const char *words)
{
	return strcmp(library.title, words) == 0;
}

#define PLAIN_TITLE "Halo 2 (native port)"
#define LOADS PLAIN_TITLE ": loading, please wait"
#define DISK_AWAY PLAIN_TITLE ": waiting for the disk with your saves"

/* Has the game's clock tell of a level that runs, and gives it enough updates to count as played. */
static void play_a_level(void)
{
	start_level_clock();
	updates_pass(1000);
}

static void part_loads(void)
{
	unsigned long set;
	int i;
	present();
	answers(1.5);
	check("loads", "a second and a half without a frame is no load", !title_says(LOADS));
	answers(1);
	check("loads", "over two seconds: the title says that the game loads", title_says(LOADS));
	set = library.titles;
	for (i = 0; i < 5; i++)
	{
		answers(0.9);
		present();
	}
	check("loads", "a frame a second is still the load, with one title for all of it", title_says(LOADS) &&
		library.titles == set);
	present();
	present();
	check("loads", "with the game's pictures the title is the window's own again",
		title_says(PLAIN_TITLE));

	/* At 150 updates the map counts as being played. Try a running level,
	   the gap between levels and the first updates of a new map. */
	play_a_level();
	answers(5);
	check("loads", "in a level that is played a PC that draws slowly does not load",
		title_says(PLAIN_TITLE));
	time_record[MAP_ACTIVE] = 0;
	answers(5);
	check("loads", "and between two levels it does", title_says(LOADS));
	present();
	present();
	memset(time_record, 0, sizeof(time_record));
	time_record[MAP_ACTIVE] = 1;
	updates_pass(2);
	answers(5);
	check("loads", "and in the first moments of a map, whose time runs already", title_says(LOADS));
	updates_pass(200);
	present();
	check("loads", "until it is played", title_says(PLAIN_TITLE));
	time_record[MAP_ACTIVE] = 0;
	answers(5);
	push_cross();
	present();
	check("loads", "the close is taken meanwhile", interrupts == 1);
}

static int disk_away;
int PORT_WINDOW_CALL port_host_disk_away(void)
{
	return disk_away;
}

static void part_disk(void)
{
	play_a_level();
	present();
	disk_away = 1;
	answers(0.2);
	check("disk", "in a level, while the game waits for a disk: the title says what for",
		title_says(DISK_AWAY));
	present();
	check("disk", "a frame that comes meanwhile changes nothing",
		title_says(DISK_AWAY));
	disk_away = 0;
	present();
	check("disk", "with the disk back the title is the window's own again", title_says(PLAIN_TITLE));
	disk_away = 1;
	answers(0.2);
	push_cross();
	answers(0.2);
	check("disk", "the close is taken while the game waits for a disk", interrupts == 1);
}

/* Make the frame black. The fourth byte of each pixel is not shown, so its
   255 must not count as light. */
static void dark_frame(void)
{
	int i;
	memset(frame, 0, sizeof(frame));
	for (i = 3; i < (int)sizeof(frame); i += 4)
		frame[i] = 255;
}

static void part_dark(void)
{
	unsigned long set = 0;
	int i;
	frames(2);
	dark_frame();
	frames(30);
	check("loads", "black frames at the game's own pace are the game's own", library.titles == 0);

	/* A lit frame starts a fresh count of consecutive black frames. */
	frame[0] = 1;
	present();

	/* Simulate the menu map on a slow PC. Its 14 groups of nine updates
	   keep it below the 150-update threshold while the screen stays black. */
	dark_frame();
	start_level_clock();
	advance_test_clock(1);
	present();
	advance_test_clock(1);
	present();
	check("loads", "a second of black is no load", library.titles == 0);
	for (i = 0; i < 14; i++)
	{
		advance_test_clock(1);
		updates_pass(9);
		present();
		/* The title tells of the load by now. It must not be set again. */
		if (i == 1)
			set = library.titles;
	}
	check("loads", "black at a frame a second is a slow PC's load, though the map's time runs",
		title_says(LOADS) && library.titles == set);

	/* The title code samples every eighth row. Light one pixel on row 24. */
	frame[(24 * WIDTH + 11) * 4 + 1] = 1;
	present();
	present();
	check("loads", "until the game's picture comes, were it one pixel", title_says(PLAIN_TITLE));
	dark_frame();
	updates_pass(1000);
	for (i = 0; i < 10; i++)
	{
		advance_test_clock(1);
		updates_pass(9);
		present();
	}
	check("loads", "nor does a level load that is dark while it is played", title_says(PLAIN_TITLE));
}

static void part_loads_rate(void)
{
	struct port_window_status status;
	unsigned long updates;
	int i;
	setenv("HALO2_PORT_WINDOW_TITLE_RATE", "1", 1);
	present();
	for (i = 0; i < 90; i++)
		present();
	check("loads", "with the frame rate in the title: the rate", strstr(library.title, " frames a second") != NULL);
	answers(5);
	check("loads", "then the load, with no rate of 0.0 over it", title_says(LOADS));
	for (i = 0; i < 90; i++)
		present();
	check("loads", "then the rate of the new frames alone",
		strstr(library.title, ", 59.") || strstr(library.title, ", 60."));

	/* A sixtieth of a second lies between two frames, so the first rate after
	   a load has 60 of them. The frame that ended the load is not one. */
	answers(5);
	port_window_read_status(&status);
	updates = status.title_updates;
	for (i = 0; i < 90 && status.title_updates == updates; i++)
	{
		present();
		port_window_read_status(&status);
	}
	check("loads", "and the frame that ended the load is not counted in it", status.title_updates == updates + 1 &&
		status.title_frames == 60);
}

static void part_loads_without(void)
{
	library.lacks = "SDL_SetWindowTitle";
	present();
	answers(30);
	check("loads", "a library that cannot set a title is asked once", said("no call to set the window's title") == 1 &&
		present() == 1);
}
