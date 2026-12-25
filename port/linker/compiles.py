"""The compiles of one link: several at once, the longest first, and none for what an earlier link left."""

import collections
import concurrent.futures
import threading


class Compiles:
    """The compiles of one link, at most JOBS at once whichever pool asks for them: the port's files are compiled beside the
    game's. First come, first served, which a plain semaphore is not. As a context: once it is left by an exception (Ctrl+C)
    none starts any more."""

    def __init__(self, jobs):
        self.room, self.stopped = max(1, jobs), False
        self.line, self.changed = collections.deque(), threading.Condition()

    def __enter__(self):
        return self

    def __exit__(self, kind, value, trace):
        self.stopped = kind is not None

    def run(self, build, item):
        me = object()
        with self.changed:
            self.line.append(me)
            while not self.room or self.line[0] is not me:
                self.changed.wait()
            self.line.popleft()
            self.room -= 1
            self.changed.notify_all()
        try:
            if self.stopped:
                raise concurrent.futures.CancelledError("the link was stopped")
            return build(item)
        finally:
            with self.changed:
                self.room += 1
                self.changed.notify_all()


def kept_or_built(items, keep, build, jobs, compiles=None, size=None):
    """The results of items, in their order: keep(item), what an earlier link left for it, or, where that is None,
    build(item). keep is asked on the calling thread alone, since a few reads each go many times faster there than in the
    pool; only what has to be built goes to the pool of jobs threads. compiles: the Compiles these share their room with.
    size: size(item) says how long an item may take, and the longest are begun first."""
    items = list(items)
    got = [keep(x) for x in items]
    left = [i for i, g in enumerate(got) if g is None]
    if size is not None:
        left.sort(key=lambda i: -size(items[i]))
    with concurrent.futures.ThreadPoolExecutor(max(1, jobs)) as ex:
        out = dict((i, ex.submit(build, items[i]) if compiles is None else
                    ex.submit(compiles.run, build, items[i])) for i in left)
        try:
            for i, g in enumerate(got):
                yield out.pop(i).result() if g is None else g
        finally:
            for f in out.values():
                f.cancel()
