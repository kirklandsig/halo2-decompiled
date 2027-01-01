/* Wine uses the host driver's environment for the shader cache. */
void port_code_folder(void)
{
}

int __cdecl _fileno(FILE *file);
/* Ask the disk for errors before replacing the previous cache.
   The runtime's fsync recovers the disk error when _commit says EBADF. */
static int port_code_sync(FILE *file)
{
	return fsync(_fileno(file)) == 0 || errno == EINVAL || errno == EBADF;
}
