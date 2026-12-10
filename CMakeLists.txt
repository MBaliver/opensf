cmake_minimum_required(VERSION 3.20)
project(opensf C)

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
  src/core/nav.c
  src/core/voc.c
  src/core/aid.c
  src/core/mct.c
  src/core/ibn.c
  src/core/tbd.c
  src/core/sbox.c
  src/core/scs.c
  src/core/scr.c
  src/core/combat.c
  src/core/missile.c
  src/core/spell.c
  src/core/partner.c
  src/core/card.c
  src/core/econ.c
  src/core/loot.c
  src/core/pstat.c
  src/core/ssv.c
  src/core/ssv_write.c
  src/core/cam.c
  src/core/i18n.c
  src/core/ui_layout.c
  src/core/cfg.c
  src/core/map.c
)
target_include_directories(sfcore PUBLIC src/core)

add_executable(sfinfo tools/sfinfo.c)
target_link_libraries(sfinfo sfcore)

find_package(SDL3 CONFIG)
if(SDL3_FOUND)
  add_executable(sfview src/platform/sdl3/sfview.c)
  target_link_libraries(sfview sfcore SDL3::SDL3)
  add_executable(sfmap src/platform/sdl3/sfmap.c)
  target_link_libraries(sfmap sfcore SDL3::SDL3)
  add_executable(sfanim src/platform/sdl3/sfanim.c)
  target_link_libraries(sfanim sfcore SDL3::SDL3)
  add_executable(sfplay src/platform/sdl3/sfplay.c)
  target_link_libraries(sfplay sfcore SDL3::SDL3 $<$<PLATFORM_ID:Linux>:m>)
endif()
