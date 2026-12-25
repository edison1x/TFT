/** Helpers shared by the dashboard and the Trait Ladder page. */
"use strict";

const $ = (id) => document.getElementById(id);

/**
 * Creates an element. Text is always added as text and never as HTML, so a
 * player's name cannot inject code into the page.
 */
function el(tag, props = {}, ...children) {
  const node = Object.assign(document.createElement(tag), props);
  node.append(...children);
  return node;
}

/** Turns "TFT15_Item_InfinityEdge" into "Infinity Edge". */
function prettyName(id) {
  return id.replace(/^[^_]+_(Item_)?/, "").replace(/_/g, " ")
           .replace(/([a-z])([A-Z])/g, "$1 $2");
}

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

/** Creates a table row. Cells may be text or ready-made elements. */
function row(tag, cells) {
  return el("tr", {}, ...cells.map((c) => c instanceof Node ? c : el(tag, { textContent: c })));
}
