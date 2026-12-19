// "How it works" on Windows, redone 2026-12-12 (HB: the 8-page slideshow was a disaster).
// One page, three paths side by side: play on the PC with Xenia, play on the console, set the
// console up from the PC. Every step has a picture and opens the real page or dialog it talks
// about. A strip at the bottom shows the in-game keys of both sides. The console Studio keeps
// its own one-page DrawUiGlossyHowTo.
#include "guide_win.h"

#include "../../application/glossy_assets.h"
#include "../../application/theme.h"
#include "../../application/ui_glossy.h"
#include "ui_kit_win.h"
#include "ui_win.h"
#include "win_i18n.h"

#include <stdio.h>

using namespace kit;

namespace {

enum Go { GO_NONE, GO_TAB, GO_DIALOG };

struct GuideStep {
    int pic[2];          // glossy images, -1 = none
    const char* title;
    const char* text;
    int go;              // GO_*
    int tab;             // GO_TAB
    const char* dialog;  // GO_DIALOG: UiWinOpenDialog name
};

const int KIT = 1000;   // pictures >= KIT are kit vector icons (KIT + kit::Icon)

// A glossy image fitted in a box (the glow margin is cut off), centred on cx, cy.
void Pic(int id, float cx, float cy, float boxW, float boxH, int alpha = 255) {
    if (id >= KIT) {
        const float sz = (boxW < boxH ? boxW : boxH) * (id == KIT + IC_HELP ? 1.6f : 0.8f);   // the help glyph is drawn small
        DrawIcon((Icon)(id - KIT), cx, cy, sz, kGold);
        return;
    }
    ImTextureID tex = 0;
    int tw = 0, th = 0, pad = 0;
    if (id < 0 || !UiGlossyTexture(id, &tex, &tw, &th, &pad)) return;
    const float uw = (float)(tw - 2 * pad), uh = (float)(th - 2 * pad);
    if (uw <= 0.0f || uh <= 0.0f) return;
    const float s = boxW / uw < boxH / uh ? boxW / uw : boxH / uh;
    const float w = uw * s, h = uh * s;
    const ImVec2 uv0((float)pad / tw, (float)pad / th), uv1(1.0f - (float)pad / tw, 1.0f - (float)pad / th);
    g_dl->AddImage(tex, P(cx - w * 0.5f, cy - h * 0.5f), P(cx + w * 0.5f, cy + h * 0.5f), uv0, uv1, IM_COL32(255, 255, 255, alpha));
}

// A key cap: its glossy picture when there is one, else a drawn cap with the label.
float KeyCap(int pic, const char* label, float x, float cy) {
    if (pic >= 0) { Pic(pic, x + 17.0f, cy, 34.0f, 34.0f); return 34.0f; }
    const float w = TxtW(g_fontGCaps, 13.0f, label) + 16.0f;
    g_dl->AddRectFilled(P(x, cy - 15.0f), P(x + w, cy + 15.0f), Col(0x1C2838), 6.0f * g_k);
    g_dl->AddRect(P(x, cy - 15.0f), P(x + w, cy + 15.0f), Col(0x4A5E78), 6.0f * g_k, ImDrawCornerFlags_All, 1.0f);
    Txt(g_fontGCaps, 13.0f, x + w * 0.5f, cy - 8.0f, kTxt, label, 1);
    return w;
}

// Wraps text to a width; returns the height used.
float Wrap(ImFont* f, float size, float x, float y, float w, unsigned rgb, const char* t, float lineH) {
    char line[256];
    float yy = y;
    const char* p = t;
    while (*p) {
        int n = 0, lastSpace = -1;
        while (p[n] && p[n] != '\n' && n < 255) {
            line[n] = p[n];
            line[n + 1] = 0;
            if (TxtW(f, size, line) > w) break;
            if (p[n] == ' ') lastSpace = n;
            n++;
        }
        if (p[n] && p[n] != '\n' && lastSpace > 0) n = lastSpace;
        line[n] = 0;
        Txt(f, size, x, yy, rgb, line);
        yy += lineH;
        p += n;
        while (*p == ' ' || *p == '\n') p++;
    }
    return yy - y;
}

void Column(int col, float x, float y, float w, float h, int pic, const char* title, const char* sub,
            const GuideStep* steps, int n, int& tab) {
    Card(x, y, w, h);
    // Header: picture, title, one line saying who it is for
    Pic(pic, x + 46.0f, y + 44.0f, 58.0f, 58.0f);
    Txt(g_fontGTitle, 26.0f, x + 86.0f, y + 18.0f, kGold, title);
    Txt(g_fontGSmall, 15.0f, x + 86.0f, y + 50.0f, kTxt3, sub);
    g_dl->AddRectFilledMultiColor(P(x + 20.0f, y + 82.0f), P(x + w * 0.7f, y + 84.0f),
                                  Col(kGold, 160), Col(kGold, 0), Col(kGold, 0), Col(kGold, 160));
    const float stepH = (h - 100.0f) / n;
    for (int i = 0; i < n; i++) {
        const GuideStep& s = steps[i];
        const float sy = y + 94.0f + i * stepH;
        char id[24];
        _snprintf(id, sizeof(id) - 1, "##gd%d_%d", col, i);
        id[sizeof(id) - 1] = 0;
        bool hot = false;
        bool clicked = false;
        if (s.go != GO_NONE) clicked = Button(id, x + 10.0f, sy, w - 20.0f, stepH - 6.0f, &hot);
        if (hot) g_dl->AddRectFilled(P(x + 10.0f, sy), P(x + w - 10.0f, sy + stepH - 6.0f), Col(0xFFFFFF, 14), 10.0f * g_k);
        // number
        const float ncx = x + 30.0f, ncy = sy + 24.0f;
        g_dl->AddCircle(P(ncx, ncy), 13.0f * g_k, Col(kGold), 24, 1.5f * g_k);
        char num[4];
        _snprintf(num, sizeof(num) - 1, "%d", i + 1);
        num[sizeof(num) - 1] = 0;
        Txt(g_fontGBodyM, 17.0f, ncx, ncy - 10.0f, kGold, num, 1);
        // pictures
        const float pcx = x + 82.0f, pcy = sy + (stepH - 6.0f) * 0.5f;
        if (s.pic[1] >= 0) { Pic(s.pic[0], pcx - 14.0f, pcy - 6.0f, 40.0f, 40.0f); Pic(s.pic[1], pcx + 14.0f, pcy + 6.0f, 40.0f, 40.0f); }
        else Pic(s.pic[0], pcx, pcy, 54.0f, 54.0f);
        // words
        const float tx = x + 122.0f, tw = w - 122.0f - (s.go != GO_NONE ? 48.0f : 16.0f);
        Txt(g_fontGBodyM, 18.0f, tx, sy + 6.0f, kTxt, s.title);
        Wrap(g_fontGSmall, 15.0f, tx, sy + 30.0f, tw, kTxt2, s.text, 18.0f);
        if (s.go != GO_NONE) {
            const float ax = x + w - 30.0f, ay = sy + (stepH - 6.0f) * 0.5f;
            const unsigned c = hot ? kGold : 0x4A5E78;
            g_dl->AddLine(P(ax - 5.0f, ay - 8.0f), P(ax + 3.0f, ay), Col(c), 2.0f * g_k);
            g_dl->AddLine(P(ax + 3.0f, ay), P(ax - 5.0f, ay + 8.0f), Col(c), 2.0f * g_k);
        }
        if (i + 1 < n)
            g_dl->AddLine(P(x + 30.0f, sy + 40.0f), P(x + 30.0f, sy + stepH - 8.0f), Col(kGold, 70), 1.0f * g_k);
        if (clicked) {
            if (s.go == GO_TAB) tab = s.tab;
            else if (s.go == GO_DIALOG) { if (s.tab >= 0) tab = s.tab; UiWinOpenDialog(s.dialog); }
        }
    }
}

GuideStep S(int p0, int p1, const char* title, const char* text, int go, int tab, const char* dialog = nullptr) {
    GuideStep s;
    s.pic[0] = p0; s.pic[1] = p1;
    s.title = title; s.text = text; s.go = go; s.tab = tab; s.dialog = dialog;
    return s;
}

}  // namespace

void GuideShowStep(int, int) {}   // the old slideshow's entry point: one page now, nothing to pick

void DrawGuidePageWin(float w, float h, int& tab) {
    (void)h;
    UiGlossyHeader(tab, w);
    Begin(w);
    const float top = 150.0f, colW = 384.0f, gap = 20.0f, colH = 420.0f, x0 = 44.0f;

    const GuideStep pc[4] = {
        S(KIT + IC_GAMES, -1,
          L4("Ajoute tes dossiers de jeux", "Add your game folders", "Añade tus carpetas de juegos", "Adicione suas pastas de jogos"),
          L4("ISO, dossiers extraits, GOD et XBLA sont trouvés tout seuls.", "ISO, extracted folders, GOD and XBLA are found by themselves.",
             "ISO, carpetas extraídas, GOD y XBLA se encuentran solos.", "ISO, pastas extraídas, GOD e XBLA são achados sozinhos."),
          GO_DIALOG, 1, "games-folders"),
        S(GA_ICON_KB, GA_ICON_MS,
          L4("Règle tes touches et ta souris", "Set your keys and mouse", "Ajusta tus teclas y tu ratón", "Ajuste suas teclas e seu mouse"),
          L4("Clique un bouton de la manette, puis appuie sur la touche voulue.", "Click a controller button, then press the key you want.",
             "Pulsa un botón del mando y luego la tecla que quieras.", "Clique num botão do controle e aperte a tecla desejada."),
          GO_TAB, 0),
        S(GA_PAD_FRONT, -1,
          L4("Joue dans Xenia", "Play in Xenia", "Juega en Xenia", "Jogue no Xenia"),
          L4("Choisis un jeu, puis Jouer dans Xenia. F12 active la visée souris.", "Pick a game, then Play in Xenia. F12 turns mouse aiming on.",
             "Elige un juego y luego Jugar en Xenia. F12 activa el apuntado.", "Escolha um jogo e depois Jogar no Xenia. F12 liga a mira."),
          GO_TAB, 1),
        S(GA_PG_CALIB, -1,
          L4("La souris traîne ? Camera Finder", "Mouse lagging? Camera Finder", "¿El ratón se retrasa? Camera Finder", "Mouse atrasando? Camera Finder"),
          L4("Il trouve la caméra du jeu : la souris vise alors directement.", "It finds the game's camera: the mouse then aims directly.",
             "Encuentra la cámara del juego: el ratón apunta directo.", "Ele acha a câmera do jogo: o mouse mira direto."),
          GO_TAB, 1),
    };
    const GuideStep console[4] = {
        S(GA_ICON_KB, GA_ICON_MS,
          L4("Branche clavier et souris", "Plug in keyboard and mouse", "Conecta teclado y ratón", "Conecte teclado e mouse"),
          L4("Sur la console, une fois Aurora affiché. Puis Recevoir ici.", "Into the console, once Aurora is showing. Then Receive here.",
             "En la consola, con Aurora en pantalla. Luego Recibir aquí.", "No console, com o Aurora na tela. Depois Receber aqui."),
          GO_TAB, 0),
        S(GA_K_W, GA_K_ENTER,
          L4("Règle, puis Envoyer", "Set up, then Send", "Ajusta y luego Enviar", "Ajuste e depois Enviar"),
          L4("Tout se garde sur le PC ; Envoyer le met sur la console.", "Everything is kept on the PC; Send puts it on the console.",
             "Todo se guarda en el PC; Enviar lo pone en la consola.", "Tudo fica no PC; Enviar coloca no console."),
          GO_TAB, 0),
        S(KIT + IC_GAMES, -1,
          L4("Un profil par jeu", "One profile per game", "Un perfil por juego", "Um perfil por jogo"),
          L4("Choisis le jeu, ouvre sa fiche : il s'active tout seul en jeu.", "Pick the game, open its page: it switches on by itself in game.",
             "Elige el juego, abre su ficha: se activa solo en el juego.", "Escolha o jogo, abra a ficha: ele liga sozinho no jogo."),
          GO_TAB, 1),
        S(GA_KP_BACK_S, GA_KP_START_S,
          L4("En jeu, sans revenir ici", "In game, without coming back", "En el juego, sin volver aquí", "No jogo, sem voltar aqui"),
          L4("BACK + START (maintenir) : changer une touche sur place.", "BACK + START (hold): change a key on the spot.",
             "BACK + START (mantener): cambiar una tecla al momento.", "BACK + START (segurar): trocar uma tecla na hora."),
          GO_DIALOG, -1, "shortcuts"),
    };
    const GuideStep setup[4] = {
        S(KIT + IC_CONSOLE, -1,
          L4("Console dans Aurora, même réseau", "Console in Aurora, same network", "Consola en Aurora, misma red", "Console no Aurora, mesma rede"),
          L4("L'application la trouve seule. Sinon, entre son adresse IP.", "The app finds it by itself. Otherwise, type its IP address.",
             "La aplicación la encuentra sola. Si no, escribe su IP.", "O aplicativo a acha sozinho. Senão, digite o IP."),
          GO_DIALOG, -1, "connection"),
        S(GA_PG_GEAR, -1,
          L4("Installer et réparer", "Install and repair", "Instalar y reparar", "Instalar e reparar"),
          L4("Plugin, Studio et launch.ini, avec copie de sauvegarde avant.", "Plugin, Studio and launch.ini, with a backup first.",
             "Plugin, Studio y launch.ini, con copia de seguridad antes.", "Plugin, Studio e launch.ini, com cópia de segurança antes."),
          GO_DIALOG, -1, "install"),
        S(GA_KP_GUIDE, -1,
          L4("Redémarrage et vérification", "Restart and check", "Reinicio y comprobación", "Reinício e verificação"),
          L4("La console redémarre, puis l'application vérifie le plugin.", "The console restarts, then the app checks the plugin.",
             "La consola se reinicia y la aplicación comprueba el plugin.", "O console reinicia e o aplicativo verifica o plugin."),
          GO_NONE, -1),
        S(KIT + IC_HELP, -1,
          L4("Un souci ? Envoie un rapport", "A problem? Send a report", "¿Un problema? Envía un informe", "Um problema? Envie um relatório"),
          L4("Page Support : les journaux partent en un clic, sans données perso.", "Support page: the logs go in one click, no personal data.",
             "Página Soporte: los registros se envían en un clic, sin datos personales.", "Página Suporte: os registros vão num clique, sem dados pessoais."),
          GO_TAB, 4),
    };

    Column(0, x0, top, colW, colH, GA_SPLASH_BADGE,
           L4("Jouer sur PC", "Play on the PC", "Jugar en el PC", "Jogar no PC"),
           L4("Xenia, clavier et souris du PC", "Xenia, the PC's keyboard and mouse", "Xenia, teclado y ratón del PC", "Xenia, teclado e mouse do PC"),
           pc, 4, tab);
    Column(1, x0 + colW + gap, top, colW, colH, GA_PAD_FRONT,
           L4("Jouer sur la console", "Play on the console", "Jugar en la consola", "Jogar no console"),
           L4("Réglé ici, envoyé à la console", "Set up here, sent to the console", "Ajustado aquí, enviado a la consola", "Ajustado aqui, enviado ao console"),
           console, 4, tab);
    Column(2, x0 + 2 * (colW + gap), top, colW, colH, GA_PG_GEAR,
           L4("Installer la console", "Set up the console", "Preparar la consola", "Preparar o console"),
           L4("Une seule fois, depuis ce PC", "Once, from this PC", "Una sola vez, desde este PC", "Uma vez, a partir deste PC"),
           setup, 4, tab);

    // In-game keys, both sides
    const float sy = top + colH + 14.0f, sh = 108.0f, sw = 3 * colW + 2 * gap;
    Card(x0, sy, sw, sh);
    struct Key { int pic; const char* cap; const char* what; };
    const Key pcKeys[] = {
        { GA_K_F12, "F12", L4("visée", "aim", "apuntar", "mira") },
        { GA_K_F8, "F8", L4("surcouche", "overlay", "superposición", "sobreposição") },
        { GA_K_F10, "F10", L4("arrêter", "stop", "detener", "parar") },
    };
    const Key conKeys[] = {
        { GA_KP_BACK_S, "BACK", nullptr }, { GA_KP_START_S, "START", L4("liaison rapide", "quick bind", "asignación rápida", "atribuição rápida") },
        { GA_K_F9, "F9", L4("garder le profil", "save the profile", "guardar el perfil", "salvar o perfil") },
        { GA_K_F12, "F12", L4("caméra (maintenir)", "camera (hold)", "cámara (mantener)", "câmera (segurar)") },
        { -1, L4("Win+Maj+X", "Win+Shift+X", "Win+Mayús+X", "Win+Shift+X"), L4("pause", "pause", "pausa", "pausa") },
    };
    const Key* rows[2] = { pcKeys, conKeys };
    const int counts[2] = { 3, 5 };
    const char* rowName[2] = { L4("EN JEU SUR PC", "IN GAME ON PC", "EN JUEGO EN PC", "NO JOGO NO PC"),
                               L4("EN JEU SUR CONSOLE", "IN GAME ON CONSOLE", "EN JUEGO EN CONSOLA", "NO JOGO NO CONSOLE") };
    for (int r = 0; r < 2; r++) {
        const float cy = sy + 30.0f + r * 48.0f;
        Txt(g_fontGCaps, 14.0f, x0 + 22.0f, cy - 9.0f, kTxt3, rowName[r]);
        float kx = x0 + 200.0f;
        for (int i = 0; i < counts[r]; i++) {
            kx += KeyCap(rows[r][i].pic, rows[r][i].cap, kx, cy) + 6.0f;
            if (rows[r][i].what) {
                kx += Txt(g_fontGBody, 16.0f, kx + 2.0f, cy - 10.0f, kTxt2, rows[r][i].what) + 26.0f;
            }
        }
    }
}
