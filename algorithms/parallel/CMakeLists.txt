add_executable(parallel main.c)
target_link_libraries(parallel PRIVATE stats cpc xxhash MPI::MPI_C OpenMP::OpenMP_C)
