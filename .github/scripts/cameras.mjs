// Writes cameras/camera_lines.txt and cameras/README.md from the lines players shared
// (X360Remap Studio for Windows). Run by .github/workflows/cameras.yml once a day.
import { readFileSync, writeFileSync, existsSync, mkdirSync } from "node:fs";
import { pathToFileURL } from "node:url";

const URL_ALL = "https://x360remap-reports.x360remap.workers.dev/cam/all";
export const CONFIRM = 5;   // same number as kConfirmPlayers in the Studio

// Everything here was typed or sent by players: only known shapes go into the files.
export function parse(text, blockedText) {
  const lines = text.split("\n");
  if (lines[0] !== "ok") throw new Error("unexpected answer");
  const blocked = new Set(blockedText.split(/\r?\n/).map((l) => l.trim().split(/\s+/).join(" ")).filter((l) => l && l[0] !== "#"));
  const rows = [];
  for (const l of lines.slice(1)) {
    const m = /^(xenia|console) (\d+) ([0-9A-Za-z .+_-]+) \| (.*)$/.exec(l);
    if (!m || blocked.has(m[1] + " " + m[3])) continue;
    const tok = m[3].split(" ");
    rows.push({
      platform: m[1], players: +m[2], key: m[3],
      title: (/^v\d$/.test(tok[0]) ? tok[1] : tok[0]).toUpperCase(),
      name: m[4].replace(/[^\p{L}\p{N} .,:;'&!()+-]/gu, "").trim().slice(0, 60),
    });
  }
  const cmp = (a, b) => (a < b ? -1 : a > b ? 1 : 0);
  return rows.sort((a, b) => cmp(a.name.toLowerCase(), b.name.toLowerCase()) || cmp(a.title, b.title) || cmp(a.platform, b.platform) || b.players - a.players);
}

export const toText = (rows) =>
  "# X360Remap shared camera lines. <status> <platform> <players> <line> | <game>\n" +
  rows.map((r) => `${r.players >= CONFIRM ? "confirmed" : "test"} ${r.platform} ${r.players} ${r.key} | ${r.name}\n`).join("");

export const toReadme = (rows) => `# Direct aim cameras shared by players

This page is written by a script once a day. Players send a line from the game's page in
X360Remap Studio for Windows. A line is **confirmed** once ${CONFIRM} different players have it;
below that it is **to test**. Xenia and console lines are different and do not mix.

${rows.filter((r) => r.players >= CONFIRM).length} confirmed, ${rows.filter((r) => r.players < CONFIRM).length} to test.

| Game | Title ID | For | Players | Status | Line |
|---|---|---|---|---|---|
${rows.map((r) => `| ${r.name || "?"} | ${r.title} | ${r.platform === "xenia" ? "Xenia" : "Console"} | ${r.players} / ${CONFIRM} | ${r.players >= CONFIRM ? "**Confirmed**" : "To test"} | \`${r.key}\` |\n`).join("")}
Maintainer: a wrong line goes in \`blocked.txt\` (\`<xenia|console> <line>\`). It leaves this page
and is no longer offered by the Studio.
`;

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const r = await fetch(URL_ALL);
  if (!r.ok) throw new Error("HTTP " + r.status);
  mkdirSync("cameras", { recursive: true });
  if (!existsSync("cameras/blocked.txt"))
    writeFileSync("cameras/blocked.txt", "# Refused camera lines, one per line: <xenia|console> <line>\n");
  const rows = parse(await r.text(), readFileSync("cameras/blocked.txt", "utf8"));
  writeFileSync("cameras/camera_lines.txt", toText(rows));
  writeFileSync("cameras/README.md", toReadme(rows));
  console.log(rows.length + " line(s)");
}
