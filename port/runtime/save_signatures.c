/* port/runtime/save_signatures.c: the signature that ends a signed file of a
   save, by the console's calls for it, and whether a file has the one it
   should have.

   A signature is the SHA-1 digest (20 bytes) of a fixed prefix, the
   non-roamable flag and the data (the port's choice of digest: the game
   needs only the same 20 bytes for the same data, and different ones when
   the data changes). SHA-1 as published in FIPS 180. The flag is the game's
   XCALCSIG_FLAG_NON_ROAMABLE, which ties a signature to one console. Here it
   is only one more byte before the data: no signature is tied to a PC.

   What the game's code shows: XCalculateSignatureBegin returns
   INVALID_HANDLE_VALUE on failure (saved_preferences.cpp), Update and End
   return ERROR_SUCCESS on success, End with NULL abandons one
   (saved_game_file_tasks.cpp), and the game compares a computed signature
   with a stored one byte for byte. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "save_files.h"

struct port_sha1
{
	uint32_t state[5];
	uint64_t length;
	unsigned char block[64];
	size_t used;
};

static uint32_t port_rotate(uint32_t value, int bits)
{
	return (value << bits) | (value >> (32 - bits));
}

static void port_sha1_block(struct port_sha1 *sha, const unsigned char *block)
{
	uint32_t w[80], a, b, c, d, e;
	int i;
	for (i = 0; i < 16; i++)
		w[i] = (uint32_t)block[i * 4] << 24 | (uint32_t)block[i * 4 + 1] << 16 | (uint32_t)block[i * 4 + 2] << 8 | block[i * 4 + 3];
	for (i = 16; i < 80; i++)
		w[i] = port_rotate(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
	a = sha->state[0]; b = sha->state[1]; c = sha->state[2]; d = sha->state[3]; e = sha->state[4];
	for (i = 0; i < 80; i++)
	{
		uint32_t f, k, t;
		if (i < 20) { f = (b & c) | (~b & d); k = 0x5a827999; }
		else if (i < 40) { f = b ^ c ^ d; k = 0x6ed9eba1; }
		else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8f1bbcdc; }
		else { f = b ^ c ^ d; k = 0xca62c1d6; }
		t = port_rotate(a, 5) + f + e + k + w[i];
		e = d; d = c; c = port_rotate(b, 30); b = a; a = t;
	}
	sha->state[0] += a; sha->state[1] += b; sha->state[2] += c; sha->state[3] += d; sha->state[4] += e;
}

static void port_sha1_start(struct port_sha1 *sha)
{
	sha->state[0] = 0x67452301;
	sha->state[1] = 0xefcdab89;
	sha->state[2] = 0x98badcfe;
	sha->state[3] = 0x10325476;
	sha->state[4] = 0xc3d2e1f0;
	sha->length = 0;
	sha->used = 0;
}

static void port_sha1_add(struct port_sha1 *sha, const unsigned char *data, size_t size)
{
	sha->length += size;
	while (size)
	{
		size_t n = sizeof(sha->block) - sha->used;
		if (n > size)
			n = size;
		memcpy(sha->block + sha->used, data, n);
		sha->used += n;
		data += n;
		size -= n;
		if (sha->used == sizeof(sha->block))
		{
			port_sha1_block(sha, sha->block);
			sha->used = 0;
		}
	}
}

static void port_sha1_end(struct port_sha1 *sha, unsigned char digest[PORT_SAVE_SIGNATURE])
{
	uint64_t bits = sha->length * 8;
	unsigned char pad = 0x80;
	unsigned char length[sizeof(bits)];
	size_t i;
	port_sha1_add(sha, &pad, 1);
	pad = 0;
	while (sha->used != sizeof(sha->block) - sizeof(length))
		port_sha1_add(sha, &pad, 1);
	for (i = 0; i < sizeof(length); i++)
		length[sizeof(length) - 1 - i] = (unsigned char)(bits >> (8 * i));
	port_sha1_add(sha, length, sizeof(length));
	for (i = 0; i < PORT_SAVE_SIGNATURE; i++)
		digest[i] = (unsigned char)(sha->state[i / 4] >> (24 - 8 * (i % 4)));
}

/* the prefix every signature starts from (the port's own) */
static const char port_signature_prefix[] = "port save signature";

/* Starts a signature with the prefix, including its terminating zero, and the non-roamable flag. */
static void port_signature_start(struct port_sha1 *sha, unsigned char flag)
{
	port_sha1_start(sha);
	port_sha1_add(sha, (const unsigned char *)port_signature_prefix, sizeof(port_signature_prefix));
	port_sha1_add(sha, &flag, 1);
}

/* Sign the body of a profile or game type with the non-roamable flag clear. */
static void port_signature_bytes(const unsigned char *bytes, size_t length, unsigned char digest[PORT_SAVE_SIGNATURE])
{
	struct port_sha1 sha;
	port_signature_start(&sha, 0);
	port_sha1_add(&sha, bytes, length);
	port_sha1_end(&sha, digest);
}

int port_save_sign_change(const unsigned char *before, unsigned char *after, size_t size)
{
	const size_t body = size - PORT_SAVE_SIGNATURE;
	unsigned char digest[PORT_SAVE_SIGNATURE];
	port_signature_bytes(before, body, digest);
	if (memcmp(before + body, digest, sizeof(digest)) != 0)
		return 0;
	port_signature_bytes(after, body, after + body);
	return 1;
}

/* Whether the file's last 20 bytes are the signature of the rest of its SIZE bytes, made with this flag: 1, 0, or -1 where
   it cannot be read just now. */
static int port_signature_fits(int file, long long size, unsigned char flag)
{
	unsigned char bytes[0x4000], digest[PORT_SAVE_SIGNATURE];
	long long left = size - PORT_SAVE_SIGNATURE;
	ssize_t got = 0;
	struct port_sha1 sha;
	if (lseek(file, 0, SEEK_SET) != 0)
		return -1;
	port_signature_start(&sha, flag);
	while (left > 0 && (got = read(file, bytes, left < (long long)sizeof(bytes) ? (size_t)left : sizeof(bytes))) > 0)
	{
		port_sha1_add(&sha, bytes, (size_t)got);
		left -= got;
	}
	port_sha1_end(&sha, digest);
	if (got >= 0 && left == 0)
		got = read(file, bytes, sizeof(digest));
	return got < 0 ? -1 : left == 0 && got == sizeof(digest) && memcmp(bytes, digest, sizeof(digest)) == 0;
}

int port_save_file_signed(const char *host_path)
{
	const int file = open(host_path, O_RDONLY | O_CLOEXEC);
	struct stat status;
	int is_signed;
	if (file < 0)
		return -1;
	if (fstat(file, &status) != 0)
		is_signed = -1;
	else if (!S_ISREG(status.st_mode) || status.st_size <= PORT_SAVE_SIGNATURE)
		is_signed = 0;
	else
	{
		/* (the flag is not kept with the file) */
		is_signed = port_signature_fits(file, status.st_size, 0);
		if (!is_signed)
			is_signed = port_signature_fits(file, status.st_size, 1);
	}
	close(file);
	return is_signed;
}

PORT_EXPORT(XCalculateSignatureBegin, "_XCalculateSignatureBegin@4");
HANDLE WINAPI port_XCalculateSignatureBegin(DWORD flags)
{
	HANDLE handle;
	struct port_sha1 *sha = (struct port_sha1 *)malloc(sizeof(*sha));
	if (!sha)
	{
		port_set_error(PORT_ERROR_NOT_ENOUGH_MEMORY);
		return INVALID_HANDLE_VALUE;
	}
	port_signature_start(sha, (flags & XCALCSIG_FLAG_NON_ROAMABLE) ? 1 : 0);
	handle = port_handle_new(PORT_HANDLE_SIGNATURE, sha, free);
	if (!handle)
	{
		free(sha);
		return INVALID_HANDLE_VALUE;
	}
	return handle;
}

PORT_EXPORT(XCalculateSignatureUpdate, "_XCalculateSignatureUpdate@12");
DWORD WINAPI port_XCalculateSignatureUpdate(HANDLE handle, const BYTE *data, DWORD size)
{
	struct port_sha1 *sha = (struct port_sha1 *)port_handle_hold(handle, PORT_HANDLE_SIGNATURE);
	DWORD result = ERROR_SUCCESS;
	if (!sha)
		return PORT_ERROR_INVALID_HANDLE;
	if (size && !data)
		result = PORT_ERROR_INVALID_PARAMETER;
	else
		port_sha1_add(sha, data, size);
	port_handle_drop(handle);
	return result;
}

/* Ends a calculation, stores its signature in RESULT and frees the handle. NULL for RESULT gives the calculation up. */
PORT_EXPORT(XCalculateSignatureEnd, "_XCalculateSignatureEnd@8");
DWORD WINAPI port_XCalculateSignatureEnd(HANDLE handle, XCALCSIG_SIGNATURE *result)
{
	struct port_sha1 *sha = (struct port_sha1 *)port_handle_hold(handle, PORT_HANDLE_SIGNATURE);
	if (!sha)
		return PORT_ERROR_INVALID_HANDLE;
	if (result)
		port_sha1_end(sha, result->port_bytes);
	port_handle_close_kind(handle, PORT_HANDLE_SIGNATURE); /* freed when the last hold is dropped */
	port_handle_drop(handle);
	return ERROR_SUCCESS;
}
