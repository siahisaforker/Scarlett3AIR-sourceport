cmake_minimum_required(VERSION 3.20)
project(Sonic3AIR LANGUAGES C CXX)

get_filename_component(S3AIR_REPOSITORY_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
include("${S3AIR_REPOSITORY_ROOT}/cmake/Sonic3AIRProject.cmake")
