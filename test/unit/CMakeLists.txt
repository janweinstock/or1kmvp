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

macro(or1kmvp_unit_test name)
    add_executable(${name} ${name}.cpp)
    target_compile_options(${name} PRIVATE ${MWR_COMPILER_WARN_FLAGS})
    target_link_libraries(${name} or1kmvp-lib gtest gmock)
    set_target_properties(${name} PROPERTIES CXX_CLANG_TIDY "${OR1KMVP_LINTER}")
    set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY bin)
    add_test(NAME unit/${name} COMMAND ${name})
    set_tests_properties(unit/${name} PROPERTIES ENVIRONMENT "${OR1KMVP_ENVVAR}")
    set_tests_properties(unit/${name} PROPERTIES TIMEOUT 60)
endmacro()

or1kmvp_unit_test(debugging)
target_compile_definitions(debugging PRIVATE OR1KMVP_SW_DIR="${PROJECT_SOURCE_DIR}/sw")
