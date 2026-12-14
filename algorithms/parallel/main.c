#include <inttypes.h>
#include <mpi.h>
#include <omp.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#include "cpc/common.h"
#include "cpc/fm85.h"
#include "cpc/icon.h"
#include <xxhash.h>

#define HASH_SEED 37 // TODO: move to caller

/*
 * Output contract (read by the experiment scripts):
 * rank 0 prints one TSV (tab-separated) header line, then a single
 * line containing results. Keep TSV_HEADER and the printf in main()
 * in sync.
 */
#define TSV_HEADER \
    "algo\tnp\tomp_threads\titems\tunique\tlgK\t" \
    "C\testimate\t" \
    "t_update_mean\tt_update_stdv\t" \
    "t_merge_mean\tt_merge_stdv\t" \
    "t_estimate_mean\tt_estimate_stdv\t" \
    "t_total_mean\tt_total_stdv"

// Only doubles, so it can be reduced over MPI as a flat array of doubles.
// After the reduction each field holds the time of the slowest rank.
typedef struct {
    double update;   // sketch creation + hashing + fm85Update
    double merge;    // bitMatrixOfSketch + MPI_Reduce(BOR)
    double estimate; // popcount + ICON estimate (rank 0 only)
    double total;    // whole iteration, barriers included
} Timings;

#define TIMINGS_LEN ((int)(sizeof(Timings) / sizeof(double)))
// Timings is read as a plain array of doubles (MPI_Reduce, stats loop)
_Static_assert(sizeof(Timings) == TIMINGS_LEN * sizeof(double),
               "Timings must contain only doubles, without padding");

typedef struct {
    Long coupons;    // valid on rank 0 only
    double estimate; // valid on rank 0 only
    Timings t;
} RunResult;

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
        Long coupons = 0;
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


// Running mean and variance (Welford's algorithm): numerically stable and
// needs no array of samples. Feed values with stats_add(), read the results
// with stats_stdev() once all values have been added.
typedef struct {
    long n;      // number of values added so far
    double mean; // mean of the values added so far
    double m2;   // sum of squared differences from the mean
} Stats;

static void stats_add(Stats *s, double value) {
    s->n++;
    double delta = value - s->mean;
    s->mean += delta / (double)s->n;
    s->m2 += delta * (value - s->mean);
}

// Sample standard deviation (divides by n - 1); 0 when n < 2.
static double stats_stdev(const Stats *s) {
    return s->n > 1 ? sqrt(s->m2 / (double)(s->n - 1)) : 0.0;
}


int main(int argc, char **argv) {
    MPI_Init(&argc, &argv);

    int world_size, rank;
    MPI_Comm_size(MPI_COMM_WORLD, &world_size);
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);

    if (argc != 6) {
        if (rank == 0) {
            fprintf(stderr,
                    "Usage: %s <total_count> <unique_count> <lgK> "
                    "<warmup_runs> <measurement_runs>\n",
                    argv[0]);
        }
        MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
    }

    long total = strtol(argv[1], NULL, 10);
    long unique = strtol(argv[2], NULL, 10);
    long lgK_arg = strtol(argv[3], NULL, 10);
    long warmup = strtol(argv[4], NULL, 10);
    long measure = strtol(argv[5], NULL, 10);

    if (total <= 0 || unique <= 0 || warmup < 0 || measure <= 0) {
        if (rank == 0)
            fprintf(stderr, "Error: total_count, unique_count and "
                            "measurement_runs must be > 0, warmup_runs >= 0\n");
        MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
    }
    if (unique > total) {
        if (rank == 0)
            fprintf(stderr, "Error: more unique items than total\n");
        MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
    }
    // The supported range is dictated by the cpc library (see fm85.c)
    if (lgK_arg < 4 || lgK_arg > 26) {
        if (rank == 0)
            fprintf(stderr, "Error: lgK must be an integer between 4 and 26\n");
        MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
    }
    if (total % world_size != 0) {
        if (rank == 0)
            fprintf(stderr, "Error: total_count (%ld) is not divisible by the "
                            "number of processes (%d)\n",
                    total, world_size);
        MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
    }
    Short lgK = (Short)lgK_arg;

    fm85Init();

    const int omp_threads = omp_get_max_threads();

    // One Stats per phase, in the same order as the fields of Timings
    // (update, merge, estimate, total), which is also the order of TSV_HEADER.
    Stats stats[TIMINGS_LEN] = {0};
    RunResult result;

    for (long i = 0; i < warmup + measure; i++) {
        result = run_once(rank, world_size, total, unique, lgK);

        // keep, for each phase, the time of the slowest rank
        Timings slowest;
        MPI_Reduce(&result.t, &slowest, TIMINGS_LEN, MPI_DOUBLE, MPI_MAX, 0,
                   MPI_COMM_WORLD);

        if (rank == 0 && i >= warmup) {
            const double *phase = (const double *)&slowest;
            for (int p = 0; p < TIMINGS_LEN; p++) {
                stats_add(&stats[p], phase[p]);
            }
        }
    }

    if (rank == 0) {
        printf("%s\n", TSV_HEADER);
        printf("%s\t%d\t%d\t%ld\t%ld\t%d\t%" PRId64 "\t%.3f", argv[0],
               world_size, omp_threads, total, unique, (int)lgK,
               (int64_t)result.coupons, result.estimate);
        for (int p = 0; p < TIMINGS_LEN; p++) {
            printf("\t%.9f\t%.9f", stats[p].mean, stats_stdev(&stats[p]));
        }
        printf("\n");
    }

    MPI_Finalize();
    return 0;
}
