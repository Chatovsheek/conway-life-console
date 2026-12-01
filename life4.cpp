// Игра «Жизнь» (Conway's Game of Life) для консоли Windows.
// Сборка: см. README.md (исходник должен быть в кодировке UTF-8).

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>

// ---------- Параметры ----------
constexpr int WIDTH = 40;
constexpr int HEIGHT = 20;
constexpr int CELLS = WIDTH * HEIGHT;

constexpr int SCREEN_W = WIDTH * 2 + 4;  // каждая клетка занимает 2 символа
constexpr int SCREEN_H = HEIGHT + 9;

constexpr WORD ATTR_ALIVE = FOREGROUND_GREEN | FOREGROUND_INTENSITY;
constexpr WORD ATTR_DEAD = FOREGROUND_INTENSITY;  // тёмно-серый
constexpr WORD ATTR_TEXT = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE;
constexpr WORD ATTR_WARN = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY;
constexpr WORD ATTR_CURSOR_BG = BACKGROUND_BLUE | BACKGROUND_INTENSITY;

constexpr int STEP_MS[] = { 1000, 500, 300, 150, 80, 40, 20 };
constexpr int SPEED_LEVELS = sizeof(STEP_MS) / sizeof(STEP_MS[0]);

enum Pattern { GLIDER, CROSS, BLINKER, SPACESHIP, RANDOM, CUSTOM };

const wchar_t* patternName(Pattern p) {
    switch (p) {
    case GLIDER:    return L"Глайдер";
    case CROSS:     return L"Крест";
    case BLINKER:   return L"Мигалка";
    case SPACESHIP: return L"Кораблик";
    case RANDOM:    return L"Случайный";
    default:        return L"Пользовательский";
    }
}

using Grid = std::vector<char>;

inline int idx(int row, int col) { return row * WIDTH + col; }

// ---------- Состояние ----------
struct State {
    Grid cur = Grid(CELLS, 0);
    Grid nxt = Grid(CELLS, 0);
    Grid prev = Grid(CELLS, 0);
    Grid initial = Grid(CELLS, 0);  // для рестарта
    Pattern pattern = GLIDER;
    int generation = 0;
    int speed = 3;
    bool paused = false;
    bool editing = false;
    bool edited = false;
    bool running = true;
    int curRow = HEIGHT / 2;
    int curCol = WIDTH / 2;
    std::wstring message;
};

int countAlive(const Grid& g) {
    return static_cast<int>(std::count(g.begin(), g.end(), char(1)));
}

// ---------- Логика ----------
int countNeighbors(const Grid& g, int row, int col) {
    int n = 0;
    for (int dr = -1; dr <= 1; ++dr) {
        for (int dc = -1; dc <= 1; ++dc) {
            if (dr == 0 && dc == 0) continue;
            int r = (row + dr + HEIGHT) % HEIGHT;  // тор
            int c = (col + dc + WIDTH) % WIDTH;
            n += g[idx(r, c)];
        }
    }
    return n;
}

void step(State& s) {
    for (int r = 0; r < HEIGHT; ++r) {
        for (int c = 0; c < WIDTH; ++c) {
            int n = countNeighbors(s.cur, r, c);
            bool alive = s.cur[idx(r, c)] != 0;
            s.nxt[idx(r, c)] = alive ? (n == 2 || n == 3) : (n == 3);
        }
    }

    s.message.clear();
    if (countAlive(s.nxt) == 0) {
        s.message = L"Все клетки погибли.";
        s.paused = true;
    }
    else if (s.nxt == s.cur) {
        s.message = L"Картина стабилизировалась.";
        s.paused = true;
    }
    else if (s.generation > 0 && s.nxt == s.prev) {
        s.message = L"Картина зациклилась (период 2).";
        s.paused = true;
    }

    s.prev.swap(s.cur);  // prev = старое cur
    s.cur.swap(s.nxt);   // cur = новое поколение
    ++s.generation;
}

// ---------- Шаблоны ----------
void put(Grid& g, int row, int col) {
    if (row >= 0 && row < HEIGHT && col >= 0 && col < WIDTH) g[idx(row, col)] = 1;
}

void loadPattern(State& s, Pattern p) {
    std::fill(s.cur.begin(), s.cur.end(), char(0));
    Grid& g = s.cur;

    switch (p) {
    case GLIDER:
        put(g, 1, 2); put(g, 2, 3);
        put(g, 3, 1); put(g, 3, 2); put(g, 3, 3);
        break;
    case CROSS:
        for (int i = 1; i < HEIGHT - 1; ++i) {
            int c = i * (WIDTH - 1) / (HEIGHT - 1);
            put(g, i, c);
            put(g, i, WIDTH - 1 - c);
        }
        break;
    case BLINKER: {
        int r = HEIGHT / 2, c = WIDTH / 2 - 1;
        put(g, r, c); put(g, r, c + 1); put(g, r, c + 2);
        break;
    }
    case SPACESHIP: {  // лёгкий космический корабль (LWSS)
        int r0 = HEIGHT / 2 - 2, c0 = 2;
        put(g, r0 + 0, c0 + 1); put(g, r0 + 0, c0 + 4);
        put(g, r0 + 1, c0 + 0);
        put(g, r0 + 2, c0 + 0); put(g, r0 + 2, c0 + 4);
        put(g, r0 + 3, c0 + 0); put(g, r0 + 3, c0 + 1);
        put(g, r0 + 3, c0 + 2); put(g, r0 + 3, c0 + 3);
        break;
    }
    case RANDOM:
        for (int i = 0; i < CELLS; ++i) g[i] = (std::rand() % 3 == 0);
        break;
    case CUSTOM:
        break;
    }

    s.pattern = p;
    s.initial = s.cur;
    s.prev = s.cur;
    s.generation = 0;
    s.message.clear();
    s.edited = false;
}

void restart(State& s) {
    s.cur = s.initial;
    s.prev = s.cur;
    s.generation = 0;
    s.paused = false;
    s.message.clear();
}

// ---------- Вывод ----------
struct Screen {
    HANDLE hOut = nullptr;
    std::vector<CHAR_INFO> buf = std::vector<CHAR_INFO>(SCREEN_W * SCREEN_H);

    void clear() {
        for (auto& ci : buf) {
            ci.Char.UnicodeChar = L' ';
            ci.Attributes = ATTR_TEXT;
        }
    }
    void setCell(int row, int col, wchar_t ch, WORD attr) {
        CHAR_INFO& ci = buf[row * SCREEN_W + col];
        ci.Char.UnicodeChar = ch;
        ci.Attributes = attr;
    }
    void text(int row, const std::wstring& t, WORD attr = ATTR_TEXT) {
        for (size_t i = 0; i < t.size() && i < static_cast<size_t>(SCREEN_W); ++i)
            setCell(row, static_cast<int>(i), t[i], attr);
    }
    void flush() {
        COORD size = { SCREEN_W, SCREEN_H };
        COORD origin = { 0, 0 };
        SMALL_RECT region = { 0, 0, SCREEN_W - 1, SCREEN_H - 1 };
        WriteConsoleOutputW(hOut, buf.data(), size, origin, &region);
    }
};

void render(Screen& scr, const State& s) {
    scr.clear();

    for (int r = 0; r < HEIGHT; ++r) {
        for (int c = 0; c < WIDTH; ++c) {
            bool alive = s.cur[idx(r, c)] != 0;
            WORD attr = alive ? ATTR_ALIVE : ATTR_DEAD;
            bool isCursor = s.editing && r == s.curRow && c == s.curCol;
            if (isCursor) attr |= ATTR_CURSOR_BG;
            scr.setCell(r, c * 2, alive ? L'O' : L'.', attr);
            if (isCursor) scr.setCell(r, c * 2 + 1, L' ', ATTR_CURSOR_BG);
        }
    }

    int row = HEIGHT + 1;
    scr.text(row++, L"Поколение: " + std::to_wstring(s.generation) +
        L"   Живых: " + std::to_wstring(countAlive(s.cur)) +
        L"   Шаг: " + std::to_wstring(STEP_MS[s.speed]) + L" мс");

    const wchar_t* state = s.editing ? L"РЕДАКТОР" : (s.paused ? L"ПАУЗА" : L"ЗАПУЩЕНО");
    scr.text(row++, std::wstring(L"Шаблон: ") + patternName(s.pattern) +
        L"   Состояние: " + state);

    scr.text(row++, L"Пробел - пауза   Enter - шаг   R - рестарт   C - очистить   Q - выход");
    scr.text(row++, L"1-5 - шаблон   +/- - скорость   E - редактор");
    scr.text(row++, L"Редактор: стрелки - курсор, Пробел - клетка, E - выход");

    if (!s.message.empty()) scr.text(row++, s.message, ATTR_WARN);

    scr.flush();
}

// ---------- Ввод ----------
// Используем виртуальные коды клавиш: работает при любой раскладке.
void selectPattern(State& s, Pattern p) {
    loadPattern(s, p);
    s.editing = false;
    s.paused = false;
}

void handleKey(State& s, WORD vk) {
    if (vk == 'Q') { s.running = false; return; }

    if (vk == 'E') {
        if (!s.editing) {
            s.editing = true;
            s.paused = true;
        }
        else {
            s.editing = false;
            if (s.edited) {
                s.pattern = CUSTOM;
                s.initial = s.cur;
                s.prev = s.cur;
                s.generation = 0;
                s.message.clear();
                s.edited = false;
            }
        }
        return;
    }

    if (s.editing) {
        switch (vk) {
        case VK_LEFT:  s.curCol = (s.curCol + WIDTH - 1) % WIDTH; return;
        case VK_RIGHT: s.curCol = (s.curCol + 1) % WIDTH; return;
        case VK_UP:    s.curRow = (s.curRow + HEIGHT - 1) % HEIGHT; return;
        case VK_DOWN:  s.curRow = (s.curRow + 1) % HEIGHT; return;
        case VK_SPACE:
            s.cur[idx(s.curRow, s.curCol)] ^= 1;
            s.edited = true;
            return;
        default: break;  // остальные клавиши работают как обычно
        }
    }

    switch (vk) {
    case VK_SPACE:
        s.paused = !s.paused;
        if (!s.paused) s.message.clear();
        break;
    case VK_RETURN:
        if (s.paused && !s.editing) step(s);
        break;
    case 'R':
        restart(s);
        s.editing = false;
        break;
    case 'C':
        loadPattern(s, CUSTOM);
        s.paused = true;
        break;
    case '1': case VK_NUMPAD1: selectPattern(s, GLIDER); break;
    case '2': case VK_NUMPAD2: selectPattern(s, CROSS); break;
    case '3': case VK_NUMPAD3: selectPattern(s, BLINKER); break;
    case '4': case VK_NUMPAD4: selectPattern(s, SPACESHIP); break;
    case '5': case VK_NUMPAD5: selectPattern(s, RANDOM); break;
    case VK_OEM_PLUS: case VK_ADD:
        s.speed = std::min(s.speed + 1, SPEED_LEVELS - 1);
        break;
    case VK_OEM_MINUS: case VK_SUBTRACT:
        s.speed = std::max(s.speed - 1, 0);
        break;
    default: break;
    }
}

// Возвращает true, если что-то изменилось и нужна перерисовка.
bool pollInput(HANDLE hIn, State& s) {
    bool changed = false;
    DWORD pending = 0;
    while (GetNumberOfConsoleInputEvents(hIn, &pending) && pending > 0) {
        INPUT_RECORD rec;
        DWORD read = 0;
        if (!ReadConsoleInputW(hIn, &rec, 1, &read) || read == 0) break;
        if (rec.EventType == KEY_EVENT && rec.Event.KeyEvent.bKeyDown) {
            handleKey(s, rec.Event.KeyEvent.wVirtualKeyCode);
            changed = true;
        }
    }
    return changed;
}

// ---------- Консоль ----------
void setupConsole(HANDLE hOut) {
    // Сначала уменьшаем окно, потом меняем буфер, потом растим окно.
    SMALL_RECT tiny = { 0, 0, 1, 1 };
    SetConsoleWindowInfo(hOut, TRUE, &tiny);
    COORD buffer = { SCREEN_W, SCREEN_H };
    SetConsoleScreenBufferSize(hOut, buffer);
    SMALL_RECT win = { 0, 0, SCREEN_W - 1, SCREEN_H - 1 };
    SetConsoleWindowInfo(hOut, TRUE, &win);

    CONSOLE_CURSOR_INFO ci = { 1, FALSE };  // скрыть курсор
    SetConsoleCursorInfo(hOut, &ci);
}

int main() {
    std::srand(static_cast<unsigned>(std::time(nullptr)));

    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);

    DWORD oldMode = 0;
    GetConsoleMode(hIn, &oldMode);
    // Отключаем QuickEdit: выделение мышью замораживает вывод.
    SetConsoleMode(hIn, ENABLE_EXTENDED_FLAGS | ENABLE_WINDOW_INPUT);

    setupConsole(hOut);

    Screen screen;
    screen.hOut = hOut;

    State state;
    loadPattern(state, GLIDER);

    ULONGLONG lastStep = GetTickCount64();
    bool wasRunning = true;
    bool dirty = true;

    while (state.running) {
        if (pollInput(hIn, state)) dirty = true;

        bool active = !state.paused && !state.editing;
        ULONGLONG now = GetTickCount64();
        if (active && !wasRunning) lastStep = now;  // не «догонять» после паузы
        wasRunning = active;

        if (active && now - lastStep >= static_cast<ULONGLONG>(STEP_MS[state.speed])) {
            step(state);
            lastStep = now;
            dirty = true;
        }

        if (dirty) {
            render(screen, state);
            dirty = false;
        }
        Sleep(10);
    }

    // Восстановление консоли
    SetConsoleMode(hIn, oldMode);
    CONSOLE_CURSOR_INFO ci = { 1, TRUE };
    SetConsoleCursorInfo(hOut, &ci);
    SetConsoleTextAttribute(hOut, ATTR_TEXT);
    COORD below = { 0, SCREEN_H - 1 };
    SetConsoleCursorPosition(hOut, below);
    return 0;
}
