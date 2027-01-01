/* What the film player tells about the films. Part of movie.c.
   Standard error reports failures and early closes up to separate limits. An inactive sound output is noted
   only in the app's report. A film that plays to its end without a fault gets no such line.
   In an app each film also has one line that stays in the report of the run (film_note and what follows it):
   its size, its length and its sound, what went wrong, and how far the game played it.
   If the decoder is unavailable, one line reports that failure for all films together. */
#ifndef PORT_LIBRARY_FILM_REPORT_H
#define PORT_LIBRARY_FILM_REPORT_H

#include "../runtime/host_input.h"

extern __typeof__(port_gamepad_down) port_gamepad_down FILM_OPTIONAL;

/* Lists buttons down, or "none". Digital buttons use the last read, analog the higher of the last two. */
static void film_buttons_down(char *text, size_t size)
{
    int count = 0;
    if (film_has(port_gamepad_down))
        count = port_gamepad_down(text, (unsigned)size);
    if (!count)
        snprintf(text, size, "none");
}

/* ---- the app's report ---- */

#ifdef PORT_APP
/* The game has three films. The fourth place is for a line on all of them together.
   All four lines must fit in PORT_KEPT_FILMS_BYTES (compat/not_x86/app_internal.h). */
enum { film_noted_most = 4, film_noted_line_bytes = 640 };
static struct film_noted {
    char name[40];       /* the file's own, without its folder: the report shows no paths */
    char facts[120];     /* its size, length and sound track */
    const char *trouble; /* what went wrong, or NULL */
    char state[260];     /* how far the game played it. Empty for a film that did not open */
    unsigned opened;     /* how often the game opened it */
} film_noted[film_noted_most];
static pthread_mutex_t film_noted_lock = PTHREAD_MUTEX_INITIALIZER;

/* Returns the film's place, a free one the first time or the last one when all are taken. The caller holds the lock. */
static struct film_noted *film_noted_place(const char *name)
{
    const char *own = name, *p;
    unsigned i = 0;
    for (p = name; *p; ++p)
        if (*p == '/' || *p == '\\')
            own = p + 1;
    while (i < film_noted_most - 1 && film_noted[i].name[0] && strcmp(film_noted[i].name, own))
        ++i;
    if (strcmp(film_noted[i].name, own)) {
        memset(&film_noted[i], 0, sizeof(film_noted[i]));
        snprintf(film_noted[i].name, sizeof(film_noted[i].name), "%s", own);
    }
    return &film_noted[i];
}

/* Hands all films' lines to the report in the place of the ones before. The caller holds the lock. */
static void film_noted_keep(void)
{
    char text[film_noted_most * film_noted_line_bytes];
    size_t used = 0;
    unsigned i;
    text[0] = 0;
    for (i = 0; i < film_noted_most && film_noted[i].name[0]; ++i) {
        const struct film_noted *film = &film_noted[i];
        char times[40] = "";
        if (film->opened > 1)
            snprintf(times, sizeof(times), " (opened %u times)", film->opened);
        used += (size_t)snprintf(text + used, sizeof(text) - used, "film: %s: %s%s%s%s%s%s\n", film->name, film->facts,
                                 film->facts[0] && film->trouble ? "; " : "", film->trouble ? film->trouble : "",
                                 film->state[0] ? "; " : "", film->state, times);
        if (used >= sizeof(text))
            break;
    }
    port_app_keep(PORT_KEPT_FILMS, text);
}

/* Notes what went wrong with a film. */
static void film_note(const char *name, const char *trouble)
{
    pthread_mutex_lock(&film_noted_lock);
    film_noted_place(name)->trouble = trouble;
    film_noted_keep();
    pthread_mutex_unlock(&film_noted_lock);
}

/* Notes what a film's file says of itself, before the film opens.
   A failed read leaves no facts or playback state for this attempt. */
static void film_note_file(const char *name, const struct film_file *file)
{
    char sound[60] = "no sound track";
    if (file && file->tracks)
        snprintf(sound, sizeof(sound), "sound at %u Hz in %s", file->track_rate,
                 file->track_flags & film_track_stereo ? "2 channels" : "1 channel");
    pthread_mutex_lock(&film_noted_lock);
    struct film_noted *film = film_noted_place(name);
    film->trouble = NULL;
    film->state[0] = 0;
    film->facts[0] = 0;
    if (file)
        snprintf(film->facts, sizeof(film->facts), "%u by %u, %u pictures in %.1f s, %s", file->width, file->height,
                 file->frames, (double)file->frames * file->rate_divisor / file->rate, sound);
    pthread_mutex_unlock(&film_noted_lock);
}

/* Notes that a film is open. The line stays so when a run ends in the middle of the film. */
static void film_note_opened(const char *name)
{
    pthread_mutex_lock(&film_noted_lock);
    struct film_noted *film = film_noted_place(name);
    ++film->opened;
    snprintf(film->state, sizeof(film->state), "it plays");
    film_noted_keep();
    pthread_mutex_unlock(&film_noted_lock);
}

/* Notes how far a film was played: the number its picture counter had at the close, the seconds it was open and
   the duration of sound packets retired since playback began or restarted. The caller gives the count of all
   pictures while the counter is wrapped, and less than 0 seconds of sound for a film without a stream. */
static void film_note_closed(const char *name, unsigned number, double seconds, double sound)
{
    char down[120], heard[60] = "";
    film_buttons_down(down, sizeof(down));
    if (sound >= 0)
        snprintf(heard, sizeof(heard), ", %.1f s of its sound played", sound);
    pthread_mutex_lock(&film_noted_lock);
    struct film_noted *film = film_noted_place(name);
    snprintf(film->state, sizeof(film->state), "closed at picture %u after %.1f s%s, buttons down: %s", number, seconds,
             heard, down);
    film_noted_keep();
    pthread_mutex_unlock(&film_noted_lock);
}
#else
/* Outside the app these calls keep no separate film report. */
#define film_note(name, trouble) ((void)(name), (void)(trouble))
#define film_note_file(name, file) ((void)(name), (void)(file))
#define film_note_opened(name) ((void)(name))
#define film_note_closed(name, number, seconds, sound) ((void)(name), (void)(number), (void)(seconds), (void)(sound))
#endif

/* ---- standard error ---- */

/* Tells of a failure on standard error and in the app's report. A new header clears that film's error. Standard error
   gets each once for a film's name, and a limited number in all, because the idle menu keeps trying to open the same film.
   why must be a fixed text that is never changed or freed. Its address is kept and tells one failure from another.
   The list of what was said keeps each name as its 32-bit FNV-1a hash. */
static void film_report_once(const char *name, const char *why)
{
    static struct { uint32_t name_hash; const char *why; } said[32];
    static unsigned count;
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    uint32_t hash = 2166136261u;
    const char *p;
    unsigned i;
    int fresh = 1;
    film_note(name, why);
    for (p = name; *p; ++p)
        hash = (hash ^ (uint8_t)*p) * 16777619u;
    pthread_mutex_lock(&lock);
    for (i = 0; i < count; ++i)
        if (said[i].name_hash == hash && said[i].why == why)
            fresh = 0;
    if (fresh && count < sizeof(said) / sizeof(said[0])) {
        said[count].name_hash = hash;
        said[count].why = why;
        ++count;
    } else {
        fresh = 0;
    }
    pthread_mutex_unlock(&lock);
    if (fresh)
        fprintf(stderr, "film: %s: %s\n", name, why);
}

/* Explains the loading screen and dark picture at startup if the first call reports a missing film
   or unavailable decoders. */
static void film_report_start(int missing)
{
    static int said;
    if (!__atomic_exchange_n(&said, 1, __ATOMIC_RELAXED) && missing)
        fprintf(stderr,
                "film: with no film to show, each start has the game's loading screen for some seconds, and then "
                "a dark picture before the title: that is as it should be\n");
}

/* Writes the picture number at close, the time open and the buttons from film_buttons_down.
   The caller leaves out a film that went past its last picture or ended with a fault in its file.
   The number of these lines is limited because the menu plays its film repeatedly. */
static void film_report_early_close(const char *name, unsigned number, unsigned pictures, double seconds)
{
    static unsigned said;
    char down[200] = "";
    if (__atomic_fetch_add(&said, 1, __ATOMIC_RELAXED) >= 20)
        return;
    film_buttons_down(down, sizeof(down));
    fprintf(stderr, "film: %s: the game closed it at picture %u of %u, %.1f s after it opened it; buttons down: %s\n",
            name, number, pictures, seconds, down);
}

#endif
