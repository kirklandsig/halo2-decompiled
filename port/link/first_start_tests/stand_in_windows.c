/* port/link/first_start_tests/stand_in_windows.c: a library in the place of Windows's own question and file windows. Both
   write down what they are asked in the file that PORT_TEST_ASKED names. The names of files that the player chooses come from
   PORT_TEST_ANSWERS, one after the other, a | between two. The question answers "OK" while names remain and "Cancel" once
   there are none. A Yes or No question gets "Yes" if the remaining text starts with "copy" or "beside". It consumes that
   word and a following | if present. Otherwise it gets "No" and consumes nothing. The button that Enter takes is written down
   after such a question. */
#include "port/runtime/host_windows.h"
enum { IDOK = 1, IDCANCEL = 2, IDYES = 6, IDNO = 7 };
enum { FILE_WINDOW_32_BYTES = 88 };
/* Only the fields the test needs, through name_size. The caller passes the full structure. */
struct file_window
{
	unsigned long size;
	void *owner, *program;
	const char *kinds;
	char *own_kind;
	unsigned long own_kind_size, kind;
	char *name;
	unsigned long name_size;
};
static void asked(const char *what, const char *text)
{
	const char *to = getenv("PORT_TEST_ASKED");
	int file = to ? open(to, O_RDWR | O_CREAT, 0666) : -1;
	if (file < 0)
		return;
	lseek(file, 0, SEEK_END);
	write(file, what, strlen(what));
	write(file, text, strlen(text));
	write(file, "\n", 1);
	close(file);
}
/* What is left of PORT_TEST_ANSWERS. The first MessageBoxA sets it, so a file window has to come after a question. */
static const char *answers_left;
int __stdcall MessageBoxA(void *owner, const char *text, const char *title, unsigned int kind)
{
	if (!answers_left)
		answers_left = getenv("PORT_TEST_ANSWERS");
	enum { KIND_OF_BUTTONS = 0xf, YES_AND_NO = 4, USUAL_BUTTON = 0xf00 };
	if ((kind & KIND_OF_BUTTONS) == YES_AND_NO)
	{
		static const char *const yes[] = {"copy", "beside"};
		size_t i;
		asked("COPY|", text);
		asked("USUAL|", kind & USUAL_BUTTON ? "no" : "yes");
		for (i = 0; answers_left && i < sizeof(yes) / sizeof(yes[0]); i++)
			if (strncmp(answers_left, yes[i], strlen(yes[i])) == 0)
			{
				answers_left += strlen(yes[i]);
				answers_left += *answers_left == '|';
				return IDYES;
			}
		return IDNO;
	}
	asked("MESSAGE|", text);
	return answers_left && *answers_left ? IDOK : IDCANCEL;
}
int __stdcall GetOpenFileNameA(struct file_window *window)
{
	const char *end = strchr(answers_left, '|');
	size_t length = end ? (size_t)(end - answers_left) : strlen(answers_left);
	asked("FILE|", window->kinds);
	if (window->size != FILE_WINDOW_32_BYTES || length >= window->name_size)
		return 0;
	memcpy(window->name, answers_left, length);
	window->name[length] = 0;
	answers_left += length + (end != 0);
	return 1;
}
unsigned long __stdcall CommDlgExtendedError(void) { return 0; }
