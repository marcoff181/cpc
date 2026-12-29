add_executable(hybrid main.c)
target_link_libraries(hybrid PRIVATE utils cpc xxhash MPI::MPI_C OpenMP::OpenMP_C)
