project(libasdf)

set(libasdf_sources
    compression/bzp2.c
    compression/compressor_registry.c
    compression/compression.c
    compression/lz4.c
    compression/zlib.c
    core/asdf.c
    core/datatype.c
    core/extension_metadata.c
    core/history_entry.c
    core/ndarray.c
    core/ndarray_convert.c
    core/software.c
    block.c
    context.c
    error.c
    emitter.c
    event.c
    extension_registry.c
    extension_util.c
    tag.c
    file.c
    info.c
    log.c
    parse_util.c
    parser.c
    stream.c
    time/time.c
    time/util.c
    util.c
    value.c
    value_util.c
    version.c
    yaml.c
)

# Generate an object library
# i.e. build the source code once, and reuse it elsewhere
add_library(libasdf_objs OBJECT ${libasdf_sources})
set_property(TARGET libasdf_objs PROPERTY POSITION_INDEPENDENT_CODE 1)

# Generate a shared library (always)
add_library(libasdf SHARED $<TARGET_OBJECTS:libasdf_objs>)

set(all_libraries
    ${FYAML_LIBRARIES}
    ${BZIP2_LIBRARIES}
    ${ZLIB_LIBRARIES}
    ${LZ4_LIBRARIES}
    ${STATGRAB_LIBRARIES}
    ${MD5_LIBRARIES}
)
list(REMOVE_DUPLICATES all_libraries)

target_link_libraries(libasdf PUBLIC
    stc
    ${all_libraries}
)

set(all_libdir
    ${BZIP2_LIBDIR}
    ${FYAML_LIBDIR}
    ${LZ4_LIBDIR}
    ${MD5_LIBDIR}
    ${STATGRAB_LIBDIR}
    ${ZLIB_LIBDIR}
)
list(REMOVE_DUPLICATES all_libdir)

target_link_directories(libasdf PUBLIC ${all_libdir})

target_include_directories(libasdf_objs PUBLIC
    ${CMAKE_SOURCE_DIR}/third_party/STC/include
    ${CMAKE_BINARY_DIR}/include
    ${CMAKE_CURRENT_BINARY_DIR}
)

set(all_includedir
    ${BZIP2_INCLUDEDIR}
    ${FYAML_INCLUDEDIR}
    ${LZ4_INCLUDEDIR}
    ${MD5_INCLUDEDIR}
    ${STATGRAB_INCLUDEDIR}
    ${ZLIB_INCLUDEDIR}
)
list(REMOVE_DUPLICATES all_includedir)

target_include_directories(libasdf_objs SYSTEM PRIVATE ${all_includedir})

set(all_cflags
    ${BZIP2_CFLAGS}
    ${FYAML_CFLAGS}
    ${LZ4_CFLAGS}
    ${STATGRAB_CFLAGS}
    ${ZLIB_CFLAGS}
)
list(REMOVE_DUPLICATES all_cflags)

target_compile_options(libasdf_objs PUBLIC ${all_cflags})

# Make __FILE__ names relative to source root
target_compile_options(libasdf_objs PRIVATE
    -fmacro-prefix-map=${CMAKE_SOURCE_DIR}/=
)

# OUTPUT_NAME avoids generating "liblibasdf".  VERSION and SOVERSION must
# match what libtool derives from -version-info in configure.ac.
set_target_properties(libasdf PROPERTIES
    VERSION ${PROJECT_LIBVERSION}
    SOVERSION ${PROJECT_SOVERSION}
    OUTPUT_NAME "asdf")

install(TARGETS libasdf
    DESTINATION ${CMAKE_INSTALL_LIBDIR}
)


# Optionally generate a static library
if(ENABLE_STATIC)
add_library(libasdf_static STATIC $<TARGET_OBJECTS:libasdf_objs>)
set_target_properties(libasdf_static ${PROJECT_NAME} PROPERTIES OUTPUT_NAME "asdf")
install(TARGETS libasdf_static
    DESTINATION ${CMAKE_INSTALL_LIBDIR}
)
endif()

# Generate CLI program
if(ENABLE_TOOL)
    project(asdf-cli)
    add_executable(asdf-cli main.c)
    target_link_libraries(asdf-cli PRIVATE libasdf stc ${ARGP_LIBRARIES})
    target_link_directories(asdf-cli PRIVATE ${ARGP_LIBDIR})
    target_include_directories(asdf-cli PRIVATE
        ${STC_DIR}/include
        ${CMAKE_BINARY_DIR}/include
        ${CMAKE_CURRENT_BINARY_DIR}
    )
    # Mark the third-party dependency include dirs as SYSTEM (as libasdf_objs
    # does above) so warnings from their headers are suppressed.  On macOS the
    # dependency include dirs can resolve to the SDK's usr/include, and adding
    # that as a plain -I (ahead of the sysroot) makes argp.h's <stdio.h> get
    # treated as a user header, flooding the build with annoying
    # -Wnullability-completeness warnings.
    target_include_directories(asdf-cli SYSTEM PRIVATE
        ${ARGP_INCLUDEDIR}
        ${all_includedir}
    )
    set_target_properties(asdf-cli ${PROJECT_NAME} PROPERTIES OUTPUT_NAME "asdf")
    install(TARGETS asdf-cli
        DESTINATION ${CMAKE_INSTALL_BINDIR}
    )
endif()

# Install the tool's man page.  It is generated from docs/usage/cli.rst with
# Sphinx but checked in (see that file) so that building/installing does not
# require Sphinx.
install(FILES ${CMAKE_SOURCE_DIR}/docs/man/asdf.1
    DESTINATION ${CMAKE_INSTALL_MANDIR}/man1
)


