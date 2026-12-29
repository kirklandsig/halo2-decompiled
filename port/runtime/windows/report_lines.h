/* port/runtime/windows/report_lines.h: part of report.c: makes one line clean. Start at clean at the
   end. hide applies the rules for particular log messages. clean_line then goes through the line and
   replaces what else is private.

   This file finds paths and the maps' names itself. The player's folders and names to look for
   are in report_names.h. report_numbers.h finds the numbers and addresses. */

/* whether the folder that begins at AT is one of the system's own */
static int is_systems(const port_wide *line, size_t length, size_t at)
{
	static const char *const own[] = {"\\Windows\\", "\\Program Files\\", "\\Program Files (x86)\\", "\\ProgramData\\Microsoft\\"};
	size_t i;
	for (i = 0; i < sizeof(own) / sizeof(own[0]); i++)
		if (begins_words(line, length, at + 2, own[i]))
			return 1;
	return 0;
}

/* Returns true if the text at AT looks like a host path to hide.
   Wine logs can contain paths from the host system. Common system
   directories such as /usr and /lib are exempt. */
static int is_host_path_to_hide(const port_wide *line, size_t length, size_t at)
{
	size_t end;
	if (at + 1 >= length || line[at] != '/' || line[at + 1] == ' ' || line[at + 1] == ',' || line[at + 1] == ';')
		return 0;
	for (end = at + 1; end < length && ((line[end] >= 'a' && line[end] <= 'z') || is_digit(line[end])); end++)
		;
	if ((end == length || is_slash(line[end]) || !is_of_word(line[end])) &&
		one_of(line + at + 1, end - at - 1, "usr lib lib32 lib64 etc dev proc sys bin sbin"))
		return 0;
	return 1;
}

#define LEFT_OUT "(a folder: the rest of this line is left out)"

static int is_of_file(port_wide c) { return is_of_word(c) && !is_slash(c) && c != ':'; }

/* the map files every copy of the game has, named by the port itself */
static int is_needed(const port_wide *name, size_t length)
{
	return one_of(name, length, "mainmenu shared single_player_shared");
}

/* the length of a map file's name without its ".map" that begins at AT, or 0 */
static size_t map_name(const port_wide *line, size_t length, size_t at)
{
	size_t end = at + run_of(line, length, at, is_of_file);
	for (; end > at + 4; end--)
		if (begins_words(line, end, end - 4, ".map") && (end == length || !is_letter_or_digit(line[end])))
			return end - 4 - at;
	return 0;
}

static size_t find_words(const port_wide *line, size_t length, size_t at, const char *words)
{
	while (at < length && !begins_words(line, length, at, words))
		at++;
	return at;
}

/* Some log lines quote names with spaces or text from the game's files.
   ONLY selects lines by prefix. Replace the text between FROM and TO
   with WORDS. NULL selects a map or film label. It has a number
   if the name fits in the replacement table. */
#define FILM_LINE "film: "
#define FILM_END ".bik: "
#define MAP_END ".map"
#define NAMELESS "(its name is left out)"
struct rule { const char *only, *from, *to, *words; };
static const struct rule rules[] = {
	{LOG_DATA, " game data: the font ", " is missing from ", NAMELESS},
	{LOG_DATA, " game data: the font ", " in ", NAMELESS},
	{LOG_DATA, " of another build of the game (", "): ", "left out"},
	{LOG_DATA, " map files (", " and others)", NULL},
	{LOG_DATA, " game data: ", MAP_END " ", NULL},
	{FILM_LINE, FILM_LINE, FILM_END, NULL}, /* (with the console's folder: the rest of the line says what happened) */
	{"", " map for \"", "\" (", NAMELESS},
	{"", " mouse map \"", "\" (", NAMELESS}
};

/* Checks whether the report should hide a map name and removes ".map" from its length.
   It leaves the name alone if it contains a slash or an opening parenthesis or names
   a file that every copy of the game has. */
static int is_map_to_hide(const port_wide *line, size_t start, size_t *size)
{
	size_t at;
	const size_t end = start + *size;
	if (*size > 4 && begins_words(line, end, end - 4, MAP_END))
		*size -= 4;
	for (at = start; at < end; at++)
		if (is_slash(line[at]) || line[at] == '(')
			return 0;
	return !is_needed(line + start, *size);
}

/* Finds the name a rule calls for replacing in a line, or returns 0 if there is none.
   *start and *size select the name. *rest says where to resume copying the line,
   after the extension if the name is a file's. */
static int rule_finds(const struct rule *rule, const port_wide *line, size_t length,
	size_t *start, size_t *size, size_t *rest)
{
	size_t end;
	if (!begins_words(line, length, 0, rule->only))
		return 0;
	*start = find_words(line, length, 0, rule->from);
	if (*start == length)
		return 0;
	*start += strlen(rule->from);
	end = find_words(line, length, *start, rule->to);
	if (end == length)
		return 0;
	*size = end - *start;
	/* (a file's name goes with its ending) */
	*rest = rule->to[0] == '.' ? end + 4 : end;
	if (strcmp(rule->only, FILM_LINE) == 0)
		return 1;
	if (!rule->words)
		return is_map_to_hide(line, *start, size);
	/* the port's own words there, or this report's */
	return !(*size == 7 && begins_words(line, end, *start, "default")) && !begins_words(line, end, *start, "(its name ");
}

/* Returns a copy of LINE with the names found by the rules replaced.
   The caller frees the copy. If no rule matches, return NULL and leave
   *length unchanged. The copy has *length characters and no terminating
   zero. If a replacement runs out of memory, set *length to zero so the
   caller omits the line. Free any buffer returned in that case too. */
static port_wide *hide(const port_wide *line, size_t *length)
{
	port_wide *last = NULL;
	size_t i;
	for (i = 0; i < sizeof(rules) / sizeof(rules[0]); i++)
	{
		struct wide_text out = {NULL, 0, 0, 0};
		size_t start, size, rest;
		if (!rule_finds(&rules[i], line, *length, &start, &size, &rest))
			continue;
		add_wide(&out, line, start);
		if (rules[i].words)
			add(&out, rules[i].words);
		else
			put_replacement(&out, strcmp(rules[i].only, FILM_LINE) == 0 ? A_FILM_FILE : A_MAP_FILE, line + start, size);
		add_wide(&out, line + rest, *length - rest);
		if (out.failed)
		{
			/* (no memory: the line is left out, which gives nothing away) */
			free(out.at);
			*length = 0;
			return last ? last : (port_wide *)calloc(1, sizeof(*last));
		}
		free(last);
		line = last = out.at;
		*length = out.length;
	}
	return last;
}

#define STACK_PREFIX "; stack words:"
enum { STACK_WORD_WIDTH = sizeof(" 0x00000000") - 1 };

/* the program's address and its size in memory, as its file has them (add_program in report.c) */
static size_t base_in_file, span;

/* the number of eight digits to the base 16 at AT */
static unsigned long hexadecimal(const port_wide *line, size_t at)
{
	unsigned long word = 0;
	size_t i;
	for (i = at; i < at + 8; i++)
		word = word << 4 | (unsigned long)(is_digit(line[i]) ? line[i] - '0' : (folded(line[i]) - 'A' + 10) & 15);
	return word;
}

/* Returns the program's address in the run that wrote the line. Windows moves the program, so the line gives the address
   in front of its stack words, behind "(image base". If the line has none, returns the address in the program's file. */
static unsigned long base_of_run(const port_wide *line, size_t length)
{
	static const char words[] = "(image base 0x";
	size_t at;
	for (at = 0; at + sizeof(words) - 1 + 8 <= length; at++)
		if (begins_words(line, length, at, words))
			return hexadecimal(line, at + sizeof(words) - 1);
	return base_in_file;
}

/* Copies the stack words that point inside the program and reports how many
   it leaves out. Returns the position after the last word it scans.
   The program's address is that of the line's own run (base_of_run). Its
   size is the one that add_program reads from the executable. */
static size_t add_stack_words(struct wide_text *out, const port_wide *line, size_t length, size_t at)
{
	const unsigned long begin = base_of_run(line, at);
	unsigned long left = 0;
	while (at + STACK_WORD_WIDTH <= length && line[at] == ' ' && line[at + 1] == '0' && line[at + 2] == 'x')
	{
		if (hexadecimal(line, at + sizeof(" 0x") - 1) - begin < span)
			add_wide(out, line + at, STACK_WORD_WIDTH);
		else
			left++;
		at += STACK_WORD_WIDTH;
	}
	add_number(out, " (%lu that are no place in the program are left out)", left);
	return at;
}

/* Returns true if the path can end at AT. A period may end the sentence
   or be part of a longer folder name. A space may belong to the name
   too if a slash follows in the next few words. */
static int path_end(const port_wide *line, size_t length, size_t at)
{
	if (at < length && line[at] == '.')
		at++;
	if (at == length)
		return 1;
	if (line[at] != ' ')
		return line[at] < 128 && strchr("\t,\"':;)]}>", (char)line[at]);
	for (at++; at < length && (line[at] >= 128 || !strchr("\t,\"':;]}>", (char)line[at])); at++)
		if (is_slash(line[at]))
			return line[at - 1] == ' ';
	return 1;
}

static int file_letter(port_wide c) { return is_letter_or_digit(c) || c == '-' || c == '_'; }

/* Below a known folder, only names the port gives its folders, and at
   most one plain file. Leave the file to the usual rules for maps, etc. */
static int may_follow(const port_wide *line, size_t length, size_t at)
{
	size_t end, i;
	int j;
	while (at < length)
	{
		end = at + run_of(line, length, at, file_letter);
		if (end == at)
			return 0;
		if (one_of(line + at, end - at, "maps bink fonts drives d n t u z cache sgf halo2-port"))
		{
			if (end < length && is_slash(line[end]))
			{
				at = end + 1;
				continue;
			}
			if (path_end(line, length, end))
				return 1;
		}
		while (end < length && (line[end] == ' ' || file_letter(line[end])))
			end++;
		if (end + 1 >= length || line[end] != '.' || !is_letter_or_digit(line[end + 1]))
			return 0;
		end += 1 + run_of(line, length, end + 1, is_letter_or_digit);
		for (i = at; i < end; i++)
			for (j = 0; j < name_count; j++)
				if (begins(line, end, i, names[j].text, names[j].length))
					return 0;
		return path_end(line, length, end);
	}
	return 1;
}

/* Each cleaner returns the next position, or at if nothing matched.
   For an unsafe path omit the rest of the line too. A space can be part
   of a folder name, so there is no reliable place to resume. */
static size_t clean_path_at(struct wide_text *out, const port_wide *line, size_t length, size_t at)
{
	int i;
	if (begins_words(line, length, at, "\\\\?\\") && at + 5 < length && line[at + 5] == ':')
	{
		add_wide(out, line + at, 4); /* what a long path has in front */
		at += 4;
		return at;
	}
	for (i = 0; i < folder_count; i++)
		if (begins(line, length, at, folders[i].text, folders[i].length))
			break;
	if (i < folder_count)
	{
		at += folders[i].length;
		if (at < length && !is_slash(line[at]) && !path_end(line, length, at))
		{
			add(out, LEFT_OUT); /* another folder with the same beginning */
			return length;
		}
		add(out, folders[i].word);
		if (at < length && is_slash(line[at]))
		{
			add_wide(out, line + at++, 1);
			if (at < length && (folders[i].cut || !may_follow(line, length, at)))
			{
				add(out, LEFT_OUT);
				return length;
			}
		}
		return at;
	}
	if (at + 2 < length && line[at + 1] == ':' && is_word_character(line[at]) && !is_digit(line[at]) &&
			is_slash(line[at + 2]))
	{
		if (!is_systems(line, length, at))
		{
			add(out, LEFT_OUT);
			return length;
		}
		add_wide(out, line + at, 3);
		at += 3;
		return at;
	}
	if (at + 2 < length && is_slash(line[at]) && is_slash(line[at + 1]))
	{
		add(out, LEFT_OUT); /* a folder on another PC */
		return length;
	}
	if (is_host_path_to_hide(line, length, at) || begins_words(line, length, at, "file://"))
	{
		add(out, LEFT_OUT);
		return length;
	}
	return at;
}

static size_t clean_identifier_at(struct wide_text *out, const port_wide *line, size_t length, size_t at, int start)
{
	size_t found, keep;
	int bytes;
	if (start && (found = map_name(line, length, at)) != 0)
	{
		if (is_needed(line + at, found))
			add_wide(out, line + at, found + 4);
		else
			put_replacement(out, A_MAP_FILE, line + at, found);
		at += found + 4;
		return at;
	}
	if (start && (found = identifier_length(line, length, at, &keep)) != 0)
	{
		add_wide(out, line + at, keep);
		put_replacement(out, A_NUMBER, line + at + keep, found);
		at += keep + found;
		return at;
	}
	if ((start || line[at] == ':') && (found = address_length(line, length, at, &bytes)) != 0)
	{
		if (bytes)
			add(out, "(bytes left out)");
		else
			put_replacement(out, AN_ADDRESS, line + at, found);
		at += found;
		return at;
	}
	return at;
}

static size_t clean_name_at(struct wide_text *out, const port_wide *line, size_t length, size_t at, int first)
{
	enum { MIN_NAME_LENGTH_INSIDE_WORD = 5 };
	size_t found;
	int i;
	for (i = 0; i < name_count; i++)
	{
		const size_t end = at + names[i].length;
		if (begins(line, length, at, names[i].text, names[i].length) &&
			(names[i].length >= MIN_NAME_LENGTH_INSIDE_WORD ||
				(first && (end == length || !is_word_character(line[end])))))
			break;
	}
	if (i < name_count)
	{
		at += names[i].length;
		add(out, names[i].word);
		return at;
	}
	/* a word with letters nobody can read may be a name */
	for (found = at; first && found < length && is_word_character(line[found]) && line[found] != UNREAD; found++)
		;
	if (first && found < length && line[found] == UNREAD)
	{
		while (at < length && is_word_character(line[at]))
			at++;
		add(out, "(a word left out)");
		return at;
	}
	return at;
}

static void clean_line(struct wide_text *out, const port_wide *line, size_t length)
{
	size_t at = 0;
	while (at < length)
	{
		/* first marks a word boundary for names. start also allows a path
		   or identifier immediately after a non-ASCII character. */
		const int first = !at || !is_word_character(line[at - 1]), start = !at || !is_letter_or_digit(line[at - 1]);
		size_t next = start ? clean_path_at(out, line, length, at) : at;
		if (next == at)
			next = clean_identifier_at(out, line, length, at, start);
		if (next == at)
			next = clean_name_at(out, line, length, at, first);
		if (next != at)
		{
			at = next;
			continue;
		}
		if (begins_words(line, length, at, STACK_PREFIX " 0x"))
		{
			add(out, STACK_PREFIX);
			at = add_stack_words(out, line, length, at + sizeof(STACK_PREFIX) - 1);
			continue;
		}
		add_wide(out, line + at, 1);
		at++;
	}
}

static void clean(struct wide_text *out, port_wide *line, size_t length)
{
	/* Drop characters below space except tabs before looking for names. This can join two halves of a name. */
	size_t i, kept = 0;
	port_wide *shorter;
	for (i = 0; i < length; i++)
		if (line[i] >= ' ' || line[i] == '\t')
			line[kept++] = line[i];
	length = kept;
	shorter = hide(line, &length);
	clean_line(out, shorter ? shorter : line, length);
	free(shorter);
}
