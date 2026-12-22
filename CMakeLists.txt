cmake_minimum_required(VERSION 3.20)
project(BT2Recomp VERSION 0.1.0 LANGUAGES CXX)

# Windows with MSVC (Visual Studio 2022), or Linux with GCC or Clang (docs/plans/linux/LINUX_PORT_PLAN.md).
if(WIN32)
    if(NOT MSVC)
        message(FATAL_ERROR "BT2 Recomp on Windows requires MSVC (Visual Studio 2022).")
    endif()
elseif(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    message(FATAL_ERROR "BT2 Recomp requires Windows with MSVC or Linux with GCC or Clang.")
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "BT2 Recomp requires x64. Configure with -A x64 in a fresh build directory.")
endif()

# The compilers' settings. MSVC: warnings, standard conformance, UTF-8 sources. GCC and Clang take the same
# meaning of the code as MSVC gives it, which the game's results depend on:
# - x86-64-v2 (SSE4.2): the SSE4.1 intrinsics the runtime and the generated code use (MSVC allows them without
#   a switch); every processor of the system requirements has it;
# - no fused multiply-adds formed from separate operations (MSVC forms none), no type-based alias assumptions
#   (generated code reads guest memory through casts) and wrapping signed arithmetic (the EE's adds wrap).
if(MSVC)
    set(BT2_COMPILE_OPTIONS /W4 /permissive- /utf-8)
    set(BT2_DEBUG_OPTIMIZE /O2 /Ob2)  # Debug builds of the hot and generated code (below).
    set(BT2_RELEASE_LINES /Z7)        # Release line information of the hot code, for sample profiles.
else()
    set(BT2_COMPILE_OPTIONS -Wall -Wextra -Wno-misleading-indentation -Wno-missing-field-initializers -march=x86-64-v2 -ffp-contract=off -fno-strict-aliasing -fwrapv)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        list(APPEND BT2_COMPILE_OPTIONS -Wno-class-memaccess) # GCC's own: copying runtime registers with memcpy is meant.
    endif()
    set(BT2_DEBUG_OPTIMIZE -O2)
    set(BT2_RELEASE_LINES -g)
    # Release as MSVC's /O2: -O3's extra inlining and unrolling only lengthen the generated code's build.
    set(CMAKE_CXX_FLAGS_RELEASE "-O2 -DNDEBUG")
endif()

# A Linux release (docs/guides/BUILDING.md, built in tools/build/linux-release's container): the C++ library linked into the
# programs, and SDL3 found in lib/ next to them, so the programs run on any Linux with that glibc or a newer one.
option(BT2_PORTABLE_LINUX "Linux release: libstdc++ linked in, bundled libraries in lib/ next to the programs" OFF)
if(BT2_PORTABLE_LINUX AND NOT WIN32)
    add_link_options(-static-libstdc++ -static-libgcc)
    set(CMAKE_BUILD_WITH_INSTALL_RPATH ON) # Only lib/, not the build machine's SDL3 folder too.
    set(CMAKE_INSTALL_RPATH "$ORIGIN/lib")
endif()

# Shared settings for every handwritten target. Handwritten code includes its headers by path from
# runtime/ (for example "gs/cpu/gs_command_sink.h"); generated code includes ps2_runtime.h or
# native_runtime.h by name through the per-target include directories below.
function(bt2_target_defaults target)
    target_compile_features(${target} PRIVATE cxx_std_20)
    target_compile_options(${target} PRIVATE ${BT2_COMPILE_OPTIONS})
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/runtime")
endfunction()

# The host's system libraries: on Windows the ones a target names; on Linux the libraries that stand in for
# them (runtime/host/linux/): SDL3 for the window, input, sound and clipboard, FreeType and fontconfig for the
# menus' text.
if(NOT WIN32)
    find_package(SDL3 REQUIRED CONFIG)
    find_package(Freetype REQUIRED)
    find_package(Fontconfig REQUIRED)
    find_package(Threads REQUIRED)
    add_library(bt2-linux-host INTERFACE)
    target_link_libraries(bt2-linux-host INTERFACE SDL3::SDL3 Freetype::Freetype Fontconfig::Fontconfig Threads::Threads)
endif()
function(bt2_host_libraries target visibility)
    if(WIN32)
        target_link_libraries(${target} ${visibility} ${ARGN})
    else()
        target_link_libraries(${target} ${visibility} bt2-linux-host)
    endif()
endfunction()

# A test whose main keeps many large runtime objects as locals: its stack size in bytes. Windows sets the
# main thread's stack at link time; on Linux the test's main runs on a thread of that size
# (runtime/tests/large_stack.h).
function(bt2_large_stack target bytes)
    if(MSVC)
        target_link_options(${target} PRIVATE /STACK:${bytes})
    else()
        target_compile_definitions(${target} PRIVATE BT2_TEST_STACK_BYTES=${bytes})
    endif()
endfunction()

add_executable(bt2-port runtime/main.cpp)
set_target_properties(bt2-port PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO
)
target_compile_options(bt2-port PRIVATE ${BT2_COMPILE_OPTIONS})

# EE runtime: the EeRuntime and GS implementation, built once as the bt2-ee-runtime library and linked by
# every probe and test target that includes ee_runtime.h.
set(BT2_EE_RUNTIME_SOURCES
    runtime/ee/ee_sound_dispatch.cpp
    runtime/ee/ee_thread_scheduler.cpp
    runtime/services/sif_rpc.cpp
    runtime/services/sif_system.cpp
    runtime/ee/native_functions.cpp runtime/ee/sofdec_picture.cpp runtime/ee/start_code_scan.cpp
    runtime/ee/online_view.cpp
    runtime/ee/online_menus.cpp
    runtime/ee/online_lock_on.cpp
    runtime/ee/guest_image.cpp
    runtime/ee/struggle_buttons.cpp
    runtime/ee/voice_lines.cpp
    runtime/ee/hud_widescreen.cpp
    runtime/services/disc_service.cpp
    runtime/services/fileio_service.cpp
    runtime/services/memory_card_service.cpp
    runtime/services/pad_service.cpp
    runtime/services/iop_memory_service.cpp
    runtime/services/module_service.cpp
    runtime/services/sound_service.cpp
    runtime/services/cri_service.cpp
    runtime/ee/retained_ee_stack.cpp
    runtime/ee/watched_memory.cpp
    runtime/ee/frame_save.cpp
    runtime/ee/dma_chain.cpp
    runtime/ee/ps2_runtime_services.cpp
    runtime/ee/ps2_runtime_syscalls.cpp
    runtime/ee/vu0_macro.cpp)

# The part of the runtime that generated code and the frame loop call constantly (guest memory, guest
# calls, the CPU renderer, movie decoding, the FPU). Debug compiles it optimized so the gate's Debug probe
# runs take a quarter of the time; it keeps the debug standard library checks but not /RTC1.
set(BT2_EE_HOT_SOURCES
    runtime/ee/ps2_fpu.cpp
    runtime/gs/cpu/gs_command_sink.cpp
    runtime/gs/textures/gs_texture_names.cpp
    runtime/gs/textures/loaded_textures.cpp
    runtime/gs/textures/palette_painter.cpp
    runtime/gs/textures/texture_colours.cpp
    runtime/ee/guest_interface.cpp
    runtime/ee/ps2_runtime_dispatch.cpp
    runtime/ee/ps2_runtime_memory.cpp
    runtime/ee/ee_hardware_registers.cpp
    runtime/ee/ipu_device.cpp
    runtime/ee/ipu_input.cpp
    runtime/ee/ipu_vlc.cpp
    runtime/ee/ipu_block.cpp
    runtime/ee/ipu_csc.cpp
    runtime/vu/vu1.cpp
    runtime/vu/vu1_handwritten_registry.cpp
    runtime/vu/vu1_skinned_vertex_programs.cpp
    runtime/vu/vu1_triangle_strip_program.cpp
    runtime/vu/vu1_triangle_clipper.cpp
    runtime/vu/vif1.cpp
    runtime/ee/ee_gs_readback.cpp
    runtime/ee/gs_downloads_later.cpp
    runtime/ee/ee_gs_privileged.cpp
    runtime/ee/ee_interpreter.cpp
    runtime/ee/state_hash.cpp
    runtime/ee/game_patches.cpp
    runtime/vu/vif1_blend.cpp
    runtime/vu/gs_packet_blend.cpp)

# XXH3 for PCSX2-compatible texture names (docs/plans/graphics/HD_TEXTURES_PLAN.md); fetch it with
# tools/graphics/textures/fetch_xxhash.py.
set(BT2_XXHASH_DIR "${CMAKE_CURRENT_SOURCE_DIR}/work/dependencies/xxhash-e626a72bc232" CACHE PATH "Pinned xxHash checkout")
if(NOT EXISTS "${BT2_XXHASH_DIR}/xxhash.h")
    message(FATAL_ERROR "Run tools/graphics/textures/fetch_xxhash.py first.")
endif()
set_source_files_properties(runtime/gs/textures/gs_texture_names.cpp runtime/gs/textures/loaded_textures.cpp runtime/gs/gpu/same_output.cpp PROPERTIES INCLUDE_DIRECTORIES "${BT2_XXHASH_DIR}")

# Native translations of VU1 microprograms, when tools/vu1/translate_programs.py has generated them
# (local, ignored); otherwise every program is interpreted. Tests always interpret.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/game/generated/vu1/vu1_native.cpp")
    list(APPEND BT2_EE_HOT_SOURCES game/generated/vu1/vu1_native.cpp)
    message(STATUS "VU1: native microprogram translations from game/generated/vu1")
else()
    list(APPEND BT2_EE_HOT_SOURCES runtime/vu/vu1_native_none.cpp)
endif()

# Sources that change the processor's rounding mode for single operations (the EE FPU's and VU1's rounding
# toward zero): GCC and Clang keep their floating-point operations where they are written. MSVC's
# equivalent is the source's own fenv_access pragma.
if(NOT MSVC)
    set_source_files_properties(runtime/ee/ps2_fpu.cpp runtime/vu/vu1.cpp runtime/tests/fpu_tests.cpp
        PROPERTIES COMPILE_OPTIONS "-frounding-math")
endif()

option(BT2_BUILD_GENERATED_PROBE "Build the isolated local generated-code probe" OFF)
if(BT2_BUILD_GENERATED_PROBE)
    set(BT2_GENERATED_DIR "${CMAKE_CURRENT_SOURCE_DIR}/game/generated/bt2" CACHE PATH "Ignored generated BT2 sources")
    set(BT2_PROBE_SOURCE "${BT2_GENERATED_DIR}/FUN_0032EEE0_0x32eee0.cpp")
    if(NOT EXISTS "${BT2_PROBE_SOURCE}")
        message(FATAL_ERROR "Generate local BT2 code with tools/ps2recomp/run_pipeline.py first.")
    endif()
    enable_testing()
    # EE probes and tests: generated units include ps2_runtime.h (the interface they see) through runtime/ee.
    function(bt2_ee_target target)
        bt2_target_defaults(${target})
        target_include_directories(${target} PRIVATE runtime/ee "${BT2_GENERATED_DIR}")
    endfunction()
    add_library(bt2-ee-runtime-hot OBJECT ${BT2_EE_HOT_SOURCES})
    bt2_ee_target(bt2-ee-runtime-hot)
    # Release keeps line information for the hot part, so a sample profile can be read by source line.
    target_compile_options(bt2-ee-runtime-hot PRIVATE $<$<CONFIG:Debug>:${BT2_DEBUG_OPTIMIZE}> $<$<CONFIG:Release>:${BT2_RELEASE_LINES}>)
    add_library(bt2-ee-runtime STATIC ${BT2_EE_RUNTIME_SOURCES} $<TARGET_OBJECTS:bt2-ee-runtime-hot>)
    bt2_ee_target(bt2-ee-runtime)
    if(NOT WIN32)
        target_link_libraries(bt2-ee-runtime PUBLIC Threads::Threads)
    endif()
    add_executable(bt2-generated-probe runtime/probe/generated_probe.cpp "${BT2_PROBE_SOURCE}")
    bt2_ee_target(bt2-generated-probe)
    target_compile_definitions(bt2-generated-probe PRIVATE PS2X_STRICT_RETURN_DIAGNOSTICS=1)
    add_test(NAME generated-bt2-probe COMMAND bt2-generated-probe)
    add_executable(bt2-disc-metadata-tests runtime/tests/disc_metadata_tests.cpp)
    bt2_target_defaults(bt2-disc-metadata-tests)
    add_test(NAME disc-metadata COMMAND bt2-disc-metadata-tests)
    add_executable(bt2-bootstrap-tests runtime/tests/bootstrap_tests.cpp runtime/probe/game_starter.cpp)
    bt2_ee_target(bt2-bootstrap-tests)
    # Its main keeps many EeRuntime objects (each several megabytes) as locals.
    bt2_large_stack(bt2-bootstrap-tests 268435456)
    add_test(NAME bootstrap-runtime COMMAND bt2-bootstrap-tests)
    add_executable(bt2-ee-stack-tests runtime/tests/retained_ee_stack_tests.cpp runtime/ee/retained_ee_stack.cpp)
    bt2_ee_target(bt2-ee-stack-tests)
    add_test(NAME retained-ee-stack COMMAND bt2-ee-stack-tests)
    add_executable(bt2-gs-command-tests runtime/tests/gs_command_tests.cpp)
    bt2_ee_target(bt2-gs-command-tests)
    add_test(NAME gs-command-consumption COMMAND bt2-gs-command-tests)
    add_executable(bt2-gs-render-thread-tests runtime/tests/gs_render_thread_tests.cpp runtime/gs/gpu/gs_render_thread.cpp)
    bt2_target_defaults(bt2-gs-render-thread-tests)
    bt2_host_libraries(bt2-gs-render-thread-tests PRIVATE winmm) # The diagnostic sampler (host/sample_profiler.h).
    add_test(NAME gs-render-thread COMMAND bt2-gs-render-thread-tests)
    add_executable(bt2-texture-names-tests runtime/tests/texture_names_tests.cpp runtime/gs/textures/loaded_textures.cpp runtime/gs/textures/gs_texture_names.cpp runtime/gs/textures/palette_painter.cpp runtime/gs/textures/texture_colours.cpp)
    bt2_ee_target(bt2-texture-names-tests)
    target_include_directories(bt2-texture-names-tests PRIVATE "${BT2_XXHASH_DIR}")
    add_test(NAME texture-names COMMAND bt2-texture-names-tests)
    add_executable(bt2-ipu-tests runtime/tests/ipu_tests.cpp runtime/ee/ipu_device.cpp runtime/ee/ipu_input.cpp runtime/ee/ipu_vlc.cpp runtime/ee/ipu_block.cpp runtime/ee/ipu_csc.cpp)
    bt2_target_defaults(bt2-ipu-tests)
    add_test(NAME ipu-setup COMMAND bt2-ipu-tests)
    add_executable(bt2-native-services-tests runtime/tests/native_services_tests.cpp)
    bt2_target_defaults(bt2-native-services-tests)
    add_test(NAME native-services COMMAND bt2-native-services-tests)
    if(WIN32) # Guest memory watched for writes: Windows only (runtime/ee/watched_memory.cpp).
        add_executable(bt2-frame-save-tests runtime/tests/frame_save_tests.cpp)
        bt2_ee_target(bt2-frame-save-tests)
        add_test(NAME frame-save COMMAND bt2-frame-save-tests)
    endif()
    add_executable(bt2-run-ahead-tests runtime/tests/run_ahead_tests.cpp runtime/probe/run_ahead.cpp)
    bt2_ee_target(bt2-run-ahead-tests)
    add_test(NAME run-ahead COMMAND bt2-run-ahead-tests)
    add_executable(bt2-host-input-tests runtime/tests/host_input_tests.cpp)
    bt2_target_defaults(bt2-host-input-tests)
    add_test(NAME host-input COMMAND bt2-host-input-tests)
    add_executable(bt2-frame-pacer-tests runtime/tests/frame_pacer_tests.cpp)
    bt2_target_defaults(bt2-frame-pacer-tests)
    bt2_host_libraries(bt2-frame-pacer-tests PRIVATE winmm)
    add_test(NAME frame-pacer COMMAND bt2-frame-pacer-tests)
    add_executable(bt2-usual-moment-tests runtime/tests/usual_moment_tests.cpp)
    bt2_target_defaults(bt2-usual-moment-tests)
    add_test(NAME usual-moment COMMAND bt2-usual-moment-tests)
    add_executable(bt2-frame-rate-display-tests runtime/tests/frame_rate_display_tests.cpp)
    bt2_target_defaults(bt2-frame-rate-display-tests)
    add_test(NAME frame-rate-display COMMAND bt2-frame-rate-display-tests)
    add_executable(bt2-refresh-slots-tests runtime/tests/refresh_slots_tests.cpp)
    bt2_target_defaults(bt2-refresh-slots-tests)
    add_test(NAME refresh-slots COMMAND bt2-refresh-slots-tests)
    add_executable(bt2-drop-log-tests runtime/tests/drop_log_tests.cpp)
    bt2_target_defaults(bt2-drop-log-tests)
    add_test(NAME drop-log COMMAND bt2-drop-log-tests)
    add_executable(bt2-flight-recorder-tests runtime/tests/flight_recorder_tests.cpp)
    bt2_target_defaults(bt2-flight-recorder-tests)
    add_test(NAME flight-recorder COMMAND bt2-flight-recorder-tests)
    add_executable(bt2-stop-reasons-tests runtime/tests/stop_reasons_tests.cpp)
    bt2_target_defaults(bt2-stop-reasons-tests)
    add_test(NAME stop-reasons COMMAND bt2-stop-reasons-tests)
    add_executable(bt2-crash-handler-tests runtime/tests/crash_handler_tests.cpp)
    bt2_target_defaults(bt2-crash-handler-tests)
    add_test(NAME crash-handler COMMAND bt2-crash-handler-tests)
    add_executable(bt2-support-report-tests runtime/tests/support_report_tests.cpp)
    bt2_target_defaults(bt2-support-report-tests)
    bt2_host_libraries(bt2-support-report-tests PRIVATE)
    add_test(NAME support-report COMMAND bt2-support-report-tests)
    add_executable(bt2-menu-tests runtime/tests/menu_tests.cpp)
    bt2_target_defaults(bt2-menu-tests)
    # The launcher's tests build its screens (host input, the logo) and read the logo from the sources.
    bt2_host_libraries(bt2-menu-tests PRIVATE winmm xinput hid setupapi windowscodecs)
    target_compile_definitions(bt2-menu-tests PRIVATE "BT2_SOURCE_DIR=\"${CMAKE_SOURCE_DIR}\"")
    add_test(NAME menu COMMAND bt2-menu-tests)
    if(NOT WIN32) # SDL draws nothing on a desktop here, so the test also runs without one (a build container).
        set_tests_properties(menu PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy")
    endif()
    add_executable(bt2-card-folder-tests runtime/tests/card_folder_tests.cpp)
    bt2_target_defaults(bt2-card-folder-tests)
    add_test(NAME card-folder COMMAND bt2-card-folder-tests)
    # The player's programs (docs/plans/launcher/LAUNCHER_PLAN.md): settings and launcher, then the
    # runtime program as a child process. Small and quick to build; they hold no game code.
    foreach(bt2_player_program bt2-game bt2-launcher)
        add_executable(${bt2_player_program} WIN32 runtime/game/game_main.cpp)
        bt2_target_defaults(${bt2_player_program})
        bt2_host_libraries(${bt2_player_program} PRIVATE winmm xinput hid setupapi windowscodecs)
        # The launcher's logo goes into the assets folder next to the program, so it is always there.
        add_custom_command(TARGET ${bt2_player_program} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${bt2_player_program}>/assets"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/assets/launcher/logo.png" "$<TARGET_FILE_DIR:${bt2_player_program}>/assets/logo.png"
            # The beam struggle prompt for "Beam struggles by buttons" (runtime/ee/struggle_buttons.h).
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/struggle-buttons" "$<TARGET_FILE_DIR:${bt2_player_program}>/assets/struggle-buttons")
    endforeach()
    target_compile_definitions(bt2-launcher PRIVATE BT2_LAUNCHER_ALWAYS=1)
    # Their icons (assets/icons/, tools/build/make_icons.py).
    if(WIN32)
        target_sources(bt2-game PRIVATE runtime/game/bt2_game.rc)
        target_sources(bt2-launcher PRIVATE runtime/game/bt2_launcher.rc)
    endif()
    add_executable(bt2-vif1-blend-tests runtime/tests/vif1_blend_tests.cpp runtime/vu/vif1_blend.cpp runtime/vu/gs_packet_blend.cpp)
    bt2_target_defaults(bt2-vif1-blend-tests)
    add_test(NAME vif1-blend COMMAND bt2-vif1-blend-tests)
    add_executable(bt2-fpu-tests runtime/tests/fpu_tests.cpp runtime/ee/ps2_fpu.cpp)
    bt2_target_defaults(bt2-fpu-tests)
    add_test(NAME fpu COMMAND bt2-fpu-tests)
    add_executable(bt2-early-picture-tests runtime/tests/early_picture_tests.cpp)
    bt2_target_defaults(bt2-early-picture-tests)
    add_test(NAME early-picture COMMAND bt2-early-picture-tests)
    add_executable(bt2-in-between-pace-tests runtime/tests/in_between_pace_tests.cpp)
    bt2_target_defaults(bt2-in-between-pace-tests)
    add_test(NAME in-between-pace COMMAND bt2-in-between-pace-tests)
    add_executable(bt2-list-prediction-tests runtime/tests/list_prediction_tests.cpp)
    bt2_target_defaults(bt2-list-prediction-tests)
    add_test(NAME list-prediction COMMAND bt2-list-prediction-tests)
    add_executable(bt2-loading-skip-tests runtime/tests/loading_skip_tests.cpp)
    bt2_target_defaults(bt2-loading-skip-tests)
    add_test(NAME loading-skip COMMAND bt2-loading-skip-tests)
    add_executable(bt2-net-lockstep-tests runtime/tests/net_lockstep_tests.cpp runtime/host/net_lockstep.cpp)
    bt2_target_defaults(bt2-net-lockstep-tests)
    add_test(NAME net-lockstep COMMAND bt2-net-lockstep-tests)
    add_executable(bt2-guest-image-tests runtime/tests/guest_image_tests.cpp runtime/ee/guest_image.cpp)
    bt2_target_defaults(bt2-guest-image-tests)
    target_compile_definitions(bt2-guest-image-tests PRIVATE "BT2_SOURCE_DIR=\"${CMAKE_SOURCE_DIR}\"")
    add_test(NAME guest-image COMMAND bt2-guest-image-tests)
    add_executable(bt2-game-patches-tests runtime/tests/game_patches_tests.cpp runtime/ee/game_patches.cpp)
    bt2_target_defaults(bt2-game-patches-tests)
    add_test(NAME game-patches COMMAND bt2-game-patches-tests)
    add_executable(bt2-dma-chain-tests runtime/tests/dma_chain_tests.cpp runtime/ee/dma_chain.cpp)
    bt2_target_defaults(bt2-dma-chain-tests)
    add_test(NAME dma-chain COMMAND bt2-dma-chain-tests)
    add_executable(bt2-gs-downloads-later-tests runtime/tests/gs_downloads_later_tests.cpp runtime/ee/gs_downloads_later.cpp)
    bt2_target_defaults(bt2-gs-downloads-later-tests)
    add_test(NAME gs-downloads-later COMMAND bt2-gs-downloads-later-tests)
    add_executable(bt2-vu1-tests runtime/tests/vu1_tests.cpp runtime/vu/vu1.cpp runtime/vu/vu1_handwritten_registry.cpp runtime/vu/vu1_skinned_vertex_programs.cpp runtime/vu/vu1_triangle_strip_program.cpp runtime/vu/vu1_triangle_clipper.cpp runtime/vu/vif1.cpp runtime/vu/vu1_native_none.cpp)
    bt2_target_defaults(bt2-vu1-tests)
    # Its main keeps many Vu1 objects (each over 100 KB with the decoded-pair table) as locals.
    bt2_large_stack(bt2-vu1-tests 67108864)
    add_test(NAME vu1 COMMAND bt2-vu1-tests)
    # GPU GS through paraLLEl-GS (docs/plans/graphics/GPU_RENDERING_PLAN.md); fetch it with
    # tools/graphics/gpu/fetch_parallel_gs.py. Off until it matches the CPU model.
    option(BT2_GPU_GS "Build the paraLLEl-GS backend and its tests" OFF)
    if(BT2_GPU_GS)
        set(BT2_PARALLEL_GS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/work/dependencies/parallel-gs-cc6184af7e0c" CACHE PATH "Pinned paraLLEl-GS checkout")
        if(NOT EXISTS "${BT2_PARALLEL_GS_DIR}/gs/gs_interface.hpp")
            message(FATAL_ERROR "Run tools/graphics/gpu/fetch_parallel_gs.py first.")
        endif()
        set(PARALLEL_GS_STANDALONE ON CACHE BOOL "" FORCE)
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL") # Match our targets.
        add_subdirectory("${BT2_PARALLEL_GS_DIR}" parallel-gs EXCLUDE_FROM_ALL)
        add_library(bt2-gpu-gs STATIC runtime/gs/gpu/gpu_gs_backend.cpp runtime/gs/gpu/gpu_gs_mirror.cpp runtime/gs/gpu/gs_render_thread.cpp runtime/gs/gpu/hd_texture_pack.cpp runtime/gs/gpu/gpu_window_presenter.cpp runtime/gs/gpu/gpu_memory_reserve.cpp runtime/gs/gpu/gpu_busy_work.cpp runtime/gs/gpu/gpu_when_log.cpp runtime/gs/gpu/pipeline_warmup.cpp runtime/gs/gpu/native/native_passes.cpp runtime/gs/gpu/native/alpha_fill.cpp runtime/gs/gpu/native/ink_edges.cpp runtime/gs/gpu/native/ink_band.cpp runtime/gs/gpu/native/glow.cpp runtime/gs/gpu/native/fighters.cpp runtime/gs/gpu/native/dof_weight.cpp runtime/gs/gpu/native/screen_layers.cpp runtime/gs/gpu/native/filtered_layers.cpp runtime/gs/gpu/native/underwater.cpp)
        bt2_target_defaults(bt2-gpu-gs)
        target_link_libraries(bt2-gpu-gs PRIVATE parallel-gs)
        bt2_host_libraries(bt2-gpu-gs PUBLIC winmm) # The GS threads' diagnostic sampler (host/sample_profiler.h).
        bt2_host_libraries(bt2-gpu-gs PRIVATE dwmapi) # The display's refreshes (gs/gpu/gpu_window_presenter.cpp).
        add_executable(bt2-gpu-gs-tests runtime/tests/gpu_gs_tests.cpp runtime/gs/cpu/gs_command_sink.cpp runtime/gs/textures/loaded_textures.cpp runtime/gs/textures/gs_texture_names.cpp runtime/gs/textures/palette_painter.cpp runtime/gs/textures/texture_colours.cpp)
        target_include_directories(bt2-gpu-gs-tests PRIVATE "${BT2_XXHASH_DIR}")
        bt2_ee_target(bt2-gpu-gs-tests)
        target_link_libraries(bt2-gpu-gs-tests PRIVATE bt2-gpu-gs)
        add_test(NAME gpu-gs COMMAND bt2-gpu-gs-tests)
        set_tests_properties(gpu-gs PROPERTIES SKIP_RETURN_CODE 77)
    endif()
    add_executable(bt2-post-sif-tests runtime/tests/post_reset_sif_tests.cpp)
    bt2_ee_target(bt2-post-sif-tests)
    add_test(NAME post-reset-sif COMMAND bt2-post-sif-tests)
    add_executable(bt2-native-function-tests runtime/tests/native_function_tests.cpp)
    bt2_ee_target(bt2-native-function-tests)
    add_test(NAME native-functions COMMAND bt2-native-function-tests)
    add_executable(bt2-struggle-buttons-tests runtime/tests/struggle_buttons_tests.cpp)
    bt2_ee_target(bt2-struggle-buttons-tests)
    add_test(NAME struggle-buttons COMMAND bt2-struggle-buttons-tests)
    add_executable(bt2-voice-lines-tests runtime/tests/voice_lines_tests.cpp)
    bt2_ee_target(bt2-voice-lines-tests)
    add_test(NAME voice-lines COMMAND bt2-voice-lines-tests)
    add_executable(bt2-hud-widescreen-tests runtime/tests/hud_widescreen_tests.cpp)
    bt2_ee_target(bt2-hud-widescreen-tests)
    add_test(NAME hud-widescreen COMMAND bt2-hud-widescreen-tests)
    add_executable(bt2-online-lock-on-tests runtime/tests/online_lock_on_tests.cpp)
    bt2_ee_target(bt2-online-lock-on-tests)
    add_test(NAME online-lock-on COMMAND bt2-online-lock-on-tests)
    # Single generated functions checked against handwritten expectations.
    function(bt2_generated_test target test_name source strict)
        add_executable(${target} runtime/tests/${source} ${ARGN})
        bt2_ee_target(${target})
        if(strict)
            target_compile_definitions(${target} PRIVATE PS2X_STRICT_RETURN_DIAGNOSTICS=1)
        endif()
        add_test(NAME ${test_name} COMMAND ${target})
    endfunction()
    bt2_generated_test(bt2-kernel-handler-tests generated-kernel-handler kernel_handler_tests.cpp ON
        "${BT2_GENERATED_DIR}/FUN_00338388_0x338388.cpp")
    bt2_generated_test(bt2-buffer-fill-tests generated-buffer-fill buffer_fill_tests.cpp ON
        "${BT2_GENERATED_DIR}/FUN_003251DC_0x3251dc.cpp")
    bt2_generated_test(bt2-timer-write-tests generated-timer-write timer_write_tests.cpp OFF
        "${BT2_GENERATED_DIR}/FUN_00338AD8_0x338ad8.cpp")
    bt2_generated_test(bt2-copy-handler-tests generated-copy-handler copy_handler_tests.cpp ON
        "${BT2_GENERATED_DIR}/FUN_0033A7C8_0x33a7c8.cpp")
    bt2_generated_test(bt2-compare-bytes-tests generated-byte-comparison compare_bytes_tests.cpp ON
        "${BT2_GENERATED_DIR}/FUN_00325098_0x325098.cpp" "${BT2_GENERATED_DIR}/FUN_00326270_0x326270.cpp")
    # Independent response validation; no entry-path interrupt delivery.
    add_executable(bt2-rpc-bind-probe runtime/probe/rpc_bind_probe.cpp
        "${BT2_GENERATED_DIR}/FUN_003322E8_0x3322e8.cpp"
        "${BT2_GENERATED_DIR}/FUN_00332258_0x332258.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032EC90_0x32ec90.cpp")
    bt2_ee_target(bt2-rpc-bind-probe)
    target_compile_definitions(bt2-rpc-bind-probe PRIVATE PS2X_STRICT_RETURN_DIAGNOSTICS=1)
    # Compile/link entry separately so future blockers do not break the independent host/probe.
    add_executable(bt2-entry-probe EXCLUDE_FROM_ALL runtime/probe/entry_probe.cpp
        runtime/probe/probe_inputs.cpp runtime/probe/startup_bindings.cpp
        runtime/probe/selected_bindings.cpp runtime/probe/overlay_bindings.cpp
        runtime/probe/checkpoint_checks.cpp runtime/probe/probe_reports.cpp runtime/probe/game_starter.cpp runtime/probe/quick_start.cpp runtime/probe/call_replay.cpp runtime/probe/call_sums.cpp runtime/probe/call_ram.cpp runtime/probe/ipu_trace.cpp runtime/probe/sofdec_diff.cpp runtime/probe/native_check.cpp runtime/probe/call_set.cpp runtime/probe/rpc_log.cpp
        runtime/probe/online_session.cpp runtime/probe/run_ahead_measure.cpp runtime/probe/rerun_check.cpp runtime/probe/run_ahead.cpp runtime/host/net_lockstep.cpp runtime/host/upnp_port.cpp
        "${CMAKE_CURRENT_SOURCE_DIR}/game/generated/bt2-runtime/FUN_00100008_0x100008.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/game/generated/bt2-runtime/FUN_00338520_0x338520.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/game/generated/bt2-runtime/FUN_0033A238_0x33a238.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/game/generated/bt2-runtime/FUN_00321E50_0x321e50.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/game/generated/bt2-runtime/FUN_00321D90_0x321d90.cpp"
        "${BT2_GENERATED_DIR}/FUN_00322F90_0x322f90.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032EC80_0x32ec80.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032ECA0_0x32eca0.cpp"
        "${BT2_GENERATED_DIR}/FUN_003242D0_0x3242d0.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/game/generated/bt2-runtime/FUN_00331FE8_0x331fe8.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/game/generated/bt2-runtime/FUN_00331888_0x331888.cpp"
        "${BT2_GENERATED_DIR}/FUN_003382B8_0x3382b8.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032E970_0x32e970.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032F878_0x32f878.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032E9C0_0x32e9c0.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032F070_0x32f070.cpp"
        "${BT2_GENERATED_DIR}/FUN_00331D70_0x331d70.cpp"
        "${BT2_GENERATED_DIR}/FUN_00331C38_0x331c38.cpp"
        "${BT2_GENERATED_DIR}/FUN_00331B70_0x331b70.cpp"
        "${BT2_GENERATED_DIR}/FUN_0031F8B0_0x31f8b0.cpp"
        "${BT2_GENERATED_DIR}/FUN_0031F638_0x31f638.cpp"
        "${BT2_GENERATED_DIR}/FUN_00332B70_0x332b70.cpp"
        "${BT2_GENERATED_DIR}/FUN_00332790_0x332790.cpp"
        "${BT2_GENERATED_DIR}/FUN_003321B0_0x3321b0.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032F020_0x32f020.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/game/generated/bt2-runtime/FUN_00331F38_0x331f38.cpp"
        "${BT2_GENERATED_DIR}/FUN_00100388_0x100388.cpp"
        "${BT2_GENERATED_DIR}/FUN_003382D0_0x3382d0.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032EC60_0x32ec60.cpp"
        "${BT2_GENERATED_DIR}/FUN_00338410_0x338410.cpp"
        "${BT2_GENERATED_DIR}/FUN_00338510_0x338510.cpp"
        "${BT2_GENERATED_DIR}/FUN_003383C8_0x3383c8.cpp"
        "${BT2_GENERATED_DIR}/FUN_00338388_0x338388.cpp"
        "${BT2_GENERATED_DIR}/FUN_00338A00_0x338a00.cpp"
        "${BT2_GENERATED_DIR}/FUN_00338998_0x338998.cpp"
        "${BT2_GENERATED_DIR}/FUN_003389A8_0x3389a8.cpp"
        "${BT2_GENERATED_DIR}/FUN_003389B8_0x3389b8.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032EEE0_0x32eee0.cpp"
        "${BT2_GENERATED_DIR}/FUN_003389F0_0x3389f0.cpp"
        "${BT2_GENERATED_DIR}/FUN_00338B78_0x338b78.cpp"
        "${BT2_GENERATED_DIR}/FUN_003251DC_0x3251dc.cpp"
        "${BT2_GENERATED_DIR}/FUN_00339E48_0x339e48.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032E950_0x32e950.cpp"
        "${BT2_GENERATED_DIR}/FUN_00338268_0x338268.cpp"
        "${BT2_GENERATED_DIR}/FUN_00338B58_0x338b58.cpp"
        "${BT2_GENERATED_DIR}/FUN_00338AD8_0x338ad8.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032F7A8_0x32f7a8.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032E9A0_0x32e9a0.cpp"
        "${BT2_GENERATED_DIR}/FUN_00338DB8_0x338db8.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032FA38_0x32fa38.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032EA60_0x32ea60.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032FDA0_0x32fda0.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032F730_0x32f730.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032EB50_0x32eb50.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032EAF0_0x32eaf0.cpp"
        "${BT2_GENERATED_DIR}/FUN_00338648_0x338648.cpp"
        "${BT2_GENERATED_DIR}/FUN_003385E0_0x3385e0.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032ED10_0x32ed10.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032ED00_0x32ed00.cpp"
        "${BT2_GENERATED_DIR}/FUN_0033A820_0x33a820.cpp"
        "${BT2_GENERATED_DIR}/FUN_0033A810_0x33a810.cpp"
        "${BT2_GENERATED_DIR}/FUN_0033A7B8_0x33a7b8.cpp"
        "${BT2_GENERATED_DIR}/FUN_0033A7C8_0x33a7c8.cpp"
        "${BT2_GENERATED_DIR}/FUN_0033A800_0x33a800.cpp")
    if(WIN32)
        target_sources(bt2-entry-probe PRIVATE runtime/game/bt2_game.rc) # The game window's icon.
    endif()
    # The player's programs start this runtime and share its settings file: building them builds it,
    # so the two are never from different sources.
    foreach(bt2_player_program bt2-game bt2-launcher)
        if(TARGET ${bt2_player_program})
            add_dependencies(${bt2_player_program} bt2-entry-probe)
        endif()
    endforeach()
    target_sources(bt2-entry-probe PRIVATE
        "${BT2_GENERATED_DIR}/FUN_0031EDB0_0x31edb0.cpp"
        "${BT2_GENERATED_DIR}/FUN_0031F010_0x31f010.cpp"
        "${BT2_GENERATED_DIR}/FUN_00332970_0x332970.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032EC70_0x32ec70.cpp"
        "${BT2_GENERATED_DIR}/FUN_003322E8_0x3322e8.cpp"
        "${BT2_GENERATED_DIR}/FUN_00332258_0x332258.cpp"
        "${BT2_GENERATED_DIR}/FUN_0032EC90_0x32ec90.cpp")
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/work/bt2-generation/extra-startup.cmake")
        include("${CMAKE_CURRENT_SOURCE_DIR}/work/bt2-generation/extra-startup.cmake")
        target_include_directories(bt2-entry-probe PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/work/bt2-generation")
        target_compile_definitions(bt2-entry-probe PRIVATE BT2_EXTRA_STARTUP_BINDINGS=1)
    endif()
    # Reached entries of runtime-loaded overlays, each bound to the bytes it was generated from.
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/work/bt2-generation/overlays.cmake")
        include("${CMAKE_CURRENT_SOURCE_DIR}/work/bt2-generation/overlays.cmake")
        target_include_directories(bt2-entry-probe PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/work/bt2-generation")
        target_compile_definitions(bt2-entry-probe PRIVATE BT2_OVERLAY_BINDINGS=1)
    endif()
    # The EE interpreter's handlers (tools/ps2recomp/generate_interpreter.py, local and ignored); without
    # them dispatch to code no generated function holds stops as before.
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/game/generated/ee-interpreter/ee_interpreter.cmake")
        include("${CMAKE_CURRENT_SOURCE_DIR}/game/generated/ee-interpreter/ee_interpreter.cmake")
        message(STATUS "EE interpreter: handlers from game/generated/ee-interpreter")
    else()
        target_sources(bt2-entry-probe PRIVATE runtime/probe/interpreter_handlers_none.cpp)
    endif()
    option(BT2_BUILD_KERNEL_PAYLOAD "Link the scoped ignored copied-kernel entry" OFF)
    if(BT2_BUILD_KERNEL_PAYLOAD)
        set(BT2_KERNEL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/game/generated/bt2-kernel-runtime")
        target_sources(bt2-entry-probe PRIVATE "${BT2_KERNEL_DIR}/FUN_80076000_0x80076000.cpp")
        target_include_directories(bt2-entry-probe PRIVATE "${BT2_KERNEL_DIR}")
        target_compile_definitions(bt2-entry-probe PRIVATE BT2_KERNEL_PAYLOAD=1)
    endif()
    option(BT2_BUILD_STARTUP_KERNEL_PAYLOAD "Link the scoped ignored startup kernel lookup" OFF)
    if(BT2_BUILD_STARTUP_KERNEL_PAYLOAD)
        if(NOT BT2_BUILD_KERNEL_PAYLOAD)
            message(FATAL_ERROR "Startup kernel payload requires primary kernel payload")
        endif()
        set(BT2_STARTUP_KERNEL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/game/generated/bt2-kernel-runtime-startup")
        target_sources(bt2-entry-probe PRIVATE "${BT2_STARTUP_KERNEL_DIR}/FUN_80075000_0x80075000.cpp")
        target_include_directories(bt2-entry-probe PRIVATE "${BT2_STARTUP_KERNEL_DIR}")
        target_compile_definitions(bt2-entry-probe PRIVATE BT2_STARTUP_KERNEL_PAYLOAD=1)
    endif()
    target_link_libraries(bt2-entry-probe PRIVATE bt2-ee-runtime)
    bt2_host_libraries(bt2-entry-probe PRIVATE winmm xinput hid setupapi)
    # Function addresses and line information for tools/perf/profile_report.py; the optimizations /DEBUG would turn off stay on.
    if(MSVC)
        target_link_options(bt2-entry-probe PRIVATE /MAP $<$<CONFIG:Release>:/DEBUG /OPT:REF /OPT:ICF>)
    endif()
    bt2_ee_target(bt2-entry-probe)
    if(BT2_GPU_GS)
        target_link_libraries(bt2-entry-probe PRIVATE bt2-gpu-gs)
        target_sources(bt2-entry-probe PRIVATE runtime/gs/gpu/in_between_frames.cpp runtime/gs/gpu/same_output.cpp) # Need VIF1/VU1 and the GS sink as well.
        target_compile_definitions(bt2-entry-probe PRIVATE BT2_GPU_GS=1)
    endif()
    target_compile_definitions(bt2-entry-probe PRIVATE PS2X_STRICT_RETURN_DIAGNOSTICS=1)
    # Build speed only: a full link of the 10,000 generated objects takes about a minute, so Release links
    # incrementally as Debug does (which rules out the linker's unreferenced-code and folding passes).
    if(MSVC)
        target_link_options(bt2-entry-probe PRIVATE $<$<CONFIG:Release>:/INCREMENTAL /OPT:NOREF /OPT:NOICF>)
    endif()
    # Build speed only: precompile the stable standard headers that every generated unit reaches through
    # ps2_runtime.h, and that the runtime itself uses. Project and generated headers (ps2_runtime.h, generated
    # declarations) change often and stay out of the PCH; unity builds are not used.
    target_precompile_headers(bt2-entry-probe PRIVATE
        <algorithm> <array> <bit> <cstdint> <cstdlib> <cstring> <functional> <iostream> <map> <memory>
        <optional> <set> <span> <stdexcept> <string> <unordered_map> <vector> <immintrin.h>)
endif()

if(BT2_BUILD_GENERATED_PROBE)
    add_executable(bt2-disc-sector-tests runtime/tests/disc_sector_tests.cpp)
    bt2_target_defaults(bt2-disc-sector-tests)
    add_test(NAME disc-sector-bounds COMMAND bt2-disc-sector-tests)
endif()

foreach(bt2_ee_runtime_target bt2-bootstrap-tests bt2-frame-save-tests bt2-run-ahead-tests bt2-generated-probe bt2-gs-command-tests bt2-post-sif-tests bt2-native-function-tests bt2-struggle-buttons-tests bt2-voice-lines-tests bt2-hud-widescreen-tests bt2-online-lock-on-tests bt2-kernel-handler-tests bt2-buffer-fill-tests bt2-timer-write-tests bt2-copy-handler-tests bt2-compare-bytes-tests bt2-rpc-bind-probe)
    if(TARGET ${bt2_ee_runtime_target})
        target_link_libraries(${bt2_ee_runtime_target} PRIVATE bt2-ee-runtime)
    endif()
endforeach()

# Build speed only: the probe build uses Ninja (docs/guides/BUILDING.md), which compiles in parallel by
# itself. A Visual Studio generator compiles a project's sources one at a time unless the compiler is
# asked to parallelize, so every MSVC target here also carries /MP.
get_property(bt2_all_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
foreach(bt2_target IN LISTS bt2_all_targets)
    get_target_property(bt2_target_type ${bt2_target} TYPE)
    if(bt2_target_type STREQUAL "EXECUTABLE")
        target_compile_options(${bt2_target} PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/MP>)
    endif()
endforeach()

# The entry probe's generated game code is its own object library, apart from the handwritten runtime:
# - it has its own small precompiled header (the standard headers ps2_runtime.h needs);
# - Debug compiles it optimized, as Release does, so the gate's Debug probe runs take a fraction of the
#   time (together with the hot runtime sources above). Other handwritten code keeps the full Debug
#   settings. Its runtime checks (/RTC1) cannot be combined with optimization, so they move from the
#   configuration's flags to each handwritten target.
string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
foreach(bt2_target IN LISTS bt2_all_targets)
    get_target_property(bt2_target_type ${bt2_target} TYPE)
    if(bt2_target_type STREQUAL "EXECUTABLE" OR bt2_target_type STREQUAL "STATIC_LIBRARY")
        target_compile_options(${bt2_target} PRIVATE $<$<AND:$<CONFIG:Debug>,$<CXX_COMPILER_ID:MSVC>>:/RTC1>)
    endif()
endforeach()
if(TARGET bt2-entry-probe)
    get_target_property(bt2_handwritten bt2-entry-probe SOURCES)
    set(bt2_generated ${bt2_handwritten})
    list(FILTER bt2_generated INCLUDE REGEX "/game/generated/")
    list(FILTER bt2_handwritten EXCLUDE REGEX "/game/generated/")
    set_property(TARGET bt2-entry-probe PROPERTY SOURCES ${bt2_handwritten})
    add_library(bt2-entry-generated OBJECT ${bt2_generated})
    target_compile_features(bt2-entry-generated PRIVATE cxx_std_20)
    target_compile_options(bt2-entry-generated PRIVATE ${BT2_COMPILE_OPTIONS} $<$<CXX_COMPILER_ID:MSVC>:/MP> $<$<CONFIG:Debug>:${BT2_DEBUG_OPTIMIZE}>)
    target_include_directories(bt2-entry-generated PRIVATE $<TARGET_PROPERTY:bt2-entry-probe,INCLUDE_DIRECTORIES>)
    target_compile_definitions(bt2-entry-generated PRIVATE $<TARGET_PROPERTY:bt2-entry-probe,COMPILE_DEFINITIONS>)
    target_precompile_headers(bt2-entry-generated PRIVATE <array> <bit> <cstdint> <cstring> <stdexcept> <immintrin.h>)
    target_link_libraries(bt2-entry-probe PRIVATE bt2-entry-generated)
endif()
