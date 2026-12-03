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
add_library(pg2hack SHARED src/module/pg2hack.cpp)
target_link_libraries(pg2hack PRIVATE advapi32)
set_target_properties(pg2hack PROPERTIES PREFIX "" SUFFIX ".dll")

add_library(pg2sdk SHARED src/module/pg2sdk.cpp)
target_link_libraries(pg2sdk PRIVATE advapi32)
set_target_properties(pg2sdk PROPERTIES PREFIX "" SUFFIX ".dll")

# ---- external probes ----
foreach(tool pg2read pg2scan pg2meta pg2live pg2move)
  add_executable(${tool} src/tools/${tool}.cpp)
  target_link_libraries(${tool} PRIVATE psapi)
endforeach()
