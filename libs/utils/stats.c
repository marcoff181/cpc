#include <inttypes.h>
#include <math.h>
#include <stdio.h>

#include "utils/stats.h"

void stats_add(Stats *s, double value) {
  s->n++;
  double delta = value - s->mean;
  s->mean += delta / (double)s->n;
  s->m2 += delta * (value - s->mean);
}

// Sample standard deviation (divides by n - 1); 0 when n < 2.
double stats_stdev(const Stats *s) {
  return s->n > 1 ? sqrt(s->m2 / (double)(s->n - 1)) : 0.0;
}

void print_tsv(const Args *args, RunResult *res, const Stats *stats) {
  printf("%s\t%ld\t%ld\t%d\t%ld\t%ld\t%" PRId64 "\t%.3f", args->program,
         args->total, args->unique, (int)args->lgK, args->warmup, args->measure,
         res->coupons, res->estimate);
  for (int i = 0; i < TIMINGS_LEN; i++)
    printf("\t%.9f\t%.9f", stats[i].mean, stats_stdev(&stats[i]));
  printf("\n");
}
