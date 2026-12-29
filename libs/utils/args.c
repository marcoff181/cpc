#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#include "utils/args.h"

#define FAIL(...)                                                              \
  do {                                                                         \
    snprintf(err, err_len, __VA_ARGS__);                                       \
    return false;                                                              \
  } while (0)

// Accepts only a whole base-10 integer that fits in a long
static bool parse_long(const char *s, long *out) {
  char *end;
  errno = 0;
  *out = strtol(s, &end, 10);
  return errno == 0 && end != s && *end == '\0';
}

bool args_parse(int argc, char **argv, int world_size, Args *out, char *err,
                size_t err_len) {
  if (argc != 6)
    FAIL("Usage: %s <total_count> <unique_count> <lgK> "
         "<warmup_runs> <measurement_runs>",
         argv[0]);

  long *fields[] = {&out->total, &out->unique, &out->lgK, &out->warmup,
                    &out->measure};
  for (int i = 0; i < 5; i++)
    if (!parse_long(argv[i + 1], fields[i]))
      FAIL("Error: '%s' is not a valid integer", argv[i + 1]);

  if (out->total <= 0 || out->unique <= 0 || out->warmup < 0 ||
      out->measure <= 0)
    FAIL("Error: total_count, unique_count and measurement_runs must be > 0, "
         "warmup_runs >= 0");
  if (out->unique > out->total)
    FAIL("Error: more unique items than total");
  // The supported range is dictated by the cpc library (see fm85.c)
  if (out->lgK < 4 || out->lgK > 26)
    FAIL("Error: lgK must be an integer between 4 and 26");
  if (out->total % world_size != 0)
    FAIL("Error: total_count (%ld) is not divisible by the number of "
         "processes (%d)",
         out->total, world_size);

  return true;
}
