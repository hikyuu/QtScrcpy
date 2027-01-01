# For VS2019 and Xcode 12+ support.
cmake_minimum_required(VERSION 3.19 FATAL_ERROR)

#
# Global config
#

# QC is "Qt CMake"
# https://www.kdab.com/wp-content/uploads/stories/QTVTC20-Using-Modern-CMake-Kevin-Funk.pdf

# QC Custom config
set(QC_PROJECT_NAME "QtScrcpy")
# Read version numbers from file
file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/appversion QC_FILE_VERSION)
set(QC_PROJECT_VERSION ${QC_FILE_VERSION})

# Project declare
project(${QC_PROJECT_NAME} VERSION ${QC_PROJECT_VERSION} LANGUAGES CXX)
message(STATUS "[${PROJECT_NAME}] Project ${PROJECT_NAME} ${PROJECT_VERSION}")

# QC define

# check arch
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(QC_CPU_ARCH x64)
else()
    set(QC_CPU_ARCH x86)
endif()
message(STATUS "[${PROJECT_NAME}] CPU_ARCH:${QC_CPU_ARCH}")

# CMake set
set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# default RelWithDebInfo
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
message(STATUS "[${PROJECT_NAME}] BUILD_TYPE:${CMAKE_BUILD_TYPE}")

# Compiler set
message(STATUS "[${PROJECT_NAME}] C++ compiler ID is: ${CMAKE_CXX_COMPILER_ID}")
if (MSVC)
    # FFmpeg cannot be compiled natively by MSVC version < 12.0 (2013)
    if(MSVC_VERSION LESS 1800)
        message(FATAL_ERROR "[${PROJECT_NAME}] ERROR: MSVC version is older than 12.0 (2013).")
    endif()

    message(STATUS "[${PROJECT_NAME}] Set Warnings as error")
    # warning level 3 and all warnings as errors
    add_compile_options(/W3 /WX /wd4566)

    # avoid warning C4819
    add_compile_options(-source-charset:utf-8)
    #add_compile_options(/utf-8)

    # ensure we use minimal "windows.h" lib without the crazy min max macros
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
    
    # disable SAFESEH - avoid "LNK2026: module unsafe"(Qt5.15&&vs2019)     
    add_link_options(/SAFESEH:NO)
endif()

if (NOT MSVC)
    message(STATUS "[${PROJECT_NAME}] Set warnings as error")
    # lots of warnings and all warnings as errors
    add_compile_options(-Wall -Wextra -pedantic -Werror)

    # disable some warning
    add_compile_options(-Wno-nested-anon-types -Wno-c++17-extensions -Wno-overloaded-virtual)
endif()

#
# Qt
#

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(QT NAMES Qt6 Qt5 COMPONENTS Widgets Network Multimedia REQUIRED)
find_package(Qt${QT_VERSION_MAJOR} COMPONENTS Widgets Network Multimedia REQUIRED)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(QT NAMES Qt6 Qt5 COMPONENTS X11Extras REQUIRED)
    find_package(Qt${QT_VERSION_MAJOR} COMPONENTS X11Extras REQUIRED)
endif()

message(STATUS "[${PROJECT_NAME}] Qt version is: ${QT_VERSION_MAJOR}.${QT_VERSION_MINOR}")

#
# Sources
#

# fontawesome
set(QC_FONTAWESOME_SOURCES
    fontawesome/iconhelper.h
    fontawesome/iconhelper.cpp
)
source_group(fontawesome FILES ${QC_FONTAWESOME_SOURCES})

# uibase
set(QC_UIBASE_SOURCES
    uibase/keepratiowidget.h
    uibase/keepratiowidget.cpp
    uibase/magneticwidget.h
    uibase/magneticwidget.cpp
)
source_group(uibase FILES ${QC_UIBASE_SOURCES})

# audio
set(QC_AUDIO_SOURCES
    audio/audiooutput.h
    audio/audiooutput.cpp
)
source_group(audio FILES ${QC_AUDIO_SOURCES})

# ui
set(QC_UI_SOURCES
    ui/toolform.h
    ui/toolform.cpp
    ui/toolform.ui
    ui/videoform.h
    ui/videoform.cpp
    ui/videoform.ui
    ui/videowindowcontroller.h
    ui/videowindowcontroller.cpp
    ui/videoactioncontroller.h
    ui/videoactioncontroller.cpp
    ui/deviceinputforwarder.h
    ui/deviceinputforwarder.cpp
    ui/keymapoverlaycontroller.h
    ui/keymapoverlaycontroller.cpp
    ui/maskwidget.h
    ui/maskwidget.cpp
    ui/keymaprenderer.h
    ui/keymaprenderer.cpp
    ui/keymapoverlaycolors.h
    ui/keymapdocument.h
    ui/keymapdocument.cpp
    ui/keycapturebutton.h
    ui/keycapturebutton.cpp
    ui/keymapeditor.h
    ui/keymapeditor.cpp
    ui/keymapeditorcanvas.h
    ui/keymapeditorcanvas.cpp
    ui/keymapeditorpanel.h
    ui/keymapeditorpanel.cpp
    ui/keymapeditorsession.h
    ui/keymapeditorsession.cpp
    ui/keymapeditorform.h
    ui/keymapeditorform.cpp
    ui/keymapeditorhandles.h
    ui/keymapeditorhandles.cpp
    ui/keymapeditorhit.h
    ui/keymapeditorhit.cpp
    ui/keymappanelgeometry.h
    ui/keymappanelgeometry.cpp
    ui/windowgeometry.h
    ui/windowgeometry.cpp
    ui/transportclassifier.h
    ui/transportclassifier.cpp
    ui/autoscriptcoordinator.h
    ui/autoscriptcoordinator.cpp
    ui/connectparams.h
    ui/connectparams.cpp
    ui/logbuffer.h
    ui/logbuffer.cpp
    ui/devicelistmodel.h
    ui/devicelistmodel.cpp
    ui/adbsequencer.h
    ui/adbsequencer.cpp
    ui/scriptpanel.h
    ui/scriptpanel.cpp
    ui/widgets/simplemodewidget.h
    ui/widgets/simplemodewidget.cpp
    ui/widgets/simplemodewidget.ui
    ui/widgets/startconfigwidget.h
    ui/widgets/startconfigwidget.cpp
    ui/widgets/startconfigwidget.ui
    ui/widgets/usbconnectwidget.h
    ui/widgets/usbconnectwidget.cpp
    ui/widgets/usbconnectwidget.ui
    ui/widgets/wirelesswidget.h
    ui/widgets/wirelesswidget.cpp
    ui/widgets/wirelesswidget.ui
    ui/theme.h
    ui/theme.cpp
    ui/dialog.cpp
    ui/dialog.h
    ui/dialog.ui
    render/qyuvopenglwidget.h
    render/qyuvopenglwidget.cpp
)
source_group(ui FILES ${QC_UI_SOURCES})

# group controller
set(QC_GROUP_CONTROLLER
    groupcontroller/groupcontroller.h
    groupcontroller/groupcontroller.cpp
)
source_group(groupcontroller FILES ${QC_GROUP_CONTROLLER})

# cli（内嵌在主程序里的本地 IPC 服务端）
set(QC_CLI_COMMON_SOURCES
    cli/clikeys.cpp
    cli/clicommandspec.cpp
    cli/cliparser.cpp
    cli/cliusage.cpp
)
set(QC_CLI_SOURCES
    cli/clidef.h
    cli/clicommands.h
    ${QC_CLI_COMMON_SOURCES}
    cli/cliseams.h
    cli/cliuiadapter.h
    cli/deviceruntime.h
    cli/deviceruntime.cpp
    cli/logbus.h
    cli/logbus.cpp
    cli/cliserver.h
    cli/cliserver.cpp
    cli/clicontroller.h
    cli/clicontroller.cpp
    cli/cliadapters.cpp
)
source_group(cli FILES ${QC_CLI_SOURCES})

# util
set(QC_UTIL_SOURCES
    util/config.h
    util/config.cpp
    util/mousetap/mousetap.h
    util/mousetap/mousetap.cpp
    util/history.cpp
    util/history.h
)
if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    set(QC_UTIL_SOURCES ${QC_UTIL_SOURCES} 
        util/mousetap/winmousetap.h
        util/mousetap/winmousetap.cpp
        util/winutils.h
        util/winutils.cpp
    )
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(QC_UTIL_SOURCES ${QC_UTIL_SOURCES} 
        util/mousetap/xmousetap.h
        util/mousetap/xmousetap.cpp
    )
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(QC_UTIL_SOURCES ${QC_UTIL_SOURCES} 
        util/mousetap/cocoamousetap.h
        util/mousetap/cocoamousetap.mm
        util/path.h
        util/path.mm
    )
endif()
source_group(util FILES ${QC_UTIL_SOURCES})

# qrc
set(QC_QRC_SOURCES "res/res.qrc")

# main
set(QC_MAIN_SOURCES
    main.cpp
    ${QC_QRC_SOURCES}
)

# plantform file
if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    # Define VERSION macros for .rc file
    add_compile_definitions(
        VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
        VERSION_MINOR=${PROJECT_VERSION_MINOR}
        VERSION_PATCH=${PROJECT_VERSION_PATCH}
        VERSION_RC_STR="${VERSION_MAJOR}.${VERSION_MINOR}.${VERSION_PATCH}"
    )
    set(QC_PLANTFORM_SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/res/${PROJECT_NAME}.rc"
    )
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    # Step 1. add icns to source file, for MACOSX_PACKAGE_LOCATION copy
    set(QC_PLANTFORM_SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/res/${PROJECT_NAME}.icns"
    )
endif()

# 翻译相关（使用shell脚本替代cmake处理翻译）
# add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/res/i18n)

# all sources
set(QC_PROJECT_SOURCES
    ${QC_FONTAWESOME_SOURCES}
    ${QC_UIBASE_SOURCES}
    ${QC_UI_SOURCES}
    ${QC_UTIL_SOURCES}
    ${QC_MAIN_SOURCES}
    ${QC_GROUP_CONTROLLER}
    ${QC_PLANTFORM_SOURCES}
    ${QC_AUDIO_SOURCES}
    ${QC_CLI_SOURCES}
)

if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(QC_RUNTIME_TYPE MACOSX_BUNDLE)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    set(QC_RUNTIME_TYPE WIN32)
endif()


add_executable(${PROJECT_NAME} ${QC_RUNTIME_TYPE} ${QC_PROJECT_SOURCES})

#
# Internal include path (todo: remove this, use absolute path include)
#

target_include_directories(${PROJECT_NAME} PRIVATE fontawesome)
target_include_directories(${PROJECT_NAME} PRIVATE util)
target_include_directories(${PROJECT_NAME} PRIVATE uibase)
target_include_directories(${PROJECT_NAME} PRIVATE ui)
target_include_directories(${PROJECT_NAME} PRIVATE render)
target_include_directories(${PROJECT_NAME} PRIVATE cli)
# MaskWidget（UI 侧遮罩层）只读访问已解析的 KeyMap，并复用游戏手势的映射几何
target_include_directories(${PROJECT_NAME} PRIVATE
    QtScrcpyCore/src/device/controller/inputconvert
    QtScrcpyCore/src/device/controller/inputconvert/game
    QtScrcpyCore/src/device/controller/inputconvert/keymap
    QtScrcpyCore/src/device/android
)

# output dir
# https://cmake.org/cmake/help/latest/prop_gbl/GENERATOR_IS_MULTI_CONFIG.html
get_property(QC_IS_MUTIL_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
message(STATUS "multi config:" QC_IS_MUTIL_CONFIG)

# $<0:> 使用生成器表达式为每个config设置RUNTIME_OUTPUT_DIRECTORY，这样multi config就不会自动追加CMAKE_BUILD_TYPE子目录了
# 1. multi config介绍 https://cmake.org/cmake/help/latest/prop_gbl/GENERATOR_IS_MULTI_CONFIG.html
# 2. multi config在不用表达式生成器时自动追加子目录说明 https://cmake.org/cmake/help/latest/prop_tgt/RUNTIME_OUTPUT_DIRECTORY.html
# 3. 使用表达式生成器禁止multi config自动追加子目录解决方案 https://stackoverflow.com/questions/7747857/in-cmake-how-do-i-work-around-the-debug-and-release-directories-visual-studio-2
set_target_properties(${PROJECT_NAME} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../output/${QC_CPU_ARCH}/${CMAKE_BUILD_TYPE}/$<0:>"
)

#
# qtscrcpy-cli：独立的命令行客户端（控制台子系统，通过本地 IPC 查询/控制主程序）
#

add_executable(qtscrcpy-cli cli/client/main.cpp ${QC_CLI_COMMON_SOURCES})
target_include_directories(qtscrcpy-cli PRIVATE cli)
# QLocalSocket 属于 Qt Network 模块
target_link_libraries(qtscrcpy-cli PRIVATE Qt${QT_VERSION_MAJOR}::Network)
set_target_properties(qtscrcpy-cli PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../output/${QC_CPU_ARCH}/${CMAKE_BUILD_TYPE}/$<0:>"
)

#
# plantform deps
#

# windows
if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    get_target_property(QSC_BIN_OUTPUT_PATH ${PROJECT_NAME} RUNTIME_OUTPUT_DIRECTORY)
    set(QSC_DEPLOY_PATH ${QSC_BIN_OUTPUT_PATH})

    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/sndcpy/sndcpy.bat" "${QSC_BIN_OUTPUT_PATH}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/sndcpy/sndcpy.apk" "${QSC_BIN_OUTPUT_PATH}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/mousecursor/mouse-cursor.apk" "${QSC_BIN_OUTPUT_PATH}"
    )
endif()

# MacOS
if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    # copy bundle file
    get_target_property(MACOS_BUNDLE_PATH ${PROJECT_NAME} RUNTIME_OUTPUT_DIRECTORY)
    set(MACOS_BUNDLE_PATH ${MACOS_BUNDLE_PATH}/${PROJECT_NAME}.app/Contents)

    set(QSC_DEPLOY_PATH ${MACOS_BUNDLE_PATH})

    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        # config file copy to Contents/MacOS/config
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/../config/config.ini" "${MACOS_BUNDLE_PATH}/MacOS/config/config.ini"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/sndcpy/sndcpy.sh" "${MACOS_BUNDLE_PATH}/MacOS"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/sndcpy/sndcpy.apk" "${MACOS_BUNDLE_PATH}/MacOS"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/mousecursor/mouse-cursor.apk" "${MACOS_BUNDLE_PATH}/MacOS"
    )

    # Step 2. ues MACOSX_PACKAGE_LOCATION copy icns to Resources
    set_source_files_properties(
        ${CMAKE_CURRENT_SOURCE_DIR}/res/${PROJECT_NAME}.icns
        PROPERTIES MACOSX_PACKAGE_LOCATION Resources
    )

    # use MACOSX_BUNDLE_INFO_PLIST custom plist, not use MACOSX_BUNDLE_BUNDLE_NAME etc..
    set(INFO_PLIST_TEMPLATE_FILE "${CMAKE_CURRENT_SOURCE_DIR}/res/Info_Mac.plist.in")
    set(INFO_PLIST_FILE "${CMAKE_CURRENT_SOURCE_DIR}/res/Info_Mac.plist")
    file(READ "${INFO_PLIST_TEMPLATE_FILE}" plist_contents)
    string(REPLACE "\${BUNDLE_VERSION}" "${PROJECT_VERSION}" plist_contents ${plist_contents})
    file(WRITE ${INFO_PLIST_FILE} ${plist_contents})
    set_target_properties(${PROJECT_NAME} PROPERTIES
        MACOSX_BUNDLE_INFO_PLIST "${INFO_PLIST_FILE}"
        # "" disable code sign
        XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY ""
    )

    # mac framework
    target_link_libraries(${PROJECT_NAME} PRIVATE "-framework AppKit")
endif()

# Linux
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    get_target_property(QSC_BIN_OUTPUT_PATH ${PROJECT_NAME} RUNTIME_OUTPUT_DIRECTORY)
    set(QSC_DEPLOY_PATH ${QSC_BIN_OUTPUT_PATH})

    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/sndcpy/sndcpy.sh" "${QSC_BIN_OUTPUT_PATH}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/sndcpy/sndcpy.apk" "${QSC_BIN_OUTPUT_PATH}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/mousecursor/mouse-cursor.apk" "${QSC_BIN_OUTPUT_PATH}"
    )

    set(THREADS_PREFER_PTHREAD_FLAG ON)
    find_package(Threads REQUIRED)

    target_link_libraries(${PROJECT_NAME} PRIVATE
        # qx11
        Qt${QT_VERSION_MAJOR}::X11Extras
        # xcb https://doc.qt.io/qt-5/linux-requirements.html
        xcb
        # pthread
        Threads::Threads
    )

    # linux set app icon: https://blog.csdn.net/MrNoboday/article/details/82870853
endif()

#
# common deps
#

add_subdirectory(QtScrcpyCore)

# Qt
target_link_libraries(${PROJECT_NAME} PRIVATE
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Network
    Qt${QT_VERSION_MAJOR}::Multimedia
    QtScrcpyCore
)

#
# 单元测试：帧引用生命周期与 YUV 行拷贝逻辑
#
find_package(Qt${QT_VERSION_MAJOR} QUIET COMPONENTS Test)
if(TARGET Qt${QT_VERSION_MAJOR}::Test)
    add_executable(qtscrcpy-tests tests/tst_videoframe.cpp)
    target_include_directories(qtscrcpy-tests PRIVATE
        render
        QtScrcpyCore/include
        QtScrcpyCore/src/device/decoder
        QtScrcpyCore/src/third_party/ffmpeg/include
    )
    if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
        target_link_directories(qtscrcpy-tests PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/QtScrcpyCore/src/third_party/ffmpeg/lib/${QC_CPU_ARCH}
        )
        target_link_libraries(qtscrcpy-tests PRIVATE avformat avcodec avutil swscale)
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
        target_link_directories(qtscrcpy-tests PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/QtScrcpyCore/src/third_party/ffmpeg/lib
        )
        target_link_libraries(qtscrcpy-tests PRIVATE avformat.58 avcodec.58 avutil.56 swscale.5)
    else()
        target_link_directories(qtscrcpy-tests PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/QtScrcpyCore/src/third_party/ffmpeg/lib
        )
        target_link_libraries(qtscrcpy-tests PRIVATE avformat avcodec avutil swscale)
    endif()
    target_link_libraries(qtscrcpy-tests PRIVATE
        QtScrcpyCore
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Core
    )
    set_target_properties(qtscrcpy-tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../output/${QC_CPU_ARCH}/${CMAKE_BUILD_TYPE}/$<0:>"
    )
    enable_testing()
    add_test(NAME qtscrcpy-tests COMMAND qtscrcpy-tests)

    #
    # 单元测试：KeyMap 解析与查询模块
    #
    add_executable(qtscrcpy-keymap-tests tests/tst_keymap.cpp)
    target_include_directories(qtscrcpy-keymap-tests PRIVATE
        QtScrcpyCore/include
        QtScrcpyCore/src/device/android
        QtScrcpyCore/src/device/controller/inputconvert/keymap
    )
    target_compile_definitions(qtscrcpy-keymap-tests PRIVATE
        QSCRCPY_KEYMAP_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../keymap"
    )
    target_link_libraries(qtscrcpy-keymap-tests PRIVATE
        QtScrcpyCore
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Core
    )
    set_target_properties(qtscrcpy-keymap-tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../output/${QC_CPU_ARCH}/${CMAKE_BUILD_TYPE}/$<0:>"
    )
    add_test(NAME qtscrcpy-keymap-tests COMMAND qtscrcpy-keymap-tests)

    #
    # 单元测试：触摸注入模块（TouchManager + TouchSink，无 Controller/GUI 依赖）
    #
    add_executable(qtscrcpy-touch-tests tests/tst_touchinjection.cpp)
    target_include_directories(qtscrcpy-touch-tests PRIVATE
        QtScrcpyCore/include
        QtScrcpyCore/src/device/android
        QtScrcpyCore/src/device/controller/inputconvert
    )
    target_link_libraries(qtscrcpy-touch-tests PRIVATE
        QtScrcpyCore
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Core
    )
    set_target_properties(qtscrcpy-touch-tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../output/${QC_CPU_ARCH}/${CMAKE_BUILD_TYPE}/$<0:>"
    )
    add_test(NAME qtscrcpy-touch-tests COMMAND qtscrcpy-touch-tests)

    #
    # 单元测试：ControlChannel 消息批量写出与触摸 MOVE 合并
    #
    add_executable(qtscrcpy-controlchannel-tests tests/tst_controlchannel.cpp)
    target_include_directories(qtscrcpy-controlchannel-tests PRIVATE
        QtScrcpyCore/include
        QtScrcpyCore/src/common
        QtScrcpyCore/src/device/android
        QtScrcpyCore/src/device/controller
        QtScrcpyCore/src/device/controller/inputconvert
    )
    target_link_libraries(qtscrcpy-controlchannel-tests PRIVATE
        QtScrcpyCore
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Network
        Qt${QT_VERSION_MAJOR}::Widgets
    )
    set_target_properties(qtscrcpy-controlchannel-tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../output/${QC_CPU_ARCH}/${CMAKE_BUILD_TYPE}/$<0:>"
    )
    add_test(NAME qtscrcpy-controlchannel-tests COMMAND qtscrcpy-controlchannel-tests)

    #
    # 单元测试：CLI 命令/协议明细表（解析、请求组装、服务端校验、与 UI 适配器解耦）
    #
    foreach(cli_test IN ITEMS commands parsing startargs sourcecontract)
        add_executable(qtscrcpy-cli-${cli_test}-tests
            tests/tst_cli${cli_test}.cpp
            ${QC_CLI_COMMON_SOURCES}
        )
        target_include_directories(qtscrcpy-cli-${cli_test}-tests PRIVATE
            cli
            QtScrcpyCore/include
        )
        target_compile_definitions(qtscrcpy-cli-${cli_test}-tests PRIVATE
            QSCRCPY_CLI_DIR="${CMAKE_CURRENT_SOURCE_DIR}/cli"
        )
        target_link_libraries(qtscrcpy-cli-${cli_test}-tests PRIVATE
            Qt${QT_VERSION_MAJOR}::Test
            Qt${QT_VERSION_MAJOR}::Core
        )
        set_target_properties(qtscrcpy-cli-${cli_test}-tests PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../output/${QC_CPU_ARCH}/${CMAKE_BUILD_TYPE}/$<0:>"
        )
        add_test(NAME qtscrcpy-cli-${cli_test}-tests COMMAND qtscrcpy-cli-${cli_test}-tests)
    endforeach()

    #
    # 单元测试：CliController 状态机（注入 fake transport/adb/device/log seam，QtCore-only）
    #
    foreach(controller_test IN ITEMS device log protocol adb stream)
        add_executable(qtscrcpy-cli-controller-${controller_test}-tests
            tests/tst_clicontroller_${controller_test}.cpp
            cli/clicontroller.h
            cli/clicontroller.cpp
            cli/cliseams.h
            cli/deviceruntime.h
            cli/deviceruntime.cpp
            ${QC_CLI_COMMON_SOURCES}
        )
        target_include_directories(qtscrcpy-cli-controller-${controller_test}-tests PRIVATE
            cli
            QtScrcpyCore/include
        )
        target_link_libraries(qtscrcpy-cli-controller-${controller_test}-tests PRIVATE
            Qt${QT_VERSION_MAJOR}::Test
            Qt${QT_VERSION_MAJOR}::Core
        )
        set_target_properties(qtscrcpy-cli-controller-${controller_test}-tests PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../output/${QC_CPU_ARCH}/${CMAKE_BUILD_TYPE}/$<0:>"
        )
        add_test(NAME qtscrcpy-cli-controller-${controller_test}-tests
                 COMMAND qtscrcpy-cli-controller-${controller_test}-tests)
    endforeach()

    #
    # 单元测试：AttackGesture 深模块（连点/普攻/暂停与统一释放语义）
    #
    add_executable(qtscrcpy-attack-tests
        tests/tst_attackgesture.cpp
        QtScrcpyCore/src/device/controller/inputconvert/game/attackgesture.cpp
        QtScrcpyCore/src/device/controller/inputconvert/touchmanager.cpp
    )
    target_include_directories(qtscrcpy-attack-tests PRIVATE
        QtScrcpyCore/src/device/android
        QtScrcpyCore/src/device/controller/inputconvert
        QtScrcpyCore/src/device/controller/inputconvert/game
    )
    target_link_libraries(qtscrcpy-attack-tests PRIVATE
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Core
    )
    set_target_properties(qtscrcpy-attack-tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../output/${QC_CPU_ARCH}/${CMAKE_BUILD_TYPE}/$<0:>"
    )
    add_test(NAME qtscrcpy-attack-tests COMMAND qtscrcpy-attack-tests)

    #
    # 单元测试：CursorState + mouseprotocol（光标状态、协议编码、前台包名行解析）
    #
    add_executable(qtscrcpy-cursor-tests
        tests/tst_cursorstate.cpp
        QtScrcpyCore/src/device/mouse/cursorstate.cpp
        QtScrcpyCore/src/device/mouse/mouseprotocol.cpp
    )
    target_include_directories(qtscrcpy-cursor-tests PRIVATE
        QtScrcpyCore/src/device/mouse
    )
    target_link_libraries(qtscrcpy-cursor-tests PRIVATE
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Core
    )
    set_target_properties(qtscrcpy-cursor-tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../output/${QC_CPU_ARCH}/${CMAKE_BUILD_TYPE}/$<0:>"
    )
    add_test(NAME qtscrcpy-cursor-tests COMMAND qtscrcpy-cursor-tests)

    #
    # 单元测试：窗口几何纯函数（WindowGeometry / WindowMode）
    #
    add_executable(qtscrcpy-windowgeometry-tests
        tests/tst_windowgeometry.cpp
        ui/windowgeometry.cpp
    )
    target_include_directories(qtscrcpy-windowgeometry-tests PRIVATE
        ui
    )
    target_link_libraries(qtscrcpy-windowgeometry-tests PRIVATE
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Core
    )
    set_target_properties(qtscrcpy-windowgeometry-tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../output/${QC_CPU_ARCH}/${CMAKE_BUILD_TYPE}/$<0:>"
    )
    add_test(NAME qtscrcpy-windowgeometry-tests COMMAND qtscrcpy-windowgeometry-tests)

    #
    # 单元测试：设备传输类型分类（USB / 有线网卡 / Wi-Fi 排序与标签）
    #
    add_executable(qtscrcpy-transport-tests
        tests/tst_transportclassifier.cpp
        ui/transportclassifier.cpp
    )
    target_include_directories(qtscrcpy-transport-tests PRIVATE
        ui
    )
    target_link_libraries(qtscrcpy-transport-tests PRIVATE
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Core
    )
    set_target_properties(qtscrcpy-transport-tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../output/${QC_CPU_ARCH}/${CMAKE_BUILD_TYPE}/$<0:>"
    )
    add_test(NAME qtscrcpy-transport-tests COMMAND qtscrcpy-transport-tests)

    #
    # 单元测试：AutoScriptCoordinator（防抖/generation/候选保持/自动开关映射，无 QWidget 依赖）
    #
    add_executable(qtscrcpy-autoscript-tests
        tests/tst_autoscript.cpp
        ui/autoscriptcoordinator.cpp
    )
    target_include_directories(qtscrcpy-autoscript-tests PRIVATE
        ui
        QtScrcpyCore/include
        QtScrcpyCore/src/device/android
        QtScrcpyCore/src/device/controller/inputconvert/keymap
    )
    target_link_libraries(qtscrcpy-autoscript-tests PRIVATE
        QtScrcpyCore
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Core
    )
    set_target_properties(qtscrcpy-autoscript-tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../output/${QC_CPU_ARCH}/${CMAKE_BUILD_TYPE}/$<0:>"
    )
    add_test(NAME qtscrcpy-autoscript-tests COMMAND qtscrcpy-autoscript-tests)

    #
    # 单元测试：KeyMapDocument（JSON DOM 编辑、校验、原子保存，无 QWidget 依赖）
    #
    add_executable(qtscrcpy-keymap-document-tests
        tests/tst_keymapdocument.cpp
        ui/keymapdocument.cpp
    )
    target_include_directories(qtscrcpy-keymap-document-tests PRIVATE
        ui
        QtScrcpyCore/include
        QtScrcpyCore/src/device/android
        QtScrcpyCore/src/device/controller/inputconvert/keymap
    )
    target_link_libraries(qtscrcpy-keymap-document-tests PRIVATE
        QtScrcpyCore
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Core
    )
    set_target_properties(qtscrcpy-keymap-document-tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../output/${QC_CPU_ARCH}/${CMAKE_BUILD_TYPE}/$<0:>"
    )
    add_test(NAME qtscrcpy-keymap-document-tests COMMAND qtscrcpy-keymap-document-tests)

    #
    # 单元测试：图形化键位编辑器（控件构造、各类型属性表单、保存）
    #
    add_executable(qtscrcpy-keymap-editor-tests
        tests/tst_keymapeditor.cpp
        ui/keymapdocument.cpp
        ui/keymaprenderer.cpp
        ui/keycapturebutton.cpp
        ui/keymapeditor.cpp
        ui/keymapeditorcanvas.cpp
        ui/keymapeditorpanel.cpp
        ui/keymapeditorsession.cpp
        ui/keymapeditorform.cpp
        ui/keymapeditorhandles.cpp
        ui/keymapeditorhit.cpp
        ui/keymappanelgeometry.cpp
    )
    target_include_directories(qtscrcpy-keymap-editor-tests PRIVATE
        ui
        QtScrcpyCore/include
        QtScrcpyCore/src/device/android
        QtScrcpyCore/src/device/controller/inputconvert
        QtScrcpyCore/src/device/controller/inputconvert/game
        QtScrcpyCore/src/device/controller/inputconvert/keymap
    )
    target_link_libraries(qtscrcpy-keymap-editor-tests PRIVATE
        QtScrcpyCore
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Core
    )
    set_target_properties(qtscrcpy-keymap-editor-tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../output/${QC_CPU_ARCH}/${CMAKE_BUILD_TYPE}/$<0:>"
    )
    add_test(NAME qtscrcpy-keymap-editor-tests COMMAND qtscrcpy-keymap-editor-tests)

    #
    # 单元测试：编辑器重叠命中排序纯函数
    #
    add_executable(qtscrcpy-keymap-hit-tests
        tests/tst_keymapeditorhit.cpp
        ui/keymapeditorhit.cpp
    )
    target_include_directories(qtscrcpy-keymap-hit-tests PRIVATE
        ui
    )
    target_link_libraries(qtscrcpy-keymap-hit-tests PRIVATE
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Core
    )
    set_target_properties(qtscrcpy-keymap-hit-tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../output/${QC_CPU_ARCH}/${CMAKE_BUILD_TYPE}/$<0:>"
    )
    add_test(NAME qtscrcpy-keymap-hit-tests COMMAND qtscrcpy-keymap-hit-tests)

    #
    # 单元测试：编辑器面板定位纯几何函数
    #
    add_executable(qtscrcpy-keymap-panel-tests
        tests/tst_keymappanelgeometry.cpp
        ui/keymappanelgeometry.cpp
    )
    target_include_directories(qtscrcpy-keymap-panel-tests PRIVATE
        ui
    )
    target_link_libraries(qtscrcpy-keymap-panel-tests PRIVATE
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Core
    )
    set_target_properties(qtscrcpy-keymap-panel-tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../output/${QC_CPU_ARCH}/${CMAKE_BUILD_TYPE}/$<0:>"
    )
    add_test(NAME qtscrcpy-keymap-panel-tests COMMAND qtscrcpy-keymap-panel-tests)
endif()
