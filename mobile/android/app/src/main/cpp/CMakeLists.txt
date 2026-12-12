cmake_minimum_required(VERSION 3.18.1)

project("aegisrt_mobile")

add_library(
    aegisrt_mobile
    SHARED
    aegisrt_mobile.c
    ../../../../../../core/grid-search.c
    ../../../../../../core/focus-af.c
    ../../../../../../core/ego-motion.c
)

find_library(
    log-lib
    log
)

target_link_libraries(
    aegisrt_mobile
    ${log-lib}
    m
)