cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if("$ENV{VITASDK}" STREQUAL "")
    message(FATAL_ERROR "Set VITASDK to the VitaSDK installation path.")
  endif()
  set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE FILEPATH "VitaSDK toolchain")
endif()

project(btp_viewer C)
include("${VITASDK}/share/vita.cmake" REQUIRED)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
add_executable(btp_viewer main.c calendar.c journal_view.c legacy_view.c
  ../src/activity_stats.c ../src/session_journal.c)
target_include_directories(btp_viewer PRIVATE ../src)
target_compile_options(btp_viewer PRIVATE -Wall -Wextra -Werror)
target_link_libraries(btp_viewer PRIVATE vita2d ScePgf_stub SceGxm_stub
  SceDisplay_stub SceAppMgr_stub SceSysmodule_stub SceCommonDialog_stub
  SceCtrl_stub SceTouch_stub SceRtc_stub m)

# Reading the shared ux0:/data directory requires access outside the app sandbox.
vita_create_self(btp_viewer.self btp_viewer UNSAFE)
set(LIVEAREA "${CMAKE_CURRENT_SOURCE_DIR}/../app/sce_sys")
vita_create_vpk(BetterTrackPlugViewer.vpk BTPVIEW01 btp_viewer.self
  NAME "BetterTrackPlug Viewer" VERSION "01.00"
  FILE "${LIVEAREA}/icon0.png" sce_sys/icon0.png
  FILE "${LIVEAREA}/livearea/contents/bg.png" sce_sys/livearea/contents/bg.png
  FILE "${LIVEAREA}/livearea/contents/startup.png" sce_sys/livearea/contents/startup.png
  FILE "${LIVEAREA}/livearea/contents/template.xml" sce_sys/livearea/contents/template.xml)
