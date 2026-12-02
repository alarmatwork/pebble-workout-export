#include "sleep.h"
#include "../common/session_cache.h"

#define HISTORY_CHUNK 60
// A sleep session ending after 9pm counts toward the next day.
#define DAY_CUTOFF_SECONDS (21 * SECONDS_PER_HOUR)

static time_t prv_midnight(int days_ago) {
  time_t now = time(NULL);
  struct tm day = *localtime(&now);
  day.tm_mday -= days_ago;
  day.tm_hour = 0;
  day.tm_min = 0;
  day.tm_sec = 0;
  return mktime(&day);
}

static bool prv_in_sessions(const CachedSession *sessions, int count, time_t minute) {
  for (int i = 0; i < count; i++) {
    if (minute >= (time_t)sessions[i].start &&
        minute < (time_t)sessions[i].start + sessions[i].minutes * 60) {
      return true;
    }
  }
  return false;
}

// Average heart rate over the minutes inside the given sleep sessions. The
// sessions may overlap (the watch can revise a night), so each minute counts once.
static uint8_t prv_average_hr(const CachedSession *sessions, int count, HealthMinuteData *chunk) {
  if (count == 0) {
    return 0;
  }
  time_t first = (time_t)sessions[0].start;
  time_t last = first;
  for (int i = 0; i < count; i++) {
    time_t start = (time_t)sessions[i].start;
    time_t end = start + sessions[i].minutes * 60;
    if (start < first) first = start;
    if (end > last) last = end;
  }
  first -= first % 60;
  uint32_t sum = 0;
  uint32_t samples = 0;
  time_t cursor = first;
  while (cursor < last) {
    time_t chunk_start = cursor;
    time_t chunk_end = last;
    uint32_t n = health_service_get_minute_history(chunk, HISTORY_CHUNK, &chunk_start, &chunk_end);
    if (n == 0 || chunk_end <= cursor) {
      break;
    }
    for (uint32_t i = 0; i < n; i++) {
      time_t minute = chunk_start + (time_t)i * 60;
      if (!chunk[i].is_invalid && chunk[i].heart_rate_bpm > 0 &&
          prv_in_sessions(sessions, count, minute)) {
        sum += chunk[i].heart_rate_bpm;
        samples++;
      }
    }
    cursor = chunk_end;
  }
  return samples ? (uint8_t)((sum + samples / 2) / samples) : 0;
}

int sleep_collect(SleepDay *out, int max) {
  session_cache_snapshot();
  static CachedSession cached[SESSION_CACHE_MAX];
  int total = session_cache_load(cached, SESSION_CACHE_MAX);
  static CachedSession night[16];
  HealthMinuteData *chunk = malloc(HISTORY_CHUNK * sizeof(HealthMinuteData));

  int count = 0;
  for (int d = 0; d < SLEEP_SYNC_DAYS && count < max; d++) {
    time_t start = prv_midnight(d);
    time_t end = prv_midnight(d - 1);
    HealthValue sleep_s = health_service_sum(HealthMetricSleepSeconds, start, end);
    if (sleep_s <= 0) {
      continue;
    }
    HealthValue restful_s = health_service_sum(HealthMetricSleepRestfulSeconds, start, end);

    // The night's sleep sessions: those ending between 9pm the day before and 9pm.
    time_t window_start = prv_midnight(d + 1) + DAY_CUTOFF_SECONDS;
    time_t window_end = start + DAY_CUTOFF_SECONDS;
    int n = 0;
    for (int i = 0; i < total && n < (int)ARRAY_LENGTH(night); i++) {
      time_t session_end = (time_t)cached[i].start + cached[i].minutes * 60;
      if (cached[i].code == SESSION_CODE_SLEEP && session_end >= window_start &&
          session_end < window_end) {
        night[n++] = cached[i];
      }
    }

    struct tm *day = localtime(&start);
    out[count++] = (SleepDay){
        .date = (uint32_t)((day->tm_year + 1900) * 10000 + (day->tm_mon + 1) * 100 + day->tm_mday),
        .sleep_s = (uint32_t)sleep_s,
        .restful_s = restful_s > 0 ? (uint32_t)restful_s : 0,
        .avg_hr = chunk ? prv_average_hr(night, n, chunk) : 0,
    };
  }
  free(chunk);
  return count;
}
