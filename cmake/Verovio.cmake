# Builds Verovio 6.5.0 as a static library. The upstream CMake project only
# produces the command-line tool unless it is building the Python module, so
# the library target is defined here from the same sources.

set(VEROVIO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/external/verovio")

if(NOT EXISTS "${VEROVIO_ROOT}/cmake/CMakeLists.txt")
    message(FATAL_ERROR "Verovio sources are missing. Clone tag version-6.5.0 into external/verovio.")
endif()

file(GLOB verovio_SRC "${VEROVIO_ROOT}/src/*.cpp")
file(GLOB libmei_dist_SRC "${VEROVIO_ROOT}/libmei/dist/*.cpp")
file(GLOB libmei_addons_SRC "${VEROVIO_ROOT}/libmei/addons/*.cpp")
file(GLOB hum_SRC "${VEROVIO_ROOT}/src/hum/*.cpp")
file(GLOB midi_SRC "${VEROVIO_ROOT}/external/midifile/src/*.cpp")
file(GLOB crc_SRC "${VEROVIO_ROOT}/external/crc/*.cpp")

add_library(verovio STATIC
    ${verovio_SRC}
    ${libmei_dist_SRC}
    ${libmei_addons_SRC}
    ${hum_SRC}
    ${crc_SRC}
    ${midi_SRC}
    "${VEROVIO_ROOT}/external/pugixml/src/pugixml.cpp"
    "${VEROVIO_ROOT}/external/harfbuzz/src/verovio-harfbuzz.cc"
    "${VEROVIO_ROOT}/external/woff2/src/verovio-woff2.cc"
    "${VEROVIO_ROOT}/external/brotli/c/verovio-brotli.c")

target_include_directories(verovio PUBLIC
    "${VEROVIO_ROOT}/include"
    "${VEROVIO_ROOT}/include/hum"
    "${VEROVIO_ROOT}/include/vrv"
    "${VEROVIO_ROOT}/libmei/dist"
    "${VEROVIO_ROOT}/libmei/addons"
    "${VEROVIO_ROOT}/external/crc"
    "${VEROVIO_ROOT}/external/json"
    "${VEROVIO_ROOT}/external/midifile/include"
    "${VEROVIO_ROOT}/external/miniz-cpp"
    "${VEROVIO_ROOT}/external/pugixml/src"
    "${VEROVIO_ROOT}/external/tuning-library/include"
    "${VEROVIO_ROOT}/external/harfbuzz/src"
    "${VEROVIO_ROOT}/external/woff2/include"
    "${VEROVIO_ROOT}/external/woff2/src"
    "${VEROVIO_ROOT}/external/brotli/c/include")

target_compile_definitions(verovio PRIVATE
    RESOURCE_DIR="${VEROVIO_ROOT}/data"
    BROTLI_STATIC
    NO_DARMS_SUPPORT
    NO_RUNTIME)

target_compile_features(verovio PUBLIC cxx_std_20)
set_target_properties(verovio PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON POSITION_INDEPENDENT_CODE ON)

set_source_files_properties("${VEROVIO_ROOT}/external/harfbuzz/src/verovio-harfbuzz.cc" PROPERTIES
    COMPILE_DEFINITIONS "HB_LEAN;HB_MINI;HB_OPTIMIZE_SIZE_MORE;HB_CONFIG_OVERRIDE_H=\"verovio-hb-config.h\""
    COMPILE_OPTIONS "-Os;-Wno-format-pedantic")
set_source_files_properties(
    "${VEROVIO_ROOT}/external/woff2/src/verovio-woff2.cc"
    "${VEROVIO_ROOT}/external/brotli/c/verovio-brotli.c"
    PROPERTIES COMPILE_OPTIONS "-Os")

if(APPLE)
    target_compile_options(verovio PRIVATE -ffunction-sections -fdata-sections)
endif()
