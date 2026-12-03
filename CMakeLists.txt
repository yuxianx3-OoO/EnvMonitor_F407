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

# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined library search paths
)

# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user sources here
    User/BSP/Src/bsp_dwt.c
    User/BSP/Src/bsp_settings.c
    User/BSP/Src/bsp_nor.c
    User/BSP/Src/bsp_modbus.c
    User/BSP/Src/bsp_esp.c
    User/Display/display.c
    User/Display/Font/font12.c
    User/BSP/Src/bsp_led.c
    User/BSP/Src/bsp_uart_rx.c    
    User/Common/Src/ring_buffer.c
    User/BSP/Src/bsp_aht10.c
    User/Common/Src/sensor.c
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
)

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined include paths
    User/BSP/Inc
    User/Common/Inc
    Middlewares/Third_Party/FreeModbus
    Middlewares/Third_Party/EasyLogger
    User/App/Inc
    User/Display
    User/Display/Font
    
)

# Add project symbols (macros)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined symbols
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
