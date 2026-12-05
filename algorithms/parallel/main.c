#include <inttypes.h>
#include <mpi.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#include "cpc/common.h"
#include "cpc/fm85.h"
#include "cpc/icon.h"
#include <sys/types.h>
#include <xxhash.h>

#define HASH_SEED 37 // TODO: move to caller


struct timespec monotonic_now(void) {
  struct timespec timestamp;
  if (clock_gettime(CLOCK_MONOTONIC, &timestamp) != 0) {
    perror("clock_gettime");
    exit(EXIT_FAILURE);
  }
  return timestamp;
}

double elapsed_seconds(struct timespec start, struct timespec end) {
  return (double)(end.tv_sec - start.tv_sec) +
         (double)(end.tv_nsec - start.tv_nsec) / 1e9;
}

int main(int argc, char **argv) {
  MPI_Init(NULL, NULL);

  int world_size, rank;

  MPI_Comm_size(MPI_COMM_WORLD, &world_size);
  MPI_Comm_rank(MPI_COMM_WORLD, &rank);

  if (argc != 6) {
    if (rank == 0) {
      fprintf(stderr,
        "Usage: %s <total_count> <unique_count> <lgK> <warmup_runs> "
        "<measurement_runs> \n",
        argv[0]);
    }
    MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
  }

  // parse argv
  long total = strtol(argv[1], NULL, 10);
  long unique = strtol(argv[2], NULL, 10);
  long lgK = strtol(argv[3], NULL, 10);
  long warmup = strtol(argv[4], NULL, 10);
  long measure = strtol(argv[5], NULL, 10);

  // validate arguments
  if (total <= 0 || unique <= 0 || warmup < 0 || measure <= 0) {
    if (rank == 0) fprintf(stderr, "Error: make sure total_count, unique, and measure > 0, and warmup >= 0\n");
    MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
  }
  if (unique > total) {
    if (rank == 0) fprintf(stderr, "Error: more unique items than total\n");
    MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
  }
  if (lgK < 4 || lgK > 26) {
    if (rank == 0) fprintf(stderr, "Error: lgK must be an integer between 4 and 26\n");
    MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
  }

  long K = 1 << lgK;

  fm85Init();
  FM85 *sketch = fm85Make(lgK);

  U64 x;
  // fake stream: a loop over the naturals up to world_size*n is split
  // between processes
  for (U64 i = rank * total; i < (rank * total) + total; i++) {
    // as long as n>m the unique count is guaranteed to be m
    x = i % unique;
    XXH128_hash_t hash = XXH3_128bits_withSeed(&x, sizeof(U64), HASH_SEED);
    fm85Update(sketch, hash.low64, hash.high64);
  }

  // get bitmap matrix (K rows, where a row is a U64)
  U64 *local = bitMatrixOfSketch(sketch);

  U64 *merged = NULL;
  if (rank == 0)
    merged = malloc(K * sizeof(U64));

  // OR the rows of the matrix while sending them over
  MPI_Reduce(local, merged, (int)K, MPI_UINT64_T, MPI_BOR, 0, MPI_COMM_WORLD);

  // count the ones
  if (rank == 0) {
    U64 coupons = 0;
    for (int i = 0; i < K; i++) {
      // your compiler supports this, right? ;)
      coupons += __builtin_popcountll(merged[i]);
    }

    double estimate = getIconEstimate(lgK, coupons);
    struct timespec estimated = monotonic_now();

    printf("Input:\n");
    printf("  total count:  %ld\n", total);
    printf("  unique count: %ld\n", unique);
    printf("  lgK:          %ld\n", lgK);
    printf("  warmup runs:  %ld\n", warmup);
    printf("  measurements: %ld\n", measure);

    printf("Coupons:  %" PRId64 "\n", coupons);
    printf("Estimate: %lf\n", estimate);
    // TODO: print all input parameters here + result and decide on a format
  }

  fm85Free(sketch);
  free(local);
  if (rank == 0) free(merged);
  MPI_Finalize();
  return 0;
}
