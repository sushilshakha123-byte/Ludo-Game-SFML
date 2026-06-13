
#include <SFML/Graphics.hpp>
#include <vector>
#include <string>
#include <cstdlib>
#include <ctime>
#include <iostream>
#include <algorithm>

// ----------------- Geometry helpers -----------------
static inline sf::Vector2f cellTopLeft(int x, int y, int cellSize) {
    return sf::Vector2f((float)x * cellSize, (float)y * cellSize);
}
static inline sf::Vector2f centerCircleInCell(int x, int y, int cellSize, float radius) {
    return {
        x * cellSize + (cellSize - 2.f * radius) / 2.f,
        y * cellSize + (cellSize - 2.f * radius) / 2.f
    };
}

// ----------------- Data structures -----------------
struct Piece {
    sf::CircleShape shape;
    int pathIndex = -1; // -1 = at home, 0..TLEN-1 = on loop, TLEN.. = home lane (TLEN + homeIdx)
    sf::Vector2f homePos;
    int number = 1;     // 1..4
    int playerIndex = 0;
    bool atHome = true;
};

struct Player {
    sf::Color color;
    std::vector<Piece> pieces;
    int startTrackIndex = 0;
    int entryTrackIndex = 0;
    bool finished = false;
    bool active = true;
};

// ----------------- Board constants -----------------
static const int boardSize = 15;
static const int cellSize = 40;
static const int W = boardSize * cellSize;
static const int H = boardSize * cellSize;

static const sf::Color RED(255, 0, 0);
static const sf::Color BLUE(0, 0, 255);
static const sf::Color YELLOW(255, 255, 0);
static const sf::Color GREEN(0, 255, 0);
static const sf::Color WHITE = sf::Color::White;
static const sf::Color BLACK = sf::Color::Black;
static const sf::Color GRAY(200, 200, 200);
// slightly darker pink than before (less white glare)
static const sf::Color PINK_SAFE(230, 90, 150);
// darker letterbox background
static const sf::Color LETTERBOX_BG(40, 40, 40);

// ----------------- Build main track (48 cells) -----------------
std::vector<sf::Vector2i> buildTrack() {
    return {
        {1,6},{2,6},{3,6},{4,6},{5,6},
        {6,5},{6,4},{6,3},{6,2},{6,1},
        {6,0},{7,0},{8,0},
        {8,1},{8,2},{8,3},{8,4},{8,5},
        {9,6},{10,6},{11,6},{12,6},{13,6},
        {14,6},{14,7},{14,8},
        {13,8},{12,8},{11,8},{10,8},{9,8},
        {8,9},{8,10},{8,11},{8,12},{8,13},
        {8,14},{7,14},{6,14},
        {6,13},{6,12},{6,11},{6,10},{6,9},
        {5,8},{4,8},{3,8},{2,8},{1,8},
        {0,8},{0,7},{0,6}
    };
}

// ----------------- Home lanes -----------------
static const std::vector<sf::Vector2i> HOME_RED = { {1,7},{2,7},{3,7},{4,7},{5,7},{6,7} };
static const std::vector<sf::Vector2i> HOME_BLUE = { {7,1},{7,2},{7,3},{7,4},{7,5},{7,6} };
static const std::vector<sf::Vector2i> HOME_YEL = { {13,7},{12,7},{11,7},{10,7},{9,7},{8,7} };
static const std::vector<sf::Vector2i> HOME_GREEN = { {7,13},{7,12},{7,11},{7,10},{7,9},{7,8} };

static const sf::Vector2i WIN_CELL[4] = {
    {6,7},{7,6},{8,7},{7,8}
};

// Safe cells (note: {2,8} remains)
static const std::vector<sf::Vector2i> SAFE_CELLS = {
    {1,6}, {8,1}, {13,8}, {6,13},
    {2,8}, {6,2}, {12,6}, {8,12}
};

static inline bool sameCell(const sf::Vector2i& a, const sf::Vector2i& b) {
    return a.x == b.x && a.y == b.y;
}

// ----------------- Movement animation support -----------------
struct MoveAnim {
    Piece* piece = nullptr;
    std::vector<sf::Vector2f> waypoints;
    std::size_t cur = 0;
    float segElapsed = 0.f;
    float segDuration = 0.12f;
    int finalPathIndex = -1;
    int diceUsed = 0;
};

// ----------------- Helpers -----------------
static bool approxEq(const sf::Vector2f& a, const sf::Vector2f& b, float eps = 1e-2f) {
    return std::abs(a.x - b.x) < eps && std::abs(a.y - b.y) < eps;
}

// Update view to keep board centered with letterboxing + small margin when window resizes
static void updateViewForWindow(const sf::RenderWindow& window, sf::View& view) {
    float windowW = (float)window.getSize().x;
    float windowH = (float)window.getSize().y;
    float windowRatio = windowW / windowH;
    float targetRatio = (float)W / (float)H;
    const float margin = 0.96f;
    float vpX = 0.f, vpY = 0.f, vpW = 1.f, vpH = 1.f;

    if (windowRatio > targetRatio) {
        vpW = (targetRatio / windowRatio) * margin;
        vpX = (1.f - vpW) / 2.f;
    }
    else {
        vpH = (windowRatio / targetRatio) * margin;
        vpY = (1.f - vpH) / 2.f;
    }
    view.setViewport(sf::FloatRect(vpX, vpY, vpW, vpH));
}

// ----------------- MAIN -----------------
int main() {
    std::srand(static_cast<unsigned>(std::time(nullptr)));

    // Determine desktop size and create a window that fills vertically and is centered horizontally.
    sf::VideoMode dm = sf::VideoMode::getDesktopMode();
    int desktopW = (int)dm.width;
    int desktopH = (int)dm.height;
    int winSize = desktopH;
    if (winSize > desktopW) winSize = desktopW;
    winSize = static_cast<int>(winSize * 0.98f);
    sf::RenderWindow window(sf::VideoMode(winSize, winSize), "Ludo — Final", sf::Style::Titlebar | sf::Style::Resize | sf::Style::Close);
    window.setPosition(sf::Vector2i((desktopW - winSize) / 2, 0));
    window.setFramerateLimit(60);

    // logical view for game coordinates
    sf::View view(sf::FloatRect(0.f, 0.f, (float)W, (float)H));
    view.setCenter((float)W / 2.f, (float)H / 2.f);
    updateViewForWindow(window, view);
    window.setView(view);

    // ----------------- Font -----------------
    sf::Font font;
    bool fontOK = false;
    if (!fontOK) fontOK = font.loadFromFile("arial.ttf");
    if (!fontOK) fontOK = font.loadFromFile("C:/Windows/Fonts/arial.ttf");
    if (!fontOK) fontOK = font.loadFromFile("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf");

    sf::Text diceText, pieceNumText, titleText;
    if (fontOK) {
        diceText.setFont(font); diceText.setCharacterSize(28); diceText.setFillColor(BLACK);
        pieceNumText.setFont(font); pieceNumText.setCharacterSize(18); pieceNumText.setFillColor(BLACK);
        titleText.setFont(font); titleText.setCharacterSize(64); titleText.setFillColor(sf::Color(30, 30, 30));
    }

    // Basic shapes
    sf::RectangleShape cell(sf::Vector2f((float)cellSize, (float)cellSize));
    sf::CircleShape homeCircle((float)cellSize / 2.5f);

    struct HomeOutline { sf::Vector2f pos; sf::Color col; };
    std::vector<HomeOutline> homes = {
        { {cellSize * 2.1f, cellSize * 2.1f}, RED }, { {cellSize * 3.1f, cellSize * 2.1f}, RED },
        { {cellSize * 2.1f, cellSize * 3.1f}, RED }, { {cellSize * 3.1f, cellSize * 3.1f}, RED },
        { {cellSize * 11.1f, cellSize * 2.1f}, BLUE }, { {cellSize * 12.1f, cellSize * 2.1f}, BLUE },
        { {cellSize * 11.1f, cellSize * 3.1f}, BLUE }, { {cellSize * 12.1f, cellSize * 3.1f}, BLUE },
        { {cellSize * 2.1f, cellSize * 11.1f}, GREEN }, { {cellSize * 3.1f, cellSize * 11.1f}, GREEN },
        { {cellSize * 2.1f, cellSize * 12.1f}, GREEN }, { {cellSize * 3.1f, cellSize * 12.1f}, GREEN },
        { {cellSize * 11.1f, cellSize * 11.1f}, YELLOW }, { {cellSize * 12.1f, cellSize * 11.1f}, YELLOW },
        { {cellSize * 11.1f, cellSize * 12.1f}, YELLOW }, { {cellSize * 12.1f, cellSize * 12.1f}, YELLOW }
    };

    const std::vector<sf::Vector2i> TRACK = buildTrack();
    const int TLEN = static_cast<int>(TRACK.size());

    auto findOnTrack = [&](const sf::Vector2i& cell) -> int {
        for (int i = 0; i < TLEN; ++i) if (sameCell(TRACK[i], cell)) return i;
        return -1;
        };

    Player players[4];
    players[0].color = RED; players[1].color = BLUE; players[2].color = YELLOW; players[3].color = GREEN;

    players[0].startTrackIndex = findOnTrack({ 1,6 });
    players[1].startTrackIndex = findOnTrack({ 8,1 });
    players[2].startTrackIndex = findOnTrack({ 13,8 });
    players[3].startTrackIndex = findOnTrack({ 6,13 });

    players[0].entryTrackIndex = findOnTrack({ 0,7 });
    players[1].entryTrackIndex = findOnTrack({ 7,0 });
    players[2].entryTrackIndex = findOnTrack({ 14,7 });
    players[3].entryTrackIndex = findOnTrack({ 7,14 });

    const std::vector<sf::Vector2i> HOME_LANES[4] = { HOME_RED, HOME_BLUE, HOME_YEL, HOME_GREEN };

    const float pieceRadius = cellSize * 0.33f;
    auto makePiece = [&](sf::Color c, sf::Vector2f homePos, int number, int playerIdx) {
        Piece p; p.shape.setRadius(pieceRadius); p.shape.setFillColor(c); p.shape.setOutlineColor(BLACK);
        p.shape.setOutlineThickness(2.f); p.homePos = homePos; p.shape.setPosition(homePos);
        p.number = number; p.playerIndex = playerIdx; p.pathIndex = -1; p.atHome = true; return p;
        };

    // Nudge tokens to the right (+6 x) and slightly down (+4) for a nicer layout
    sf::Vector2f homePosArr[4][4] = {
        {{80 + 6,80 + 4},{120 + 6,80 + 4},{80 + 6,120 + 4},{120 + 6,120 + 4}},           // Red
        {{440 + 6,80 + 4},{480 + 6,80 + 4},{440 + 6,120 + 4},{480 + 6,120 + 4}},         // Blue
        {{440 + 6,440 + 4},{480 + 6,440 + 4},{440 + 6,480 + 4},{480 + 6,480 + 4}},       // Yellow
        {{80 + 6,440 + 4},{120 + 6,440 + 4},{80 + 6,480 + 4},{120 + 6,480 + 4}}          // Green
    };

    for (int i = 0; i < 4; ++i) players[0].pieces.push_back(makePiece(RED, homePosArr[0][i], i + 1, 0));
    for (int i = 0; i < 4; ++i) players[1].pieces.push_back(makePiece(BLUE, homePosArr[1][i], i + 1, 1));
    for (int i = 0; i < 4; ++i) players[2].pieces.push_back(makePiece(YELLOW, homePosArr[2][i], i + 1, 2));
    for (int i = 0; i < 4; ++i) players[3].pieces.push_back(makePiece(GREEN, homePosArr[3][i], i + 1, 3));

    auto isSafeCell = [&](const sf::Vector2i& c) -> bool {
        for (auto& s : SAFE_CELLS) if (sameCell(s, c)) return true;
        return false;
        };

    auto pieceCell = [&](const Piece& p) -> sf::Vector2i {
        if (p.pathIndex < 0) return { -100,-100 };
        if (p.pathIndex < TLEN) {
            int pid = p.playerIndex;
            int s = players[pid].startTrackIndex;
            int globalIdx = (s + p.pathIndex) % TLEN;
            return TRACK[globalIdx];
        }
        int pid = p.playerIndex;
        int homeIdx = p.pathIndex - TLEN;
        if (homeIdx >= 0 && homeIdx < (int)HOME_LANES[pid].size())
            return HOME_LANES[pid][homeIdx];
        return { -100,-100 };
        };

    auto findOpponentAt = [&](int myPlayer, const sf::Vector2i& where) -> Piece* {
        if (isSafeCell(where)) return nullptr;
        for (int p = 0; p < 4; ++p) {
            if (p == myPlayer || !players[p].active) continue;
            for (auto& pc : players[p].pieces) {
                if (pc.pathIndex >= 0 && pc.pathIndex < TLEN) {
                    if (sameCell(pieceCell(pc), where)) return &pc;
                }
            }
        }
        return nullptr;
        };

    auto canMovePiece = [&](const Piece& pc, int dice) -> bool {
        int pid = pc.playerIndex; if (!players[pid].active || players[pid].finished) return false;
        const int HLEN = (int)HOME_LANES[pid].size();
        if (pc.pathIndex < 0) return dice == 6;
        if (pc.pathIndex >= TLEN) {
            int homeIdx = pc.pathIndex - TLEN; int target = homeIdx + dice;
            return target >= 0 && target < HLEN;
        }
        int rel = pc.pathIndex; int s = players[pid].startTrackIndex; int e = players[pid].entryTrackIndex;
        if (e < 0) return false;
        int eRel = (e - s + TLEN) % TLEN;
        if (rel <= eRel) {
            int dist = eRel - rel;
            if (dice <= dist) return true;
            int rem = dice - dist - 1;
            return rem >= 0 && rem < HLEN;
        }
        else {
            int distToEntry = TLEN - (rel - eRel);
            if (dice <= distToEntry) return true;
            int rem = dice - distToEntry - 1;
            return rem >= 0 && rem < HLEN;
        }
        };

    auto setImmediateOnLoop = [&](Piece& p, int relIndex) {
        p.pathIndex = relIndex; p.atHome = false;
        int pid = p.playerIndex;
        int s = players[pid].startTrackIndex;
        sf::Vector2i cell = TRACK[(s + relIndex) % TLEN];
        p.shape.setPosition(centerCircleInCell(cell.x, cell.y, cellSize, pieceRadius));
        };

    auto setImmediateHomeLane = [&](Piece& p, int homeIdx) {
        p.pathIndex = TLEN + homeIdx; p.atHome = false;
        int pid = p.playerIndex;
        sf::Vector2i cell = HOME_LANES[pid][homeIdx];
        p.shape.setPosition(centerCircleInCell(cell.x, cell.y, cellSize, pieceRadius));
        };

    auto sendPieceHomeImmediate = [&](Piece& p) {
        p.pathIndex = -1;
        p.atHome = true;
        p.shape.setPosition(p.homePos);
        };

    // compute waypoints & dest pathIndex
    auto computeMoveWaypointsAndDest = [&](Piece& pc, int dice) -> std::pair<std::vector<sf::Vector2f>, int> {
        std::vector<sf::Vector2f> w;
        int pid = pc.playerIndex; const int HLEN = (int)HOME_LANES[pid].size();
        auto pushCellCenter = [&](const sf::Vector2i& c) { w.push_back(centerCircleInCell(c.x, c.y, cellSize, pieceRadius)); };
        w.push_back(pc.shape.getPosition());
        if (pc.pathIndex < 0) {
            int destRel = 0; sf::Vector2i dest = TRACK[(players[pid].startTrackIndex + destRel) % TLEN]; pushCellCenter(dest);
            return { w, destRel };
        }
        if (pc.pathIndex < TLEN) {
            int rel = pc.pathIndex; int s = players[pid].startTrackIndex; int eRel = (players[pid].entryTrackIndex - s + TLEN) % TLEN;
            int targetRel = rel + dice;
            if (rel <= eRel) {
                if (targetRel <= eRel) {
                    for (int step = 1; step <= dice; ++step) {
                        int r = (rel + step) % TLEN; pushCellCenter(TRACK[(s + r) % TLEN]);
                    }
                    return { w, targetRel % TLEN };
                }
                else {
                    int rem = targetRel - eRel - 1;
                    int stepsToEntry = eRel - rel;
                    for (int step = 1; step <= stepsToEntry; ++step) {
                        int r = (rel + step) % TLEN; pushCellCenter(TRACK[(s + r) % TLEN]);
                    }
                    for (int h = 0; h <= rem; ++h) pushCellCenter(HOME_LANES[pid][h]);
                    return { w, TLEN + rem };
                }
            }
            else {
                int distToEntry = TLEN - (rel - eRel);
                if (dice <= distToEntry) {
                    for (int step = 1; step <= dice; ++step) {
                        int r = (rel + step) % TLEN; pushCellCenter(TRACK[(s + r) % TLEN]);
                    }
                    return { w, (rel + dice) % TLEN };
                }
                else {
                    int rem = dice - distToEntry - 1;
                    for (int step = 1; step <= distToEntry; ++step) {
                        int r = (rel + step) % TLEN; pushCellCenter(TRACK[(s + r) % TLEN]);
                    }
                    for (int h = 0; h <= rem; ++h) pushCellCenter(HOME_LANES[pid][h]);
                    return { w, TLEN + rem };
                }
            }
        }
        int homeIdx = pc.pathIndex - TLEN;
        int targetHome = homeIdx + dice;
        for (int h = 1; h <= dice; ++h) pushCellCenter(HOME_LANES[pid][homeIdx + h]);
        return { w, TLEN + targetHome };
        };

    std::vector<MoveAnim> activeMoves;
    auto animationsInProgress = [&]() -> bool { return !activeMoves.empty(); };

    // captureAt returns true if any opponent captured
    auto captureAt = [&](int moverPid, const sf::Vector2i& finalCell) -> bool {
        if (isSafeCell(finalCell)) return false;
        bool captured = false;
        for (int p = 0; p < 4; ++p) {
            if (p == moverPid || !players[p].active) continue;
            for (auto& pc : players[p].pieces) {
                if (pc.pathIndex >= 0 && pc.pathIndex < TLEN) {
                    if (sameCell(pieceCell(pc), finalCell)) {
                        sendPieceHomeImmediate(pc);
                        captured = true;
                    }
                }
            }
        }
        return captured;
        };

    auto playerHasAnyMove = [&](int pid, int dice) -> bool {
        if (!players[pid].active || players[pid].finished) return false;
        for (auto& pc : players[pid].pieces) if (canMovePiece(pc, dice)) return true;
        return false;
        };
    auto playerAllPiecesAtWin = [&](int pid) -> bool {
        if (!players[pid].active) return false;
        for (auto& pc : players[pid].pieces) {
            sf::Vector2i c = pieceCell(pc);
            if (!sameCell(c, WIN_CELL[pid])) return false;
        }
        return true;
        };

    // Turn/dice/menu/flags
    enum State { MENU, INSTR, GAME, OVER } state = MENU;
    int currentPlayer = 0;
    int dice = 0;
    bool awaitingPieceChoice = false;
    int lastRolledButPassedPlayer = -1;
    std::vector<int> ranking;
    const char* NAMES[4] = { "Red","Blue","Yellow","Green" };

    // Center die
    sf::RectangleShape dieRect(sf::Vector2f(64.f, 64.f));
    dieRect.setOrigin(32.f, 32.f);
    dieRect.setPosition((float)W / 2.f, (float)H / 2.f);
    dieRect.setFillColor(sf::Color(250, 250, 250));
    dieRect.setOutlineColor(BLACK); dieRect.setOutlineThickness(2.f);

    bool diceRolling = false;
    float diceRollElapsed = 0.f;
    const float diceRollAnimationDuration = 0.9f;
    int diceAnimFace = 1;

    // Menu state
    int configuredPlayers = 4;

    // Pre-roll start overlay flags (3-second)
    bool showStartPrompt = false;
    float startPromptElapsed = 0.f;
    const float startPromptDuration = 3.f;

    // Dragging variables
    bool dragging = false;
    Piece* draggedPiece = nullptr;
    sf::Vector2f dragOffset(0.f, 0.f);
    sf::Vector2f dragOriginalPos(0.f, 0.f);

    // Menu buttons (for clickable menu)
    sf::RectangleShape btnStart(sf::Vector2f(260.f, 48.f));
    btnStart.setFillColor(sf::Color(255, 255, 255)); btnStart.setOutlineColor(BLACK); btnStart.setOutlineThickness(2.f);
    btnStart.setPosition((float)W / 2.f - 130.f, 140.f);
    sf::RectangleShape btnInstr = btnStart; btnInstr.setPosition((float)W / 2.f - 130.f, 200.f);
    sf::RectangleShape btnExit = btnStart; btnExit.setPosition((float)W / 2.f - 130.f, 260.f);

    // Player count buttons (clickable) - spaced to avoid overlap
    sf::RectangleShape btn2(sf::Vector2f(60.f, 36.f)), btn3 = btn2, btn4 = btn2;
    btn2.setPosition((float)W / 2.f - 140.f, 330.f);
    btn3.setPosition((float)W / 2.f - 20.f, 330.f);
    btn4.setPosition((float)W / 2.f + 100.f, 330.f);
    btn2.setFillColor(sf::Color(245, 245, 245)); btn3.setFillColor(sf::Color(245, 245, 245)); btn4.setFillColor(sf::Color(245, 245, 245));
    btn2.setOutlineColor(BLACK); btn3.setOutlineColor(BLACK); btn4.setOutlineColor(BLACK);
    btn2.setOutlineThickness(2.f); btn3.setOutlineThickness(2.f); btn4.setOutlineThickness(2.f);

    // Positions of color boxes (same layout as drawn) so we can detect clicks
    sf::FloatRect colorBoxes[4];
    for (int i = 0; i < 4; ++i) {
        float x = (float)W / 2.f - 80.f + i * 40.f;
        float y = 400.f;
        colorBoxes[i] = sf::FloatRect(x, y, 28.f, 28.f);
    }

    // Instruction back button
    sf::RectangleShape btnBack(sf::Vector2f(160.f, 40.f));
    btnBack.setFillColor(sf::Color(255, 255, 255)); btnBack.setOutlineColor(BLACK); btnBack.setOutlineThickness(2.f);
    btnBack.setPosition(40.f, 260.f);

    sf::Clock clock;
    while (window.isOpen()) {
        sf::Time dt = clock.restart();
        float dtf = dt.asSeconds();

        sf::Event event;
        while (window.pollEvent(event)) {
            if (event.type == sf::Event::Closed) window.close();

            // Resize -> update view viewport and apply view to window
            if (event.type == sf::Event::Resized) {
                updateViewForWindow(window, view);
                window.setView(view);
            }

            // Convert mouse coords using mapPixelToCoords with the current view
            if (state == MENU) {
                if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                    sf::Vector2f mp = window.mapPixelToCoords(sf::Vector2i(event.mouseButton.x, event.mouseButton.y), view);

                    // Player count clicks
                    if (btn2.getGlobalBounds().contains(mp)) configuredPlayers = 2;
                    else if (btn3.getGlobalBounds().contains(mp)) configuredPlayers = 3;
                    else if (btn4.getGlobalBounds().contains(mp)) configuredPlayers = 4;

                    // Color toggle boxes clickable
                    for (int i = 0; i < 4; ++i) {
                        if (colorBoxes[i].contains(mp)) {
                            players[i].active = !players[i].active;
                        }
                    }

                    if (btnStart.getGlobalBounds().contains(mp)) {
                        // Start: align active players count with configuredPlayers
                        int activeCount = 0;
                        for (int i = 0; i < 4; ++i) if (players[i].active) ++activeCount;
                        if (activeCount < configuredPlayers) {
                            for (int i = 0; i < 4 && activeCount < configuredPlayers; ++i) if (!players[i].active) { players[i].active = true; ++activeCount; }
                        }
                        if (activeCount > configuredPlayers) {
                            for (int i = 3; i >= 0 && activeCount > configuredPlayers; --i) if (players[i].active) { players[i].active = false; --activeCount; }
                        }
                        // Reset pieces and state
                        ranking.clear();
                        for (int p = 0; p < 4; ++p) {
                            players[p].finished = false;
                            for (int i = 0; i < 4; ++i) { players[p].pieces[i].pathIndex = -1; players[p].pieces[i].atHome = true; players[p].pieces[i].shape.setPosition(players[p].pieces[i].homePos); }
                        }
                        // Choose first active player as current
                        for (int i = 0; i < 4; ++i) if (players[i].active) { currentPlayer = i; break; }
                        dice = 0; awaitingPieceChoice = false; lastRolledButPassedPlayer = -1;
                        activeMoves.clear();
                        showStartPrompt = true; startPromptElapsed = 0.f;
                        state = GAME;
                    }
                    else if (btnInstr.getGlobalBounds().contains(mp)) {
                        state = INSTR;
                    }
                    else if (btnExit.getGlobalBounds().contains(mp)) {
                        window.close();
                    }
                }
                if (event.type == sf::Event::KeyPressed) {
                    if (event.key.code == sf::Keyboard::S) {
                        // mimic start button keyboard behavior
                        int activeCount = 0;
                        for (int i = 0; i < 4; ++i) if (players[i].active) ++activeCount;
                        if (activeCount < configuredPlayers) {
                            for (int i = 0; i < 4 && activeCount < configuredPlayers; ++i) if (!players[i].active) { players[i].active = true; ++activeCount; }
                        }
                        if (activeCount > configuredPlayers) {
                            for (int i = 3; i >= 0 && activeCount > configuredPlayers; --i) if (players[i].active) { players[i].active = false; --activeCount; }
                        }
                        ranking.clear();
                        for (int p = 0; p < 4; ++p) {
                            players[p].finished = false;
                            for (int i = 0; i < 4; ++i) { players[p].pieces[i].pathIndex = -1; players[p].pieces[i].atHome = true; players[p].pieces[i].shape.setPosition(players[p].pieces[i].homePos); }
                        }
                        for (int i = 0; i < 4; ++i) if (players[i].active) { currentPlayer = i; break; }
                        dice = 0; awaitingPieceChoice = false; lastRolledButPassedPlayer = -1;
                        activeMoves.clear();
                        showStartPrompt = true; startPromptElapsed = 0.f;
                        state = GAME;
                    }
                    else if (event.key.code == sf::Keyboard::I) state = INSTR;
                    else if (event.key.code == sf::Keyboard::E) window.close();
                }
            }
            else if (state == INSTR) {
                // handle mouse click on Back button
                if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                    sf::Vector2f mp = window.mapPixelToCoords(sf::Vector2i(event.mouseButton.x, event.mouseButton.y), view);
                    if (btnBack.getGlobalBounds().contains(mp)) {
                        state = MENU;
                    }
                }
                if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::B) state = MENU;
            }
            else if (state == GAME) {
                // Mouse press: picking up piece or clicking die
                if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                    sf::Vector2f mp = window.mapPixelToCoords(sf::Vector2i(event.mouseButton.x, event.mouseButton.y), view);

                    // if clicking die and allowed
                    if (dieRect.getGlobalBounds().contains(mp) && !diceRolling && !awaitingPieceChoice && !animationsInProgress() && !showStartPrompt) {
                        diceRolling = true; diceRollElapsed = 0.f; diceAnimFace = 1 + (std::rand() % 6);
                    }
                    else {
                        // attempt to pick up a piece (iterate top-to-bottom draw order roughly last players first)
                        bool picked = false;
                        for (int p = 3; p >= 0 && !picked; --p) {
                            for (int i = (int)players[p].pieces.size() - 1; i >= 0 && !picked; --i) {
                                Piece& pc = players[p].pieces[i];
                                if (!pc.atHome && pc.pathIndex < 0) continue;
                                sf::FloatRect bounds = pc.shape.getGlobalBounds();
                                if (bounds.contains(mp)) {
                                    // start dragging
                                    dragging = true; draggedPiece = &pc;
                                    dragOriginalPos = pc.shape.getPosition();
                                    dragOffset = mp - pc.shape.getPosition();
                                    picked = true;
                                }
                            }
                        }
                    }
                }

                // Mouse released: drop piece (attempt move) or stop dragging
                if (event.type == sf::Event::MouseButtonReleased && event.mouseButton.button == sf::Mouse::Left) {
                    sf::Vector2f mp = window.mapPixelToCoords(sf::Vector2i(event.mouseButton.x, event.mouseButton.y), view);
                    if (dragging && draggedPiece != nullptr) {
                        if (awaitingPieceChoice && draggedPiece->playerIndex == currentPlayer && canMovePiece(*draggedPiece, dice)) {
                            // Schedule move as if chosen
                            auto [waypoints, dest] = computeMoveWaypointsAndDest(*draggedPiece, dice);
                            if (waypoints.size() >= 2) {
                                MoveAnim m; m.piece = draggedPiece; m.waypoints = std::move(waypoints); m.cur = 0; m.segElapsed = 0.f;
                                m.segDuration = 0.12f; m.finalPathIndex = dest; m.diceUsed = dice;
                                activeMoves.push_back(std::move(m));
                                awaitingPieceChoice = false; lastRolledButPassedPlayer = -1; dice = 0;
                            }
                            else {
                                // invalid schedule (snap back)
                                draggedPiece->shape.setPosition(dragOriginalPos);
                            }
                        }
                        else {
                            // not allowed to move -> snap back
                            draggedPiece->shape.setPosition(dragOriginalPos);
                        }
                        dragging = false; draggedPiece = nullptr;
                    }
                }

                // Mouse moved: update dragged piece position
                if (event.type == sf::Event::MouseMoved) {
                    if (dragging && draggedPiece) {
                        sf::Vector2f mp = window.mapPixelToCoords(sf::Vector2i(event.mouseMove.x, event.mouseMove.y), view);
                        draggedPiece->shape.setPosition(mp - dragOffset);
                    }
                }

                // Keyboard roll & number-selection fallback
                if (event.type == sf::Event::KeyPressed) {
                    if (!diceRolling && !awaitingPieceChoice && !animationsInProgress() && !showStartPrompt && event.key.code == sf::Keyboard::Space) {
                        diceRolling = true; diceRollElapsed = 0.f; diceAnimFace = 1 + (std::rand() % 6);
                    }
                    // numeric choices
                    if (awaitingPieceChoice && (event.key.code == sf::Keyboard::Num1 || event.key.code == sf::Keyboard::Num2 ||
                        event.key.code == sf::Keyboard::Num3 || event.key.code == sf::Keyboard::Num4)) {
                        int chosen = -1;
                        if (event.key.code == sf::Keyboard::Num1) chosen = 0;
                        if (event.key.code == sf::Keyboard::Num2) chosen = 1;
                        if (event.key.code == sf::Keyboard::Num3) chosen = 2;
                        if (event.key.code == sf::Keyboard::Num4) chosen = 3;
                        if (chosen != -1) {
                            Piece& pc = players[currentPlayer].pieces[chosen];
                            if (canMovePiece(pc, dice)) {
                                auto [waypoints, dest] = computeMoveWaypointsAndDest(pc, dice);
                                if (waypoints.size() >= 2) {
                                    MoveAnim m; m.piece = &pc; m.waypoints = std::move(waypoints); m.cur = 0; m.segElapsed = 0.f;
                                    m.segDuration = 0.12f; m.finalPathIndex = dest; m.diceUsed = dice;
                                    activeMoves.push_back(std::move(m));
                                    awaitingPieceChoice = false; lastRolledButPassedPlayer = -1; dice = 0;
                                }
                            }
                        }
                    }
                }
            }
            else if (state == OVER) {
                if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::M) state = MENU;
            }
        } // end event loop

        // ---------------- Update ----------------
        updateViewForWindow(window, view);
        window.setView(view);

        if (state == GAME && showStartPrompt) {
            startPromptElapsed += dtf;
            if (startPromptElapsed >= startPromptDuration) showStartPrompt = false;
        }

        if (diceRolling) {
            diceRollElapsed += dtf;
            if (diceRollElapsed < diceRollAnimationDuration) {
                diceAnimFace = 1 + (std::rand() % 6);
            }
            else {
                diceRolling = false;
                dice = 1 + (std::rand() % 6);
                // Ensure current player is active
                if (!players[currentPlayer].active || players[currentPlayer].finished) {
                    int next = currentPlayer; int tries = 0;
                    do { next = (next + 1) % 4; ++tries; } while (tries < 4 && (!players[next].active || players[next].finished));
                    currentPlayer = next % 4;
                }
                if (playerHasAnyMove(currentPlayer, dice)) {
                    awaitingPieceChoice = true; lastRolledButPassedPlayer = -1;
                }
                else {
                    lastRolledButPassedPlayer = currentPlayer;
                    // pass turn
                    int next = currentPlayer; int tries = 0;
                    do { next = (next + 1) % 4; ++tries; } while (tries < 4 && (!players[next].active || players[next].finished));
                    currentPlayer = next % 4;
                }
            }
        }

        // Update move animations
        if (!activeMoves.empty()) {
            for (size_t i = 0; i < activeMoves.size();) {
                MoveAnim& m = activeMoves[i];
                if (!m.piece) { activeMoves.erase(activeMoves.begin() + i); continue; }
                if (m.cur + 1 >= m.waypoints.size()) {
                    // finalize
                    m.piece->shape.setPosition(m.waypoints.back());
                    m.piece->pathIndex = m.finalPathIndex;
                    m.piece->atHome = (m.finalPathIndex < 0);
                    // capture check
                    sf::Vector2i finalCell = pieceCell(*m.piece);
                    bool captured = false;
                    if (finalCell.x >= 0) captured = captureAt(m.piece->playerIndex, finalCell);
                    int mover = m.piece->playerIndex;
                    // If player finished, update ranking
                    if (playerAllPiecesAtWin(mover) && !players[mover].finished) {
                        players[mover].finished = true; ranking.push_back(mover);
                    }
                    // extra turn if rolled 6 or captured
                    bool extraTurn = (m.diceUsed == 6) || captured;
                    activeMoves.erase(activeMoves.begin() + i);
                    if (!activeMoves.empty()) {
                        // wait for remaining animations before updating turn
                    }
                    else {
                        if (!extraTurn) {
                            int next = currentPlayer; int tries = 0;
                            do { next = (next + 1) % 4; ++tries; } while (tries < 4 && (!players[next].active || players[next].finished));
                            currentPlayer = next % 4;
                        }
                        else {
                            // same player remains current
                        }
                        dice = 0; awaitingPieceChoice = false; lastRolledButPassedPlayer = -1;
                        int activeCount = 0, notFinished = 0, lastPid = -1;
                        for (int p = 0; p < 4; ++p) if (players[p].active) { ++activeCount; if (!players[p].finished) { ++notFinished; lastPid = p; } }
                        if (notFinished == 1 && (int)ranking.size() < activeCount) {
                            bool already = std::find(ranking.begin(), ranking.end(), lastPid) != ranking.end();
                            if (!already) ranking.push_back(lastPid), players[lastPid].finished = true;
                        }
                        if ((int)ranking.size() == activeCount) state = OVER;
                    }
                    continue;
                }
                // update motion
                m.segElapsed += dtf;
                float t = std::min(1.f, m.segElapsed / m.segDuration);
                sf::Vector2f a = m.waypoints[m.cur], b = m.waypoints[m.cur + 1];
                sf::Vector2f pos = a + (b - a) * t;
                m.piece->shape.setPosition(pos);
                if (t >= 1.f - 1e-6f) { m.cur++; m.segElapsed = 0.f; }
                ++i;
            }
        }

        // ---------------- Draw ----------------
        // Clear with darker letterbox background to reduce eye strain
        window.clear(LETTERBOX_BG);

        // draw board and UI in logical (view) coordinates
        window.setView(view);

        if (state == MENU) {
            // bg
            sf::RectangleShape bg(sf::Vector2f((float)W, (float)H)); bg.setFillColor(sf::Color(230, 245, 255)); window.draw(bg);
            sf::RectangleShape panel(sf::RectangleShape(sf::Vector2f((float)W, (float)H / 3.f))); panel.setFillColor(sf::Color(200, 230, 255)); panel.setPosition(0, 20); window.draw(panel);

            // Title
            if (fontOK) {
                sf::Text shadow = titleText; shadow.setString("LUDO"); shadow.setCharacterSize(64);
                shadow.setFillColor(sf::Color(0, 0, 0, 40)); shadow.setPosition((float)W / 2.f - 110.f + 4.f, 40.f + 4.f); window.draw(shadow);
                titleText.setString("LUDO"); titleText.setCharacterSize(64); titleText.setFillColor(sf::Color(30, 30, 30));
                titleText.setPosition((float)W / 2.f - 110.f, 40.f); window.draw(titleText);

                // Buttons
                window.draw(btnStart); window.draw(btnInstr); window.draw(btnExit);
                sf::Text stext; stext.setFont(font); stext.setCharacterSize(22); stext.setFillColor(BLACK);
                stext.setString("S: Start Game"); stext.setPosition(btnStart.getPosition().x + 60.f, btnStart.getPosition().y + 8.f); window.draw(stext);
                stext.setString("I: Instructions"); stext.setPosition(btnInstr.getPosition().x + 60.f, btnInstr.getPosition().y + 8.f); window.draw(stext);
                stext.setString("E: Exit"); stext.setPosition(btnExit.getPosition().x + 110.f, btnExit.getPosition().y + 8.f); window.draw(stext);

                // Player count buttons - show darker fill when selected
                sf::Color selFill(200, 220, 255);
                btn2.setFillColor(configuredPlayers == 2 ? selFill : sf::Color(245, 245, 245));
                btn3.setFillColor(configuredPlayers == 3 ? selFill : sf::Color(245, 245, 245));
                btn4.setFillColor(configuredPlayers == 4 ? selFill : sf::Color(245, 245, 245));
                window.draw(btn2); window.draw(btn3); window.draw(btn4);
                sf::Text pc; pc.setFont(font); pc.setCharacterSize(16); pc.setFillColor(BLACK);
                pc.setString("2"); pc.setPosition(btn2.getPosition().x + 22.f, btn2.getPosition().y + 6.f); window.draw(pc);
                pc.setString("3"); pc.setPosition(btn3.getPosition().x + 22.f, btn3.getPosition().y + 6.f); window.draw(pc);
                pc.setString("4"); pc.setPosition(btn4.getPosition().x + 22.f, btn4.getPosition().y + 6.f); window.draw(pc);

                // Move "Players (click):" to the left side so it doesn't overlap number buttons
                sf::Text cfg; cfg.setFont(font); cfg.setCharacterSize(18); cfg.setFillColor(BLACK);
                cfg.setString("Players (click):"); cfg.setPosition(40.f, 336.f); window.draw(cfg);

                // Draw small color boxes showing active state (clickable)
                for (int i = 0; i < 4; ++i) {
                    sf::RectangleShape colorBox(sf::Vector2f(28.f, 28.f));
                    colorBox.setFillColor(players[i].active ? players[i].color : sf::Color(220, 220, 220));
                    colorBox.setOutlineColor(BLACK); colorBox.setOutlineThickness(2.f);
                    float x = (float)W / 2.f - 80.f + i * 40.f;
                    float y = 400.f;
                    colorBox.setPosition(x, y);
                    colorBoxes[i] = sf::FloatRect(x, y, 28.f, 28.f); // update for click detection
                    window.draw(colorBox);
                    sf::Text lbl; lbl.setFont(font); lbl.setCharacterSize(12); lbl.setFillColor(BLACK);
                    lbl.setString(NAMES[i]); lbl.setPosition(x - 2.f, y + 32.f); window.draw(lbl);
                }

                // Updated instructions in menu (left-aligned)
                sf::Text hint; hint.setFont(font); hint.setCharacterSize(14); hint.setFillColor(BLACK);
                hint.setString("Mouse: click Start / Instructions / Exit\nClick 2/3/4 to choose player count (selected button lights up)\nClick color boxes to enable/disable colors\nUse drag & drop in-game to move tokens, or press 1-4 to select.\nPress S to start. I=Instructions, E=Exit.");
                hint.setPosition(20.f, H - 120.f); window.draw(hint);
            }
        }
        else if (state == INSTR) {
            // Make instructions area whole white (covering the logical view)
            sf::RectangleShape instrPanel(sf::Vector2f((float)W, (float)H));
            instrPanel.setPosition(0.f, 0.f);
            instrPanel.setFillColor(sf::Color(255, 255, 255));
            window.draw(instrPanel);

            if (fontOK) {
                sf::Text instr; instr.setFont(font); instr.setCharacterSize(16); instr.setFillColor(BLACK);
                instr.setString(
                    "Controls & Tips:\n\n"
                    "- Use the mouse in the menu: click the player-count buttons (2/3/4), click color boxes to toggle colors, then Start.\n\n"
                    "- During the game: click the die (or press Space) to roll. If you have a legal move, drag a token to play it or press 1-4.\n\n"
                    "- You get an extra roll on rolling a 6 or when you capture an opponent piece.\n\n"
                    "- If only one player remains active, they are ranked last automatically.\n\n"
                    "- You can return to the menu by clicking the Back button below or pressing B.\n");
                instr.setPosition(40.f, 56.f); window.draw(instr);

                // Draw Back button and label (clickable)
                window.draw(btnBack);
                sf::Text backLabel; backLabel.setFont(font); backLabel.setCharacterSize(16); backLabel.setFillColor(BLACK);
                backLabel.setString("Back (B / Click)");
                backLabel.setPosition(btnBack.getPosition().x + 14.f, btnBack.getPosition().y + 10.f);
                window.draw(backLabel);
            }
        }
        else if (state == GAME || state == OVER) {
            // Grid
            sf::RectangleShape r(sf::Vector2f((float)cellSize, (float)cellSize));
            for (int x = 0; x < boardSize; ++x) for (int y = 0; y < boardSize; ++y) {
                r.setPosition(cellTopLeft(x, y, cellSize));
                r.setFillColor(WHITE); r.setOutlineColor(BLACK); r.setOutlineThickness(1); window.draw(r);
            }

            // Quadrants and cross track
            for (int x = 0; x < 6; ++x) for (int y = 0; y < 6; ++y) { r.setPosition(cellTopLeft(x, y, cellSize)); r.setFillColor(RED); window.draw(r); }
            for (int x = 1; x < 5; ++x) for (int y = 1; y < 5; ++y) { r.setPosition(cellTopLeft(x, y, cellSize)); r.setFillColor(GRAY); window.draw(r); }
            for (int x = 2; x < 4; ++x) for (int y = 2; y < 4; ++y) { r.setPosition(cellTopLeft(x, y, cellSize)); r.setFillColor(RED); window.draw(r); }

            for (int x = boardSize - 6; x < boardSize; ++x) for (int y = 0; y < 6; ++y) { r.setPosition(cellTopLeft(x, y, cellSize)); r.setFillColor(BLUE); window.draw(r); }
            for (int x = boardSize - 5; x < boardSize - 1; ++x) for (int y = 1; y < 5; ++y) { r.setPosition(cellTopLeft(x, y, cellSize)); r.setFillColor(GRAY); window.draw(r); }
            for (int x = boardSize - 4; x < boardSize - 2; ++x) for (int y = 2; y < 4; ++y) { r.setPosition(cellTopLeft(x, y, cellSize)); r.setFillColor(BLUE); window.draw(r); }

            for (int x = 0; x < 6; ++x) for (int y = boardSize - 6; y < boardSize; ++y) { r.setPosition(cellTopLeft(x, y, cellSize)); r.setFillColor(GREEN); window.draw(r); }
            for (int x = 1; x < 5; ++x) for (int y = boardSize - 5; y < boardSize - 1; ++y) { r.setPosition(cellTopLeft(x, y, cellSize)); r.setFillColor(GRAY); window.draw(r); }
            for (int x = 2; x < 4; ++x) for (int y = boardSize - 4; y < boardSize - 2; ++y) { r.setPosition(cellTopLeft(x, y, cellSize)); r.setFillColor(GREEN); window.draw(r); }

            for (int x = boardSize - 6; x < boardSize; ++x) for (int y = boardSize - 6; y < boardSize; ++y) { r.setPosition(cellTopLeft(x, y, cellSize)); r.setFillColor(YELLOW); window.draw(r); }
            for (int x = boardSize - 5; x < boardSize - 1; ++x) for (int y = boardSize - 5; y < boardSize - 1; ++y) { r.setPosition(cellTopLeft(x, y, cellSize)); r.setFillColor(GRAY); window.draw(r); }
            for (int x = boardSize - 4; x < boardSize - 2; ++x) for (int y = boardSize - 4; y < boardSize - 2; ++y) { r.setPosition(cellTopLeft(x, y, cellSize)); r.setFillColor(YELLOW); window.draw(r); }

            for (int x = 6; x <= 8; ++x) for (int y = 0; y < boardSize; ++y) { r.setPosition(cellTopLeft(x, y, cellSize)); r.setFillColor(GRAY); r.setOutlineColor(BLACK); r.setOutlineThickness(1); window.draw(r); }
            for (int y = 6; y <= 8; ++y) for (int x = 0; x < boardSize; ++x) { r.setPosition(cellTopLeft(x, y, cellSize)); r.setFillColor(GRAY); r.setOutlineColor(BLACK); r.setOutlineThickness(1); window.draw(r); }

            // Home lanes
            for (auto c : HOME_RED) { r.setPosition(cellTopLeft(c.x, c.y, cellSize)); r.setFillColor(RED); window.draw(r); }
            for (auto c : HOME_BLUE) { r.setPosition(cellTopLeft(c.x, c.y, cellSize)); r.setFillColor(BLUE); window.draw(r); }
            for (auto c : HOME_YEL) { r.setPosition(cellTopLeft(c.x, c.y, cellSize)); r.setFillColor(YELLOW); window.draw(r); }
            for (auto c : HOME_GREEN) { r.setPosition(cellTopLeft(c.x, c.y, cellSize)); r.setFillColor(GREEN); window.draw(r); }

            // Safe cells (slightly darker pink border)
            for (auto s : SAFE_CELLS) {
                r.setPosition(cellTopLeft(s.x, s.y, cellSize));
                r.setFillColor(WHITE); r.setOutlineColor(PINK_SAFE); r.setOutlineThickness(1);
                window.draw(r);
            }

            // Center triangles
            r.setFillColor(WHITE); r.setOutlineColor(BLACK); r.setOutlineThickness(2);
            for (int x = 6; x < 9; ++x) for (int y = 6; y < 9; ++y) { r.setPosition(cellTopLeft(x, y, cellSize)); window.draw(r); }
            sf::ConvexShape tri; tri.setPointCount(3);
            tri.setPoint(0, sf::Vector2f(cellSize * 7.5f, cellSize * 7.5f));
            tri.setPoint(1, sf::Vector2f(cellSize * 6.f, cellSize * 6.f));
            tri.setPoint(2, sf::Vector2f(cellSize * 6.f, cellSize * 9.f)); tri.setFillColor(RED); window.draw(tri);
            tri.setPoint(0, sf::Vector2f(cellSize * 7.5f, cellSize * 7.5f)); tri.setPoint(1, sf::Vector2f(cellSize * 6.f, cellSize * 6.f)); tri.setPoint(2, sf::Vector2f(cellSize * 9.f, cellSize * 6.f)); tri.setFillColor(BLUE); window.draw(tri);
            tri.setPoint(0, sf::Vector2f(cellSize * 7.5f, cellSize * 7.5f)); tri.setPoint(1, sf::Vector2f(cellSize * 6.f, cellSize * 9.f)); tri.setPoint(2, sf::Vector2f(cellSize * 9.f, cellSize * 9.f)); tri.setFillColor(GREEN); window.draw(tri);
            tri.setPoint(0, sf::Vector2f(cellSize * 7.5f, cellSize * 7.5f)); tri.setPoint(1, sf::Vector2f(cellSize * 9.f, cellSize * 6.f)); tri.setPoint(2, sf::Vector2f(cellSize * 9.f, cellSize * 9.f)); tri.setFillColor(YELLOW); window.draw(tri);

            // Home outlines
            for (auto& h : homes) {
                homeCircle.setPosition(h.pos); homeCircle.setFillColor(WHITE); homeCircle.setOutlineColor(h.col); homeCircle.setOutlineThickness(4);
                window.draw(homeCircle);
            }

            // Pieces
            for (int p = 0; p < 4; ++p) for (auto& pc : players[p].pieces) {
                if (pc.atHome || pc.pathIndex >= 0) {
                    window.draw(pc.shape);
                    if (fontOK) {
                        pieceNumText.setString(std::to_string(pc.number));
                        auto pos = pc.shape.getPosition(); float rads = pc.shape.getRadius();
                        pieceNumText.setPosition(pos.x + rads - 8, pos.y + rads - 14); window.draw(pieceNumText);
                    }
                }
            }

            // Corner boxes + black dot for current player
            const float cornerSize = 28.f;
            sf::RectangleShape corner(sf::Vector2f(cornerSize, cornerSize)); corner.setFillColor(WHITE); corner.setOutlineThickness(2.f);

            // Top-left (Red)
            corner.setPosition(8.f, 8.f); corner.setOutlineColor(players[0].color); window.draw(corner);
            if (players[0].active) {
                if (currentPlayer == 0 && !animationsInProgress() && !showStartPrompt) { sf::CircleShape dot(6.f); dot.setFillColor(BLACK); dot.setPosition(8.f + 6.f, 8.f + 6.f); window.draw(dot); }
                if (players[0].finished) { sf::CircleShape chk(6.f); chk.setFillColor(sf::Color(0, 200, 0)); chk.setPosition(8.f + 6.f, 8.f + 6.f); window.draw(chk); }
                if (lastRolledButPassedPlayer == 0) {
                    sf::Vertex line1[] = { sf::Vertex({8.f + 4.f,8.f + 4.f},BLACK), sf::Vertex({8.f + 24.f,8.f + 24.f},BLACK) }; window.draw(line1, 2, sf::Lines);
                    sf::Vertex line2[] = { sf::Vertex({8.f + 24.f,8.f + 4.f},BLACK), sf::Vertex({8.f + 4.f,8.f + 24.f},BLACK) }; window.draw(line2, 2, sf::Lines);
                }
            }

            // Top-right (Blue)
            corner.setPosition(W - cornerSize - 8.f, 8.f); corner.setOutlineColor(players[1].color); window.draw(corner);
            if (players[1].active) {
                if (currentPlayer == 1 && !animationsInProgress() && !showStartPrompt) { sf::CircleShape dot(6.f); dot.setFillColor(BLACK); dot.setPosition(W - cornerSize - 8.f + 6.f, 8.f + 6.f); window.draw(dot); }
                if (players[1].finished) { sf::CircleShape chk(6.f); chk.setFillColor(sf::Color(0, 200, 0)); chk.setPosition(W - cornerSize - 8.f + 6.f, 8.f + 6.f); window.draw(chk); }
                if (lastRolledButPassedPlayer == 1) {
                    sf::Vertex l1[] = { sf::Vertex({W - cornerSize - 8.f + 4.f,8.f + 4.f},BLACK), sf::Vertex({W - cornerSize - 8.f + 24.f,8.f + 24.f},BLACK) }; window.draw(l1, 2, sf::Lines);
                    sf::Vertex l2[] = { sf::Vertex({W - cornerSize - 8.f + 24.f,8.f + 4.f},BLACK), sf::Vertex({W - cornerSize - 8.f + 4.f,8.f + 24.f},BLACK) }; window.draw(l2, 2, sf::Lines);
                }
            }

            // Bottom-left (Green)
            corner.setPosition(8.f, H - cornerSize - 8.f); corner.setOutlineColor(players[3].color); window.draw(corner);
            if (players[3].active) {
                if (currentPlayer == 3 && !animationsInProgress() && !showStartPrompt) { sf::CircleShape dot(6.f); dot.setFillColor(BLACK); dot.setPosition(8.f + 6.f, H - cornerSize - 8.f + 6.f); window.draw(dot); }
                if (players[3].finished) { sf::CircleShape chk(6.f); chk.setFillColor(sf::Color(0, 200, 0)); chk.setPosition(8.f + 6.f, H - cornerSize - 8.f + 6.f); window.draw(chk); }
                if (lastRolledButPassedPlayer == 3) {
                    sf::Vertex l1[] = { sf::Vertex({8.f + 4.f,H - cornerSize - 8.f + 4.f},BLACK), sf::Vertex({8.f + 24.f,H - cornerSize - 8.f + 24.f},BLACK) }; window.draw(l1, 2, sf::Lines);
                    sf::Vertex l2[] = { sf::Vertex({8.f + 24.f,H - cornerSize - 8.f + 4.f},BLACK), sf::Vertex({8.f + 4.f,H - cornerSize - 8.f + 24.f},BLACK) }; window.draw(l2, 2, sf::Lines);
                }
            }

            // Bottom-right (Yellow)
            corner.setPosition(W - cornerSize - 8.f, H - cornerSize - 8.f); corner.setOutlineColor(players[2].color); window.draw(corner);
            if (players[2].active) {
                if (currentPlayer == 2 && !animationsInProgress() && !showStartPrompt) { sf::CircleShape dot(6.f); dot.setFillColor(BLACK); dot.setPosition(W - cornerSize - 8.f + 6.f, H - cornerSize - 8.f + 6.f); window.draw(dot); }
                if (players[2].finished) { sf::CircleShape chk(6.f); chk.setFillColor(sf::Color(0, 200, 0)); chk.setPosition(W - cornerSize - 8.f + 6.f, H - cornerSize - 8.f + 6.f); window.draw(chk); }
                if (lastRolledButPassedPlayer == 2) {
                    sf::Vertex l1[] = { sf::Vertex({W - cornerSize - 8.f + 4.f,H - cornerSize - 8.f + 4.f},BLACK), sf::Vertex({W - cornerSize - 8.f + 24.f,H - cornerSize - 8.f + 24.f},BLACK) }; window.draw(l1, 2, sf::Lines);
                    sf::Vertex l2[] = { sf::Vertex({W - cornerSize - 8.f + 24.f,H - cornerSize - 8.f + 4.f},BLACK), sf::Vertex({W - cornerSize - 8.f + 4.f,H - cornerSize - 8.f + 24.f},BLACK) }; window.draw(l2, 2, sf::Lines);
                }
            }

            // Center die and face
            window.draw(dieRect);
            int face = diceRolling ? diceAnimFace : (dice > 0 ? dice : 0);
            if (face > 0 && fontOK) {
                diceText.setString(std::to_string(face));
                diceText.setPosition((float)W / 2.f - 10.f, (float)H / 2.f - 18.f);
                window.draw(diceText);
            }

            // Small hint near center-top when awaiting piece choice
            if (awaitingPieceChoice && fontOK) {
                sf::Text small; small.setFont(font); small.setCharacterSize(14); small.setFillColor(BLACK);
                small.setString("Pick a piece (drag or press 1-4)");
                small.setPosition((float)W / 2.f - 90.f, 12.f);
                window.draw(small);
            }

            // Pre-roll start overlay (3-second big box)
            if (showStartPrompt && fontOK) {
                sf::RectangleShape box(sf::Vector2f(520.f, 160.f)); box.setFillColor(sf::Color(255, 255, 255, 230)); box.setOutlineColor(BLACK); box.setOutlineThickness(3.f);
                box.setPosition((float)W / 2.f - 260.f, (float)H / 2.f - 80.f); window.draw(box);
                sf::Text big; big.setFont(font); big.setCharacterSize(28); big.setFillColor(BLACK);
                big.setString("Press Space or Click Dice to Roll");
                big.setPosition((float)W / 2.f - 220.f, (float)H / 2.f - 16.f); window.draw(big);
            }

            // Game over overlay
            if (state == OVER && fontOK) {
                sf::RectangleShape overlay(sf::Vector2f(420.f, 260.f)); overlay.setFillColor(sf::Color(250, 250, 250, 230)); overlay.setOutlineColor(BLACK); overlay.setOutlineThickness(2.f);
                overlay.setPosition((float)W / 2.f - 210.f, (float)H / 2.f - 130.f); window.draw(overlay);
                sf::Text over; over.setFont(font); over.setCharacterSize(24); over.setFillColor(BLACK); over.setString("GAME OVER - Rankings");
                over.setPosition((float)W / 2.f - 160.f, (float)H / 2.f - 100.f); window.draw(over);
                for (size_t i = 0; i < ranking.size(); ++i) {
                    sf::Text line; line.setFont(font); line.setCharacterSize(18); line.setFillColor(BLACK);
                    std::string suffix; if (i == 0) suffix = " (1st)"; else if (i == 1) suffix = " (2nd)"; else if (i == 2) suffix = " (3rd)"; else suffix = " (4th)";
                    line.setString(std::to_string(i + 1) + ". " + NAMES[ranking[i]] + suffix); line.setPosition((float)W / 2.f - 140.f, (float)H / 2.f - 40.f + i * 34.f); window.draw(line);
                }
                sf::Text back; back.setFont(font); back.setCharacterSize(14); back.setFillColor(BLACK); back.setString("M: Main Menu"); back.setPosition((float)W / 2.f - 40.f, (float)H / 2.f + 90.f); window.draw(back);
            }
        }

        window.display();
    } // end main loop

    return 0;
}