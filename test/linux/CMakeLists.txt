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

find_package(Python "3.6" REQUIRED)

function(linux_boot nrcpu config dodmi timeout)
    set(name "linux/boot-${nrcpu}-cpus-${dodmi}")
    set(config ${PROJECT_SOURCE_DIR}/config/${config})
    set(script ${CMAKE_CURRENT_BINARY_DIR}/boot-${nrcpu}-cpus-${dodmi}.py)
    configure_file(linux_boot.py.in ${script})
    file(GENERATE OUTPUT ${script} INPUT ${script})
    add_test(NAME ${name} COMMAND ${Python_EXECUTABLE} ${script})
    set_tests_properties(${name} PROPERTIES TIMEOUT ${timeout})
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "${OR1KMVP_ENVVAR}")
endfunction()

linux_boot(1 up.cfg dmi 600)

# remaining configurations take too long in unoptimized builds
string(TOUPPER "${CMAKE_BUILD_TYPE}" build_type)
if(build_type STREQUAL "RELEASE")
    linux_boot(2 smp2.cfg   dmi 600)
    linux_boot(4 smp4.cfg   dmi 600)
    linux_boot(1   up.cfg nodmi 600)
endif()
