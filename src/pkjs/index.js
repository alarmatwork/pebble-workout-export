// Phone side of Workout Export (PebbleKit JS). Uploads go to intervals.icu,
// Strava or both, as chosen in the settings.
// Protocol with the watch: see src/c/comm.h.

var store = require('./store');
var strava = require('./strava');
var intervals = require('./intervals');
var tcx = require('./tcx');
var configPage = require('./config_page');
var SPORTS = require('./sport_types.json');

var CMD_BEGIN = 1;
var CMD_CHUNK = 2;
var CMD_END = 3;
var CMD_SLEEP = 4;
var STATUS_PROGRESS = 1;
var STATUS_DONE = 2;
var STATUS_ERROR = 3;

var sportNames = {};
SPORTS.forEach(function (s) { sportNames[s.id] = s.name; });

// --- Messages to the watch (queued; the watch handles one at a time) ---------

var queue = [];
var sending = false;

function send(message) {
  queue.push(message);
  if (!sending) {
    sendNext();
  }
}

function sendNext() {
  var message = queue.shift();
  if (!message) {
    sending = false;
    return;
  }
  sending = true;
  Pebble.sendAppMessage(message, sendNext, function (e) {
    console.log('Send to watch failed: ' + JSON.stringify(e && e.error));
    sendNext();
  });
}

// Upload targets: the chosen services that are set up.
function readyTargets(settings, tokens) {
  var targets = [];
  if (settings.destinations.intervals && settings.intervalsApiKey) {
    targets.push({
      name: 'intervals.icu',
      upload: function (workout, name, onProgress, done) {
        intervals.upload(settings.intervalsApiKey, workout, name, onProgress, done);
      }
    });
  }
  if (settings.destinations.strava && tokens && tokens.refreshToken) {
    targets.push({ name: 'Strava', upload: strava.upload });
  }
  return targets;
}

// The watch's "connected" flag means "at least one chosen service is set up".
function isConnected(settings, tokens) {
  return readyTargets(settings, tokens).length > 0;
}

function joinNames(names) {
  return names.length > 1 ? names.slice(0, -1).join(', ') + ' and ' + names[names.length - 1] : names[0];
}

function sendSettings() {
  var settings = store.getSettings();
  var tokens = store.getTokens();
  send({
    Favorites: settings.favorites.join(','),
    DefaultRun: settings.defaults.run,
    DefaultWalk: settings.defaults.walk,
    DefaultWorkout: settings.defaults.workout,
    HideAutoWalks: settings.hideAutoWalks ? 1 : 0,
    ShowExported: settings.showExported ? 1 : 0,
    SyncSleep: sleepReady(settings) ? 1 : 0,
    StravaConnected: isConnected(settings, tokens) ? 1 : 0
  });
}

function sendStatus(status, text) {
  send({ Status: status, StatusText: String(text || '').slice(0, 120) });
}

// --- Workout upload ---------------------------------------------------------

var pending = null;

function handleWatchMessage(payload) {
  switch (payload.Command) {
    case CMD_BEGIN:
      pending = {
        start: payload.StartTime,
        end: payload.EndTime,
        pebbleActivity: payload.PebbleActivity,
        sportType: payload.SportType,
        distance: payload.DistanceM || 0,
        calories: payload.Calories || 0,
        heartRates: new Array(payload.Minutes),
        steps: new Array(payload.Minutes)
      };
      break;
    case CMD_CHUNK:
      if (!pending) {
        return;
      }
      var hr = payload.HeartRates || [];
      var steps = payload.Steps || [];
      for (var i = 0; i < hr.length; i++) {
        pending.heartRates[payload.ChunkOffset + i] = hr[i];
        pending.steps[payload.ChunkOffset + i] = steps[i] || 0;
      }
      break;
    case CMD_SLEEP:
      syncSleep(payload.SleepData || []);
      break;
    case CMD_END:
      if (pending) {
        var workout = pending;
        pending = null;
        uploadWorkout(workout);
      }
      break;
  }
}

function uploadWorkout(workout) {
  for (var i = 0; i < workout.heartRates.length; i++) {
    workout.heartRates[i] = workout.heartRates[i] || 0;
    workout.steps[i] = workout.steps[i] || 0;
  }
  var settings = store.getSettings();
  var name = tcx.activityName(workout.start, sportNames[workout.sportType] || workout.sportType);
  var targets = readyTargets(settings, store.getTokens());
  if (!targets.length) {
    sendStatus(STATUS_ERROR, settings.destinations.intervals || settings.destinations.strava
      ? 'Finish setting up intervals.icu or Strava in the app settings.'
      : 'Choose intervals.icu or Strava in the app settings.');
    return;
  }
  // Upload to each service in turn. Uploading again later is safe: both
  // services recognize a workout they already have.
  var uploaded = [];
  var already = [];
  var failed = [];
  var next = function (i) {
    if (i >= targets.length) {
      return finish();
    }
    var target = targets[i];
    target.upload(workout, name, function (text) {
      sendStatus(STATUS_PROGRESS, text);
    }, function (err, result) {
      if (err) {
        console.log(target.name + ' upload failed: ' + err.message);
        failed.push(target.name + ': ' + err.message);
      } else if (result.duplicate) {
        already.push(target.name);
      } else {
        uploaded.push(target.name);
      }
      next(i + 1);
    });
  };
  var finish = function () {
    var parts = [];
    if (uploaded.length) {
      parts.push(name + ' is on ' + joinNames(uploaded) + '.');
    }
    if (already.length) {
      parts.push((uploaded.length ? 'Already' : 'It was already') + ' on ' + joinNames(already) + '.');
    }
    if (failed.length) {
      // Not marked exported on the watch, so the user can try again.
      sendStatus(STATUS_ERROR, parts.concat(failed).join(' '));
    } else {
      sendStatus(STATUS_DONE, parts.join(' '));
    }
  };
  next(0);
}

// --- Sleep -------------------------------------------------------------------

function sleepReady(settings) {
  return !!(settings.syncSleep && settings.destinations.intervals && settings.intervalsApiKey);
}

function readUint32(bytes, offset) {
  return (bytes[offset] | (bytes[offset + 1] << 8) | (bytes[offset + 2] << 16)) +
    bytes[offset + 3] * 16777216;
}

// SleepDay records from the watch (src/c/sleep.h), 16 bytes each.
function decodeSleep(bytes) {
  var days = [];
  for (var offset = 0; offset + 16 <= bytes.length; offset += 16) {
    var date = String(readUint32(bytes, offset));
    days.push({
      id: date.slice(0, 4) + '-' + date.slice(4, 6) + '-' + date.slice(6, 8),
      sleepSecs: readUint32(bytes, offset + 4),
      restfulSecs: readUint32(bytes, offset + 8),
      avgSleepingHR: bytes[offset + 12]
    });
  }
  return days;
}

// Sends nights that are new or changed since the last sync to intervals.icu.
function syncSleep(bytes) {
  var settings = store.getSettings();
  if (!sleepReady(settings)) {
    return;
  }
  var sent = store.read('sleepSent') || {};
  var records = [];
  decodeSleep(bytes).forEach(function (day) {
    if (!day.sleepSecs) {
      return;
    }
    var record = { id: day.id, sleepSecs: day.sleepSecs };
    if (day.avgSleepingHR) {
      record.avgSleepingHR = day.avgSleepingHR;
    }
    var signature = record.sleepSecs + '/' + (record.avgSleepingHR || 0);
    if (sent[day.id] !== signature) {
      records.push({ record: record, signature: signature });
    }
  });
  if (!records.length) {
    return;
  }
  intervals.updateWellness(settings.intervalsApiKey, records.map(function (r) { return r.record; }), function (err) {
    if (err) {
      console.log('Sleep sync failed: ' + err.message);
      return;
    }
    records.forEach(function (r) { sent[r.record.id] = r.signature; });
    // Keep the last 40 days.
    Object.keys(sent).sort().slice(0, -40).forEach(function (id) { delete sent[id]; });
    store.write('sleepSent', sent);
    store.write('lastSleepSync', { at: Date.now(), nights: records.length });
    console.log('Sleep synced: ' + records.length + ' night(s).');
  });
}

// --- Settings page ----------------------------------------------------------

function randomNonce() {
  return Math.random().toString(36).slice(2) + Date.now().toString(36);
}

function applySettings(update) {
  var settings = store.getSettings();
  if (update.favorites) {
    settings.favorites = update.favorites.filter(function (id) { return sportNames[id]; });
  }
  if (update.defaults) {
    ['run', 'walk', 'workout'].forEach(function (key) {
      if (sportNames[update.defaults[key]]) {
        settings.defaults[key] = update.defaults[key];
      }
    });
  }
  if (update.hideAutoWalks !== undefined) {
    settings.hideAutoWalks = !!update.hideAutoWalks;
  }
  if (update.syncSleep !== undefined) {
    settings.syncSleep = !!update.syncSleep;
  }
  if (update.showExported !== undefined) {
    settings.showExported = !!update.showExported;
  }
  if (update.destinations) {
    settings.destinations = {
      intervals: !!update.destinations.intervals,
      strava: !!update.destinations.strava
    };
  }
  if (update.clientId !== undefined) {
    settings.clientId = update.clientId;
  }
  if (update.clientSecret) {
    settings.clientSecret = update.clientSecret;
  }
  if (update.callbackUrl) {
    settings.callbackUrl = update.callbackUrl;
  }
  store.saveSettings(settings);
}

function handleOAuth(result) {
  var state = null;
  try {
    state = JSON.parse(result.state || '');
  } catch (e) {
    state = null;
  }
  var expected = store.read('oauthNonce');
  store.write('oauthNonce', null);
  if (!state || !expected || state.n !== expected) {
    console.log('Ignoring Strava login with an unexpected state.');
    return;
  }
  applySettings({ favorites: state.f, defaults: state.d, destinations: state.t });

  if (result.error) {
    console.log('Strava login was cancelled: ' + result.error);
    sendSettings();
    return;
  }
  if (!/activity:write/.test(result.scope || '')) {
    console.log('Strava login is missing the activity:write permission.');
    notify('Strava', 'Please allow uploading activities when connecting.');
    sendSettings();
    return;
  }
  strava.exchangeCode(result.code, function (err, tokens) {
    if (err) {
      console.log('Strava token exchange failed: ' + err.message);
      notify('Strava', 'Connecting failed: ' + err.message);
    } else {
      notify('Strava', 'Connected' + (tokens.athlete ? ' as ' + tokens.athlete : '') + '.');
    }
    sendSettings();
  });
}

function notify(title, text) {
  try {
    Pebble.showSimpleNotificationOnPebble(title, text);
  } catch (e) {
    console.log(title + ': ' + text);
  }
}

Pebble.addEventListener('showConfiguration', function () {
  var settings = store.getSettings();
  var tokens = store.getTokens();
  var nonce = randomNonce();
  store.write('oauthNonce', nonce);
  var publicSettings = {
    destinations: settings.destinations,
    intervalsAthlete: settings.intervalsAthlete,
    clientId: settings.clientId,
    callbackUrl: settings.callbackUrl,
    favorites: settings.favorites,
    defaults: settings.defaults,
    hideAutoWalks: settings.hideAutoWalks,
    showExported: settings.showExported,
    syncSleep: settings.syncSleep
  };
  Pebble.openURL(configPage.build({
    sports: SPORTS,
    settings: publicSettings,
    hasSecret: !!settings.clientSecret,
    hasIntervalsKey: !!settings.intervalsApiKey,
    connected: !!(tokens && tokens.refreshToken),
    athlete: tokens && tokens.athlete,
    lastSleepSync: store.read('lastSleepSync'),
    nonce: nonce,
    scope: strava.SCOPE
  }));
});

Pebble.addEventListener('webviewclosed', function (e) {
  if (!e || !e.response) {
    return;
  }
  var result;
  try {
    result = JSON.parse(decodeURIComponent(e.response));
  } catch (err) {
    try {
      result = JSON.parse(e.response);
    } catch (err2) {
      console.log('Could not read settings result.');
      return;
    }
  }
  if (result.action === 'oauth') {
    handleOAuth(result);
    return;
  }
  if (result.settings) {
    applySettings(result.settings);
  }
  if (result.action === 'disconnect') {
    strava.disconnect(sendSettings);
  } else if (result.action === 'intervals-remove') {
    var cleared = store.getSettings();
    cleared.intervalsApiKey = '';
    cleared.intervalsAthlete = '';
    store.saveSettings(cleared);
    sendSettings();
  } else if (result.settings && result.settings.intervalsApiKey) {
    var key = result.settings.intervalsApiKey;
    intervals.verify(key, function (err, athlete) {
      if (err) {
        notify('intervals.icu', err.message);
      } else {
        var settings = store.getSettings();
        settings.intervalsApiKey = key;
        settings.intervalsAthlete = athlete;
        store.saveSettings(settings);
        notify('intervals.icu', 'Connected' + (athlete ? ' as ' + athlete : '') + '.');
      }
      sendSettings();
    });
  } else if (result.settings && result.settings.refreshToken) {
    strava.connectWithRefreshToken(result.settings.refreshToken, function (err, tokens) {
      if (err) {
        notify('Strava', err.message);
      } else {
        notify('Strava', 'Connected' + (tokens.athlete ? ' as ' + tokens.athlete : '') + '.');
      }
      sendSettings();
    });
  } else {
    sendSettings();
  }
});

Pebble.addEventListener('appmessage', function (e) {
  handleWatchMessage(e.payload || {});
});

Pebble.addEventListener('ready', function () {
  sendSettings();
});
