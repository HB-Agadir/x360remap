#pragma once
// "Where do you want to play?" (studio bridge step 1, 2026-11-23): shown instead of the
// pages until a destination is chosen (settings.ini "destination"), or when opened again
// from the File menu. Same header and style as the pages.
void WelcomeOpen();
bool WelcomeActive();
void DrawWelcomeWin(float w, float h);
