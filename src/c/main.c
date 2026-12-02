#include <pebble.h>
#include "comm.h"
#include "settings.h"
#include "sports.h"
#include "workouts.h"
#include "ui.h"

#ifdef DEMO_SCREENSHOTS
#define DEMO_MODE true
#else
#define DEMO_MODE false
#endif

// ---------------------------------------------------------------------------
// Shared state

static Workout s_workouts[WORKOUT_NEW_MAX_COUNT];
static Workout s_selected;  // workout being exported

static void prv_workout_title(const Workout *w, char *buf, size_t size) {
  int minutes = (int)((w->end - w->start + 30) / 60);
  if (minutes >= 60) {
    snprintf(buf, size, "%s %dh %02dm", workouts_activity_name(w->activity), minutes / 60, minutes % 60);
  } else {
    snprintf(buf, size, "%s %d min", workouts_activity_name(w->activity), minutes);
  }
}

static int8_t prv_default_sport(const Workout *w) {
  Settings *s = settings_get();
  switch (w->activity) {
    case HealthActivityRun: return s->default_run;
    case HealthActivityWalk: return s->default_walk;
    default: return s->default_workout;
  }
}

static Window *s_all_window;
static Window *s_sport_window;

// ---------------------------------------------------------------------------
// Progress window

static Window *s_progress_window;
static Layer *s_progress_icon;
static TextLayer *s_progress_title;
static TextLayer *s_progress_text;
static CommStatus s_progress_status;
static char s_progress_title_buf[48];
static char s_progress_buf[128];

#define LARGE_SCREEN (PBL_DISPLAY_WIDTH >= 200)

// Green check when done, red cross on error, a gray ring while working.
static void prv_icon_update(Layer *layer, GContext *gctx) {
  GRect bounds = layer_get_bounds(layer);
  GPoint c = grect_center_point(&bounds);
  int16_t r = bounds.size.h / 2 - 1;
  graphics_context_set_antialiased(gctx, true);
  if (s_progress_status == CommStatusProgress) {
    graphics_context_set_stroke_color(gctx, PBL_IF_COLOR_ELSE(GColorLightGray, GColorBlack));
    graphics_context_set_stroke_width(gctx, 3);
    graphics_draw_circle(gctx, c, r - 1);
    return;
  }
  bool done = s_progress_status == CommStatusDone;
  graphics_context_set_fill_color(gctx, done ? PBL_IF_COLOR_ELSE(GColorIslamicGreen, GColorBlack)
                                             : PBL_IF_COLOR_ELSE(GColorRed, GColorBlack));
  graphics_fill_circle(gctx, c, r);
  graphics_context_set_stroke_color(gctx, GColorWhite);
  graphics_context_set_stroke_width(gctx, LARGE_SCREEN ? 5 : 4);
  int16_t k = r / 2;
  if (done) {
    graphics_draw_line(gctx, GPoint(c.x - k, c.y), GPoint(c.x - k / 3, c.y + k * 2 / 3));
    graphics_draw_line(gctx, GPoint(c.x - k / 3, c.y + k * 2 / 3), GPoint(c.x + k, c.y - k * 2 / 3));
  } else {
    graphics_draw_line(gctx, GPoint(c.x - k * 2 / 3, c.y - k * 2 / 3), GPoint(c.x + k * 2 / 3, c.y + k * 2 / 3));
    graphics_draw_line(gctx, GPoint(c.x + k * 2 / 3, c.y - k * 2 / 3), GPoint(c.x - k * 2 / 3, c.y + k * 2 / 3));
  }
}

static void prv_on_status(CommStatus status, const char *text) {
  if (!s_progress_window) {
    return;
  }
  s_progress_status = status;
  switch (status) {
    case CommStatusDone:
      snprintf(s_progress_title_buf, sizeof(s_progress_title_buf), "Uploaded");
      vibes_short_pulse();
      break;
    case CommStatusError:
      snprintf(s_progress_title_buf, sizeof(s_progress_title_buf), "Upload failed");
      vibes_double_pulse();
      break;
    default:
      break;
  }
  snprintf(s_progress_buf, sizeof(s_progress_buf), "%s", text);
  text_layer_set_text(s_progress_title, s_progress_title_buf);
  text_layer_set_text(s_progress_text, s_progress_buf);
  layer_mark_dirty(s_progress_icon);
}

static void prv_progress_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);
  bool large = LARGE_SCREEN;
  int side = PBL_IF_ROUND_ELSE(large ? 30 : 20, 8);
  int top = PBL_IF_ROUND_ELSE(large ? 30 : 18, large ? 16 : 10);
  int icon = large ? 56 : 44;
  int title_h = large ? 36 : 30;
  int width = bounds.size.w - 2 * side;

  s_progress_icon = layer_create(GRect((bounds.size.w - icon) / 2, top, icon, icon));
  layer_set_update_proc(s_progress_icon, prv_icon_update);
  layer_add_child(root, s_progress_icon);

  int y = top + icon + 2;
  s_progress_title = text_layer_create(GRect(side, y, width, title_h));
  text_layer_set_font(s_progress_title,
                      fonts_get_system_font(large ? FONT_KEY_GOTHIC_28_BOLD : FONT_KEY_GOTHIC_24_BOLD));
  text_layer_set_text_alignment(s_progress_title, GTextAlignmentCenter);
  text_layer_set_overflow_mode(s_progress_title, GTextOverflowModeTrailingEllipsis);
  text_layer_set_text(s_progress_title, s_progress_title_buf);
  layer_add_child(root, text_layer_get_layer(s_progress_title));

  y += title_h;
  s_progress_text = text_layer_create(GRect(side, y, width, bounds.size.h - y));
  text_layer_set_font(s_progress_text,
                      fonts_get_system_font(large ? FONT_KEY_GOTHIC_24 : FONT_KEY_GOTHIC_18));
  text_layer_set_text_alignment(s_progress_text, GTextAlignmentCenter);
  text_layer_set_overflow_mode(s_progress_text, GTextOverflowModeWordWrap);
  text_layer_set_text(s_progress_text, s_progress_buf);
  layer_add_child(root, text_layer_get_layer(s_progress_text));
}

static void prv_progress_unload(Window *window) {
  comm_cancel_upload();
  layer_destroy(s_progress_icon);
  text_layer_destroy(s_progress_title);
  text_layer_destroy(s_progress_text);
  window_destroy(s_progress_window);
  s_progress_window = NULL;
}

// Drop the sport menus so Back from the result returns to the workout list.
static void prv_remove_sport_windows(void *context) {
  if (s_all_window) {
    window_stack_remove(s_all_window, false);
  }
  if (s_sport_window) {
    window_stack_remove(s_sport_window, false);
  }
}

static void prv_start_upload(int sport_index) {
  const SportType *sport = sports_get(sport_index);
  if (!sport) {
    return;
  }
  snprintf(s_progress_title_buf, sizeof(s_progress_title_buf), "%s", sport->name);
  snprintf(s_progress_buf, sizeof(s_progress_buf), "Reading workout...");
  s_progress_status = CommStatusProgress;

  s_progress_window = window_create();
  window_set_window_handlers(s_progress_window, (WindowHandlers){
      .load = prv_progress_load,
      .unload = prv_progress_unload,
  });
  window_stack_push(s_progress_window, true);
  // Deferred: this runs inside a menu's click handler, so the menu must not
  // be destroyed yet.
  app_timer_register(0, prv_remove_sport_windows, NULL);

#ifdef DEMO_SCREENSHOTS
  prv_on_status(CommStatusDone, "Morning Run is on intervals.icu.");
  return;
#endif
  if (!settings_get()->strava_connected) {
    prv_on_status(CommStatusError, "Not set up yet. Open its settings in the Pebble phone app.");
    return;
  }
  comm_start_upload(&s_selected, sport->id, prv_on_status);
}

// ---------------------------------------------------------------------------
// All sport types window

static MenuLayer *s_all_menu;

static uint16_t prv_all_rows(MenuLayer *menu, uint16_t section, void *ctx) {
  return (uint16_t)sports_count();
}

static void prv_all_draw(GContext *gctx, const Layer *cell, MenuIndex *index, void *ctx) {
  ui_draw_row(gctx, cell, sports_get(index->row)->name, NULL);
}

static int16_t prv_all_height(MenuLayer *menu, MenuIndex *index, void *ctx) {
  return ui_row_height(false);
}

static void prv_all_select(MenuLayer *menu, MenuIndex *index, void *ctx) {
  prv_start_upload(index->row);
}

static void prv_all_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_all_menu = menu_layer_create(layer_get_bounds(root));
  menu_layer_set_callbacks(s_all_menu, NULL, (MenuLayerCallbacks){
      .get_num_rows = prv_all_rows,
      .draw_row = prv_all_draw,
      .get_cell_height = prv_all_height,
      .select_click = prv_all_select,
  });
  ui_style_menu(s_all_menu);
  menu_layer_set_click_config_onto_window(s_all_menu, window);
  layer_add_child(root, menu_layer_get_layer(s_all_menu));
}

static void prv_all_unload(Window *window) {
  menu_layer_destroy(s_all_menu);
  window_destroy(s_all_window);
  s_all_window = NULL;
}

static void prv_push_all_window(void) {
  s_all_window = window_create();
  window_set_window_handlers(s_all_window, (WindowHandlers){
      .load = prv_all_load,
      .unload = prv_all_unload,
  });
  window_stack_push(s_all_window, true);
}

// ---------------------------------------------------------------------------
// Sport type picker: default first, then favorites, then "More types..."

static MenuLayer *s_sport_menu;
static uint8_t s_sport_rows[MAX_FAVORITES + 1];
static int s_sport_row_count;
static int8_t s_sport_default;
static char s_sport_header[40];

static void prv_build_sport_rows(void) {
  Settings *s = settings_get();
  s_sport_row_count = 0;
  s_sport_default = prv_default_sport(&s_selected);
  if (s_sport_default >= 0) {
    s_sport_rows[s_sport_row_count++] = (uint8_t)s_sport_default;
  }
  for (int i = 0; i < s->favorite_count && s_sport_row_count < (int)ARRAY_LENGTH(s_sport_rows); i++) {
    if (s->favorites[i] != s_sport_default) {
      s_sport_rows[s_sport_row_count++] = s->favorites[i];
    }
  }
}

// Last row: "Ignore" for a new workout, "Don't ignore" for an ignored one.
static bool prv_has_ignore_row(void) {
  return s_selected.state != WorkoutStateExported;
}

static uint16_t prv_sport_rows(MenuLayer *menu, uint16_t section, void *ctx) {
  return (uint16_t)(s_sport_row_count + 1 + (prv_has_ignore_row() ? 1 : 0));
}

static int16_t prv_sport_header_height(MenuLayer *menu, uint16_t section, void *ctx) {
  return ui_header_height();
}

static void prv_sport_draw_header(GContext *gctx, const Layer *cell, uint16_t section, void *ctx) {
  ui_draw_header(gctx, cell, s_sport_header);
}

static void prv_sport_draw(GContext *gctx, const Layer *cell, MenuIndex *index, void *ctx) {
  if (index->row > s_sport_row_count) {
    bool ignored = s_selected.state == WorkoutStateIgnored;
    ui_draw_row(gctx, cell, ignored ? "Don't ignore" : "Ignore",
                ignored ? "Back to the list" : "Don't export");
    return;
  }
  if (index->row == s_sport_row_count) {
    ui_draw_row(gctx, cell, "More types...", NULL);
    return;
  }
  int sport = s_sport_rows[index->row];
  const char *subtitle = (sport == s_sport_default) ? "Default" : NULL;
  ui_draw_row(gctx, cell, sports_get(sport)->name, subtitle);
}

static int16_t prv_sport_height(MenuLayer *menu, MenuIndex *index, void *ctx) {
  bool is_default = index->row < s_sport_row_count && s_sport_rows[index->row] == s_sport_default;
  return ui_row_height(is_default || index->row > s_sport_row_count);
}

static void prv_sport_select(MenuLayer *menu, MenuIndex *index, void *ctx) {
  if (index->row > s_sport_row_count) {
    workouts_set_ignored(s_selected.start, s_selected.state == WorkoutStateNew);
    // The list reloads when it reappears, so the workout moves.
    window_stack_remove(s_sport_window, true);
  } else if (index->row == s_sport_row_count) {
    prv_push_all_window();
  } else {
    prv_start_upload(s_sport_rows[index->row]);
  }
}

static void prv_sport_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_sport_menu = menu_layer_create(layer_get_bounds(root));
  menu_layer_set_callbacks(s_sport_menu, NULL, (MenuLayerCallbacks){
      .get_num_rows = prv_sport_rows,
      .get_header_height = prv_sport_header_height,
      .draw_header = prv_sport_draw_header,
      .draw_row = prv_sport_draw,
      .get_cell_height = prv_sport_height,
      .select_click = prv_sport_select,
  });
  ui_style_menu(s_sport_menu);
  menu_layer_set_click_config_onto_window(s_sport_menu, window);
  layer_add_child(root, menu_layer_get_layer(s_sport_menu));
}

static void prv_sport_unload(Window *window) {
  menu_layer_destroy(s_sport_menu);
  window_destroy(s_sport_window);
  s_sport_window = NULL;
}

static void prv_push_sport_window(void) {
  prv_build_sport_rows();
  prv_workout_title(&s_selected, s_sport_header, sizeof(s_sport_header));
  s_sport_window = window_create();
  window_set_window_handlers(s_sport_window, (WindowHandlers){
      .load = prv_sport_load,
      .unload = prv_sport_unload,
  });
  window_stack_push(s_sport_window, true);
}

// ---------------------------------------------------------------------------
// Workout list windows: the main list shows the last workouts not exported
// yet. When enabled in the settings, "Exported" and "Ignored" rows at the end
// open lists of those.

typedef struct {
  Window *window;
  MenuLayer *menu;
  WorkoutState state;
  Workout *items;
  int count;
  const char *title;
} WorkoutList;

static Workout s_exported[WORKOUT_MAX_COUNT];
static Workout s_ignored[WORKOUT_MAX_COUNT];

static WorkoutList s_new_list = {.state = WorkoutStateNew, .items = s_workouts, .title = "Not exported"};
static WorkoutList s_done_list = {.state = WorkoutStateExported, .items = s_exported, .title = "Exported"};
static WorkoutList s_ignored_list = {.state = WorkoutStateIgnored, .items = s_ignored, .title = "Ignored"};

// Sub-lists in the order of their rows on the main list.
static WorkoutList *const s_sub_lists[] = {&s_done_list, &s_ignored_list};

static void prv_push_list_window(WorkoutList *list);

static void prv_close_empty_lists(void *data) {
  for (unsigned i = 0; i < ARRAY_LENGTH(s_sub_lists); i++) {
    WorkoutList *list = s_sub_lists[i];
    if (list->window && list->count == 0 && window_stack_get_top_window() == list->window) {
      window_stack_remove(list->window, true);
    }
  }
}

static void prv_reload_workouts(void) {
#ifdef DEMO_SCREENSHOTS
  time_t today = time_start_of_today();
  s_workouts[0] = (Workout){.start = today + 7 * 3600 + 15 * 60, .end = today + 7 * 3600 + 57 * 60,
                            .activity = HealthActivityRun};
  s_workouts[1] = (Workout){.start = today - 20 * 3600 + 5 * 60, .end = today - 19 * 3600 + 20 * 60,
                            .activity = HealthActivityWalk};
  s_new_list.count = 2;
  s_exported[0] = (Workout){.start = today - 6 * 3600 + 30 * 60, .end = today - 5 * 3600 + 35 * 60,
                            .activity = HealthActivityOpenWorkout, .state = WorkoutStateExported};
  s_exported[1] = (Workout){.start = today - 36 * 3600 + 10 * 60, .end = today - 36 * 3600 + 45 * 60,
                            .activity = HealthActivityWalk, .state = WorkoutStateExported};
  s_done_list.count = 2;
  s_ignored[0] = (Workout){.start = today - 30 * 3600 + 20 * 60, .end = today - 30 * 3600 + 32 * 60,
                           .activity = HealthActivityWalk, .state = WorkoutStateIgnored};
  s_ignored_list.count = 1;
#else
  s_new_list.count = workouts_load(s_workouts, WORKOUT_NEW_MAX_COUNT, WorkoutStateNew);
  bool show = settings_get()->show_exported;
  for (unsigned i = 0; i < ARRAY_LENGTH(s_sub_lists); i++) {
    WorkoutList *list = s_sub_lists[i];
    list->count = show ? workouts_load(list->items, WORKOUT_MAX_COUNT, list->state) : 0;
  }
#endif
  if (s_new_list.menu) {
    menu_layer_reload_data(s_new_list.menu);
  }
  for (unsigned i = 0; i < ARRAY_LENGTH(s_sub_lists); i++) {
    if (s_sub_lists[i]->menu) {
      menu_layer_reload_data(s_sub_lists[i]->menu);
    }
  }
  // A list left empty (its last workout moved, or the setting was turned off)
  // closes. Deferred, since this can run inside a window's appear handler.
  app_timer_register(0, prv_close_empty_lists, NULL);
}

// Main list rows: workouts (or one "No new workouts" row), then a row for
// each non-empty sub-list.
static int prv_new_workout_rows(void) {
  return s_new_list.count > 0 ? s_new_list.count : 1;
}

static WorkoutList *prv_sub_list_at(int row) {
  int n = row - prv_new_workout_rows();
  for (unsigned i = 0; i < ARRAY_LENGTH(s_sub_lists); i++) {
    if (s_sub_lists[i]->count > 0 && n-- == 0) {
      return s_sub_lists[i];
    }
  }
  return NULL;
}

static uint16_t prv_list_rows(MenuLayer *menu, uint16_t section, void *ctx) {
  WorkoutList *list = ctx;
  if (list != &s_new_list) {
    return (uint16_t)list->count;
  }
  int rows = prv_new_workout_rows();
  for (unsigned i = 0; i < ARRAY_LENGTH(s_sub_lists); i++) {
    rows += s_sub_lists[i]->count > 0 ? 1 : 0;
  }
  return (uint16_t)rows;
}

static int16_t prv_list_header_height(MenuLayer *menu, uint16_t section, void *ctx) {
  return ui_header_height();
}

static void prv_list_draw_header(GContext *gctx, const Layer *cell, uint16_t section, void *ctx) {
  WorkoutList *list = ctx;
  bool set_up = settings_get()->strava_connected || DEMO_MODE;
  ui_draw_header(gctx, cell, (list == &s_new_list && !set_up) ? "Not set up" : list->title);
}

static void prv_draw_workout(GContext *gctx, const Layer *cell, const Workout *w) {
  char title[40];
  char when[24];
  prv_workout_title(w, title, sizeof(title));
  strftime(when, sizeof(when), clock_is_24h_style() ? "%a %d %b %H:%M" : "%a %d %b %I:%M%p",
           localtime(&w->start));
  switch (w->state) {
    case WorkoutStateExported: ui_draw_done_row(gctx, cell, title, when); break;
    case WorkoutStateIgnored: ui_draw_dim_row(gctx, cell, title, when); break;
    default: ui_draw_row(gctx, cell, title, when); break;
  }
}

static void prv_list_draw(GContext *gctx, const Layer *cell, MenuIndex *index, void *ctx) {
  WorkoutList *list = ctx;
  WorkoutList *sub = list == &s_new_list ? prv_sub_list_at(index->row) : NULL;
  if (sub) {
    char count[24];
    snprintf(count, sizeof(count), sub->count == 1 ? "%d workout" : "%d workouts", sub->count);
    ui_draw_row(gctx, cell, sub->title, count);
  } else if (list->count == 0) {
    ui_draw_row(gctx, cell, "No new workouts", "in the last 7 days");
  } else {
    prv_draw_workout(gctx, cell, &list->items[index->row]);
  }
}

static int16_t prv_list_height(MenuLayer *menu, MenuIndex *index, void *ctx) {
  return ui_row_height(true);
}

static void prv_list_select(MenuLayer *menu, MenuIndex *index, void *ctx) {
  WorkoutList *list = ctx;
  WorkoutList *sub = list == &s_new_list ? prv_sub_list_at(index->row) : NULL;
  if (sub) {
    prv_push_list_window(sub);
  } else if (index->row < list->count) {
    s_selected = list->items[index->row];
    prv_push_sport_window();
  }
}

static void prv_list_load(Window *window) {
  WorkoutList *list = window_get_user_data(window);
  Layer *root = window_get_root_layer(window);
  list->menu = menu_layer_create(layer_get_bounds(root));
  menu_layer_set_callbacks(list->menu, list, (MenuLayerCallbacks){
      .get_num_rows = prv_list_rows,
      .get_header_height = prv_list_header_height,
      .draw_header = prv_list_draw_header,
      .draw_row = prv_list_draw,
      .get_cell_height = prv_list_height,
      .select_click = prv_list_select,
  });
#if defined(PBL_COLOR)
  menu_layer_set_highlight_colors(list->menu, GColorOrange, GColorWhite);
#endif
  ui_style_menu(list->menu);
  menu_layer_set_click_config_onto_window(list->menu, window);
  layer_add_child(root, menu_layer_get_layer(list->menu));
}

static void prv_list_appear(Window *window) {
  prv_reload_workouts();
}

static void prv_list_unload(Window *window) {
  WorkoutList *list = window_get_user_data(window);
  menu_layer_destroy(list->menu);
  list->menu = NULL;
  window_destroy(list->window);
  list->window = NULL;
}

static void prv_push_list_window(WorkoutList *list) {
  list->window = window_create();
  window_set_user_data(list->window, list);
  window_set_window_handlers(list->window, (WindowHandlers){
      .load = prv_list_load,
      .appear = prv_list_appear,
      .unload = prv_list_unload,
  });
  window_stack_push(list->window, true);
}

static bool s_sleep_sent;

static void prv_on_settings(void) {
  // The phone sends settings every time the app starts; sleep goes once per run.
  if (settings_get()->sync_sleep && !s_sleep_sent && !DEMO_MODE) {
    s_sleep_sent = true;
    comm_send_sleep();
  }
  // Settings can change which workouts are listed.
  if (s_new_list.menu) {
    prv_reload_workouts();
  }
}

// ---------------------------------------------------------------------------

int main(void) {
  settings_load();
  comm_init(prv_on_settings);
  // The worker keeps a copy of each day's workouts (see session_cache.h).
  if (!DEMO_MODE && !app_worker_is_running()) {
    app_worker_launch();
  }
  prv_push_list_window(&s_new_list);
  app_event_loop();
  comm_cancel_upload();
}
