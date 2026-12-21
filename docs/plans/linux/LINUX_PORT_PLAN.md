# Linux port

The same port also runs natively on Linux (x86-64): the same generated game code, the same runtime and services,
the same GPU renderer. Only the host layer differs: the window, input, sound, clipboard, timing, the launcher's
process handling and the menus' text. Windows keeps building and behaving as before; nothing the game sees changes.

The host layer was written by Nicolás Gabrielli in the fork
[BT2-Recomp-Linux](https://github.com/nicolasgabrielli/BT2-Recomp-Linux) (GPL-3.0) and brought onto v1.0 on
2026-12-21, on the branch `linux`. The package is part of the release v1.0.

## Decisions (2026-12-04)

- **Compilers.** GCC (16) or Clang on Linux, MSVC on Windows. `CMakeLists.txt` gives GCC and Clang the meaning MSVC
  gives the code, which the game's results depend on: `-march=x86-64-v2` (the SSE4.1 intrinsics MSVC allows without a
  switch), `-ffp-contract=off` (no fused multiply-adds formed from separate operations), `-fno-strict-aliasing`
  (generated code reads guest memory through casts), `-fwrapv` (the EE's adds wrap), and `-frounding-math` on the
  sources that change the rounding mode for single operations (`ps2_fpu.cpp`, `vu1.cpp`; MSVC: their `fenv_access`
  pragma). Release is `-O2`, as MSVC's `/O2`.
- **Libraries.** SDL3 (3.4 or newer, for its PNG reader) stands in for the Win32 window, the Vulkan surface, the
  keyboard, every gamepad (Xbox, DualSense, DualShock 4, 8BitDo and the generic ones of SDL's database), the sound
  device (PipeWire, PulseAudio or ALSA), the clipboard and the launcher's logo. FreeType and fontconfig draw the
  menus' text. Everything else is the C++ standard library and POSIX.
- **Where the code is.** A Windows-only host header ends in `#else #include "host/linux/<name>.h"`: the Linux class
  has the Windows class's interface, in `runtime/host/linux/`. Headers that were Windows-only only because they used
  those classes (menus, launcher, in-game menu, player session) lost their guard. Small differences stay in place
  under `#ifdef _WIN32` (the frame pacer's sleep, the sockets' names, the fibers, the process start).
- **Keys.** The settings file stores Windows' virtual-key codes. Linux keeps them as the format, so a settings file
  moves between the systems unchanged: `host/linux/virtual_keys.h` reads each code from SDL's keyboard state (letters
  and digits by the keyboard's layout, as Windows' codes are, other keys by their place).
- **Menus.** The same renderer source (`host/menu_renderer.h`) draws on both systems: its GDI calls are done in software
  on Linux (`host/linux/gdi_drawing.h`). The system font stands in for Segoe UI (Noto Sans or DejaVu Sans).
- **The game's threads.** The EE's cooperative stacks are Windows fibers; on Linux they are `ucontext` contexts on a
  4 MB stack with a guard page (`ee/retained_ee_stack.cpp`). Both keep the floating-point control register per stack.
- **Presses between fields.** Windows reads the pads every millisecond on a thread; on Linux an SDL event watch records
  every key and button press as the window's events are pumped, so a tap shorter than a field still counts.
- **Presenting.** The GPU presenter makes the window's Vulkan surface through SDL; the instance asks for the Wayland
  and X11 surface extensions the system has. Pictures go out by MAILBOX (no tearing, the device not held), or
  IMMEDIATE where available with "Variable refresh rate", as Windows' DXGI flip model behaves.
- **The launcher.** Starts the runtime with `posix_spawn`, its messages in `user/last-run.log`; the game's window
  tells the launcher it has opened through a pipe (`BT2_WINDOW_SHOWN_FD`), since a program cannot look at another's
  windows on every Linux desktop.
- **Not on Linux yet, failing explicitly.** UPnP (the router's port is left to the player, as with a router without
  UPnP; STUN and hole punching still connect most players); the sampling profiler (`BT2_SAMPLE_PROFILE` stops the
  run and points to `perf record -g`).

## Status

### The Linux package of v1.0 (2026-12-21)

Built with GCC 12 in the release container (Ubuntu 22.04, glibc 2.35). It has v1.0's features: none of the fork's own
additions (its picture settings, its updater and installer) are in it.

- **Unit tests:** 45 of 46 pass in the container; the 46th, the GPU renderer's, needs a Vulkan driver. On Mesa's software
  driver (llvmpipe) it stops at 16x super-sampling, which that driver does not offer (subgroups of 8). With its pictures at
  4x it passes, but for the ink band's, written for 16x.
- **The package** unpacked on a clean Ubuntu 22.04: the launcher's screen, and the game through the logos, the opening
  film and the title, and a clean end when the window is closed. On Fedora with Mesa 26 it starts with 4x super-sampling,
  60 fps and quick start on. Once, while another run was using up the PC's memory, the stall watchdog ended the game; it
  did not happen again in five more runs.
- **The scripted battle:** 5,100 frames, 2,140,194 VU1 starts, every native one verified against the interpreter, hash
  `aeff76be1011da3b`: the same as the Windows baseline.
- **llvmpipe and memory:** it takes 4.6 MB for each set of textures the renderer binds, whatever the set's size, so a long
  run there fills the memory. The battle therefore ran with 128 sets a pool instead of 4,096, in a build for that run only.
- **Not tested:** a real graphics card (none reaches the container: Mesa's D3D12 driver crashes on the RX 9070 XT, with
  its own `vulkaninfo` too), sound on a device, controllers, Wayland, online battles, speed.
- **Windows:** the shared changes have not been compiled with MSVC.

### The fork's first measurements

Measured on one PC (2026-12-04): Ryzen 7 5700X3D, Radeon RX 9070 XT (RADV), CachyOS, Hyprland (Wayland), GCC 16.2.1,
SDL 3.4.22.

- **Builds:** Debug and Release, every runtime target, the tests and the player's programs, with paraLLEl-GS.
- **Unit tests:** 27 of 27 pass, among them the GPU renderer's on RADV, the frame pacer, the fibers, the FPU and VU1,
  and UDP hole punching on the PC.
- **Python suites of the gate:** pass, but `audio`, which needs `scipy` installed.
- **The launcher:** runs on Wayland, on X11 (XWayland) and headless; its screens drawn on Linux are in
  `work/frames/linux-menus/` (the menu tests' pictures, `BT2_MENU_PICTURES`).

## Next, in order

1. **Play on real Linux PCs:** the window, sound, gamepads (Xbox, DualSense), 60 fps battles, HD textures, quick start,
   on AMD, NVIDIA and Intel drivers; players' reports from the release.
2. **Into `master`:** the shared files change for Windows too, so the branch needs a Windows build, the full gate and a
   look at the frame times before it is merged.
3. **The gate's comparisons with the original on Linux** (31 captures), besides the scripted battle's hash.
4. **Online:** Linux with Windows does not connect today: both sides hash their program and refuse a different build
   (`probe/online_session.cpp`), and a Linux build always differs from a Windows one.
5. **UPnP on Linux** (an SSDP and SOAP client of the router's IGD service) and the window's icon.
