#!/bin/sh
# port/runtime/linux/make-report.sh: double-click this file or run
# "sh make-report.sh" to create report.txt for someone helping the player.
# check-pc.sh collects the report and filters out personal details.
exec sh "$(dirname "$(readlink -f "$0")")/check-pc.sh" --report "$@"
