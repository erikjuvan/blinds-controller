idf_component_register(SRCS "main.c"
                       REQUIRES cc1101 radio_port rf_capture host_transport esp_app_format
                                esp_driver_gpio esp_timer)

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${CMAKE_CURRENT_LIST_DIR}/Kconfig.projbuild")

find_package(Git QUIET)
get_filename_component(source_root "${CMAKE_CURRENT_LIST_DIR}/../.." REALPATH)
set(git_provenance_source "${CMAKE_CURRENT_BINARY_DIR}/git_provenance.c")
add_custom_target(iohc_git_provenance
    COMMAND "${CMAKE_COMMAND}"
            "-DGIT_EXECUTABLE=${GIT_EXECUTABLE}"
            "-DSOURCE_ROOT=${source_root}"
            "-DOUTPUT_FILE=${git_provenance_source}"
            -P "${CMAKE_CURRENT_LIST_DIR}/../cmake/write_git_provenance.cmake"
    BYPRODUCTS "${git_provenance_source}"
    VERBATIM
)
add_dependencies(${COMPONENT_LIB} iohc_git_provenance)
target_sources(${COMPONENT_LIB} PRIVATE "${git_provenance_source}")
target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_CURRENT_LIST_DIR}")

if(IOHC_BUILD_CONTROLLER)
    target_sources(${COMPONENT_LIB} PRIVATE "bench_command.c" "command_execution.c" "oneway_service.c" "system_diagnostics.c")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE IOHC_ENABLE_BENCH=1)
    target_link_libraries(${COMPONENT_LIB} PRIVATE idf::iohc_controller idf::mbedtls)
endif()

if(IOHC_BUILD_WIFI)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE IOHC_ENABLE_WIFI=1)
    target_sources(${COMPONENT_LIB} PRIVATE "http_status.c")
    target_add_binary_data(${COMPONENT_LIB} "blind_controls.html" TEXT)
    target_link_libraries(${COMPONENT_LIB} PRIVATE idf::wifi_station idf::esp_http_server)
endif()
