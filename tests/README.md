# Running the Python tests

With Git, Python 3.12 and [pytest and Capstone](../requirements-dev.txt), run
`python3 -m pytest -q tests` from the repository root. Add `-rs` for skip reasons.
See [Working](../CONTRIBUTING.md#working) for setup and GitHub's checks. The [port tests](../port/docs/tests.md) run separately.

## What runs without the game

Most tests use the checkout and made-up inputs. Some lock and process tests need Unix.
[Build and check](../README.md#build-and-check) covers the optional files.

| Without | Pytest skips |
| --- | --- |
| Retail Xbox executable (`RETAIL_XBE`) | Checks of the original header, function boundaries, switch tables, references to data at section ends and script definitions |
| Xbox SDK 5849 (`XDK_DIR`) | Linking a sample to check relocations and checking the syntax of the permuter's source changes |
| Either of the above | Identifying SDK functions in the game and trying a real permuter search |
| Python's `unicorn` package | Tests of the x86 emulator helpers and comparisons of physics routines |

By default the comparisons use the original and a full check's executable, linker map and sometimes its report.
They compare results, memory and calls on equivalent inputs. On Windows use `-p no:faulthandler` with Unicorn.

## Where to add a test

- **[Tools](../tools/README.md#testing-a-tool)** usually have a test file named after the module. Try `python3 -m pytest -q tests/test_disasm.py`.
  `test_check*.py` covers bytes, targets and reports. `test_permute_*.py` covers changes, scoring, search and options.
- **Port scripts** have `test_port_*.py`, `test_graphics_*.py`, `test_online_*.py`,
  `test_app_icon.py`, `test_small_tests.py` and `test_window_wine.py`. For folders, links and spelling see
  `test_source_tree.py`, `test_links.py` and `test_spelling.py`.
- **Physics** includes `test_contact_*.py`, `test_constraint_*.py`, `test_solver_*.py` and agent,
  island and motion tests. `test_comparison_names.py` checks names even when comparisons skip.

Add a `test_` function beside similar cases. Assert the result on a small input. Use `tmp_path` for files,
[image_samples.py](image_samples.py) for code and maps, [source_samples.py](source_samples.py) for marked C++
and [permute_samples.py](permute_samples.py) for searches. [conftest.py](conftest.py) makes tools importable
and supplies `check_probe_status` for probes that refuse edited files. For real inputs use
`@pytest.mark.retail` with `retail_xbe` or `@pytest.mark.sdk` with `xdk_dir`.
The first fixture skips without the XBE, the second without `CL.Exe`.

For physics, see [joint tests](test_constraint_families.py) for heap and call helpers and
[WorldCall](test_overlap_updates.py) for callbacks and stack alignment. Use `pytest.importorskip('unicorn')`
before importing the emulator. Import `solver_images`, `symbol` and `run_call` from [test_solver_rows.py](test_solver_rows.py)
to load both programs, find the rebuilt function and check the calling convention.
Start both calls in the same state, using each program's own vtables.

## Test a game function without game files

Pick a function you can call alone. Check for tests with `git grep string_length_limited -- tests port ':!*.md'`.
Save this as `port/compat/console_results/string_limit.cpp`. [check.h](../port/compat/console_results/check.h) supplies `main`.

```cpp
// A fixed buffer need not end in zero.
#include "../../../src/base/string_length_limited.cpp"
#include "check.h"
static void port_test(void)
{
	port_check(string_length_limited("abc", 2) == 2, "stop at the limit");
	port_check(string_length_limited("a", 2) == 1, "stop at zero");
}
```

On a Linux system that runs 32-bit x86 programs, use [Clang and 32-bit libraries](../port/docs/building.md#the-tools)
to run `python3 port/compat/console_results_test.py string_limit`.
Expect `2 of 2 runs pass` at `-O0` and `-O2`. Change `== 2` to `== 3`, check for `FAIL`, then undo it.
The [runner](../port/compat/console_results_test.py) takes the name without `.cpp`. It checks these inputs and never runs the original.
