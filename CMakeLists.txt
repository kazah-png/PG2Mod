cmake_minimum_required(VERSION 3.20)
project(PG2Mod CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
  add_compile_options(/O2 /W3 /MT)
endif()

# ---- external launcher ----
add_executable(PG2Mod src/launcher/PG2Mod.cpp)
target_link_libraries(PG2Mod PRIVATE user32 advapi32)

# ---- internal modules (dll) ----
foreach(mod pg2hack pg2sdk pg2sdk_reflect pg2dbg pg2mark)
  add_library(${mod} SHARED src/module/${mod}.cpp)
  target_link_libraries(${mod} PRIVATE advapi32)
  set_target_properties(${mod} PROPERTIES PREFIX "" SUFFIX ".dll")
endforeach()

# ---- external read-only analysis tools ----
foreach(tool pg2read pg2scan pg2meta pg2live pg2move pg2probe pg2walk)
  add_executable(${tool} src/tools/${tool}.cpp)
  target_link_libraries(${tool} PRIVATE psapi)
endforeach()

# ---- PE byte reader (plain C) ----
add_executable(pebytes src/tools/pebytes.c)
set_target_properties(pebytes PROPERTIES LINKER_LANGUAGE C)

# ---- offset probe (compiled against the generated v39 core header) ----
add_executable(offsetprobe src/sdk/offsetprobe.cpp)
