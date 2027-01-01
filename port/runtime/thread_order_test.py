"""Try short orders of failing thread calls on 64-bit Linux.

    python3 -B port/runtime/thread_order_test.py

Build the ARM signal stack routine without the register dump. Use real
threads and mappings. A failed setup must leave no stack, and a successful
one must survive a second call and be freed at thread exit. Also try every
order of starting or refusing the host test's two deletion workers.
The host test needs x86_64 for its x87 checks.
"""
from collections import deque
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent

STACK = r"""
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <sys/mman.h>
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#define PORT_HOST_CALL
#define port_setting_off(name) 0
static char step;
static int mapped;

/* Count successful allocations and releases, including destructor calls. */
static void *allocate(size_t size)
{
    void *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(p != MAP_FAILED);
    mapped++;
    return p;
}
#define mmap(a,n,...) allocate(n)
#define munmap(a,n) (mapped--, munmap(a,n))
#define pthread_key_create(k,d) (step == 'K' ? EAGAIN : pthread_key_create(k,d))
#define pthread_setspecific(k,v) (step == 'B' ? ENOMEM : pthread_setspecific(k,v))
#define sigaltstack(s,old) (step == 'I' && (s) != NULL ? -1 : sigaltstack(s,old))
#include "stack.h"

/* K refuses key creation, B refuses binding, I refuses installation and S allows all. */
static void *try_stack(void *argument)
{
    const char *order = argument;
    int ready = 0;
    for (const char *p = order; (step = *p); p++)
    {
        stack_t stack;
        ready |= *order != 'K' && step != 'B' && step != 'I';
        int got = port_host_fault_stack();
        assert(!sigaltstack(NULL, &stack));
        if (got != ready || mapped != ready || (!(stack.ss_flags & SS_DISABLE)) != ready)
            exit(1);
    }
    printf("%d %d\n", *order != 'K', ready);
    return NULL;
}

int main(int argc, char **argv)
{
    pthread_t thread;
    assert(!pthread_create(&thread, NULL, try_stack, argv[1]));
    assert(!pthread_join(thread, NULL));
    return mapped != 0;
}
"""

DELETE = r"""
#define main host_main
#include "windows/host_layer_test.c"
#undef main

static const char *order;
int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);

/* F refuses just this worker. A surviving worker must still reach its join. */
int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *attr, void *(*run)(void *), void *arg)
{
    if (run == delete_each_round && *order++ == 'F')
        return EAGAIN;
    return __real_pthread_create(t, attr, run, arg);
}

int main(int argc, char **argv)
{
    order = argv[1];
    test_names_from_threads(argv[2]);
    return test_failures != !!strchr(argv[1], 'F') || *order;
}
"""


def search(program, steps, folder):
    """Visit each stack state once, or both worker choices in each position."""
    todo, seen, failed = deque([""]), set(), []
    while todo:
        prefix = todo.popleft()
        for step in steps:
            order = prefix + step
            if program.name == "delete" and len(order) < 2:
                todo.append(order)
                continue
            try:
                run = subprocess.run([program, order, folder], stdout=subprocess.PIPE, timeout=3)
            except subprocess.TimeoutExpired:
                failed.append(order + " (hung)")
                continue
            if run.returncode:
                failed.append(order)
            elif program.name == "stack" and len(order) < 3 and run.stdout not in seen:
                seen.add(run.stdout)
                todo.append(order)
    print(program.name, "shortest failure " + failed[0] if failed else "ok")
    return not failed


def main():
    Path("build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir="build") as temp:
        folder = Path(temp)
        source = (HERE / "arm_faults.c").read_text()
        size = next(line for line in source.splitlines() if line.startswith("#define PORT_FAULT_STACK "))
        stack = source[source.index("static pthread_key_t"):source.index('#include "program_end_linux.h"')]
        (folder / "stack.h").write_text(size + "\n" + stack)
        for name, body, flags in [("stack", STACK, []), ("delete", DELETE, ["-Wl,--wrap=pthread_create"])]:
            subprocess.run(["clang", "-O1", "-I", HERE, "-I", folder, "-ffunction-sections", "-Wl,--gc-sections", "-pthread",
                            *flags, "-o", folder / name, "-x", "c", "-"], input=body, text=True, check=True)
        ok = search(folder / "stack", "KBIS", folder)
        return not (search(folder / "delete", "SF", folder) and ok)


if __name__ == "__main__":
    raise SystemExit(main())
