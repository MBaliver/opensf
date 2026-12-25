cmake_minimum_required(VERSION 3.20)
project(opensf C)
if(WIN32)
  enable_language(RC)
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  add_compile_options(-Wall -Wextra -Wno-unused-parameter)
endif()

# Portable engine core: plain C, stdio only, no platform headers.
add_library(sfcore STATIC
  src/core/fs.c
  src/core/lz.c
  src/core/upd.c
  src/core/blit.c
  src/core/caf.c
  src/core/gnd.c
  src/core/obl.c
  src/core/geom.c
  src/core/nav.c
  src/core/walk.c
  src/core/voc.c
  src/core/aid.c
  src/core/mct.c
  src/core/ibn.c
  src/core/tbd.c
  src/core/sbox.c
  src/core/scs.c
  src/core/scr.c
  src/core/crt_rand.c
  src/core/combat.c
  src/core/missile.c
  src/core/mine.c
  src/core/spell.c
  src/core/partner.c
  src/core/partner_ai.c
  src/core/card.c
  src/core/sfcfg.c
  src/core/msk.c
  src/core/econ.c
  src/core/loot.c
  src/core/pstat.c
  src/core/ssv.c
  src/core/ssv_write.c
  src/core/osx.c
  src/core/newchar.c
  src/core/cam.c
  src/core/i18n.c
  src/core/ui_layout.c
  src/core/cfg.c
  src/core/map.c
  src/core/sfx.c
  src/core/netpkt.c
  src/core/netlink.c
  src/core/netsess.c
)
target_include_directories(sfcore PUBLIC src/core)
if(UNIX)
  target_link_libraries(sfcore PUBLIC m)
endif()

if(NINTENDO_3DS)
  # devkitPro: cmake -B build3ds -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/3DS.cmake
  add_executable(sf3ds src/platform/3ds/main.c)
  target_link_libraries(sf3ds sfcore)
  ctr_generate_smdh(sf3ds.smdh NAME "OpenSF" DESCRIPTION "ShadowFlare map viewer" AUTHOR "OpenSF")
  ctr_create_3dsx(sf3ds SMDH sf3ds.smdh)
  return()
endif()

enable_testing()
add_executable(net_test tests/net_test.c)
target_link_libraries(net_test sfcore)
add_test(NAME net_test COMMAND net_test)
add_executable(osx_test tests/osx_test.c)
target_link_libraries(osx_test sfcore)
add_test(NAME osx_test COMMAND osx_test WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(sfinfo tools/sfinfo.c)
target_link_libraries(sfinfo sfcore)
add_executable(sfsetscen tools/sfsetscen.c)
target_link_libraries(sfsetscen sfcore)

find_package(SDL3 CONFIG)
if(SDL3_FOUND)
  add_executable(sfview src/platform/sdl3/sfview.c)
  target_link_libraries(sfview sfcore SDL3::SDL3)
  add_executable(sfmap src/platform/sdl3/sfmap.c)
  target_link_libraries(sfmap sfcore SDL3::SDL3)
  add_executable(sfanim src/platform/sdl3/sfanim.c)
  target_link_libraries(sfanim sfcore SDL3::SDL3)
  add_executable(net_io_test tests/net_io_test.c src/platform/sdl3/net_io.c)
  target_include_directories(net_io_test PRIVATE src/platform/sdl3)
  target_link_libraries(net_io_test sfcore SDL3::SDL3)
  add_test(NAME net_io_test COMMAND net_io_test 12731)
  add_executable(sfplay
    src/platform/sdl3/sfplay.c
    src/platform/sdl3/play_audio.c
    src/platform/sdl3/play_world.c
    src/platform/sdl3/play_game.c
    src/platform/sdl3/play_ui.c
    src/platform/sdl3/play_keys.c
    src/platform/sdl3/play_pet.c
    src/platform/sdl3/play_par.c
    src/platform/sdl3/play_region.c src/platform/sdl3/play_stack.c
    src/platform/sdl3/play_input.c
    src/platform/sdl3/play_title.c
    src/platform/sdl3/play_select.c
    src/platform/sdl3/play_mode.c
    src/platform/sdl3/play_endgame.c
    src/platform/sdl3/play_scrtest.c
    src/platform/sdl3/play_replay.c
    src/platform/sdl3/net_io.c
    src/platform/sdl3/play_actor.c
    src/platform/sdl3/play_net.c
    src/platform/sdl3/play_netpage.c
    src/platform/sdl3/play_gamedir.c
  )
  target_link_libraries(sfplay sfcore SDL3::SDL3 $<$<PLATFORM_ID:Linux>:m>)
  if(WIN32)
    target_sources(sfplay PRIVATE src/platform/sdl3/sfplay.rc)
    set_target_properties(sfplay PROPERTIES WIN32_EXECUTABLE ON) # no console behind the game
    target_link_libraries(sfplay ws2_32)
    target_link_libraries(net_io_test ws2_32)
  endif()
  # writes opensf-extras.cfg in its own folder of the build tree, never the user's
  file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/extras_test)
  add_test(NAME extras_test COMMAND sfplay --test-extras WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/extras_test)
endif()
