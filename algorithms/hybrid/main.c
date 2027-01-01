#include <mpi.h>
#include <omp.h>
#include <stdio.h>
#include <stdlib.h>

#include "cpc/common.h"
#include "cpc/fm85.h"
#include "cpc/icon.h"
#include "utils/args.h"
#include "utils/runner.h"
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

static RunResult run_once(int rank, int world_size, int omp_threads,
                          Args args) {
  RunResult result = {0};
  double t0;

  int total_threads = omp_threads * world_size;

  MPI_Barrier(MPI_COMM_WORLD);
  const double start = MPI_Wtime();

  /* --- update (plus omp merge) ------------------------------------------ */
  t0 = start;

  long K = 1L << args.lgK;

  U64 *local_bitmap = (U64 *)malloc((size_t)(K * sizeof(U64)));
  assert(local_bitmap != NULL);
  for (int i = 0; i < K; i++) {
    local_bitmap[i] = 0;
  }

  U64 **bitmaps = malloc(omp_threads * sizeof(U64 *));
  assert(bitmaps != NULL);

  #pragma omp parallel num_threads(omp_threads)
  {

    int team_number = omp_get_thread_num();
    int thread_rank = rank * omp_threads + team_number;
    U64 begin = (U64)args.total * thread_rank / total_threads;
    U64 end = (U64)args.total * (thread_rank + 1) / total_threads;

    FM85 *thread_sketch = fm85Make(args.lgK);

    // fake stream: a range of natural numbers, folded to `unique` values
    for (U64 i = begin; i < end; i++) {
      U64 x = i % (U64)args.unique;
      XXH128_hash_t hash = XXH3_128bits_withSeed(&x, sizeof(U64), HASH_SEED);
      fm85Update(thread_sketch, hash.low64, hash.high64);
    }

    bitmaps[team_number] = bitMatrixOfSketch(thread_sketch);
    fm85Free(thread_sketch);

    /* --- merge -------------------------------------------------------- */
    #pragma omp barrier
    #pragma omp master // makes only thread with team id 0 execute this block
    {
      result.t.update = MPI_Wtime() - t0;
      MPI_Barrier(MPI_COMM_WORLD);
      t0 = MPI_Wtime();
    }
    #pragma omp barrier

    #pragma omp for schedule(static)
    for (int i = 0; i < K; i++) {
      U64 word = 0;
      for (int t = 0; t < omp_threads; t++)
        word |= bitmaps[t][i];
      local_bitmap[i] = word;
    }
    free(bitmaps[team_number]);
  }
  free(bitmaps);

  MPI_Barrier(MPI_COMM_WORLD);

  // bitmap matrix: K rows, one U64 per row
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
    result.estimate = getIconEstimate(args.lgK, coupons);
  }

  double t1 = MPI_Wtime();
  result.t.estimate = t1 - t0;
  result.t.total = t1 - start;

  free(local_bitmap);
  free(merged_bitmap); // free(NULL) is safe (no-op) on ranks != 0

  return result;
}

int main(int argc, char **argv) { run(argc, argv, run_once); }
