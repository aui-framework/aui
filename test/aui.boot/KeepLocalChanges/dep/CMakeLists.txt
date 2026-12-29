cmake_minimum_required(VERSION 3.10)
project(dep)

add_library(dep INTERFACE)
add_library(dep::dep ALIAS dep)
target_include_directories(dep INTERFACE $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include> $<INSTALL_INTERFACE:include>)

install(TARGETS dep EXPORT dep)
install(DIRECTORY include/ DESTINATION include)
install(EXPORT dep DESTINATION cmake NAMESPACE dep:: FILE depConfig.cmake)
