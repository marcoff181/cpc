
#include "utils/runner.h"
#include "cpc/fm85.h"
#include <mpi.h>
#include <omp.h>
#include <stdio.h>
#include <stdlib.h>

int run(int argc, char **argv, RunFn run_once) {
  MPI_Init(&argc, &argv);
  fm85Init();

  int world_size, rank;
  MPI_Comm_size(MPI_COMM_WORLD, &world_size);
  MPI_Comm_rank(MPI_COMM_WORLD, &rank);

  // parse and validate arguments
  Args args;
  char err[256];
  if (!args_parse(argc, argv, world_size, &args, err, sizeof err)) {
    if (rank == 0)
      fprintf(stderr, "%s\n", err);
    MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
  }

  const int omp_threads = omp_get_max_threads();
  if (omp_threads > world_size) {
    if (rank == 0)
      fprintf(stderr, "more threads than MPI ranks but this algorithm does not "
                      "use openMP\n");
    MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
  }

  // One Stats per phase, in the same order as the fields of Timings
  // (update, merge, estimate, total), which is also the order of TSV_HEADER.
  Stats stats[TIMINGS_LEN] = {0};
  RunResult result;

  // skip `warmup` runs and do `measure` runs, saving timings to stats
  for (long i = 0; i < args.warmup + args.measure; i++) {
    result = run_once(rank, world_size, args);

    // keep, for each phase, the time of the slowest rank
    Timings slowest;
    MPI_Reduce(&result.t, &slowest, TIMINGS_LEN, MPI_DOUBLE, MPI_MAX, 0,
               MPI_COMM_WORLD);

    if (rank == 0 && i >= args.warmup) {
      const double *phase = (const double *)&slowest;
      for (int p = 0; p < TIMINGS_LEN; p++) {
        stats_add(&stats[p], phase[p]);
      }
    }
  }

  // print the tsv header with the combined timings
  if (rank == 0) {
    print_tsv(&args, &result, stats);
  }

  MPI_Finalize();
  return 0;
}
