cmake_minimum_required(VERSION 3.10)
project(test_project)

include(../../../../aui.boot.cmake)

auib_import(dep ${TEST_DEP_URL} VERSION ${TEST_DEP_SHA})
