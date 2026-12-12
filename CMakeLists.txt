# Café Tin Heart: Closing Time — PS Vita port.
#   Vita:    cmake -S . -B build-vita -G Ninja -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake && cmake --build build-vita
#            -> build-vita/TinHeart.vpk
#   Desktop: cmake -S . -B build-desk -G Ninja && cmake --build build-desk
#            -> build-desk/tinheart_test (headless test build: Mesa GLES2, scripted input, PNG frames)
cmake_minimum_required(VERSION 3.16)
project(tinheart C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(SRC src/main.cpp src/scene.cpp src/render.cpp src/office.cpp src/ui.cpp src/cast.cpp src/cast_render.cpp src/ai.cpp src/mover.cpp
  src/hud.cpp src/menu.cpp src/game.cpp src/save.cpp src/audio.cpp src/lore.cpp src/stb_impl.cpp src/game_menus.cpp src/memory.cpp src/walter.cpp src/progcache.cpp)
include_directories(third_party/stb)

# The version lives in version.txt (1.0.4): the title screen shows it, the VPK's app version is made from it
# (1.0.4 -> 01.04, 1.2.5 -> 01.25) and the GitHub workflow names its release after it.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/version.txt")
file(READ "${CMAKE_SOURCE_DIR}/version.txt" TINHEART_VERSION)
string(STRIP "${TINHEART_VERSION}" TINHEART_VERSION)
if(NOT TINHEART_VERSION MATCHES "^([0-9]+)\\.([0-9])\\.([0-9])$")
  message(FATAL_ERROR "version.txt should hold a version like 1.0.4 (one digit for the second and third numbers), not '${TINHEART_VERSION}'")
endif()
set(TINHEART_APP_MAJOR "${CMAKE_MATCH_1}")
if(TINHEART_APP_MAJOR LESS 10)
  set(TINHEART_APP_MAJOR "0${TINHEART_APP_MAJOR}")
endif()
set(TINHEART_APP_VERSION "${TINHEART_APP_MAJOR}.${CMAKE_MATCH_2}${CMAKE_MATCH_3}")
# Where the source is published; the licences screen links it (the GitHub workflow passes the repository's address).
set(TINHEART_SOURCE_URL "" CACHE STRING "Address of this game's published source code, shown on the licences screen")
add_compile_definitions(TINHEART_VERSION="${TINHEART_VERSION}" TINHEART_SOURCE_URL="${TINHEART_SOURCE_URL}")
message(STATUS "Cafe Tin Heart ${TINHEART_VERSION} (app version ${TINHEART_APP_VERSION})")

if(VITA)
  include("${VITASDK}/share/vita.cmake" REQUIRED)
  set(VITA_APP_NAME "Cafe Tin Heart")
  set(VITA_TITLEID "TINH00001")
  set(VITA_VERSION "${TINHEART_APP_VERSION}")
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O2 -ffast-math -mcpu=cortex-a9 -mfpu=neon -Wall -Wno-unused-variable")
  add_executable(tinheart ${SRC} src/platform_vita.cpp)
  # room after the code for the SCE module info vita-elf-create appends (without it, a build whose code happens to end
  # just under a 64 KiB boundary fails with "segment 1 overlaps")
  target_link_options(tinheart PRIVATE "-Wl,--defsym,__sce_headroom=0x1000")
  target_link_libraries(tinheart vitaGL vitashark SceShaccCgExt mathneon taihen_stub SceShaccCg_stub SceKernelDmacMgr_stub
    SceGxm_stub SceDisplay_stub SceCommonDialog_stub SceAppMgr_stub SceAppUtil_stub SceIme_stub SceSysmodule_stub
    SceCtrl_stub SceTouch_stub SceAudio_stub ScePower_stub SceRtc_stub stdc++ pthread m c)
  vita_create_self(eboot.bin tinheart UNSAFE)
  vita_create_vpk(TinHeart.vpk ${VITA_TITLEID} eboot.bin
    VERSION ${VITA_VERSION}
    NAME ${VITA_APP_NAME}
    FILE assets/scene.tch assets/scene.tch
    FILE assets/vt323.fnt assets/vt323.fnt
    FILE assets/cast.tcc assets/cast.tcc
    FILE assets/crt.bin assets/crt.bin
    FILE assets/voicemail.txt assets/voicemail.txt
    FILE assets/lore.txt assets/lore.txt
    FILE assets/licenses.txt assets/licenses.txt
    FILE assets/controls.png assets/controls.png
    FILE LICENSES/LGPL-3.0.txt licenses/LGPL-3.0.txt
    FILE LICENSES/GPL-3.0.txt licenses/GPL-3.0.txt
    FILE LICENSES/LGPL-2.1.txt licenses/LGPL-2.1.txt
    FILE assets/voice/night1.ogg assets/voice/night1.ogg
    FILE assets/voice/night2.ogg assets/voice/night2.ogg
    FILE assets/voice/night3.ogg assets/voice/night3.ogg
    FILE assets/voice/night4.ogg assets/voice/night4.ogg
    FILE assets/voice/night5.ogg assets/voice/night5.ogg
    FILE assets/voice/night6.ogg assets/voice/night6.ogg
    FILE assets/voice/epilogue.ogg assets/voice/epilogue.ogg
    FILE assets/voice/walter.ogg assets/voice/walter.ogg
    FILE assets/cards/clip_0.png assets/cards/clip_0.png
    FILE assets/cards/clip_1.png assets/cards/clip_1.png
    FILE assets/cards/clip_2.png assets/cards/clip_2.png
    FILE assets/cards/clip_3.png assets/cards/clip_3.png
    FILE assets/cards/clip_4.png assets/cards/clip_4.png
    FILE assets/cards/clip_5.png assets/cards/clip_5.png
    FILE assets/cards/clip_6.png assets/cards/clip_6.png
    FILE assets/cards/clip_7.png assets/cards/clip_7.png
    FILE assets/cards/clip_8.png assets/cards/clip_8.png
    FILE assets/cards/clip_9.png assets/cards/clip_9.png
    FILE assets/cards/clip_10.png assets/cards/clip_10.png
    FILE assets/cards/clip_11.png assets/cards/clip_11.png
    FILE assets/cards/clip_12.png assets/cards/clip_12.png
    FILE assets/cards/heart.png assets/cards/heart.png
    FILE sce_sys/icon0.png sce_sys/icon0.png
    FILE sce_sys/livearea/contents/bg.png sce_sys/livearea/contents/bg.png
    FILE sce_sys/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
    FILE sce_sys/livearea/contents/template.xml sce_sys/livearea/contents/template.xml)
else()
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O2 -g -Wall")
  add_executable(tinheart_test ${SRC} src/platform_desktop.cpp)
  target_link_libraries(tinheart_test EGL GLESv2 m pthread)
endif()
