# ByteMatch progress report

[ByteMatch](https://bytematch.dev) charts a decompilation from an
[objdiff](https://github.com/encounter/objdiff) progress report. This
project's page is <https://bytematch.dev/kirklandsig/halo2-decompiled>.
ByteMatch replaced decomp.dev, the earlier site. The workflow, this file, the
exporter and its tests keep their decomp.dev names, so the CI job and its
artifact are unchanged.

The decomp.dev maintainer's note on [issue #1](https://github.com/kirklandsig/halo2-decompiled/issues/1#issuecomment-5960390856)
welcomes a listing and explains that we need to export the checker's results
ourselves. MSVC links `build/halo2.exe` with link-time code generation.
The checker compares that image with the retail Xbox executable (XBE).
`objdiff-cli report generate` cannot make a report from that comparison.

The format is
[`objdiff-core/protos/report.proto`](https://github.com/encounter/objdiff/blob/main/objdiff-core/protos/report.proto)
(report version 2; see the
[decomp.wiki guide](https://decomp.wiki/tools/decomp-dev)). ByteMatch reads a
JSON report uploaded as a GitHub Actions artifact named `<version>_report`
(for example `retail_report`). Byte counts (`total_code`, `matched_code`, …)
are JSON strings; function counts are JSON numbers; percents are JSON numbers.
Projects that cannot run objdiff synthesise the same `measures` object. Fire
Emblem 8 (JP) does that in
[`scripts/gen-report.py`](https://github.com/laqieer/fireemblem8j/blob/main/scripts/gen-report.py).

## What this repo exports

A full `tools/check.py` run needs the retail XBE at `orig/default.xbe` or
the path in `RETAIL_XBE`. It writes `build/report.json`, which maps retail
addresses to records containing `status`, `size`, `first_difference` and
other fields. The exporter can make an objdiff report from the committed
inventory alone. You need Python 3 and Capstone.

```
python tools/decomp_dev_export.py -o build/decomp.dev.json
```

This reads `config/functions.csv`. The default, `--scope game`, counts only
functions whose owner is `game`. `--scope in-scope` matches the checker's
`functions in scope` summary. It excludes `eh` and all `third:` owners
except `third:physics_library`. `--scope all` counts the whole CSV.

| CSV status | In the report |
| --- | --- |
| `matched` | Full size counts as matched code. Fuzzy match 100. |
| `near` | Counted in the total only. Fuzzy match 0. |
| `todo` | Counted in the total only. Fuzzy match 0. |

`near` means the checker can compare both functions in full, their lengths
agree and at most two instructions differ. A differing jump table entry
counts as one instruction. If the bytes otherwise match, one or two
differing address fields also give `near`.

The checker records no count of matched bytes for `near` or `todo`.
The exporter gives both a `fuzzy_match_percent` of 0, so the report's
fuzzy percentage equals its percentage of fully matched code.

Data is not compared. `total_data` and `matched_data` are `"0"`, and the data
percentages are 0. objdiff's own rule would show an empty total as 100%, which
ByteMatch would display as a data match, so any empty total is reported as 0%.

The exporter groups functions by source file or, where `source` is empty,
by 64 KB address range (for example `asm/0x1e0000`). Each group forms a
unit, named by the file's path with its folder. A unit is complete when every
function in it matches.

Functions are named `function_<va>`, where `<va>` is the retail address in
hexadecimal without leading zeros. The exporter ignores the CSV's `name`
and `object` columns.

Every unit belongs to `with-source` or `no-source`. Outside `--scope game`,
the exporter also splits units by the part of `owner` before the colon
(`game`, `xdk`, `third`, `eh` or `other`).

To use a saved checker report, run the following command. For each address
in both files, the exporter takes the report's status and any nonempty
source path. It keeps the CSV size and skips report addresses absent from
the CSV. It does not open the XBE.

```
python tools/decomp_dev_export.py -o build/decomp.dev.json \
    --check-report build/report.json
```

The exporter always prints a reminder on stderr to run `python tools/check.py`
before uploading, even with `--check-report`. It does not check how recent
the results are.

`build/` is gitignored. Do not commit the report.

## Uploading

ByteMatch only sees a report that the default branch publishes as an artifact.
`.github/workflows/decomp-dev.yml` does that: on every push to `main` it runs
`python tools/decomp_dev_export.py -o build/report.json` (the exporter does not
need the XBE or the XDK, and the job holds no secrets) and uploads the file as
the artifact `retail_report`. The ByteMatch version name is `retail` for
the disc build. The file inside the artifact is `report.json`. If ByteMatch
expects another filename, change both `-o` and `path` in the workflow.

The project is registered on ByteMatch. Without ByteMatch's GitHub app, the
site polls for new workflow runs every few minutes. A repo admin can force a
poll from the project's manage page. The workflow can also be started by hand
(`workflow_dispatch`).

The workflow publishes the statuses committed to the CSV. To publish fresh
results, CI needs the retail XBE and the XDK. Run `python tools/check.py`
first. Check that it writes a fresh report and prints the final
`address targets in` summary. A clean `main` exits 1 because library
function `0x2cb510` differs.

A full check updates the CSV, so the same export command works. It replaces
the checker's `build/report.json` with the objdiff report. Save a copy first
if you need both.
