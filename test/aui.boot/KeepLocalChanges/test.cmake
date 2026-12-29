cmake_minimum_required(VERSION 3.10)

# A dependency that was already successfully fetched (its repo directory has the FETCHED flag) must be used as is:
# AUI.Boot performs no destructive actions (i.e. re-fetch, re-checkout, reset --hard, clean) on such a worktree, even
# when it contains local changes — uncommitted ones (reported via git status) as well as committed but unpushed ones
# (reported via FETCH_HEAD..HEAD) — and prints a notice about them instead. In particular, re-resolving the
# dependency with another BUILD_SPECIFIER (i.e., a new install prefix without INSTALLED) must not wipe local changes.
# A fetched-but-broken repo (no usable .git) still falls back to the regular download path.
# Also, the cache lives here inside a git repository of its own (as it does for consumer projects keeping the cache in
# their checkout, see AUIB_LOCAL_CACHE): downloading a dependency into it must never touch the enclosing repository.

find_program(GIT_EXECUTABLE git)
if (NOT GIT_EXECUTABLE)
    message(FATAL_ERROR "git not found")
endif()

set(_enclosing ${CMAKE_CURRENT_LIST_DIR}/enclosing)
set(_cache ${_enclosing}/cache)
set(_build ${_enclosing}/build)
set(_fixture ${CMAKE_CURRENT_LIST_DIR}/dep)
set(_repo ${CMAKE_CURRENT_LIST_DIR}/dep_repo)
set(_edit_marker "LOCAL_UNCOMMITTED_EDIT_AUI_BOOT_TEST")

file(REMOVE_RECURSE ${_enclosing} ${_repo})

function(_git WORKING_DIR)
    execute_process(COMMAND ${GIT_EXECUTABLE} ${ARGN}
            WORKING_DIRECTORY ${WORKING_DIR}
            RESULT_VARIABLE _r
            OUTPUT_VARIABLE _git_out
            ERROR_VARIABLE _git_err)
    if (NOT _r STREQUAL "0")
        message(FATAL_ERROR "git ${ARGN} in ${WORKING_DIR} failed: ${_git_err}")
    endif()
    set(_git_out "${_git_out}" PARENT_SCOPE)
endfunction()

# the enclosing repository: a consumer project checkout with the aui.boot cache inside
file(MAKE_DIRECTORY ${_enclosing})
_git(${_enclosing} init -q)
file(WRITE ${_enclosing}/consumer.txt "consumer project file\n")
_git(${_enclosing} add -A)
_git(${_enclosing} -c user.email=aui.boot.test@example.com -c user.name=aui.boot.test commit -qm "consumer project")
_git(${_enclosing} rev-parse HEAD)
string(STRIP "${_git_out}" _enclosing_head)
_git(${_enclosing} remote add origin "file:///${_enclosing}")

# the dependency fixture: a git repo with a single commit
file(COPY ${_fixture}/ DESTINATION ${_repo})
_git(${_repo} init -q)
_git(${_repo} add -A)
_git(${_repo} -c user.email=aui.boot.test@example.com -c user.name=aui.boot.test commit -qm "initial commit")
_git(${_repo} rev-parse HEAD)
string(STRIP "${_git_out}" _sha)
string(SUBSTRING "${_sha}" 0 7 _sha7)
set(_repo_clone ${_cache}/repo/dep-${_sha7})

# a file:// url never exists as a plain path, so auib_import clones it into the aui.boot cache
if (WIN32)
    file(TO_CMAKE_PATH "${_repo}" _repo_fwd)
    set(_dep_url "file:///${_repo_fwd}")
else()
    set(_dep_url "file://${_repo}")
endif()

function(configure_project)
    file(REMOVE_RECURSE ${_build})
    file(MAKE_DIRECTORY ${_build})
    execute_process(COMMAND ${CMAKE_COMMAND} ${CMAKE_CURRENT_LIST_DIR}/test_project
                            -DAUIB_CACHE_DIR=${_cache}
                            -DTEST_DEP_URL=${_dep_url}
                            -DTEST_DEP_SHA=${_sha}
                            ${ARGN}
                    WORKING_DIRECTORY ${_build}
                    RESULT_VARIABLE _r
                    OUTPUT_VARIABLE _out
                    ERROR_VARIABLE _out)
    if (NOT _r STREQUAL "0")
        message(FATAL_ERROR "configure failed:\n${_out}")
    endif()
    set(_out "${_out}" PARENT_SCOPE)
endfunction()

macro(expect_marker PRESENT)
    file(READ "${_repo_clone}/include/dep.h" _contents)
    if ("${PRESENT}")
        if (NOT _contents MATCHES "${_edit_marker}")
            message(FATAL_ERROR "the local change was lost:\n${_contents}")
        endif()
    else()
        if (_contents MATCHES "${_edit_marker}")
            message(FATAL_ERROR "the local change was expected to be discarded by the refetch")
        endif()
    endif()
endmacro()

macro(expect_output REGEX DESCRIPTION)
    if (NOT _out MATCHES "${REGEX}")
        message(FATAL_ERROR "${DESCRIPTION}: expected \"${REGEX}\" in the configure output:\n${_out}")
    endif()
endmacro()

macro(expect_enclosing_intact DESCRIPTION)
    _git(${_enclosing} rev-parse HEAD)
    string(STRIP "${_git_out}" _head_now)
    if (NOT _head_now STREQUAL _enclosing_head)
        message(FATAL_ERROR "${DESCRIPTION}: the enclosing repository HEAD has changed")
    endif()
    _git(${_enclosing} remote get-url origin)
    string(STRIP "${_git_out}" _origin_now)
    if (NOT _origin_now STREQUAL "file:///${_enclosing}")
        message(FATAL_ERROR "${DESCRIPTION}: the enclosing repository origin has changed: ${_origin_now}")
    endif()
    if (EXISTS ${_enclosing}/.git/FETCH_HEAD)
        message(FATAL_ERROR "${DESCRIPTION}: something was fetched into the enclosing repository")
    endif()
endmacro()

# 1. the first resolve downloads and builds the dependency, without touching the enclosing repository
configure_project(-DBUILD_SHARED_LIBS=ON)
if (NOT EXISTS "${_repo_clone}/FETCHED")
    message(FATAL_ERROR "FETCHED flag was not created in ${_repo_clone}")
endif()
if (_out MATCHES "local commit")
    message(FATAL_ERROR "a fresh clone must not be reported as having local commits:\n${_out}")
endif()
expect_enclosing_intact("after the initial download")
message(STATUS "OK: initial download")

# 2. a local uncommitted change survives a re-resolve with another BUILD_SPECIFIER (a fresh install prefix without
#    INSTALLED): the fetched worktree is reused as is and the notice is printed
file(APPEND "${_repo_clone}/include/dep.h" "\n#define ${_edit_marker} 1\n")
configure_project(-DBUILD_SHARED_LIBS=OFF)
expect_output("contains local changes" "no notice about local changes")
expect_output("is fetched already, using it as is" "the fetched dependency was not reused as is")
if (_out MATCHES "local commit")
    message(FATAL_ERROR "uncommitted changes must not be reported as local commits:\n${_out}")
endif()
expect_marker(TRUE)
expect_enclosing_intact("after the re-resolve with another BUILD_SPECIFIER")
message(STATUS "OK: local change survives a re-resolve with another BUILD_SPECIFIER")

# 3. a local commit (made but never pushed) survives a re-resolve too: the fetched worktree is reused as is and the
#    notice about it is printed
_git(${_repo_clone} -c user.email=aui.boot.test@example.com -c user.name=aui.boot commit -qam "local commit")
# the BUILD_SPECIFIER of step 2 is installed already, so the same arguments would resolve from the installation
# without touching the repo; drop the INSTALLED flag to re-resolve like step 2 did (a fresh install prefix)
file(GLOB _installed_prefixes LIST_DIRECTORIES TRUE ${_cache}/prefix/dep/*)
foreach(_installed_prefix ${_installed_prefixes})
    file(REMOVE "${_installed_prefix}/INSTALLED")
endforeach()
configure_project(-DBUILD_SHARED_LIBS=OFF)
expect_output("local commit\\\\(s\\\\) not fetched from origin" "no notice about local commits")
expect_output("is fetched already, using it as is" "the fetched dependency was not reused as is")
expect_marker(TRUE)
expect_enclosing_intact("after the re-resolve with a local commit")
message(STATUS "OK: local commit survives a re-resolve and is reported")

# 4. an installed dependency is not fetched at all
configure_project(-DBUILD_SHARED_LIBS=OFF)
if (_out MATCHES "Fetching dep|Initializing empty repo")
    message(FATAL_ERROR "an installed dependency must not be re-fetched:\n${_out}")
endif()
expect_marker(TRUE)
expect_enclosing_intact("after the reconfigure with an existing installation")
message(STATUS "OK: installed dependency is not re-fetched")

# 5. a fetched-but-broken repo (no usable .git) falls back to the regular download path
file(RENAME "${_repo_clone}/.git" "${_repo_clone}/.git.bak")
configure_project(-DBUILD_SHARED_LIBS=OFF -DCMAKE_BUILD_TYPE=Release)
expect_output("not a usable git repo" "the broken repo was not detected")
expect_marker(FALSE)
expect_enclosing_intact("after the refetch of the broken repo")
message(STATUS "OK: fetched-but-broken repo is refetched")

# leave the source tree clean
file(REMOVE_RECURSE ${_enclosing} ${_repo})
