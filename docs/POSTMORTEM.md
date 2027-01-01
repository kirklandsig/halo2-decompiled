# Post-mortem: how the last functions were matched

On 2026-12-23 the last of the game's 11,326 functions matched the retail
executable byte for byte (#2330). The physics library's 1,436 had been complete
since 2026-12-02. After two weeks of near standstill, the last 82 game functions
fell in two days.

What changed was the method: reading the retail code instead of patching old
attempts, and calculating what the compiler would do instead of trying
variants.

This page is by @andrewnakas, drafted by Claude Code (Claude Opus 5.6) from
the git history and the logs of the work. "We" means andrewnakas and the agents
that did the work with them. [Where the numbers come from](#where-the-numbers-come-from)
says how each figure was made and how far it can be trusted. The techniques
themselves are in [MATCHING_WITH_LANES.md](MATCHING_WITH_LANES.md) and
[C2_ORDER_RULES.md](C2_ORDER_RULES.md).

## Timeline

| Date (2026) | What happened |
| --- | --- |
| 1 October | First commit. Eight functions match that evening, 2,182 a day later |
| 9 October | First commit of OpenHalo 2, our static recompilation |
| 18 October | Our first pull requests here |
| 14 to 18 November | 89 of the last 91 functions of the physics library match |
| 2 December | The physics library is complete |
| 12 December | The native port reaches the title screen |
| 21 December | 82 game functions are open. The last push starts |
| 23 December | The last function matches. First Windows test build of the port |

## Where we came from: OpenHalo 2

We came to this project with a game that already ran.
[OpenHalo 2](https://github.com/andrewnakas/openhalo2) translates the original
program, instruction by instruction, into C that runs on a PC. The player's own
disc supplies the game; the download contains none of it. A translation like
that runs, but nobody can read it. Readable source is what mods and real ports
need, so OpenHalo 2 became a helper for this project.

What it brought along was a witness. Its test harness, fecheck, gives a retail
function and its decompiled version the same captured memory and compares what
they do. Our first two pull requests with it (#566, #571) corrected 31 functions
whose source did not behave like retail. Those fixes brought the behavior closer but gave no new byte matches.
We turned to matching in mid-November, with the physics library.

## The curve

What was left in December was little in number and large in size. On the evening
of 21 December 82 game functions were open: 0.7% of the functions, but 6.7% of
the code.

![Line chart. On 21 December 99.3% of the functions matched, but only 93.5% of the code.](postmortem/curve.svg)

## Kirk and the contributors

Kirk (@kirklandsig) or their automated agents committed on every one of the 84
days: 38,850 commits, 1,173 of them on 30 October alone. Their side checked and
merged all 2,027 pull requests. 950 of those came from other people, and half of
them were in within 1 hour 19 minutes. They also showed that a game built with
link-time code generation can be matched at all, and kept every match checked on
every build.

Eighteen other people had pull requests merged. Counts are from 2026-12-23, and
the [README](../README.md#the-community) says more about each.

| Contributor | First pull request | Merged | Known for |
| --- | --- | ---: | --- |
| @Banshee64 | 2 October | 36 | The first contributor; code in more than 600 matched functions |
| @coldspear | 4 October | 243 | About 120 matches, much of the tooling, the whole-game build |
| @BirchWoodGod | 4 October | 46 | More than 80 matches, network analysis |
| @BrassMonkey71 | 6 October | 16 | Unit, biped and AI code |
| @mrv777 | 11 October | 1 | Analysis of the objective game modes |
| @mjshfrvstj-sys | 14 October | 2 | Automatic tests for every pull request |
| @RWayne93 | 17 October | 3 | Online messages, the creature death timer |
| @andrewnakas | 18 October | 380 | The physics library, the last hard functions, compiler rules, tools |
| @Roasted-Codes | 20 October | 31 | The first contributor matches in the physics library, more than 200 functions there |
| @ccgman123 | 21 October | 36 | Matches, careful near-miss notes, faster searches |
| @marioag0412 | 21 October | 33 | Matches across the game, render states |
| @alosec | 25 October | 16 | Behavior fixes, a macOS port that finished all thirteen campaign levels |
| @averycpawelek | 27 October | 16 | About 150 matches in the physics library, unit code |
| @NiceLikeTryce | 1 December | 51 | The 911-entry script table, which made 894 functions reachable |
| @kierzo89 | 2 December | 2 | Tests that compare behavior with retail |
| @ultragi-st | 2 December | 16 | Eleven matches and big score cuts |
| DigitalEpidemic | 8 December | 7 | Matches, macOS support, faster checks |
| Scarlet-Noble | 8 December | 15 | Class tables and globals of the whole-game build |

We matched few of the game's functions, but most of the last ones:

| Stage | Open at its start | Ours | Others |
| --- | ---: | ---: | ---: |
| The physics library, from 14 November | 91 | 90 | 1 |
| Game, from 21 December | 82 | 69 | 13 |

Of the 13 others, the maintainer's lanes matched 11 on their own. They finished
`0x17e670` and `0x206090` from our versions of the code.

## Why the last ones were hard

They were big, and most were far from a match. The median size of the last 82
was 1,964 bytes, against 113 for the whole game. The median score was 304.

| Size in bytes | Functions | Open on 21 December | Share |
| --- | ---: | ---: | ---: |
| Under 64 | 3,061 | 0 | 0% |
| 64 to 255 | 5,439 | 4 | 0.07% |
| 256 to 1,023 | 2,351 | 12 | 0.5% |
| 1,024 to 2,047 | 369 | 27 | 7.3% |
| 2,048 to 4,095 | 91 | 28 | 31% |
| 4,096 and more | 15 | 11 | 73% |

The four remaining kinds of difference could all leave the behavior unchanged:
two values in each other's registers, operands or loads in another order, a
local in another stack slot, and a call expanded that retail kept, or the
reverse.

## The physics library, the first endgame

The physics library fell fast because one experiment cost 0.3 seconds. It was
compiled without link-time code generation, so one object file already shows the
final code. For the game each try needs a link of 12 to 20 seconds.

![Column chart. 89 functions of the physics library fell in five days, the last two took two more weeks.](postmortem/physics_library.svg)

Three things made those days possible: a workbench that scored and stored every
variant, idioms copied from matched functions that contain the same instruction,
and eight agents in parallel with one place that checked their results. How that
worked is in [MATCHING_WITH_LANES.md](MATCHING_WITH_LANES.md).

## The plateau

From 6 to 20 December the game stood almost still. We had answered the harder
functions with more search, and search was the wrong answer.

![Column chart. 22 December matched 110 KB of code, the most in a day since 5 October. From 6 to 20 December it was 8 KB a day.](postmortem/code-per-day.svg)

These tools were built to find matches by themselves:

| Tool | What it tried | Matches |
| --- | --- | ---: |
| Small random edits, many functions per build | 2,231 edits | 1 |
| The same with edits learned from hand-made matches | 4,154 edits on 312 functions | 2 |
| Moving functions to other files and build settings | 25 patches | 0 |
| Searching open functions for patterns of matched ones | 184 functions | 0 |

Reading worked much better, even then: agents that studied about 120 functions
by hand in November matched 23 of them. We also started from the wrong text. For
29 of the last 82 functions the notes described a version with a score of 30 or
less, and we kept patching the one on main.

## The last push

![Step chart. 82 open functions to none in 47 hours, with 19 and 10 functions in the two largest landings.](postmortem/last-82.svg)

The big steps are landings, not discoveries. Finished matches were waiting, and
three decisions by the maintainer released them:

- **A, 22 December 06:53.** A local that is used once is fine when the function
  then matches, also when it only shifts the compiler's numbering. So were four
  changes of build settings.
- **B, 22 December 12:17.** The limit of two claims no longer applied to
  finished matches.
- **C, 23 December 04:33.** The remaining functions but one were ours, and the
  48-hour waits for other authors ended.

## What changed in the method

We split the problem in two. First the function has to say the right thing. Only
then does the compiler's internal numbering matter, and that can be calculated.

```mermaid
flowchart TD
    read["Read retail,<br>instruction by instruction"] --> write["Write the function anew,<br>without the old version"]
    write --> content{"Right when all operand<br>orders are forced?"}
    content -- "no: a fact about the source is missing" --> read
    content -- "yes: only the numbering is left" --> measure["Measure every small edit<br>once, by itself"]
    measure --> model["Let the model pick sets of edits,<br>compile the best 60"]
    model --> match{"Byte for byte?"}
    match -- "no" --> measure
    match -- "yes" --> build["Build the whole game"] --> pr["Pull request"]
```

**Reading instead of patching.** An agent wrote the whole function from retail's
instructions before it opened the old version or the notes. `0x1fe620` went from
373 to 0 in about 40 minutes like that, and `0x74aa0` from 633 to 0 in 70.

**Forcing the orders.** Our tracing tools can make the compiler take every
operand in retail's order. If the code is then right, the content is proven and
only numbering is left. If not, a fact about the source is missing, and no search
will find it. This is a diagnosis only; nothing forced ever went into a pull
request.

**Predicting instead of searching.** The compiler numbers every local, parameter
and temporary value, in blocks of 32, and those numbers decide which operand
comes first. We measured what each small edit does to the counts and let a
program find sets of edits that fit. Only those were compiled.

![Bar chart. Sets picked by the model matched 7 to 33 times in a hundred, searched ones almost never.](postmortem/hit-rates.svg)

**One shared method file.** Every agent wrote its new rule into the same file,
with the evidence and the limits, so the next one started with it.

## The last function: 0x206090

![Two falling lines. The code was right by 11:29, the numbering by 18:04.](postmortem/last-function.svg)

1. **Content, 07:37 to 11:29.** Each fix was a fact about the source: the powered
   wheel uses the shared scale and add helpers, a test for sliding is made twice,
   a record lives in a block of its own.
2. **Numbering, first route, to 16:01.** 39 operand orders were still wrong,
   because about 320 temporary values were missing. Guessed record types supplied
   them and led to 4 wrong instructions. Then the model showed that this route
   could not reach 0, so we dropped our best version.
3. **A better idea, 16:20.** The maintainer's lanes had found the missing values
   in named locals inside the small vector helpers. We rebuilt on that.
4. **A check on the whole game.** Those helper texts cannot be the original's: in
   the shared headers they would lose 57, 49 and 100 matched functions. So the
   function has copies of its own.
5. **Proof that a piece was missing, 17:52.** The model went through all 8.9
   million sets of up to four edits. None was good enough.
6. **The match, 18:04.** Letting every call have its own helper text gave 138 new
   edits and 14,984 predicted solutions. We compiled 60, and 11 matched.

The maintainer's lanes finished it from the same body in the same half hour, and
theirs is on main. In both, the choice of helper copy was found by a search, so
the names in those copies say nothing about how the original was written.

## The rules that decided it

Each was measured on traced builds, turned a difference into a statement about
the source, and closed a function.

| What the compiler does | What that says about the source | Closed |
| --- | --- | --- |
| Hands out numbers in blocks of 32, from separate pools for locals and temporaries | Which operand comes first depends on how many values come before it | `0xd37f0`, `0xf8eb0` |
| Gives a lookup new numbers each time it is written, but computes it once | The original wrote the lookup again instead of keeping a pointer | `0xcd7b0` |
| Does not remember which registers an `inline` function leaves alone | A reload of a register the callee leaves alone suggests `inline` | `0x22c0d0` |
| Loads a field, tests it, copies it and never uses the copy | There was no local: the field is read again | `0xbd090` |
| Takes the scratch registers in turn, but not for a value used twice | How often the source uses a value | `0xd7b80` |
| Treats a constant in a named word as memory, and a literal not | The original used a shared constant | `0x2c0d60` |
| Reorders at most 81 steps at a time, invisible rounding steps included | One more pair of parentheses moves the cut | `0xf2360` |
| Considers a stack parameter for a register only just before its first use | The function uses the standard calling convention | `0x1e1a00` |
| Keeps strings and number constants in a block of their own | One constant more or less changes the order of later loads | `0x184440` |

## The models

Our agents ran mainly on Claude Opus 5.5 until the afternoon of 21 December, with
a fifth of the output from Claude Fable 5.2. From that evening everything ran on
Claude Opus 5.6. A hard function is one with a start score above 160 here.

![Column chart. Above a score of 320 Opus 5.6 matched 33 functions, the models before it 5.](postmortem/models.svg)

| | 26 November to 21 December | Last push, Opus 5.6 |
| --- | ---: | ---: |
| Days | 25 | 2 |
| Agents started | 368 | 176 |
| Output tokens | 36.4 million | 29.9 million |
| Our matches | 66 | 69 |
| Hard ones among them | 17 | 51 |
| Hard matches per million output tokens | 0.47 | 1.71 |

57 of the 69 had been worked on by our earlier agents without a match.

**This is not a clean test of the model.** On the same evening the method
changed, more agents ran at once, and the decisions above cleared the way to
main. Opus 5.6 also had a month of notes to start from. We never ran the earlier
models with the new method, so the difference describes the whole change, not the
model alone.

## Is it the biggest decompilation?

By commits, yes, among the 39 projects we compared: 41,010 on 2026-12-23, against
8,140 for the next one, Pokémon Emerald. Half of ours are merges and 95% carry
Kirk's name, mostly from automated agents. Without merges it is 20,089.

By code size, no. The fully matched Twilight Princess has 11.5 MB of code, Super
Mario Galaxy 5.4, Pikmin 2 4.7, Metroid Prime 4.0 and Melee 3.9. Halo 2 with
the physics library has 3.1 MB. There may be a larger project that we did not
find.

What stands out is the pace, 84 days from the first commit to the last function,
and that the game was built with link-time code generation.

## What went wrong

| What happened | What it cost | What we changed |
| --- | --- | --- |
| We judged functions by the version on main and overlooked closer ones in the notes | Weeks of patching | Every best version goes into one shared place, and work starts there |
| Parallel builds used up all memory, twice | Every running session died | A gate that lets two heavy jobs run at a time |
| We believed that retail's asserts explained the missing numbers | Part of a night. The real checks lost 438 matched functions, meaningless ones 422 | Every theory gets a control that has to fail |
| We scored generated text, not the file we would deliver | `0x184440` was at 0 in the test and at 566 in the full build | The final files themselves are scored |
| A waiting build slipped its changes into a reference build | Comparisons against it were worthless | One lock, from the clean checkout to the end of the build |
| The model had faults | An hour of search on the last function, and a batch of builds | The model is checked against fresh builds before a search |
| We posted things on #9 that turned out wrong, such as how many values were missing | Others could have built on them | Corrected in the same thread, with the measurement |
| We asked about private helper copies only once the match needed them | It could have stopped the last pull request | Ask about doubtful forms before building on them |
| `0x206090` was finished twice within minutes | The last hours were done twice | Agree who finishes. The exchange itself helped both sides |

## Lessons

1. **Prove the content before you touch the numbering.** Force every order. If it
   is still wrong, no search can fix it.
2. **Read retail before you open the old attempt.** A near miss pulls you back to
   its mistakes.
3. **Measure edits one at a time, then calculate.** For the last function about
   350 measurements were enough to pick the 60 versions worth compiling.
4. **Let the model end a route.** We dropped a version with 4 wrong instructions
   for one with 29, and that led to the match.
5. **Clear the way to main early.** Ask for rulings while you search.
6. **Build the whole game for every match.** All 61 of our pull requests in the
   last push were merged.
7. **Share methods, not only results.**
8. **Work with the other side.** The last function needed our body and the
   maintainer's idea.

## Where the numbers come from

- **Matches over time:** the status of every function in all 1,264 versions of
  `config/functions.csv` on main, up to batch r1645. Days are US Mountain time.
- **Credit:** [PROGRESS.md](PROGRESS.md) and the pull requests. The last 82
  functions were checked one by one. For earlier periods the split is
  approximate, because some landings name several people.
- **Start scores:** our own full build of 21 December with stand-in SDK headers.
  The maintainer's figures differ slightly, for example 1,249 instead of 1,291
  for `0x206090`. The start score is unknown for five of our 66 earlier matches.
  If all five were hard, 0.47 becomes 0.60.
- **Models, tokens and agents:** our local transcripts, which begin on 26
  November. The push on the physics library in mid-November is not in them. A
  function counts as worked on before when an earlier agent named its address in
  at least 15 commands.
- **Hit rates:** only batches whose size was recorded. Several others for
  `0x206090`, from weaker starting points, gave no match and are not counted.
- **The path of `0x206090`:** the agents' logs of that day. The two lines were
  counted in different ways, so compare within a line, not across.
- **Other projects:** commit counts from GitHub and code sizes from
  [decomp.dev](https://decomp.dev), read on 2026-12-23. Those five games run on
  PowerPC, where the same program takes more bytes than on x86, so compare sizes
  only roughly.
