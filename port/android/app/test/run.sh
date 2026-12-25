#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
"$JAVA_HOME/bin/javac" -encoding UTF-8 -d "$out" java/Bridge.java java/GameFiles.java java/Copy.java \
    java/Slots.java java/Pad.java java/Touch.java java/Report.java java/LastRun.java test/Test.java test/TouchTest.java
clang -shared -fPIC -DPORT_ANDROID_TEST -Wall -Wextra -Werror -I../../compat/not_x86 \
    -I"$JAVA_HOME/include" -I"$JAVA_HOME/include/linux" bridge.c test/game.c -o "$out/libbridge.so"
"$JAVA_HOME/bin/java" -ea -Xcheck:jni -Djava.awt.headless=true -Djava.library.path="$out" \
    -Djava.io.tmpdir="$out" -cp "$out" io.github.kirklandsig.halo2port.Test
clang -Wall -Werror -rdynamic test/drawing.c -ldl -o "$out/drawing"
"$out/drawing"
