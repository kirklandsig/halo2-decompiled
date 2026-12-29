/* Compare fields in controller maps and settings. Include after the
   declarations of strlen and memcmp. */
#ifndef PORT_RUNTIME_SAME_WORD_H
#define PORT_RUNTIME_SAME_WORD_H

/* Return true if the LENGTH bytes at TEXT match the whole WORD. */
static inline int port_same_word(const char *text, size_t length, const char *word)
{
	return strlen(word) == length && memcmp(text, word, length) == 0;
}

#endif
