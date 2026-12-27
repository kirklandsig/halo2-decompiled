/* port/macos/app/stub.c: the application's executable (port/macos/bundle.py). It runs Resources/launch.sh as a child and
   stays until that has ended, so that the system's permission questions are asked in the application's name. A signal to
   quit goes on to the child. The status is the child's, 128 and the signal's number when one ended it. */
#include <limits.h>
#include <mach-o/dyld.h>
#include <signal.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>

/* the statuses of its own */
#define NO_START 70 /* its own place is not known, or there is no memory */
#define NO_CHILD 71 /* the system starts no shell */

extern char **environ;
static volatile pid_t child;

static void pass_on(int number)
{
    if (child > 0)
        kill(child, number);
}

int main(int argc, char **argv)
{
    char own[PATH_MAX], real[PATH_MAX], script[PATH_MAX + 32];
    uint32_t size = sizeof(own);
    if (_NSGetExecutablePath(own, &size) || !realpath(own, real))
        return NO_START;
    *strrchr(real, '/') = 0; /* Contents/MacOS */
    snprintf(script, sizeof(script), "%s/../Resources/launch.sh", real);
    char **words = calloc((size_t)argc + 3, sizeof(*words));
    if (!words)
        return NO_START;
    words[0] = "sh";
    words[1] = script;
    for (int i = 1; i < argc; ++i)
        words[i + 1] = argv[i];

    static const int quit_signals[] = {SIGTERM, SIGINT, SIGHUP};
    sigset_t quits, before;
    sigemptyset(&quits);
    for (size_t i = 0; i < sizeof(quit_signals) / sizeof(quit_signals[0]); ++i) {
        signal(quit_signals[i], pass_on);
        sigaddset(&quits, quit_signals[i]);
    }
    /* a program that starts this one may have left it ignored, and then no child's end can be waited for */
    signal(SIGCHLD, SIG_DFL);

    /* during the spawn a quit is held back until there is a child to pass it on to. The child gets the old signal mask. */
    sigprocmask(SIG_BLOCK, &quits, &before);
    posix_spawnattr_t attributes;
    posix_spawnattr_init(&attributes);
    posix_spawnattr_setsigmask(&attributes, &before);
    posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGMASK);
    pid_t made;
    if (posix_spawn(&made, "/bin/sh", NULL, &attributes, words, environ))
        return NO_CHILD;
    child = made;
    sigprocmask(SIG_SETMASK, &before, NULL);

    int status;
    while (waitpid(made, &status, 0) != made)
        ; /* a signal that was passed on ends the wait early */
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}
