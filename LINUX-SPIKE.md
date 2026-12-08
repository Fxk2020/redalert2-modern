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

## Status after the merge (integration, 2026-12-07)

- `./build.sh linux` builds and links `build/linux/ra2-native` (libc++, lld, the system SDL3 and zlib).
  `ra2-native --data-dir <Steam RA2> --run-to=menu` reaches the main menu in 13.8 s (the Wine check: 14 s).
  Link closure: 63 traps (online/WOL, assembler and test names), none a naming or alias miss.
- `./build.sh linux-one` builds `build/linux-one/ra2yr-native` with `ra2-engine.so` and `yr-engine.so`. It reaches
  the RA2 menu in 13.9 s, and with `--game=yr` the YR menu in 13.4 s when `RA2_NATIVE_MOVIE_SKIP=1` (a first start
  otherwise plays EA_WWLOGO and the long A00_F00E intro first).
- Put the toolchain venv AFTER the system folders on PATH (`PATH=$PATH:toolchains/venv/bin`), so CMake picks the
  system Python 3 and only ninja comes from the venv.
- From a shell with no `XDG_RUNTIME_DIR` (an SSH or agent shell), set `XDG_RUNTIME_DIR=/run/user/$(id -u)` or SDL
  finds no display or audio.
- gdb cannot read an engine loaded from a memfd (its path is `/proc/self/fd/N`, read in gdb's own process): preload
  a `memfd_create` that fails with ENOSYS and one_game.cpp copies the engine to a file under TMPDIR instead.

## Prior art (checked 2026-12-07)


- sp00nznet/redalert2-recomp (https://github.com/sp00nznet/redalert2-recomp): native Linux RA2 and YR today.
  Static recompilation of game.exe 1.006 and gamemd.exe 1.001 to C, 32-bit (-m32, SDL2 i386), Win32 calls from
  pcrecomp's runtime/win32hle (MIT). Linux installer v0.1.4. Use it as a behaviour reference.
- pcrecomp runtime/win32hle (https://github.com/sp00nznet/pcrecomp/tree/main/runtime/win32hle), MIT: ddraw.c,
  dsound.c, hle_path.c (drive letters, case-insensitive paths), kernel32_ext.c (.ini), wsock32.c (IPX over UDP).
  Not drop-in: its shims read arguments from the translated program's stack.
- Vanilla Conquer (TD and RA1), native Linux, 64-bit: cmake/Compilers.cmake uses -fno-lifetime-dse and
  -fsigned-char (GCC only; we build with clang, as the Mac does). Also common/paths_posix.cpp, file_posix.cpp.
- GeneralsX and fighter19's Zero Hour ports: their own small windows.h (CompatLib) instead of the mingw headers.
  This is a fallback if the mingw and glibc clashes keep coming back.
- TheSuperHackers/GeneralsGameCode PR #3732: a 16-bit char type plus our own wcs* functions. Fallback if libc++
  with 16-bit wchar_t fails.
- OpenTS: 32-bit and 64-bit builds write saves and network packets at different pointer widths. Check save and LAN
  compatibility with the Mac and Windows builds.
- Nobody else defers static initialisers until exe data is loaded, or matches symbol names across Mach-O, COFF
  and ELF.
