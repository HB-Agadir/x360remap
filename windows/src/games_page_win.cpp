#include "games_page_win.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>

#include "imgui.h"

#include "../../X360Remap/camera_learn.h"

#include "../../application/theme.h"
#include "aim_page_win.h"
#include "game_tools_win.h"
#include "shared_lines_job_win.h"
#include "platform_win.h"
#include "ui_kit_win.h"
#include "win_i18n.h"

using namespace kit;

// Values from _design_refs/games_page_mockup/index.html (CSS px on the 1280x720 canvas).
namespace {

const unsigned cGold = 0xF5D35A, cGreen = 0x8CD41A, cBlue = 0x6FC3FF;
const unsigned cTxt = 0xF2F5F8, cTxt2 = 0xC8D3E0, cTxt3 = 0x8FA2B8, cLine = 0x6CA2DE;
const int      aLine = 89;   // the mockup's line colour is 35 % opaque

const float kTileW = 232.0f, kTileH = 320.0f;      // .tile (bigger 2026-12-11: no slider row any more)
const float kCx = 640.0f, kCy = 318.0f;            // centre game (raised from the mockup: the actions sit under it)
const float kPerspY = 330.0f, kPersp = 1400.0f;    // perspective origin
const float kFocusScale = 1.10f;

// Inter is the Studio's default font (g_fontBody); the mockup uses it for the small text.
ImFont* Inter() { return g_fontBody; }

std::vector<std::string> WrapLines(ImFont* f, float size, const std::string& t, float maxW, size_t maxLines) {
    std::vector<std::string> out;
    std::string line, word;
    for (size_t i = 0; i <= t.size(); i++) {
        if (i == t.size() || t[i] == ' ') {
            const std::string tryLine = line.empty() ? word : line + " " + word;
            if (!line.empty() && TxtW(f, size, tryLine.c_str()) > maxW) { out.push_back(line); line = word; }
            else line = tryLine;
            word.clear();
        } else word += t[i];
    }
    if (!line.empty()) out.push_back(line);
    if (out.empty()) out.push_back(std::string());
    if (out.size() > maxLines) { out.resize(maxLines); out.back() += "..."; }
    return out;
}

float Lerp(float a, float b, float t) { return a + (b - a) * t; }
float Circ(float d, int n) {   // d in [-n/2, n/2)
    d = std::fmod(d, (float)n);
    if (d < -n * 0.5f) d += n;
    if (d >= n * 0.5f) d -= n;
    return d;
}

// One tile placed like the mockup's CSS: translateX(x) scale(s) rotateY(deg), perspective 1400.
struct Placed {
    int    i;
    float  cx, cy, s, rot, alpha, bright, depth;
    ImVec2 q[4];   // screen corners (design units): TL, TR, BR, BL
    ImVec2 Corner(float lx, float ly) const {
        const float r = rot * 3.14159265f / 180.0f;
        const float X = cx - kCx + s * lx * std::cos(r), Z = -lx * std::sin(r), Y = cy - kPerspY + s * ly;
        const float k = kPersp / (kPersp - Z);
        return ImVec2(kCx + X * k, kPerspY + Y * k);
    }
};

void Quad(ImTextureID tex, const ImVec2* q, const ImVec2* uv, const ImU32* col) {
    if (tex) g_dl->PushTextureID(tex);
    g_dl->PrimReserve(6, 4);
    const ImDrawIdx b = (ImDrawIdx)g_dl->_VtxCurrentIdx;
    g_dl->PrimWriteIdx(b); g_dl->PrimWriteIdx((ImDrawIdx)(b + 1)); g_dl->PrimWriteIdx((ImDrawIdx)(b + 2));
    g_dl->PrimWriteIdx(b); g_dl->PrimWriteIdx((ImDrawIdx)(b + 2)); g_dl->PrimWriteIdx((ImDrawIdx)(b + 3));
    for (int k = 0; k < 4; k++) g_dl->PrimWriteVtx(P(q[k].x, q[k].y), uv[k], col[k]);
    if (tex) g_dl->PopTextureID();
}

ImU32 Shade(float bright, float alpha) {
    const int c = (int)(255 * std::max(0.0f, std::min(1.0f, bright)));
    return IM_COL32(c, c, c, (int)(255 * std::max(0.0f, std::min(1.0f, alpha))));
}

std::string FileName(const std::string& path) {
    const size_t s = path.find_last_of("\\/");
    return s == std::string::npos ? path : path.substr(s + 1);
}

void DrawTile(const GamesTile& t, const Placed& p, float focusA, float reflectA) {
    const ImVec2* q = p.q;
    const ImVec2 white = ImGui::GetFontTexUvWhitePixel();
    if (focusA > 0.01f) {   // .tile.focus: green ring and glow
        const float x0 = q[0].x, x1 = q[1].x, y0 = q[0].y, y1 = q[3].y;
        for (int k = 5; k >= 1; k--)
            g_dl->AddRectFilled(P(x0 - k * 5.0f, y0 - k * 5.0f), P(x1 + k * 5.0f, y1 + k * 5.0f), Col(cGreen, (int)(focusA * p.alpha * 16)), (6.0f + k * 5.0f) * g_k);
    }
    // reflection: the bottom 28 % of the tile, flipped, 18 % opaque at the top, fading out
    {
        const float gap = 6.0f, rh = kTileH * 0.28f;
        const ImVec2 r[4] = { p.Corner(-kTileW / 2, kTileH / 2 + gap), p.Corner(kTileW / 2, kTileH / 2 + gap),
                              p.Corner(kTileW / 2, kTileH / 2 + gap + rh), p.Corner(-kTileW / 2, kTileH / 2 + gap + rh) };
        const ImU32 top = Shade(p.bright, p.alpha * 0.18f * reflectA), bot = Shade(p.bright, 0.0f);
        const ImU32 cols[4] = { top, top, bot, bot };
        if (t.tex) { const ImVec2 uv[4] = { ImVec2(0, 1), ImVec2(1, 1), ImVec2(1, 0.72f), ImVec2(0, 0.72f) }; Quad((ImTextureID)t.tex, r, uv, cols); }
        else {
            const ImU32 c2[4] = { Col(0x1B2B42, (int)(p.alpha * 60 * reflectA)), Col(0x1B2B42, (int)(p.alpha * 60 * reflectA)), Col(0x1B2B42, 0), Col(0x1B2B42, 0) };
            const ImVec2 uv[4] = { white, white, white, white }; Quad(0, r, uv, c2);
        }
    }
    const ImU32 c = Shade(p.bright, p.alpha);
    const ImU32 cols[4] = { c, c, c, c };
    if (t.tex) {
        // An opaque base first: the side tiles overlap in perspective, and a see-through
        // cover let the one behind show through as a pale band (HB 2026-12-12).
        const ImVec2 uvw[4] = { white, white, white, white };
        const ImU32 b = Col(0x0A1220, (int)(255 * std::min(1.0f, p.alpha * 3.0f))), bs[4] = { b, b, b, b };
        Quad(0, q, uvw, bs);
        const ImVec2 uv[4] = { ImVec2(0, 0), ImVec2(1, 0), ImVec2(1, 1), ImVec2(0, 1) };
        Quad((ImTextureID)t.tex, q, uv, cols);
    } else {
        // .card: the game's name and its file, bottom left, on a dark gradient
        const ImVec2 uv[4] = { white, white, white, white };
        const int a = (int)(p.alpha * 255);
        const ImU32 g1 = Col(0x1B2B42, a), g2 = Col(0x0C1522, a);
        const ImU32 gc[4] = { g1, g1, g2, g2 };
        Quad(0, q, uv, gc);
        const float h = q[3].y - q[0].y, w = q[1].x - q[0].x, k = h / kTileH;
        const int ta = (int)(a * std::min(1.0f, p.bright + 0.1f));
        const std::vector<std::string> lines = WrapLines(g_fontGBodyM, 30.0f * k, t.name, w - 36.0f * k, 3);
        const std::string file = FileName(t.pcPath);
        const float y = q[3].y - 18.0f * k - 20.0f * k - lines.size() * 30.0f * k;
        for (size_t i = 0; i < lines.size(); i++) Txt(g_fontGBodyM, 30.0f * k, q[0].x + 18.0f * k, y + i * 30.0f * k, cTxt, lines[i].c_str(), 0, ta);
        if (!file.empty()) Txt(Inter(), 12.0f * k, q[0].x + 18.0f * k, q[3].y - 33.0f * k, cTxt3, file.c_str(), 0, ta);
    }
    if (t.pcPath.empty()) {   // console only: darker, and a ribbon saying it does not start here
        const ImVec2 uvw[4] = { white, white, white, white };
        const ImU32 dk = Col(0x05080E, (int)(p.alpha * 120)), dks[4] = { dk, dk, dk, dk };
        Quad(0, q, uvw, dks);
        const float y0 = kTileH / 2 - 50.0f, y1 = kTileH / 2 - 16.0f;
        const ImVec2 r[4] = { p.Corner(-kTileW / 2, y0), p.Corner(kTileW / 2, y0), p.Corner(kTileW / 2, y1), p.Corner(-kTileW / 2, y1) };
        const ImU32 rb = Col(0x0B1A2E, (int)(p.alpha * 225)), rbs[4] = { rb, rb, rb, rb };
        Quad(0, r, uvw, rbs);
        g_dl->AddLine(P(r[0].x, r[0].y), P(r[1].x, r[1].y), Col(cGold, (int)(p.alpha * 200)), 1.5f * g_k);
        const float k = (q[3].y - q[0].y) / kTileH;
        const char* rl = L4("CONSOLE SEULEMENT", "CONSOLE ONLY", "SOLO CONSOLA", "SÓ NO CONSOLE");
        Txt(g_fontGBodyM, 17.0f * k, (r[0].x + r[1].x + r[2].x + r[3].x) * 0.25f, (r[0].y + r[3].y) * 0.5f - 9.0f * k, cGold, rl, 1,
            (int)(255 * p.alpha * std::min(1.0f, p.bright + 0.15f)));
    }
    const ImU32 border = focusA > 0.5f ? Col(cGreen, (int)(p.alpha * 255)) : Col(0xFFFFFF, (int)(p.alpha * 30));
    g_dl->AddQuad(P(q[0].x, q[0].y), P(q[1].x, q[1].y), P(q[2].x, q[2].y), P(q[3].x, q[3].y), border, focusA > 0.5f ? 2.0f * g_k : 1.0f);
}

// .hint kbd
float Kbd(float x, float y, const char* k) {
    ImFont* f = (unsigned char)k[0] == 0xE2 ? g_fontGBody : Inter();   // the arrows exist in Barlow, not in Inter
    const float sz = f == Inter() ? 12.0f : 16.0f;
    const float w = TxtW(f, sz, k) + 12.0f;
    g_dl->AddRect(P(x, y - 1.0f), P(x + w, y + 17.0f), Col(cLine, aLine), 3.0f * g_k, ImDrawCornerFlags_All, 1.0f);
    Txt(f, sz, x + 6.0f, f == Inter() ? y : y - 3.0f, cTxt2, k);
    return w;
}

// What the PC copy of a game is, read from its path (ListGameFiles' kinds).
const char* FormatText(const std::string& path) {
    const size_t slash = path.find_last_of("\\/");
    const std::string file = slash == std::string::npos ? path : path.substr(slash + 1);
    const size_t dot = file.find_last_of('.');
    if (dot == std::string::npos) {   // a package header: its type folder says which
        const std::string dir = slash == std::string::npos ? "" : path.substr(0, slash);
        const bool xbla = dir.size() >= 8 && _stricmp(dir.c_str() + dir.size() - 8, "000D0000") == 0;
        return xbla ? "XBLA" : "Games on Demand";
    }
    if (_stricmp(file.c_str() + dot, ".iso") == 0) return "ISO";
    if (_stricmp(file.c_str(), "default.xex") == 0) return L4("dossier extrait", "extracted folder", "carpeta extraída", "pasta extraída");
    return "XEX";
}

const char* SourceText(const GamesTile& t) {
    static char buf[128];
    if (!t.pcPath.empty()) {
        _snprintf(buf, sizeof(buf) - 1, "%s  (%s)", t.onConsole ? L4("Console et PC", "Console and PC", "Consola y PC", "Console e PC")
                                                                : L4("Sur ce PC", "On this PC", "En este PC", "Neste PC"), FormatText(t.pcPath));
        buf[sizeof(buf) - 1] = 0;
        return buf;
    }
    if (t.onConsole) return L4("Sur la console seulement : il ne se lance pas sur ce PC", "On the console only: it does not start on this PC",
                               "Solo en la consola: no se inicia en este PC", "Só no console: não inicia neste PC");
    return "";
}

// cls: 0 plain, 1 ok (green), 2 wait (gold)
const char* CamText(int status, int* cls) {
    switch (status) {
    case 3: *cls = 1; return L4("Configurée (intégrée)", "Set up (built in)", "Configurado (integrado)", "Configurada (integrada)");
    case 2: *cls = 1; return L4("Configurée : caméra trouvée", "Set up: camera found", "Configurado: cámara encontrada", "Configurada: câmera encontrada");
    case 1: *cls = 2; return L4("Pas encore configurée (Camera Finder)", "Not set up yet (Camera Finder)", "Aún no configurado (Camera Finder)", "Ainda não configurada (Camera Finder)");
    default: *cls = 0; return L4("Title ID inconnu", "Title ID unknown", "Title ID desconocido", "Title ID desconhecido");
    }
}

// .btn / .btn.play: a label and a small line under it. Returns clicked.
bool BigButton(const char* id, float x, float y, float w, float h, const char* label, const char* sub, bool play, bool enabled) {
    bool hot = false;
    const bool clicked = Button(id, x, y, w, h, &hot);
    const float lift = (hot && enabled) ? 1.12f : 1.0f, op = enabled ? 1.0f : 0.55f;
    auto shade = [&](unsigned rgb) {
        const int r = std::min(255, (int)(((rgb >> 16) & 255) * lift)), g = std::min(255, (int)(((rgb >> 8) & 255) * lift)), b = std::min(255, (int)((rgb & 255) * lift));
        return IM_COL32(r, g, b, (int)(255 * op));
    };
    const ImU32 top = shade(play ? 0x9BE02A : 0x1A2E4A), bot = shade(play ? 0x6CB415 : 0x12223A);
    g_dl->AddRectFilledMultiColor(P(x, y), P(x + w, y + h), top, top, bot, bot);
    if (!play) g_dl->AddRect(P(x, y), P(x + w, y + h), Col(cLine, (int)(aLine * op)), 6.0f * g_k, ImDrawCornerFlags_All, 1.0f);
    const unsigned tc = play ? 0x0B1A04 : cTxt, sc = play ? 0x1E3A08 : cTxt3;
    const int ta = (int)(255 * op);
    const float ls = play ? 28.0f : 24.0f;
    ImFont* lf = play ? g_fontGBodyM : g_fontGBody;
    if (sub && sub[0]) {
        Txt(lf, ls, x + w * 0.5f, y + h * 0.5f - ls * 0.5f - 8.0f, tc, label, 1, ta);
        Txt(Inter(), 12.0f, x + w * 0.5f, y + h * 0.5f + ls * 0.5f - 6.0f, sc, WrapLines(Inter(), 12.0f, sub, w - 16.0f, 1)[0].c_str(), 1, ta);
    } else {
        Txt(lf, ls, x + w * 0.5f, y + h * 0.5f - ls * 0.6f, tc, label, 1, ta);
    }
    return clicked && enabled;
}

// Former text links, drawn as tertiary buttons (HB 2026-12-09). x, y: where the label used to start.
bool Link(const char* id, float x, float y, ImFont* f, float size, const char* label, unsigned rgb, bool underline, int align = 0) {
    (void)f; (void)rgb; (void)underline;
    return ActionButton(id, align == 2 ? x + 13.0f : x - 13.0f, y - 7.0f, label, BTN_TERTIARY, align, true, size + 14.0f);
}

// Small round chevron at the edge of the carousel: one game left or right.
bool EdgeArrow(const char* id, float cx, float cy, bool left) {
    bool hot = false;
    const bool clicked = Button(id, cx - 26.0f, cy - 40.0f, 52.0f, 80.0f, &hot);
    g_dl->AddCircleFilled(P(cx, cy), 22.0f * g_k, Col(0x0A121E, hot ? 230 : 150), 32);
    g_dl->AddCircle(P(cx, cy), 22.0f * g_k, Col(hot ? cGold : cLine, hot ? 255 : aLine), 32, 1.0f);
    const float d = left ? 4.0f : -4.0f;
    const ImU32 c = Col(hot ? cGold : cTxt2);
    g_dl->AddLine(P(cx + d, cy - 8.0f), P(cx - d, cy), c, 2.5f * g_k);
    g_dl->AddLine(P(cx - d, cy), P(cx + d, cy + 8.0f), c, 2.5f * g_k);
    return clicked;
}

// A long path cut in the middle: the drive and the last folders stay readable.
std::string Ellipsize(ImFont* f, float size, const std::string& s, float maxW) {
    if (TxtW(f, size, s.c_str()) <= maxW) return s;
    const size_t keep = std::min<size_t>(3, s.size());
    for (size_t cut = keep + 1; cut < s.size(); cut++) {
        const std::string t = s.substr(0, keep) + "..." + s.substr(cut);
        if (TxtW(f, size, t.c_str()) <= maxW) return t;
    }
    return s.substr(0, keep) + "...";
}

// "Game folders": where the PC games are looked for. Replaces the carousel until closed.
// A discreet cross at the top right of a panel (Windows' close). Returns clicked.
bool CloseCross(const char* id, float x, float y) {
    bool hot = false;
    const bool clicked = Button(id, x - 14.0f, y - 14.0f, 28.0f, 28.0f, &hot);
    if (hot) g_dl->AddRectFilled(P(x - 14.0f, y - 14.0f), P(x + 14.0f, y + 14.0f), Col(0xC42B1C, 200), 4.0f * g_k);
    const ImU32 c = Col(hot ? 0xFFFFFF : cTxt2);
    g_dl->AddLine(P(x - 6.0f, y - 6.0f), P(x + 6.0f, y + 6.0f), c, 1.5f * g_k);
    g_dl->AddLine(P(x + 6.0f, y - 6.0f), P(x - 6.0f, y + 6.0f), c, 1.5f * g_k);
    return clicked;
}

// "Import from XboxUnity...": the covers the site holds for the game, a click keeps one (NetISO's CoverPicker).
int DrawCoverPicker(GamesPageState& st, const std::string& name) {
    const float x = 170.0f, y = 140.0f, w = 940.0f, h = 520.0f;
    g_dl->AddRectFilled(P(x, y), P(x + w, y + h), Col(0x0A121E, 240), 8.0f * g_k);
    g_dl->AddRect(P(x, y), P(x + w, y + h), Col(cLine, aLine), 8.0f * g_k, ImDrawCornerFlags_All, 1.0f);
    Txt(g_fontGBodyM, 30.0f, x + 32.0f, y + 22.0f, cTxt, Ellipsize(g_fontGBodyM, 30.0f, std::string("XboxUnity : ") + name, w - 110.0f).c_str());
    if (CloseCross("##cover_close", x + w - 26.0f, y + 26.0f)) { st.coverPicker = false; return GR_NONE; }
    const char* note = !st.choices.empty() ? L4("Clique la jaquette à garder.", "Click the cover to keep.", "Haz clic en la carátula que quieras.", "Clique na capa que quer manter.")
                     : st.choicesDone ? L4("XboxUnity n'a pas de jaquette pour ce jeu, ou le site ne répond pas.", "XboxUnity has no cover for this game, or the site does not answer.",
                                           "XboxUnity no tiene carátula para este juego, o el sitio no responde.", "O XboxUnity não tem capa para este jogo, ou o site não responde.")
                     : L4("Chargement des jaquettes de XboxUnity...", "Loading XboxUnity's covers...", "Cargando las carátulas de XboxUnity...", "Carregando as capas do XboxUnity...");
    Txt(Inter(), 15.0f, x + 32.0f, y + 70.0f, cTxt2, note);
    const float cw = 128.0f, ch = 175.0f, gap = 20.0f, gx = x + (w - (6 * cw + 5 * gap)) * 0.5f;
    int req = GR_NONE;
    for (size_t i = 0; i < st.choices.size() && i < 12; i++) {
        const float cx = gx + (i % 6) * (cw + gap), cy = y + 108.0f + (i / 6) * (ch + gap);
        char id[32]; _snprintf(id, sizeof(id) - 1, "##cover_pick%d", (int)i); id[sizeof(id) - 1] = 0;
        bool hot = false;
        if (Button(id, cx, cy, cw, ch, &hot)) { st.coverPick = (int)i; req = GR_COVER_PICK; }
        if (st.choices[i].tex) g_dl->AddImage((ImTextureID)st.choices[i].tex, P(cx, cy), P(cx + cw, cy + ch));
        g_dl->AddRect(P(cx, cy), P(cx + cw, cy + ch), hot ? Col(cGreen) : Col(0xFFFFFF, 30), 2.0f * g_k, ImDrawCornerFlags_All, hot ? 2.0f * g_k : 1.0f);
        if (i == 0) Txt(Inter(), 12.0f, cx + cw * 0.5f, cy + ch + 3.0f, cTxt3, L4("officielle", "official", "oficial", "oficial"), 1);
    }
    return req;
}

// Shared camera lines on the game's page (spec 2026-12-16): per platform, the best shared line
// and where it stands, with Essayer / Ça marche when the player can help confirm it.
float DrawSharedLines(const GamesTile& f, float x, float y, float w, int ta) {
    if (!f.tid) return y;
    GameCameraInfo local;
    GameCameras(f.tid, local);
    bool any = false;
    for (int w2 = 0; w2 < 2; w2++) {
        const SharedPlatform p = w2 ? SHARED_CONSOLE : SHARED_XENIA;
        const std::vector<SharedEntry> e = SharedLinesFor(f.tid, p, nullptr);
        if (e.empty()) continue;
        any = true;
        const SharedEntry& top = e[0];
        const std::vector<std::string>& mine = p == SHARED_XENIA ? local.xenia : local.learned;
        bool own = false, otherSameBuild = false;
        LearnedCamera tc;
        const bool parsed = CamParseLine(top.key.c_str(), &tc);
        for (size_t i = 0; i < mine.size(); i++) {
            std::string k, n; uint32_t t;
            LearnedCamera c;
            if (SharedLineKey(mine[i], k, n, t) && k == top.key) own = true;
            else if (parsed && CamParseLine(mine[i].c_str(), &c) && CamSameBuild(c, tc)) otherSameBuild = true;
        }
        const bool confirmed = top.players >= kConfirmPlayers;
        const bool tried = SharedTried(p, top.key);
        const SharedRow row = SharedRowFor(own, tried, SharedWorked(p, top.key), top.players, otherSameBuild);
        char txt[160];
        int action = row == ROW_OTHER_EXISTS || row == ROW_TEST_TRY ? 1 : row == ROW_TEST_WORKS ? 2 : 0;   // 1 Essayer, 2 Ça marche
        if (row == ROW_MINE)
            _snprintf(txt, sizeof(txt) - 1, L4("Ta ligne, partagée (%d sur %d)", "Your line, shared (%d of %d)", "Tu línea, compartida (%d de %d)", "Sua linha, compartilhada (%d de %d)"), top.players, kConfirmPlayers);
        else if (row == ROW_OTHER_EXISTS)
            _snprintf(txt, sizeof(txt) - 1, L4("Une autre ligne existe (%d joueurs)", "Another line exists (%d players)", "Existe otra línea (%d jugadores)", "Existe outra linha (%d jogadores)"), top.players);
        else if (confirmed)
            _snprintf(txt, sizeof(txt) - 1, L4("Confirmée par %d joueurs", "Confirmed by %d players", "Confirmado por %d jugadores", "Confirmada por %d jogadores"), top.players);
        else
            _snprintf(txt, sizeof(txt) - 1, L4("Partagée, à tester (%d sur %d)", "Shared, to test (%d of %d)", "Compartida, por probar (%d de %d)", "Compartilhada, a testar (%d de %d)"), top.players, kConfirmPlayers);
        txt[sizeof(txt) - 1] = 0;
        if (action == 2 && plat::Settings().shareLines != 1) action = 0;   // "It works" is a send: not without the player's yes
        Txt(Inter(), 13.0f, x, y + 2.0f, cTxt3, p == SHARED_XENIA ? "Xenia" : "Console", 0, ta);
        Txt(Inter(), 15.0f, x + 96.0f, y, confirmed ? cGreen : cGold, Ellipsize(Inter(), 15.0f, txt, w - 96.0f).c_str(), 0, ta);
        y += 26.0f;
        char id[48];
        _snprintf(id, sizeof(id) - 1, "##shared_%d_%d", w2, action);
        id[sizeof(id) - 1] = 0;
        if (action == 1 && ActionButton(id, x + 96.0f, y, L4("Essayer", "Try it", "Probar", "Testar"), BTN_SECONDARY)) {
            std::string err;
            if (!SharedLinesTry(p, f.tid, top, err)) plat::Toast("%s", err.empty() ? "?" : err.c_str());
        }
        if (action == 2 && ActionButton(id, x + 96.0f, y, L4("Ça marche", "It works", "Funciona", "Funciona"), BTN_PRIMARY))
            SharedLinesWorks(p, top.key);
        const std::string kept = own && tried ? SharedKeptLine(p, top.key) : std::string();
        if (!kept.empty()) {   // Essayer replaced the player's own line: the way back
            _snprintf(id, sizeof(id) - 1, "##shared_back_%d", w2);
            id[sizeof(id) - 1] = 0;
            if (ActionButton(id, x + 96.0f + (action ? 150.0f : 0.0f), y, L4("Revenir à ma ligne", "Back to my line", "Volver a mi línea", "Voltar à minha linha"))) {
                std::string err;
                if (!SharedLinesBack(p, f.tid, kept, err)) plat::Toast("%s", err.empty() ? "?" : err.c_str());
            }
            if (!action) action = 3;
        }
        if (action) y += 40.0f;
    }
    if (!any) {
        Txt(Inter(), 13.0f, x, y + 2.0f, cTxt3, L4("Partage", "Shared", "Compartido", "Compartilhado"), 0, ta);
        Txt(Inter(), 15.0f, x + 96.0f, y, cTxt3, L4("Aucune ligne partagée", "No shared line", "Ninguna línea compartida", "Nenhuma linha compartilhada"), 0, ta);
        y += 26.0f;
    }
    return y;
}

// The game's page (2026-12-11, Aurora style): on dark glass with nothing behind, the cover turns toward
// its information and the Play button; model_win draws the profile panel on the right (816..1236).
int DrawGameDetail(const GamesTile& f, GamesPageState& st) {
    ImGuiIO& io = ImGui::GetIO();
    st.detailT = std::min(1.0f, st.detailT + io.DeltaTime / 0.35f);
    const float t = 1.0f - (1.0f - st.detailT) * (1.0f - st.detailT) * (1.0f - st.detailT);   // ease out
    // glass: the page darkened, a faint blue light from the top left
    const ImU32 g0 = Col(0x0B1626, (int)(252 * t)), g1 = Col(0x04070D, (int)(255 * t));
    g_dl->AddRectFilledMultiColor(P(0.0f, 86.0f), P(1280.0f, 720.0f), g0, g1, g1, g0);
    g_dl->AddLine(P(0.0f, 86.0f), P(1280.0f, 86.0f), Col(0xFFFFFF, (int)(28 * t)), 1.0f);
    int req = GR_NONE;
    if (CloseCross("##detail_close", 1250.0f, 112.0f)) { st.settings = false; return req; }

    // the cover, from its place in the row to the left, turned toward the information
    Placed p;
    p.i = st.focus;
    p.cx = Lerp(kCx, 240.0f, t); p.cy = Lerp(kCy, 340.0f, t);
    p.s = Lerp(kFocusScale, 1.28f, t);
    p.rot = Lerp(0.0f, 24.0f, t);
    p.alpha = 1.0f; p.bright = 1.0f; p.depth = 0.0f;
    p.q[0] = p.Corner(-kTileW / 2, -kTileH / 2); p.q[1] = p.Corner(kTileW / 2, -kTileH / 2);
    p.q[2] = p.Corner(kTileW / 2, kTileH / 2);   p.q[3] = p.Corner(-kTileW / 2, kTileH / 2);
    DrawTile(f, p, 0.0f, 1.0f);
    const float mx = io.MousePos.x / g_k, my = io.MousePos.y / g_k;
    const bool onCover = mx >= p.q[0].x && mx <= p.q[1].x && my >= p.q[0].y && my <= p.q[3].y;

    // the information, sliding in
    const float ix = Lerp(560.0f, 470.0f, t), iw = 320.0f;
    const int ta = (int)(255 * t);
    float y = 140.0f;
    const std::vector<std::string> name = WrapLines(g_fontGBodyM, 36.0f, f.name, iw, 3);
    for (size_t i = 0; i < name.size(); i++, y += 40.0f) Txt(g_fontGBodyM, 36.0f, ix, y, cTxt, name[i].c_str(), 0, ta);
    y += 14.0f;
    int camCls = 0;
    const char* cam = CamText(f.camStatus, &camCls);
    char tid[16] = "";
    if (f.tid) { _snprintf(tid, sizeof(tid) - 1, "%08X", (unsigned)f.tid); tid[sizeof(tid) - 1] = 0; }
    const std::string file = FileName(f.pcPath);
    struct Row { const char* k; const char* v; unsigned c; } rows[5] = {
        { L4("Où", "Where", "Dónde", "Onde"), SourceText(f), cTxt },
        { "Title ID", f.tid ? tid : L4("inconnu", "unknown", "desconocido", "desconhecido"), f.tid ? cTxt : cTxt3 },
        { L4("Fichier", "File", "Archivo", "Arquivo"), file.empty() ? L4("pas sur ce PC", "not on this PC", "no está en este PC", "não está neste PC") : file.c_str(), file.empty() ? cTxt3 : cTxt2 },
        { L4("Profil", "Profile", "Perfil", "Perfil"), f.hasProfile ? L4("perso", "own", "propio", "próprio") : L4("par défaut", "default", "por defecto", "padrão"), f.hasProfile ? cGreen : cTxt2 },
        { L4("Visée directe", "Direct aim", "Apuntado directo", "Mira direta"), cam, camCls == 1 ? cGreen : camCls == 2 ? cGold : cTxt2 },
    };
    for (int r = 0; r < 5; r++, y += 30.0f) {
        if (r == 4 && f.pcPath.empty() && camCls != 1) continue;   // a console-only game has no PC camera state
        Txt(Inter(), 13.0f, ix, y + 2.0f, cTxt3, rows[r].k, 0, ta);
        Txt(Inter(), 15.0f, ix + 96.0f, y, rows[r].c, Ellipsize(Inter(), 15.0f, rows[r].v, iw - 96.0f).c_str(), 0, ta);
    }
    if (st.detailT < 0.05f) SharedLinesWant(f.tid);   // fresh answers for this game when its page opens
    y = DrawSharedLines(f, ix, y + 6.0f, iw, ta);

    // Play: the same actions as under the row
    const bool onPc = !f.pcPath.empty();
    if (onPc) AimPageSelect(f.pcPath);
    const AimPlayInfo ai = AimPageInfo();
    const float by = 540.0f, bh = 64.0f;
    if (ai.askPad && onPc) {
        const std::vector<std::string> l = WrapLines(Inter(), 14.0f, L4("La manette X360Remap va être copiée à côté de Xenia (xinput1_4.dll).",
                                                                        "The X360Remap pad will be copied next to Xenia (xinput1_4.dll).",
                                                                        "El mando X360Remap se copiará junto a Xenia (xinput1_4.dll).",
                                                                        "O controle X360Remap será copiado ao lado do Xenia (xinput1_4.dll)."), iw, 2);
        for (size_t i = 0; i < l.size(); i++) Txt(Inter(), 14.0f, ix, by - 46.0f + i * 19.0f, cGold, l[i].c_str());
        if (BigButton("##detail_pad_yes", ix, by, 200.0f, bh, L4("Installer et jouer", "Install and play", "Instalar y jugar", "Instalar e jogar"), nullptr, true, true)) AimPageAnswerPad(true);
        if (BigButton("##detail_pad_no", ix + 210.0f, by, iw - 210.0f, bh, L4("Annuler", "Cancel", "Cancelar", "Cancelar"), nullptr, false, true)) AimPageAnswerPad(false);
    } else if (ai.busy && onPc) {
        if (BigButton("##detail_stop", ix, by, iw, bh, L4("Arrêter", "Stop", "Detener", "Parar"),
                      L4("Ferme Xenia, rend la souris", "Closes Xenia, gives the mouse back", "Cierra Xenia, devuelve el ratón", "Fecha o Xenia, devolve o mouse"), false, true))
            AimPageStop();
    } else if (onPc) {
        const char* sub = ai.noXenia ? L4("Choisis d'abord Xenia", "Choose Xenia first", "Elige Xenia primero", "Escolha o Xenia primeiro")
                                     : L4("Entrée, ou double-clic sur la jaquette", "Enter, or double click the cover", "Intro, o doble clic en la carátula", "Enter, ou clique duplo na capa");
        const bool play = BigButton("##detail_play", ix, by, iw, bh, L4("Jouer dans Xenia", "Play in Xenia", "Jugar en Xenia", "Jogar no Xenia"), sub, true, true)
                       || (onCover && io.MouseDoubleClicked[0])
                       || (!io.WantTextInput && ImGui::IsKeyPressed(ImGui::GetKeyIndex(ImGuiKey_Enter)));
        if (play) AimPagePlay();
    } else {
        if (BigButton("##detail_addfolder", ix, by, iw, bh, L4("Jouer sur PC...", "Play on PC...", "Jugar en PC...", "Jogar no PC..."),
                      L4("Ajoute le dossier de ce jeu", "Add this game's folder", "Añade la carpeta de este juego", "Adicione a pasta deste jogo"), false, true))
            AimPageAddFolder();
    }
    if (f.libIndex < 0) {   // no profile to show on the right
        const std::vector<std::string> l = WrapLines(Inter(), 15.0f, L4("Le profil de ce jeu sera là après son premier lancement (Title ID pas encore lu).",
                                                                        "This game's profile will be here after its first start (Title ID not read yet).",
                                                                        "El perfil de este juego estará aquí tras su primer inicio (Title ID aún no leído).",
                                                                        "O perfil deste jogo estará aqui após o primeiro início (Title ID ainda não lido)."), 400.0f, 3);
        for (size_t i = 0; i < l.size(); i++) Txt(Inter(), 15.0f, 826.0f, 300.0f + i * 22.0f, cTxt3, l[i].c_str(), 0, ta);
    }
    return req;
}

// "Game folders" (redone 2026-12-11): the same glass panel as the cover picker, nothing behind it,
// one card per folder with its game count, a discreet cross to close (Esc too).
void DrawFolders(GamesPageState& st) {
    const float x = 210.0f, y = 130.0f, w = 860.0f, h = 540.0f;
    g_dl->AddRectFilled(P(x, y), P(x + w, y + h), Col(0x0A121E, 240), 8.0f * g_k);
    g_dl->AddRect(P(x, y), P(x + w, y + h), Col(cLine, aLine), 8.0f * g_k, ImDrawCornerFlags_All, 1.0f);
    Txt(g_fontGBodyM, 30.0f, x + 32.0f, y + 22.0f, cTxt, L4("Dossiers de jeux", "Game folders", "Carpetas de juegos", "Pastas de jogos"));
    if (CloseCross("##games_closedirs", x + w - 26.0f, y + 26.0f)) { st.folders = false; return; }

    const std::vector<AimFolder> folders = AimPageFolders();
    int found = 0;
    for (size_t i = 0; i < folders.size(); i++) found += folders[i].games;
    if (!folders.empty()) {
        char sum[96];
        _snprintf(sum, sizeof(sum) - 1, L4("%d jeux  \xC2\xB7  %d dossiers", "%d games  \xC2\xB7  %d folders", "%d juegos  \xC2\xB7  %d carpetas", "%d jogos  \xC2\xB7  %d pastas"),
                  found, (int)folders.size());
        sum[sizeof(sum) - 1] = 0;
        Txt(Inter(), 15.0f, x + w - 60.0f, y + 32.0f, cTxt2, sum, 2);
    }
    Txt(Inter(), 15.0f, x + 32.0f, y + 68.0f, cTxt2, L4("Tes jeux restent où ils sont : X360Remap lit ces dossiers et tous leurs sous-dossiers.",
                                                        "Your games stay where they are: X360Remap reads these folders and all their subfolders.",
                                                        "Tus juegos se quedan donde están: X360Remap lee estas carpetas y todas sus subcarpetas.",
                                                        "Seus jogos ficam onde estão: o X360Remap lê estas pastas e todas as subpastas."));
    {   // the formats it finds, as small chips
        const char* fmts[4] = { "ISO", L4("Dossier extrait", "Extracted folder", "Carpeta extraída", "Pasta extraída"), "Games on Demand", "Xbox Live Arcade" };
        float cx = x + 32.0f;
        for (int k = 0; k < 4; k++) {
            const float tw = TxtW(Inter(), 13.0f, fmts[k]) + 20.0f;
            g_dl->AddRectFilled(P(cx, y + 96.0f), P(cx + tw, y + 120.0f), Col(0x13243A), 12.0f * g_k);
            Txt(Inter(), 13.0f, cx + 10.0f, y + 100.0f, cTxt2, fmts[k]);
            cx += tw + 8.0f;
        }
    }

    // the folders, one card each, scrolled by the wheel when they do not fit
    const float lx = x + 32.0f, lw = w - 64.0f, ly = y + 140.0f, lh = h - 140.0f - 96.0f, cardH = 64.0f, cardGap = 8.0f;
    const int fit = (int)((lh + cardGap) / (cardH + cardGap));
    const int maxScroll = std::max(0, (int)folders.size() - fit);
    ImGuiIO& io = ImGui::GetIO();
    const float mx = io.MousePos.x / g_k, my = io.MousePos.y / g_k;
    if (io.MouseWheel != 0.0f && mx >= lx && mx <= lx + lw && my >= ly && my <= ly + lh) st.foldersScroll += io.MouseWheel < 0.0f ? 1 : -1;
    st.foldersScroll = std::max(0, std::min(maxScroll, st.foldersScroll));
    std::string remove;
    bool addNow = false;
    if (folders.empty()) {   // one big target: the first folder
        bool hot = false;
        addNow = Button("##games_dirs_empty", lx, ly, lw, lh, &hot);
        g_dl->AddRectFilled(P(lx, ly), P(lx + lw, ly + lh), Col(hot ? 0x13243A : 0x0D1828), 8.0f * g_k);
        for (float dx = lx; dx < lx + lw; dx += 16.0f) {   // dashed edge
            g_dl->AddLine(P(dx, ly), P(std::min(dx + 8.0f, lx + lw), ly), Col(cLine, 150), 1.0f);
            g_dl->AddLine(P(dx, ly + lh), P(std::min(dx + 8.0f, lx + lw), ly + lh), Col(cLine, 150), 1.0f);
        }
        const float ix = lx + lw * 0.5f - 26.0f, iy = ly + lh * 0.5f - 60.0f;
        g_dl->AddRectFilled(P(ix, iy + 6.0f), P(ix + 22.0f, iy + 12.0f), Col(cGold, 200), 2.0f * g_k);
        g_dl->AddRectFilled(P(ix, iy + 10.0f), P(ix + 52.0f, iy + 46.0f), Col(cGold, 200), 3.0f * g_k);
        Txt(g_fontGBodyM, 22.0f, lx + lw * 0.5f, ly + lh * 0.5f, cTxt, L4("Aucun dossier pour l'instant", "No folder yet", "Aún no hay carpetas", "Nenhuma pasta ainda"), 1);
        Txt(Inter(), 14.0f, lx + lw * 0.5f, ly + lh * 0.5f + 32.0f, cTxt3, L4("Clique ici pour choisir le dossier où sont tes jeux.", "Click here to choose the folder your games are in.",
                                                                             "Haz clic aquí para elegir la carpeta de tus juegos.", "Clique aqui para escolher a pasta dos seus jogos."), 1);
    }
    for (int i = st.foldersScroll; i < (int)folders.size() && i < st.foldersScroll + fit; i++) {
        const float cy = ly + (i - st.foldersScroll) * (cardH + cardGap);
        const bool over = mx >= lx && mx <= lx + lw && my >= cy && my <= cy + cardH;
        g_dl->AddRectFilled(P(lx, cy), P(lx + lw, cy + cardH), Col(over ? 0x13243A : 0x0E1A2B), 6.0f * g_k);
        // folder icon
        const float ix = lx + 18.0f, iy = cy + 18.0f;
        g_dl->AddRectFilled(P(ix, iy), P(ix + 14.0f, iy + 5.0f), Col(cGold, 220), 2.0f * g_k);
        g_dl->AddRectFilled(P(ix, iy + 3.0f), P(ix + 32.0f, iy + 27.0f), Col(cGold, 220), 3.0f * g_k);
        // the folder's own name, then its whole path
        std::string path = folders[i].path;
        while (path.size() > 3 && (path.back() == '\\' || path.back() == '/')) path.pop_back();
        const size_t cut = path.find_last_of("\\/");
        const std::string leaf = cut == std::string::npos || cut + 1 >= path.size() ? path : path.substr(cut + 1);
        const float textW = lw - 64.0f - 200.0f;
        Txt(g_fontGBodyM, 20.0f, lx + 66.0f, cy + 9.0f, cTxt, Ellipsize(g_fontGBodyM, 20.0f, leaf, textW).c_str());
        Txt(Inter(), 13.0f, lx + 66.0f, cy + 38.0f, cTxt3, Ellipsize(Inter(), 13.0f, folders[i].path, textW).c_str());
        // its games, as a pill
        char n[48];
        _snprintf(n, sizeof(n) - 1, L4("%d jeux", "%d games", "%d juegos", "%d jogos"), folders[i].games); n[sizeof(n) - 1] = 0;
        const float pw = TxtW(Inter(), 14.0f, n) + 24.0f, px = lx + lw - 64.0f - pw;
        g_dl->AddRectFilled(P(px, cy + 19.0f), P(px + pw, cy + 45.0f), Col(folders[i].games ? 0x2E5A12 : 0x1A2636), 13.0f * g_k);
        Txt(Inter(), 14.0f, px + 12.0f, cy + 23.0f, folders[i].games ? 0xB8F07A : cTxt3, n);
        // remove: a small cross, red on hover
        char id[32]; _snprintf(id, sizeof(id) - 1, "##games_rmdir%d", i); id[sizeof(id) - 1] = 0;
        if (CloseCross(id, lx + lw - 30.0f, cy + cardH * 0.5f)) remove = folders[i].path;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", L4("Retirer ce dossier (les fichiers restent sur le disque)", "Remove this folder (the files stay on the disk)",
                                                               "Quitar esta carpeta (los archivos se quedan en el disco)", "Remover esta pasta (os arquivos ficam no disco)"));
    }
    if (maxScroll > 0) {   // a thin scroll bar
        const float th = lh * fit / (float)folders.size(), ty = ly + (lh - th) * st.foldersScroll / (float)maxScroll;
        g_dl->AddRectFilled(P(x + w - 20.0f, ly), P(x + w - 16.0f, ly + lh), Col(0x1A2636), 2.0f * g_k);
        g_dl->AddRectFilled(P(x + w - 20.0f, ty), P(x + w - 16.0f, ty + th), Col(cTxt3), 2.0f * g_k);
    }
    if (!remove.empty()) AimPageRemoveFolder(remove);   // after the list: it changes the list

    // the actions, or the scan's progress in their place
    const float by = y + h - 78.0f;
    g_dl->AddLine(P(x + 32.0f, by - 18.0f), P(x + w - 32.0f, by - 18.0f), Col(cLine, 50), 1.0f);
    int done = 0, total = 0;
    if (AimPageScanning(&done, &total)) {
        const float pct = total > 0 ? (float)done / total : 0.0f, bw = w - 64.0f;
        char t[96];
        if (total > 0) _snprintf(t, sizeof(t) - 1, L4("Recherche des jeux...  %d %%   (%d / %d fichiers)", "Looking for games...  %d %%   (%d / %d files)",
                                                       "Buscando juegos...  %d %%   (%d / %d archivos)", "Procurando jogos...  %d %%   (%d / %d arquivos)"), (int)(pct * 100.0f), done, total);
        else _snprintf(t, sizeof(t) - 1, "%s", L4("Recherche des fichiers...", "Listing the files...", "Listando los archivos...", "Listando os arquivos..."));
        t[sizeof(t) - 1] = 0;
        Txt(Inter(), 15.0f, x + 32.0f, by + 4.0f, cTxt, t);
        g_dl->AddRectFilled(P(x + 32.0f, by + 34.0f), P(x + 32.0f + bw, by + 44.0f), Col(0x1A2636), 5.0f * g_k);
        g_dl->AddRectFilled(P(x + 32.0f, by + 34.0f), P(x + 32.0f + bw * pct, by + 44.0f), Col(cGreen), 5.0f * g_k);
    } else {
        if (BigButton("##games_adddir", x + 32.0f, by, 260.0f, 54.0f, L4("Ajouter un dossier...", "Add a folder...", "Añadir una carpeta...", "Adicionar uma pasta..."), nullptr, true, true)) addNow = true;
        if (BigButton("##games_rescan", x + 312.0f, by, 230.0f, 54.0f, L4("Chercher à nouveau", "Scan again", "Buscar de nuevo", "Procurar de novo"),
                      L4("Jeux copiés depuis", "Games copied since", "Juegos copiados después", "Jogos copiados depois"), false, !folders.empty())) AimPageRescan();
    }
    if (addNow) AimPageAddFolder();
}

}  // namespace

int DrawGamesCarousel(const std::vector<GamesTile>& tiles, GamesPageState& st, const GamesProfileView& pv, float canvasW) {
    Begin(canvasW);
    ImGuiIO& io = ImGui::GetIO();
    int req = GR_NONE;
    const int n = (int)tiles.size();
    const bool wrap = n >= 8;   // enough games: an endless row, games on both sides (Aurora)
    if (st.focus >= n) st.focus = n - 1;
    if (st.focus < 0) st.focus = 0;
    auto step = [&](int s) {
        if (n == 0 || s == 0) return;
        st.focus = wrap ? ((st.focus + s) % n + n) % n : std::max(0, std::min(n - 1, st.focus + s));
        st.moved = true;
    };

    // --- keys, letters and wheel (not while a text field or the settings panel has them) -------
    const bool keys = !io.WantTextInput;   // ImGui 1.72b: no "any popup open" query, the rename popup takes text input
    if (keys && st.settings && ImGui::IsKeyPressed(ImGui::GetKeyIndex(ImGuiKey_Escape))) st.settings = false;
    if (keys && st.folders && ImGui::IsKeyPressed(ImGui::GetKeyIndex(ImGuiKey_Escape))) st.folders = false;
    if (keys && st.coverPicker && ImGui::IsKeyPressed(ImGui::GetKeyIndex(ImGuiKey_Escape))) st.coverPicker = false;
    bool playNow = false;
    if (keys && !st.settings && !st.folders && !st.coverPicker && n > 0) {
        if (ImGui::IsKeyPressed(ImGui::GetKeyIndex(ImGuiKey_LeftArrow))) step(-1);
        if (ImGui::IsKeyPressed(ImGui::GetKeyIndex(ImGuiKey_RightArrow))) step(1);
        if (ImGui::IsKeyPressed(ImGui::GetKeyIndex(ImGuiKey_Home))) { st.focus = 0; st.moved = true; }
        if (ImGui::IsKeyPressed(ImGui::GetKeyIndex(ImGuiKey_End))) { st.focus = n - 1; st.moved = true; }
        if (ImGui::IsKeyPressed(ImGui::GetKeyIndex(ImGuiKey_Enter))) playNow = true;
        if (io.MouseWheel != 0.0f && io.MousePos.y > 140.0f * g_k && io.MousePos.y < 560.0f * g_k) step(io.MouseWheel < 0.0f ? 1 : -1);
        // A letter or a digit: the next game whose name starts with it.
        for (int c = 0; c < io.InputQueueCharacters.Size; c++) {
            const ImWchar ch = io.InputQueueCharacters[c];
            if (ch >= 128 || !isalnum((int)ch)) continue;
            for (int k = 1; k <= n; k++) {
                const int i = (st.focus + k) % n;
                if (!tiles[i].name.empty() && toupper((unsigned char)tiles[i].name[0]) == toupper((int)ch)) { st.focus = i; st.moved = true; break; }
            }
        }
    }
    // Calm motion: the row glides to the new game (slower than a snap, never more than 4 tiles).
    const float dt = std::min(io.DeltaTime, 0.1f), ease = 1.0f - std::exp(-dt * 7.0f);
    if (n > 0) {
        float delta = wrap ? Circ(st.focus - st.pos, n) : st.focus - st.pos;
        if (std::fabs(delta) > 4.0f) { const float lim = delta > 0 ? 4.0f : -4.0f; st.pos = st.focus - lim; delta = lim; }
        st.pos += delta * ease;
        if (wrap) st.pos = std::fmod(st.pos + n, (float)n);
    }

    // --- top bar: count, where the games come from, source filter ------------------------------
    {
        char buf[64];
        _snprintf(buf, sizeof(buf) - 1, L4("%d jeux", "%d games", "%d juegos", "%d jogos"), n); buf[sizeof(buf) - 1] = 0;
        Txt(g_fontGBodyM, 24.0f, 44.0f, 102.0f, cTxt, buf);
        const float sx = 44.0f + TxtW(g_fontGBodyM, 24.0f, buf) + 18.0f;
        const char* from = L4("Dossiers de jeux du PC et bibliothèque Aurora de la console", "PC game folders and the console's Aurora library",
                              "Carpetas de juegos del PC y biblioteca Aurora de la consola", "Pastas de jogos do PC e biblioteca Aurora do console");
        int done = 0, total = 0;
        char scanTxt[64];
        if (AimPageScanning(&done, &total)) {   // a folder scan runs: say so where the games come from
            _snprintf(scanTxt, sizeof(scanTxt) - 1, L4("Recherche des jeux PC...  %d %%", "Looking for PC games...  %d %%", "Buscando juegos de PC...  %d %%", "Procurando jogos de PC...  %d %%"),
                      total > 0 ? done * 100 / total : 0);
            scanTxt[sizeof(scanTxt) - 1] = 0;
            from = scanTxt;
        }
        Txt(Inter(), 15.0f, sx, 107.0f, AimPageScanning(&done, &total) ? cGold : cTxt3, from);
        float bw = 0.0f;
        const float bx = sx + TxtW(Inter(), 15.0f, from) + 30.0f;
        if (ActionButton("##games_folders", bx - 13.0f, 100.0f, L4("Dossiers de jeux...", "Game folders...", "Carpetas de juegos...", "Pastas de jogos..."),
                         BTN_TERTIARY, 0, true, 29.0f, &bw))
            st.folders = true;
        // Refresh: the PC folders scanned again, and Aurora's library read again from the console.
        if (ActionButton("##games_refresh", bx - 13.0f + bw + 10.0f, 100.0f, L4("Actualiser", "Refresh", "Actualizar", "Atualizar"),
                         BTN_TERTIARY, 0, !AimPageScanning(&done, &total), 29.0f))
            req = GR_REFRESH;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", L4("Cherche à nouveau les jeux du PC et relit la bibliothèque Aurora de la console",
                                                                "Looks for this PC's games again and reads the console's Aurora library again",
                                                                "Busca de nuevo los juegos del PC y vuelve a leer la biblioteca Aurora de la consola",
                                                                "Procura de novo os jogos do PC e relê a biblioteca Aurora do console"));
        // Each choice says how many games it shows: the console library and this PC's games apart.
        char fb[3][48];
        _snprintf(fb[0], 47, "%s  %d", L4("Tous", "All", "Todos", "Todos"), st.counts[1] + st.counts[2]);   // HB 2026-12-16: console + PC, a game on both counts twice
        _snprintf(fb[1], 47, "Console  %d", st.counts[1]);
        _snprintf(fb[2], 47, "PC (Xenia)  %d", st.counts[2]);
        for (int k = 0; k < 3; k++) fb[k][47] = 0;
        const char* const fl[3] = { fb[0], fb[1], fb[2] };
        float segW = 0.0f;
        for (int k = 0; k < 3; k++) segW += TxtW(g_fontGBody, 19.0f, fl[k]) + 30.0f;
        float fx = 1236.0f - segW;
        const float fy = 98.0f, fh = 36.0f;
        g_dl->AddRect(P(fx, fy), P(fx + segW, fy + fh), Col(cLine, aLine), 4.0f * g_k, ImDrawCornerFlags_All, 1.0f);
        for (int k = 0; k < 3; k++) {
            const float w = TxtW(g_fontGBody, 19.0f, fl[k]) + 30.0f;
            char id[24]; _snprintf(id, sizeof(id) - 1, "##games_seg%d", k); id[sizeof(id) - 1] = 0;
            bool hot = false;
            if (Button(id, fx, fy, w, fh, &hot) && st.filter != k) { st.filter = k; st.focus = 0; st.pos = 0.0f; }
            if (hot) ImGui::SetTooltip("%s", k == 0 ? L4("Les jeux de ce PC et ceux de la console", "This PC's games and the console's", "Los juegos de este PC y los de la consola", "Os jogos deste PC e os do console")
                                           : k == 1 ? L4("Les jeux de la bibliothèque Aurora de la console", "The games of the console's Aurora library", "Los juegos de la biblioteca Aurora de la consola", "Os jogos da biblioteca Aurora do console")
                                                    : L4("Les jeux de ce PC, à lancer dans Xenia", "This PC's games, to play in Xenia", "Los juegos de este PC, para jugar en Xenia", "Os jogos deste PC, para jogar no Xenia"));
            if (st.filter == k) g_dl->AddRectFilled(P(fx + 1.0f, fy + 1.0f), P(fx + w - 1.0f, fy + fh - 1.0f), Col(cGold), k == 1 ? 0.0f : 3.0f * g_k,
                                                    k == 0 ? ImDrawCornerFlags_Left : ImDrawCornerFlags_Right);
            Txt(g_fontGBody, 19.0f, fx + w * 0.5f, fy + 6.0f, st.filter == k ? 0x0B1118 : (hot ? cTxt : cTxt2), fl[k], 1);
            fx += w;
        }
    }

    if (st.folders) { DrawFolders(st); st.firstShown = 0; st.lastShown = -1; return req; }
    if (!st.settings) st.detailT = 0.0f;
    if (st.settings && n > 0 && !st.coverPicker) { st.firstShown = st.lastShown = st.focus; return DrawGameDetail(tiles[st.focus], st); }
    if (st.coverPicker) {   // like the folders panel: nothing behind it
        std::string name;
        for (int i = 0; i < n; i++) if (tiles[i].tid == st.coverTid) { name = tiles[i].name; break; }
        st.firstShown = 0; st.lastShown = -1;
        return DrawCoverPicker(st, name);
    }
    if (n == 0) {
        const std::vector<std::string> lines = WrapLines(Inter(), 16.0f,
            st.filter == 2 ? L4("Aucun jeu sur ce PC : choisis le dossier de tes jeux (.iso, dossiers extraits) avec « Dossiers de jeux... », ou lance un jeu une fois dans Xenia.",
                                "No game on this PC: choose the folder of your games (.iso, extracted folders) with \"Game folders...\", or start a game once in Xenia.",
                                "Ningún juego en este PC: elige la carpeta de tus juegos (.iso, carpetas extraídas) con «Carpetas de juegos...», o inicia un juego una vez en Xenia.",
                                "Nenhum jogo neste PC: escolha a pasta dos seus jogos (.iso, pastas extraídas) com \"Pastas de jogos...\", ou inicie um jogo uma vez no Xenia.")
                           : L4("Aucun jeu pour l'instant : choisis le dossier de tes jeux PC avec « Dossiers de jeux... », ou reçois les profils de la console (Recevoir, page Remap).",
                                "No game yet: choose the folder of your PC games with \"Game folders...\", or receive the console's profiles (Receive, Remap page).",
                                "Aún no hay juegos: elige la carpeta de tus juegos de PC con «Carpetas de juegos...», o recibe los perfiles de la consola (Recibir, página Remap).",
                                "Ainda sem jogos: escolha a pasta dos seus jogos de PC com \"Pastas de jogos...\", ou receba os perfis do console (Receber, página Remap)."), 700.0f, 4);
        for (size_t i = 0; i < lines.size(); i++) Txt(Inter(), 16.0f, kCx, 320.0f + i * 24.0f, cTxt2, lines[i].c_str(), 1);
        st.firstShown = 0; st.lastShown = -1;
        return req;
    }

    // --- the row of games ------------------------------------------------------------------------
    std::vector<Placed> placed;
    st.firstShown = n; st.lastShown = -1;
    for (int i = 0; i < n; i++) {
        const float d = wrap ? Circ(i - st.pos, n) : i - st.pos, a = std::fabs(d), sg = d < 0.0f ? -1.0f : 1.0f;
        Placed p;
        p.i = i;
        p.cx = kCx + (a < 1.0f ? sg * 215.0f * a : sg * (215.0f + (a - 1.0f) * 135.0f));
        p.cy = kCy;
        p.s = a < 1.0f ? Lerp(kFocusScale, 0.82f, a) : std::max(0.60f, 0.82f - (a - 1.0f) * 0.08f);
        p.rot = -sg * 28.0f * std::min(a, 1.0f);
        p.alpha = a > 4.0f ? std::max(0.0f, (1.0f - a * 0.12f) * (5.0f - a)) : 1.0f - a * 0.12f;
        p.bright = a < 1.0f ? Lerp(1.0f, 0.68f, a) : 0.75f - a * 0.07f;
        p.depth = a;
        if (p.alpha < 0.02f) continue;
        p.q[0] = p.Corner(-kTileW / 2, -kTileH / 2); p.q[1] = p.Corner(kTileW / 2, -kTileH / 2);
        p.q[2] = p.Corner(kTileW / 2, kTileH / 2);   p.q[3] = p.Corner(-kTileW / 2, kTileH / 2);
        if (p.q[1].x < -10.0f || p.q[0].x > 1290.0f) continue;
        placed.push_back(p);
        st.firstShown = std::min(st.firstShown, i); st.lastShown = std::max(st.lastShown, i);
    }
    std::sort(placed.begin(), placed.end(), [](const Placed& a, const Placed& b) { return a.depth > b.depth; });

    int hot = -1;   // topmost tile under the mouse (drawn last wins)
    const float mx = io.MousePos.x / g_k, my = io.MousePos.y / g_k;
    for (size_t k = 0; k < placed.size(); k++) {
        const Placed& p = placed[k];
        if (mx >= std::min(p.q[0].x, p.q[3].x) && mx <= std::max(p.q[1].x, p.q[2].x) &&
            my >= std::min(p.q[0].y, p.q[1].y) && my <= std::max(p.q[2].y, p.q[3].y)) hot = p.i;
    }
    for (size_t k = 0; k < placed.size(); k++) {
        const Placed& p = placed[k];
        const float fa = p.i == st.focus ? std::max(0.0f, 1.0f - std::fabs(wrap ? Circ(p.i - st.pos, n) : p.i - st.pos)) : 0.0f;
        DrawTile(tiles[p.i], p, fa, 1.0f);
    }
    // a click on a side game brings it to the centre; a double click on the centre game plays it
    if (hot >= 0 && !st.settings && !ImGui::IsAnyItemHovered()) {
        if (io.MouseClicked[0] && hot != st.focus) {
            const int d = wrap ? (int)std::lround(Circ((float)(hot - st.focus), n)) : hot - st.focus;
            step(d);
        } else if (io.MouseClicked[0] && hot == st.focus) st.settings = true;   // the chosen game: its page
        if (io.MouseClicked[1] && tiles[hot].tid) { st.coverTid = tiles[hot].tid; ImGui::OpenPopup("##cover_menu"); }
    }
    if (ImGui::BeginPopup("##cover_menu")) {   // NetISO Manager's cover entries
        if (ImGui::MenuItem(L4("Importer depuis XboxUnity...", "Import from XboxUnity...", "Importar de XboxUnity...", "Importar do XboxUnity..."))) req = GR_COVER_UNITY;
        if (ImGui::MenuItem(L4("Choisir une jaquette...", "Choose a cover...", "Elegir una carátula...", "Escolher uma capa..."))) req = GR_COVER_FILE;
        if (ImGui::MenuItem(L4("Reprendre la jaquette XboxUnity", "Use XboxUnity's cover again", "Volver a la carátula de XboxUnity", "Voltar à capa do XboxUnity"))) req = GR_COVER_RESET;
        ImGui::EndPopup();
    }
    if (!st.settings) {
        if (n > 1 && EdgeArrow("##games_prev", 34.0f, kCy, true)) step(-1);
        if (n > 1 && EdgeArrow("##games_next", 1246.0f, kCy, false)) step(1);
    }

    // --- under the centre game: its name, its state, what can be done with it ---------------------
    const GamesTile& f = tiles[st.focus];
    int camCls = 0;
    const char* cam = CamText(f.camStatus, &camCls);
    Txt(g_fontGBodyM, 40.0f, kCx, 506.0f, cTxt, WrapLines(g_fontGBodyM, 40.0f, f.name, 900.0f, 1)[0].c_str(), 1);
    {   // one line: source · profile · camera
        const char* parts[3] = { SourceText(f),
                                 f.hasProfile ? L4("Profil perso", "Own profile", "Perfil propio", "Perfil próprio") : L4("Profil par défaut", "Default profile", "Perfil por defecto", "Perfil padrão"),
                                 cam };
        const unsigned cols[3] = { cTxt2, f.hasProfile ? cGreen : cTxt3, camCls == 1 ? cGreen : cTxt3 };
        const char* sep = "   \xC2\xB7   ";
        // A console-only game has no PC camera state: its camera part only shows when one was found.
        const int np = (f.pcPath.empty() && camCls != 1) ? 2 : 3;
        float w = (np - 1) * TxtW(Inter(), 15.0f, sep);
        for (int k = 0; k < np; k++) w += TxtW(Inter(), 15.0f, parts[k]);
        float x = kCx - w * 0.5f;
        for (int k = 0; k < np; k++) {
            x += Txt(Inter(), 15.0f, x, 556.0f, cols[k], parts[k]);
            if (k < np - 1) x += Txt(Inter(), 15.0f, x, 556.0f, cTxt3, sep);
        }
    }

    const bool onPc = !f.pcPath.empty();
    if (onPc) AimPageSelect(f.pcPath);
    const AimPlayInfo ai = AimPageInfo();
    const float ay = 590.0f, ah = 54.0f;
    if (ai.askPad && onPc) {
        // The first Play: the pad goes next to Xenia only after a yes.
        std::string ask = L4("La manette X360Remap va être copiée à côté de Xenia (xinput1_4.dll) : elle donne la manette et empêche le personnage de continuer à marcher.",
                             "The X360Remap pad will be copied next to Xenia (xinput1_4.dll): it gives the controller and stops the character from walking on.",
                             "El mando X360Remap se copiará junto a Xenia (xinput1_4.dll): da el mando y evita que el personaje siga caminando.",
                             "O controle X360Remap será copiado ao lado do Xenia (xinput1_4.dll): ele dá o controle e evita que o personagem continue andando.");
        if (ai.foreignPad) ask += L4(" Le xinput1_4.dll déjà là sera gardé en copie.", " The xinput1_4.dll already there will be kept as a copy.",
                                     " El xinput1_4.dll que ya está se guardará como copia.", " O xinput1_4.dll que já está lá será guardado como cópia.");
        const std::vector<std::string> lines = WrapLines(Inter(), 15.0f, ask, 560.0f, 3);
        for (size_t i = 0; i < lines.size(); i++) Txt(Inter(), 15.0f, 170.0f, ay - 2.0f + i * 21.0f, cGold, lines[i].c_str());
        if (BigButton("##games_pad_yes", 760.0f, ay, 210.0f, ah, L4("Installer et jouer", "Install and play", "Instalar y jugar", "Instalar e jogar"), nullptr, true, true)) AimPageAnswerPad(true);
        if (BigButton("##games_pad_no", 984.0f, ay, 130.0f, ah, L4("Annuler", "Cancel", "Cancelar", "Cancelar"), nullptr, false, true)) AimPageAnswerPad(false);
    } else {
        // One row (HB 2026-12-12): Play | Camera Finder. Classic / GIMX, the sensitivity and the
        // speeds live on the game's page (click the centre game).
        const float playW = 300.0f, camW = 300.0f, gap = 24.0f;
        float x = kCx - (playW + camW + gap) * 0.5f;
        if (ai.busy && onPc) {
            if (BigButton("##games_stop", x, ay, playW, ah, L4("Arrêter", "Stop", "Detener", "Parar"),
                          L4("Ferme Xenia, rend la souris", "Closes Xenia, gives the mouse back", "Cierra Xenia, devuelve el ratón", "Fecha o Xenia, devolve o mouse"), false, true))
                AimPageStop();
        } else if (onPc) {
            const char* sub = ai.noXenia ? L4("Choisis d'abord Xenia", "Choose Xenia first", "Elige Xenia primero", "Escolha o Xenia primeiro")
                            : L4("Entrée", "Enter", "Intro", "Enter");
            if (BigButton("##games_play", x, ay, playW, ah, L4("Jouer dans Xenia", "Play in Xenia", "Jugar en Xenia", "Jogar no Xenia"), sub, true, true)) playNow = true;
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", L4("En jeu : F12 visée oui/non, F8 surcouche, F10 arrêter. Sensibilité : sur la fiche du jeu",
                                                                    "In game: F12 aim on/off, F8 overlay, F10 stop. Sensitivity: on the game page",
                                                                    "En el juego: F12 apuntado sí/no, F8 superposición, F10 detener. Sensibilidad: en la ficha",
                                                                    "No jogo: F12 mira sim/não, F8 sobreposição, F10 parar. Sensibilidade: na ficha do jogo"));
        } else {
            if (BigButton("##games_addfolder", x, ay, playW, ah, L4("Jouer sur PC...", "Play on PC...", "Jugar en PC...", "Jogar no PC..."),
                          L4("Ajoute le dossier de ce jeu", "Add this game's folder", "Añade la carpeta de este juego", "Adicione a pasta deste jogo"), false, true))
                AimPageAddFolder();
        }
        if (playNow && onPc && !ai.busy) AimPagePlay();
        x += playW + gap;


        // A found camera aims directly; Classic / GIMX and the rest are on the game's page (HB 2026-12-12).
        const bool camReady = f.camStatus >= 2 && !ai.playingNoCamera;

        // Camera Finder: the fix when the mouse lags or turns wrong, so it stands on its own
        {
            const bool canFind = onPc && (f.tid != 0 || ai.playingNoCamera) && (!ai.busy || ai.playingNoCamera);   // console-only: no PC game to search
            const char* lab = camReady ? L4("Visée directe prête", "Direct aim ready", "Apuntado directo listo", "Mira direta pronta") : "Camera Finder";
            const char* sub = camReady ? L4("Clic : chercher à nouveau", "Click: search again", "Clic: buscar de nuevo", "Clique: procurar de novo")
                                       : L4("La souris traîne ? Visée directe", "Mouse lagging? Direct aim", "¿El ratón va con retraso? Apuntado directo", "Mouse atrasado? Mira direta");
            if (BigButton("##games_camfind", x, ay, camW, ah, lab, sub, false, canFind)) AimPageFind(f.tid, f.name);
            // gold edge: the feature to try when the stick methods are not enough
            g_dl->AddRect(P(x, ay), P(x + camW, ay + ah), Col(camReady ? cGreen : cGold, canFind ? 200 : 80), 6.0f * g_k, ImDrawCornerFlags_All, 1.5f);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", L4("Camera Finder cherche la caméra du jeu pour viser directement, comme un jeu PC : pas de retard, pas de stick.",
                                                                    "Camera Finder looks for the game's camera to aim directly, like a PC game: no lag, no stick.",
                                                                    "Camera Finder busca la cámara del juego para apuntar directamente, como un juego de PC: sin retraso, sin stick.",
                                                                    "Camera Finder procura a câmera do jogo para mirar diretamente, como um jogo de PC: sem atraso, sem analógico."));
        }
    }
    if (!ai.jobText.empty()) Txt(Inter(), 15.0f, kCx, ay + ah + 12.0f, ai.jobColor, WrapLines(Inter(), 15.0f, ai.jobText, 1000.0f, 1)[0].c_str(), 1);
    else {   // the navigation hint: the only way to the game page now that its button is gone
        const char* t = L4("Molette, flèches ou clic sur un jeu pour parcourir  \xC2\xB7  une lettre pour sauter  \xC2\xB7  clic sur le jeu du centre : sa fiche",
                           "Wheel, arrows or click a game to browse  \xC2\xB7  a letter to jump  \xC2\xB7  click the centre game: its page",
                           "Rueda, flechas o clic en un juego para recorrer  \xC2\xB7  una letra para saltar  \xC2\xB7  clic en el juego del centro: su ficha",
                           "Roda, setas ou clique num jogo para navegar  \xC2\xB7  uma letra para pular  \xC2\xB7  clique no jogo do centro: sua ficha");
        Txt(Inter(), 14.0f, kCx, ay + ah + 14.0f, cTxt3, t, 1);
    }
    AimPageDrawXeniaLine(44.0f, 664.0f, 560.0f);
    return req;
}
