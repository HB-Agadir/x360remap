#pragma once
// "How it works" on Windows (2026-12-12): one page, three paths (PC, console, set-up),
// each step opening the real page; in-game keys at the bottom.
void DrawGuidePageWin(float w, float h, int& tab);
void GuideShowStep(int guide, int step);   // --guide=G,S: kept for old scripts, does nothing
