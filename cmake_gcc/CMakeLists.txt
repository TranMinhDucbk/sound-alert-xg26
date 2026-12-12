# Define minimal required version of CMake.
cmake_minimum_required(VERSION "3.25")

# Project definition
project(
	sound_alert
	VERSION 1.0
	LANGUAGES C CXX ASM
)

# Include the definition of the slc_sound_alert target,
# which contains the content of the SLC project
include(sound_alert.cmake)

add_executable(sound_alert
    # Add additional sources here
)

target_include_directories(sound_alert PUBLIC
    # Add additional include paths here
)

target_compile_definitions(sound_alert PUBLIC
    # Add additional macros here
)

target_compile_options(sound_alert PUBLIC
    # Set additional compiler flags here
)

target_link_options(sound_alert PUBLIC
    # Set additional linker flags here
)

# Link with the content defined in the SLC project
target_link_libraries(sound_alert PRIVATE
    slc
)

# Include managed project content if available
include(sound_alert_project.cmake OPTIONAL RESULT_VARIABLE managed_project)
if(managed_project)
    message(STATUS "Using managed project content from ${managed_project}")
endif()

# Force the gcc linker command
set_target_properties(sound_alert PROPERTIES LINKER_LANGUAGE C)

# Create .bin, .hex and .s37 artifacts after building the project
add_custom_command(TARGET sound_alert
    POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} ${OBJCOPY_SREC_CMD} "$<TARGET_FILE:sound_alert>" "$<TARGET_FILE_DIR:sound_alert>/$<TARGET_FILE_BASE_NAME:sound_alert>.s37"
    COMMAND ${CMAKE_OBJCOPY} ${OBJCOPY_IHEX_CMD} "$<TARGET_FILE:sound_alert>" "$<TARGET_FILE_DIR:sound_alert>/$<TARGET_FILE_BASE_NAME:sound_alert>.hex"
    COMMAND ${CMAKE_OBJCOPY} ${OBJCOPY_BIN_CMD}  "$<TARGET_FILE:sound_alert>" "$<TARGET_FILE_DIR:sound_alert>/$<TARGET_FILE_BASE_NAME:sound_alert>.bin" 
)

# Run post-build pipeline to perform additional post-processing
if(post_build_command)
add_custom_command(TARGET sound_alert
    POST_BUILD
    WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR}/..
    COMMAND ${post_build_command}
)
endif()