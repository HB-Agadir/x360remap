#pragma once
// Direct aim page of the Windows Studio (tab 5, stage 2, 2026-11-23): choose Xenia,
// pick one of its games, Play in Xenia (pad + launch + direct mouse aim), Find the
// camera, Send to the console. See aim_page_win.cpp.
void DrawAimPageWin(float w, float h, int& tab);
// --open=aim-consent (screenshots): the question asked before the first Play.
void AimPageShowPadConsent();
// Called every frame (any page): keeps the pad profile in step with X360Remap.json while playing.
void AimPageTick();
