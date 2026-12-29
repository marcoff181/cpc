#include <math.h>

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
