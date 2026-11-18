# Builds the Rust neural core (native/dnox_df) with cargo and exposes it as the
# INTERFACE target `dnox_df`. On macOS every architecture listed in
# CMAKE_OSX_ARCHITECTURES is built and merged into one universal static library.

find_program (CARGO_EXECUTABLE cargo HINTS "$ENV{HOME}/.cargo/bin" "$ENV{USERPROFILE}/.cargo/bin" REQUIRED)

set (DNOX_RUST_DIR "${CMAKE_CURRENT_SOURCE_DIR}/native/dnox_df")
set (DNOX_CARGO_TARGET_DIR "${CMAKE_BINARY_DIR}/cargo")
file (GLOB DNOX_RUST_SOURCES "${DNOX_RUST_DIR}/src/*.rs")
set (DNOX_RUST_DEPENDS ${DNOX_RUST_SOURCES} "${DNOX_RUST_DIR}/Cargo.toml")

set (DNOX_CARGO_ENV "")
set (DNOX_TRIPLES "")

if (APPLE)
    set (_archs ${CMAKE_OSX_ARCHITECTURES})
    if (NOT _archs)
        set (_archs ${CMAKE_HOST_SYSTEM_PROCESSOR})
    endif ()
    foreach (_arch IN LISTS _archs)
        if (_arch STREQUAL "arm64" OR _arch STREQUAL "aarch64")
            list (APPEND DNOX_TRIPLES aarch64-apple-darwin)
        elseif (_arch STREQUAL "x86_64")
            list (APPEND DNOX_TRIPLES x86_64-apple-darwin)
        else ()
            message (FATAL_ERROR "Unsupported macOS architecture: ${_arch}")
        endif ()
    endforeach ()
    set (_deploy "${CMAKE_OSX_DEPLOYMENT_TARGET}")
    if (NOT _deploy)
        set (_deploy "10.15")
    endif ()
    list (APPEND DNOX_CARGO_ENV "MACOSX_DEPLOYMENT_TARGET=${_deploy}")
    set (_libname "libdnox_df.a")
elseif (WIN32)
    if (CMAKE_SYSTEM_PROCESSOR MATCHES "ARM64|aarch64" OR CMAKE_GENERATOR_PLATFORM STREQUAL "ARM64")
        list (APPEND DNOX_TRIPLES aarch64-pc-windows-msvc)
    else ()
        list (APPEND DNOX_TRIPLES x86_64-pc-windows-msvc)
    endif ()
    # static CRT, matching CMAKE_MSVC_RUNTIME_LIBRARY = MultiThreaded
    list (APPEND DNOX_CARGO_ENV "RUSTFLAGS=-Ctarget-feature=+crt-static")
    set (_libname "dnox_df.lib")
else ()
    execute_process (COMMAND rustc -vV OUTPUT_VARIABLE _rustc_vv)
    string (REGEX MATCH "host: ([^\n]+)" _m "${_rustc_vv}")
    list (APPEND DNOX_TRIPLES "${CMAKE_MATCH_1}")
    list (APPEND DNOX_CARGO_ENV "RUSTFLAGS=-Crelocation-model=pic")
    set (_libname "libdnox_df.a")
endif ()

set (_built_libs "")
foreach (_triple IN LISTS DNOX_TRIPLES)
    set (_out "${DNOX_CARGO_TARGET_DIR}/${_triple}/release/${_libname}")
    add_custom_command (
        OUTPUT "${_out}"
        COMMAND ${CMAKE_COMMAND} -E env ${DNOX_CARGO_ENV} "CARGO_TARGET_DIR=${DNOX_CARGO_TARGET_DIR}"
                "${CARGO_EXECUTABLE}" build --release --target ${_triple}
                --manifest-path "${DNOX_RUST_DIR}/Cargo.toml"
        DEPENDS ${DNOX_RUST_DEPENDS}
        WORKING_DIRECTORY "${DNOX_RUST_DIR}"
        COMMENT "Building Alpha D-NOX neural core (Rust, ${_triple})"
        USES_TERMINAL
        VERBATIM)
    list (APPEND _built_libs "${_out}")
endforeach ()

list (LENGTH _built_libs _n)
if (APPLE AND _n GREATER 1)
    set (DNOX_RUST_LIB "${DNOX_CARGO_TARGET_DIR}/universal/libdnox_df.a")
    add_custom_command (
        OUTPUT "${DNOX_RUST_LIB}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${DNOX_CARGO_TARGET_DIR}/universal"
        COMMAND lipo -create ${_built_libs} -output "${DNOX_RUST_LIB}"
        DEPENDS ${_built_libs}
        COMMENT "Creating universal neural core library"
        VERBATIM)
else ()
    list (GET _built_libs 0 DNOX_RUST_LIB)
endif ()

add_custom_target (dnox_df_build DEPENDS "${DNOX_RUST_LIB}")

add_library (dnox_df INTERFACE)
add_dependencies (dnox_df dnox_df_build)
target_include_directories (dnox_df INTERFACE "${DNOX_RUST_DIR}/include")
target_link_libraries (dnox_df INTERFACE "${DNOX_RUST_LIB}")

if (APPLE)
    target_link_libraries (dnox_df INTERFACE "-framework CoreFoundation" "-framework Security" iconv)
elseif (WIN32)
    target_link_libraries (dnox_df INTERFACE ws2_32 userenv bcrypt ntdll advapi32 kernel32
                                             synchronization ole32 oleaut32 shell32 dbghelp)
else ()
    target_link_libraries (dnox_df INTERFACE pthread dl m)
endif ()
