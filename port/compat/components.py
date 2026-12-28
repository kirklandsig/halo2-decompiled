"""Find the parts of a graph in which every node can be reached from every other: Tarjan's strongly connected components.

evaluation_order_test.py takes them for functions that call one another, and plain_waits.py for the loops of a function."""


def components(nodes, following):
    """Yield the components of a graph as lists, each one after all that it leads to.

    following(node) gives the nodes that an edge leads to from a node, all of them among nodes and none of them None. A node
    that is in no loop is a component of its own. The search uses no recursion, since a chain of calls can be longer than
    Python's stack.

    order numbers the nodes as they are met. lowest begins as a node's own number and goes down in two ways: to the lowest of
    a node that was first met from this one, and to the number of a node met before that still waits for its component. A
    node whose lowest stays its own number is the first of a component, and those met after it that still wait are the
    rest."""
    order, lowest, grouped, waiting, visits = {}, {}, set(), [], []

    def enter(node):
        order[node] = lowest[node] = len(order)
        visits.append((node, iter(following(node)), len(waiting)))
        waiting.append(node)

    for first in nodes:
        if first not in order:
            enter(first)
        while visits:
            node, others, place = visits[-1]        # (place: where the node stands in waiting)
            other = next(others, None)
            if other is None:
                visits.pop()
                if visits:
                    previous = visits[-1][0]
                    lowest[previous] = min(lowest[previous], lowest[node])
                if lowest[node] == order[node]:
                    component = waiting[place:]
                    del waiting[place:]
                    grouped.update(component)
                    yield component
            elif other not in order:
                enter(other)
            elif other not in grouped:
                lowest[node] = min(lowest[node], order[other])
