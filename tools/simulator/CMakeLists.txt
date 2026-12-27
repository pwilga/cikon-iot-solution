# The screens on a desktop, with the mouse as touch. Not part of the firmware.
#   cmake -S tools/simulator -B tools/simulator/build
#   cmake --build tools/simulator/build
#   tools/simulator/build/simulator [ui|high_res] [width height]
cmake_minimum_required(VERSION 3.16)
project(simulator C CXX)  # ThorVG of the Lottie animations is C++

# The version the lvgl adapter pins in its idf_component.yml
include(FetchContent)
FetchContent_Declare(lvgl
    GIT_REPOSITORY https://github.com/lvgl/lvgl.git
    GIT_TAG v9.6.0
    GIT_SHALLOW TRUE)
set(LV_CONF_PATH ${CMAKE_CURRENT_SOURCE_DIR}/lv_conf.h)
# LVGL declares an old minimum CMake version, and with it option() throws the variables below away
set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
# Makes LVGL read LV_USE_SDL and LV_BUILD_EXAMPLES from lv_conf.h and link SDL2 by itself
set(LV_BUILD_SET_CONFIG_OPTS ON)
FetchContent_MakeAvailable(lvgl)
# LVGL's own demos are not used, only high_res from lv_demos_ext
set_target_properties(lvgl_demos PROPERTIES EXCLUDE_FROM_ALL TRUE)

# LVGL fetches lv_demos_ext by itself when lv_conf.h enables one of its demos
FetchContent_GetProperties(lv_demos_ext SOURCE_DIR lv_demos_ext_source_dir)

# The same sources the firmware builds, only LVGL is needed for them
set(cikon_ui_dir ${CMAKE_CURRENT_SOURCE_DIR}/../../components/cikon_ui)
file(GLOB cikon_ui_srcs CONFIGURE_DEPENDS ${cikon_ui_dir}/*.c ${cikon_ui_dir}/assets/*.c)

add_executable(simulator main.c mock.c ${cikon_ui_srcs})
# sdkconfig.h here stands in for the one of a build
target_include_directories(simulator PRIVATE ${cikon_ui_dir}/include
                                             ${cikon_ui_dir}/private_include
                                             ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(simulator PRIVATE lvgl lv_demos_ext)
target_compile_definitions(simulator PRIVATE
    SIMULATOR_ASSETS_PATH="${lv_demos_ext_source_dir}/src/high_res/assets")
