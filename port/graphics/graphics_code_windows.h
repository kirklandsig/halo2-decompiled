/* Leave the shader cache settings to the host, including under Wine. */
void port_code_folder(void)
{
}

int __cdecl _fileno(FILE *file);
/* Ask the disk for errors before replacing the previous cache.
   After _commit fails, fsync uses the system error if there is one. */
static int port_code_sync(FILE *file)
{
	return fsync(_fileno(file)) == 0 || errno == EINVAL || errno == EBADF;
}
