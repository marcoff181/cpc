add_library(stats STATIC stats.c)

target_include_directories(stats PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# sqrt() from libm
# target_link_libraries(stats PRIVATE m)

