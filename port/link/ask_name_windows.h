/* A path dropped into the Windows console needs only its outer
   quotes removed. Backslashes separate folders. */
static void unquote_name(char *name, size_t *first, size_t *end, char quote)
{
	(void)name;
	(void)first;
	(void)end;
	(void)quote;
}
