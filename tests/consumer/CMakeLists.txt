# Installed-package consumer check: find_package(CyPhonyr CONFIG REQUIRED) from the install
# prefix only (no source tree), link CyPhonyr::CyPhonyr, render offline and exit 0.
cmake_minimum_required(VERSION 3.24)
project(CyPhonyrConsumer LANGUAGES CXX)
find_package(CyPhonyr 0.2 CONFIG REQUIRED)
add_executable(cyphonyr_consumer main.cpp)
target_link_libraries(cyphonyr_consumer PRIVATE CyPhonyr::CyPhonyr)
target_compile_features(cyphonyr_consumer PRIVATE cxx_std_20)
if(CyPhonyr_HAS_TRACE)
    target_compile_definitions(cyphonyr_consumer PRIVATE CYPHONYR_CONSUMER_TRACE=1)
    target_link_libraries(cyphonyr_consumer PRIVATE CyInsightLib::CyInsightLib)
    if(WIN32)
        get_target_property(runtime_type CyInsightLib::CyInsightLib TYPE)
        if(runtime_type STREQUAL "SHARED_LIBRARY")
            add_custom_command(TARGET cyphonyr_consumer POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    $<TARGET_FILE:CyInsightLib::CyInsightLib> $<TARGET_FILE_DIR:cyphonyr_consumer>)
        endif()
    endif()
endif()
