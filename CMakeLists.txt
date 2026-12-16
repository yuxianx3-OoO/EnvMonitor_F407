cmake_minimum_required(VERSION 3.22)

#
# This file is generated only once,
# and is not re-generated if converter is called multiple times.
#
# User is free to modify the file as much as necessary
#

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)


# Define the build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

# Set the project name
set(CMAKE_PROJECT_NAME EnvMonitor_F407)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Core project settings
project(${CMAKE_PROJECT_NAME})
message("Build type: " ${CMAKE_BUILD_TYPE})

# Enable CMake support for ASM and C languages
enable_language(C ASM)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)

# FreeRTOS port assembly calls vTaskSwitchContext by name; keep it out of LTO.
set_property(TARGET ${CMAKE_PROJECT_NAME} STM32_Drivers
    PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
set_property(TARGET FreeRTOS PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE FALSE)

# LVGL v8.3.11 minimal source set
file(GLOB_RECURSE LVGL_CORE_SOURCES
    Middlewares/Third_Party/lvgl/src/core/*.c
    Middlewares/Third_Party/lvgl/src/draw/*.c
    Middlewares/Third_Party/lvgl/src/font/*.c
    Middlewares/Third_Party/lvgl/src/hal/*.c
    Middlewares/Third_Party/lvgl/src/misc/*.c
    Middlewares/Third_Party/lvgl/src/widgets/*.c
    Middlewares/Third_Party/lvgl/src/extra/lv_extra.c
    Middlewares/Third_Party/lvgl/src/extra/layouts/flex/*.c
    Middlewares/Third_Party/lvgl/src/extra/themes/default/*.c
    Middlewares/Third_Party/lvgl/src/extra/widgets/chart/*.c
    Middlewares/Third_Party/lvgl/src/extra/widgets/list/*.c
    Middlewares/Third_Party/lvgl/src/extra/widgets/msgbox/*.c
    Middlewares/Third_Party/lvgl/src/extra/widgets/spinbox/*.c
)
# Exclude unused GPU draw backends
list(FILTER LVGL_CORE_SOURCES EXCLUDE REGEX "src/draw/(arm2d|nxp|sdl|stm32_dma2d|swm341_dma2d)/")
# Always optimize LVGL library sources for size so Debug builds also fit the 256 KB App slot
set_source_files_properties(${LVGL_CORE_SOURCES} PROPERTIES COMPILE_OPTIONS "-Os")
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE -Og)
    target_compile_options(STM32_Drivers PRIVATE -Os)
    target_compile_options(FreeRTOS PRIVATE -Os)
endif()

set(LWIP_DIR Middlewares/Third_Party/lwip/src)
file(GLOB LWIP_SOURCES CONFIGURE_DEPENDS ${LWIP_DIR}/core/*.c ${LWIP_DIR}/core/ipv4/*.c)
list(APPEND LWIP_SOURCES ${LWIP_DIR}/netif/ethernet.c ${LWIP_DIR}/apps/mqtt/mqtt.c)
set_source_files_properties(${LWIP_SOURCES} PROPERTIES COMPILE_OPTIONS "-Os")
# Keep debug symbols while fitting the wired stack into the same app slot.
set_property(TARGET ${CMAKE_PROJECT_NAME} STM32_Drivers PROPERTY INTERPROCEDURAL_OPTIMIZATION_DEBUG TRUE)
set_property(TARGET FreeRTOS PROPERTY INTERPROCEDURAL_OPTIMIZATION_DEBUG FALSE)
# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user sources here
    User/BSP/Src/bsp_dwt.c
    User/BSP/Src/bsp_settings.c
    User/BSP/Src/bsp_nor.c
    User/BSP/Src/bsp_modbus.c
    User/Net/eth_net.c
    ${LWIP_SOURCES}
    User/Display/display.c
    User/Display/Font/font12.c
    User/BSP/Src/bsp_led.c
    User/BSP/Src/bsp_uart_rx.c    
    User/Common/Src/ring_buffer.c
    User/BSP/Src/bsp_aht10.c
    User/Common/Src/modbus_rtu.c
    Middlewares/Third_Party/FreeModbus/mbfuncholding.c
    Middlewares/Third_Party/EasyLogger/elog.c
    Middlewares/Third_Party/EasyLogger/elog_utils.c
    User/BSP/Src/env_image.c
    User/App/Src/env_network.c
    User/App/Src/env_update.c
    User/BSP/Src/bsp_bh1750.c
    User/BSP/Src/bsp_bmp280.c
    User/BSP/Src/bsp_ags10.c
    User/BSP/Src/bsp_touch.c
    User/Gui/port/lv_port_disp.c
    User/Gui/port/lv_port_indev.c
    User/Gui/fonts/gui_font_cn_12.c
    User/Gui/fonts/gui_font_cn_14.c
    User/Gui/fonts/gui_font_cn_16.c
    User/Gui/fonts/gui_font_num_22.c
    User/Gui/fonts/gui_font_num_34.c
    User/Gui/gui_theme.c
    User/Gui/gui_calib.c
    User/Gui/gui_home.c
    User/Gui/gui_trend.c
    User/Gui/gui_settings.c
    User/Gui/gui_info.c
    User/Gui/gui.c
    ${LVGL_CORE_SOURCES}
)

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined include paths
    User/BSP/Inc
    User/Common/Inc
    Middlewares/Third_Party/FreeModbus
    Middlewares/Third_Party/EasyLogger
    Middlewares/Third_Party/lvgl
    User/App/Inc
    User/Net
    ${LWIP_DIR}/include
    User/Display
    User/Display/Font
    User/Gui
    User/Gui/port
    User/Gui/fonts
)

target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    LV_CONF_INCLUDE_SIMPLE
)

# Remove wrong libob.a library dependency when using cpp files
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx

    # Add user defined libraries
)

target_link_options(${CMAKE_PROJECT_NAME} PRIVATE "LINKER:--defsym,env_app_slot=1")
set(ENV_LOCAL_CONFIG "" CACHE FILEPATH "Optional private Wi-Fi and service configuration header")
if(ENV_LOCAL_CONFIG)
    target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE -include "${ENV_LOCAL_CONFIG}")
endif()
add_executable(EnvMonitor_Boot Boot/boot.c User/BSP/Src/env_image.c Core/Src/sysmem.c
               Core/Src/syscalls.c startup_stm32f407xx.s)
target_include_directories(EnvMonitor_Boot PRIVATE User/BSP/Inc)
target_link_libraries(EnvMonitor_Boot PRIVATE STM32_Drivers)
target_link_options(EnvMonitor_Boot PRIVATE "LINKER:-Map=EnvMonitor_Boot.map")

foreach(firmware IN ITEMS ${CMAKE_PROJECT_NAME} EnvMonitor_Boot)
    add_custom_command(TARGET ${firmware} POST_BUILD
        COMMAND "${CMAKE_OBJCOPY}" -O binary --gap-fill 0xFF
                --only-section=.isr_vector --only-section=.text --only-section=.rodata
                --only-section=.ARM.extab --only-section=.ARM --only-section=.ARM.exidx
                --only-section=.preinit_array --only-section=.init_array --only-section=.fini_array
                --only-section=.data
                "$<TARGET_FILE:${firmware}>" "${firmware}.bin"
        COMMAND "${CMAKE_OBJCOPY}" -O ihex
                "$<TARGET_FILE:${firmware}>" "${firmware}.hex"
        VERBATIM)
endforeach()
