/**
 * @fileoverview Status page: the "on the reader now" card and a bar chart of
 * minutes per day for the selected tag. Data comes from the Flask JSON API
 * (see web/app.py for the shapes); Chart.js is loaded globally by index.html.
 */

/** How often the "on the reader now" card refreshes. */
const ACTIVE_REFRESH_MS = 5000;

/** How often the chart refreshes; the C++ app writes the DB once a minute. */
const CHART_REFRESH_MS = 60000;

const activeText = /** @type {!HTMLElement} */ (
  document.getElementById('active-text'));
const tagSelect = /** @type {!HTMLSelectElement} */ (
  document.getElementById('tag-select'));
const daysSelect = /** @type {!HTMLSelectElement} */ (
  document.getElementById('days-select'));
const chartMessage = /** @type {!HTMLElement} */ (
  document.getElementById('chart-message'));
const chartCanvas = /** @type {!HTMLCanvasElement} */ (
  document.getElementById('daily-chart'));
const statsText = /** @type {!HTMLElement} */ (
  document.getElementById('stats-text'));

/** @type {?Chart} Created on the first chart refresh. */
let dailyChart = null;

/**
 * Fetches a URL and parses its JSON body.
 * @param {string} url
 * @return {!Promise<*>}
 * @throws {!Error} If the request fails or the status isn't 2xx.
 */
async function fetchJson(url) {
  const response = await fetch(url);
  if (!response.ok) {
    throw new Error(`${url}: HTTP ${response.status}`);
  }
  return response.json();
}

/**
 * Formats seconds as e.g. "2h 13m", or "13m" under an hour.
 * @param {number} seconds
 * @return {string}
 */
function formatDuration(seconds) {
  const totalMinutes = Math.floor(seconds / 60);
  const hours = Math.floor(totalMinutes / 60);
  const minutes = totalMinutes % 60;
  return hours > 0 ? `${hours}h ${minutes}m` : `${minutes}m`;
}

/**
 * Adds a tag to the dropdown if it isn't there yet (a tag seen for the first
 * time today may not have been in the list when the page loaded).
 * @param {string} uid
 */
function ensureTagOption(uid) {
  const exists = Array.from(tagSelect.options).some((o) => o.value === uid);
  if (!exists) {
    tagSelect.add(new Option(uid, uid));
  }
}

/**
 * Updates the "on the reader now" card from GET /api/active. The first time a
 * tag is seen on the reader, it's selected in the chart's dropdown.
 */
async function refreshActive() {
  try {
    const active = await fetchJson('/api/active');
    if (!active.running) {
      activeText.textContent = 'Tracker app is not running';
    } else if (active.uid === null) {
      activeText.textContent = 'No tag';
    } else {
      activeText.textContent =
          `${active.uid}, today ${formatDuration(active.today_seconds)}`;
      if (tagSelect.value === '') {
        ensureTagOption(active.uid);
        tagSelect.value = active.uid;
        refreshChart();
        refreshStats();
      }
    }
  } catch (e) {
    activeText.textContent = 'Web server unreachable';
    console.error(e);
  }
}

/**
 * Shows a message in place of the chart, or hides it with an empty string.
 * @param {string} message
 */
function showChartMessage(message) {
  chartMessage.textContent = message;
  chartMessage.hidden = message === '';
}

/**
 * Redraws the bar chart from GET /api/stats/<uid>?days=N.
 */
async function refreshChart() {
  const uid = tagSelect.value;
  if (uid === '') {
    showChartMessage('No tags recorded yet.');
    return;
  }
  try {
    const stats = await fetchJson(
        `/api/stats/${encodeURIComponent(uid)}?days=${daysSelect.value}`);
    const labels = stats.days.map((d) => d.date.slice(5));  // "MM-DD"
    const minutes = stats.days.map((d) => d.seconds / 60);
    showChartMessage('');
    if (dailyChart === null) {
      dailyChart = new Chart(chartCanvas, {
        type: 'bar',
        data: {labels, datasets: [{label: 'Minutes on reader', data: minutes}]},
        options: {
          maintainAspectRatio: false,
          scales: {y: {beginAtZero: true, title: {display: true, text: 'min'}}},
          plugins: {
            legend: {display: false},
            tooltip: {
              callbacks: {
                label: (item) => formatDuration(item.parsed.y * 60),
              },
            },
          },
        },
      });
    } else {
      dailyChart.data.labels = labels;
      dailyChart.data.datasets[0].data = minutes;
      dailyChart.update();
    }
  } catch (e) {
    showChartMessage('Could not load stats.');
    console.error(e);
  }
}

/**
 * Redraws the stats box from GET /api/stats/<uid>?days=N.
 */
async function refreshStats() {
  const uid = tagSelect.value;
  if (uid === '') {
    statsText.textContent = 'No tag selected';
    return;
  }
  try {
    const stats = await fetchJson(
        `/api/stats/${encodeURIComponent(uid)}?days=${daysSelect.value}`);

    const entries = stats.days.map((d) => [d.date.slice(5), d.seconds]);
    const maxKeyValPair = entries.reduce((a, b) => (b[1] > a[1] ? b : a));

    if (maxKeyValPair[1] === 0) {
      statsText.textContent = 'No time recorded';
      return;
    }

    statsText.textContent = 'Best day ' + maxKeyValPair[0] + ' with time ' +
        formatDuration(maxKeyValPair[1]);
  } catch (e) {
    statsText.textContent = 'Failed to load stats';
    console.error(e);
  }
}

/** Wires up the selectors and starts the refresh timers. */
function main() {
  tagSelect.addEventListener('change', refreshChart);
  tagSelect.addEventListener('change', refreshStats);
  daysSelect.addEventListener('change', refreshChart);
  daysSelect.addEventListener('change', refreshStats);
  refreshActive();
  refreshChart();
  refreshStats();
  setInterval(refreshActive, ACTIVE_REFRESH_MS);
  setInterval(refreshChart, CHART_REFRESH_MS);
  setInterval(refreshStats, CHART_REFRESH_MS);
}

main();
