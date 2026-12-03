cmake_minimum_required(VERSION 3.20)
project(KanoAyuDiskEraser VERSION 1.1.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Use dynamic CRT (/MD) as required for WinPE dynamic library guidelines
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

if(MSVC)
    add_compile_options(/utf-8 /W3 /EHsc)
endif()

add_definitions(-DUNICODE -D_UNICODE)

set(SOURCES
    src/main.cpp
    src/Common.cpp
    src/DiskManager.cpp
    src/EraserEngine.cpp
    src/CertificateGen.cpp
    src/StampManager.cpp
    src/WinpeBuilder.cpp
    src/ConfigManager.cpp
    src/MainWindow.cpp
    src/app.rc
)

add_executable(KanoAyuDiskEraser WIN32 ${SOURCES})

target_link_libraries(KanoAyuDiskEraser PRIVATE
    comctl32
    shlwapi
    shell32
    ole32
    comdlg32
    advapi32
    setupapi
    bcrypt
)

# Prevent CMake from adding duplicate default manifests since app.rc embeds app.manifest
if(MSVC)
    set_target_properties(KanoAyuDiskEraser PROPERTIES
        LINK_FLAGS "/MANIFEST:NO"
    )
endif()
