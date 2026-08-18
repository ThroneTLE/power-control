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
set(CMAKE_PROJECT_NAME power_control)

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
add_subdirectory(Middlewares/Third_Party/LVGL)

# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined library search paths
)

# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user sources here
    tasks/lcd/lcd_task.c
    tasks/control/control_context.c
    tasks/control/control_task.c
    app/config/pid_settings.c
    app/drivers/ad5693r/ad5693r.c
    app/drivers/ads1220/ads1220.c
    app/drivers/lcd/lcd_display.c
    app/drivers/sdram/sdram.c
    app/drivers/touch/goodix_touch.c
    app/drivers/touch/touch_i2c.c
    app/drivers/touch/touch_lvgl.c
    app/lib/filter/feedback_filter.c
    app/lib/pid/pid_controller.c
    app/lib/rls/rls_estimator.c
    app/ui/ui_theme.c
    app/ui/ui_fault_text.c
    app/ui/ui_numpad.c
    app/ui/ui_confirm.c
    app/ui/ui_screen_main.c
)

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined include paths
    tasks/lcd
    tasks/control
    app/config
    app/drivers/ad5693r
    app/drivers/ads1220
    app/drivers/lcd
    app/drivers/sdram
    app/drivers/touch
    app/lib/filter
    app/lib/pid
    app/lib/rls
    app/ui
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
    lvgl

    # Add user defined libraries
)
