cmake_minimum_required(VERSION 3.24 FATAL_ERROR)

if(NOT OE_BUILD_PLATFORM STREQUAL "android")
    add_executable(Mm6MapCheck Mm6MapCheck.cpp)
    target_link_libraries(Mm6MapCheck PUBLIC engine_serialization engine utility)
    target_check_style(Mm6MapCheck)
endif()
