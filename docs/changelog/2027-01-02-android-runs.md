## The Android app builds and runs (2027-01-02; not released)

Found by building the co-op sample with the real NDK (27.3) on GitHub's Linux machine and running it in Google's Android 14 emulator.

- **Compiling**: NDK 27 has no `std::from_chars` for floats (MkFx 0.20.3), the call stack functions exist only from Android 13 (MkKit 0.23.2), and `aligned_alloc` only from Android 9 (`AllocCount.cpp`).
- **Installing** (`cmake/AndroidApk.cmake`): with a platform such as `android-36-ext19` in the SDK, the APK got the wrong target version and Android refused it.
- **Files in the pack** (`Pack.cpp`): an app has no folder for `tmpfile()`, so everything read through a `FILE*`, scenes first, was "not found" and the game closed at the start.
- **"Isn't responding"**: a first start that builds the renderer for more than 5 seconds made Android offer to close the app. `Window::whileAnswering` runs that work on its own thread and keeps answering the system; game 0.2.129 uses it. Other platforms are unchanged.
- **Test builds** (`MEALKIT_PHONE_DEBUG_UI`) take command line options from a file, one a line: `adb push args.txt /sdcard/Android/data/<package>/files/`.
- **`tools/android_test.ps1`** also pushes the shared starter models and gives the tests a home folder they can write to.

In the emulator: the unit tests, scenarios and the recorded match of the co-op sample pass (the same result tick for tick as on a PC); a match with two bots on the same device, 3 seconds away (it plays on) and 15 seconds away (the others go on, the player comes back into the same slot). Two players must run the same kind of build: a phone still can't join a PC's game.
