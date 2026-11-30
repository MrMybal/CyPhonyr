# Installed-package consumer check: find_package(CyPhonyr CONFIG REQUIRED) from the install
# prefix only (no source tree), link CyPhonyr::CyPhonyr, render offline and exit 0.
cmake_minimum_required(VERSION 3.24)
project(CyPhonyrConsumer LANGUAGES CXX)
find_package(CyPhonyr 0.2 CONFIG REQUIRED)
add_executable(cyphonyr_consumer main.cpp)
target_link_libraries(cyphonyr_consumer PRIVATE CyPhonyr::CyPhonyr)
target_compile_features(cyphonyr_consumer PRIVATE cxx_std_20)
