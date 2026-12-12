# verdant_generate(): the outputs of a definition file (*.vdef; docs/definitions.md), made by
# verdant-gen (cpp/tools/verdant-gen) as the build needs them. Each output starts with a
# comment naming its definition and saying not to modify it, and is left read-only.
#
#   verdant_generate(<target> DEFINITION <file.vdef>
#     [C <file.h>] [CPP <file.hpp>] [PARAM_LIST <file.inc>]
#     [TS <file.d.ts>] [JS <file.mjs>] [WORKER <file.mjs>] [JSON <file.json>]
#     [SCHEMA <file.schema.json>] [DEFAULTS <file.hpp>] [DEPENDS <file.vdef>...])
#
# A definition of records (a library's output) takes C, TS and JS: its structs and
# accessors, its TypeScript types, and readers of a block (a JavaScript module). One of
# functions (a library's interface) takes C, TS, JS (the module and the worker's client) and
# WORKER; DEPENDS names the definitions it imports. DEFAULTS: the parameters' defaults as
# JSON, in a C++ header.
#
# <target> is a custom target the outputs' users depend on. verdant-gen runs on the machine
# that builds: a native build builds it beside the core; a cross build (WebAssembly,
# Android, another architecture) builds it with the host's compiler, or uses
# VERDANT_GEN_EXECUTABLE when that names one.
include_guard(GLOBAL)

set(VERDANT_GEN_EXECUTABLE "" CACHE FILEPATH "A verdant-gen to use instead of building one")
get_filename_component(_verdant_gen_source ${CMAKE_CURRENT_LIST_DIR}/../tools/verdant-gen ABSOLUTE)
get_filename_component(_verdant_root ${CMAKE_CURRENT_LIST_DIR}/../.. ABSOLUTE)

if(VERDANT_GEN_EXECUTABLE)
  set(_verdant_gen ${VERDANT_GEN_EXECUTABLE})
  set(_verdant_gen_depends ${VERDANT_GEN_EXECUTABLE})
elseif(NOT CMAKE_CROSSCOMPILING)
  add_subdirectory(${_verdant_gen_source} ${CMAKE_BINARY_DIR}/verdant-gen)
  set(_verdant_gen $<TARGET_FILE:verdant-gen>)
  set(_verdant_gen_depends verdant-gen)
else()
  # a separate build for the host, with none of this build's toolchain
  include(ExternalProject)
  set(_host_dir ${CMAKE_BINARY_DIR}/verdant-gen-host)
  if(CMAKE_HOST_WIN32)
    set(_host_exe ${_host_dir}/bin/verdant-gen.exe)
  else()
    set(_host_exe ${_host_dir}/bin/verdant-gen)
  endif()
  ExternalProject_Add(verdant-gen-host
    SOURCE_DIR ${_verdant_gen_source}
    BINARY_DIR ${_host_dir}/build
    INSTALL_DIR ${_host_dir}
    CMAKE_ARGS -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=<INSTALL_DIR>
    BUILD_ALWAYS ON
    BUILD_BYPRODUCTS ${_host_exe}
    USES_TERMINAL_BUILD ON)
  set(_verdant_gen ${_host_exe})
  # (the target orders the build; the file reruns generation when the tool changes)
  set(_verdant_gen_depends verdant-gen-host ${_host_exe})
endif()
set(VERDANT_GEN ${_verdant_gen} CACHE INTERNAL "verdant-gen, as a command (a generator expression in a native build)")
set(VERDANT_GEN_DEPENDS ${_verdant_gen_depends} CACHE INTERNAL "What running verdant-gen depends on")

function(verdant_generate target)
  cmake_parse_arguments(PARSE_ARGV 1 GEN "" "DEFINITION;C;CPP;PARAM_LIST;TS;JS;WORKER;JSON;SCHEMA;DEFAULTS" "DEPENDS")
  if(NOT GEN_DEFINITION)
    message(FATAL_ERROR "verdant_generate(${target}): no DEFINITION")
  endif()
  get_filename_component(definition ${GEN_DEFINITION} ABSOLUTE)
  file(RELATIVE_PATH name ${_verdant_root} ${definition})
  set(arguments ${definition} --name ${name})
  set(outputs "")
  foreach(kind IN ITEMS C CPP PARAM_LIST TS JS WORKER JSON SCHEMA DEFAULTS)
    if(GEN_${kind})
      string(TOLOWER ${kind} option)
      string(REPLACE "_" "-" option ${option})
      list(APPEND arguments --${option} ${GEN_${kind}})
      list(APPEND outputs ${GEN_${kind}})
    endif()
  endforeach()
  if(NOT outputs)
    message(FATAL_ERROR "verdant_generate(${target}): no outputs")
  endif()
  # verdant-gen leaves an output whose text is unchanged alone, so what includes it is not
  # rebuilt: the stamp is what says the definition has been generated
  set(stamp ${CMAKE_CURRENT_BINARY_DIR}/${target}.stamp)
  add_custom_command(
    OUTPUT ${stamp}
    BYPRODUCTS ${outputs}
    COMMAND ${VERDANT_GEN} ${arguments}
    COMMAND ${CMAKE_COMMAND} -E touch ${stamp}
    DEPENDS ${definition} ${GEN_DEPENDS} ${VERDANT_GEN_DEPENDS}
    COMMENT "Generating from ${name}" VERBATIM)
  add_custom_target(${target} DEPENDS ${stamp})
endfunction()
