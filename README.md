<img src="assets/icon.svg" width="64" height="64" alt="">

# Pebble Workout Export

Export workouts recorded with the Pebble's built-in **Workout** app to
[intervals.icu](https://intervals.icu), Strava or both, with heart rate, steps,
distance and calories. You choose the sport type on the watch, from favorites
you pick in the app's settings.

**[Get it on the Pebble app store](https://apps.repebble.com/c000e1fd8c424cf79ae4e8ce)**,
or open that link on your phone to install it with the Pebble app.

## How it works

1. Record a workout with the built-in Workout app (Run, Walk or Open Workout).
2. Open **Workout Export** on the watch. It lists the last 10 workouts from
   the last 7 days that are not exported yet.
3. Pick a workout, then a sport type. Your default for that Pebble workout type
   is first, then your favorites, then **More types…** with every type.
4. The phone uploads it to every service you checked in the settings and set
   up. The watch vibrates when it's done, and the workout leaves the list.
   If one service fails, the watch says so and keeps the workout on the list;
   exporting it again is safe, because both services recognize a workout they
   already have.

The watch keeps per-minute history for about a week, so export within a few days.

Pebble Health only tells apps about **today's** workouts; at midnight the watch
forgets earlier sessions. So Workout Export runs a small background worker that
copies each day's workouts to storage every 5 minutes. It starts the first time
you open the app. Workouts recorded before that, on an earlier day, can't be
listed. A watch runs one background worker at a time, so if another app's worker
is running, the watch asks which one to keep.

## Install

Install it from the
[Pebble app store](https://apps.repebble.com/c000e1fd8c424cf79ae4e8ce). That's
the official download.

You can also download a `.pbw` from
[Releases](https://github.com/alarmatwork/pebble-workout-export/releases)
and open it with the Pebble app (sideloaded apps show a generic icon in the
phone app), or build it yourself with the
[Pebble SDK](https://developer.repebble.com/sdk/):

```sh
pebble build
pebble install --phone <your phone's IP>   # or open build/*.pbw on the phone
```

## Setup with intervals.icu (default)

1. On intervals.icu, open **Settings**. Near the bottom, under
   **Developer Settings**, copy your **API key**.
2. In the Pebble phone app, open **Workout Export → Settings**. Under
   **Upload to**, check **intervals.icu**, paste the API key and tap **Save**.
   The phone checks the key and shows "Connected as …".
3. Choose your **favorite sport types** and their order, and a **default** for
   each Pebble workout type (for example Open Workout → Weight Training). Tap **Save**.

intervals.icu uses the same sport type names as Strava. Types it doesn't know
(Basketball, Cricket, Dance, Physical Therapy, Volleyball) are saved as "Other".

### Sleep

Check **Upload sleep** in the intervals.icu section of the settings. Each time
you open the app on the watch, the last 7 nights go to intervals.icu's
wellness data: sleep time and average heart rate while asleep. A night counts
toward the day you wake up, as on the watch. Only new or changed nights are
sent, and intervals.icu changes only those two fields, so anything else in
your wellness data stays. If another service (Garmin, Oura, …) also sends
sleep to intervals.icu, the two overwrite each other.

## Setup with Strava

Strava only serves API apps whose owner has an **active Strava subscription**.
Without one, every request fails with `403 Application Status Inactive`.

1. **Callback page.** Strava sends you back to a web page after you log in.
   [`docs/strava-callback.html`](docs/strava-callback.html) hands the one-time
   login code to the Pebble app and holds no secrets. It's served by GitHub Pages
   (**Settings → Pages → `main` / `/docs`**) at
   `https://alarmatwork.github.io/pebble-workout-export/strava-callback.html`,
   the app's default callback URL.
2. **Strava API app.** At [strava.com/settings/api](https://www.strava.com/settings/api),
   create an app and set **Authorization Callback Domain** to `alarmatwork.github.io`.
3. **Settings.** Under **Upload to**, check **Strava** (and keep
   **intervals.icu** checked to upload to both). Under **Strava API app**, enter the
   Client ID and Client Secret and tap **Save**. Open the settings again and tap
   **Connect with Strava**, logging in with email and password.
   If the login page fails inside the Pebble app, open **Or paste a refresh token**
   and paste a `refresh_token` you created yourself with `curl`
   (authorize with `scope=activity:write,activity:read_all`, then exchange the code
   at `https://www.strava.com/oauth/token`).

## What gets uploaded

- A TCX file with one point per minute: heart rate and distance.
- Distance is the watch's step-based estimate, spread across the workout by steps.
- Calories are the watch's active calories.
- The name follows Strava's style, e.g. "Evening Weight Training".
- There is no GPS map; the watch doesn't record location.
- Uploading the same workout twice is detected and reported as "already on …".

Heart rate is one reading per minute, because that is what Pebble Health stores.

## Notes

- The list shows the last 10 workouts that are not exported yet. To drop one
  without exporting it, pick it and choose **Ignore** at the end of the sport
  type menu.
- To get to exported and ignored workouts (for example to export one again),
  turn on **Show exported and ignored workouts** in the settings: **Exported**
  and **Ignored** items at the end of the list open them. Pick an ignored
  workout and choose **Don't ignore** to put it back on the list.
- Runs and walks that the watch detected on its own also appear in the list,
  because Pebble Health reports them the same way as workouts. To hide the
  automatic walks, turn on **Hide walks the watch detected on its own** in the
  settings. Automatic sessions always start on a whole minute, while the Workout
  app starts at the second you press Start, so a manual walk that happens to
  start at :00 is hidden too (about 1 in 60).
- API keys and the Strava Client Secret are stored only in the Pebble app's
  storage on your phone.

## Project layout

| Path | What |
| --- | --- |
| `src/c/main.c` | Watch UI: workout list, sport type picker, upload progress |
| `src/c/workouts.c` | Reads workouts and per-minute data from Pebble Health |
| `src/c/comm.c` | Sends workout data to the phone, receives settings and status |
| `src/c/ui.c` | Menu drawing with larger fonts |
| `src/c/settings.c` | Favorites and defaults cached on the watch |
| `src/common/session_cache.c` | Keeps workouts and sleep sessions after the watch drops them at midnight |
| `src/c/sleep.c` | Nightly sleep totals and average heart rate while asleep |
| `worker_src/c/worker.c` | Background worker that fills the session cache |
| `src/pkjs/index.js` | Phone side: message handling, settings, upload flow |
| `src/pkjs/intervals.js` | intervals.icu upload |
| `src/pkjs/strava.js` | Strava OAuth and upload |
| `src/pkjs/tcx.js` | Builds the TCX workout file |
| `src/pkjs/http.js` | HTTP helpers (requests, multipart, base64) |
| `src/pkjs/config_page.js` | The settings page |
| `src/pkjs/sport_types.json` | Sport types (the watch's list is generated from it at build time) |
| `store/` | App store icons, banner, screenshots and listing text |
| `docs/strava-callback.html` | Strava OAuth callback page for GitHub Pages |
