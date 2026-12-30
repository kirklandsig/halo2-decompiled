# Start here

You can send a correction, fix a fault in the [native port](../port/README.md)
or make the game's source easier to read. You can do all three without the
original compiler. If you'd like to play a build and report what happened,
see [Play it](../README.md#play-it).

Do you want something else?

- To follow a moment of play in the code, [pick a question](../src/README.md#you-want-to-know-how-)
  or [look up a word](README.md#where-do-i-find-).
- To change how the game plays, [make a mod in a fork](MODDING.md).
- To write a tool for maps or to copy code, see [using the source in your own project](USING_THE_SOURCE.md).
- To bring the port to another system, see [what it needs](../port/README.md#another-system).

## 1. Set up (once)

Read the [contribution rules](../CONTRIBUTING.md#contribution-provenance),
[LEGAL.md](../LEGAL.md) and [PROVENANCE.md](../PROVENANCE.md).
Check [what you need](../CONTRIBUTING.md#what-you-need).
[Make a branch in your fork](../CONTRIBUTING.md#say-what-you-are-working-on)
and follow [Working](../CONTRIBUTING.md#working) to set up Python.
Run commands from the repository root.

| Your change | Where to start |
| --- | --- |
| A wrong comment | Read the code and its callers. Say what the code does. For a game function, keep the [comment above its marker](DECOMPILING.md#naming-and-readability). |
| A fault in the port | [Trace a tester's report to the code](../port/README.md#from-a-testers-report-to-the-code). Read [the port rules](../port/README.md#how-to-help) and the folder's README. [Build once](../port/README.md#first-steps-for-work) before editing. Keep the summary for comparison. |
| Game code without the original compiler | Read [how to find a function](READING_THE_SOURCE.md#where-to-start) and use the [local checks](../CONTRIBUTING.md#working). Tell the maintainers you need the original comparison. |
| Game code with the original compiler | Follow [Build and check](../README.md#build-and-check) and [save the first report](../CONTRIBUTING.md#checking-against-the-original) before editing. |

## 2. Choose something and say so

Check [open pull requests](https://github.com/kirklandsig/halo2-decompiled/pulls)
before starting. Look for a [reader's note](tracker/open_files.tsv) or use
[the map of the source](../src/README.md) to pick a file you know something
about. Check that the problem is still there. For work on the whole-game
build, see [what remains](RECOMPILING.md#what-is-needed-now).

As soon as you have a small change from step 3, push it and
[open a draft](../CONTRIBUTING.md#pull-requests).
Name the files and your plan so the project's automated agents leave them
alone. For example, a draft about the port's loop report might say

> In `port/link/loops.py`, fix how the report counts a loop that reads a
> flag on every pass. Correct the comment that describes that case too.

<a id="3-improve-a-function"></a>
## 3. Make and check the change

**For comments, pages or tools**, read the diff and run the
[Python tests](../CONTRIBUTING.md#working). The table there gives the command
for links and an example for a tool. Then go to [step 4](#4-finish-the-pull-request).

**For a port fix**, reproduce the fault. You can [test one step without game files](../port/docs/tests.md#testing-a-report-without-game-files).
Run [a test for the change](../port/README.md#which-port-test-to-run-first)
before and after the fix. For the example above,
[the link tests](../port/link/README.md#the-tests) include
`python3 port/link/loops_test.py`. It checks loops made for the test.
Look for `all checks passed`. The [pytest cases](../tests/test_port_link.py)
can pass even if this test fails. Finish the build, tests and object comparison
in [First steps for work](../port/README.md#first-steps-for-work).

**For a game function**, read the comments around it. They may explain
why a workaround is there. A [rename](DECOMPILING.md#naming-and-readability)
can be a good first change. Update the definition, declarations, calls and
[rename table](RENAMES.tsv). Leave the `@retail` marker in place.
Follow [Working](../CONTRIBUTING.md#working) for the checks after each edit.
You can also [test one function on made-up inputs](../tests/README.md#test-a-game-function-without-game-files).
Every match must survive, including those in other files.

### If you use a coding agent

Replace "none yet" with your task or let the agent suggest one.
Review the diff yourself before you push. A byte comparison cannot tell
you whether a name is accurate or a comment helps the reader.

```text
Help me make one small contribution to this matching decompilation.
My task is none yet.

Read docs/START_HERE.md, CONTRIBUTING.md, LEGAL.md and PROVENANCE.md.
Read the README for the folder involved. Follow the rules on sources.
Never look up game symbol names online. Use names the code supports.
If I have no task, check open pull requests or ask me which files are free.
In that case suggest three small changes and wait for me to choose one.

Stay within the agreed task. Point out any necessary edits elsewhere.
Follow CONTRIBUTING.md under Working for this kind of change.
Run the checks that need a baseline before editing. Make one change at
a time. For a port fault, reproduce it and check it again after the fix.

For game code, read docs/DECOMPILING.md, especially Naming and readability,
What not to do and, if applicable, The physics library. Keep the flags and
@retail markers. Never change arguments or use globals to force a match.
Check the functions you changed, their callers and the functions they call.
If the original comparison is available, use it and undo edits that lose
a match. Otherwise run the local checks and say what still needs checking.

Show me the diff, the checks and their results. Draft the pull request
text, including any outside sources, other files touched and missing checks.
Leave commits, pushes and the pull request to me.
```

## 4. Finish the pull request

Follow [Pull requests](../CONTRIBUTING.md#pull-requests). Update the
[description](../.github/pull_request_template.md) and complete the provenance
checklist. For the loop example, give the result before and after
the fix. For a source change, say whether anyone has checked the original
bytes yet. Mark the draft ready for review when your work is done.

The maintainers check the change against current `main` before merging.
Contributors get credit in the [community list](../README.md#the-community).
