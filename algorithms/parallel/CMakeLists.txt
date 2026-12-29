add_executable(parallel main.c)
target_link_libraries(parallel PRIVATE utils cpc xxhash MPI::MPI_C OpenMP::OpenMP_C)
