cmake_minimum_required(VERSION 3.7)
project(Filters)

include(filters.cmake)

add_definitions(-fpic)

SET(MPEGDMX_SRC
        ${CMAKE_CURRENT_SOURCE_DIR}/dmx_m2ts.c
        ${CMAKE_CURRENT_SOURCE_DIR}/es_probe.c
        ${CMAKE_CURRENT_SOURCE_DIR}/mpegts.c
        ${CMAKE_CURRENT_SOURCE_DIR}/dmx_mpegps.c
        ${CMAKE_CURRENT_SOURCE_DIR}/mpeg2_ps.c
        ${CMAKE_CURRENT_SOURCE_DIR}/media_extract.c
)

SET(MPEGDMX_INC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

add_filter(mpegdmx
        "${MPEGDMX_SRC}"
        ""
        []
        ""
        "${MPEGDMX_INC}"
        ""
        "1")
