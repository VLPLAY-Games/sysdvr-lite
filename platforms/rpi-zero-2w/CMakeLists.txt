cmake_minimum_required(VERSION 3.16)
project(sysdvr_rpi_zero_2w VERSION 2.1.0 LANGUAGES C)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(ROOT ${CMAKE_CURRENT_LIST_DIR}/../..)
set(SFT_DECODER_SOURCE ${CMAKE_CURRENT_LIST_DIR}/decoder_bcm2835.c)
# Separate entry point: the frozen Orange Pi / SysDVR build remains untouched.
add_subdirectory(${ROOT}/dock dock)
# Keep each libusb read within one usbfs URB on the Pi's DWC2 host.
foreach(client frame-tap-video frame-tap-probe)
  target_compile_definitions(${client} PRIVATE SFT_USB_READ_SIZE=16384)
endforeach()
target_compile_definitions(frame-tap-video PRIVATE SFT_STATEFUL_DECODER)
add_executable(sysdvr-lite
  ${ROOT}/src/main.c ${ROOT}/src/proto.c ${ROOT}/src/transport_usb.c
  ${ROOT}/src/transport_file.c ${ROOT}/src/queue.c ${ROOT}/src/decoder_null.c
  ${SFT_DECODER_SOURCE} ${ROOT}/src/h264_parse.c
  ${ROOT}/src/sink_file.c ${ROOT}/src/sink_null.c ${ROOT}/src/watchdog.c
  ${ROOT}/src/banner.c ${ROOT}/src/hdmi_audio.c ${ROOT}/src/ui_language.c
  ${ROOT}/src/audio_alsa.c ${ROOT}/src/sink_drm.c ${ROOT}/src/font.c
  ${ROOT}/src/hdmi_warning.c ${ROOT}/src/waiting_screen.c
  ${ROOT}/frame-tap/src/status_led.c)
target_compile_definitions(sysdvr-lite PRIVATE RPI_LEGACY HAVE_ALSA HAVE_DRM HAVE_GL
  SYSDVR_VERSION="1.3.1-rpi-experimental" SYSDVR_GIT="")
target_compile_options(sysdvr-lite PRIVATE -Wall -Wextra -Wno-unused-parameter)
find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)
pkg_check_modules(RPI_DEPS REQUIRED IMPORTED_TARGET libusb-1.0 alsa libdrm egl glesv2 gbm)
target_link_libraries(sysdvr-lite PRIVATE PkgConfig::RPI_DEPS Threads::Threads)
install(TARGETS sysdvr-lite RUNTIME DESTINATION bin)
enable_testing()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME rpi-configuration COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/config_test.py)

add_test(NAME rpi-installer COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/installer_test.py)
