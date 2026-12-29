#include <inttypes.h>
#include <mpi.h>
#include <omp.h>
#include <stdio.h>
#include <stdlib.h>

#include "cpc/common.h"
#include "cpc/fm85.h"
#include "cpc/icon.h"
#include "utils/args.h"
#include "utils/stats.h"
#include <xxhash.h>

#define HASH_SEED 37 // TODO: move to caller

/*
 * Output contract (read by the experiment scripts):
 * rank 0 prints  a single tsv line containing results. Keep in sync between
 * different implementations:
 * algo items unique lgK warmup measure C estimate
 * t_update_mean t_update_stdv t_merge_mean t_merge_stdv
 * t_estimate_mean t_estimate_stdv t_total_mean t_total_stdv
 */

static RunResult run_once(int rank, int world_size, long total, long unique,
                          Short lgK) {
  RunResult result = {0};
  double t0;

  MPI_Barrier(MPI_COMM_WORLD);
  const double start = MPI_Wtime();

  /* --- update ---------------------------------------------------------- */
  t0 = start;

  // Split data points evenly among processes (main() checks divisibility)
  long chunk_size = total / world_size;
  long K = 1L << lgK;
  FM85 *sketch = fm85Make(lgK);

  // fake stream: a range of natural numbers, folded to `unique` values
  for (U64 i = (U64)rank * (U64)chunk_size;
       i < (U64)(rank + 1) * (U64)chunk_size; i++) {
    U64 x = i % (U64)unique;
    XXH128_hash_t hash = XXH3_128bits_withSeed(&x, sizeof(U64), HASH_SEED);
    fm85Update(sketch, hash.low64, hash.high64);
  }

  result.t.update = MPI_Wtime() - t0;

  /* --- merge ----------------------------------------------------------- */
  MPI_Barrier(MPI_COMM_WORLD);
  t0 = MPI_Wtime();

  // bitmap matrix: K rows, one U64 per row
  U64 *local_bitmap = bitMatrixOfSketch(sketch);
  U64 *merged_bitmap = NULL;
  if (rank == 0) {
    merged_bitmap = malloc((size_t)K * sizeof(U64));
  }

  // OR the rows of the matrix while sending them over
  MPI_Reduce(local_bitmap, merged_bitmap, (int)K, MPI_UINT64_T, MPI_BOR, 0,
             MPI_COMM_WORLD);

  result.t.merge = MPI_Wtime() - t0;

  /* --- estimate -------------------------------------------------------- */
  MPI_Barrier(MPI_COMM_WORLD);
  t0 = MPI_Wtime();

  if (rank == 0) {
    int64_t coupons = 0;
    for (long i = 0; i < K; i++) {
      coupons += __builtin_popcountll(merged_bitmap[i]);
    }
    result.coupons = coupons;
    result.estimate = getIconEstimate(lgK, coupons);
  }

  double t1 = MPI_Wtime();
  result.t.estimate = t1 - t0;
  result.t.total = t1 - start;

  fm85Free(sketch);
  free(local_bitmap);
  free(merged_bitmap); // free(NULL) is safe (no-op) on ranks != 0

  return result;
}

int main(int argc, char **argv) {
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
    result = run_once(rank, world_size, args.total, args.unique, args.lgK);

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
    printf("%s\t%ld\t%ld\t%d\t%ld\t%ld\t%" PRId64 "\t%.3f", argv[0], args.total,
           args.unique, args.lgK, args.warmup, args.measure,
           (int64_t)result.coupons, result.estimate);
    for (int p = 0; p < TIMINGS_LEN; p++) {
      printf("\t%.9f\t%.9f", stats[p].mean, stats_stdev(&stats[p]));
    }
    printf("\n");
  }

  MPI_Finalize();
  return 0;
}
