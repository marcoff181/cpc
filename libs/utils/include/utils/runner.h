#pragma once

#include "utils/args.h"
#include "utils/stats.h"

typedef RunResult (*RunFn)(int rank, int world_size, int omp_threads,
                           Args args);

int run(int argc, char **argv, RunFn run_once);
