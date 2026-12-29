/* Find likely bool fields in generated inputs. Clang assumes a bool holds 0 or 1,
   while the console reads the stored byte. Other values can cause spurious differences. */

static int compare_with_best_way(struct function const *f, struct trial const *input)
{
	unsigned kinds;
	return compare(f, &best.way, input, &kinds);
}

/* Return 1 if the byte behaves like a bool. The comparison must give SAME
   for 0 and 1 and never give SAME for the other even values tried.
   For the other odd values, it must always or never give SAME.
   A failed call counts as a result other than SAME.
   Clang may look at the lowest bit alone, so all the odd values can agree.
   Several samples help rule out bytes of a float. */
static int is_truth(struct function const *f, struct trial *input, unsigned char *byte)
{
	static unsigned char const even[] = {2, 0x36, 0xc4, 0xee}, odd[] = {0x55, 0x81, 0x99, 0xff};
	const unsigned char was = *byte;
	unsigned i, agree = 0;
	int good = 1;
	for (i = 0; good && i < 2; i++)
	{
		*byte = (unsigned char)i;
		good = compare_with_best_way(f, input) == SAME;
	}
	for (i = 0; good && i < sizeof(even); i++)
	{
		*byte = even[i];
		good = compare_with_best_way(f, input) != SAME;
	}
	for (i = 0; good && i < sizeof(odd); i++)
	{
		*byte = odd[i];
		agree += compare_with_best_way(f, input) == SAME;
	}
	*byte = was;
	return good && (agree == 0 || agree == sizeof(odd));
}

/* Limit each byte of the NUMBER words ahead of word TO to 0 or 1. */
static void limit_to_truths(struct trial *input, int to)
{
	int i;
	for (i = 0; i < to; i++)
		if (shape.kind[i] == NUMBER)
			input->words[i] &= BOOL_BYTE_MASK;
}

/* Find one byte that behaves like a bool and mark it in shape.truths.
   Return 1 if one is found or 0 if the search fails.
   Several bools can cause the difference together. Use binary search to find
   two consecutive lengths of the input prefix. Limiting each byte of the NUMBER
   words in the shorter prefix to 0 or 1 fails to give SAME.
   Limiting one more word gives SAME.
   Keep the shorter prefix limited, test the four bytes of that next word
   and mark the first likely bool. */
static int learn_truth(struct function const *f, struct trial const *input)
{
	static struct trial limited;
	int differ = 0, agree = shape.blocks * WORDS_PER_BLOCK, byte;
	memcpy(&limited, input, trial_size());
	limit_to_truths(&limited, agree);
	if (compare_with_best_way(f, &limited) != SAME)
		return 0;
	while (agree - differ > 1)
	{
		const int middle = (differ + agree) / 2;
		memcpy(&limited, input, trial_size());
		limit_to_truths(&limited, middle);
		if (compare_with_best_way(f, &limited) == SAME)
			agree = middle;
		else
			differ = middle;
	}
	memcpy(&limited, input, trial_size());
	limit_to_truths(&limited, differ);
	for (byte = 0; byte < 4; byte++)
		if (is_truth(f, &limited, (unsigned char *)&limited.words[differ] + byte))
		{
			shape.truths[differ] |= 1u << 8 * byte;
			return 1;
		}
	return 0;
}
