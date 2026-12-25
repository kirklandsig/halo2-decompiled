/* port: numbers as bytes, for every file here that reads or writes one in a
   datagram, a sound file or a socket address: le has the lowest byte first
   (the port's datagrams, sound files), be the highest first (the port of a
   socket address). Host files and game files include it alike. */
#ifndef PORT_ONLINE_BYTES_H
#define PORT_ONLINE_BYTES_H

static __inline unsigned int port_read_le16(const unsigned char *bytes)
{
	return bytes[0] | (unsigned int)bytes[1] << 8;
}

static __inline unsigned int port_read_le32(const unsigned char *bytes)
{
	return port_read_le16(bytes) | port_read_le16(bytes + 2) << 16;
}

static __inline unsigned int port_read_be16(const unsigned char *bytes)
{
	return (unsigned int)bytes[0] << 8 | bytes[1];
}

static __inline void port_write_le16(unsigned char *bytes, unsigned int value)
{
	bytes[0] = (unsigned char)value;
	bytes[1] = (unsigned char)(value >> 8);
}

static __inline void port_write_le32(unsigned char *bytes, unsigned int value)
{
	port_write_le16(bytes, value);
	port_write_le16(bytes + 2, value >> 16);
}

static __inline void port_write_be16(unsigned char *bytes, unsigned int value)
{
	bytes[0] = (unsigned char)(value >> 8);
	bytes[1] = (unsigned char)value;
}

#endif
