"""Reuse previous build results and run the remaining compilations in parallel."""

import collections
import concurrent.futures
import threading


class Compiles:
    """Share a limit of jobs concurrent compilations across the game and port thread pools.
    A queue grants slots in arrival order. If an exception leaves the context, queued builds are cancelled
    when they get a slot."""

    def __init__(self, jobs):
        self.room, self.stopped = max(1, jobs), False
        self.line, self.changed = collections.deque(), threading.Condition()

    def __enter__(self):
        return self

    def __exit__(self, kind, value, trace):
        self.stopped = kind is not None

    def run(self, build, item):
        ticket = object()
        with self.changed:
            self.line.append(ticket)
            while not self.room or self.line[0] is not ticket:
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
    """Yield results in input order. Call keep(item) on the calling thread and submit build(item) to the pool
    only when keep returns None. The small reads in keep are faster on one thread.
    If supplied, size(item) estimates build time. Submit the longest jobs first.
    compiles optionally shares a concurrency limit with other pools."""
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
