/* Example usage of the CPC sketch library by Lang.
This code estimate the number of distinct IPv4 addresses
in a given text file (one address per line). */

#include <arpa/inet.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cpc/fm85.h"
#include "cpc/icon.h"

#include "xxhash.h"

#define HASH_SEED 37

static double now_seconds(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

int main(int argc, char **argv) {
  if (argc != 3) {
    fprintf(stderr, "Usage: %s <input-file> <lgK>\n", argv[0]);
    return EXIT_FAILURE;
  }

  /* The supported range is dictated by the cpc library (see fm85.c) */
  char *end;
  long lgK = strtol(argv[2], &end, 10);
  if (lgK < 4 || lgK > 26) {
    fprintf(stderr, "Error: lgK must be an integer between 4 and 26\n");
    return EXIT_FAILURE;
  }

  FILE *f = fopen(argv[1], "r");
  if (!f) {
    perror(argv[1]);
    return EXIT_FAILURE;
  }

  double start = now_seconds();

  fm85Init();
  FM85 *sketch = fm85Make((Short)lgK);

  char buf[32];
  struct in_addr ip;

  // Read the input file, line by line
  unsigned line = 1;
  while (fgets(buf, sizeof buf, f)) {
    buf[strcspn(buf, "\r\n")] = '\0';
    if (inet_pton(AF_INET, buf, &ip) != 1) {
      fprintf(stderr, "Failed to read IPv4 at line %u\n", line);
      return EXIT_FAILURE;
    }
    XXH128_hash_t h = XXH3_128bits_withSeed(&ip, sizeof ip, HASH_SEED);
    fm85Update(sketch, h.low64, h.high64);

    line++;
  }

  if (ferror(f)) {
    perror("Failed to read input file");
    return EXIT_FAILURE;
  }
  fclose(f);

  printf("Input:           %s\n", argv[1]);
  printf("lgK:             %ld\n", lgK);
  printf("Coupons:         %" PRId64 "\n", (int64_t)sketch->numCoupons);
  printf("Estimate:        %lf\n", getIconEstimate(sketch->lgK, sketch->numCoupons));
  printf("End-to-end time: %.9f s\n", now_seconds() - start);

  fm85Free(sketch);
  return 0;
}
