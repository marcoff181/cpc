#pragma once

#include <stddef.h>
#include <stdint.h>

#include "utils/args.h"

typedef struct {
  long n;      // number of values added so far
  double mean; // mean of the values added so far
  double m2;   // sum of squared differences from the mean
} Stats;

void stats_add(Stats *s, double value);

// Sample standard deviation (divides by n - 1); 0 when n < 2.
double stats_stdev(const Stats *s);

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
  int64_t coupons; // valid on rank 0 only
  double estimate; // valid on rank 0 only
  Timings t;
} RunResult;

void print_tsv(const Args *args, RunResult *res, const Stats *stats);
