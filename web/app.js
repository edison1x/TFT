/**
 * Dashboard front end. All statistics are calculated by the C++ program; this
 * file only fetches them and draws them.
 */
"use strict";

const QUEUES = { 1090: "Normal", 1100: "Ranked", 1130: "Hyper Roll", 1160: "Double Up" };
const ROLLING = 10;      // games in the moving average
const TABLE_ROWS = 12;   // rows shown before "Show all"
const PAGE = 20;         // matches shown at a time

const $ = (id) => document.getElementById(id);
const state = { data: null, group: "traits", sort: "games", showAll: false, shown: PAGE, comp: null, request: 0 };

// ---- Helpers ----------------------------------------------------------------

/**
 * Creates an element. Text is always added as text and never as HTML, so a
 * player's name cannot inject code into the page.
 */
function el(tag, props = {}, ...children) {
  const node = Object.assign(document.createElement(tag), props);
  node.append(...children);
  return node;
}

/** Creates an SVG element with the given attributes. */
function svg(tag, attributes = {}, text) {
  const node = document.createElementNS("http://www.w3.org/2000/svg", tag);
  for (const [key, value] of Object.entries(attributes)) node.setAttribute(key, value);
  if (text !== undefined) node.textContent = text;
  return node;
}

/** Turns "TFT15_Item_InfinityEdge" into "Infinity Edge". */
function prettyName(id) {
  return id.replace(/^[^_]+_(Item_)?/, "").replace(/_/g, " ")
           .replace(/([a-z])([A-Z])/g, "$1 $2");
}

const ordinal = (n) => n + (["th", "st", "nd", "rd"][n] || "th");  // correct for 1 to 8
const percent = (x) => Math.round(100 * x) + "%";
const signed = (x, digits) => (x > 0 ? "+" : x < 0 ? "\u2212" : "") + Math.abs(x).toFixed(digits);
const queueName = (id) => QUEUES[id] || "Mode " + id;
const date = (ms) => new Date(ms).toLocaleDateString(undefined, { day: "numeric", month: "short", year: "numeric" });
const listOf = (traits) => traits.map((t) => `${t.units} ${prettyName(t.id)}`).join(", ") || "No active traits";

/** Fetches JSON, throwing the server's own message if the request fails. */
async function getJson(url, options) {
  let response;
  try {
    response = await fetch(url, options);
  } catch {
    throw new Error("Cannot reach the program. Is \"tft serve\" still running?");
  }
  const body = await response.json();
  if (!response.ok) throw new Error(body.error);
  return body;
}

function showTooltip(x, y, value, ...lines) {
  const tip = $("tooltip");
  tip.replaceChildren(el("b", { textContent: value }), ...lines.map((t) => el("div", { textContent: t })));
  tip.hidden = false;
  // Keep it inside the window.
  tip.style.left = Math.max(8, Math.min(x + 14, innerWidth - tip.offsetWidth - 8)) + "px";
  tip.style.top = Math.max(8, y - tip.offsetHeight - 14) + "px";
}
const hideTooltip = () => { $("tooltip").hidden = true; };

// ---- Summary and charts -----------------------------------------------------

function drawTiles(d) {
  const range = (e, format) => e.low === undefined ? "Too few games for an interval"
    : `95% interval: ${format(e.low)} to ${format(e.high)}`;
  const tile = (label, value, detail) =>
    el("div", { className: "tile" }, el("span", { textContent: label }),
       el("b", { textContent: value }), el("span", { textContent: detail }));
  const two = (x) => x.toFixed(2);
  $("tiles").replaceChildren(
    tile("Average placement", two(d.placement.mean), range(d.placement, two)),
    tile("Top 4 rate", percent(d.top4.mean), range(d.top4, percent)),
    tile("Win rate", percent(d.wins.mean), range(d.wins, percent)),
    tile("Games", d.placement.n, `${d.totalMatches} stored in total`));
}

function drawHistogram(counts) {
  const box = $("histogram"), width = box.clientWidth, height = 240;
  const top = 24, bottom = height - 28, slot = width / 8, bar = Math.min(24, slot - 4);
  const max = Math.max(...counts), total = counts.reduce((a, b) => a + b, 0);
  const chart = svg("svg", { viewBox: `0 0 ${width} ${height}`, height, role: "img",
    "aria-label": "Games by placement: " + counts.map((c, i) => `${ordinal(i + 1)} ${c}`).join(", ") });
  counts.forEach((count, i) => {
    const x = slot * i + (slot - bar) / 2, h = (bottom - top) * count / max, y = bottom - h;
    const r = Math.min(4, h);
    const group = svg("g");
    // Transparent and wider than the bar, so it is easy to point at.
    group.append(svg("rect", { x: slot * i, y: 0, width: slot, height: bottom, fill: "transparent" }));
    if (count > 0) group.append(svg("path", { fill: "var(--series)",
      d: `M${x},${bottom}V${y + r}q0,${-r} ${r},${-r}h${bar - 2 * r}q${r},0 ${r},${r}V${bottom}Z` }));
    group.append(svg("text", { x: x + bar / 2, y: y - 7, "text-anchor": "middle", class: "value" }, count));
    group.append(svg("text", { x: x + bar / 2, y: height - 8, "text-anchor": "middle" }, ordinal(i + 1)));
    group.addEventListener("pointermove", (e) => showTooltip(e.clientX, e.clientY,
      `${count} game${count === 1 ? "" : "s"}`, `${percent(count / total)} finished ${ordinal(i + 1)}`));
    group.addEventListener("pointerleave", hideTooltip);
    chart.append(group);
  });
  chart.append(svg("line", { x1: 0, x2: width, y1: bottom, y2: bottom, stroke: "var(--axis)" }));
  box.replaceChildren(chart);
}

function drawTrend(matches) {
  const box = $("trend"), width = box.clientWidth, height = 240;
  const left = 34, right = width - 12, top = 14, bottom = height - 28, n = matches.length;
  const x = (i) => n === 1 ? (left + right) / 2 : left + (right - left) * i / (n - 1);
  const y = (place) => top + (bottom - top) * (place - 1) / 7;  // 1st place at the top

  // Moving average; undefined until there are enough games.
  const rolling = matches.map((_, i) => i < ROLLING - 1 ? undefined
    : matches.slice(i - ROLLING + 1, i + 1).reduce((sum, m) => sum + m.placement, 0) / ROLLING);

  const chart = svg("svg", { viewBox: `0 0 ${width} ${height}`, height, role: "img", tabindex: 0,
    "aria-label": "Placement in each game, oldest to newest. Use the arrow keys to step through games; the same data is in the match history." });
  for (const place of [1, 2, 3, 4, 5, 6, 7, 8]) {
    chart.append(svg("line", { x1: left, x2: right, y1: y(place), y2: y(place), stroke: "var(--grid)" }));
    chart.append(svg("text", { x: 0, y: y(place) + 4 }, ordinal(place)));
  }
  chart.append(svg("text", { x: left, y: height - 6 }, date(matches[0].playedAt)));
  if (n > 1) chart.append(svg("text", { x: right, y: height - 6, "text-anchor": "end" }, date(matches[n - 1].playedAt)));

  matches.forEach((m, i) => chart.append(svg("circle", { cx: x(i), cy: y(m.placement), r: 4,
    fill: "var(--ink-2)", "fill-opacity": .55, stroke: "var(--surface)", "stroke-width": 1 })));
  const points = rolling.map((v, i) => v === undefined ? null : `${x(i)},${y(v)}`).filter(Boolean);
  if (points.length > 1) chart.append(svg("polyline", { points: points.join(" "), fill: "none",
    stroke: "var(--series)", "stroke-width": 2, "stroke-linejoin": "round", "stroke-linecap": "round" }));

  // A crosshair that snaps to the nearest game, moved by pointer or arrow keys.
  const cross = svg("line", { y1: top, y2: bottom, stroke: "var(--ink-2)", visibility: "hidden" });
  chart.append(cross);
  let current = n - 1;
  const select = (i) => {
    current = Math.max(0, Math.min(n - 1, i));
    const m = matches[current], frame = chart.getBoundingClientRect();
    cross.setAttribute("x1", x(current));
    cross.setAttribute("x2", x(current));
    cross.setAttribute("visibility", "visible");
    const lines = [date(m.playedAt)];
    if (rolling[current] !== undefined) lines.push(`Last ${ROLLING} games: ${rolling[current].toFixed(1)}`);
    showTooltip(frame.left + x(current), frame.top + y(m.placement), ordinal(m.placement), ...lines);
  };
  const clear = () => { cross.setAttribute("visibility", "hidden"); hideTooltip(); };
  chart.addEventListener("pointermove", (e) => {
    const position = e.clientX - chart.getBoundingClientRect().left;
    select(n === 1 ? 0 : Math.round((position - left) / (right - left) * (n - 1)));
  });
  chart.addEventListener("pointerleave", clear);
  chart.addEventListener("blur", clear);
  chart.addEventListener("keydown", (e) => {
    const step = { ArrowLeft: -1, ArrowRight: 1 }[e.key];
    if (!step) return;
    e.preventDefault();
    select(cross.getAttribute("visibility") === "hidden" ? current : current + step);
  });
  box.replaceChildren(chart);
}

// ---- Tables -----------------------------------------------------------------

function row(tag, cells) {
  return el("tr", {}, ...cells.map((c) => c instanceof Node ? c : el(tag, { textContent: c })));
}

function drawLobby(rows) {
  const body = rows.map((r) => {
    const digits = r.metric === "Damage to players" || r.metric === "Gold left" ? 1 : 2;
    const d = r.difference;
    const interval = d.low === undefined ? "Too few games"
      : `${signed(d.low, digits)} to ${signed(d.high, digits)}`;
    // If the interval contains 0, the data fit "no real difference".
    const verdict = d.low === undefined ? "\u2013" : d.low > 0 ? "Higher" : d.high < 0 ? "Lower" : "Not clear";
    return row("td", [r.metric, r.mine.toFixed(digits), r.lobby.toFixed(digits),
                      signed(d.mean, digits), interval, verdict]);
  });
  $("lobby").replaceChildren(
    el("thead", {}, row("th", ["", "You", "Opponents", "Difference", "95% interval", "Verdict"])),
    el("tbody", {}, ...body));
}

const compName = (c) => [c.trait, c.carry].filter(Boolean).map(prettyName).join(" ") || "No main trait";
const opponents = (g) => g.opponentBoards ? `${g.opponentAvg.toFixed(2)} (${g.opponentBoards})` : "\u2013";

function drawComps(comps) {
  const repeated = comps.filter((c) => c.games > 1);
  const oneOffs = comps.length - repeated.length;
  const body = repeated.map((c) => {
    const button = el("button", { type: "button", className: "link", textContent: compName(c) });
    button.addEventListener("click", () => {
      state.comp = c;
      state.shown = PAGE;
      drawHistory();
      $("historyTitle").scrollIntoView();
      $("historyTitle").focus({ preventScroll: true });
    });
    const name = el("td", {}, button, el("small", { textContent: c.core.map(prettyName).join(", ") }));
    return row("td", [name, c.games, c.avg.toFixed(2), c.adjusted.toFixed(2), percent(c.top4), opponents(c)]);
  });
  $("comps").hidden = !repeated.length;
  $("comps").replaceChildren(
    el("thead", {}, row("th", ["Comp", "Games", "Average", "Adjusted", "Top 4", "Opponents' average"])),
    el("tbody", {}, ...body));
  $("oneoffs").hidden = !oneOffs;
  $("oneoffs").textContent = `${oneOffs} ${oneOffs === 1 ? "board was" : "boards were"} not similar enough to any other group.`;
}

const COLUMNS = [
  { key: "id", label: "Name", show: (g) => prettyName(g.id) },
  { key: "games", label: "Games", show: (g) => g.games, descending: true },
  { key: "avg", label: "Average", show: (g) => g.avg.toFixed(2) },
  { key: "adjusted", label: "Adjusted", show: (g) => g.adjusted.toFixed(2) },
  { key: "top4", label: "Top 4", show: (g) => percent(g.top4), descending: true },
  { key: "opponentAvg", label: "Opponents' average",
    show: opponents },
];

function drawGroups() {
  const column = COLUMNS.find((c) => c.key === state.sort);
  const rows = [...state.data[state.group]].sort((a, b) => {
    if (column.key === "id") return prettyName(a.id).localeCompare(prettyName(b.id));
    const u = a[column.key] ?? Infinity, v = b[column.key] ?? Infinity;  // missing goes last
    return u === v ? 0 : (u < v ? -1 : 1) * (column.descending ? -1 : 1);
  });
  const headings = COLUMNS.map((c) => {
    const button = el("button", { type: "button", textContent: c.label });
    button.addEventListener("click", () => {
      state.sort = c.key;
      drawGroups();
      $("groups").querySelector("th[aria-sort] button").focus();
    });
    const th = el("th", {}, button);
    if (c === column) th.setAttribute("aria-sort", c.descending ? "descending" : "ascending");
    return th;
  });
  const visible = state.showAll ? rows : rows.slice(0, TABLE_ROWS);
  $("groups").replaceChildren(el("thead", {}, row("th", headings)),
    el("tbody", {}, ...visible.map((g) => row("td", COLUMNS.map((c) => c.show(g))))));
  $("more").hidden = rows.length <= TABLE_ROWS;
  $("more").textContent = state.showAll ? "Show fewer" : `Show all ${rows.length}`;
}

// ---- Match history ----------------------------------------------------------

function drawBoard(player) {
  const units = player.units.map((u) => {
    const item = el("li", { textContent: `${prettyName(u.id)} ${"\u2605".repeat(u.stars)}` });
    if (u.items.length) item.append(el("small", { textContent: u.items.map(prettyName).join(", ") }));
    return item;
  });
  const name = player.me ? "You" : player.name || "Unknown player";
  return el("div", { className: "board" + (player.me ? " me" : "") },
    el("h3", { textContent: `${ordinal(player.placement)}: ${name}` }),
    el("p", { className: "note", textContent: `Level ${player.level} \u00b7 out in ${player.round} \u00b7 ` +
      `${player.damage} damage \u00b7 ${player.gold} gold left \u00b7 ${listOf(player.traits)}` }),
    el("ul", { className: "units" }, ...units));
}

function drawHistory() {
  const comp = state.comp;
  const newestFirst = state.data.matches.filter((m) => !comp || comp.matchIds.includes(m.id)).reverse();
  $("compFilter").hidden = !comp;
  if (comp) $("compFilter").firstElementChild.textContent = `${compName(comp)}: ${comp.games} games`;
  $("history").replaceChildren(...newestFirst.slice(0, state.shown).map((m) => {
    const boards = el("div");
    const details = el("details", {},
      el("summary", {},
        el("span", { className: "place", textContent: ordinal(m.placement) }),
        el("span", { className: "traits", textContent: listOf(m.traits) }),
        el("span", { className: "meta", textContent:
          `Level ${m.level} \u00b7 ${queueName(m.queue)} \u00b7 Set ${m.set} \u00b7 ${date(m.playedAt)}` })),
      boards);
    // The other boards are only fetched when the match is opened.
    details.addEventListener("toggle", async () => {
      if (!details.open || boards.dataset.loaded) return;
      try {
        const match = await getJson("/api/match?id=" + encodeURIComponent(m.id));
        boards.replaceChildren(...match.players.map(drawBoard));
        boards.dataset.loaded = "yes";
      } catch (error) {
        boards.replaceChildren(el("p", { className: "note", textContent: error.message }));
      }
    });
    return details;
  }));
  $("older").hidden = newestFirst.length <= state.shown;
}

// ---- Loading ----------------------------------------------------------------

/** Refills a filter's options, keeping the current choice if it still exists. */
function fillSelect(select, values, label) {
  const previous = select.value;
  select.replaceChildren(el("option", { value: "0", textContent: "All" }),
    ...values.map((v) => el("option", { value: v, textContent: label(v) })));
  select.value = values.map(String).includes(previous) ? previous : "0";
}

function drawCharts() {
  if (!state.data || !state.data.matches.length) return;
  drawHistogram(state.data.placementCounts);
  drawTrend(state.data.matches);
}

async function load() {
  // Ignore this reply if a newer request was made while waiting for it.
  const request = ++state.request;
  $("content").classList.add("loading");
  try {
    const query = new URLSearchParams({ last: $("last").value, queue: $("queue").value || 0, set: $("set").value || 0 });
    const data = await getJson("/api/stats?" + query);
    if (request !== state.request) return;
    state.data = data;
    state.shown = PAGE;
    state.comp = null;  // the groups may have changed
    $("player").textContent = data.player;
    $("demo").hidden = !data.demo;
    $("refresh").hidden = data.demo;
    fillSelect($("queue"), data.queues, queueName);
    fillSelect($("set"), data.sets, String);

    const any = data.matches.length > 0;
    $("content").hidden = !any;
    $("empty").hidden = any;
    $("empty").textContent = data.totalMatches ? "No matches fit these filters."
      : "No matches stored yet. Select \u201cRefresh matches\u201d to download your recent games.";
    if (!any) return;
    drawTiles(data);
    drawCharts();
    drawLobby(data.lobby);
    drawComps(data.comps);
    drawGroups();
    drawHistory();
  } catch (error) {
    if (request === state.request) $("status").textContent = error.message;
  } finally {
    if (request === state.request) $("content").classList.remove("loading");
  }
}

$("filters").addEventListener("change", load);
$("refresh").addEventListener("click", async () => {
  $("refresh").disabled = true;
  $("status").textContent = "Downloading matches\u2026";
  try {
    const result = await getJson("/api/sync", { method: "POST" });
    $("status").textContent = result.message;
  } catch (error) {
    $("status").textContent = error.message;
  }
  $("refresh").disabled = false;
  await load();  // even after an error, some matches may have been saved
});
$("tabs").addEventListener("click", (event) => {
  const group = event.target.dataset.group;
  if (!group) return;
  state.group = group;
  state.showAll = false;
  for (const tab of $("tabs").children) tab.setAttribute("aria-pressed", tab.dataset.group === group);
  drawGroups();
});
$("more").addEventListener("click", () => { state.showAll = !state.showAll; drawGroups(); });
$("compFilter").querySelector("button").addEventListener("click", () => {
  state.comp = null;
  state.shown = PAGE;
  drawHistory();
  $("historyTitle").focus();
});
$("older").addEventListener("click", () => { state.shown += PAGE; drawHistory(); });
addEventListener("resize", drawCharts);
load();
