# The core, built with CMake for every platform, all with the same C interface
# (Verdant.h, generated from api/Verdant.vdef):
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
# compiled without contraction (a*b+c rounds twice) or fast maths. The tests hold every
# build to the hashes recorded in test/golden.txt (verdant-check, run by ctest):
#
#   ctest --test-dir build/native -j 8          every preset, on this host
#   cmake --preset wasm -DVERDANT_CHECK=ON && cmake --build --preset wasm && ctest --test-dir build/wasm -j 8
#                                               the same from WebAssembly (needs wasmtime)
#   cmake --build build/native --target golden-record     record the hashes of a deliberate change
#
# Nothing but CMake and a C++20 compiler is needed: no script runs in the build.
cmake_minimum_required(VERSION 3.24)
project(verdant LANGUAGES C CXX)

include(FetchContent)

# Third-party: V8's fdlibm (src/base/ieee754.cc) and V8's licence, unchanged.
set(VERDANT_V8_TAG 12.4.254.21)  # the V8 of node 22: a JavaScript host's Math gives the same values
FetchContent_Declare(v8_ieee754
  URL https://raw.githubusercontent.com/v8/v8/${VERDANT_V8_TAG}/src/base/ieee754.cc
  URL_HASH SHA256=da01a54955911cfc550117988de91516c6f1aac343af28142dce619b433a67fc
  DOWNLOAD_NO_EXTRACT TRUE)
FetchContent_Declare(v8_license
  URL https://raw.githubusercontent.com/v8/v8/${VERDANT_V8_TAG}/LICENSE
  URL_HASH SHA256=81680185f0cb339021e3b73714499264de72f33b17cfdb0c14f400de6d95cf0e
  DOWNLOAD_NO_EXTRACT TRUE)
FetchContent_MakeAvailable(v8_ieee754 v8_license)

# Generated from the definition files in api/ (cpp/cmake/VerdantGenerate.cmake): the shared
# constants in C, C++, TypeScript and JSON; the parameters' table for the core, their
# TypeScript types and their JSON Schema. None are in the repository; every build makes
# them, in cpp/build/generated.
set(VERDANT_GENERATED_DIR ${CMAKE_CURRENT_SOURCE_DIR}/build/generated CACHE PATH "Where the generated sources go")
get_filename_component(_root ${CMAKE_CURRENT_SOURCE_DIR}/.. ABSOLUTE)
include(cmake/VerdantGenerate.cmake)
set(_gen ${VERDANT_GENERATED_DIR})
verdant_generate(verdant-constants DEFINITION ${_root}/api/VerdantConstants.vdef
  C ${_gen}/include/VerdantConstants.h CPP ${_gen}/include/VerdantConstants.hpp
  TS ${_gen}/api/VerdantConstants.d.ts JSON ${_gen}/api/VerdantConstants.json)
verdant_generate(verdant-params DEFINITION ${_root}/api/PlantParams.vdef
  CPP ${_gen}/src/ParamEnums.hpp PARAM_LIST ${_gen}/src/ParamList.inc DEFAULTS ${_gen}/src/ParamDefaults.hpp
  TS ${_gen}/api/PlantParams.d.ts SCHEMA ${_gen}/api/PlantParams.schema.json)
verdant_generate(verdant-output DEFINITION ${_root}/api/PlantOutput.vdef
  C ${_gen}/include/VerdantOutput.h TS ${_gen}/api/PlantOutput.d.ts JS ${_gen}/api/PlantOutput.mjs)
verdant_generate(verdant-api DEFINITION ${_root}/api/Verdant.vdef
  DEPENDS ${_root}/api/PlantOutput.vdef ${_root}/api/VerdantConstants.vdef
  C ${_gen}/include/Verdant.h TS ${_gen}/api/Verdant.d.ts JS ${_gen}/api/Verdant.mjs WORKER ${_gen}/api/VerdantWorker.mjs)
add_custom_target(verdant-generated DEPENDS verdant-constants verdant-params verdant-output verdant-api)

# The example plants (presets/index.json lists them in a page's order; it is not one).
file(GLOB _presets CONFIGURE_DEPENDS ${_root}/presets/*.json)
list(FILTER _presets EXCLUDE REGEX "/index\\.json$")

set(VERDANT_SOURCES
  src/PlantParams.cpp src/ParamsJson.cpp src/Support.cpp src/OrganMesh.cpp src/OrganSet.cpp
  src/Grower.cpp src/GrowerShed.cpp src/GrowerWood.cpp src/GrowerTubes.cpp src/GrowerWoodMesh.cpp
  src/GrowerFoliage.cpp src/GrowerFoliagePass.cpp src/GrowerReproduction.cpp src/GrowerCrop.cpp src/GrowerClusters.cpp
  src/Pack.cpp src/LitterMap.cpp src/LeafVeins.cpp src/LeafCards.cpp src/ReproductiveSurface.cpp src/BarkTexture.cpp src/ClusterPool.cpp src/Form.cpp src/Core.cpp src/Fdlibm.cpp
  ${v8_ieee754_SOURCE_DIR}/ieee754.cc)

# The functions Verdant.h declares (api/Verdant.vdef's, and those every interface has):
# what each library exports.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_root}/api/Verdant.vdef)
function(verdant_header_functions out)
  file(STRINGS ${_root}/api/Verdant.vdef declarations REGEX "^function [A-Za-z]+")
  set(names VerdantAlloc VerdantFree VerdantError VerdantOutputFree VerdantOutputPart VerdantSetEvents)
  foreach(declaration IN LISTS declarations)
    string(REGEX MATCH "^function ([A-Za-z]+)" _ "${declaration}")
    list(APPEND names Verdant${CMAKE_MATCH_1})
  endforeach()
  set(${out} ${names} PARENT_SCOPE)
endfunction()

# The package's version: the release's (its tag), compiled in for PlantCacheKey.version.
set(VERDANT_VERSION 0.0.0-local CACHE STRING "The package's version")
set_property(SOURCE src/Core.cpp APPEND PROPERTY COMPILE_DEFINITIONS "VERDANT_VERSION_TEXT=\"${VERDANT_VERSION}\"")

# What the core's sources are compiled with, in every target that holds them.
function(verdant_core_settings target)
  add_dependencies(${target} verdant-generated)
  target_include_directories(${target}
    PUBLIC $<BUILD_INTERFACE:${VERDANT_GENERATED_DIR}/include>
           $<INSTALL_INTERFACE:include>
    PRIVATE src ${VERDANT_GENERATED_DIR}/src third_party/v8)
  target_compile_features(${target} PRIVATE cxx_std_20)
  set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)

  # Plain IEEE doubles: no contraction or fast maths, and SSE on 32-bit x86 (x87's extended
  # precision would change the plant).
  if(MSVC)
    target_compile_options(${target} PRIVATE /fp:precise /GR- /EHs-c- /permissive- /utf-8 /W3)
    target_compile_definitions(${target} PRIVATE _HAS_EXCEPTIONS=0 _CRT_SECURE_NO_WARNINGS)
  else()
    target_compile_options(${target} PRIVATE -ffp-contract=off -fno-fast-math -fno-exceptions -fno-rtti)
    if(CMAKE_SIZEOF_VOID_P EQUAL 4 AND CMAKE_SYSTEM_PROCESSOR MATCHES "86")
      target_compile_options(${target} PRIVATE -msse2 -mfpmath=sse)
    endif()
  endif()
endfunction()

if(CMAKE_SYSTEM_NAME STREQUAL "WASI")
  # The WebAssembly module: a reactor (a library with no main), no start files, no libc++
  # library (headers only; src/platform/Wasm.cpp gives what they need), no imports but the
  # host's two hooks.
  option(VERDANT_WASM_SIMD "128-bit SIMD (every current browser; off for Safari before 16.4)" ON)
  set(VERDANT_WASM_OUT ${CMAKE_CURRENT_SOURCE_DIR}/build CACHE PATH "Where verdant-core.wasm goes (the page loads cpp/build/)")
  add_executable(verdant ${VERDANT_SOURCES} src/platform/Wasm.cpp)
  set_target_properties(verdant PROPERTIES OUTPUT_NAME verdant-core SUFFIX .wasm RUNTIME_OUTPUT_DIRECTORY ${VERDANT_WASM_OUT})
  verdant_header_functions(_functions)
  list(REMOVE_ITEM _functions VerdantSetEvents) # the module imports its events instead
  list(TRANSFORM _functions PREPEND "-Wl,--export=" OUTPUT_VARIABLE _exports)
  target_link_options(verdant PRIVATE -nostartfiles -nostdlib++ -mexec-model=reactor
    -Wl,--no-entry -Wl,--strip-all -Wl,--gc-sections -Wl,--export=__heap_base ${_exports})
  set_target_properties(verdant PROPERTIES LINK_DEPENDS ${_root}/api/Verdant.vdef)

  # verdant-check as a WASI program: the same sources and flags as the module, with a C
  # library's start files, to run the tests under a WebAssembly runtime.
  option(VERDANT_CHECK "Build verdant-check.wasm and its tests (ctest runs them with wasmtime)" OFF)
  if(VERDANT_CHECK)
    find_program(VERDANT_WASMTIME wasmtime)
    if(VERDANT_WASMTIME AND NOT CMAKE_CROSSCOMPILING_EMULATOR)
      set(CMAKE_CROSSCOMPILING_EMULATOR ${VERDANT_WASMTIME} --dir=${_root})
    endif()
    add_executable(verdant-check ${VERDANT_SOURCES} src/platform/Native.cpp test/VerdantCheck.c)
    set_target_properties(verdant-check PROPERTIES SUFFIX .wasm)
    target_compile_options(verdant-check PRIVATE -O2 $<$<BOOL:${VERDANT_WASM_SIMD}>:-msimd128>)
    verdant_core_settings(verdant-check)
  endif()
else()
  # A native library: Windows, Linux, Android, macOS; any architecture.
  option(VERDANT_SHARED "Build a shared library (else static)" ON)
  option(VERDANT_CHECK "Build verdant-check and its tests (ctest runs them)" ON)
  if(VERDANT_SHARED)
    add_library(verdant SHARED ${VERDANT_SOURCES} src/platform/Native.cpp)
  else()
    add_library(verdant STATIC ${VERDANT_SOURCES} src/platform/Native.cpp)
  endif()
  set_target_properties(verdant PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()

verdant_core_settings(verdant)
if(CMAKE_SYSTEM_NAME STREQUAL "WASI")
  target_compile_options(verdant PRIVATE -O2 $<$<BOOL:${VERDANT_WASM_SIMD}>:-msimd128>)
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
    ${CMAKE_CURRENT_SOURCE_DIR}/test/*.c ${CMAKE_CURRENT_SOURCE_DIR}/tools/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/tools/*.hpp)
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
    add_custom_target(golden-record
      COMMAND verdant-check --record ${CMAKE_CURRENT_SOURCE_DIR}/test/golden.txt ${_presets}
      COMMENT "Recording every preset's hashes in test/golden.txt" VERBATIM USES_TERMINAL)
  endif()

  install(TARGETS verdant ARCHIVE DESTINATION lib LIBRARY DESTINATION lib RUNTIME DESTINATION bin)
  install(FILES ${VERDANT_GENERATED_DIR}/include/Verdant.h ${VERDANT_GENERATED_DIR}/include/VerdantConstants.hpp ${VERDANT_GENERATED_DIR}/include/VerdantConstants.h ${VERDANT_GENERATED_DIR}/include/VerdantOutput.h DESTINATION include)
  install(FILES ${VERDANT_GENERATED_DIR}/api/Verdant.d.ts ${VERDANT_GENERATED_DIR}/api/Verdant.mjs ${VERDANT_GENERATED_DIR}/api/VerdantWorker.mjs ${VERDANT_GENERATED_DIR}/api/PlantParams.d.ts ${VERDANT_GENERATED_DIR}/api/PlantParams.schema.json
    ${VERDANT_GENERATED_DIR}/api/VerdantConstants.d.ts ${VERDANT_GENERATED_DIR}/api/PlantOutput.d.ts ${VERDANT_GENERATED_DIR}/api/PlantOutput.mjs DESTINATION share/doc/verdant)
  install(FILES ${v8_license_SOURCE_DIR}/LICENSE DESTINATION share/doc/verdant RENAME LICENSE.v8)
  install(DIRECTORY ${_root}/presets DESTINATION share/verdant)
else()
  # The release's package: the module, the types that document its input and output, the
  # C interface it exports and the example plants (cmake --build --preset wasm --target package-files).
  add_custom_target(package-files
    COMMAND ${CMAKE_COMMAND} -DROOT=${_root} -DGENERATED=${VERDANT_GENERATED_DIR} -DMODULE=$<TARGET_FILE:verdant>
            -DV8_LICENSE=${v8_license_SOURCE_DIR}/LICENSE -DVERSION=${VERDANT_VERSION} -DOUT=${VERDANT_WASM_OUT}/package
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/Package.cmake
    DEPENDS verdant verdant-generated
    COMMENT "Assembling the package in ${VERDANT_WASM_OUT}/package" VERBATIM)
endif()

# A test a preset: it grows to the hashes test/golden.txt records (its key without growing the
# same). One that every preset follows the parameters' definition (what their JSON Schema checks).
# And one that plants of different rooting, grown with their growing medium (a Block, whose top
# is the Surface's), end their roots in it: a tree, herbs, a taproot, a bulb, tubers, a rosette,
# a runner, water and mist, aerial and prop roots, a prostrate vine, a grass, a cactus and 0 g.
if(VERDANT_CHECK)
  enable_testing()
  add_test(NAME presets-follow-definition COMMAND ${VERDANT_GEN} ${_root}/api/PlantParams.vdef --name api/PlantParams.vdef --check ${_presets})
  foreach(_preset IN LISTS _presets)
    get_filename_component(_name ${_preset} NAME_WE)
    add_test(NAME ${_name} COMMAND verdant-check --golden ${CMAKE_CURRENT_SOURCE_DIR}/test/golden.txt ${_preset})
  endforeach()
  set(_rooting oak tomato carrot onion potato lettuce strawberry lotus orchid monstera banyan
      pumpkin wheat cactus orbital)
  list(TRANSFORM _rooting PREPEND ${_root}/presets/)
  list(TRANSFORM _rooting APPEND .json)
  add_test(NAME growing-medium COMMAND verdant-check --medium Block ${_rooting})
  # And one that the litter map agrees with the litter instances, of plants with twig clusters
  # and without, fallen fruit, needles, and none at 0 g.
  set(_litter apple hazel maple spruce walnut)
  list(TRANSFORM _litter PREPEND ${_root}/presets/)
  list(TRANSFORM _litter APPEND .json)
  add_test(NAME litter-map COMMAND verdant-check --litter-map ${_litter})
  # And one that a plant grows with every light set, each through every keyframe, at 1 g and 0 g.
  add_test(NAME every-light COMMAND verdant-check --lights ${_root}/presets/tomato.json)
  # And that a growing space (environment.bounds) holds a staked tomato, a sprawling vine and
  # a fern's fronds at every age, and each built-in support's shapes.
  add_test(NAME bounds COMMAND verdant-check --bounds ${_root}/presets/tomato.json ${_root}/presets/sweetpotato.json ${_root}/presets/fern.json)
  # And, in its own season, one of each kind of part that held a bound: a row of stems
  # (hedgerow), a mast and culms (agave, grass), tendrils (pumpkin, grape), spurs and clusters
  # (hazel, banyan, apple, rose), a sheathed crown (banana) and leaves on the bark (lemon).
  set(_bounded hedgerow agave grass pumpkin hazel banyan banana apple rose grape lemon)
  list(TRANSFORM _bounded PREPEND ${_root}/presets/)
  list(TRANSFORM _bounded APPEND .json)
  add_test(NAME bounds-season COMMAND verdant-check --bounds-season ${_bounded})
  # And that the organ meshes (HostOptions organsAsMesh) hold every organ set a preset records.
  foreach(_preset IN LISTS _presets)
    get_filename_component(_name ${_preset} NAME_WE)
    add_test(NAME organ-mesh-${_name} COMMAND verdant-check --organ-mesh ${_preset})
  endforeach()
  # And that the fruit hang on their stalks' ends and the stalks start on their stems.
  add_test(NAME fruit-stalks COMMAND verdant-check --fruit-stalks ${_root}/presets/tomato.json ${_root}/presets/grape.json ${_root}/presets/apple.json ${_root}/presets/rose.json)
  # And that no stalk bearing a flower or fruit is left bare when the flower falls unset.
  add_test(NAME stalk-ends COMMAND verdant-check --stalk-ends ${_root}/presets/tomato.json ${_root}/presets/grape.json ${_root}/presets/apple.json ${_root}/presets/rose.json)
  # And under the full crop: every part moved to its loaded state (loadOffset).
  add_test(NAME loaded-fruit-stalks COMMAND verdant-check --loaded-fruit-stalks ${_root}/presets/tomato.json ${_root}/presets/grape.json ${_root}/presets/apple.json)
  # And that an inflorescence's axis is one stalk, closed at its tip: a raceme's rachis (a
  # tomato's truss, a foxglove's and a bluebell's one with their scapes), a scorpioid cyme's, a
  # panicle's.
  set(_axes tomato foxglove bluebell borage grape)
  list(TRANSFORM _axes PREPEND ${_root}/presets/)
  list(TRANSFORM _axes APPEND .json)
  add_test(NAME inflorescence-axes COMMAND verdant-check --axes ${_axes})
  # And that a blade's first coarse level (HostOptions.bladeLod 1, a leaf template's lods[1])
  # keeps its margin's lobes and its area, every coarser level its area, and
  # PlantOutput.bladeFeatureDroppedM says what a level leaves out: a fern's lobed leaflets, swept
  # and plain lobed rosettes, lobed leaf templates, toothed leaflets, ruffled rosettes, a palm.
  set(_lobed fern dandelion radish acanthus rapeseed poppy strawberry lettuce kale palm)
  list(TRANSFORM _lobed PREPEND ${_root}/presets/)
  list(TRANSFORM _lobed APPEND .json)
  add_test(NAME blade-levels COMMAND verdant-check --blade-levels ${_lobed})
  # And that HostOptions.outlineToleranceM as a list gives each leaf and fruit template a full
  # level for each tolerance, each as that tolerance alone gives it and within it
  # (Template.lodDeviationM), its coarse levels after them as without the option.
  set(_outlined papaya tomato)
  list(TRANSFORM _outlined PREPEND ${_root}/presets/)
  list(TRANSFORM _outlined APPEND .json)
  add_test(NAME outline-levels COMMAND verdant-check --outline-levels ${_outlined})
  # And that leaves don't cut through each other: a tomato's and a potato's compound leaves.
  add_test(NAME leaf-crossings COMMAND verdant-check --leaf-crossings ${_root}/presets/tomato.json ${_root}/presets/potato.json)
endif()
