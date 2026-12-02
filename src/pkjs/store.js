// Settings and Strava tokens, kept in the Pebble phone app's localStorage.

var DEFAULT_CALLBACK_URL = 'https://alarmatwork.github.io/pebble-workout-export/strava-callback.html';

var DEFAULT_SETTINGS = {
  // Services to upload to; each one that is set up gets every workout.
  destinations: { intervals: true, strava: false },
  intervalsApiKey: '',
  intervalsAthlete: '',
  clientId: '',
  clientSecret: '',
  callbackUrl: DEFAULT_CALLBACK_URL,
  favorites: ['Run', 'Walk', 'Ride', 'Hike', 'WeightTraining', 'Workout'],
  defaults: { run: 'Run', walk: 'Walk', workout: 'Workout' },
  hideAutoWalks: false,
  showExported: false,
  syncSleep: false
};

function read(key) {
  try {
    var raw = localStorage.getItem(key);
    return raw ? JSON.parse(raw) : null;
  } catch (e) {
    return null;
  }
}

function write(key, value) {
  if (value === null) {
    localStorage.removeItem(key);
  } else {
    localStorage.setItem(key, JSON.stringify(value));
  }
}

function getSettings() {
  var stored = read('settings') || {};
  var settings = {};
  Object.keys(DEFAULT_SETTINGS).forEach(function (key) {
    settings[key] = stored[key] !== undefined ? stored[key] : DEFAULT_SETTINGS[key];
  });
  // Before 1.5 there was a single `destination`.
  var d = stored.destinations || (stored.destination === 'strava'
    ? { intervals: false, strava: true } : DEFAULT_SETTINGS.destinations);
  settings.destinations = { intervals: !!d.intervals, strava: !!d.strava };
  settings.defaults = {
    run: (stored.defaults && stored.defaults.run) || DEFAULT_SETTINGS.defaults.run,
    walk: (stored.defaults && stored.defaults.walk) || DEFAULT_SETTINGS.defaults.walk,
    workout: (stored.defaults && stored.defaults.workout) || DEFAULT_SETTINGS.defaults.workout
  };
  return settings;
}

function saveSettings(settings) {
  write('settings', settings);
}

function getTokens() {
  return read('stravaTokens');
}

function saveTokens(tokens) {
  write('stravaTokens', tokens);
}

module.exports = {
  DEFAULT_CALLBACK_URL: DEFAULT_CALLBACK_URL,
  getSettings: getSettings,
  saveSettings: saveSettings,
  getTokens: getTokens,
  saveTokens: saveTokens,
  read: read,
  write: write
};
