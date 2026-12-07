# 阶段 1.5 的一次性验证。和笔记视图分开，测完可以整目录丢掉。
# 两个乐谱库由这里拉取并编译，不链接 musebook_warnings。

include(FetchContent)

set(MUSEBOOK_LOMSE_CXX_STANDARD 20 CACHE STRING
    "只作用于 Lomse 目标的 C++ 标准。它自己的构建脚本写成 11；这里先改成 20，编不过再降。")

# 库的 option() 在第一次出现时就会定值，所以必须在 MakeAvailable 之前写进缓存。
set(LOMSE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(LOMSE_RUN_TESTS OFF CACHE BOOL "" FORCE)
set(LOMSE_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
set(LOMSE_DOWNLOAD_BRAVURA_FONT OFF CACHE BOOL "" FORCE)
set(LOMSE_BUILD_SHARED_LIB ON CACHE BOOL "" FORCE)
set(LOMSE_BUILD_STATIC_LIB OFF CACHE BOOL "" FORCE)

# 只留 MusicXML。Humdrum、ABC、PAE 这些导入器不参与这次验证，也明显拉长编译。
set(BUILD_AS_LIBRARY ON CACHE BOOL "" FORCE)
set(NO_DARMS_SUPPORT ON CACHE BOOL "" FORCE)
set(NO_PAE_SUPPORT ON CACHE BOOL "" FORCE)
set(NO_ABC_SUPPORT ON CACHE BOOL "" FORCE)
set(NO_GABC_SUPPORT ON CACHE BOOL "" FORCE)
set(NO_HUMDRUM_SUPPORT ON CACHE BOOL "" FORCE)
set(NO_MUSICXML_SUPPORT OFF CACHE BOOL "" FORCE)
set(NO_EDIT_SUPPORT OFF CACHE BOOL "" FORCE)
set(NO_RUNTIME ON CACHE BOOL "" FORCE)

FetchContent_Declare(lomse
    URL https://github.com/lenmus/lomse/archive/2067a01cd652a723e22746683d271b43f8d2ff38.tar.gz
    URL_HASH SHA256=d2dc6a78b1e3c33e4121e4b2e931e3390f0a44ffa1ea2456c35e2ee42c36d438
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

# 发布标签 version-6.4.1，提交 fbe8f4695ab0a123cb096e0cf92354b44f7a2fb8。
# 库的 CMakeLists 在 cmake/ 而不是仓库根目录。
FetchContent_Declare(verovio
    URL https://github.com/rism-digital/verovio/archive/refs/tags/version-6.4.1.tar.gz
    URL_HASH SHA256=401e555ab19825d6843f662c8d4e40a310f0f63f349461d24b685d6e32209fbc
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR cmake
)

FetchContent_MakeAvailable(lomse verovio)

# get_git_commit.sh 会从解压目录一直向上找到本仓库的 git，
# 于是版本串变成 musebook 的提交号。改成这次固定的 Verovio 提交。
file(WRITE "${verovio_SOURCE_DIR}/include/vrv/git_commit.h"
    "#define GIT_COMMIT \"-fbe8f46\"\n")

if(TARGET lomse-shared)
    set(MUSEBOOK_LOMSE_TARGET lomse-shared)
elseif(TARGET lomse)
    set(MUSEBOOK_LOMSE_TARGET lomse)
else()
    message(FATAL_ERROR "Lomse 没有生成 lomse-shared 或 lomse 目标")
endif()

set_target_properties(${MUSEBOOK_LOMSE_TARGET} PROPERTIES
    CXX_STANDARD ${MUSEBOOK_LOMSE_CXX_STANDARD}
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

find_package(Qt6 REQUIRED COMPONENTS Svg)
find_package(Freetype REQUIRED)
find_package(Threads REQUIRED)

qt_add_executable(musebook-score-probe
    src/main.cpp
    src/ProbeWindow.cpp
    src/LomseProbe.cpp
    src/VerovioProbe.cpp
)

target_compile_definitions(musebook-score-probe PRIVATE
    MUSEBOOK_VERSION="${CMAKE_PROJECT_VERSION}"
    "MUSEBOOK_PROBE_BUILD_TYPE=\"${CMAKE_BUILD_TYPE}\""
    "MUSEBOOK_LOMSE_CXX_STANDARD_TEXT=\"${MUSEBOOK_LOMSE_CXX_STANDARD}\""
    "MUSEBOOK_PROBE_SAMPLE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/samples\""
    "MUSEBOOK_LOMSE_FONTS_DIR=\"${lomse_SOURCE_DIR}/fonts\""
    "MUSEBOOK_VEROVIO_DATA_DIR=\"${verovio_SOURCE_DIR}/data\""
)

target_include_directories(musebook-score-probe PRIVATE
    ${lomse_SOURCE_DIR}/include
    ${lomse_SOURCE_DIR}/src/agg/include
    ${lomse_BINARY_DIR}
    ${verovio_SOURCE_DIR}/include
    ${verovio_SOURCE_DIR}/include/vrv
    ${verovio_SOURCE_DIR}/include/pugi
    ${verovio_SOURCE_DIR}/include/json
    ${verovio_SOURCE_DIR}/include/midi
    ${verovio_SOURCE_DIR}/include/crc
    ${verovio_SOURCE_DIR}/include/zip
    ${verovio_SOURCE_DIR}/include/hum
    ${verovio_SOURCE_DIR}/include/tuning-library
    ${verovio_SOURCE_DIR}/libmei/dist
    ${verovio_SOURCE_DIR}/libmei/addons
)

target_link_libraries(musebook-score-probe PRIVATE
    Qt6::Widgets
    Qt6::Svg
    ${MUSEBOOK_LOMSE_TARGET}
    verovio
    Freetype::Freetype
    Threads::Threads
    musebook_warnings
)

set_target_properties(musebook-score-probe PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
)
