cmake_minimum_required(VERSION 3.21)

project(WaluhBox
    VERSION 1.0.0
    DESCRIPTION "WaluhBox - VirtualBox-style Desktop Manager for QEMU/WHPX on Windows using QMP"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network)

set(CORE_SOURCES
    src/core/VmConfig.h
    src/core/VmConfig.cpp
    src/core/WhpxChecker.h
    src/core/WhpxChecker.cpp
    src/core/QmpClient.h
    src/core/QmpClient.cpp
    src/core/VmInstance.h
    src/core/VmInstance.cpp
    src/core/VmManager.h
    src/core/VmManager.cpp
    src/core/VmVideoRecorder.h
    src/core/VmVideoRecorder.cpp
    src/core/VmImporter.h
    src/core/VmImporter.cpp
    src/core/NetworkHelper.h
    src/core/NetworkHelper.cpp
)

set(UI_SOURCES
    src/ui/Theme.h
    src/ui/WhpxWarningDialog.h
    src/ui/WhpxWarningDialog.cpp
    src/ui/NewVmDialog.h
    src/ui/NewVmDialog.cpp
    src/ui/ImportVmDialog.h
    src/ui/ImportVmDialog.cpp
    src/ui/VmSettingsDialog.h
    src/ui/VmSettingsDialog.cpp
    src/ui/PreferencesDialog.h
    src/ui/PreferencesDialog.cpp
    src/ui/QmpConsoleWidget.h
    src/ui/QmpConsoleWidget.cpp
    src/ui/VmPreviewWidget.h
    src/ui/VmPreviewWidget.cpp
    src/ui/VmConsoleWindow.h
    src/ui/VmConsoleWindow.cpp
    src/ui/MainWindow.h
    src/ui/MainWindow.cpp
)

set(APP_SOURCES
    src/main.cpp
    resources/resources.qrc
    ${CORE_SOURCES}
    ${UI_SOURCES}
)

if(WIN32)
    list(APPEND APP_SOURCES resources/app.rc)
    add_executable(WaluhBox WIN32 ${APP_SOURCES})
else()
    add_executable(WaluhBox ${APP_SOURCES})
endif()

target_include_directories(WaluhBox PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(WaluhBox PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
)

if(WIN32)
    target_link_libraries(WaluhBox PRIVATE
        shell32
        advapi32
        user32
        ole32
        iphlpapi
        ws2_32
        mfplat
        mfreadwrite
        mfuuid
    )
    target_compile_definitions(WaluhBox PRIVATE
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
    )
endif()

if(MSVC)
    target_compile_options(WaluhBox PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(WaluhBox PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Optional windeployqt post-build deployment on Windows
if(WIN32)
    find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${Qt6_DIR}/../../../bin")
    if(WINDEPLOYQT_EXECUTABLE)
        add_custom_command(TARGET WaluhBox POST_BUILD
            COMMAND "${WINDEPLOYQT_EXECUTABLE}"
                --no-translations
                --no-system-d3d-compiler
                --no-opengl-sw
                "$<TARGET_FILE:WaluhBox>"
            COMMENT "Deploying Qt6 runtime DLLs with windeployqt..."
        )
    endif()
endif()
