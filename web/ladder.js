/**
 * Trait Ladder page. The C++ program finds the boards; this file collects the
 * question and shows the answer.
 */
"use strict";

let set = null;      // reply from /api/set
let must = [];       // indices of the champions to keep

const championName = (i) => prettyName(set.champions[i].id);
const traitName = (i) => prettyName(set.traits[i].id);

/** Fills a select with [value, text] pairs, sorted by text after the first option. */
function fill(select, first, pairs) {
  pairs.sort((a, b) => a[1].localeCompare(b[1]));
  select.replaceChildren(el("option", { value: "", textContent: first }),
    ...pairs.map(([value, textContent]) => el("option", { value, textContent })));
}

function drawMust() {
  $("mustList").replaceChildren(...must.map((i) => {
    const button = el("button", { type: "button", textContent: championName(i) + " \u00d7" });
    button.setAttribute("aria-label", "Remove " + championName(i));
    button.addEventListener("click", () => {
      must = must.filter((other) => other !== i);
      drawMust();
      $("must").focus();
    });
    return button;
  }));
  fill($("must"), "Add a champion\u2026", set.champions.map((_, i) => [i, championName(i)])
    .filter(([i]) => !must.includes(i)));
}

/** Explains how the champion data was found and what is still unsure. */
function describeSource() {
  if (!set.boards) {
    $("source").textContent = "No matches are stored yet. Download some on the My stats page first.";
    return;
  }
  const unsure = set.champions.filter((c) => !c.certain).map((c) => `${prettyName(c.id)} (${c.boards})`);
  const unseen = set.traits.filter((t) => !t.activation).map((t) => prettyName(t.id));
  let text = `Champions and traits were worked out from ${set.boards} final boards in your stored matches, ` +
    `covering ${set.champions.length} champions. A champion nobody played in those games is missing. ` +
    "More matches make this more complete.";
  if (unsure.length) text += ` These may have a wrong trait listed (boards seen in brackets): ${unsure.join(", ")}.`;
  if (unseen.length) text += ` Not counted, because no board had them active: ${unseen.join(", ")}.`;
  $("source").textContent = text;
}

async function loadSet() {
  try {
    set = await getJson("/api/set?set=" + ($("set").value || 0));
  } catch (error) {
    $("status").textContent = error.message;
    return;
  }
  $("set").replaceChildren(...[...set.sets].reverse().map((n) => el("option", { value: n, textContent: n })));
  if (set.boards) $("set").value = set.set;
  const traits = set.traits.map((t, i) => [t, i]).filter(([t]) => !t.unique && t.activation);
  for (const select of document.querySelectorAll(".emblem"))
    fill(select, "None", traits.map(([, i]) => [i, traitName(i)]));
  must = [];
  drawMust();
  describeSource();
  $("solve").disabled = !set.boards;
  $("results").hidden = true;
  $("status").textContent = "";
}

function drawBoards(boards) {
  const rows = boards.filter((b) => b.traits.length > 0).map((b) => {
    const champions = [...b.champions]
      .sort((x, y) => set.champions[x].cost - set.champions[y].cost || championName(x).localeCompare(championName(y)))
      .map(championName).join(", ");
    const board = el("td", {}, champions,
      el("small", { textContent: "Active: " + b.traits.map(traitName).sort().join(", ") }));
    const status = b.costProven ? "Best possible" : b.traitsProven ? "Most traits; may not be cheapest" : "Best found in time";
    return row("td", [b.champions.length, b.traits.length, b.cost, board, status]);
  });
  // A bigger limit that does not help returns the same board, so drop repeats.
  const unique = rows.filter((r, i) => i === 0 || r.textContent !== rows[i - 1].textContent);
  $("results").hidden = false;
  $("boards").replaceChildren(
    el("thead", {}, row("th", ["Champions", "Traits", "Gold", "Board", "Result"])),
    el("tbody", {}, ...unique));
  $("status").textContent = unique.length ? "" : "No board activates a trait with these choices.";
  if (!unique.length) $("results").hidden = true;
}

$("must").addEventListener("change", () => {
  if ($("must").value === "") return;
  must.push(Number($("must").value));
  drawMust();
});
$("set").addEventListener("change", loadSet);
$("query").addEventListener("submit", async (event) => {
  event.preventDefault();
  const emblems = [...document.querySelectorAll(".emblem")].map((s) => s.value).filter((v) => v !== "");
  $("solve").disabled = true;
  $("status").textContent = "Searching\u2026";
  try {
    drawBoards(await getJson("/api/ladder?" + new URLSearchParams({
      set: set.set, level: $("level").value, maxCost: $("maxCost").value, must, emblems })));
  } catch (error) {
    $("results").hidden = true;
    $("status").textContent = error.message;
  }
  $("solve").disabled = false;
});
loadSet();
