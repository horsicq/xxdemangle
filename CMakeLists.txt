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
        get_property(_pic_set TARGET ${target} PROPERTY POSITION_INDEPENDENT_CODE SET)
        if(NOT _pic_set)
            set_property(TARGET ${target} PROPERTY POSITION_INDEPENDENT_CODE ON)
        endif()
        target_compile_definitions(${target} PUBLIC XXDEMANGLE_STATIC)
    elseif(_type STREQUAL "SHARED_LIBRARY")
        set_target_properties(${target} PROPERTIES C_VISIBILITY_PRESET hidden)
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
    get_target_property(_xxdemangle_cli_library_type xxdemangle TYPE)
    if(_xxdemangle_top_level AND _xxdemangle_cli_library_type STREQUAL "SHARED_LIBRARY" AND
       NOT DEFINED CMAKE_INSTALL_RPATH AND NOT CMAKE_SKIP_RPATH AND NOT CMAKE_SKIP_INSTALL_RPATH AND
       (CMAKE_SYSTEM_NAME STREQUAL "Linux" OR APPLE))
        set(_xxdemangle_cli_relative_dirs ON)
        foreach(_dir CMAKE_INSTALL_BINDIR CMAKE_INSTALL_LIBDIR)
            if(IS_ABSOLUTE "${${_dir}}" OR "${${_dir}}" MATCHES "(^|/)\\.\\.(/|$)")
                set(_xxdemangle_cli_relative_dirs OFF)
            endif()
        endforeach()
        if(_xxdemangle_cli_relative_dirs)
            file(RELATIVE_PATH _xxdemangle_cli_libdir "${CMAKE_INSTALL_FULL_BINDIR}" "${CMAKE_INSTALL_FULL_LIBDIR}")
            if(APPLE)
                set_property(TARGET xxdemangle_cli PROPERTY INSTALL_RPATH "@loader_path/${_xxdemangle_cli_libdir}")
            else()
                set_property(TARGET xxdemangle_cli PROPERTY INSTALL_RPATH "$ORIGIN/${_xxdemangle_cli_libdir}")
            endif()
        endif()
    endif()
    install(TARGETS xxdemangle_cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

if(XXDEMANGLE_BUILD_TESTS AND IS_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/tests")
    enable_testing()
    foreach(_suite api legacy itanium microsoft languages robustness info reference_cv identifier short)
        add_executable(xxdemangle_test_${_suite} tests/test_${_suite}.c)
        target_link_libraries(xxdemangle_test_${_suite} PRIVATE xxdemangle::xxdemangle)
        add_test(NAME xxdemangle_${_suite} COMMAND xxdemangle_test_${_suite})
    endforeach()
    add_test(NAME xxdemangle_static_pic COMMAND "${CMAKE_COMMAND}"
        "-DBINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}" "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DGENERATOR=${CMAKE_GENERATOR}" "-DPLATFORM=${CMAKE_GENERATOR_PLATFORM}" "-DTOOLSET=${CMAKE_GENERATOR_TOOLSET}"
        "-DCOMPILER=${CMAKE_C_COMPILER}" "-DTOOLCHAIN=${CMAKE_TOOLCHAIN_FILE}" "-DCONFIG=$<CONFIG>"
        "-DCROSSCOMPILING=${CMAKE_CROSSCOMPILING}" "-DCTEST=${CMAKE_CTEST_COMMAND}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_static_pic.cmake")
    set_tests_properties(xxdemangle_static_pic PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
    if(TARGET xxdemangle_cli)
        add_test(NAME xxdemangle_cli_io COMMAND "${CMAKE_COMMAND}"
            "-DCLI=$<TARGET_FILE:xxdemangle_cli>" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cli.cmake")
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR APPLE)
            add_test(NAME xxdemangle_runtime_install COMMAND "${CMAKE_COMMAND}"
                "-DBINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}" "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
                "-DGENERATOR=${CMAKE_GENERATOR}" "-DPLATFORM=${CMAKE_GENERATOR_PLATFORM}" "-DTOOLSET=${CMAKE_GENERATOR_TOOLSET}"
                "-DCOMPILER=${CMAKE_C_COMPILER}" "-DTOOLCHAIN=${CMAKE_TOOLCHAIN_FILE}" "-DCONFIG=$<CONFIG>"
                "-DSYSTEM=${CMAKE_SYSTEM_NAME}" "-DCROSSCOMPILING=${CMAKE_CROSSCOMPILING}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_runtime_install.cmake")
            set_tests_properties(xxdemangle_runtime_install PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
        endif()
    endif()
    set(_xxdemangle_relative_install ON)
    foreach(_dir CMAKE_INSTALL_BINDIR CMAKE_INSTALL_LIBDIR CMAKE_INSTALL_INCLUDEDIR CMAKE_INSTALL_DOCDIR)
        if(IS_ABSOLUTE "${${_dir}}" OR "${${_dir}}" MATCHES "(^|/)\\.\\.(/|$)")
            set(_xxdemangle_relative_install OFF)
        endif()
    endforeach()
    if(_xxdemangle_relative_install)
        add_test(NAME xxdemangle_package COMMAND "${CMAKE_COMMAND}"
            "-DBINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}" "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
            "-DGENERATOR=${CMAKE_GENERATOR}" "-DPLATFORM=${CMAKE_GENERATOR_PLATFORM}" "-DTOOLSET=${CMAKE_GENERATOR_TOOLSET}"
            "-DCOMPILER=${CMAKE_C_COMPILER}" "-DTOOLCHAIN=${CMAKE_TOOLCHAIN_FILE}" "-DCONFIG=$<CONFIG>"
            "-DLIBDIR=${CMAKE_INSTALL_LIBDIR}" "-DCROSSCOMPILING=${CMAKE_CROSSCOMPILING}"
            "-DCTEST=${CMAKE_CTEST_COMMAND}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_package.cmake")
        set_tests_properties(xxdemangle_package PROPERTIES TIMEOUT 120)
    endif()
    if(UNIX AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang" AND CMAKE_NM)
        foreach(_target IN LISTS _xxdemangle_targets)
            get_target_property(_type ${_target} TYPE)
            if(_type STREQUAL "SHARED_LIBRARY")
                add_test(NAME xxdemangle_exports_${_target} COMMAND "${CMAKE_COMMAND}"
                    "-DNM=${CMAKE_NM}" "-DAPPLE=${APPLE}" "-DLIBRARY=$<TARGET_FILE:${_target}>"
                    "-DHEADER=${CMAKE_CURRENT_SOURCE_DIR}/include/xxdemangle/xxdemangle.h"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_exports.cmake")
            endif()
        endforeach()
    endif()
    if(NOT CMAKE_CROSSCOMPILING)
        find_package(Python3 3.6 COMPONENTS Interpreter QUIET)
        if(Python3_Interpreter_FOUND)
            add_test(NAME xxdemangle_installed_docs COMMAND "${Python3_EXECUTABLE}" -I
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_installed_docs.py"
                "--source=${CMAKE_CURRENT_SOURCE_DIR}" "--work=${CMAKE_CURRENT_BINARY_DIR}/docs-test"
                "--cmake=${CMAKE_COMMAND}" "--compiler=${CMAKE_C_COMPILER}" "--generator=${CMAKE_GENERATOR}"
                "--config=$<CONFIG>" "--platform=${CMAKE_GENERATOR_PLATFORM}" "--toolset=${CMAKE_GENERATOR_TOOLSET}")
            set_tests_properties(xxdemangle_installed_docs PROPERTIES TIMEOUT 120)
        endif()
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
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DOCDIR})
configure_file(cmake/xxdemangleInstallReadme.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/xxdemangleInstallReadme.cmake" @ONLY)
install(SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/xxdemangleInstallReadme.cmake")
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
