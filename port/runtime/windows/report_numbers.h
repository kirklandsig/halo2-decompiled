/* port/runtime/windows/report_numbers.h: part of report.c: finds the numbers and addresses in
   a line that name a device, an account or a place in a network. Start at identifier_length and
   address_length. Each gives the length of what begins at a place in the line, or 0.

   put_replacement comes first in the file. It writes the label that stands for an item, such as
   (number 2). report_lines.h uses it for the names of maps and films too. */

/* Number each kind separately. Repeated matches keep their number.
   Items that do not fit in the table get a label without a number. */
enum replacement_kind { AN_ADDRESS, A_NUMBER, A_MAP_FILE, A_FILM_FILE, REPLACEMENT_KINDS };
static const char *const replacement_labels[REPLACEMENT_KINDS] = {"address", "number", "map file", "film file"};
#define MAX_REPLACEMENTS 128
static struct
{
	port_wide text[120];
	size_t length;
	enum replacement_kind kind;
	unsigned long number;
} replacements[MAX_REPLACEMENTS];
static unsigned long replacement_numbers[REPLACEMENT_KINDS];
static int replacement_count;

static void put_replacement(struct wide_text *out, enum replacement_kind kind, const port_wide *text, size_t length)
{
	int i;
	for (i = 0; i < replacement_count; i++)
		if (replacements[i].kind == kind && replacements[i].length == length &&
			begins(text, length, 0, replacements[i].text, length))
			break;
	if (i == replacement_count && i < MAX_REPLACEMENTS &&
		length <= sizeof(replacements[0].text) / sizeof(replacements[0].text[0]))
	{
		memcpy(replacements[i].text, text, length * sizeof(*text));
		replacements[i].length = length;
		replacements[i].kind = kind;
		replacements[i].number = ++replacement_numbers[kind];
		replacement_count++;
	}
	add(out, "(");
	add(out, replacement_labels[kind]);
	if (i < replacement_count)
		add_number(out, " %lu", replacements[i].number);
	add(out, ")");
}

static int all_hex(const port_wide *line, size_t length, size_t at, size_t count)
{
	size_t i;
	for (i = 0; i < count; i++)
		if (at + i >= length || !is_hex(line[at + i]))
			return 0;
	return 1;
}

/* Only ASCII letters and digits join an address, number or path to the
   surrounding text. Japanese and Chinese text may have no spaces around it. */
static int is_letter_or_digit(port_wide c) { return c < 0x80 && is_word_character(c); }
static int is_of_word(port_wide c)
{
	return c != ' ' && c != '\t' && c != ',' && c != ';' && c != '"' && c != '\'' && c != '(' && c != ')';
}

static size_t run_of(const port_wide *line, size_t length, size_t at, int (*in)(port_wide))
{
	size_t end = at;
	while (end < length && in(line[end]))
		end++;
	return end - at;
}

static size_t skip_spaces(const port_wide *line, size_t length, size_t at)
{
	while (at < length && (line[at] == ' ' || line[at] == '\t'))
		at++;
	return at;
}

/* the length of "serial number: " and its like, 0 where no such words are */
static size_t serial_words(const port_wide *line, size_t length, size_t at)
{
	size_t i = at, after, separator_start;
	int allows_space = 1;
	if (begins_words(line, length, at, "serial"))
	{
		i += 6;
		allows_space = 0;
	}
	else if (begins_words(line, length, at, "s/n"))
		i += 3;
	else if (begins_words(line, length, at, "sn"))
		i += 2;
	else
		return 0;
	after = i + (i < length && (line[i] == ' ' || line[i] == '_' || line[i] == '-'));
	if (begins_words(line, length, after, "number"))
	{
		i = after + 6;
		allows_space = 1;
	}
	else if (begins_words(line, length, after, "no") || begins_words(line, length, after, "nr"))
	{
		i = after + 2;
		i += i < length && line[i] == '.';
		allows_space = 1;
	}
	i += i < length && (line[i] == '"' || line[i] == '\'');
	after = skip_spaces(line, length, i);
	separator_start = after;
	while (after < length && (line[after] == ':' || line[after] == '=' || line[after] == '#'))
		after++;
	if (after == separator_start)
	{
		if (begins_words(line, length, after, "is "))
			after += 3;
		else if (!allows_space || after == i)
			return 0;
	}
	after = skip_spaces(line, length, after);
	after += after < length && (line[after] == '"' || line[after] == '\'' || line[after] == '(');
	return after - at;
}

/* Finds a serial number after its label and gives its length if it contains a digit. */
static size_t announced_number(const port_wide *line, size_t length, size_t at, size_t *keep)
{
	size_t found, i;
	*keep = serial_words(line, length, at);
	found = *keep ? run_of(line, length, at + *keep, is_of_word) : 0;
	for (i = 0; i < found; i++)
		if (is_digit(line[at + *keep + i]))
			return found;
	return 0;
}

static size_t device_number(const port_wide *line, size_t length, size_t at, size_t *keep)
{
	*keep = 0;
	if (begins_words(line, length, at, "usb-"))
		*keep = 4;
	else if (begins_words(line, length, at, "by-") && !begins_words(line, length, at, "by-hand.txt"))
		*keep = 3;
	else if (begins_words(line, length, at, "vid_"))
	{
		const size_t end = at + 4 + run_of(line, length, at + 4, is_hex);
		if (begins_words(line, length, end, "&pid_"))
			*keep = end + 5 + run_of(line, length, end + 5, is_hex) - at;
	}
	return *keep ? run_of(line, length, at + *keep, is_of_word) : 0;
}

/* S-1-5-21-... */
static size_t account_number(const port_wide *line, size_t length, size_t at)
{
	size_t end = at + 3, groups = 0;
	if (!begins_words(line, length, at, "S-1-"))
		return 0;
	for (; end + 1 < length && line[end] == '-' && is_digit(line[end + 1]); groups++)
		end += 1 + run_of(line, length, end + 1, is_digit);
	return groups > 1 ? end - at : 0;
}

/* letters and digits in groups: 8-4-4-4-12, a disk's 4-4, a product's fives */
static size_t grouped_number(const port_wide *line, size_t length, size_t at)
{
	size_t size[8] = {0}, groups = 0, fives = 0, end;
	int hex = 1;
	for (end = at; groups < 8; end++)
	{
		size[groups] = run_of(line, length, end, is_letter_or_digit);
		hex &= run_of(line, length, end, is_hex) == size[groups];
		end += size[groups++];
		if (end + 1 >= length || line[end] != '-' || !is_letter_or_digit(line[end + 1]))
			break;
	}
	if (end < length && is_letter_or_digit(line[end]))
		return 0;
	while (fives < groups && size[fives] == 5)
		fives++;
	if ((hex && groups == 5 && size[0] == 8 && size[1] == 4 && size[2] == 4 && size[3] == 4 && size[4] == 12) ||
		(hex && groups == 2 && size[0] == 4 && size[1] == 4) || (groups >= 4 && fives == groups))
		return end - at;
	return 0;
}

/* Finds a possible identifier made of capital letters and digits and gives its length.
   It requires a letter beyond F and excludes color formats such as R32G32B32A32. */
static size_t capitals_number(const port_wide *line, size_t length, size_t at)
{
	enum { MIN_IDENTIFIER_LENGTH = 10, MIN_IDENTIFIER_DIGITS = 3 };
	int digits = 0, has_letter_beyond_f = 0, looks_like_color_format = 1;
	size_t end;
	for (end = at; end < length && (is_digit(line[end]) || (line[end] >= 'A' && line[end] <= 'Z')); end++)
	{
		digits += is_digit(line[end]);
		has_letter_beyond_f |= line[end] >= 'G';
		looks_like_color_format &= is_digit(line[end]) ? end > at : end + 1 < length && is_digit(line[end + 1]);
	}
	if (end - at < MIN_IDENTIFIER_LENGTH || digits < MIN_IDENTIFIER_DIGITS ||
		!has_letter_beyond_f || looks_like_color_format)
		return 0;
	return end == length || !is_letter_or_digit(line[end]) ? end - at : 0;
}

/* Match disk, device and account identifiers at AT. Return the length
   to hide, or 0 for no match. Where present, *keep counts the characters
   to copy before the identifier. */
static size_t identifier_length(const port_wide *line, size_t length, size_t at, size_t *keep)
{
	size_t found = announced_number(line, length, at, keep);
	if (!found)
		found = device_number(line, length, at, keep);
	if (found)
		return found;
	*keep = 0;
	found = account_number(line, length, at);
	if (!found)
		found = grouped_number(line, length, at);
	return found ? found : capitals_number(line, length, at);
}

/* a row of single bytes that begins at AT: six or more with a space between
   them, or four or more with 0x and an optional comma before each space;
   its length, or 0 */
static size_t byte_row(const port_wide *line, size_t length, size_t at)
{
	const size_t prefix_length = begins_words(line, length, at, "0x") ? 2 : 0;
	const size_t byte_length = prefix_length + 2;
	size_t end = at, next = at, count = 0;
	while (all_hex(line, length, next + prefix_length, 2) &&
		(!prefix_length || begins_words(line, length, next, "0x")) &&
		(next + byte_length == length || !is_letter_or_digit(line[next + byte_length])))
	{
		end = next + byte_length;
		count++;
		next = end + (prefix_length && end < length && line[end] == ',');
		if (next >= length || line[next++] != ' ')
			break;
	}
	return count >= (prefix_length ? 4u : 6u) ? end - at : 0;
}

static int is_of_page(port_wide c) { return c != ' ' && c != '\t' && c != '"' && c != '\'' && c != '<' && c != '>'; }
static int is_of_host(port_wide c) { return is_letter_or_digit(c) || c == '-'; }

/* the length of a page's address, or of a computer's name in a home network */
static size_t name_address(const port_wide *line, size_t length, size_t at)
{
	size_t end = at, found, part = at, previous_part = at;
	while (end < length && (is_letter_or_digit(line[end]) || line[end] == '+' || line[end] == '.' || line[end] == '-'))
		end++;
	if (end > at && !is_digit(line[at]) && begins_words(line, length, end, "://") &&
		(found = run_of(line, length, end + 3, is_of_page)) != 0)
	{
		for (end += 3 + found; strchr(".,;:)", (char)line[end - 1]) && line[end - 1] < 0x80; end--)
			;
		return end - at;
	}
	/* The last part names the network. A lone .box or .private may
	   just as well be a file's ending. */
	end = at + run_of(line, length, at, is_of_host);
	while (end > at && end + 1 < length && line[end] == '.' && is_of_host(line[end + 1]))
	{
		previous_part = part;
		part = end + 1;
		end = part + run_of(line, length, part, is_of_host);
	}
	if (part == at || (end < length && line[end] == '_'))
		return 0;
	if (one_of(line + part, end - part, "local lan home localdomain internal intranet localnet homenet homelan homegroup router") ||
		(previous_part > at && (one_of(line + part, end - part, "box private") ||
			one_of(line + previous_part, end - previous_part, "home.arpa mshome.net speedport.ip"))))
		return end - at;
	return 0;
}

static size_t email_length(const port_wide *line, size_t length, size_t at)
{
	size_t end, i;
	/* a mailbox: a name, the sign, a place with a dot */
	for (end = at; end < length && (is_word_character(line[end]) || line[end] == '.' || line[end] == '_' ||
			line[end] == '%' ||
		line[end] == '+' || line[end] == '-'); end++)
		;
	if (end > at && end < length && line[end] == '@')
	{
		int dot = 0;
		for (i = end + 1; i < length && (is_word_character(line[i]) || line[i] == '.' || line[i] == '-'); i++)
			dot |= line[i] == '.' && i > end + 1 && line[i - 1] != '.' && i + 2 < length &&
				is_word_character(line[i + 1]) && !is_digit(line[i + 1]) && is_word_character(line[i + 2]);
		while (line[i - 1] == '.' || line[i - 1] == '-')
			i--;
		if (dot)
			return i - at;
	}
	return 0;
}

static size_t hex_bytes_length(const port_wide *line, size_t length, size_t at)
{
	size_t end = at + run_of(line, length, at, is_hex), i;
	if (end - at >= 12 && (end == length || !is_letter_or_digit(line[end])))
		return end - at;
	if (begins_words(line, length, at, "0x") && (i = run_of(line, length, at + 2, is_hex)) >= 12 &&
		(at + 2 + i == length || !is_letter_or_digit(line[at + 2 + i])))
		return 2 + i;
	return byte_row(line, length, at);
}

enum { MAC_PAIRS = 6, MAC_LENGTH = MAC_PAIRS * 3 - 1 };

/* Whether six pairs of hexadecimal digits begin at AT, with any of these separators between them.
   The caller decides what may follow the address. */
static int matches_mac(const port_wide *line, size_t length, size_t at, const char *separators)
{
	size_t pair;
	if (at > length || length - at < MAC_LENGTH)
		return 0;
	for (pair = 0; pair < MAC_PAIRS; pair++)
	{
		if (pair)
		{
			const port_wide separator = line[at++];
			if (!separator || separator >= 0x80 || !strchr(separators, (char)separator))
				return 0;
		}
		if (!all_hex(line, length, at, 2))
			return 0;
		at += 2;
	}
	return 1;
}

static size_t ipv6_or_mac_length(const port_wide *line, size_t length, size_t at)
{
	size_t end, i, digits, marks;
	int twice, group_too_long;
	/* groups of hexadecimal digits: a network card's number has six of two, an
	   address eight, or fewer and "::" */
	for (end = at; end < length && (is_hex(line[end]) || line[end] == ':'); end++)
		;
	if (end == length || !is_letter_or_digit(line[end]))
	{
		if (end > at + 1 && line[end - 1] == ':' && line[end - 2] != ':')
			end--; /* a sentence's own */
		for (i = at, marks = digits = 0, twice = group_too_long = 0; i < end; i++)
		{
			digits = line[i] == ':' ? 0 : digits + 1;
			marks += line[i] == ':';
			twice |= i > at && line[i] == ':' && line[i - 1] == ':';
			group_too_long |= digits > 4;
		}
		if (end - at == MAC_LENGTH && matches_mac(line, end, at, ":"))
			return MAC_LENGTH;
		if (!group_too_long && end - at > 2 && (twice || marks == 7))
		{
			/* (an older address may stand at its end, ::ffff:1.2.3.4) */
			while (twice && end + 1 < length && line[end] == '.' && is_digit(line[end + 1]))
				for (end++; end < length && is_digit(line[end]); end++)
					;
			return end - at;
		}
	}
	if (matches_mac(line, length, at, "-_") &&
		(at + MAC_LENGTH == length || !is_letter_or_digit(line[at + MAC_LENGTH])))
		return MAC_LENGTH;
	return 0;
}

static size_t ipv4_length(const port_wide *line, size_t length, size_t at)
{
	size_t i, count, digits;
	unsigned long value;
	/* four numbers with dots between them */
	for (i = at, count = 0; count < 4; count++)
	{
		for (value = 0, digits = 0; i < length && is_digit(line[i]) && digits < 4; i++, digits++)
			value = value * 10 + (unsigned long)(line[i] - '0');
		if (!digits || digits > 3 || value > 255)
			return 0;
		if (count < 3 && (i >= length || line[i++] != '.'))
			return 0;
	}
	return i < length && (is_letter_or_digit(line[i]) || (line[i] == '.' && i + 1 < length && is_digit(line[i + 1]))) ? 0 : i - at;
}

/* Matches an address or byte dump at AT in report order and returns the length
   to hide, or 0 for no match. Sets *bytes to 1 for a byte dump and 0 otherwise.
   The caller omits byte dumps and gives addresses a stable number so the same
   address can be recognized across lines. Addresses that do not fit in the table
   get a label without a number. */
static size_t address_length(const port_wide *line, size_t length, size_t at, int *bytes)
{
	size_t found;
	*bytes = 0;
	found = email_length(line, length, at);
	if (!found)
		found = name_address(line, length, at);
	if (found)
		return found;
	found = hex_bytes_length(line, length, at);
	if (found)
	{
		*bytes = 1;
		return found;
	}
	found = ipv6_or_mac_length(line, length, at);
	return found ? found : ipv4_length(line, length, at);
}
