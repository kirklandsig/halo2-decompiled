# Building the app

How to make `halo2.apk` on Linux, put it on a phone and give it its music and films. There are three steps: a PC link,
the library `libgame.so`, and the package. You need Android's SDK with platform 35, build-tools 35.0.1 and NDK r27d,
JDK 21, and what [the ARM build](../../compat/not_x86/README.md#what-it-needs) needs, with LLVM 18.

## The library

Work from the repository's root. Set the paths to your SDK and JDK; the steps below use them.

    export ANDROID_HOME=/path/to/sdk
    export JAVA_HOME=/path/to/jdk-21
    export NDK="$ANDROID_HOME/ndk/27.3.13750724"

The first command links the PC's program, which gives the second the order and the names of the objects. Leave it out
when that link is newer than your last change. The second makes `build/port/arm64-android/libgame.so`.

    python3 port/link.py --game-opt 2 --port-opt 3 --reuse
    python3 port/compat/not_x86/link_arm.py --arm64 --app --android "$NDK"

- `--pc TAG` takes a PC link that was made with `--tag TAG`.
- `--keep-game` keeps the game's objects of the last call, for a change in the port's own C files alone. If a file
  that they were made of has changed, the link refuses them: leave the option out then.
- The game's files are compiled by the PC's clang and the port's C files by the NDK, which links both against Android's
  C library, Bionic. Android keeps the register x18 for itself, so these objects have a folder of their own.
- The link ends with an error when the library asks for something that Android 11 (API 30) lacks. It needs no shared C++
  runtime.
- Keep `image.elf`, beside `libgame.so`, for debugging. The game inside the library may lie at another place at each
  start: subtract the `slide` that the log names from an address before you look it up in `image.elf`.

## Build and install the app

The package goes into a folder outside the repository. The last command needs the SDK's platform tools and a phone on a
cable with USB debugging on.

    out="$HOME/halo2-android"
    python3 port/android/build_app.py "$out"
    "$ANDROID_HOME/platform-tools/adb" install -r "$out/halo2.apk"

The last line of `build_app.py` is the path of `halo2.apk`, and `adb` prints `Success`. You can also copy the APK to
the phone and open it there.

**The key.** Android takes an update only when it is signed with the same key. The script makes a test key,
`test.p12`, in the build folder: keep it, and later tries install over this one. Its password is public, so sign what
you hand on with a keystore of your own, `--key FILE`. The signer asks for its password, or reads it from the file you
name with `--password FILE`.

The script also accepts `--sdk DIR --jdk DIR --ndk DIR` and `--library FILE`
(default `build/port/arm64-android/libgame.so`). It builds the JNI bridge
against that library, checks the native libraries and their imports, packages
only `arm64-v8a`, aligns for 16 KB pages, signs, verifies and reads the
manifest back. The app runs from Android 11 on (API 30; its target is 35). Its version name changes with the game's
library, the app's sources and the decoder files.

## Music and films

Without `--decoder` the app has sound effects alone. For music and films get FFmpeg's release archive from
[ffmpeg.org](https://ffmpeg.org/) (8.1.4 was tried) and check its signature. `NDK` has to be set as above. The third
word is a work folder, new or empty; the last one gets the two libraries, their licence and a note on how they were
built.

    sh port/library/film_decoder_build.sh android ffmpeg-8.1.4.tar.xz build/ffmpeg build/decoder
    python3 port/android/build_app.py "$out" --decoder build/decoder

**Licences** on the first page shows the port's licence and source address.
With the decoder it also shows the build note and the LGPL 2.1 text.
To replace FFmpeg, rebuild the [public port](https://github.com/kirklandsig/halo2-decompiled)
with `--decoder FOLDER` pointing to your own compatible arm64-v8a build.
Supply `libavcodec.so`, `libavutil.so`, `film-decoder.txt` and
`film-decoder-licence.txt` under those names. Sign and install as above.
Keep the same signing key to update in place.
