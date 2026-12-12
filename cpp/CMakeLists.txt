# The core, built with CMake for every platform, all with the same C interface
# (include/Verdant.h):
#
#   the WebAssembly module (the page's):  cmake --preset wasm   && cmake --build --preset wasm
#   a native library:                     cmake --preset native && cmake --build --preset native
#   Android: cmake -S cpp -B build -DCMAKE_TOOLCHAIN_FILE=$NDK/build/cmake/android.toolchain.cmake -DANDROID_ABI=arm64-v8a
#
# (CMakePresets.json; or cmake -S cpp -B <dir> with any generator and toolchain.) The
# module's toolchain is wasi-sdk (cmake/wasi-sdk.cmake fetches it). Third-party code is
# fetched, pinned by hash: V8's fdlibm (third_party/v8).
#
# Every build makes the same plant bit for bit: the maths is fdlibm's, and the code is
# compiled without contraction (a*b+c rounds twice) or fast maths. test/Native.mjs checks a
# native build's output against the module's.
cmake_minimum_required(VERSION 3.24)
project(verdant LANGUAGES C CXX)

include(FetchContent)

# Third-party: V8's fdlibm (src/base/ieee754.cc) and V8's licence, unchanged.
set(VERDANT_V8_TAG 12.4.254.21)  # the V8 of node 22, which the tools and hashes run on
FetchContent_Declare(v8_ieee754
  URL https://raw.githubusercontent.com/v8/v8/${VERDANT_V8_TAG}/src/base/ieee754.cc
  URL_HASH SHA256=da01a54955911cfc550117988de91516c6f1aac343af28142dce619b433a67fc
  DOWNLOAD_NO_EXTRACT TRUE)
FetchContent_Declare(v8_license
  URL https://raw.githubusercontent.com/v8/v8/${VERDANT_V8_TAG}/LICENSE
  URL_HASH SHA256=81680185f0cb339021e3b73714499264de72f33b17cfdb0c14f400de6d95cf0e
  DOWNLOAD_NO_EXTRACT TRUE)
FetchContent_MakeAvailable(v8_ieee754 v8_license)

# Generated sources: none are in the repository; every build makes them.
# GenerateParams.mjs: Params.hpp and ParamsPack.js, from the flat parameters' types and defaults.
# GenerateConstants.mjs: VerdantConstants.h, .js and .d.ts, from include/VerdantConstants.hpp.
# GeneratePresets.mjs: VerdantPresets.js, the test page's and the tools' presets, from presets/*.json.
# They go to cpp/build/generated, where the page and the type checks also read them.
find_program(VERDANT_NODE node REQUIRED)
set(VERDANT_GENERATED_DIR ${CMAKE_CURRENT_SOURCE_DIR}/build/generated CACHE PATH "Where the generated sources go")
set(_root ${CMAKE_CURRENT_SOURCE_DIR}/..)
add_custom_command(
  OUTPUT ${VERDANT_GENERATED_DIR}/src/Params.hpp ${VERDANT_GENERATED_DIR}/js/ParamsPack.js
  COMMAND ${VERDANT_NODE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/GenerateParams.mjs ${VERDANT_GENERATED_DIR}
  DEPENDS tools/GenerateParams.mjs ${_root}/src/VerdantFlatParams.d.ts ${_root}/src/VerdantParams.js
  COMMENT "Generating Params.hpp, ParamsPack.js" VERBATIM)
add_custom_command(
  OUTPUT ${VERDANT_GENERATED_DIR}/include/VerdantConstants.h ${VERDANT_GENERATED_DIR}/js/VerdantConstants.js
         ${VERDANT_GENERATED_DIR}/api/VerdantConstants.d.ts
  COMMAND ${VERDANT_NODE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/GenerateConstants.mjs ${VERDANT_GENERATED_DIR}
  DEPENDS tools/GenerateConstants.mjs include/VerdantConstants.hpp
  COMMENT "Generating VerdantConstants.h, .js, .d.ts" VERBATIM)
file(GLOB _presets CONFIGURE_DEPENDS ${_root}/presets/*.json)
add_custom_command(
  OUTPUT ${VERDANT_GENERATED_DIR}/js/VerdantPresets.js
  COMMAND ${VERDANT_NODE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/GeneratePresets.mjs ${VERDANT_GENERATED_DIR}
  DEPENDS tools/GeneratePresets.mjs ${_presets}
  COMMENT "Generating VerdantPresets.js" VERBATIM)
add_custom_target(verdant-generated DEPENDS
  ${VERDANT_GENERATED_DIR}/src/Params.hpp ${VERDANT_GENERATED_DIR}/js/ParamsPack.js ${VERDANT_GENERATED_DIR}/js/VerdantPresets.js
  ${VERDANT_GENERATED_DIR}/include/VerdantConstants.h ${VERDANT_GENERATED_DIR}/js/VerdantConstants.js
  ${VERDANT_GENERATED_DIR}/api/VerdantConstants.d.ts)

set(VERDANT_SOURCES
  src/PlantParams.cpp src/ParamsJson.cpp src/Support.cpp src/OrganMesh.cpp src/OrganSet.cpp
  src/Grower.cpp src/GrowerShed.cpp src/GrowerWood.cpp src/GrowerTubes.cpp src/GrowerWoodMesh.cpp
  src/GrowerFoliage.cpp src/GrowerFoliagePass.cpp src/GrowerReproduction.cpp src/GrowerCrop.cpp src/GrowerClusters.cpp
  src/Pack.cpp src/ClusterPool.cpp src/Form.cpp src/Core.cpp src/Fdlibm.cpp
  ${v8_ieee754_SOURCE_DIR}/ieee754.cc)

# The functions include/Verdant.h declares: what each library exports.
function(verdant_header_functions out)
  file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/include/Verdant.h declarations REGEX "Verdant[A-Za-z]+ *\\(")
  set(names "")
  foreach(declaration IN LISTS declarations)
    string(REGEX MATCH "(Verdant[A-Za-z]+) *\\(" _ "${declaration}")
    list(APPEND names ${CMAKE_MATCH_1})
  endforeach()
  set(${out} ${names} PARENT_SCOPE)
endfunction()

if(CMAKE_SYSTEM_NAME STREQUAL "WASI")
  # The WebAssembly module: a reactor (a library with no main), no start files, no libc++
  # library (headers only; src/platform/Wasm.cpp gives what they need), no imports but the
  # host's two hooks.
  option(VERDANT_WASM_SIMD "128-bit SIMD (every current browser; off for Safari before 16.4)" ON)
  set(VERDANT_WASM_OUT ${CMAKE_CURRENT_SOURCE_DIR}/build CACHE PATH "Where verdant-core.wasm goes (the page loads cpp/build/)")
  add_executable(verdant ${VERDANT_SOURCES} src/platform/Wasm.cpp)
  set_target_properties(verdant PROPERTIES OUTPUT_NAME verdant-core SUFFIX .wasm RUNTIME_OUTPUT_DIRECTORY ${VERDANT_WASM_OUT})
  target_compile_options(verdant PRIVATE -O2 $<$<BOOL:${VERDANT_WASM_SIMD}>:-msimd128>)
  verdant_header_functions(_functions)
  list(REMOVE_ITEM _functions VerdantSetHooks) # the module imports its hooks instead
  list(TRANSFORM _functions PREPEND "-Wl,--export=" OUTPUT_VARIABLE _exports)
  target_link_options(verdant PRIVATE -nostartfiles -nostdlib++ -mexec-model=reactor
    -Wl,--no-entry -Wl,--strip-all -Wl,--gc-sections -Wl,--export=__heap_base ${_exports})
  set_target_properties(verdant PROPERTIES LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/include/Verdant.h)
else()
  # A native library: Windows, Linux, Android, macOS; any architecture.
  option(VERDANT_SHARED "Build a shared library (else static)" ON)
  option(VERDANT_CHECK "Build verdant-check (test/Native.mjs runs it)" ON)
  if(VERDANT_SHARED)
    add_library(verdant SHARED ${VERDANT_SOURCES} src/platform/Native.cpp)
  else()
    add_library(verdant STATIC ${VERDANT_SOURCES} src/platform/Native.cpp)
  endif()
  set_target_properties(verdant PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()

add_dependencies(verdant verdant-generated)
target_include_directories(verdant
  PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include> $<BUILD_INTERFACE:${VERDANT_GENERATED_DIR}/include>
         $<INSTALL_INTERFACE:include>
  PRIVATE src ${VERDANT_GENERATED_DIR}/src third_party/v8)
target_compile_features(verdant PRIVATE cxx_std_20)
set_target_properties(verdant PROPERTIES CXX_EXTENSIONS OFF)

# Plain IEEE doubles: no contraction or fast maths, and SSE on 32-bit x86 (x87's extended
# precision would change the plant).
if(MSVC)
  target_compile_options(verdant PRIVATE /fp:precise /GR- /EHs-c- /permissive- /utf-8 /W3)
  target_compile_definitions(verdant PRIVATE _HAS_EXCEPTIONS=0 _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(verdant PRIVATE -ffp-contract=off -fno-fast-math -fno-exceptions -fno-rtti)
  if(CMAKE_SIZEOF_VOID_P EQUAL 4 AND CMAKE_SYSTEM_PROCESSOR MATCHES "86")
    target_compile_options(verdant PRIVATE -msse2 -mfpmath=sse)
  endif()
endif()
# warnings for our code; V8's file as V8 builds it
set_source_files_properties(${VERDANT_SOURCES} PROPERTIES COMPILE_OPTIONS
  "$<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall;-Wextra;-Wno-missing-field-initializers>")
set_source_files_properties(${v8_ieee754_SOURCE_DIR}/ieee754.cc PROPERTIES
  COMPILE_OPTIONS "" COMPILE_DEFINITIONS "V8_CC_MSVC=$<CXX_COMPILER_ID:MSVC>")

option(VERDANT_CLANG_TIDY "Run clang-tidy (cpp/.clang-tidy) on the core as it compiles" OFF)
if(VERDANT_CLANG_TIDY)
  find_program(VERDANT_CLANG_TIDY_PROGRAM NAMES clang-tidy-18 clang-tidy REQUIRED)
  set_target_properties(verdant PROPERTIES CXX_CLANG_TIDY ${VERDANT_CLANG_TIDY_PROGRAM})
  # V8's file keeps V8's style.
  set_source_files_properties(${v8_ieee754_SOURCE_DIR}/ieee754.cc PROPERTIES SKIP_LINTING ON)
endif()

# Versions format differently: the targets need the one the core is formatted with.
find_program(VERDANT_CLANG_FORMAT NAMES clang-format-18 clang-format)
if(VERDANT_CLANG_FORMAT)
  execute_process(COMMAND ${VERDANT_CLANG_FORMAT} --version OUTPUT_VARIABLE _clang_format_version)
  if(NOT _clang_format_version MATCHES "version 18\\.")
    message(STATUS "No format targets: ${VERDANT_CLANG_FORMAT} is not clang-format 18")
    unset(VERDANT_CLANG_FORMAT CACHE)
  endif()
endif()
if(VERDANT_CLANG_FORMAT)
  file(GLOB_RECURSE VERDANT_FORMATTED CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/*.hpp
    ${CMAKE_CURRENT_SOURCE_DIR}/include/*.h ${CMAKE_CURRENT_SOURCE_DIR}/include/*.hpp
    ${CMAKE_CURRENT_SOURCE_DIR}/test/*.c)
  add_custom_target(format COMMAND ${VERDANT_CLANG_FORMAT} -i ${VERDANT_FORMATTED} VERBATIM)
  add_custom_target(format-check COMMAND ${VERDANT_CLANG_FORMAT} --dry-run --Werror ${VERDANT_FORMATTED} VERBATIM)
endif()

if(NOT CMAKE_SYSTEM_NAME STREQUAL "WASI")
  # Exports: the C interface and nothing else.
  if(VERDANT_SHARED)
    if(WIN32)
      verdant_header_functions(_functions)
      list(JOIN _functions "\n  " _def)
      file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/verdant.def "EXPORTS\n  ${_def}\n")
      target_sources(verdant PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/verdant.def)
    elseif(APPLE)
      file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/verdant.exp "_Verdant*\n")
      target_link_options(verdant PRIVATE "LINKER:-exported_symbols_list,${CMAKE_CURRENT_BINARY_DIR}/verdant.exp")
    else()
      target_link_options(verdant PRIVATE "LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/exports.map")
      set_target_properties(verdant PROPERTIES LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/exports.map)
    endif()
  endif()

  if(VERDANT_CHECK)
    add_executable(verdant-check test/VerdantCheck.c)
    set_target_properties(verdant-check PROPERTIES LINKER_LANGUAGE CXX)
    target_link_libraries(verdant-check PRIVATE verdant)
  endif()

  install(TARGETS verdant ARCHIVE DESTINATION lib LIBRARY DESTINATION lib RUNTIME DESTINATION bin)
  install(FILES include/Verdant.h include/VerdantConstants.hpp ${VERDANT_GENERATED_DIR}/include/VerdantConstants.h DESTINATION include)
  install(FILES ${v8_license_SOURCE_DIR}/LICENSE DESTINATION share/doc/verdant RENAME LICENSE.v8)
endif()

