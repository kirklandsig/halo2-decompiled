/* port/runtime/gamepad_script_lines.h reads a gamepad script into a list
   of steps for gamepad_script.c alone. Start at port_script_read.
   port_script_take_text splits the file into lines. For each line,
   port_script_take_line calls port_script_parse_line to get the steps
   and port_script_place to set their times. A press has two steps,
   one down and one up. docs/gamepad_script.md describes the lines. */
#ifndef PORT_GAMEPAD_SCRIPT_LINES_H
#define PORT_GAMEPAD_SCRIPT_LINES_H

#define PORT_SCRIPT_PORT 0          /* the first pad's port */
#define PORT_SCRIPT_PADS 4          /* the game's four ports */
#define PORT_SCRIPT_LINE 512        /* skip lines with more than 510 bytes before the newline */
#define PORT_SCRIPT_ROWS 0x2000     /* the largest row number the script accepts */
#define PORT_SCRIPT_DEFAULT_HOLD 0.5

enum port_script_action
{
	PORT_SCRIPT_DOWN,
	PORT_SCRIPT_UP,
	PORT_SCRIPT_STICK,
	PORT_SCRIPT_RELEASE,
	PORT_SCRIPT_UNPLUG,
	PORT_SCRIPT_PLUG,
	PORT_SCRIPT_TAP,
	PORT_SCRIPT_MARK,
	PORT_SCRIPT_DROP,
	PORT_SCRIPT_FOCUS
};

/* what a step waits for beside its time */
enum port_script_wait
{
	PORT_SCRIPT_NO_WAIT,
	PORT_SCRIPT_WAIT_SCREEN,
	PORT_SCRIPT_WAIT_PLAYERS
};

/* The clocks a time counts on: seconds since the script started, the
   game's reads of the first pad, the game's ticks added up over the
   levels, and the levels begun. PORT_SCRIPT_CLOCKS is how many there are. */
enum port_script_clock
{
	PORT_SCRIPT_SECONDS,
	PORT_SCRIPT_READS,
	PORT_SCRIPT_TICKS,
	PORT_SCRIPT_LEVELS,
	PORT_SCRIPT_CLOCKS
};

/* the game's button names in its own order: analog buttons 0-7, then the
   digital buttons' bits */
static const struct
{
	const char *name;
	int analog;          /* the analog button's index, or -1 */
	unsigned short bit;  /* the digital button's bit */
} port_script_buttons[] = {
	{"a-button", PORT_ANALOG_A, 0},
	{"b-button", PORT_ANALOG_B, 0},
	{"x-button", PORT_ANALOG_X, 0},
	{"y-button", PORT_ANALOG_Y, 0},
	{"black-button", PORT_ANALOG_BLACK, 0},
	{"white-button", PORT_ANALOG_WHITE, 0},
	{"left-trigger", PORT_ANALOG_LEFT_TRIGGER, 0},
	{"right-trigger", PORT_ANALOG_RIGHT_TRIGGER, 0},
	{"dpad-up", -1, PORT_PAD_UP},
	{"dpad-down", -1, PORT_PAD_DOWN},
	{"dpad-left", -1, PORT_PAD_LEFT},
	{"dpad-right", -1, PORT_PAD_RIGHT},
	{"start-button", -1, PORT_PAD_START},
	{"back-button", -1, PORT_PAD_BACK},
	{"left-thumb", -1, PORT_PAD_LEFT_THUMB},
	{"right-thumb", -1, PORT_PAD_RIGHT_THUMB},
};
#define PORT_SCRIPT_BUTTONS ((int)(sizeof(port_script_buttons) / sizeof(port_script_buttons[0])))

/* what a time counts from: its clock's start, the line before (+TIME, or
   level), or the moment the line was read (now) */
enum port_script_from
{
	PORT_SCRIPT_FROM_START,
	PORT_SCRIPT_FROM_LINE,
	PORT_SCRIPT_FROM_READ
};

/* a time as the file gives it */
struct port_script_time
{
	enum port_script_from from;
	int clock;       /* enum port_script_clock */
	double value;
	enum port_script_wait wait;
	unsigned wanted; /* the screen's number, or how many players */
	int wait_row;    /* required focus row, from 1, or 0 for any */
	int maybe;       /* skipped if this wait is unmet and the next required screen is ready */
};

struct port_script_step
{
	int line;
	enum port_script_action action;
	int pad;         /* its port, 0-3 */
	int button;      /* index into port_script_buttons */
	union
	{
		int stick;     /* 0 left, 1 right */
		int focus_row; /* target row of a focus command, from 1 */
	} target;
	double x, y;     /* a stick's position, or a button's amount in x */
	int clock;       /* the clock its time counts on */
	int resolved;    /* its time is known: at */
	double at;       /* seconds after the script's start, reads, ticks or
	                    levels */
	int anchor;      /* Index of the earlier step, or -1 for none.
	                    A relative time uses its scheduled time on the
	                    same clock or its completion time on another.
	                    A screen or player wait can start once it finishes. */
	double offset;
	/* A step that waits for a screen or for players takes its time from
	   the game's read that finds them. A skipped maybe step takes its
	   time from the read that skips it. */
	enum port_script_wait wait;
	unsigned wanted;
	int wait_row, maybe;
	double waits_since; /* the first look at it, in seconds; 0 before */
	int intervals_told; /* the half minutes of that wait that the log has told of */
	int waited;      /* it was due before a tap was over (port_script_step_waits) */
	int made;
	int dropped;     /* made by a drop, or passed over: nothing done */
	/* when it was made, on each clock (a level step that runs records
	   its level's tick 0, but a canceled one records the current tick) */
	double made_at[PORT_SCRIPT_CLOCKS];
};

struct port_script
{
	struct port_script_step *steps;
	int count;
	int capacity;
	/* the first step of the line before, which a +TIME counts from; -1 for
	   the first of the lines read together, whose +TIME counts from base */
	int previous;
	/* each clock's count when these lines were read: a now counts from it */
	double base[PORT_SCRIPT_CLOCKS];
	int quiet;       /* say nothing of lines it cannot read (port_gamepad_script_ports) */
	unsigned pads;   /* the ports its steps name, by bit */
	int game_steps;  /* its steps timed on the game's ticks or levels */
};

/* ---- the words of a line ---- */

static void port_script_report(const struct port_script *script, const char *path, int line, const char *what,
	const char *text)
{
	if (script->quiet)
		return;
	fprintf(stderr, "port runtime: gamepad script: %s, line %d: %s%s%s; left out\n", path, line, what,
		text ? ": " : "", text ? text : "");
}

static int port_script_add(struct port_script *script, const struct port_script_step *step)
{
	if (script->count == script->capacity)
	{
		int capacity = script->capacity ? script->capacity * 2 : 64;
		struct port_script_step *steps =
			(struct port_script_step *)realloc(script->steps, (size_t)capacity * sizeof(*steps));
		if (!steps)
			return -1;
		script->steps = steps;
		script->capacity = capacity;
	}
	script->steps[script->count] = *step;
	script->count++;
	return 0;
}

/* a number, the whole word; 0 when the word is not one */
static int port_script_number(const char *word, double *value)
{
	char *end;
	if (!word || !*word)
		return 0;
	errno = 0;
	*value = strtod(word, &end);
	return *end == 0 && errno == 0 && *value == *value;
}

/* a whole number of digits alone (no sign, no point); 0 when the word is
   not one */
static int port_script_whole(const char *word, size_t length, double *value)
{
	char digits[32];
	size_t i;
	if (length < 1 || length >= sizeof(digits))
		return 0;
	for (i = 0; i < length; i++)
		if (word[i] < '0' || word[i] > '9')
			return 0;
	memcpy(digits, word, length);
	digits[length] = 0;
	return port_script_number(digits, value);
}

/* a time or a hold: seconds, or a whole number of reads with an 'r' after
   it, or of ticks with a 't'; 0 when the word is none of them */
static int port_script_amount(const char *word, struct port_script_time *time)
{
	size_t length = word ? strlen(word) : 0;
	time->clock = PORT_SCRIPT_SECONDS;
	if (length >= 2 && (word[length - 1] == 'r' || word[length - 1] == 't'))
	{
		time->clock = word[length - 1] == 'r' ? PORT_SCRIPT_READS : PORT_SCRIPT_TICKS;
		return port_script_whole(word, length - 1, &time->value);
	}
	return port_script_number(word, &time->value);
}

/* Return the one-based row number, or zero for an invalid row. */
static int port_script_row(const char *word)
{
	double row;
	if (!port_script_whole(word, strlen(word), &row) || row < 1 || row > PORT_SCRIPT_ROWS)
		return 0;
	return (int)row;
}

/* Reads a word that names something to wait for into TIME: screen:ID,
   maybe:ID, either with :ROW after it, or players:N. ID and N are decimal,
   or hexadecimal after 0x. The caller has cleared TIME. Returns 1, or 0
   when the word is none of them. */
static int port_script_waiting(const char *word, struct port_script_time *time)
{
	const char *rest = strchr(word, ':');
	char *end;
	unsigned long wanted;
	time->from = PORT_SCRIPT_FROM_LINE;
	time->clock = PORT_SCRIPT_READS;
	time->value = 0;
	time->maybe = strncmp(word, "maybe:", 6) == 0;
	time->wait = strncmp(word, "players:", 8) == 0 ? PORT_SCRIPT_WAIT_PLAYERS : PORT_SCRIPT_WAIT_SCREEN;
	if (!rest || (time->wait == PORT_SCRIPT_WAIT_SCREEN && !time->maybe && strncmp(word, "screen:", 7) != 0) ||
		rest[1] < '0' || rest[1] > '9')
		return 0;
	errno = 0;
	wanted = strtoul(rest + 1, &end, rest[1] == '0' && rest[2] == 'x' ? 16 : 10);
	if (*end == ':' && time->wait == PORT_SCRIPT_WAIT_SCREEN)
	{
		time->wait_row = port_script_row(end + 1);
		if (!time->wait_row)
			return 0;
	}
	else if (*end)
		return 0;
	time->wanted = (unsigned)wanted;
	return errno == 0 && wanted <= 0xffff && (time->wait != PORT_SCRIPT_WAIT_PLAYERS || wanted >= 1);
}

/* a step's time: an amount, +amount, now, now+amount, level, levelN or
   something to wait for; 0 when the word is none of them */
static int port_script_when(const char *word, struct port_script_time *time)
{
	memset(time, 0, sizeof(*time));
	if (strchr(word, ':'))
		return port_script_waiting(word, time);
	time->from = word[0] == '+' ? PORT_SCRIPT_FROM_LINE : PORT_SCRIPT_FROM_START;
	if (strncmp(word, "now", 3) == 0)
	{
		time->from = PORT_SCRIPT_FROM_READ;
		time->clock = PORT_SCRIPT_SECONDS;
		time->value = 0;
		return !word[3] || (word[3] == '+' && port_script_amount(word + 4, time) && time->value >= 0);
	}
	if (strncmp(word, "level", 5) == 0)
	{
		time->clock = PORT_SCRIPT_LEVELS;
		if (!word[5])
		{
			/* the next level: one level after the line before */
			time->from = PORT_SCRIPT_FROM_LINE;
			time->value = 1;
			return 1;
		}
		return port_script_whole(word + 5, strlen(word + 5), &time->value) && time->value >= 1;
	}
	return port_script_amount(word + (word[0] == '+'), time) && time->value >= 0;
}

static int port_script_button(const char *word)
{
	int i;
	for (i = 0; word && i < PORT_SCRIPT_BUTTONS; i++)
		if (strcmp(word, port_script_buttons[i].name) == 0)
			return i;
	return -1;
}

/* Reads a button command. Returns its step count, 0 on error or -1
   if the command is for something else. A press adds a separate release step. */
static int port_script_parse_button(char **action, int extra, struct port_script_step *steps,
	struct port_script_time *hold, const char **problem, const char **word_at)
{
	struct port_script_step *step = &steps[0];
	const int press = strcmp(action[0], "press") == 0;
	const int down = strcmp(action[0], "down") == 0;
	const int tap = strcmp(action[0], "tap") == 0;
	if (!press && !down && !tap && strcmp(action[0], "up") != 0)
		return -1;
	if (press || down)
	{
		if (extra < 1 || extra > 2)
		{
			*problem = press ? "press takes a button and a hold time" : "down takes a button and an amount";
			return 0;
		}
	}
	else if (extra != 1)
	{
		*problem = tap ? "tap takes a button" : "up takes a button";
		return 0;
	}
	step->button = port_script_button(action[1]);
	if (step->button < 0)
	{
		*problem = "not one of the game's button names";
		*word_at = action[1];
		return 0;
	}
	if (!press && !down)
	{
		step->action = tap ? PORT_SCRIPT_TAP : PORT_SCRIPT_UP;
		step->x = tap ? 1.0 : 0.0;
		return 1;
	}
	step->action = PORT_SCRIPT_DOWN;
	step->x = 1.0;
	if (down)
	{
		if (extra == 2 && (!port_script_number(action[2], &step->x) || step->x < 0 || step->x > 1))
		{
			*problem = "the amount is not a number from 0 to 1";
			*word_at = action[2];
			return 0;
		}
		return 1;
	}
	memset(hold, 0, sizeof(*hold));
	hold->from = PORT_SCRIPT_FROM_LINE;
	hold->clock = PORT_SCRIPT_SECONDS;
	hold->value = PORT_SCRIPT_DEFAULT_HOLD;
	if (extra == 2 && (!port_script_amount(action[2], hold) || hold->value <= 0))
	{
		*problem = "the hold time is not a number above 0 (seconds, or reads or ticks with an r or a t)";
		*word_at = action[2];
		return 0;
	}
	steps[1] = *step;
	steps[1].action = PORT_SCRIPT_UP;
	return 2;
}

static int port_script_parse_stick(char **action, int extra, struct port_script_step *step, const char **problem)
{
	if (extra != 3 || (strcmp(action[1], "left") != 0 && strcmp(action[1], "right") != 0))
	{
		*problem = "stick takes left or right and two numbers";
		return 0;
	}
	if (!port_script_number(action[2], &step->x) || !port_script_number(action[3], &step->y) ||
		step->x < -1 || step->x > 1 || step->y < -1 || step->y > 1)
	{
		*problem = "a stick's position is two numbers from -1 to 1";
		return 0;
	}
	step->action = PORT_SCRIPT_STICK;
	step->target.stick = action[1][0] == 'r';
	return 1;
}

static int port_script_parse_control(char **action, int extra, struct port_script_step *step,
	const char *time_word, int clock, const char **problem, const char **word_at)
{
	static const struct
	{
		const char *name;
		enum port_script_action action;
	} controls[] = {
		{"release", PORT_SCRIPT_RELEASE},
		{"unplug", PORT_SCRIPT_UNPLUG},
		{"plug", PORT_SCRIPT_PLUG},
		{"mark", PORT_SCRIPT_MARK},
		{"drop", PORT_SCRIPT_DROP}
	};
	size_t i;
	if (strcmp(action[0], "focus") == 0)
	{
		int row = extra == 1 ? port_script_row(action[1]) : 0;
		if (!row)
		{
			*problem = "focus takes the number of a row, from 1";
			return 0;
		}
		step->action = PORT_SCRIPT_FOCUS;
		step->target.focus_row = row;
		return 1;
	}
	for (i = 0; i < sizeof(controls) / sizeof(controls[0]); i++)
	{
		if (strcmp(action[0], controls[i].name) != 0)
			continue;
		if (extra != 0)
		{
			*problem = "this action takes nothing more";
			return 0;
		}
		step->action = controls[i].action;
		if (step->action == PORT_SCRIPT_PLUG && step->pad == PORT_SCRIPT_PORT && clock == PORT_SCRIPT_READS)
		{
			*problem = "the first pad's plug takes a time not in reads (the reads counted are its own, and the "
				"game does not read an empty port)";
			*word_at = time_word;
			return 0;
		}
		return 1;
	}
	*problem = "not an action (press, down, up, tap, stick, focus, release, unplug, plug, mark, drop)";
	*word_at = action[0];
	return 0;
}

/* reads "pad" and its number, which can stand before an action: how many words
   they are, 0 where a line has none, or -1 with *problem set */
static int port_script_parse_pad(char **words, int count, int *pad, const char **problem, const char **word_at)
{
	double number;
	if (count < 1 || strcmp(words[0], "pad") != 0)
		return 0;
	if (count < 2 || !port_script_whole(words[1], strlen(words[1]), &number) || number < 1 || number > PORT_SCRIPT_PADS)
	{
		*problem = "pad takes a number from 1 to 4";
		*word_at = count < 2 ? words[0] : words[1];
		return -1;
	}
	*pad = (int)number - 1;
	return 2;
}

/* Splits the line in place and reads its words into STEPS, which has room
   for two. WHEN gets the step's time. A press gives a second step, its
   release, and HOLD gets the time from the press to it. Returns the number
   of steps, -1 for a line with nothing on it, or 0 for a line it cannot
   read. With 0, *problem says why, and *word_at is the word at fault or
   NULL. */
static int port_script_parse_line(char *text, struct port_script_step *steps, struct port_script_time *when,
	struct port_script_time *hold, const char **problem, const char **word_at)
{
	char *words[8], **action;
	int count = 0, pad_words, extra, button_steps, pad = PORT_SCRIPT_PORT;
	char *save = NULL, *word;
	struct port_script_step *step = &steps[0];
	char *comment = strchr(text, '#');
	if (comment)
		*comment = 0;
	for (word = strtok_r(text, " \t\r\n", &save); word && count < (int)(sizeof(words) / sizeof(words[0]));
		word = strtok_r(NULL, " \t\r\n", &save))
		words[count++] = word;
	*problem = NULL;
	*word_at = NULL;
	if (count == 0)
		return -1; /* nothing on the line */
	if (word)
	{
		*problem = "too many words";
		return 0;
	}
	if (!port_script_when(words[0], when))
	{
		*problem = "not a time (seconds; a whole number of reads or ticks with an r or a t after it; now, or now+ and "
			"one of those; level, or levelN from 1; screen:ID or maybe:ID, and :ROW after it; players:N)";
		*word_at = words[0];
		return 0;
	}
	pad_words = port_script_parse_pad(&words[1], count - 1, &pad, problem, word_at);
	if (pad_words < 0)
		return 0;
	action = &words[1 + pad_words];
	extra = count - 2 - pad_words;
	if (extra < 0)
	{
		*problem = "no action";
		return 0;
	}
	memset(step, 0, sizeof(*step));
	step->pad = pad;
	button_steps = port_script_parse_button(action, extra, steps, hold, problem, word_at);
	if (button_steps >= 0)
		return button_steps;
	if (strcmp(action[0], "stick") == 0)
		return port_script_parse_stick(action, extra, step, problem);
	return port_script_parse_control(action, extra, step, words[0], when->clock, problem, word_at);
}

/* ---- the file's lines as steps ---- */

/* Sets a step's time or records what determines it.
   Times measured from the start of a clock or from the moment the line
   is read are known at once. A relative time counts from step ANCHOR,
   or from the moment the line is read if ANCHOR is -1.
   If the anchor's time is known on the same clock, add the offset now.
   Otherwise port_script_resolve adds it when the anchor's time becomes
   known on that clock or the anchor runs.
   For a screen or player wait, port_script_look_waiting sets the time
   when a read finds what the step needs. */
static void port_script_place(struct port_script *script, struct port_script_step *step,
	const struct port_script_time *time, int anchor)
{
	const struct port_script_step *before = anchor >= 0 ? &script->steps[anchor] : NULL;
	step->clock = time->clock;
	step->resolved = 1;
	step->anchor = -1;
	step->offset = 0;
	step->wait = time->wait;
	step->wanted = time->wanted;
	step->wait_row = time->wait_row;
	step->maybe = time->maybe;
	if (time->wait)
	{
		step->resolved = 0;
		step->anchor = anchor;
	}
	else if (time->from == PORT_SCRIPT_FROM_START)
		step->at = time->value;
	else if (time->from == PORT_SCRIPT_FROM_READ || !before)
		step->at = script->base[time->clock] + time->value;
	else if (before->resolved && before->clock == time->clock)
		step->at = before->at + time->value;
	else
	{
		step->resolved = 0;
		step->anchor = anchor;
		step->offset = time->value;
	}
}

/* one line of the file read into steps; 1 when the line gave steps */
static int port_script_take_line(struct port_script *script, const char *path, char *text, int line)
{
	struct port_script_step steps[2];
	struct port_script_time when, hold;
	const char *problem, *word;
	const int first = script->count;
	int i;
	const int step_count = port_script_parse_line(text, steps, &when, &hold, &problem, &word);
	if (step_count < 0)
		return 0;
	if (step_count == 0)
	{
		port_script_report(script, path, line, problem, word);
		return 0;
	}
	for (i = 0; i < step_count; i++)
	{
		/* A press's release counts its hold from the press itself. */
		steps[i].line = line;
		port_script_place(script, &steps[i], i == 0 ? &when : &hold, i == 0 ? script->previous : first);
		if (port_script_add(script, &steps[i]) != 0)
		{
			script->count = first;
			port_script_report(script, path, line, "no memory for it", NULL);
			return 0;
		}
	}
	for (i = first; i < script->count; i++)
	{
		script->pads |= 1u << script->steps[i].pad;
		if (script->steps[i].clock == PORT_SCRIPT_TICKS || script->steps[i].clock == PORT_SCRIPT_LEVELS)
			script->game_steps++;
	}
	script->previous = first;
	return 1;
}

/* a file's bytes from offset to its end, with a 0 after them; NULL when
   they cannot all be read (reported when loud) */
static char *port_script_load(const char *path, long offset, long *size, int loud)
{
	FILE *file = path ? fopen(path, "rb") : NULL;
	char *data = NULL;
	long length = 0, capacity = 0;
	int whole = file && (offset == 0 || fseek(file, offset, SEEK_SET) == 0);
	while (whole)
	{
		size_t got;
		if (capacity - length < 4096)
		{
			long more = capacity * 2 + 4096;
			char *grown = (char *)realloc(data, (size_t)more);
			whole = grown != NULL;
			if (!whole)
				break;
			data = grown;
			capacity = more;
		}
		got = fread(data + length, 1, (size_t)(capacity - length - 1), file);
		if (got == 0)
		{
			/* its end, or a read that failed: a folder opens on Linux too */
			whole = !ferror(file);
			break;
		}
		length += (long)got;
	}
	if (!whole && loud)
		fprintf(stderr, "port runtime: gamepad script: %s cannot be read (%s); no gamepad plugged in\n",
			path ? path : "(none)", strerror(errno));
	if (file)
		fclose(file);
	if (!whole)
	{
		free(data);
		return NULL;
	}
	data[length] = 0;
	*size = length;
	return data;
}

/* a file's text read into steps, a line at a time; the number of lines
   read as steps. *used is the end of the last line taken: when following,
   a last line without its end of line is left for the next read */
static int port_script_take_text(struct port_script *script, const char *path, const char *data, long size,
	long *used, int *line, int following)
{
	char text[PORT_SCRIPT_LINE];
	long start = 0;
	int lines = 0;
	while (start < size)
	{
		const char *end = (const char *)memchr(data + start, '\n', (size_t)(size - start));
		long length = end ? (long)(end - (data + start)) : size - start;
		if (!end && following)
			break; /* its end of line is still to come */
		(*line)++;
		if (length >= (long)sizeof(text) - 1)
			port_script_report(script, path, *line, "longer than the script reads", NULL);
		else
		{
			memcpy(text, data + start, (size_t)length);
			text[length] = 0;
			lines += port_script_take_line(script, path, text, *line);
		}
		start += length + (end ? 1 : 0);
	}
	*used = start;
	return lines;
}

/* Reads a script file into steps. Returns the number of lines read as
   steps, or -1 when the file cannot be read. With QUIET set, it reports
   neither a file nor a line that it cannot read. *used and *line are as in
   port_script_take_text, from the file's start. The caller frees
   script->steps. */
static int port_script_read(const char *path, struct port_script *script, int following, long *used, int *line,
	int quiet)
{
	long size = 0;
	char *data = port_script_load(path, 0, &size, !quiet);
	int lines;
	memset(script, 0, sizeof(*script));
	script->previous = -1;
	script->quiet = quiet;
	*used = 0;
	*line = 0;
	if (!data)
		return -1;
	lines = port_script_take_text(script, path, data, size, used, line, following);
	free(data);
	return lines;
}

#endif
