cmake_minimum_required(VERSION 3.16)
project(sysdvr_dock VERSION 2.0.0 LANGUAGES C)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra -Werror)
find_package(PkgConfig REQUIRED)
pkg_check_modules(USB REQUIRED IMPORTED_TARGET libusb-1.0)
set(SFT ${CMAKE_CURRENT_SOURCE_DIR}/../frame-tap)
add_library(sft-protocol STATIC ${SFT}/src/sft_proto.c)
target_include_directories(sft-protocol PUBLIC ${SFT}/src)
add_executable(sft-protocol-test ${SFT}/tests/protocol_test.c)
target_link_libraries(sft-protocol-test PRIVATE sft-protocol)
target_compile_options(sft-protocol-test PRIVATE -UNDEBUG)
add_executable(frame-tap-probe ${SFT}/src/probe.c)
target_link_libraries(frame-tap-probe PRIVATE sft-protocol PkgConfig::USB)
enable_testing()
add_test(NAME sft-protocol COMMAND sft-protocol-test)
# Diagnostic Cedrus path is independently adapted; no source from ../src is compiled.
add_executable(frame-tap-decode ${SFT}/src/decode_probe.c ${SFT}/src/decoder_cedrus.c ${SFT}/src/h264_parse.c)
target_link_libraries(frame-tap-decode PRIVATE sft-protocol)
target_compile_options(frame-tap-decode PRIVATE -Wno-unused-parameter)
pkg_check_modules(DISPLAY REQUIRED IMPORTED_TARGET libdrm egl glesv2 gbm)
pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)
find_package(Threads REQUIRED)
add_executable(frame-tap-video
  ${SFT}/src/live.c ${SFT}/src/sink_parallel.c ${SFT}/src/decoder_cedrus.c ${SFT}/src/h264_parse.c
  ${SFT}/src/sink_drm.c ${SFT}/src/sink_nv12.c ${SFT}/src/font.c ${SFT}/src/hdmi_audio.c
  ${SFT}/src/hdmi_warning.c ${SFT}/src/waiting_screen.c ${SFT}/src/ui_language.c
  ${SFT}/src/status_led.c ${SFT}/src/audio_alsa.c ${SFT}/src/dock_notify.c)
target_compile_definitions(frame-tap-video PRIVATE HAVE_GL SYSDVR_VERSION="2.0.0")
target_compile_options(frame-tap-video PRIVATE -Wno-unused-parameter)
target_link_libraries(frame-tap-video PRIVATE sft-protocol PkgConfig::USB PkgConfig::DISPLAY PkgConfig::ALSA Threads::Threads)

add_executable(sft-pcm-pending-test ${SFT}/tests/pcm_pending_test.c)
target_include_directories(sft-pcm-pending-test PRIVATE ${SFT}/src)
target_compile_options(sft-pcm-pending-test PRIVATE -UNDEBUG)
add_test(NAME sft-pcm-pending COMMAND sft-pcm-pending-test)

add_executable(dock-waiting ${SFT}/src/idle.c
  ${SFT}/src/sink_drm.c ${SFT}/src/sink_nv12.c ${SFT}/src/font.c ${SFT}/src/hdmi_audio.c
  ${SFT}/src/hdmi_warning.c ${SFT}/src/waiting_screen.c ${SFT}/src/ui_language.c
  ${SFT}/src/status_led.c)
target_include_directories(dock-waiting PRIVATE ${SFT}/src)
target_compile_definitions(dock-waiting PRIVATE HAVE_GL SYSDVR_VERSION="2.0.0")
target_compile_options(dock-waiting PRIVATE -Wno-unused-parameter)
target_link_libraries(dock-waiting PRIVATE PkgConfig::DISPLAY Threads::Threads)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME dock-source-manager COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/source_manager_test.py)

add_executable(sft-presenter-test ${SFT}/tests/presenter_test.c ${SFT}/src/sink_parallel.c)
target_include_directories(sft-presenter-test PRIVATE ${SFT}/src)
target_compile_definitions(sft-presenter-test PRIVATE SFT_PRESENTER_TEST)
target_compile_options(sft-presenter-test PRIVATE -UNDEBUG)
target_link_libraries(sft-presenter-test PRIVATE Threads::Threads)
add_test(NAME sft-presenter COMMAND sft-presenter-test)
