// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
// The settings page. The clock fills in COLORS, the background and text color of each style, before this runs.
const $ = (id) => document.getElementById(id);
const form = document.forms[0];
const CUSTOM = 5; // the style with the person's own colors
const all = (list, fn) => Array.from(list).forEach(fn);

function play(what) {
  // f + number: a flyover sound, a + number: an alarm sound, t: turn the picture
  fetch('/play', { method: 'POST', body: 's=' + what });
}

// ---- the Save button wakes up when something has changed
let unreadable = false;

const plain = (color) => color.replace('#', '').toLowerCase();

function hasChanged(field) {
  if (!field.name) return false;
  if (field.type == 'hidden') return field.dataset.was && field.value != field.dataset.was;
  if (field == $('t0') || field == $('t1'))
    return $('theme').value == CUSTOM && plain(field.value) != plain(field.defaultValue);
  if (field.type == 'checkbox') return field.checked != field.defaultChecked;
  if (field.options)
    return (
      field.selectedIndex !=
      Math.max(
        0,
        Array.from(field.options).findLastIndex((o) => o.defaultSelected),
      )
    );
  return field.value != field.defaultValue;
}

function updateSave() {
  const firstTime = form.place.required;
  $('go').disabled = unreadable || (!firstTime && !Array.from(form.elements).some(hasChanged));
  $('go').textContent = unreadable ? 'Those colors are too alike' : 'Save';
}

// ---- colors, with a sample
const pickers = [$('p0'), $('p1')]; // background, text
const codes = [$('t0'), $('t1')];

function luminance(color) {
  const weights = [0.2126, 0.7152, 0.0722];
  return weights.reduce((sum, weight, i) => {
    const v = parseInt(color.substr(1 + 2 * i, 2), 16) / 255;
    return sum + weight * (v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4));
  }, 0);
}

function showSample() {
  const [back, text] = pickers.map((p) => p.value);
  const a = luminance(back);
  const b = luminance(text);
  const tooAlike = (Math.max(a, b) + 0.05) / (Math.min(a, b) + 0.05) < 4.5;
  $('s').style.background = back;
  $('s').style.color = text;
  $('m').textContent = tooAlike ? 'Too alike to read. Make one lighter or darker.' : '';
  unreadable = tooAlike && $('theme').value == CUSTOM;
  updateSave();
}

function showStyle() {
  COLORS[$('theme').value].forEach((color, i) => (pickers[i].value = codes[i].value = color));
  showSample();
}

function makeCustom() {
  $('theme').value = CUSTOM;
  COLORS[CUSTOM] = pickers.map((p) => p.value);
  showSample();
}

$('theme').onchange = showStyle;
pickers.forEach((picker, i) => {
  picker.oninput = () => {
    codes[i].value = picker.value;
    makeCustom();
  };
  codes[i].oninput = () => {
    if (!/^#?[0-9a-f]{6}$/i.test(codes[i].value)) return;
    picker.value = '#' + plain(codes[i].value);
    makeCustom();
  };
});

// ---- times, in the 12 or 24-hour style that is chosen
const two = (n) => ('0' + n).slice(-2);
const is24 = () => $('clock').value == 1;

function hourName(h) {
  h %= 24;
  return is24() ? two(h) + ':00' : ((h + 11) % 12) + 1 + (h < 12 ? ' AM' : ' PM');
}

function showTimes() {
  const [hour, minute] = $('at').value.split(':').map(Number);
  const count = is24() ? 24 : 12;
  $('xh').options.length = 0;
  for (let i = 0; i < count; i++) $('xh').add(new Option(is24() ? two(i) : i || 12, i));
  if (!$('xm').options.length) for (let i = 0; i < 60; i++) $('xm').add(new Option(two(i), i));
  $('xh').value = hour % count;
  $('xm').value = minute;
  $('xp').value = hour < 12 ? 0 : 12;
  $('xp').style.display = is24() ? 'none' : '';
  all($('qf').options, (o, h) => (o.text = $('qt').options[h].text = hourName(h)));
  all($('suntil').options, (o) => {
    if (o.value < 18) o.text = hourName(+o.value + 12); // 18 is "Dawn"
  });
  $('s').textContent = (is24() ? '18:30' : '6:30 PM') + ' · ' + ($('unit').value == 1 ? '5°C' : '41°F');
}

function readAlarm() {
  $('at').value = two(+$('xh').value + (is24() ? 0 : +$('xp').value)) + ':' + two($('xm').value);
}

$('xh').onchange = $('xm').onchange = $('xp').onchange = readAlarm;
$('clock').onchange = $('unit').onchange = showTimes;

// ---- the home page can only be one of the pages that are ticked
let wantedHome = 0; // comes back if its page is ticked again

function updateHome() {
  const home = $('home');
  all(home.options, (o, page) => {
    if (page) o.disabled = !form['sky' + page].checked;
  });
  if (home.selectedOptions[0].disabled) {
    wantedHome = home.value;
    home.value = 0;
  } else if (wantedHome && !home.options[wantedHome].disabled) {
    home.value = wantedHome;
    wantedHome = 0;
  }
  home.disabled = form.auto.checked;
  $('ho').textContent = home.disabled
    ? 'Not used while the pages change by themselves.'
    : 'Only pages you picked above can be chosen.';
}

$('home').addEventListener('change', () => (wantedHome = 0));

// ---- the sections that fold. The phone's browser remembers which ones were open
const sections = Array.from(document.querySelectorAll('details'));
const nameOf = (section) => section.querySelector('summary').textContent;

function remembered() {
  try {
    return JSON.parse(localStorage.getItem('open')) || [];
  } catch (e) {
    return []; // private browsing
  }
}

function remember() {
  try {
    localStorage.setItem('open', JSON.stringify(sections.filter((d) => d.open).map(nameOf)));
  } catch (e) {}
}

const open = remembered();
sections.forEach((section) => {
  if (open.includes(nameOf(section))) section.open = true;
  section.addEventListener('toggle', remember);
});

// a link from the manual opens just its own section
const asked = /^#\w+$/.test(location.hash) && document.querySelector('details' + location.hash);
if (asked) {
  sections.forEach((d) => (d.open = d == asked));
  asked.scrollIntoView();
}
if ($('hint') && sections.some((d) => d.open)) $('hint').style.display = 'none';

// if Save finds a bad value in a closed section, open it so it can be seen
document.addEventListener(
  'invalid',
  (e) => {
    const section = e.target.closest('details');
    if (section) section.open = true;
  },
  true,
);

// ---- at least one kind of telescope target
const kinds = Array.from(document.querySelectorAll('#kn input'));
const checkKinds = () => kinds[0].setCustomValidity(kinds.some((k) => k.checked) ? '' : 'Tick at least one');
kinds.forEach((k) => k.addEventListener('change', checkKinds));
checkKinds();

// while the clock works out a new list of flyovers, look again every 5 seconds, unless there is something to lose
if ($('busy')) setInterval(() => $('go').disabled && location.reload(), 5000);

// ---- start, and start again when the browser comes back to a page it had put aside
function show() {
  $('theme').value == CUSTOM ? showSample() : showStyle();
  showTimes();
  updateHome();
  updateSave();
}

form.addEventListener('change', () => {
  updateHome();
  updateSave();
});
form.addEventListener('input', updateSave);
addEventListener('load', show);
addEventListener('pageshow', show);
