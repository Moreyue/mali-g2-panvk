# Profile for the driver build

`driver.profdata` tells the compiler which parts of the driver run often (clang, `-fprofile-use`). `build.sh` uses it
when it is there; `PGO=off` ignores it. Functions changed since the profile was made are compiled without it, so it only
has to be made again when the recording path has changed a lot.

To make a new one:

1. `PGO=generate BUILD_DIR=build-pgo ./build.sh <ndk>` (from Windows:
   `BUILD_ENV="PGO=generate BUILD_DIR=build-pgo" sh tools/wsl-build.sh <label> --pkg`). This driver is slow.
2. Run a game with it. In the phase of interest `setprop debug.mesa.panvk.g2.pgo reset`, later
   `setprop debug.mesa.panvk.g2.pgo write:<file the app may write>`. `tools/device/chains/chain385.sh` does this.
3. `llvm-profdata merge -sparse -o driver.profdata <file>...` with the NDK's `llvm-profdata`.

The file holds names of driver functions and how often their branches ran, nothing of the application.
