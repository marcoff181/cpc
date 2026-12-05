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


// Only doubles, so it can be reduced over MPI as a flat array of doubles.
typedef struct {
    double update;
    double merge;
    double estimate;
    double total;
} Timings;

#define TIMINGS_LEN (sizeof(Timings) / sizeof(double))

typedef struct {
    U64 coupons;
    double estimate;
    Timings t;
} RunResult;


RunResult run_once(int rank, long total, long unique, long lgK) {
    double t0 = 0.0, t1 = 0.0;

    long K = 1 << lgK;
    FM85 *sketch = fm85Make(lgK);

    RunResult result = {0};

    U64 x;
    // fake stream: a loop over the naturals up to world_size*n is split
    // between processes
    t0 = MPI_Wtime();
    for (U64 i = rank * total; i < (rank * total) + total; i++) {
        // as long as n > m the unique count is guaranteed to be m
        x = i % unique;
        XXH128_hash_t hash = XXH3_128bits_withSeed(&x, sizeof(U64), HASH_SEED);
        fm85Update(sketch, hash.low64, hash.high64);
    }
    t1 = MPI_Wtime();
    result.t.update = t1 - t0;

    t0 = MPI_Wtime();
    // get bitmap matrix (K rows, where a row is a U64)
    U64 *local = bitMatrixOfSketch(sketch);

    U64 *merged = NULL;
    if (rank == 0) {
        merged = malloc(K * sizeof(U64));
    }

    // OR the rows of the matrix while sending them over
    MPI_Reduce(local, merged, (int)K, MPI_UINT64_T, MPI_BOR, 0, MPI_COMM_WORLD);
    t1 = MPI_Wtime();
    result.t.merge = t1 - t0;

    t0 = MPI_Wtime();
    // count the ones
    if (rank == 0) {
        U64 coupons = 0;
        for (int i = 0; i < K; i++) {
            // your compiler supports this, right? ;)
            coupons += __builtin_popcountll(merged[i]);
        }
        free(merged);

        result.coupons = coupons;
        result.estimate = getIconEstimate(lgK, coupons);
    }
    t1 = MPI_Wtime();
    result.t.estimate = t1 - t0;

    result.t.total = result.t.update + result.t.merge + result.t.estimate;

    fm85Free(sketch);
    free(local);

    return result;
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
    long total   = strtol(argv[1], NULL, 10);
    long unique  = strtol(argv[2], NULL, 10);
    long lgK     = strtol(argv[3], NULL, 10);
    long warmup  = strtol(argv[4], NULL, 10);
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
    
    fm85Init();
    if (rank == 0) printf("Coupons\t Estimate\t Update (s)\t Merge (s)\t Estimate (s)\t Total (s)\n");

    for (long i = 0; i < warmup + measure; i++) {
        MPI_Barrier(MPI_COMM_WORLD);
        RunResult result = run_once(rank, total, unique, lgK);

        // slowest rank for each phase
        Timings max;
        MPI_Reduce(&result.t, &max, TIMINGS_LEN, MPI_DOUBLE, MPI_MAX, 0,
                   MPI_COMM_WORLD);

        // skip warmup runs, master rank reports results
        if (i >= warmup && rank == 0) {
            printf("%" PRIu64 "\t %lf\t %lf\t %lf\t %lf\t %lf\n",
                   result.coupons, result.estimate, max.update, max.merge,
                   max.estimate, max.total);
        }
    }

    MPI_Finalize();
    return 0;
}
