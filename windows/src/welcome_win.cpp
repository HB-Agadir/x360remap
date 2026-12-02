#include "welcome_win.h"

#include "imgui.h"

#include "../../application/ui_glossy.h"
#include "model_win.h"
#include "platform_win.h"
#include "studio_flow_win.h"
#include "ui_kit_win.h"
#include "ui_win.h"
#include "win_i18n.h"

using namespace kit;

namespace {

bool s_open = false;

void Choose(int destination) {
    WinSettings& s = plat::Settings();
    s.destination = destination;
    plat::SaveSettings();
    s_open = false;
    ModelSetTab(StudioStartTab(destination));
    if (destination != 2 && !s.consoleIp[0]) UiWinOpenDialog("connection");   // console path: where is it?
}

// One big choice: the whole card is the button.
void ChoiceCard(const char* id, float x, float y, float w, float h, Icon icon, const char* title, const char* line1,
                const char* line2, int destination, bool current) {
    bool hot = false;
    if (Button(id, x, y, w, h, &hot)) Choose(destination);
    g_dl->AddRectFilled(P(x, y), P(x + w, y + h), Col(hot ? 0x111E33 : 0x0A1324, 240), 16.0f * g_k);
    g_dl->AddRect(P(x, y), P(x + w, y + h), Col(hot || current ? kGold : 0x22375A), 16.0f * g_k, ImDrawCornerFlags_All, hot ? 2.0f : 1.0f);
    DrawIcon(icon, x + w * 0.5f, y + 78.0f, 64.0f, hot ? kGold : kTxt2);
    Txt(g_fontGTitle, 32.0f, x + w * 0.5f, y + 136.0f, kTxt, title, 1);
    Txt(g_fontGBody, 17.0f, x + w * 0.5f, y + 186.0f, kTxt2, line1, 1);
    Txt(g_fontGBody, 17.0f, x + w * 0.5f, y + 210.0f, kTxt2, line2, 1);
    const float bw = 170.0f, bh = 40.0f, bx = x + (w - bw) * 0.5f, by = y + h - bh - 26.0f;
    g_dl->AddRectFilled(P(bx, by), P(bx + bw, by + bh), Col(hot ? kHover : (current ? kGold : 0x0E1A2E)), bh * 0.5f * g_k);
    if (!hot && !current) g_dl->AddRect(P(bx, by), P(bx + bw, by + bh), Col(0x2F4A70), bh * 0.5f * g_k, ImDrawCornerFlags_All, 1.0f);
    Txt(g_fontGBodyM, 18.0f, bx + bw * 0.5f, by + 10.0f, hot || current ? kInk : kTxt, L4("Choisir", "Choose", "Elegir", "Escolher"), 1);
}

}  // namespace

void WelcomeOpen() { s_open = true; }

bool WelcomeActive() { return s_open || StudioShowWelcome(plat::Settings().destination); }

void DrawWelcomeWin(float w, float h) {
    (void)h;
    int noTab = -1;
    UiGlossySetExternalTabs(true);          // background and logo only: no tab before the choice
    UiGlossyHeader(noTab, w);
    UiGlossySetExternalTabs(false);
    Begin(w);
    const int cur = plat::Settings().destination;
    Txt(g_fontGTitle, 44.0f, 640.0f, 118.0f, kTxt, L4("Où veux-tu jouer ?", "Where do you want to play?", "¿Dónde quieres jugar?", "Onde você quer jogar?"), 1);
    Txt(g_fontGBody, 19.0f, 640.0f, 176.0f, kTxt2,
        L4("Le Studio règle ton clavier, ta souris et ta manette une seule fois, pour la console et pour Xenia sur ce PC.",
           "The Studio sets up your keyboard, mouse and controller once, for the console and for Xenia on this PC.",
           "El Studio configura tu teclado, ratón y mando una sola vez, para la consola y para Xenia en este PC.",
           "O Studio configura teclado, mouse e controle uma única vez, para o console e para o Xenia neste PC."), 1);
    const float cw = 360.0f, ch = 330.0f, gap = 40.0f, x0 = (1280.0f - 3.0f * cw - 2.0f * gap) * 0.5f, y0 = 236.0f;
    ChoiceCard("##welcome_console", x0, y0, cw, ch, IC_CONSOLE, L4("Console", "Console", "Consola", "Console"),
               L4("Xbox 360 avec le plugin X360Remap.", "Xbox 360 with the X360Remap plugin.", "Xbox 360 con el plugin X360Remap.", "Xbox 360 com o plugin X360Remap."),
               L4("Réglages envoyés par le réseau.", "Settings sent over the network.", "Ajustes enviados por la red.", "Configurações enviadas pela rede."), 1, cur == 1);
    ChoiceCard("##welcome_xenia", x0 + cw + gap, y0, cw, ch, IC_PLAY, "Xenia",
               L4("L'émulateur sur ce PC, avec la", "The emulator on this PC, with the", "El emulador en este PC, con el", "O emulador neste PC, com a"),
               L4("visée souris et ta manette.", "mouse aim and your controls.", "apuntado con ratón y tus controles.", "mira com mouse e seus controles."), 2, cur == 2);
    ChoiceCard("##welcome_both", x0 + 2.0f * (cw + gap), y0, cw, ch, IC_GAMES, L4("Les deux", "Both", "Ambos", "Os dois"),
               L4("Les mêmes réglages sur la console", "The same settings on the console", "Los mismos ajustes en la consola", "As mesmas configurações no console"),
               L4("et dans Xenia.", "and in Xenia.", "y en Xenia.", "e no Xenia."), 3, cur == 3);
    Txt(g_fontGSmall, 16.0f, 640.0f, 600.0f, kTxt3,
        L4("Tu pourras changer plus tard : Fichier > Où jouer.", "You can change it later: File > Where to play.",
           "Podrás cambiarlo más tarde: Archivo > Dónde jugar.", "Você pode mudar depois: Arquivo > Onde jogar."), 1);
}
