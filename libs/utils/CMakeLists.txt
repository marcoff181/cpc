add_library(utils STATIC stats.c args.c runner.c)

target_include_directories(utils PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(utils
    PUBLIC cpc MPI::MPI_C OpenMP::OpenMP_C)
