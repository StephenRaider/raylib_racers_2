# raylib's own shader works in "mediump", which on phones is half precision: a point 1000 m from the origin (the racing line) or
# 2000 pixels across (the menus) is then rounded to a metre or two pixels, and jitters. Work in full precision.
file(READ "${RL_GL}" T)
if(T MATCHES "precision mediump float;")
  string(REPLACE "precision mediump float; " "precision highp float;   " T "${T}")
  file(WRITE "${RL_GL}" "${T}")
endif()
if(T MATCHES "precision mediump float")
  message(FATAL_ERROR "raylib's default shader changed: look at patch_raylib.cmake again")
endif()
