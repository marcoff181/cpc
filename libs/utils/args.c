#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#include "utils/args.h"

#define FAIL(...) return snprintf(err, err_len, __VA_ARGS__), false

bool args_parse(int argc, char **argv, int world_size, Args *out, char *err,
                size_t err_len) {
  if (argc != 6)
    FAIL("Usage: %s <total_count> <unique_count> <lgK> "
         "<warmup_runs> <measurement_runs>",
         argv[0]);

  long v[5];
  for (int i = 0; i < 5; i++) {
    char *end;
    errno = 0;
    v[i] = strtol(argv[i + 1], &end, 10);
    if (errno || end == argv[i + 1] || *end)
      FAIL("Error: '%s' is not a valid integer", argv[i + 1]);
  }
  const long total = v[0], unique = v[1], lgK = v[2], warmup = v[3],
             measure = v[4];

  if (total <= 0 || unique <= 0 || unique > total || warmup < 0 || measure <= 0)
    FAIL("Error: need 0 < unique <= total, warmup >= 0, measure > 0");
  if (lgK < 4 || lgK > 26) // range supported by cpc
    FAIL("Error: lgK must be between 4 and 26");
  if (total % world_size != 0)
    FAIL("Error: total (%ld) is not divisible by %d processes", total,
         world_size);

  *out = (Args){
      .program = argv[0],
      .lgK = (short)lgK,
      .total = total,
      .unique = unique,
      .warmup = warmup,
      .measure = measure,
  };
  return true;
}
