cmake_minimum_required(VERSION 3.20)
project(cardputer_ui_sim LANGUAGES C CXX)
set(ARDUINO_LIBRARIES "$ENV{USERPROFILE}/Documents/Arduino/libraries" CACHE PATH "Arduino libraries")
set(gfx "${ARDUINO_LIBRARIES}/M5GFX/src")
set(shim "${CMAKE_CURRENT_SOURCE_DIR}/../../../minecraft-motd/tools/ui-sim/win_shim")
add_library(gfx_native STATIC
  ${gfx}/lgfx/Fonts/efont/lgfx_efont_cn.c ${gfx}/lgfx/Fonts/efont/lgfx_efont_ja.c
  ${gfx}/lgfx/Fonts/efont/lgfx_efont_kr.c ${gfx}/lgfx/Fonts/efont/lgfx_efont_tw.c
  ${gfx}/lgfx/Fonts/IPA/lgfx_font_japan.c ${gfx}/lgfx/utility/lgfx_miniz.c
  ${gfx}/lgfx/utility/lgfx_pngle.c ${gfx}/lgfx/utility/lgfx_qoi.c
  ${gfx}/lgfx/utility/lgfx_qrcode.c ${gfx}/lgfx/utility/lgfx_tjpgd.c
  ${gfx}/lgfx/v1/LGFXBase.cpp ${gfx}/lgfx/v1/LGFX_Sprite.cpp ${gfx}/lgfx/v1/lgfx_fonts.cpp
  ${gfx}/lgfx/v1/misc/common_function.cpp ${gfx}/lgfx/v1/misc/SpriteBuffer.cpp
  ${gfx}/lgfx/v1/misc/pixelcopy.cpp ${gfx}/lgfx/v1/panel/Panel_Device.cpp
  ${gfx}/lgfx/v1/platforms/sdl/common.cpp)
target_include_directories(gfx_native PUBLIC "${gfx}" "${shim}")
target_compile_options(gfx_native PUBLIC /utf-8 /FImsvc_compat.h)
target_compile_definitions(gfx_native PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_compile_features(gfx_native PUBLIC cxx_std_17)
add_library(suite_view STATIC ../../cardputer/SuiteView.cpp)
target_include_directories(suite_view PUBLIC ../../cardputer ../../lib/CardputerSuite/src "${ARDUINO_LIBRARIES}/ArduinoJson/src")
target_link_libraries(suite_view PUBLIC gfx_native)
add_executable(ui-sim preview.cpp)
target_link_libraries(ui-sim PRIVATE suite_view user32 gdi32)
enable_testing()
add_executable(ui-render-test render-test.cpp)
target_link_libraries(ui-render-test PRIVATE suite_view)
add_test(NAME ui-render COMMAND ui-render-test)
