# Building the app

How to make `halo2.apk` on x86-64 Linux, put it on a phone and include music and films.
You need the [PC build tools](../../docs/building.md#the-tools) with LLVM 18,
the tools for [the ARM build](../../compat/not_x86/README.md#what-it-needs), JDK 21 and the Android SDK
with platform 35, Build Tools 35.0.1 and NDK 27.3.13750724. To install over USB, add Platform Tools.
To keep the release installed, read [Beside the release](#beside-the-release) before packaging.

## The library

Work from the repository root. Set the paths to your SDK and JDK in the same shell.

    export ANDROID_HOME=/path/to/sdk
    export JAVA_HOME=/path/to/jdk-21
    export NDK="$ANDROID_HOME/ndk/27.3.13750724"

The first command builds `build/port/link/image-run.elf` for the PC. Skip it only for a current build with `--game-opt 2`.
The second takes the order and names of the objects from the PC build and makes `build/port/arm64-android/libgame.so`.

    python3 port/link.py --game-opt 2 --port-opt 3 --reuse
    python3 port/compat/not_x86/link_arm.py --arm64 --app --android "$NDK"

The following options are for `link_arm.py`:

- `--pc TAG` takes a PC link that was made with `--tag TAG`.
- `--keep-game` keeps the game's objects of the last call, for a change in the port's own C files alone. If a file
  that they were made of has changed, the link refuses them: leave the option out then.

The PC's clang compiles [the game side](../../compat/not_x86/docs/arm64.md#where-the-two-meet). The NDK compiles the host C
and links both against Bionic. Android reserves register x18, so its objects have a folder of their own.
The link ends with an error when the library asks for something that Android 11 (API 30) lacks.
The library needs no shared C++ runtime.

Keep `image.elf` beside `libgame.so` for debugging. For a crash inside the game image, subtract the `slide`
in the log's `port loader:` line from the instruction address. Use the result as `ADDRESS` in
`llvm-symbolizer --obj=build/port/arm64-android/image.elf ADDRESS`.

## Beside the release

Android identifies the app by its package name. Changing the APK file name or the signing key
does not give you a second app. In your fork, find `link_resources` in [build_app.py](../build_app.py).
Insert this line before `"--version-name"` in the `aapt2 link` call. Pick a unique name for your build.

        "--rename-manifest-package", "org.example.halo2trial",

Leave the source manifest, Java packages and JNI names alone. In [strings.xml](../app/res/values/strings.xml)
change `app_name` so you can tell the icons apart. Use the new package in `no_picker` and in both
[cable paths](playing.md#put-the-files-on-the-phone) under `Android/data/`.
Build as below. Before installing, check that the output shows your package, for example
`package: name='org.example.halo2trial'`. Each app keeps its own settings and saves.
Choose your game files again in the new app.

## Build and install the app

After changes to Java or resources alone, reuse the current `libgame.so` and start here.
Choose an output folder outside the repository. For [music and films](#music-and-films), set `out` as below,
then use the two commands in that section in place of the `build_app.py` line here.
For the last command, connect the phone by USB and turn on USB debugging.

    out="$HOME/halo2-android"
    python3 port/android/build_app.py "$out"
    "$ANDROID_HOME/platform-tools/adb" install -r "$out/halo2.apk"

The last line of `build_app.py` is the path of `halo2.apk`, and `adb` prints `Success`. You can also copy the APK to
the phone and open it there.

**The key.** Android takes an update only when it is signed with the same key. Keep `$out/test.p12`.
The script makes this test key on the first build and uses it again on later builds in the same folder.
Its password is public. For a package you give to others, use your own keystore with `--key FILE`.
The signer asks for its password or reads it from the file you name with `--password FILE`.

The script also accepts `--sdk DIR --jdk DIR --ndk DIR` and `--library FILE`
(default `build/port/arm64-android/libgame.so`). Keep `made-of.tsv` beside the library.
The script checks that list against the source tree and asks you to link again if the list is missing
or a source file has changed. It builds the JNI bridge
against that library, checks the native libraries and their imports, packages
only `arm64-v8a`, aligns for 16 KB pages, signs, verifies and reads the
manifest back. The app runs from Android 11 on (API 30; its target is 35). Its version name changes with the game's
library, the app's sources and the decoder files.

## Music and films

Without `--decoder` the app has no music and no films. For both get FFmpeg's release archive from
[ffmpeg.org](https://ffmpeg.org/) (8.1.4 was tried) and check its signature. Use the archive's name in place of
`ffmpeg-8.1.4.tar.xz` below if it differs. Set `NDK` and `out` as above. The script needs `tar`, `xz`, `make`, `sed`, `grep` and `sha256sum`.
The third
argument is a work folder, new or empty; the last one gets the two libraries, their license and a note on how they were
built.

    sh port/library/film_decoder_build.sh android ffmpeg-8.1.4.tar.xz build/ffmpeg build/decoder
    python3 port/android/build_app.py "$out" --decoder build/decoder

The first command reports that `libavcodec.so` and `libavutil.so` are in `build/decoder`.
The second prints the path of the signed APK. [Install it with `adb`](#build-and-install-the-app).

**Licenses** on the first page shows the port's license and source address.
With the decoder it also shows the build note and the LGPL 2.1 text.
To replace FFmpeg, rebuild the [public port](https://github.com/kirklandsig/halo2-decompiled)
with `--decoder FOLDER` pointing to your own compatible arm64-v8a build.
Supply `libavcodec.so`, `libavutil.so`, `film-decoder.txt` and
`film-decoder-licence.txt` under those names. Sign and install as above.
Keep the same signing key to update in place.
