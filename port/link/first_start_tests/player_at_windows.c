/* port/link/first_start_tests/player_at_windows.c: a player at Windows's own windows. player.exe STEPS NOTES waits for each
   window the file STEPS names, by its title, writes the text of its visible controls to the file NOTES, fills in a file's
   name and presses a button by number. QUESTION and CHOOSER are the two windows' titles, from the test. */
#include "port/runtime/host_windows.h"

enum { IDCANCEL = 2 };   /* the button that the program itself presses. The steps have the numbers of theirs */
enum { WM_SETTEXT = 0x000c, WM_GETTEXT = 0x000d, WM_COMMAND = 0x0111 };
enum { POLLS_PER_SECOND = 10, POLL_NS = 1000000000 / POLLS_PER_SECOND,
       DIALOG_POLLS = 30 * POLLS_PER_SECOND, CANCEL_POLLS = 5 * POLLS_PER_SECOND };
enum { FILE_NAME_COMBO = 0x47c, FILE_NAME_EDIT = 0x480 };
static void *(__stdcall *find_window)(const char *kind, const char *title);
static int (__stdcall *enum_child_windows)(void *window, void *look, void *data);
static int (__stdcall *is_window)(void *window);
static int (__stdcall *is_visible)(void *window);
static void *(__stdcall *dialog_item)(void *window, int number);
static long (__stdcall *send)(void *window, unsigned int message, unsigned int first, const void *second);
static int (__stdcall *post)(void *window, unsigned int message, unsigned int first, const void *second);
static FILE *notes;

/* Record a visible control's text and return 1 to visit the next control. */
static int __stdcall note(void *window, void *data)
{
	static char text[8192];
	(void)data;
	if (is_visible(window) && send(window, WM_GETTEXT, sizeof(text), text) > 0)
		fprintf(notes, "|%s", text);
	return 1;
}

int main(int argc, char **argv)
{
	static char line[4096];
	const struct timespec moment = {0, POLL_NS};
	void *library = dlopen("user32.dll", RTLD_NOW), *window = NULL;
	FILE *steps = argc > 2 ? fopen(argv[1], "r") : NULL;
	int waited, step_failed = 0;
	notes = argc > 2 ? fopen(argv[2], "w") : NULL;
	*(void **)&find_window = dlsym(library, "FindWindowA");
	*(void **)&enum_child_windows = dlsym(library, "EnumChildWindows");
	*(void **)&is_window = dlsym(library, "IsWindow");
	*(void **)&is_visible = dlsym(library, "IsWindowVisible");
	*(void **)&dialog_item = dlsym(library, "GetDlgItem");
	*(void **)&send = dlsym(library, "SendMessageA");
	*(void **)&post = dlsym(library, "PostMessageA");
	if (!steps || !notes || !find_window || !enum_child_windows ||
		!is_window || !is_visible || !dialog_item || !send || !post)
		return 2;
	while (fgets(line, sizeof(line), steps))
	{
		line[strcspn(line, "\r\n")] = 0;
		if (strncmp(line, "window ", 7) == 0)
		{
			for (waited = 0, window = NULL; waited < DIALOG_POLLS && (!window || !is_visible(window)); waited++)
			{
				window = find_window(NULL, line + 7);
				nanosleep(&moment, NULL);
			}
			fprintf(notes, "%s|%s", window ? "WINDOW" : "NONE", line + 7);
			step_failed = !window;
			if (step_failed)
				break;
			enum_child_windows(window, (void *)note, NULL);
			fprintf(notes, "\n");
		}
		else if (strncmp(line, "name ", 5) == 0)
		{
			void *combo = dialog_item(window, FILE_NAME_COMBO);
			send(combo ? combo : dialog_item(window, FILE_NAME_EDIT), WM_SETTEXT, 0, line + 5);
		}
		else if (strncmp(line, "press ", 6) == 0)
		{
			int const button = atoi(line + 6);
			post(window, WM_COMMAND, (unsigned int)button, dialog_item(window, button));
			for (waited = 0; waited < DIALOG_POLLS && is_window(window); waited++)
				nanosleep(&moment, NULL);
			step_failed = waited == DIALOG_POLLS;
			fprintf(notes, "%s\n", step_failed ? "STILL THERE" : line);
			if (step_failed)
				break;
		}
		fflush(notes);
	}
	fclose(notes);
	/* after a step that failed, try for five seconds to answer the question or the file window with "Cancel"
	   so the program can end */
	for (waited = 0; step_failed && waited < CANCEL_POLLS; waited++)
	{
		if ((window = find_window(NULL, CHOOSER)) != NULL || (window = find_window(NULL, QUESTION)) != NULL)
			post(window, WM_COMMAND, IDCANCEL, dialog_item(window, IDCANCEL));
		nanosleep(&moment, NULL);
	}
	return 0;
}
