cmake_minimum_required(VERSION 3.22)

find_package(Git REQUIRED)
file(REMOVE_RECURSE "${TEST_DIRECTORY}")
set(_upstream "${TEST_DIRECTORY}/upstream")
set(_parent "${TEST_DIRECTORY}/parent")
set(_project "${TEST_DIRECTORY}/project")
file(MAKE_DIRECTORY "${_upstream}" "${_parent}/partial" "${_project}")

function(run_git _directory)
    execute_process(COMMAND "${GIT_EXECUTABLE}" ${ARGN}
            WORKING_DIRECTORY "${_directory}" COMMAND_ERROR_IS_FATAL ANY)
endfunction()

run_git("${_upstream}" init --quiet)
file(WRITE "${_upstream}/fixture.txt" "dependency")
run_git("${_upstream}" add fixture.txt)
run_git("${_upstream}" -c user.name=Test -c user.email=test@example.com commit --quiet --no-gpg-sign -m fixture)

run_git("${_parent}" init --quiet)
run_git("${_parent}/partial" init --quiet)
run_git("${_parent}/partial" remote add origin "old-origin")
file(REMOVE "${_parent}/partial/.git/HEAD")

file(WRITE "${_project}/CMakeLists.txt" [=[
cmake_minimum_required(VERSION 3.22)
project(GitClone C)
include("${BOOT_SCRIPT}")
_auib_git_clone("${UPSTREAM}" HEAD "${CHECKOUT}")
if (NOT _auib_git_clone_ok OR NOT EXISTS "${CHECKOUT}/fixture.txt")
    message(FATAL_ERROR "Dependency was not checked out in ${CHECKOUT}")
endif()
]=])

function(check_clone _checkout)
    execute_process(COMMAND "${CMAKE_COMMAND}" -S "${_project}" -B "${TEST_DIRECTORY}/build"
            "-DBOOT_SCRIPT=${CMAKE_CURRENT_LIST_DIR}/../../../aui.boot.cmake" "-DUPSTREAM=${_upstream}"
            "-DCHECKOUT=${_checkout}" -DAUIB_LOCAL_CACHE=ON
            COMMAND_ERROR_IS_FATAL ANY)
endfunction()

check_clone("${_parent}/partial")

run_git("${_parent}" remote add origin "parent-origin")
check_clone("${_parent}/fresh")
execute_process(COMMAND "${GIT_EXECUTABLE}" remote get-url origin
        WORKING_DIRECTORY "${_parent}"
        OUTPUT_VARIABLE _parent_origin OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
if (NOT _parent_origin STREQUAL "parent-origin")
    message(FATAL_ERROR "Parent remote origin changed to ${_parent_origin}")
endif()
