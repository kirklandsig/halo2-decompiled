"""Provide marked C++ samples and create temporary repositories for source tests."""
import subprocess


SOURCE = '''#include "base_definitions.h"
#include "crc.h"

// @retail 0x163ba0
void crc32_add_bytes(
	unsigned long *crc_reference,
	void const *buffer,
	long buffer_size)
{
}

// @retail 0x163c00
PRIVATE void crc32_build_table(unsigned long *crc_table)
{
}

// @retail 0x259d0
real random_real_between(unsigned long *seed, char const *file, long line, real lower_bound, real upper_bound)
{
	return lower_bound;
}
'''


STUBS = '''#include "base_definitions.h"

// @stub 0x2f0a40
real physlib_vector4_length(real const *v)
{
	return 0;
}
'''


def git(repo, *args):
    """Run Git in the test repository with a temporary author identity."""
    subprocess.run(['git', '-c', 'user.name=t', '-c', 'user.email=t@t', *args], cwd=repo, check=True,
                   capture_output=True)


def init_source_repo(repo, text):
    """Create a temporary Git repository and return the path of its one source file."""
    source = repo / 'src' / 'x.cpp'
    source.parent.mkdir(parents=True)
    source.write_text(text)
    git(repo, 'init', '-q', '-b', 'main')
    git(repo, 'add', 'src/x.cpp')
    git(repo, 'commit', '-q', '-m', 'start')
    return source
