cmake_minimum_required(VERSION 3.16)
project(iohc_native_tests C)
enable_testing()
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(cc1101_dir "${CMAKE_CURRENT_SOURCE_DIR}/../../firmware/components/cc1101")
set(controller_dir "${CMAKE_CURRENT_SOURCE_DIR}/../../firmware/components/iohc_controller")
add_executable(test_cc1101 test_cc1101.c "${cc1101_dir}/cc1101.c" "${cc1101_dir}/tuning.c")
target_include_directories(test_cc1101 PRIVATE "${cc1101_dir}/include")
add_executable(test_controller test_controller.c "${controller_dir}/frame.c"
               "${controller_dir}/exchange.c")
target_include_directories(test_controller PRIVATE "${controller_dir}/include")
add_executable(test_radio_exchange test_radio_exchange.c "${controller_dir}/frame.c"
               "${controller_dir}/exchange.c" "${controller_dir}/radio.c"
               "${cc1101_dir}/cc1101.c" "${cc1101_dir}/tuning.c")
target_include_directories(test_radio_exchange PRIVATE "${controller_dir}/include" "${cc1101_dir}/include")
set(firmware_main_dir "${CMAKE_CURRENT_SOURCE_DIR}/../../firmware/main")
add_executable(test_bench_command test_bench_command.c "${firmware_main_dir}/bench_command.c")
target_include_directories(test_bench_command PRIVATE "${firmware_main_dir}" "${controller_dir}/include")
add_executable(test_devkit_gate test_devkit_gate.c)
target_include_directories(test_devkit_gate PRIVATE "../../firmware/components/rf_capture")
add_executable(test_oneway_store test_oneway_store.c "${controller_dir}/store_esp.c"
               "${controller_dir}/frame.c" "${controller_dir}/exchange.c")
target_include_directories(test_oneway_store PRIVATE "${controller_dir}/include" fake_idf)
add_executable(test_oneway_service test_oneway_service.c "${firmware_main_dir}/oneway_service.c"
               "${firmware_main_dir}/command_execution.c"
               "${controller_dir}/frame.c" "${controller_dir}/exchange.c")
target_include_directories(test_oneway_service PRIVATE "${firmware_main_dir}" "${controller_dir}/include"
                           "${cc1101_dir}/include" "../../firmware/components/rf_capture/include" fake_idf)
add_executable(test_http_control test_http_control.c "${firmware_main_dir}/http_status.c"
               "${firmware_main_dir}/system_diagnostics.c")
target_compile_definitions(test_http_control PRIVATE IOHC_ENABLE_WIFI)
target_include_directories(test_http_control PRIVATE "${firmware_main_dir}" "${controller_dir}/include"
                           "${cc1101_dir}/include" "../../firmware/components/wifi_station/include" fake_idf)
foreach(test_target IN ITEMS test_cc1101 test_controller test_radio_exchange test_bench_command test_devkit_gate test_oneway_store test_oneway_service test_http_control)
    if(MSVC)
        target_compile_options(${test_target} PRIVATE /W4 /WX /UNDEBUG)
    else()
        target_compile_options(${test_target} PRIVATE -Wall -Wextra -Werror -UNDEBUG)
    endif()
endforeach()
add_test(NAME cc1101 COMMAND test_cc1101)
add_test(NAME controller COMMAND test_controller)
add_test(NAME controller_radio_exchange COMMAND test_radio_exchange)
add_test(NAME controller_bench_command COMMAND test_bench_command)
add_test(NAME devkit_gate COMMAND test_devkit_gate)
add_test(NAME controller_oneway_store COMMAND test_oneway_store)
add_test(NAME controller_oneway_service COMMAND test_oneway_service)
add_test(NAME controller_http COMMAND test_http_control)
