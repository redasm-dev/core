cmake_minimum_required(VERSION 3.20)

project(redasm C)

include(GNUInstallDirs)

include(cmake/Dependencies.cmake)
setup_dependencies()

include(cmake/Network.cmake)
include(cmake/Version.cmake)
redasm_generate_version()

add_library(${PROJECT_NAME} SHARED)
add_library(redasm::redasm ALIAS ${PROJECT_NAME})

include(cmake/Compiler.cmake)
setup_compiler(${PROJECT_NAME})

target_sources(${PROJECT_NAME} 
    PRIVATE
        src/core/argdiscover.c
        src/core/autorename.c
        src/core/callgraph.c
        src/core/callconv.c
        src/core/context.c
        src/core/engine.c
        src/core/mapping.c
        src/core/registers.c
        src/core/segment.c
        src/core/settings.c
        src/core/state.c
        src/core/stringfinder.c
        src/core/symbol.c
        src/core/undefine.c
        src/core/worker.c
        src/db/db.c
        src/db/queries.c
        src/db/schema.c
        src/db/types.c
        src/db/schema.c
        src/function/chunk.c
        src/function/function.c
        src/function/graph.c
        src/graphing/ego.c
        src/graphing/graph.c
        src/graphing/layered.c
        src/graphing/radial.c
        src/io/buffer.c
        src/io/flags.c
        src/io/flagsbuffer.c
        src/io/reader.c
        src/io/zip.c
        src/kb/kb.c
        src/kb/schema.c
        src/plugins/builtin/loaders.c
        src/plugins/builtin/processors.c
        src/plugins/container/container.c
        src/plugins/container/model.c
        src/plugins/loader/loader.c
        src/plugins/loader/option.c
        src/plugins/loader/testresult.c
        src/plugins/processor/alu.c
        src/plugins/processor/instruction.c
        src/plugins/processor/processor.c
        src/plugins/analyzer.c
        src/plugins/command.c
        src/plugins/common.c
        src/plugins/module.c
        src/plugins/platform.c
        src/project/save.c
        src/project/load.c
        src/rdil/opcodes.c
        src/rdil/rdil.c
        src/rdil/renderer.c
        src/support/containers.c
        src/support/datum.c
        src/support/dynlib.c
        src/support/error.c
        src/support/hash/adler32.c
        src/support/hash/hash.c
        src/support/hash/murmur3.c
        src/support/hash/sha1.c
        src/support/lexer.c
        src/support/logging.c
        src/support/path.c
        src/support/scratch.c
        src/support/utils.c
        src/support/stringpool.c
        src/surface/graph.c
        src/surface/layout.c
        src/surface/items.c
        src/surface/path.c
        src/support/schema.c
        src/surface/renderer.c
        src/surface/row.c
        src/surface/state.c
        src/surface/surface.c
        src/types/def.c
        src/types/type.c
        src/allocator.c
        src/hooks.c
        src/redasm.c
        src/theme.c
        src/version.c

    PRIVATE # networking
        src/net/http/http.c
        src/net/socket/socket.c
        src/net/net.c
        $<$<BOOL:${REDASM_HAS_NETWORK}>:${REDASM_NETWORK_SOURCES}>
)

target_include_directories(${PROJECT_NAME}
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/include>
        $<INSTALL_INTERFACE:include>

    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(${PROJECT_NAME}
    PRIVATE
        SQLite3::SQLite3
        tomlc17
        miniz::miniz
        ${CMAKE_DL_LIBS}
        $<$<BOOL:${REDASM_HAS_NETWORK}>:${REDASM_NETWORK_LIBS}>
)

target_compile_definitions(${PROJECT_NAME}
    PRIVATE
        $<$<BOOL:${REDASM_HAS_NETWORK}>:RD_HAS_NETWORK>
)

install(
    TARGETS ${PROJECT_NAME}
    EXPORT ${PROJECT_NAME}Targets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(
    DIRECTORY include/redasm
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    FILES_MATCHING PATTERN "*.h"
    PATTERN "*.h.in" EXCLUDE
)

include(CMakePackageConfigHelpers)

configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/redasmConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/redasmConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/redasm
)

install(
    EXPORT ${PROJECT_NAME}Targets
    FILE redasmTargets.cmake
    NAMESPACE redasm::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/redasm
)

install(
    FILES 
        "${CMAKE_CURRENT_BINARY_DIR}/redasmConfig.cmake"
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/REDasmDepot.cmake"
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/REDasmUtils.cmake"
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CPM.cmake"

    DESTINATION 
        ${CMAKE_INSTALL_LIBDIR}/cmake/redasm
)

