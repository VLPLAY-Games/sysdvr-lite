cmake_minimum_required(VERSION 3.16)
project(sysdvr_dock VERSION 2.1.2 LANGUAGES C)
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
target_compile_definitions(frame-tap-video PRIVATE HAVE_GL SYSDVR_VERSION="${PROJECT_VERSION}")
target_compile_options(frame-tap-video PRIVATE -Wno-unused-parameter)
target_link_libraries(frame-tap-video PRIVATE sft-protocol PkgConfig::USB PkgConfig::DISPLAY PkgConfig::ALSA Threads::Threads)

add_executable(sft-pcm-pending-test ${SFT}/tests/pcm_pending_test.c)
target_include_directories(sft-pcm-pending-test PRIVATE ${SFT}/src)
target_compile_options(sft-pcm-pending-test PRIVATE -UNDEBUG)
add_test(NAME sft-pcm-pending COMMAND sft-pcm-pending-test)

add_executable(dock-waiting ${SFT}/src/idle.c
  ${SFT}/src/sink_drm.c ${SFT}/src/sink_nv12.c ${SFT}/src/font.c ${SFT}/src/hdmi_audio.c
  ${SFT}/src/hdmi_warning.c ${SFT}/src/waiting_screen.c ${SFT}/src/ui_language.c
  ${SFT}/src/status_led.c ${SFT}/src/dock_notify.c)
target_include_directories(dock-waiting PRIVATE ${SFT}/src)
target_compile_definitions(dock-waiting PRIVATE HAVE_GL SYSDVR_VERSION="${PROJECT_VERSION}")
target_compile_options(dock-waiting PRIVATE -Wno-unused-parameter)
target_link_libraries(dock-waiting PRIVATE PkgConfig::DISPLAY Threads::Threads)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME dock-source-manager COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/source_manager_test.py)
add_test(NAME dock-video-analysis COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/video_analysis_test.py)

add_executable(sft-presenter-test ${SFT}/tests/presenter_test.c ${SFT}/src/sink_parallel.c)
target_include_directories(sft-presenter-test PRIVATE ${SFT}/src)
target_compile_definitions(sft-presenter-test PRIVATE SFT_PRESENTER_TEST)
target_compile_options(sft-presenter-test PRIVATE -UNDEBUG)
target_link_libraries(sft-presenter-test PRIVATE Threads::Threads)
add_test(NAME sft-presenter COMMAND sft-presenter-test)

add_executable(sft-audio-recovery-test ${SFT}/tests/audio_recovery_test.c ${SFT}/src/audio_alsa.c)
target_include_directories(sft-audio-recovery-test PRIVATE ${SFT}/src)
target_compile_options(sft-audio-recovery-test PRIVATE -UNDEBUG -Wno-unused-parameter)
target_link_libraries(sft-audio-recovery-test PRIVATE PkgConfig::ALSA)
foreach(symbol snd_pcm_open snd_pcm_set_params snd_pcm_writei snd_pcm_wait snd_pcm_recover snd_pcm_nonblock snd_pcm_drain snd_pcm_close)
  target_link_options(sft-audio-recovery-test PRIVATE "LINKER:--wrap=${symbol}")
endforeach()
add_test(NAME sft-audio-recovery COMMAND sft-audio-recovery-test)
add_test(NAME dock-deployment COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/deployment_test.py)

add_test(NAME dock-kernel-install COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/kernel_install_test.py)
add_test(NAME dock-frame-trace COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/frame_trace_test.py)

add_executable(sft-h264-bounds-test ${SFT}/tests/h264_bounds_test.c ${SFT}/src/h264_parse.c)
target_include_directories(sft-h264-bounds-test PRIVATE ${SFT}/src)
target_compile_options(sft-h264-bounds-test PRIVATE -UNDEBUG)
add_test(NAME sft-h264-bounds COMMAND sft-h264-bounds-test)

# Fault injection uses the real worker/submission functions, with unused
# hardware paths removed by section GC so tests need no attached console.
add_executable(sft-live-audio-test ${SFT}/tests/live_audio_test.c)
target_compile_options(sft-live-audio-test PRIVATE -UNDEBUG -Wno-unused-parameter -ffunction-sections -fdata-sections)
target_link_options(sft-live-audio-test PRIVATE "LINKER:--gc-sections")
target_link_libraries(sft-live-audio-test PRIVATE PkgConfig::USB Threads::Threads)
add_test(NAME sft-live-audio COMMAND sft-live-audio-test)
set_tests_properties(sft-live-audio PROPERTIES TIMEOUT 10)

add_executable(sft-drm-failure-test ${SFT}/tests/drm_failure_test.c)
target_compile_definitions(sft-drm-failure-test PRIVATE HAVE_GL SYSDVR_VERSION="${PROJECT_VERSION}")
target_compile_options(sft-drm-failure-test PRIVATE -UNDEBUG -Wno-unused-parameter -ffunction-sections -fdata-sections)
target_link_options(sft-drm-failure-test PRIVATE "LINKER:--gc-sections" "LINKER:--wrap=drmModeSetCrtc" "LINKER:--wrap=drmIsMaster" "LINKER:--wrap=drmModePageFlip")
target_link_libraries(sft-drm-failure-test PRIVATE PkgConfig::DISPLAY Threads::Threads)
add_test(NAME sft-drm-failure COMMAND sft-drm-failure-test)

add_executable(sft-cedrus-request-test ${SFT}/tests/cedrus_request_test.c)
target_compile_options(sft-cedrus-request-test PRIVATE -UNDEBUG -ffunction-sections -fdata-sections)
target_link_options(sft-cedrus-request-test PRIVATE "LINKER:--gc-sections" "LINKER:--wrap=poll" "LINKER:--wrap=ioctl")
add_test(NAME sft-cedrus-request COMMAND sft-cedrus-request-test)

add_executable(sft-ingress-test ${SFT}/tests/ingress_test.c)
target_compile_options(sft-ingress-test PRIVATE -UNDEBUG -Wno-unused-parameter -ffunction-sections -fdata-sections)
target_link_options(sft-ingress-test PRIVATE "LINKER:--gc-sections")
target_link_libraries(sft-ingress-test PRIVATE sft-protocol PkgConfig::USB Threads::Threads)
add_test(NAME sft-ingress COMMAND sft-ingress-test)
set_tests_properties(sft-ingress PROPERTIES TIMEOUT 5)

add_executable(sft-nv12-cache-test ${SFT}/tests/nv12_cache_test.c)
target_compile_options(sft-nv12-cache-test PRIVATE -UNDEBUG -ffunction-sections -fdata-sections)
target_link_options(sft-nv12-cache-test PRIVATE "LINKER:--gc-sections" "LINKER:--wrap=drmPrimeFDToHandle" "LINKER:--wrap=drmModeAddFB2" "LINKER:--wrap=drmIoctl" "LINKER:--wrap=drmModeRmFB" "LINKER:--wrap=drmModeAtomicCommit" "LINKER:--wrap=drmCrtcGetSequence")
target_link_libraries(sft-nv12-cache-test PRIVATE PkgConfig::DISPLAY)
add_test(NAME sft-nv12-cache COMMAND sft-nv12-cache-test)

add_test(NAME dock-kernel-download COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/kernel_download_test.py)
