#include "aim_page_win.h"

#include <windows.h>
#include <shobjidl.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include <string>
#include <vector>

#include "imgui.h"

#include "../../application/ui_glossy.h"
#include "camfinder_win.h"
#include "game_tools_win.h"
#include "model_win.h"
#include "pad_profile_win.h"
#include "../../X360Remap/mapping.h"
#include "platform_win.h"
#include "sync.h"
#include "ui_kit_win.h"
#include "ui_win.h"
#include "win_i18n.h"
#include "xenia_games_win.h"
#include "xenia_pad_win.h"
#include "xenia_play_win.h"

using namespace kit;

namespace {

enum GameStatus { GS_UNKNOWN, GS_NOT_YET, GS_FOUND, GS_BUILT_IN };

struct Row {
    XeniaGame game;
    GameStatus status = GS_UNKNOWN;
};

struct Page {
    bool loaded = false;
    std::string exe;
    std::vector<Row> rows;
    std::vector<XeniaGame> added;     // "Add a game...", kept until the Studio closes
    int sel = 0, scroll = 0;
    PadState pad = PAD_NONE;
    uint64_t camStamp = ~0ull;
    PlayJobState lastJob = PLAYJOB_IDLE;
    bool askPad = false;              // "Play" clicked, the pad is not there yet: asking first (spec)
    uint64_t cfgStamp = 0;            // X360Remap.json written to the pad while playing
    std::vector<std::string> folders; // Games page: game folders scanned for games (game_folders.txt)
    std::vector<int> folderGames;     // games found in each at the last scan
    std::vector<std::vector<XeniaGame> > folderFound;   // what the last finished scan found, per folder
    bool foldersLoaded = false;
    std::vector<AimGameInfo> info;    // AimPageGames()
} g;

const unsigned kRed = 0xF08A80, kAmber = 0xF5D459;

// The profile of the keyboard and mouse chosen on the Keyboard & mouse page, for the pad.
std::string PadProfileNow() {
    const ModelDevice kb = ModelSelectedKeyboard(), ms = ModelSelectedMouse();
    return BuildPadProfile(kb.valid ? FindMapping(kb.vid, kb.pid) : nullptr, ms.valid ? FindMapping(ms.vid, ms.pid) : nullptr);
}

void StartPlay(const std::string& exe, const std::string& game, uint32_t tid) {
    g.cfgStamp = plat::FileStamp(ModelConfigPath());
    const ModelDevice ms = ModelSelectedMouse();
    XeniaPlayStart(exe, game, tid, PadProfileNow(), ResolveEffectiveMouseSettings(ms.valid ? FindMapping(ms.vid, ms.pid) : nullptr, tid));
}

std::string FolderOf(const std::string& path) {
    const size_t slash = path.find_last_of("\\/");
    return slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
}
std::string FileOf(const std::string& path) { return path.substr(FolderOf(path).size()); }

// Longest end (keepEnd) or start of t that fits in maxW, with "..." where it was cut.
std::string Fit(ImFont* f, float size, const std::string& t, float maxW, bool keepEnd) {
    if (TxtW(f, size, t.c_str()) <= maxW) return t;
    for (size_t n = t.size(); n > 0; n--) {
        const std::string s = keepEnd ? "..." + t.substr(t.size() - n) : t.substr(0, n) + "...";
        if (TxtW(f, size, s.c_str()) <= maxW) return s;
    }
    return "...";
}

GameStatus StatusOf(uint32_t tid) {
    if (!tid) return GS_UNKNOWN;
    GameCameraInfo c;
    GameCameras(tid, c);
    return !c.xenia.empty() ? GS_FOUND : !c.builtin.empty() ? GS_BUILT_IN : GS_NOT_YET;   // Xenia reads its own lines first
}

void RefreshStatuses() {
    g.camStamp = CameraFilesStamp();
    for (size_t i = 0; i < g.rows.size(); i++) g.rows[i].status = StatusOf(g.rows[i].game.titleId);
}

std::string FoldersFile() { return plat::DataDir() + "game_folders.txt"; }

void LoadFolders() {
    g.foldersLoaded = true;
    g.folders.clear();
    std::string text;
    plat::ReadWholeFile(FoldersFile(), text);
    size_t a = 0;
    while (a < text.size()) {
        size_t b = text.find('\n', a);
        if (b == std::string::npos) b = text.size();
        std::string line = text.substr(a, b - a);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (!line.empty()) g.folders.push_back(line);
        a = b + 1;
    }
}

// The folder scan runs on its own thread (a big library takes seconds): the page keeps drawing and
// shows how far it is. The result is taken on the UI thread (TakeScan), then the list is rebuilt.
struct Scan {
    std::thread thread;
    std::atomic<bool> running{ false }, finished{ false };
    std::atomic<int> done{ 0 }, total{ 0 };
    std::vector<std::string> folders;
    std::vector<std::vector<XeniaGame> > found;
    ~Scan() { if (thread.joinable()) thread.detach(); }   // closing mid-scan: the process ends, do not wait for it
} s_scan;

void StartScan() {
    if (s_scan.running) return;
    if (s_scan.thread.joinable()) s_scan.thread.join();
    s_scan.folders = g.folders;
    s_scan.found.assign(g.folders.size(), std::vector<XeniaGame>());
    s_scan.done = 0; s_scan.total = 0; s_scan.finished = false; s_scan.running = true;
    s_scan.thread = std::thread([] {
        std::vector<std::vector<std::string> > files(s_scan.folders.size());
        int total = 0;
        for (size_t f = 0; f < files.size(); f++) { files[f] = ListGameFiles(s_scan.folders[f]); total += (int)files[f].size(); }
        s_scan.total = total > 0 ? total : 1;
        for (size_t f = 0; f < files.size(); f++)
            for (size_t i = 0; i < files[f].size(); i++) {
                XeniaGame game;
                if (ReadGameEntry(files[f][i], &game)) s_scan.found[f].push_back(game);
                s_scan.done++;
            }
        if (!total) s_scan.done = 1;
        s_scan.finished = true;
    });
}

void Reload();
// The scan is over: its games go into the list (UI thread only).
void TakeScan() {
    if (!s_scan.running || !s_scan.finished) return;
    s_scan.thread.join();
    s_scan.running = false;
    if (s_scan.folders == g.folders) g.folderFound = s_scan.found;   // folders changed meanwhile: scan again
    else { StartScan(); return; }
    Reload();
}

void SaveFolders() {
    std::string text;
    for (size_t i = 0; i < g.folders.size(); i++) text += g.folders[i] + "\r\n";
    if (!plat::WriteWholeFile(FoldersFile(), text)) plat::Toast("%s", L4("Dossiers pas enregistrés", "Folders not saved", "Carpetas no guardadas", "Pastas não salvas"));
}

void Reload() {
    const bool first = !g.loaded;
    g.loaded = true;
    if (!g.foldersLoaded) LoadFolders();
    if (first) StartScan();
    g.exe = plat::Settings().xeniaExe;
    const std::string keep = g.sel >= 0 && g.sel < (int)g.rows.size() ? g.rows[g.sel].game.path : std::string();
    g.rows.clear();
    std::vector<XeniaGame> games = g.exe.empty() ? std::vector<XeniaGame>() : LoadXeniaGames(g.exe);
    for (size_t i = 0; i < g.added.size(); i++) {
        bool dup = false;
        for (size_t k = 0; k < games.size() && !dup; k++) dup = _stricmp(games[k].path.c_str(), g.added[i].path.c_str()) == 0;
        if (!dup) games.insert(games.begin(), g.added[i]);
    }
    g.folderGames.assign(g.folders.size(), 0);
    for (size_t f = 0; f < g.folders.size() && f < g.folderFound.size(); f++) {   // Games page: the last scan of the game folders
        const std::vector<XeniaGame>& found = g.folderFound[f];
        g.folderGames[f] = (int)found.size();
        for (size_t i = 0; i < found.size(); i++) {
            bool dup = false;
            for (size_t k = 0; k < games.size() && !dup; k++) dup = _stricmp(games[k].path.c_str(), found[i].path.c_str()) == 0;
            if (!dup) games.push_back(found[i]);
        }
    }
    g.sel = 0;
    for (size_t i = 0; i < games.size(); i++) {
        Row r;
        r.game = games[i];
        if (r.game.name.empty()) r.game.name = FileOf(r.game.path);
        if (!keep.empty() && _stricmp(keep.c_str(), r.game.path.c_str()) == 0) g.sel = (int)i;
        g.rows.push_back(r);
    }
    g.pad = g.exe.empty() ? PAD_NONE : PadStateIn(FolderOf(g.exe));
    RefreshStatuses();
}

void Pill(float x, float y, const char* label, unsigned rgb) {
    const float w = TxtW(g_fontGCaps, 14.0f, label) + 20.0f;
    g_dl->AddRectFilled(P(x - w, y), P(x, y + 24.0f), Col(rgb, 40), 12.0f * g_k);
    g_dl->AddRect(P(x - w, y), P(x, y + 24.0f), Col(rgb, 160), 12.0f * g_k, ImDrawCornerFlags_All, 1.0f);
    Txt(g_fontGCaps, 14.0f, x - w * 0.5f, y + 4.0f, rgb, label, 1);
}

const char* StatusLabel(GameStatus s) {
    switch (s) {
    case GS_BUILT_IN: return L4("INTÉGRÉE", "BUILT IN", "INTEGRADO", "INTEGRADA");
    case GS_FOUND:    return L4("TROUVÉE", "FOUND", "ENCONTRADO", "ENCONTRADA");
    case GS_NOT_YET:  return L4("PAS ENCORE", "NOT YET", "AÚN NO", "AINDA NÃO");
    default:          return L4("INCONNU", "UNKNOWN", "DESCONOCIDO", "DESCONHECIDO");
    }
}
unsigned StatusColor(GameStatus s) { return s == GS_BUILT_IN || s == GS_FOUND ? kGreen : s == GS_NOT_YET ? kAmber : kTxt3; }

void ChooseXenia() {
    std::string path;
    if (!plat::OpenFileDialog(GetActiveWindow(), L"Xenia (xenia*.exe)\0xenia*.exe\0*.exe\0*.exe\0\0", path)) return;
    if (XeniaKindOf(path) == XENIA_UNKNOWN) {
        plat::Toast("%s", L4("Ce n'est pas Xenia : choisis xenia_canary.exe ou xenia_canary_mousehook.exe",
                             "This is not Xenia: choose xenia_canary.exe or xenia_canary_mousehook.exe",
                             "No es Xenia: elige xenia_canary.exe o xenia_canary_mousehook.exe",
                             "Isto não é o Xenia: escolha xenia_canary.exe ou xenia_canary_mousehook.exe"));
        return;
    }
    WinSettings& s = plat::Settings();
    if (path.size() >= sizeof(s.xeniaExe)) { plat::Toast("%s", L4("Chemin trop long", "Path too long", "Ruta demasiado larga", "Caminho longo demais")); return; }
    memcpy(s.xeniaExe, path.c_str(), path.size() + 1);
    plat::SaveSettings();
    Reload();
}

void AddGame() {
    std::string path;
    if (!plat::OpenFileDialog(GetActiveWindow(), L"Xbox 360 (*.xex, *.iso)\0*.xex;*.iso\0\0", path)) return;
    XeniaGame x;
    x.path = path;
    x.titleId = TitleIdFromFile(path);
    x.name = FileOf(path);
    if (_stricmp(x.name.c_str(), "default.xex") == 0) {   // an extracted game: name it after its folder
        const std::string dir = FolderOf(path);
        x.name = FileOf(dir.empty() ? dir : dir.substr(0, dir.size() - 1));
    }
    g.added.push_back(x);
    g.sel = -1;
    Reload();
    for (size_t i = 0; i < g.rows.size(); i++)
        if (_stricmp(g.rows[i].game.path.c_str(), path.c_str()) == 0) g.sel = (int)i;
    if (g.sel < 0) g.sel = 0;
}

// --- left card: Xenia ----------------------------------------------------------------
void DrawXeniaCard(float x, float y, float w, float h, bool busy) {
    Card(x, y, w, h);
    Section(x + 22.0f, y + 18.0f, "XENIA");
    float cy = y + 50.0f;
    if (g.exe.empty()) {
        Txt(g_fontGBody, 18.0f, x + 22.0f, cy, kTxt2, L4("Choisis l'exe de Xenia :", "Choose the Xenia exe:", "Elige el exe de Xenia:", "Escolha o exe do Xenia:"));
        Txt(g_fontGSmall, 16.0f, x + 22.0f, cy + 26.0f, kTxt3, "xenia_canary.exe");
        Txt(g_fontGSmall, 16.0f, x + 22.0f, cy + 48.0f, kTxt3, "xenia_canary_mousehook.exe");
        cy += 84.0f;
    } else {
        const XeniaKind k = XeniaKindOf(g.exe);
        Txt(g_fontGBodyM, 22.0f, x + 22.0f, cy, kTxt, k == XENIA_MOUSEHOOK ? "Xenia Mousehook" : "Xenia Canary");
        Txt(g_fontGSmall, 15.0f, x + 22.0f, cy + 32.0f, kTxt3, Fit(g_fontGSmall, 15.0f, g.exe, w - 44.0f, true).c_str());
        cy += 66.0f;
        const char* padText = "";
        unsigned padCol = kTxt2;
        switch (g.pad) {
        case PAD_CURRENT: padText = L4("Manette X360Remap : installée", "X360Remap pad: installed", "Mando X360Remap: instalado", "Controle X360Remap: instalado"); padCol = kGreen; break;
        case PAD_OLD: padText = L4("Manette X360Remap : mise à jour au prochain Jouer", "X360Remap pad: updated at the next Play",
                                   "Mando X360Remap: se actualiza al próximo Jugar", "Controle X360Remap: atualizado no próximo Jogar"); break;
        case PAD_FOREIGN: padText = L4("Un autre xinput1_4.dll est là : gardé en copie au premier Jouer", "Another xinput1_4.dll is there: kept as a copy at the first Play",
                                       "Hay otro xinput1_4.dll: se guarda una copia al primer Jugar", "Há outro xinput1_4.dll: uma cópia é guardada no primeiro Jogar"); padCol = kAmber; break;
        default: padText = L4("Manette X360Remap : installée au premier Jouer", "X360Remap pad: installed at the first Play",
                              "Mando X360Remap: se instala al primer Jugar", "Controle X360Remap: instalado no primeiro Jogar"); break;
        }
        Txt(g_fontGSmall, 15.0f, x + 22.0f, cy, padCol, Fit(g_fontGSmall, 15.0f, padText, w - 44.0f, false).c_str());
        cy += 34.0f;
    }
    // The controls Xenia gets: the profile of the keyboard and mouse of the Keyboard & mouse page.
    {
        const ModelDevice kb = ModelSelectedKeyboard(), ms = ModelSelectedMouse();
        Section(x + 22.0f, cy, L4("TES CONTRÔLES DANS XENIA", "YOUR CONTROLS IN XENIA", "TUS CONTROLES EN XENIA", "SEUS CONTROLES NO XENIA"));
        const std::string kbLine = std::string(L4("Clavier : ", "Keyboard: ", "Teclado: ", "Teclado: ")) +
                                   (kb.valid ? kb.name : L4("disposition par défaut", "default layout", "disposición por defecto", "layout padrão"));
        const std::string msLine = std::string(L4("Souris : ", "Mouse: ", "Ratón: ", "Mouse: ")) +
                                   (ms.valid ? ms.name : L4("boutons par défaut", "default buttons", "botones por defecto", "botões padrão"));
        Txt(g_fontGSmall, 15.0f, x + 22.0f, cy + 24.0f, kTxt2, Fit(g_fontGSmall, 15.0f, kbLine, w - 44.0f, false).c_str());
        Txt(g_fontGSmall, 15.0f, x + 22.0f, cy + 46.0f, kTxt2, Fit(g_fontGSmall, 15.0f, msLine, w - 44.0f, false).c_str());
        if (PillButton("##aim_keys", x + 22.0f, cy + 74.0f, w - 44.0f, 36.0f,
                       L4("Régler mes touches", "Set my keys", "Ajustar mis teclas", "Ajustar minhas teclas"), false)) ModelSetTab(0);
        cy += 124.0f;
    }
    if (!busy && PillButton("##aim_xenia", x + 22.0f, cy, w - 44.0f, 40.0f,
                            g.exe.empty() ? L4("Choisir Xenia...", "Choose Xenia...", "Elegir Xenia...", "Escolher o Xenia...")
                                          : L4("Changer de Xenia...", "Change Xenia...", "Cambiar de Xenia...", "Trocar o Xenia..."),
                            g.exe.empty())) ChooseXenia();

    // Keys while playing, at the bottom of the card.
    const float ky = y + h - 150.0f;
    Section(x + 22.0f, ky, L4("EN JEU", "IN GAME", "EN EL JUEGO", "NO JOGO"));
    const char* keys[4][2] = {
        { "F12", L4("visée oui / non (souris rendue au PC)", "aim on / off (mouse back to the PC)", "apuntado sí / no (ratón al PC)", "mira sim / não (mouse de volta ao PC)") },
        { "F8", L4("surcouche", "overlay", "superposición", "sobreposição") },
        { "F10", L4("arrêter la visée", "stop the aim", "detener el apuntado", "parar a mira") },
        { L4("Touches", "Keys", "Teclas", "Teclas"), L4("celles de ton profil", "those of your profile", "las de tu perfil", "as do seu perfil") },
    };
    for (int i = 0; i < 4; i++) {
        Txt(g_fontGBodyM, 15.0f, x + 22.0f, ky + 26.0f + i * 23.0f, kGold, keys[i][0]);
        Txt(g_fontGSmall, 15.0f, x + 100.0f, ky + 26.0f + i * 23.0f, kTxt2, keys[i][1]);
    }
}

// --- middle card: games -----------------------------------------------------------------
void DrawGamesCard(float x, float y, float w, float h, bool busy, const PlayJobView& v) {
    Card(x, y, w, h);
    Section(x + 22.0f, y + 18.0f, L4("JEUX DE XENIA", "XENIA GAMES", "JUEGOS DE XENIA", "JOGOS DO XENIA"));
    const float listY = y + 48.0f, rowH = 58.0f, listH = h - 48.0f - 66.0f;
    const int visible = (int)(listH / rowH);
    if (g.rows.empty()) {
        const char* t = g.exe.empty() ? L4("Choisis d'abord Xenia.", "Choose Xenia first.", "Elige primero Xenia.", "Escolha primeiro o Xenia.")
                                      : L4("Aucun jeu récent dans Xenia : ajoute un jeu.", "No recent game in Xenia: add a game.",
                                           "Ningún juego reciente en Xenia: añade un juego.", "Nenhum jogo recente no Xenia: adicione um jogo.");
        Txt(g_fontGBody, 18.0f, x + 22.0f, listY + 6.0f, kTxt2, Fit(g_fontGBody, 18.0f, t, w - 44.0f, false).c_str());
    }
    if (ImGui::IsMouseHoveringRect(P(x, listY), P(x + w, listY + listH))) g.scroll -= (int)ImGui::GetIO().MouseWheel;
    const int maxScroll = (int)g.rows.size() > visible ? (int)g.rows.size() - visible : 0;
    if (g.scroll > maxScroll) g.scroll = maxScroll;
    if (g.scroll < 0) g.scroll = 0;
    for (int i = g.scroll; i < (int)g.rows.size() && i < g.scroll + visible; i++) {
        const Row& r = g.rows[i];
        const float ry = listY + (i - g.scroll) * rowH;
        char id[32];
        _snprintf(id, sizeof(id) - 1, "##aim_game%d", i); id[sizeof(id) - 1] = 0;
        bool hot = false;
        if (Button(id, x + 10.0f, ry, w - 20.0f, rowH - 4.0f, &hot) && !busy) g.sel = i;
        const bool running = v.state == PLAYJOB_PLAYING && v.runningTitle && v.runningTitle == r.game.titleId;
        if (i == g.sel) g_dl->AddRectFilled(P(x + 10.0f, ry), P(x + w - 10.0f, ry + rowH - 4.0f), Col(0x1A2B47), 9.0f * g_k);
        else if (hot) g_dl->AddRectFilled(P(x + 10.0f, ry), P(x + w - 10.0f, ry + rowH - 4.0f), Col(0x111E33), 9.0f * g_k);
        if (i == g.sel) g_dl->AddRectFilled(P(x + 10.0f, ry + 8.0f), P(x + 14.0f, ry + rowH - 12.0f), Col(kGold), 2.0f * g_k);
        const char* label = StatusLabel(r.status);
        const float pillW = TxtW(g_fontGCaps, 14.0f, label) + 20.0f;
        Txt(g_fontGBodyM, 19.0f, x + 26.0f, ry + 7.0f, kTxt, Fit(g_fontGBodyM, 19.0f, r.game.name, w - 70.0f - pillW, false).c_str());
        Txt(g_fontGSmall, 14.0f, x + 26.0f, ry + 33.0f, running ? kGreen : kTxt3,
            running ? L4("en cours dans Xenia", "running in Xenia", "en curso en Xenia", "rodando no Xenia")
                    : Fit(g_fontGSmall, 14.0f, FileOf(r.game.path), w - 70.0f - pillW, true).c_str());
        Pill(x + w - 22.0f, ry + 15.0f, label, StatusColor(r.status));
    }
    if (maxScroll > 0) {   // scroll position, thin bar on the right
        const float t = (float)g.scroll / maxScroll, bh = listH * visible / g.rows.size();
        g_dl->AddRectFilled(P(x + w - 6.0f, listY + (listH - bh) * t), P(x + w - 3.0f, listY + (listH - bh) * t + bh), Col(0x2F4A70), 2.0f * g_k);
    }
    if (!busy && !g.exe.empty() &&
        PillButton("##aim_add", x + 22.0f, y + h - 56.0f, w - 44.0f, 40.0f, L4("Ajouter un jeu (.xex, .iso)...", "Add a game (.xex, .iso)...",
                                                                            "Añadir un juego (.xex, .iso)...", "Adicionar um jogo (.xex, .iso)..."), false)) AddGame();
}

// --- right card: the chosen game ----------------------------------------------------------
std::string JobText(const PlayJobView& v, unsigned* col) {
    *col = kTxt2;
    char buf[200];
    switch (v.state) {
    case PLAYJOB_STARTING: return L4("Lancement de Xenia...", "Starting Xenia...", "Iniciando Xenia...", "Iniciando o Xenia...");
    case PLAYJOB_WAITING:
        if (v.attachedOnly) return L4("Xenia est déjà ouvert : lance le jeu dedans, ou ferme Xenia et clique Jouer.",
                                      "Xenia is already open: start the game in it, or close Xenia and click Play.",
                                      "Xenia ya está abierto: inicia el juego en él, o cierra Xenia y pulsa Jugar.",
                                      "O Xenia já está aberto: inicie o jogo nele, ou feche o Xenia e clique em Jogar.");
        return L4("Xenia charge le jeu... (jusqu'à 2 minutes)", "Xenia is loading the game... (up to 2 minutes)",
                  "Xenia está cargando el juego... (hasta 2 minutos)", "O Xenia está carregando o jogo... (até 2 minutos)");
    case PLAYJOB_PLAYING:
        *col = kGreen;
        if (!v.hasCamera) {   // no camera: the mouse plays as the right stick
            _snprintf(buf, sizeof(buf) - 1, L4("En jeu : souris = stick droit (%s, profil du jeu)   Visée %s (F12)", "Playing: mouse = right stick (%s, game profile)   Aim %s (F12)",
                                               "Jugando: ratón = stick derecho (%s, perfil del juego)   Apuntado %s (F12)", "Jogando: mouse = analógico direito (%s, perfil do jogo)   Mira %s (F12)"),
                      v.gimx ? "GIMX" : "Classic", v.aimOn ? "ON" : "OFF");
            buf[sizeof(buf) - 1] = 0;
            return buf;
        }
        _snprintf(buf, sizeof(buf) - 1, "%s %s (F12)   %s %d", L4("Visée", "Aim", "Apuntado", "Mira"), v.aimOn ? "ON" : "OFF",
                  L4("sensibilité", "sensitivity", "sensibilidad", "sensibilidade"), v.sens);
        buf[sizeof(buf) - 1] = 0;
        return buf;
    case PLAYJOB_ENDED: return L4("Session terminée.", "Session ended.", "Sesión terminada.", "Sessão encerrada.");
    case PLAYJOB_FAILED:
        *col = kRed;
        switch (v.error) {
        case PLAYERR_NO_XENIA: return L4("Xenia introuvable : choisis l'exe de Xenia.", "Xenia not found: choose the Xenia exe.", "Xenia no encontrado: elige el exe de Xenia.", "Xenia não encontrado: escolha o exe do Xenia.");
        case PLAYERR_LAUNCH: return L4("Xenia n'a pas démarré, ou s'est fermé.", "Xenia did not start, or closed.", "Xenia no se inició, o se cerró.", "O Xenia não iniciou, ou fechou.");
        case PLAYERR_PAD: return std::string(L4("Manette pas écrite à côté de Xenia : ", "Pad not written next to Xenia: ", "Mando no escrito junto a Xenia: ", "Controle não gravado ao lado do Xenia: ")) + v.note;
        case PLAYERR_TIMEOUT: return L4("Pas de jeu après 2 minutes. Le jeu démarre-t-il dans Xenia ? (Metro : le dossier extrait, pas l'ISO)",
                                        "No game after 2 minutes. Does the game start in Xenia? (Metro: the extracted folder, not the ISO)",
                                        "Ningún juego tras 2 minutos. ¿El juego arranca en Xenia? (Metro: la carpeta extraída, no la ISO)",
                                        "Nenhum jogo depois de 2 minutos. O jogo inicia no Xenia? (Metro: a pasta extraída, não a ISO)");
        case PLAYERR_OTHER_GAME: return std::string(L4("Xenia fait tourner un autre jeu : ", "Xenia is running another game: ", "Xenia ejecuta otro juego: ", "O Xenia está rodando outro jogo: ")) + v.note;
        default: return v.note;
        }
    default: return std::string();
    }
}

// Splits t into lines of at most maxW and draws them; returns the height used.
float Wrapped(ImFont* f, float size, float x, float y, float maxW, unsigned rgb, const std::string& t) {
    float cy = y;
    std::string line, word;
    auto flush = [&]() { if (!line.empty()) { Txt(f, size, x, cy, rgb, line.c_str()); cy += size + 6.0f; line.clear(); } };
    for (size_t i = 0; i <= t.size(); i++) {
        if (i == t.size() || t[i] == ' ') {
            const std::string tryLine = line.empty() ? word : line + " " + word;
            if (!line.empty() && TxtW(f, size, tryLine.c_str()) > maxW) { flush(); line = word; }
            else line = tryLine;
            word.clear();
        } else word += t[i];
    }
    flush();
    return cy - y;
}

void DrawGameCard(float x, float y, float w, float h, const PlayJobView& v) {
    Card(x, y, w, h);
    Section(x + 22.0f, y + 18.0f, L4("JEU CHOISI", "SELECTED GAME", "JUEGO ELEGIDO", "JOGO ESCOLHIDO"));
    const bool busy = XeniaPlayBusy();
    const Row* r = g.sel >= 0 && g.sel < (int)g.rows.size() ? &g.rows[g.sel] : nullptr;
    float cy = y + 50.0f;
    if (!r) {
        Txt(g_fontGBody, 18.0f, x + 22.0f, cy, kTxt3, L4("Aucun jeu choisi.", "No game selected.", "Ningún juego elegido.", "Nenhum jogo escolhido."));
    } else {
        cy += Wrapped(g_fontGTitle, 26.0f, x + 22.0f, cy, w - 44.0f, kTxt, r->game.name);
        char tid[32];
        _snprintf(tid, sizeof(tid) - 1, "Title ID %08X", (unsigned)r->game.titleId); tid[sizeof(tid) - 1] = 0;
        Txt(g_fontGSmall, 15.0f, x + 22.0f, cy + 2.0f, kTxt3, r->game.titleId ? tid : L4("Title ID illisible", "Title ID unreadable", "Title ID ilegible", "Title ID ilegível"));
        cy += 30.0f;
        const char* what = "";
        switch (r->status) {
        case GS_BUILT_IN: what = L4("Caméra intégrée au plugin : visée souris prête.", "Camera built into the plugin: mouse aim ready.",
                                    "Cámara integrada en el plugin: apuntado con ratón listo.", "Câmera integrada ao plugin: mira com mouse pronta."); break;
        case GS_FOUND: what = L4("Caméra trouvée sur ce PC : visée souris prête.", "Camera found on this PC: mouse aim ready.",
                                 "Cámara encontrada en este PC: apuntado con ratón listo.", "Câmera encontrada neste PC: mira com mouse pronta."); break;
        case GS_NOT_YET: what = L4("Pas encore de caméra : lance le jeu, va en jeu, puis Trouver la caméra.", "No camera yet: start the game, go in game, then Find the camera.",
                                   "Aún sin cámara: inicia el juego, entra en partida y luego Encontrar la cámara.", "Ainda sem câmera: inicie o jogo, entre no jogo e depois Encontrar a câmera."); break;
        default: what = L4("Title ID pas lisible dans ce fichier (jeu Arcade, disque débranché ?) : Jouer le lit au lancement du jeu.",
                           "Title ID not readable from this file (Arcade game, drive unplugged?): Play reads it when the game starts.",
                           "Title ID no legible en este archivo (juego Arcade, ¿disco desconectado?): Jugar lo lee al iniciar el juego.",
                           "Title ID não legível neste arquivo (jogo Arcade, disco desconectado?): Jogar o lê quando o jogo inicia."); break;
        }
        cy += Wrapped(g_fontGBody, 17.0f, x + 22.0f, cy, w - 44.0f, StatusColor(r->status), what) + 14.0f;
    }

    // Buttons, from the bottom of the card up.
    float by = y + h - 60.0f;
    const bool connected = consync::State() == consync::LINK_CONNECTED;
    if (busy) {
        if (PillButton("##aim_stop", x + 22.0f, by, w - 44.0f, 44.0f, L4("Arrêter", "Stop", "Detener", "Parar"), true)) XeniaPlayStop();
        by -= 54.0f;
        // Playing without a camera line: the search needs the game running, the session gives way.
        if (r && v.state == PLAYJOB_PLAYING && !v.hasCamera &&
            PillButton("##aim_find2", x + 22.0f, by, w - 44.0f, 40.0f, L4("Trouver la caméra", "Find the camera", "Encontrar la cámara", "Encontrar a câmera"), false)) {
            XeniaPlayStop();
            UiWinOpenCamFinder(v.runningTitle ? v.runningTitle : r->game.titleId, v.gameName.empty() ? r->game.name : v.gameName);
        }
    } else if (r && g.askPad) {
        // The first Play: the pad goes next to Xenia only after a yes (spec: "demande la première fois").
        if (PillButton("##aim_pad_no", x + 22.0f, by, w - 44.0f, 40.0f, L4("Annuler", "Cancel", "Cancelar", "Cancelar"), false)) g.askPad = false;
        by -= 54.0f;
        if (PillButton("##aim_pad_yes", x + 22.0f, by, w - 44.0f, 48.0f, L4("Installer et jouer", "Install and play", "Instalar y jugar", "Instalar e jogar"), true)) {
            g.askPad = false;
            StartPlay(g.exe, r->game.path, r->game.titleId);
            g.lastJob = PLAYJOB_STARTING;
        }
        std::string ask = L4("La manette X360Remap va être copiée à côté de Xenia (xinput1_4.dll) : elle donne la manette et empêche le personnage de continuer à marcher.",
                             "The X360Remap pad will be copied next to Xenia (xinput1_4.dll): it gives the controller and stops the character from walking on.",
                             "El mando X360Remap se copiará junto a Xenia (xinput1_4.dll): da el mando y evita que el personaje siga caminando.",
                             "O controle X360Remap será copiado ao lado do Xenia (xinput1_4.dll): ele dá o controle e evita que o personagem continue andando.");
        if (g.pad == PAD_FOREIGN)
            ask += L4(" Le xinput1_4.dll déjà là sera gardé en copie (.before_x360remap).", " The xinput1_4.dll already there will be kept as a copy (.before_x360remap).",
                      " El xinput1_4.dll que ya está se guardará como copia (.before_x360remap).", " O xinput1_4.dll que já está lá será guardado como cópia (.before_x360remap).");
        Wrapped(g_fontGBody, 16.0f, x + 22.0f, by - 130.0f, w - 44.0f, kAmber, ask);
        by -= 10.0f;
    } else if (r) {
        if (connected && (r->status == GS_FOUND) &&
            PillButton("##aim_send", x + 22.0f, by, w - 44.0f, 40.0f, L4("Envoyer à la console", "Send to the console", "Enviar a la consola", "Enviar ao console"), false)) consync::Push();
        if (connected && r->status == GS_FOUND) by -= 50.0f;
        // Title ID unknown: the search needs it, Play reads it from the running game (then "Find" while playing).
        if (r->game.titleId && PillButton("##aim_find", x + 22.0f, by, w - 44.0f, 40.0f, L4("Trouver la caméra", "Find the camera", "Encontrar la cámara", "Encontrar a câmera"), false))
            UiWinOpenCamFinder(r->game.titleId, r->game.name);
        if (r->game.titleId) by -= 56.0f;
        const bool canPlay = !g.exe.empty() && !CamFinderBusy();
        const bool playClicked = PillButton("##aim_play", x + 22.0f, by, w - 44.0f, 48.0f, L4("Jouer dans Xenia", "Play in Xenia", "Jugar en Xenia", "Jogar no Xenia"), true);
        if (playClicked && g.exe.empty()) ChooseXenia();
        else if (playClicked && canPlay) {
            if (PadNeedsConsent(g.pad)) g.askPad = true;
            else {
                StartPlay(g.exe, r->game.path, r->game.titleId);
                g.lastJob = PLAYJOB_STARTING;
            }
        }
        by -= 10.0f;
    }

    // Live state of the session (or how the last one ended), above the buttons.
    if (v.state != PLAYJOB_IDLE) {
        unsigned col = kTxt2;
        const std::string t = JobText(v, &col);
        float sy = cy;
        sy += Wrapped(g_fontGBodyM, 17.0f, x + 22.0f, sy, w - 44.0f, col, t);
        if (v.state == PLAYJOB_PLAYING && v.hasCamera && !v.resolved)
            sy += Wrapped(g_fontGSmall, 15.0f, x + 22.0f, sy + 4.0f, w - 44.0f, kTxt3,
                          L4("Caméra pas en mémoire : menu ou chargement.", "Camera not in memory: menu or loading.",
                             "Cámara no en memoria: menú o carga.", "Câmera fora da memória: menu ou carregamento.")) + 4.0f;
        if (v.state == PLAYJOB_PLAYING && !v.padLoaded)
            Wrapped(g_fontGSmall, 15.0f, x + 22.0f, sy + 4.0f, w - 44.0f, kAmber,
                    L4("Manette X360Remap non chargée (Xenia lancé à la main) : le personnage peut continuer de marcher. Ferme Xenia et relance d'ici.",
                       "X360Remap pad not loaded (Xenia started by hand): the character may keep walking. Close Xenia and start it from here.",
                       "Mando X360Remap no cargado (Xenia iniciado a mano): el personaje puede seguir caminando. Cierra Xenia e inícialo desde aquí.",
                       "Controle X360Remap não carregado (Xenia iniciado à mão): o personagem pode continuar andando. Feche o Xenia e inicie daqui."));
    }
}

}  // namespace

void AimPageShowPadConsent() { g.askPad = true; }

const std::vector<AimGameInfo>& AimPageGames() {
    TakeScan();
    if (!g.loaded || g.exe != plat::Settings().xeniaExe) Reload();
    const PlayJobView v = XeniaPlayView();
    if ((g.lastJob == PLAYJOB_STARTING || g.lastJob == PLAYJOB_WAITING || g.lastJob == PLAYJOB_PLAYING) &&
        (v.state == PLAYJOB_ENDED || v.state == PLAYJOB_FAILED)) Reload();
    g.lastJob = v.state;
    if (CameraFilesStamp() != g.camStamp) RefreshStatuses();
    g.info.resize(g.rows.size());
    for (size_t i = 0; i < g.rows.size(); i++) {
        g.info[i].path = g.rows[i].game.path;
        g.info[i].name = g.rows[i].game.name;
        g.info[i].titleId = g.rows[i].game.titleId;
        g.info[i].status = (int)g.rows[i].status;
    }
    return g.info;
}

void AimPageSelect(const std::string& path) {
    for (size_t i = 0; i < g.rows.size(); i++)
        if (_stricmp(g.rows[i].game.path.c_str(), path.c_str()) == 0) { if (g.sel != (int)i) g.askPad = false; g.sel = (int)i; return; }
}

AimPlayInfo AimPageInfo() {
    AimPlayInfo i;
    const PlayJobView v = XeniaPlayView();
    i.busy = XeniaPlayBusy();
    i.askPad = g.askPad;
    i.foreignPad = g.pad == PAD_FOREIGN;
    i.noXenia = g.exe.empty();
    i.playingNoCamera = v.state == PLAYJOB_PLAYING && !v.hasCamera;
    // "Session ended" says nothing the user does not see: only a running or failed session is told.
    if (v.state != PLAYJOB_IDLE && v.state != PLAYJOB_ENDED) { unsigned c = kTxt2; i.jobText = JobText(v, &c); i.jobColor = c; }
    return i;
}

void AimPagePlay() {
    const Row* r = g.sel >= 0 && g.sel < (int)g.rows.size() ? &g.rows[g.sel] : nullptr;
    if (!r || XeniaPlayBusy() || CamFinderBusy()) return;
    if (g.exe.empty()) { ChooseXenia(); return; }
    if (PadNeedsConsent(g.pad)) { g.askPad = true; return; }
    StartPlay(g.exe, r->game.path, r->game.titleId);
    g.lastJob = PLAYJOB_STARTING;
}

void AimPageAnswerPad(bool yes) {
    g.askPad = false;
    const Row* r = g.sel >= 0 && g.sel < (int)g.rows.size() ? &g.rows[g.sel] : nullptr;
    if (!yes || !r) return;
    StartPlay(g.exe, r->game.path, r->game.titleId);
    g.lastJob = PLAYJOB_STARTING;
}

void AimPageStop() { XeniaPlayStop(); }

// Playing without a camera line: the search needs the game running, the session gives way.
void AimPageFind(uint32_t titleId, const std::string& name) {
    if (XeniaPlayBusy()) {
        const PlayJobView v = XeniaPlayView();
        if (v.state != PLAYJOB_PLAYING) return;
        XeniaPlayStop();
        UiWinOpenCamFinder(v.runningTitle ? v.runningTitle : titleId, v.gameName.empty() ? name : v.gameName);
        return;
    }
    if (titleId) UiWinOpenCamFinder(titleId, name);
}

// Xenia, its pad and the keys in game, in one line under the Games page card (was the left card of Direct aim).
void AimPageDrawXeniaLine(float x, float y, float w) {
    Begin(ImGui::GetIO().DisplaySize.x);
    const char* name = g.exe.empty() ? L4("Xenia : pas encore choisi", "Xenia: not chosen yet", "Xenia: aún no elegido", "Xenia: ainda não escolhido")
                     : XeniaKindOf(g.exe) == XENIA_MOUSEHOOK ? "Xenia Mousehook" : "Xenia Canary";
    Txt(g_fontGBodyM, 16.0f, x, y, g.exe.empty() ? kAmber : kTxt2, name);
    const float lx = x + TxtW(g_fontGBodyM, 16.0f, name) + 14.0f;
    const char* link = g.exe.empty() ? L4("Choisir...", "Choose...", "Elegir...", "Escolher...") : L4("Changer...", "Change...", "Cambiar...", "Trocar...");
    if (ActionButton("##games_xenia", lx, y - 4.0f, link, BTN_TERTIARY, 0, !XeniaPlayBusy(), 24.0f)) ChooseXenia();
    Txt(g_fontGSmall, 14.0f, x, y + 26.0f, kTxt3,
        Fit(g_fontGSmall, 14.0f, L4("En jeu : F12 visée oui/non  ·  F8 surcouche  ·  F10 arrêter  ·  sensibilité sur la fiche du jeu",
                                    "In game: F12 aim on/off  ·  F8 overlay  ·  F10 stop  ·  sensitivity on the game page",
                                    "En el juego: F12 apuntado sí/no  ·  F8 superposición  ·  F10 detener  ·  sensibilidad en la ficha",
                                    "No jogo: F12 mira sim/não  ·  F8 sobreposição  ·  F10 parar  ·  sensibilidade na ficha do jogo"), w, false).c_str());
}

// "Game folders...": a folder picked here is scanned for .iso / .xex at every reload.
void AimPageAddFolder() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);   // once per thread; S_FALSE when already done
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg))) || !dlg) return;
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    const std::wstring title = XeniaWide(L4("Dossier de tes jeux Xbox 360 (ISO, extraits, GOD, XBLA)", "Folder of your Xbox 360 games (ISO, extracted, GOD, XBLA)",
                                            "Carpeta de tus juegos de Xbox 360 (ISO, extraídos, GOD, XBLA)", "Pasta dos seus jogos de Xbox 360 (ISO, extraídos, GOD, XBLA)"));
    dlg->SetTitle(title.c_str());
    std::string folder;
    if (SUCCEEDED(dlg->Show(GetActiveWindow()))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item)) && item) {
            PWSTR wpath = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &wpath)) && wpath) {
                const int n = WideCharToMultiByte(CP_UTF8, 0, wpath, -1, nullptr, 0, nullptr, nullptr);
                if (n > 1) { folder.resize(n - 1); WideCharToMultiByte(CP_UTF8, 0, wpath, -1, &folder[0], n, nullptr, nullptr); }
                CoTaskMemFree(wpath);
            }
            item->Release();
        }
    }
    dlg->Release();
    if (folder.empty()) return;
    if (!g.foldersLoaded) LoadFolders();
    for (size_t i = 0; i < g.folders.size(); i++)
        if (_stricmp(g.folders[i].c_str(), folder.c_str()) == 0) { StartScan(); return; }
    g.folders.push_back(folder);
    SaveFolders();
    StartScan();
}

std::vector<AimFolder> AimPageFolders() {
    if (!g.foldersLoaded) LoadFolders();
    std::vector<AimFolder> out(g.folders.size());
    for (size_t i = 0; i < g.folders.size(); i++) {
        out[i].path = g.folders[i];
        out[i].games = i < g.folderGames.size() ? g.folderGames[i] : 0;
    }
    return out;
}

void AimPageRemoveFolder(const std::string& path) {
    for (size_t i = 0; i < g.folders.size(); i++)
        if (_stricmp(g.folders[i].c_str(), path.c_str()) == 0) {
            g.folders.erase(g.folders.begin() + i);
            if (i < g.folderFound.size()) g.folderFound.erase(g.folderFound.begin() + i);
            break;
        }
    SaveFolders();
    Reload();
}

void AimPageRescan() { StartScan(); }

bool AimPageScanning(int* done, int* total) {
    *done = s_scan.done; *total = s_scan.total;
    return s_scan.running;
}

// Every frame, whatever the page (review 2026-11-24): a key changed on the Keyboard & mouse
// page while playing reaches the pad, which reloads it within a second.
void AimPageTick() {
    TakeScan();
    if (!XeniaPlayBusy()) return;
    const PlayJobView v = XeniaPlayView();
    const uint64_t stamp = plat::FileStamp(ModelConfigPath());
    if (v.xeniaDir.empty() || stamp == g.cfgStamp) return;
    g.cfgStamp = stamp;
    std::string err;
    if (!WritePadProfile(v.xeniaDir, PadProfileNow(), err)) plat::Toast("%s", err.c_str());
}

void DrawAimPageWin(float w, float h, int& tab) {
    (void)h;
    UiGlossyHeader(tab, w);
    Begin(w);
    if (!g.loaded || g.exe != plat::Settings().xeniaExe) Reload();
    const PlayJobView v = XeniaPlayView();
    // A session that just ended: Xenia rewrote recent.toml, the pad may be new.
    if ((g.lastJob == PLAYJOB_STARTING || g.lastJob == PLAYJOB_WAITING || g.lastJob == PLAYJOB_PLAYING) &&
        (v.state == PLAYJOB_ENDED || v.state == PLAYJOB_FAILED)) Reload();
    g.lastJob = v.state;
    if (CameraFilesStamp() != g.camStamp) RefreshStatuses();

    Txt(g_fontGTitle, 30.0f, 40.0f, 100.0f, kTxt, L4("Visée directe dans Xenia", "Direct aim in Xenia", "Apuntado directo en Xenia", "Mira direta no Xenia"));
    Txt(g_fontGBody, 17.0f, 40.0f, 140.0f, kTxt2,
        L4("La souris tourne la caméra du jeu, comme sur PC. Choisis Xenia et un jeu, puis Jouer.",
           "The mouse turns the game's camera, like on PC. Choose Xenia and a game, then Play.",
           "El ratón gira la cámara del juego, como en PC. Elige Xenia y un juego, luego Jugar.",
           "O mouse gira a câmera do jogo, como no PC. Escolha o Xenia e um jogo, depois Jogar."));
    const bool busy = XeniaPlayBusy();
    DrawXeniaCard(40.0f, 180.0f, 330.0f, 510.0f, busy);
    DrawGamesCard(390.0f, 180.0f, 470.0f, 510.0f, busy, v);
    DrawGameCard(880.0f, 180.0f, 360.0f, 510.0f, v);
}
