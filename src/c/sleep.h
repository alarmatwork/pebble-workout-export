#pragma once
#include <pebble.h>

// Nightly sleep from Pebble Health, for intervals.icu's wellness records.
// Pebble counts a night toward the day you wake up (sleep ending before 9pm),
// which matches intervals.icu.

#define SLEEP_SYNC_DAYS 7

typedef struct __attribute__((packed)) {
  uint32_t date;        // local day as YYYYMMDD
  uint32_t sleep_s;     // total sleep
  uint32_t restful_s;   // deep ("restful") sleep
  uint8_t avg_hr;       // average heart rate while asleep, 0 = unknown
  uint8_t reserved[3];
} SleepDay;

// Fills `out` with the last SLEEP_SYNC_DAYS days that have sleep, newest
// first. Returns the count.
int sleep_collect(SleepDay *out, int max);
