/* Errors a remote file system can return when its connection fails. */
static int port_network_disk_error(int error)
{
	switch (error)
	{
	case ETIMEDOUT:
	case EHOSTDOWN:
	case EHOSTUNREACH:
	case ENETDOWN:
	case ENETUNREACH:
	case ENOTCONN:
	case ECONNABORTED:
	case ECONNRESET:
		return 1;
	default:
		return 0;
	}
}
