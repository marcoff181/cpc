#include "utils/stats.h"
#include <math.h>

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
