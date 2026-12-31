/* The Windows host layer reports a disconnected network drive as EIO,
   already handled with the device errors in drives.c. */
static int port_network_disk_error(int error)
{
	(void)error;
	return 0;
}
