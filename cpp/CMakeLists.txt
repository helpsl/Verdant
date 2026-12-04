# The core as a native library (Windows, Linux, Android, macOS; any architecture the
# compiler targets), with the same C interface as the WebAssembly module (include/verdant.h).
# The WebAssembly module is build.sh's.
#
#   cmake -S cpp -B build && cmake --build build --config Release
#   Android: add -DCMAKE_TOOLCHAIN_FILE=$NDK/build/cmake/android.toolchain.cmake -DANDROID_ABI=arm64-v8a
#
# Every build makes the same plant bit for bit: the core carries its own maths
# (src/fdlibm.cpp) and is compiled without contraction (a*b+c rounds twice) or fast maths.
# test/native.mjs checks a native build's output against the module's.
cmake_minimum_required(VERSION 3.20)
project(verdant LANGUAGES C CXX)

option(VERDANT_SHARED "Build a shared library (else static)" ON)
option(VERDANT_CHECK "Build verdant-check (test/native.mjs runs it)" ON)

file(STRINGS sources.txt VERDANT_SOURCES REGEX "^[^#].+")
if(VERDANT_SHARED)
  add_library(verdant SHARED ${VERDANT_SOURCES} src/platform/native.cpp)
else()
  add_library(verdant STATIC ${VERDANT_SOURCES} src/platform/native.cpp)
endif()
target_include_directories(verdant PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include> $<INSTALL_INTERFACE:include>)
target_compile_features(verdant PRIVATE cxx_std_20)
set_target_properties(verdant PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)

# Floating point as the module has it: no contraction, no fast maths, SSE on 32-bit x86
# (x87's extended precision would change the plant).
if(MSVC)
  target_compile_options(verdant PRIVATE /fp:precise /GR- /EHs-c- /permissive- /utf-8 /W3)
  target_compile_definitions(verdant PRIVATE _HAS_EXCEPTIONS=0 _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(verdant PRIVATE -ffp-contract=off -fno-fast-math -fno-exceptions -fno-rtti
    -Wall -Wextra -Wno-missing-field-initializers)
  if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(i.86|x86)$" OR (CMAKE_SIZEOF_VOID_P EQUAL 4 AND CMAKE_SYSTEM_PROCESSOR MATCHES "86"))
    target_compile_options(verdant PRIVATE -msse2 -mfpmath=sse)
  endif()
endif()

# Exports: the C interface and nothing else.
if(VERDANT_SHARED)
  if(WIN32)
    # a .def from the header's function names
    file(STRINGS include/verdant.h VERDANT_DECLS REGEX "vd_[a-z_]+ *\\(")
    set(VERDANT_DEF "EXPORTS\n")
    foreach(line IN LISTS VERDANT_DECLS)
      string(REGEX MATCH "vd_[a-z_]+ *\\(" fn "${line}")
      string(REGEX REPLACE " *\\($" "" fn "${fn}")
      string(APPEND VERDANT_DEF "  ${fn}\n")
    endforeach()
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/verdant.def "${VERDANT_DEF}")
    target_sources(verdant PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/verdant.def)
  elseif(APPLE)
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/verdant.exp "_vd_*\n")
    target_link_options(verdant PRIVATE "LINKER:-exported_symbols_list,${CMAKE_CURRENT_BINARY_DIR}/verdant.exp")
  else()
    target_link_options(verdant PRIVATE "LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/exports.map")
    set_target_properties(verdant PROPERTIES LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/exports.map)
  endif()
endif()

if(VERDANT_CHECK)
  add_executable(verdant-check test/verdant_check.c)
  set_target_properties(verdant-check PROPERTIES LINKER_LANGUAGE CXX)
  target_link_libraries(verdant-check PRIVATE verdant)
endif()

install(TARGETS verdant ARCHIVE DESTINATION lib LIBRARY DESTINATION lib RUNTIME DESTINATION bin)
install(FILES include/verdant.h DESTINATION include)
