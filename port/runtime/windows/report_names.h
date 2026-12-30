/* port/runtime/windows/report_names.h: part of report.c: learns the names of the player, the PC
   and their folders before a line is read, each with the word that stands for it. Start at
   learn_names at the end. Most names come from Windows. The port's folder and the saves' folder
   come from the caller, and the folder of the game's copy from a setting. learn_copy in report.c
   later adds the folder of the copy that a log names.

   The comparisons and conversions of text that the other parts use are here too: folded, begins,
   begins_words, one_of and widened. */

struct name
{
	port_wide text[NAME_ROOM];
	size_t length;
	const char *word;
	int cut; /* a folder below which other folders are the player's: the line ends there */
};

#define NAMES 32
static struct name folders[NAMES], names[NAMES];
static int folder_count, name_count;

/* the words in which a user's or a PC's name says nothing of anybody, or is
   one of the lines' own */
static const char PLAIN[] = REPORT_PLAIN_WORDS;

static port_wide folded(port_wide letter)
{
	if (letter == '/')
		return '\\';
	if (letter >= 0x80)
		return RtlUpcaseUnicodeChar(letter);
	if (letter >= 'a' && letter <= 'z')
		return (port_wide)(letter + ('A' - 'a'));
	return letter;
}

static int is_digit(port_wide c) { return c >= '0' && c <= '9'; }
static int is_word_character(port_wide c)
{
	return is_digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 0x80;
}
static int is_hex(port_wide c) { return is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
static int is_slash(port_wide c) { return c == '\\' || c == '/'; }

static size_t wide_length(const port_wide *text)
{
	size_t length = 0;
	while (text[length])
		length++;
	return length;
}

static int begins(const port_wide *line, size_t length, size_t at, const port_wide *name, size_t size)
{
	size_t i;
	if (at > length || length - at < size)
		return 0;
	for (i = 0; i < size; i++)
		if (folded(line[at + i]) != folded(name[i]))
			return 0;
	return 1;
}

static int begins_words(const port_wide *line, size_t length, size_t at, const char *words)
{
	size_t i;
	for (i = 0; words[i]; i++)
		if (at + i >= length || folded(line[at + i]) != folded((unsigned char)words[i]))
			return 0;
	return 1;
}

/* Records a name and its replacement, longest names first so a folder
   matches before its parent. If the name is already present, keep the
   first replacement. Cut the line if either entry calls for it. */
static void put_name(struct name *list, int *count, const port_wide *text, size_t length, const char *word, int cut)
{
	int i, at;
	if (!length || length >= NAME_ROOM)
		return;
	for (i = 0; i < *count; i++)
		if (list[i].length == length && begins(text, length, 0, list[i].text, length))
		{
			list[i].cut |= cut;
			return;
		}
	if (*count == NAMES)
		return;
	for (at = 0; at < *count && list[at].length >= length; at++)
		;
	for (i = *count; i > at; i--)
		list[i] = list[i - 1];
	memset(&list[at], 0, sizeof(list[at]));
	memcpy(list[at].text, text, length * sizeof(*text));
	list[at].length = length;
	list[at].word = word;
	list[at].cut = cut;
	++*count;
}

/* Returns true for a path that names a folder below a root.
   A drive or network share alone says nothing about the folders on it. */
static int is_folder(const port_wide *path, size_t length)
{
	size_t at = 0;
	if (begins_words(path, length, 0, "\\\\?\\"))
		at = begins_words(path, length, 4, "UNC\\") ? 8 : 4;
	if (at == 8 || begins_words(path, length, at, "\\\\"))
	{
		int parts = 0;
		for (; at < length; at++)
			if (!is_slash(path[at]) && (!at || is_slash(path[at - 1])))
				parts++;
		return parts > 2;
	}
	return length > at + 1 && (is_slash(path[at]) || (length > at + 3 && path[at + 1] == ':' && is_slash(path[at + 2])));
}

/* a folder, by its name as it is given, its long and its short one */
static void put_folder(const port_wide *path, const char *word, int cut)
{
	port_wide other[NAME_ROOM];
	size_t length;
	int form;
	for (form = 0; form < 3; form++)
	{
		if (form)
		{
			const unsigned long got = form == 1 ? GetLongPathNameW(path, other, NAME_ROOM) : GetShortPathNameW(path, other, NAME_ROOM);
			if (!got || got >= NAME_ROOM)
				continue;
		}
		else if (wide_length(path) < NAME_ROOM)
			memcpy(other, path, (wide_length(path) + 1) * sizeof(*other));
		else
			continue;
		length = wide_length(other);
		while (length && (is_slash(other[length - 1]) || other[length - 1] == ' '))
			length--;
		if (is_folder(other, length))
			put_name(folders, &folder_count, other, length, word, cut);
		else if (!form)
			return;
	}
}

/* Returns true if NAME matches a whole word in the space-separated list, ignoring case. */
static int one_of(const port_wide *name, size_t length, const char *words)
{
	size_t i, word_length;
	for (; *words; words += word_length + (words[word_length] == ' '))
	{
		word_length = strcspn(words, " ");
		if (word_length != length)
			continue;
		for (i = 0; i < length && folded(name[i]) == folded((unsigned char)words[i]); i++)
			;
		if (i == length)
			return 1;
	}
	return 0;
}

/* Records a user, PC or domain name to hide, and with PARTS each word of it.
   Skip names and words shorter than two UTF-16 code units or listed in PLAIN. */
static void put_user_or_pc(const port_wide *name, const char *word, int parts)
{
	const size_t length = wide_length(name);
	size_t at = 0, end;
	if (length >= 2 && !one_of(name, length, PLAIN))
		put_name(names, &name_count, name, length, word, 0);
	while (parts && at < length)
	{
		while (at < length && !is_word_character(name[at]))
			at++;
		for (end = at; end < length && is_word_character(name[end]); end++)
			;
		if (end >= at + 2 && !one_of(name + at, end - at, PLAIN))
			put_name(names, &name_count, name + at, end - at, word, 0);
		at = end;
	}
}

static int environment(const char *name, port_wide *value)
{
	port_wide wide[64];
	size_t i = 0;
	unsigned long length;
	do
		wide[i] = (unsigned char)name[i];
	while (name[i++]);
	length = GetEnvironmentVariableW(wide, value, NAME_ROOM);
	return length > 0 && length < NAME_ROOM;
}

/* what stands for a letter nobody can read */
#define UNREAD 0xfffd

/* Converts bytes to wide text, trying UTF-8 and then the Windows code page. If both fail,
   it keeps ASCII and replaces each other byte with UNREAD. The caller frees the result.
   *length excludes the terminating zero. */
static port_wide *widened(const char *from, size_t size, size_t *length)
{
	unsigned int letters = UTF_8;
	int need = size ? MultiByteToWideChar(letters, MB_ERR_INVALID_CHARS, from, (int)size, NULL, 0) : 0, i;
	port_wide *text;
	if (size && need <= 0 && GetACP() != UTF_8)
	{
		letters = CP_ACP;
		need = MultiByteToWideChar(letters, MB_ERR_INVALID_CHARS, from, (int)size, NULL, 0);
	}
	text = (port_wide *)malloc(((need > 0 ? (size_t)need : size) + 1) * sizeof(*text));
	if (!text)
		return NULL;
	if (need > 0)
		MultiByteToWideChar(letters, 0, from, (int)size, text, need);
	else
		for (need = (int)size, i = 0; i < need; i++)
			text[i] = (unsigned char)from[i] < 0x80 ? (port_wide)from[i] : UNREAD;
	text[need] = 0;
	*length = (size_t)need;
	return text;
}

static void put_folder_of(const char *path, const char *word)
{
	size_t length;
	port_wide *wide = path && *path ? widened(path, strlen(path), &length) : NULL;
	if (wide)
		put_folder(wide, word, 0);
	free(wide);
}

/* the last part of a path */
static const port_wide *last_part(const port_wide *path)
{
	const port_wide *at, *last = path;
	for (at = path; *at; at++)
		if (is_slash(*at) && at[1])
			last = at + 1;
	return last;
}

/* Convert Wine's WINEHOMEDIR value (\??\unix/... or \??\Z:\...) to
   a drive path. Return NULL for values no longer than \??\unix.
   The four characters after \??\ can be the unix tag. If the first
   is 'u' and the fourth is 'x', replace the prefix and tag with Z:
   in DRIVE and return it. DRIVE must have room for the result and its
   terminator. Otherwise return the part of VALUE after the prefix. */
static const port_wide *wine_home_path(const port_wide *value, port_wide *drive)
{
	enum { drive_offset = 4, unix_offset = 8 };
	const size_t length = wide_length(value);
	if (length <= unix_offset)
		return NULL;
	if (value[drive_offset] != 'u' || value[unix_offset - 1] != 'x')
		return value + drive_offset;
	drive[0] = 'Z';
	drive[1] = ':';
	memcpy(drive + 2, value + unix_offset, (length - unix_offset + 1) * sizeof(*value));
	return drive;
}

/* Records the user's home folder and name to hide in the report. Under Wine it also
   records the host's home folder, given as \??\unix/... or \??\Z:\...
   It takes the last part of each path for the user's name. */
static void learn_home(void)
{
	port_wide value[NAME_ROOM], drive[NAME_ROOM];
	const port_wide *path;
	if (environment("USERPROFILE", value))
	{
		put_folder(value, "(home)", 1);
		put_user_or_pc(last_part(value), "(user)", 0);
	}
	if (environment("WINEHOMEDIR", value) && (path = wine_home_path(value, drive)) != NULL)
	{
		put_folder(path, "(home)", 1);
		/* Skip the drive letter and colon to match the host path on its own too. */
		put_folder(path + 2, "(home)", 1);
		put_user_or_pc(last_part(value), "(user)", 0);
	}
}

static void learn_pc(void)
{
	enum { ComputerNameMax = 8 };
	static const char *const settings[] = {"USERDOMAIN", "USERDOMAIN_ROAMINGPROFILE", "COMPUTERNAME"};
	int (__stdcall *name_of)(int, port_wide *, unsigned long *) = NULL;
	port_wide value[NAME_ROOM];
	unsigned long size = NAME_ROOM;
	void *library;
	size_t i;
	int kind;
	for (i = 0; i < sizeof(settings) / sizeof(settings[0]); i++)
		if (environment(settings[i], value))
			put_user_or_pc(value, "(this PC)", 0);
	if (GetComputerNameW(value, &size))
		put_user_or_pc(value, "(this PC)", 0);
	/* Query GetComputerNameExW for every name kind below ComputerNameMax, including longer network names. */
	library = dlopen("kernel32.dll", RTLD_NOW);
	if (library)
		*(void **)&name_of = dlsym(library, "GetComputerNameExW");
	for (kind = 0; name_of && kind < ComputerNameMax; kind++)
	{
		size = NAME_ROOM;
		if (name_of(kind, value, &size) && size)
			put_user_or_pc(value, "(this PC)", 0);
	}
}

static void learn_user(void)
{
	enum { NameDisplay = 3 };
	unsigned char (__stdcall *name_of)(int, port_wide *, unsigned long *) = NULL;
	port_wide value[NAME_ROOM];
	unsigned long size = NAME_ROOM;
	void *library;
	if (environment("USERNAME", value))
		put_user_or_pc(value, "(user)", 0);
	if (environment("WINEUSERNAME", value))
		put_user_or_pc(value, "(user)", 0);
	/* the name Windows shows for the user, a person's as a rule. (The test has
	   no way to give Wine's user one, so it names it) */
	if (environment("PORT_PC_CHECK_NAME", value))
		put_user_or_pc(value, "(user)", 1);
	library = dlopen("secur32.dll", RTLD_NOW);
	if (library)
		*(void **)&name_of = dlsym(library, "GetUserNameExW");
	if (name_of && name_of(NameDisplay, value, &size) && size)
		put_user_or_pc(value, "(user)", 1);
}

static void learn_names(const char *own, const char *saves)
{
	put_folder_of(own, "(the port's folder)");
	put_folder_of(saves, "(saves)");
	put_folder_of(port_setting("HALO2_PORT_DRIVE_D"), "(your copy of the game)");
	learn_home();
	learn_user(); /* before the PC, which may have the same name: the first word stays */
	learn_pc();
}
