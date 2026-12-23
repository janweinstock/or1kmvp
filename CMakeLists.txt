 ##############################################################################
 #                                                                            #
 # Copyright 2018 Jan Henrik Weinstock                                        #
 #                                                                            #
 # Licensed under the Apache License, Version 2.0 (the "License");            #
 # you may not use this file except in compliance with the License.           #
 # You may obtain a copy of the License at                                    #
 #                                                                            #
 #     http://www.apache.org/licenses/LICENSE-2.0                             #
 #                                                                            #
 # Unless required by applicable law or agreed to in writing, software        #
 # distributed under the License is distributed on an "AS IS" BASIS,          #
 # WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.   #
 # See the License for the specific language governing permissions and        #
 # limitations under the License.                                             #
 #                                                                            #
 ##############################################################################

cmake_minimum_required(VERSION 3.16)
project(or1kmvp VERSION 2026.12.23 LANGUAGES C CXX)

option(OR1KMVP_BUILD_TESTS "Build tests" OFF)
set(OR1KMVP_LINTER "" CACHE STRING "Code linter to use")

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)
include(common)

find_github_repo(mwr "machineware-gmbh/mwr")
find_github_repo(vcml "machineware-gmbh/vcml")
find_github_repo(or1kiss "janweinstock/or1kiss")

set(src ${CMAKE_CURRENT_SOURCE_DIR}/src)
set(gen ${CMAKE_CURRENT_BINARY_DIR}/gen)

configure_file(${src}/or1kmvp/version.h.in
               ${gen}/or1kmvp/version.h @ONLY)

add_library(or1kmvp-lib STATIC
            ${src}/or1kmvp/openrisc.cpp
            ${src}/or1kmvp/system.cpp)

target_compile_options(or1kmvp-lib PRIVATE ${MWR_COMPILER_WARN_FLAGS})
target_compile_features(or1kmvp-lib PUBLIC cxx_std_17)
target_include_directories(or1kmvp-lib PUBLIC ${src})
target_include_directories(or1kmvp-lib PUBLIC ${gen})
target_link_libraries(or1kmvp-lib PUBLIC mwr)
target_link_libraries(or1kmvp-lib PUBLIC vcml)
target_link_libraries(or1kmvp-lib PUBLIC or1kiss)
set_target_properties(or1kmvp-lib PROPERTIES CXX_CLANG_TIDY "${OR1KMVP_LINTER}")

add_executable(or1kmvp ${src}/main.cpp)

target_compile_options(or1kmvp PRIVATE ${MWR_COMPILER_WARN_FLAGS})
target_link_libraries(or1kmvp or1kmvp-lib)
set_target_properties(or1kmvp PROPERTIES CXX_CLANG_TIDY "${OR1KMVP_LINTER}")
set_target_properties(or1kmvp PROPERTIES VERSION "${OR1KMVP_VERSION}")
set_target_properties(or1kmvp PROPERTIES SOVERSION "${OR1KMVP_VERSION_MAJOR}")

install(TARGETS or1kmvp DESTINATION bin)
install(DIRECTORY config/ DESTINATION config)
install(DIRECTORY vplaunch/ DESTINATION vplaunch)
install(DIRECTORY sw/ DESTINATION sw)

add_subdirectory(utils)

if(OR1KMVP_BUILD_TESTS)
    enable_testing()
    add_subdirectory(test)
endif()
