set(_soui_source "${NETCH_SOUI4_SOURCE_DIR}")
set(_soui_build "${NETCH_SOUI4_BUILD_DIR}")
if(NOT EXISTS "${_soui_source}/SOUI/include/souistd.h" OR
   NOT EXISTS "${_soui_source}/config/config.h" OR NOT IS_DIRECTORY "${_soui_build}/bin")
    message(FATAL_ERROR "Build the SOUI4 SDK and set NETCH_SOUI4_SOURCE_DIR and NETCH_SOUI4_BUILD_DIR")
endif()

find_library(NETCH_SOUI4_LIBRARY NAMES soui4 PATHS "${_soui_build}/lib" "${_soui_build}/bin" NO_DEFAULT_PATH REQUIRED)
find_library(NETCH_SOUI4_UTILITIES NAMES utilities4 PATHS "${_soui_build}/lib" "${_soui_build}/bin" NO_DEFAULT_PATH REQUIRED)
set(_soui_dlls)
foreach(_module soui4 utilities4 render-gdi imgdecoder-png soui-sys-resource)
    unset(_soui_dll)
    find_file(_soui_dll NAMES "${_module}.dll" "lib${_module}.dll"
        PATHS "${_soui_build}/bin" NO_CACHE NO_DEFAULT_PATH REQUIRED)
    list(APPEND _soui_dlls "${_soui_dll}")
endforeach()

qt_add_executable(netch_soui WIN32 src/soui/main.cpp src/soui/MainWindow.cpp src/soui/MainWindow.hpp
    src/soui/ui/resources.rc src/app/AppController.cpp src/app/AppController.hpp src/app/app.rc)
set_target_properties(netch_soui PROPERTIES OUTPUT_NAME "NetchSoui")
target_compile_definitions(netch_soui PRIVATE NETCH_NO_QML UNICODE _UNICODE NOMINMAX WINVER=0x0A00 _WIN32_WINNT=0x0A00)
target_include_directories(netch_soui PRIVATE src/app src/soui/ui)
set(_soui_headers "${_soui_source}/SOUI/include" "${_soui_source}/utilities/include"
     "${_soui_source}/components" "${_soui_source}/config")
if(MINGW)
    # SOUI4 ships a compatibility stdint.h for older MSVC versions.
    foreach(_header_dir IN LISTS _soui_headers)
        target_compile_options(netch_soui PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-idirafter \"${_header_dir}\">")
    endforeach()
    set_property(TARGET netch_soui PROPERTY CXX_EXTENSIONS ON)
else()
    target_include_directories(netch_soui SYSTEM PRIVATE ${_soui_headers})
endif()
target_link_libraries(netch_soui PRIVATE netch_runtime "${NETCH_SOUI4_LIBRARY}" "${NETCH_SOUI4_UTILITIES}"
    comdlg32 ole32 gdi32 shlwapi comctl32)
file(GLOB _soui_button_pngs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/soui/ui/buttons/*.png")
set_property(SOURCE src/soui/ui/resources.rc APPEND PROPERTY OBJECT_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/soui/ui/main.xml"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/soui/ui/theme.xml"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/soui/ui/bridge.png"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/soui/ui/buttons/assets.rc"
    ${_soui_button_pngs})
add_custom_command(TARGET netch_soui POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
    ${_soui_dlls} "$<TARGET_FILE_DIR:netch_soui>" COMMAND_EXPAND_LISTS)
install(TARGETS netch_soui RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ${_soui_dlls} DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES "${_soui_source}/license.txt" DESTINATION share/doc/netch/soui4)
if(BUILD_TESTING)
    add_dependencies(netch_soui netch_subscription)
    add_test(NAME native_soui_smoke COMMAND netch_soui --smoke)
    set_tests_properties(native_soui_smoke PROPERTIES TIMEOUT 20)
endif()
