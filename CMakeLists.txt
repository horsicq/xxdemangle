cmake_minimum_required(VERSION 3.20)

project(xxdemangle VERSION 0.1.0
    DESCRIPTION "Pure C symbol demangling library" LANGUAGES C)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(_xxdemangle_top_level OFF)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    set(_xxdemangle_top_level ON)
endif()
option(BUILD_SHARED_LIBS "Build xxdemangle as a shared library" OFF)
option(XXDEMANGLE_BUILD_BOTH "Build static and shared library targets" OFF)
option(XXDEMANGLE_BUILD_TESTS "Build xxdemangle tests" ${_xxdemangle_top_level})
option(XXDEMANGLE_BUILD_CLI "Build the demangling command-line tool" ${_xxdemangle_top_level})
option(XXDEMANGLE_BUILD_PRIVATE_TESTS "Build local private corpus tests" ${_xxdemangle_top_level})

set(XXDEMANGLE_SOURCES
    src/xxdemangle.c
    src/xxdemangle_string.c
    src/xxdemangle_itanium.c
    src/xxdemangle_java.c
    src/xxdemangle_msvc.c
    src/xxdemangle_borland.c
    src/xxdemangle_watcom.c
    src/xxdemangle_rust.c
    src/xxdemangle_dlang.c
    src/xxdemangle_swift.c
    src/xxdemangle_legacy.c
    src/xxdemangle_gnu2.c
    src/xxdemangle_sun.c
    src/xxdemangle_objc.c
    src/xxdemangle_pascal.c
    src/xxdemangle_info.c
    src/xxdemangle_info_msvc.c
    src/xxdemangle_info_itanium.c
    src/xxdemangle_identifier.c
    src/xxdemangle_short.c
)

function(xxdemangle_configure_target target)
    target_sources(${target} PRIVATE
        ${XXDEMANGLE_SOURCES} src/xxdemangle_internal.h src/xxdemangle_info.h
        include/xxdemangle/xxdemangle.h)
    target_compile_features(${target} PUBLIC c_std_11)
    target_include_directories(${target} PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
    target_compile_definitions(${target} PRIVATE XXDEMANGLE_BUILDING_LIBRARY)
    set_target_properties(${target} PROPERTIES
        C_STANDARD 11 C_STANDARD_REQUIRED YES C_EXTENSIONS NO
        VERSION ${PROJECT_VERSION} SOVERSION ${PROJECT_VERSION_MAJOR})
    get_target_property(_type ${target} TYPE)
    if(_type STREQUAL "STATIC_LIBRARY")
        target_compile_definitions(${target} PUBLIC XXDEMANGLE_STATIC)
    endif()
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

add_library(xxdemangle)
add_library(xxdemangle::xxdemangle ALIAS xxdemangle)
xxdemangle_configure_target(xxdemangle)
set(_xxdemangle_targets xxdemangle)

if(XXDEMANGLE_BUILD_BOTH)
    if(BUILD_SHARED_LIBS)
        add_library(xxdemangle_static STATIC)
        set(_xxdemangle_extra xxdemangle_static)
    else()
        add_library(xxdemangle_shared SHARED)
        set(_xxdemangle_extra xxdemangle_shared)
    endif()
    xxdemangle_configure_target(${_xxdemangle_extra})
    add_library(xxdemangle::${_xxdemangle_extra} ALIAS ${_xxdemangle_extra})
    list(APPEND _xxdemangle_targets ${_xxdemangle_extra})
endif()

if(XXDEMANGLE_BUILD_CLI AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tools/xxdemangle_cli.c")
    add_executable(xxdemangle_cli tools/xxdemangle_cli.c)
    target_link_libraries(xxdemangle_cli PRIVATE xxdemangle::xxdemangle)
    install(TARGETS xxdemangle_cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

if(XXDEMANGLE_BUILD_TESTS AND IS_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/tests")
    enable_testing()
    foreach(_suite api legacy itanium microsoft languages robustness info short)
        add_executable(xxdemangle_test_${_suite} tests/test_${_suite}.c)
        target_link_libraries(xxdemangle_test_${_suite} PRIVATE xxdemangle::xxdemangle)
        add_test(NAME xxdemangle_${_suite} COMMAND xxdemangle_test_${_suite})
    endforeach()
    if(TARGET xxdemangle_cli)
        add_test(NAME xxdemangle_cli_io COMMAND "${CMAKE_COMMAND}"
            "-DCLI=$<TARGET_FILE:xxdemangle_cli>" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cli.cmake")
    endif()
endif()

if(XXDEMANGLE_BUILD_PRIVATE_TESTS AND IS_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/private_tests")
    enable_testing()
    add_subdirectory(private_tests)
endif()

install(TARGETS ${_xxdemangle_targets} EXPORT xxdemangleTargets
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(DIRECTORY include/xxdemangle DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(FILES LICENSE README.md DESTINATION ${CMAKE_INSTALL_DOCDIR})
install(FILES docs/BUILD.md DESTINATION ${CMAKE_INSTALL_DOCDIR}/docs)
install(EXPORT xxdemangleTargets NAMESPACE xxdemangle::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/xxdemangle)
configure_package_config_file(cmake/xxdemangleConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/xxdemangleConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/xxdemangle)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/xxdemangleConfigVersion.cmake"
    VERSION ${PROJECT_VERSION} COMPATIBILITY SameMajorVersion)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/xxdemangleConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/xxdemangleConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/xxdemangle)
