# App store listing

Files to upload at the Pebble developer dashboard (https://developer.rePebble.com/dashboard).

| File | Use |
| --- | --- |
| `icon_large_144.png` | Large icon, 144×144 |
| `icon_small_80.png` | Small icon, 80×80 |
| `banner_720x320.png` | Banner, 720×320 |
| `screenshots/<platform>_*.png` | Up to 5 screenshots per platform, exact display size |

Screenshot names start with the platform name. Upload each to its platform:

| Prefix | Watches | Size | Screen |
| --- | --- | --- | --- |
| `basalt_` | Pebble Time, Pebble Time Steel | 144×168 | Color, rectangular |
| `chalk_` | Pebble Time Round | 180×180 | Color, round |
| `diorite_` | Pebble 2 (SE and HR) | 144×168 | Black and white, rectangular |
| `flint_` | Pebble 2 Duo | 144×168 | Black and white, rectangular |
| `emery_` | Pebble Time 2 | 200×228 | Color, rectangular |
| `gabbro_` | Pebble Round 2 | 260×260 | Color, round |

Each has three: `_1_list` (workout list), `_2_sport` (sport type picker) and
`_3_done` (upload finished). The original Pebble and Pebble Steel (`aplite`)
aren't supported; they have no heart rate or Health API.

Screenshots come from a build with sample workouts:

```sh
DEMO=1 pebble build    # never publish this build
pebble install --emulator emery
pebble screenshot --emulator emery --no-open screenshots/emery_1_list.png
```

## Listing text

**Name:** Workout Export

**Category:** Health & Fitness

**Website / source code:** https://github.com/alarmatwork/pebble-workout-export

**Description:**

Export workouts from the Pebble's built-in Workout app to intervals.icu (free), Strava or both, with heart rate, duration, steps, distance and calories.

- Pick a workout from the last 7 days and choose the sport type on the watch.
- Set your favorite sport types and a default for Run, Walk and Open Workout in the settings.
- Exported workouts get a check mark, and uploading the same one twice is detected.
- A small background worker saves each day's workouts, because Pebble Health only keeps today's sessions available to apps.

Setup: create a free intervals.icu account, copy the API key from Settings → Developer Settings, and paste it in this app's settings in the Pebble phone app. Strava also works, but Strava only allows API access for accounts with a subscription, and you need your own Strava API app.

Privacy: workouts go straight from your phone to the services you choose. Your API key is stored only in the Pebble app on your phone.

Heart rate is one reading per minute, as stored by Pebble Health. There is no GPS track.

**Release notes (1.0):** First app store release.
