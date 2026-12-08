# Native x86_64 Linux spike (branch linux-spike, not for upstream as is)

Status at the first commit: two OS seam files written and syntax-checked; no CMake configure attempted yet.
The plan was cut short so the remaining work could be split across parallel agents.

## Toolchain on hammond (all under toolchains/, ignored by git)

- clang/clang++ 23.1.5, cmake 4.5.1, lld, llvm-objcopy, llvm-nm, python3: system.
- ninja: not installed system-wide; `toolchains/venv/bin/ninja` (uv venv + `uv pip install ninja`). Put it on PATH.
- llvm-mingw 20261020 Linux release: `toolchains/llvm-mingw-20261020-ucrt-ubuntu-22.04-x86_64`
  (only its Win32/DirectX headers are read, by yr/tools/yr_sdk.py).
- SDL 3.4.2 source: `toolchains/SDL3-3.4.2` (tarball SHA-256 matches build.sh). System SDL3 3.4.22 also exists
  (/usr/lib/libSDL3.so) and is the easier first choice (find_package path).
- C++ runtime: libstdc++ only (no libc++ installed). Mac links libc++; Linux will use libstdc++.

## Findings from reading the build

- The Mac ("apple") path is the model for Linux: both are LP64, so the units compile with the Mac's flags
  (ra2/tools/ra2_probe.py `flags()`, long -> RA2_LONG rewrite in yr_sdk.py, -idirafter gen/mingw so glibc headers
  win) minus `-arch arm64`.
- ELF symbol names have no leading underscore, like Windows COFF. So the Windows "drop one underscore" machinery
  applies as is: tools/coff_asm_labels.py, yr/tools/yr_coff.py (units copies), cmake ra2_windows_coff_sources,
  and the link tools' PREFIX='_' trick (read names in the Mach-O spelling).
- But mangling is LP64 (`l`/`m`), not Win64 (`x`/`y`): link_closure.py's `spellings()` swap must stay Windows-only
  (it is gated on PREFIX today, needs its own flag).
- link_closure.py is NOT check-only: it writes the trap file link_closure.c, the alias list and undefined.txt that
  ra2_data.py and ra2_aliases.py consume. It needs a `--target linux`: system exports from ELF libraries
  (nm -D --defined-only of libc.so.6, libm, libstdc++, libgcc_s, libSDL3, libz, plus libc_nonshared.a, libgcc.a),
  linker-made names (__dso_handle, __start_/__stop_*, _GLOBAL_OFFSET_TABLE_), and aliases written as
  `--defsym=alias=target` lines for `-Wl,@alias_list.txt` (ld64 has -alias_list, COFF -alternatename).
- weaken_duplicates.py (Mach-O N_WEAK_DEF) can be skipped on Linux: link with lld `--allow-multiple-definition`
  as the Windows build does (first definition in link order wins).
- Deferred initialisers: rename `.init_array` in the unit objects to `rb_init_func` and make it SHT_PROGBITS
  (`llvm-objcopy --rename-section .init_array=rb_init_func --set-section-type rb_init_func=1`, or an ELF branch in
  yr/tools/defer_initializers.py), then walk `__start_rb_init_func`..`__stop_rb_init_func` in
  ra2/glue/rb_host_glue.cpp (and yr_host_glue.cpp, yr/combined/one_game.cpp for YR).
- Original save layouts: tools/original_layouts.py and ra2/tools/ra2_original_layouts.py compile the "native" side
  with `-arch arm64`. On Linux the native side should be the host (x86_64 LP64); layouts should equal arm64's
  except `long double` (16 bytes on x86_64 Linux, 8 on arm64 Darwin) - check the report.
- yr_sdk.py corecrt.h patch excludes `__APPLE__` for mbstate_t; glibc also defines it, so add `__linux__`.
- __APPLE__ spots to give Linux branches: port/src/original_save.cpp (mach-o dyld), port/src/wsock32.cpp:176
  (sin_len), platform/sdl/mod_import.cpp, platform/sdl/main.cpp, platform/sdl/enhancements.cpp, platform/sdl/host.cpp:3022.

## Done

- port/src/os_linux.cpp (os.hpp): clock_gettime, gettid, st_atim/st_mtim/st_ctim (no birth time), statfs plus
  /proc/self/mounts, sysinfo, ucontext REG_RIP/REG_RBP. Syntax-checked with clang++ -std=c++17.
- platform/sdl/host_linux.cpp (host_os.hpp): /proc/self/exe, XDG config/data/state folders, fork/execv crash
  report and relaunch, kill(pid,0) polling wait, xdg-open reveal, iOS-only functions return false. Syntax-checked.
- Neither file is wired into CMake yet (CMakeLists.txt only adds host_apple.mm / host_win.cpp).
