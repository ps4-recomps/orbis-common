# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.18)
project(orbis_common LANGUAGES C CXX)

option(ORBIS_COMMON_BUILD_PAL_REDZONE "Build Zydis-based Win64 redzone protector" OFF)
option(ORBIS_COMMON_BUILD_VFS "Build VFS overlay and zlib DCX/BND4/PARAM64 library" ON)
option(ORBIS_COMMON_BUILD_PKG "Build PS4 fPKG extractor library" ON)
option(ORBIS_COMMON_PKG_USE_CNG "Use Windows CNG instead of OpenSSL for orbis_pkg on Windows" OFF)
option(ORBIS_COMMON_BUILD_VONLINE_CRYPTO "Build FRPG2 RSA/AES-CWC-128 Virtual Online crypto library" ON)
option(ORBIS_COMMON_BUILD_TESTS "Build standalone unit tests" OFF)

# ---- 1. PAL (Windows & macOS POSIX/VM glue; optional Zydis redzone on Windows) ----
add_library(orbis_pal STATIC
    pal/src/compat_win.c
    pal/src/compat_macos.c
)
target_include_directories(orbis_pal PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/pal/include
    ${CMAKE_CURRENT_SOURCE_DIR}/pal/include/orbis_pal
)
target_compile_features(orbis_pal PUBLIC c_std_11)
if(WIN32)
    target_link_libraries(orbis_pal PUBLIC bcrypt)
endif()

if(ORBIS_COMMON_BUILD_PAL_REDZONE AND WIN32)
    add_library(orbis_pal_redzone STATIC pal/src/redzone.c)
    target_include_directories(orbis_pal_redzone PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/pal/include
        ${CMAKE_CURRENT_SOURCE_DIR}/pal/include/orbis_pal
    )
    target_compile_features(orbis_pal_redzone PUBLIC c_std_11)
    target_link_libraries(orbis_pal_redzone PUBLIC Zydis)
endif()

# ---- 2. VFS + FromSoftware DCX / BND4 / PARAM64 ----
if(ORBIS_COMMON_BUILD_VFS)
    find_package(ZLIB REQUIRED)
    add_library(orbis_vfs STATIC
        vfs/src/runtime_vfs.c
        vfs/src/from_dcx.c
    )
    target_include_directories(orbis_vfs PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/vfs/include
        ${CMAKE_CURRENT_SOURCE_DIR}/vfs/include/orbis_vfs
    )
    target_compile_features(orbis_vfs PUBLIC c_std_11)
    target_link_libraries(orbis_vfs PUBLIC ZLIB::ZLIB)
    if(NOT ANDROID)
        target_link_libraries(orbis_vfs PUBLIC pthread)
    endif()
endif()

# ---- 3. PS4 fPKG Extractor ----
if(ORBIS_COMMON_BUILD_PKG)
    find_package(ZLIB REQUIRED)
    if(WIN32 AND ORBIS_COMMON_PKG_USE_CNG)
        set(_orbis_pkg_crypto pkg/src/crypto_win.cpp)
    else()
        find_package(OpenSSL REQUIRED)
        set(_orbis_pkg_crypto pkg/src/crypto_openssl.cpp)
    endif()
    add_library(orbis_pkg STATIC
        pkg/src/pkg_extract.cpp
        ${_orbis_pkg_crypto}
    )
    target_include_directories(orbis_pkg PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/pkg/include
        ${CMAKE_CURRENT_SOURCE_DIR}/pkg/include/orbis_pkg
    )
    target_compile_features(orbis_pkg PUBLIC cxx_std_20)
    target_link_libraries(orbis_pkg PUBLIC ZLIB::ZLIB)
    if(WIN32 AND ORBIS_COMMON_PKG_USE_CNG)
        target_link_libraries(orbis_pkg PUBLIC bcrypt)
    else()
        target_link_libraries(orbis_pkg PUBLIC OpenSSL::Crypto)
    endif()
endif()

# ---- 4. Virtual Online FRPG2 Transport Crypto (RSA-2048 OAEP/X9.31 + AES-CWC-128) ----
if(ORBIS_COMMON_BUILD_VONLINE_CRYPTO)
    add_library(orbis_vonline_crypto STATIC vonline/src/vonline_crypto.c)
    target_include_directories(orbis_vonline_crypto PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/vonline/include
        ${CMAKE_CURRENT_SOURCE_DIR}/vonline/include/orbis_vonline
    )
    target_compile_features(orbis_vonline_crypto PUBLIC c_std_11)
    if(WIN32)
        target_link_libraries(orbis_vonline_crypto PUBLIC bcrypt)
    endif()
endif()

# ---- 5. Unit Tests ----
if(ORBIS_COMMON_BUILD_TESTS)
    enable_testing()

    add_executable(test_orbis_pal tests/test_orbis_pal.c)
    target_link_libraries(test_orbis_pal PRIVATE orbis_pal)
    target_compile_options(test_orbis_pal PRIVATE -Wall -Wextra -Werror)
    add_test(NAME test_orbis_pal COMMAND test_orbis_pal)

    if(ORBIS_COMMON_BUILD_VFS)
        add_executable(test_orbis_vfs tests/test_orbis_vfs.c)
        target_link_libraries(test_orbis_vfs PRIVATE orbis_vfs)
        target_compile_options(test_orbis_vfs PRIVATE -Wall -Wextra -Werror)
        add_test(NAME test_orbis_vfs COMMAND test_orbis_vfs)
    endif()

    if(ORBIS_COMMON_BUILD_VONLINE_CRYPTO)
        add_executable(test_orbis_vonline_crypto tests/test_orbis_vonline_crypto.c)
        target_link_libraries(test_orbis_vonline_crypto PRIVATE orbis_vonline_crypto)
        target_compile_options(test_orbis_vonline_crypto PRIVATE -Wall -Wextra -Werror)
        add_test(NAME test_orbis_vonline_crypto COMMAND test_orbis_vonline_crypto)
    endif()
endif()
