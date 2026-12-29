/* port/runtime/fault_line.h: makes one line of a fault's report and writes it to
   the standard error, without the C library's print, since a fault can come in
   the middle of that. sse_fixup.c and arm_faults.c include it.

   Begin with a line of length 0, put the words and numbers, then write it. A
   line that was written is empty again. */
#ifndef PORT_FAULT_LINE_H
#define PORT_FAULT_LINE_H

struct port_fault_line
{
	char text[1024];
	unsigned int length;
};

/* Put a text at the line's end. What does not fit is left out. */
static inline void port_fault_put(struct port_fault_line *line, const char *text)
{
	while (*text && line->length < sizeof(line->text) - 1)
		line->text[line->length++] = *text++;
}

/* Put 0x and eight digits, or sixteen where the value needs more than eight. */
static inline void port_fault_put_hex(struct port_fault_line *line, uint64_t value)
{
	char text[] = "0x0000000000000000";
	int last = value >> 32 ? 17 : 9, i;
	text[last + 1] = 0;
	for (i = last; i > 1; i--, value >>= 4)
		text[i] = "0123456789abcdef"[value & 15];
	port_fault_put(line, text);
}

/* Put a whole number in decimal digits. */
static inline void port_fault_put_number(struct port_fault_line *line, unsigned long value)
{
	char text[24];
	int at = sizeof(text) - 1;
	text[at] = 0;
	do
	{
		text[--at] = (char)('0' + value % 10);
		value /= 10;
	} while (value);
	port_fault_put(line, text + at);
}

/* Add a newline, write the line and empty it. Retry short writes.
   If a write returns zero or fails, discard the rest of the line. */
static inline void port_fault_write(struct port_fault_line *line)
{
	const char *text = line->text;
	unsigned int left;
	line->text[line->length++] = '\n';
	left = line->length;
	while (left > 0)
	{
		long written = (long)write(2, text, left);
		if (written <= 0)
			break; /* nothing else to tell it to */
		text += written;
		left -= (unsigned int)written;
	}
	line->length = 0;
}

#endif
