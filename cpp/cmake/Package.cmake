# Assembles the release's package, for `npm pack`:
#
#   verdant-core.wasm          the module
#   Verdant.h, VerdantConstants.h, VerdantOutput.h   the C interface it exports
#   Verdant.mjs, Verdant.d.ts  the module's loader and the worker's client, the same functions
#   VerdantWorker.mjs          the worker
#   PlantOutput.d.ts, PlantOutput.mjs   the output's records, and readers of the blocks it returns
#   PlantParams.d.ts, PlantParams.schema.json   the parameters: their types and their JSON Schema
#   VerdantConstants.d.ts, VerdantConstants.json   the shared constants
#   presets/                   the example plants: index.json (their order) and one file each
#
#   cmake -DROOT=<repository> -DGENERATED=<dir> -DMODULE=<verdant-core.wasm> -DV8_LICENSE=<file>
#         -DVERSION=1.2.3 -DOUT=<dir> -P cmake/Package.cmake      (the package-files target runs it)
cmake_minimum_required(VERSION 3.24)

if(NOT VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+(-[A-Za-z0-9.]+)?$")
  message(FATAL_ERROR "The package's version is not 1.2.3: ${VERSION}")
endif()
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
file(COPY "${MODULE}" "${GENERATED}/include/Verdant.h" "${GENERATED}/include/VerdantConstants.h" "${GENERATED}/include/VerdantOutput.h"
  "${GENERATED}/api/PlantOutput.d.ts" "${GENERATED}/api/PlantOutput.mjs"
  "${GENERATED}/api/Verdant.d.ts" "${GENERATED}/api/Verdant.mjs" "${GENERATED}/api/VerdantWorker.mjs" "${GENERATED}/api/PlantParams.d.ts" "${GENERATED}/api/PlantParams.schema.json"
  "${GENERATED}/api/VerdantConstants.d.ts" "${GENERATED}/api/VerdantConstants.json"
  "${ROOT}/presets" "${ROOT}/LICENSE"
  DESTINATION "${OUT}")
file(COPY_FILE "${V8_LICENSE}" "${OUT}/LICENSE.v8")
configure_file("${CMAKE_CURRENT_LIST_DIR}/package.json.in" "${OUT}/package.json" @ONLY NEWLINE_STYLE LF)
configure_file("${CMAKE_CURRENT_LIST_DIR}/PackageReadme.md" "${OUT}/README.md" COPYONLY)
message(STATUS "@helpsl/verdant@${VERSION} in ${OUT}")
