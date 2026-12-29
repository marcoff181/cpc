#pragma once

#include <stdbool.h>
#include <stddef.h>

typedef struct {
  const char *program;
  short lgK;
  long total, unique, warmup, measure;
} Args;

// Returns true on success. On failure, writes a message into err.
bool args_parse(int argc, char **argv, int world_size, Args *out, char *err,
                size_t err_len);
