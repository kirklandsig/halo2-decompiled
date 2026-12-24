#!/bin/sh
# port/runtime/linux/make-report.sh: makes report.txt, the one file a player
# sends who asks for help: a double click on it, or "sh make-report.sh". What
# it holds, and what is left out of it, is in check-pc.sh, which does the work.
exec sh "$(dirname "$(readlink -f "$0")")/check-pc.sh" --report "$@"
