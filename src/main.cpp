#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "calc24_core.h"

#pragma warning(push)
#pragma warning(disable: 4201)
#include <easyx.h>
#pragma warning(pop)

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cwctype>
#include <sstream>
#include <string>
#include <vector>

using namespace calc24;

namespace {

constexpr int BASE_W = 720;
constexpr int BASE_H = 580;

enum class AppState {
    LOGIN,
    RULES,
    DIFFICULTY,
    GAME
};

enum class OverlayMode {
    NONE,
    RULES,
    LEADERBOARD
};

double enableHighDpiAndGetScale() {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        using SetDpiCtxFn = BOOL(WINAPI*)(HANDLE);
        auto setDpiCtx = reinterpret_cast<SetDpiCtxFn>(
            GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        if (setDpiCtx) {
            // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 == (HANDLE)-4
            setDpiCtx(reinterpret_cast<HANDLE>(-4));
        } else {
            using SetDpiAwareFn = BOOL(WINAPI*)();
            auto setDpiAware = reinterpret_cast<SetDpiAwareFn>(
                GetProcAddress(user32, "SetProcessDPIAware"));
            if (setDpiAware) setDpiAware();
        }
    }

    HDC screenDC = GetDC(nullptr);
    int dpiX = screenDC ? GetDeviceCaps(screenDC, LOGPIXELSX) : 96;
    if (screenDC) ReleaseDC(nullptr, screenDC);

    double scale = static_cast<double>(dpiX) / 96.0;
    if (scale < 1.0) scale = 1.0;
    if (scale > 2.0) scale = 2.0;
    return scale;
}

std::wstring getExecutableDir() {
    wchar_t path[MAX_PATH] = {0};
    DWORD len = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return L".";
    std::wstring full(path, len);
    size_t pos = full.find_last_of(L"\\/");
    if (pos == std::wstring::npos) return L".";
    return full.substr(0, pos);
}

struct Button {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    std::wstring label;
    COLORREF fillColor = RGB(200, 220, 255);
    COLORREF textColor = RGB(30, 30, 30);
    COLORREF borderColor = RGB(120, 140, 170);
    int fontSize = 20;
    int radius = 8;
    bool enabled = true;

    bool hitTest(int mx, int my) const {
        return enabled && mx >= x && mx <= x + w && my >= y && my <= y + h;
    }

    void draw(bool hovered = false) const {
        COLORREF fill = fillColor;
        COLORREF text = textColor;
        COLORREF border = borderColor;
        if (!enabled) {
            fill = RGB(224, 227, 232);
            text = RGB(150, 156, 166);
            border = RGB(195, 200, 210);
        } else if (hovered) {
            int r = std::min(255, static_cast<int>(GetRValue(fill)) + 15);
            int g = std::min(255, static_cast<int>(GetGValue(fill)) + 15);
            int b = std::min(255, static_cast<int>(GetBValue(fill)) + 15);
            fill = RGB(r, g, b);
            border = RGB(70, 110, 200);
        }

        setfillcolor(fill);
        setlinecolor(border);
        setlinestyle(PS_SOLID, 1);
        fillroundrect(x, y, x + w, y + h, radius, radius);

        setbkmode(TRANSPARENT);
        settextcolor(text);
        settextstyle(fontSize, 0, L"微软雅黑");
        RECT rc{x, y, x + w, y + h};
        drawtext(label.c_str(), &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
};

struct CardRect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;

    bool hitTest(int mx, int my) const {
        return mx >= x && mx <= x + w && my >= y && my <= y + h;
    }
};

class Calc24App {
public:
    explicit Calc24App(double dpiScale)
        : dpiScale_(dpiScale),
          scoreStore_(getExecutableDir() + L"\\scores.tsv") {
        scoreStore_.load();
        initLayout();
    }

    void run() {
        initgraph(S(BASE_W), S(BASE_H));
        SetWindowTextW(GetHWnd(), L"巧算24点 · 精确分数与智能难度版");
        setbkcolor(RGB(243, 246, 250));
        BeginBatchDraw();

        while (running_ && IsWindow(GetHWnd())) {
            processMessages();
            render();
            FlushBatchDraw();
            Sleep(16);
        }

        if (loggedIn_ && state_ == AppState::GAME && !roundScored_) {
            scoreStore_.addElapsedTime(currentUserName_, currentRoundSeconds());
        }

        EndBatchDraw();
        closegraph();
    }

private:
    double dpiScale_ = 1.0;
    GameEngine engine_;
    ScoreStore scoreStore_;
    std::wstring currentUserName_ = L"游客";
    bool loggedIn_ = false;

    AppState state_ = AppState::LOGIN;
    OverlayMode overlay_ = OverlayMode::NONE;
    bool running_ = true;
    bool roundScored_ = false;
    int sessionSolved_ = 0;
    int sessionSeconds_ = 0;

    int mouseX_ = -1;
    int mouseY_ = -1;

    std::chrono::steady_clock::time_point roundStart_{};
    int frozenRoundSeconds_ = 0;

    Button btnLogin_;
    Button btnLoginBoard_;
    Button btnStartFromRules_;
    Button btnEasy_, btnMedium_, btnHard_;

    std::vector<CardRect> cardRects_;
    std::vector<Button> opButtons_;
    Button btnReset_, btnDelete_, btnSubmit_, btnRules_, btnNext_;
    Button btnExit_, btnHint_, btnNextSol_, btnBoard_, btnDifficulty_;
    Button btnCloseOverlay_;

    int S(int v) const {
        return static_cast<int>(std::lround(v * dpiScale_));
    }

    Button makeBtn(int x, int y, int w, int h, const std::wstring& label,
                   COLORREF fill, COLORREF text, COLORREF border, int fontSize = 20) const {
        return {S(x), S(y), S(w), S(h), label, fill, text, border, S(fontSize), S(8), true};
    }

    void initLayout() {
        btnLogin_ = makeBtn(260, 276, 200, 52, L"登录 / 开始",
                            RGB(165, 224, 175), RGB(20, 65, 30), RGB(105, 175, 120), 23);
        btnLoginBoard_ = makeBtn(260, 348, 200, 44, L"查看排行榜",
                                 RGB(215, 226, 245), RGB(30, 50, 90), RGB(145, 165, 205), 20);
        btnStartFromRules_ = makeBtn(270, 492, 180, 46, L"进入难度选择",
                                     RGB(178, 210, 250), RGB(20, 45, 95), RGB(115, 155, 210), 21);

        btnEasy_ = makeBtn(64, 246, 182, 62, L"简 单",
                           RGB(170, 228, 175), RGB(20, 70, 30), RGB(110, 180, 120), 24);
        btnMedium_ = makeBtn(269, 246, 182, 62, L"中 等",
                             RGB(246, 232, 158), RGB(90, 70, 15), RGB(200, 180, 95), 24);
        btnHard_ = makeBtn(474, 246, 182, 62, L"困 难",
                           RGB(242, 172, 172), RGB(100, 25, 25), RGB(195, 115, 115), 24);

        const int cardX[4] = {60, 360, 60, 360};
        const int cardY[4] = {64, 64, 198, 198};
        cardRects_.resize(4);
        for (int i = 0; i < 4; ++i) {
            cardRects_[i] = {S(cardX[i]), S(cardY[i]), S(114), S(118)};
        }

        const wchar_t* ops[6] = {L"+", L"-", L"*", L"/", L"(", L")"};
        const int opX[6] = {206, 272, 206, 272, 206, 272};
        const int opY[6] = {96, 96, 162, 162, 228, 228};
        opButtons_.resize(6);
        for (int i = 0; i < 6; ++i) {
            opButtons_[i] = makeBtn(opX[i], opY[i], 52, 50, ops[i],
                                    RGB(255, 255, 255), RGB(35, 40, 50), RGB(155, 165, 182), 26);
        }

        btnHint_ = makeBtn(520, 68, 148, 40, L"提 示 (H)",
                           RGB(250, 218, 102), RGB(85, 58, 10), RGB(205, 168, 45), 19);
        btnNextSol_ = makeBtn(520, 118, 148, 38, L"换一个解",
                              RGB(255, 236, 176), RGB(95, 65, 15), RGB(215, 185, 105), 18);
        btnBoard_ = makeBtn(520, 166, 148, 38, L"排行榜",
                            RGB(215, 226, 246), RGB(30, 50, 90), RGB(145, 165, 205), 18);
        btnDifficulty_ = makeBtn(520, 214, 148, 38, L"切换难度",
                                 RGB(224, 230, 240), RGB(40, 52, 74), RGB(160, 172, 192), 18);
        btnExit_ = makeBtn(520, 262, 148, 40, L"退 出",
                           RGB(242, 146, 146), RGB(85, 18, 18), RGB(198, 98, 98), 19);

        btnReset_ = makeBtn(60, 392, 106, 40, L"重 置",
                            RGB(196, 218, 248), RGB(25, 45, 85), RGB(130, 160, 205), 19);
        btnDelete_ = makeBtn(180, 392, 106, 40, L"删 除",
                             RGB(196, 218, 248), RGB(25, 45, 85), RGB(130, 160, 205), 19);
        btnSubmit_ = makeBtn(300, 392, 118, 40, L"提 交 (Enter)",
                             RGB(165, 224, 175), RGB(20, 65, 30), RGB(105, 175, 120), 19);
        btnRules_ = makeBtn(432, 392, 106, 40, L"规 则",
                            RGB(224, 230, 240), RGB(35, 45, 65), RGB(155, 168, 188), 19);
        btnNext_ = makeBtn(552, 392, 116, 40, L"下一题 (N)",
                           RGB(255, 218, 145), RGB(95, 55, 10), RGB(210, 165, 85), 19);

        btnCloseOverlay_ = makeBtn(285, 496, 150, 42, L"返 回 (Esc)",
                                   RGB(178, 210, 250), RGB(20, 45, 95), RGB(115, 155, 210), 19);
    }

    int currentRoundSeconds() const {
        if (roundScored_) return frozenRoundSeconds_;
        auto now = std::chrono::steady_clock::now();
        return static_cast<int>(std::chrono::duration_cast<std::chrono::seconds>(now - roundStart_).count());
    }

    void startNewRound() {
        if (loggedIn_ && state_ == AppState::GAME && !roundScored_) {
            int spent = currentRoundSeconds();
            sessionSeconds_ += spent;
            scoreStore_.addElapsedTime(currentUserName_, spent);
        }
        engine_.generateCards();
        roundScored_ = false;
        frozenRoundSeconds_ = 0;
        roundStart_ = std::chrono::steady_clock::now();
    }

    bool doUserLogin() {
        wchar_t buf[64] = {0};
        bool ok = InputBox(buf, 64, L"请输入用户名（已有账号将自动加载历史战绩）：", L"用户登录", L"Player1", 360, 0, false);
        if (!ok) return false;
        std::wstring name(buf);
        while (!name.empty() && std::iswspace(name.front())) name.erase(name.begin());
        while (!name.empty() && std::iswspace(name.back())) name.pop_back();
        currentUserName_ = name.empty() ? L"游客" : name;
        scoreStore_.getOrCreate(currentUserName_);
        scoreStore_.save();
        loggedIn_ = true;
        sessionSolved_ = 0;
        sessionSeconds_ = 0;
        return true;
    }

    void handleSubmit() {
        if (roundScored_) {
            startNewRound();
            return;
        }
        bool ok = engine_.submitAnswer();
        if (ok) {
            frozenRoundSeconds_ = currentRoundSeconds();
            roundScored_ = true;
            sessionSolved_ += 1;
            sessionSeconds_ += frozenRoundSeconds_;
            scoreStore_.recordWin(currentUserName_, frozenRoundSeconds_);
        }
    }

    void handleExit() {
        int activeSec = (state_ == AppState::GAME && !roundScored_) ? currentRoundSeconds() : 0;
        if (loggedIn_ && activeSec > 0) {
            scoreStore_.addElapsedTime(currentUserName_, activeSec);
            roundScored_ = true;
            frozenRoundSeconds_ = activeSec;
            sessionSeconds_ += activeSec;
        }

        const UserRecord& rec = scoreStore_.getOrCreate(currentUserName_);
        std::wostringstream wss;
        wss << L"游戏统计（已自动保存至 scores.tsv）\n\n"
            << L"当前用户：" << rec.name << L"\n"
            << L"本次完成：" << sessionSolved_ << L" 题（用时 " << sessionSeconds_ / 60 << L" 分 " << sessionSeconds_ % 60 << L" 秒）\n"
            << L"历史累计：" << rec.completedQuestions << L" 题（总计 " << rec.totalSeconds / 60 << L" 分 " << rec.totalSeconds % 60 << L" 秒）\n";
        if (rec.bestRoundSeconds >= 0) {
            wss << L"单题最快：" << rec.bestRoundSeconds << L" 秒";
        }

        MessageBoxW(GetHWnd(), wss.str().c_str(), L"退出游戏", MB_OK | MB_ICONINFORMATION);
        running_ = false;
    }

    void processMessages() {
        ExMessage msg;
        while (peekmessage(&msg, EX_MOUSE | EX_KEY | EX_CHAR)) {
            if (msg.message == WM_MOUSEMOVE) {
                mouseX_ = msg.x;
                mouseY_ = msg.y;
            } else if (msg.message == WM_LBUTTONDOWN) {
                mouseX_ = msg.x;
                mouseY_ = msg.y;
                handleLeftClick(msg.x, msg.y);
            } else if (msg.message == WM_KEYDOWN) {
                handleKeyDown(msg.vkcode);
            } else if (msg.message == WM_CHAR) {
                handleChar(msg.ch);
            }
        }
    }

    void handleKeyDown(BYTE vk) {
        if (overlay_ != OverlayMode::NONE) {
            if (vk == VK_ESCAPE) overlay_ = OverlayMode::NONE;
            return;
        }
        if (state_ != AppState::GAME) return;

        if (vk == VK_BACK) {
            engine_.deleteLastToken();
        } else if (vk == VK_RETURN) {
            handleSubmit();
        } else if (vk == VK_ESCAPE) {
            engine_.clearInput();
        }
    }

    void handleChar(wchar_t ch) {
        if (overlay_ != OverlayMode::NONE || state_ != AppState::GAME) return;

        switch (ch) {
            case L'+': engine_.appendOperator(L"+"); break;
            case L'-': engine_.appendOperator(L"-"); break;
            case L'*': engine_.appendOperator(L"*"); break;
            case L'/': engine_.appendOperator(L"/"); break;
            case L'(': engine_.appendOperator(L"("); break;
            case L')': engine_.appendOperator(L")"); break;

            case L'A': case L'a': engine_.appendCardByValue(1); break;
            case L'1':
                if (!engine_.appendCardByValue(1)) {
                    engine_.appendCardByValue(10);
                }
                break;
            case L'2': case L'3': case L'4': case L'5':
            case L'6': case L'7': case L'8': case L'9':
                engine_.appendCardByValue(ch - L'0');
                break;
            case L'0': engine_.appendCardByValue(10); break;
            case L'J': case L'j': engine_.appendCardByValue(11); break;
            case L'Q': case L'q': engine_.appendCardByValue(12); break;
            case L'K': case L'k': engine_.appendCardByValue(13); break;

            case L'H': case L'h': engine_.advanceHint(); break;
            case L'N': case L'n': startNewRound(); break;
            default: break;
        }
    }

    void handleLeftClick(int x, int y) {
        if (overlay_ != OverlayMode::NONE) {
            if (btnCloseOverlay_.hitTest(x, y)) {
                overlay_ = OverlayMode::NONE;
            }
            return;
        }

        switch (state_) {
            case AppState::LOGIN:
                if (btnLogin_.hitTest(x, y)) {
                    if (doUserLogin()) {
                        state_ = AppState::RULES;
                    }
                } else if (btnLoginBoard_.hitTest(x, y)) {
                    overlay_ = OverlayMode::LEADERBOARD;
                }
                break;

            case AppState::RULES:
                if (btnStartFromRules_.hitTest(x, y)) {
                    state_ = AppState::DIFFICULTY;
                }
                break;

            case AppState::DIFFICULTY:
                if (btnEasy_.hitTest(x, y)) {
                    engine_.setDifficulty(Difficulty::EASY);
                    state_ = AppState::GAME;
                    startNewRound();
                } else if (btnMedium_.hitTest(x, y)) {
                    engine_.setDifficulty(Difficulty::MEDIUM);
                    state_ = AppState::GAME;
                    startNewRound();
                } else if (btnHard_.hitTest(x, y)) {
                    engine_.setDifficulty(Difficulty::HARD);
                    state_ = AppState::GAME;
                    startNewRound();
                }
                break;

            case AppState::GAME:
                for (int i = 0; i < 4; ++i) {
                    if (!engine_.cardUsed()[i] && cardRects_[i].hitTest(x, y)) {
                        engine_.appendCard(i);
                        return;
                    }
                }

                for (const auto& opBtn : opButtons_) {
                    if (opBtn.hitTest(x, y)) {
                        engine_.appendOperator(opBtn.label);
                        return;
                    }
                }

                if (btnReset_.hitTest(x, y)) {
                    if (!engine_.currentExpression().empty() && !roundScored_) {
                        engine_.clearInput();
                    } else {
                        startNewRound();
                    }
                } else if (btnDelete_.hitTest(x, y)) {
                    engine_.deleteLastToken();
                } else if (btnSubmit_.hitTest(x, y)) {
                    handleSubmit();
                } else if (btnRules_.hitTest(x, y)) {
                    overlay_ = OverlayMode::RULES;
                } else if (btnNext_.hitTest(x, y)) {
                    startNewRound();
                } else if (btnHint_.hitTest(x, y)) {
                    engine_.advanceHint();
                } else if (btnNextSol_.hitTest(x, y)) {
                    engine_.nextSolution();
                } else if (btnBoard_.hitTest(x, y)) {
                    overlay_ = OverlayMode::LEADERBOARD;
                } else if (btnDifficulty_.hitTest(x, y)) {
                    state_ = AppState::DIFFICULTY;
                } else if (btnExit_.hitTest(x, y)) {
                    handleExit();
                }
                break;
        }
    }

    void render() {
        cleardevice();
        if (overlay_ == OverlayMode::RULES) {
            drawRulesUI(true);
            return;
        }
        if (overlay_ == OverlayMode::LEADERBOARD) {
            drawLeaderboardUI();
            return;
        }

        switch (state_) {
            case AppState::LOGIN:      drawLoginUI(); break;
            case AppState::RULES:      drawRulesUI(false); break;
            case AppState::DIFFICULTY: drawDifficultyUI(); break;
            case AppState::GAME:       drawGameUI(); break;
        }
    }

    void drawLoginUI() {
        setbkmode(TRANSPARENT);
        settextcolor(RGB(36, 68, 172));
        settextstyle(S(50), 0, L"微软雅黑");
        RECT titleRc{0, S(116), S(BASE_W), S(188)};
        drawtext(L"巧算 24 点", &titleRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        settextcolor(RGB(96, 108, 126));
        settextstyle(S(18), 0, L"微软雅黑");
        RECT subRc{0, S(196), S(BASE_W), S(234)};
        drawtext(L"精确分数求解 · 智能难度分级 · 全键盘盲打 · 本地排行榜",
                 &subRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        settextstyle(S(24), 0, L"Segoe UI Symbol");
        settextcolor(RGB(30, 36, 48));
        outtextxy(S(302), S(234), L"♠");
        settextcolor(RGB(212, 42, 48));
        outtextxy(S(334), S(234), L"♥");
        settextcolor(RGB(30, 36, 48));
        outtextxy(S(366), S(234), L"♣");
        settextcolor(RGB(212, 42, 48));
        outtextxy(S(398), S(234), L"♦");

        btnLogin_.draw(btnLogin_.hitTest(mouseX_, mouseY_));
        btnLoginBoard_.draw(btnLoginBoard_.hitTest(mouseX_, mouseY_));
    }

    void drawRulesUI(bool isOverlay) {
        setbkmode(TRANSPARENT);
        settextcolor(RGB(36, 68, 172));
        settextstyle(S(34), 0, L"微软雅黑");
        RECT titleRc{0, S(28), S(BASE_W), S(82)};
        drawtext(L"游戏规则与快捷键说明", &titleRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        setfillcolor(RGB(255, 255, 255));
        setlinecolor(RGB(205, 213, 226));
        fillroundrect(S(56), S(96), S(BASE_W - 56), S(470), S(12), S(12));

        const wchar_t* rulesText =
            L"1. 每局随机发 4 张不同花色（♠ ♥ ♣ ♦）且保证有解的扑克牌，用 + - * / () 凑出 24。\n"
            L"2. 点数对应：A = 1，J = 11，Q = 12，K = 13；每张牌必须且只能使用一次。\n"
            L"3. 智能难度分级：按解法稀缺度与是否需分数运算精准筛选，简单题不再混入冷门分数解。\n"
            L"4. 精确分数运算：如 8 / (3 - 8 / 3) = 24，步骤以最简分数展示，零浮点误差。\n"
            L"5. 全键盘盲打：\n"
            L"     · 选牌：A、2~9、0（代表 10）、J、Q、K；符号：+ - * / ( )\n"
            L"     · 控制：Backspace 退格（整体删 10），Esc 清空，Enter 提交/下一题，H 提示，N 换牌\n"
            L"6. 战绩持久化：通关题数、总用时与最快单题自动保存至程序同目录 scores.tsv。";

        settextcolor(RGB(42, 48, 60));
        settextstyle(S(18), 0, L"微软雅黑");
        RECT bodyRc{S(78), S(116), S(BASE_W - 78), S(454)};
        drawtext(rulesText, &bodyRc, DT_LEFT | DT_WORDBREAK);

        if (isOverlay) {
            btnCloseOverlay_.draw(btnCloseOverlay_.hitTest(mouseX_, mouseY_));
        } else {
            btnStartFromRules_.draw(btnStartFromRules_.hitTest(mouseX_, mouseY_));
        }
    }

    void drawLeaderboardUI() {
        setbkmode(TRANSPARENT);
        settextcolor(RGB(36, 68, 172));
        settextstyle(S(34), 0, L"微软雅黑");
        RECT titleRc{0, S(28), S(BASE_W), S(82)};
        drawtext(L"本地玩家排行榜", &titleRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        setfillcolor(RGB(255, 255, 255));
        setlinecolor(RGB(205, 213, 226));
        fillroundrect(S(56), S(96), S(BASE_W - 56), S(472), S(12), S(12));

        setfillcolor(RGB(236, 241, 250));
        solidrectangle(S(64), S(106), S(BASE_W - 64), S(144));

        settextcolor(RGB(45, 58, 82));
        settextstyle(S(18), 0, L"微软雅黑");
        auto drawCell = [&](int x1, int x2, int y1, int y2, const std::wstring& txt, UINT align) {
            RECT rc{S(x1), S(y1), S(x2), S(y2)};
            drawtext(txt.c_str(), &rc, align | DT_VCENTER | DT_SINGLELINE);
        };

        drawCell(74, 130, 106, 144, L"排名", DT_CENTER);
        drawCell(140, 320, 106, 144, L"用户名", DT_LEFT);
        drawCell(330, 430, 106, 144, L"完成题数", DT_CENTER);
        drawCell(440, 540, 106, 144, L"最快单题", DT_CENTER);
        drawCell(550, 650, 106, 144, L"总计用时", DT_CENTER);

        auto board = scoreStore_.leaderboard();
        if (board.empty()) {
            settextcolor(RGB(130, 140, 158));
            RECT emptyRc{S(64), S(200), S(BASE_W - 64), S(320)};
            drawtext(L"暂无玩家记录，快去完成第一题吧！", &emptyRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else {
            size_t showCount = std::min<size_t>(board.size(), 8);
            for (size_t i = 0; i < showCount; ++i) {
                const auto& r = board[i];
                int y1 = 150 + static_cast<int>(i) * 38;
                int y2 = y1 + 34;

                if (loggedIn_ && r.name == currentUserName_) {
                    setfillcolor(RGB(238, 248, 240));
                    solidrectangle(S(64), S(y1), S(BASE_W - 64), S(y2));
                }

                settextcolor(i == 0 ? RGB(195, 130, 15) : RGB(45, 52, 66));
                drawCell(74, 130, y1, y2, L"#" + std::to_wstring(i + 1), DT_CENTER);
                drawCell(140, 320, y1, y2, r.name, DT_LEFT);
                drawCell(330, 430, y1, y2, std::to_wstring(r.completedQuestions) + L" 题", DT_CENTER);

                std::wstring bestStr = (r.bestRoundSeconds >= 0)
                                           ? (std::to_wstring(r.bestRoundSeconds) + L" 秒")
                                           : L"--";
                drawCell(440, 540, y1, y2, bestStr, DT_CENTER);

                wchar_t totBuf[32];
                swprintf_s(totBuf, L"%d分%02d秒", r.totalSeconds / 60, r.totalSeconds % 60);
                drawCell(550, 650, y1, y2, totBuf, DT_CENTER);
            }
        }

        btnCloseOverlay_.draw(btnCloseOverlay_.hitTest(mouseX_, mouseY_));
    }

    void drawDifficultyUI() {
        setbkmode(TRANSPARENT);
        settextcolor(RGB(36, 68, 172));
        settextstyle(S(38), 0, L"微软雅黑");
        RECT titleRc{0, S(118), S(BASE_W), S(182)};
        drawtext(L"选择游戏难度", &titleRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        btnEasy_.draw(btnEasy_.hitTest(mouseX_, mouseY_));
        btnMedium_.draw(btnMedium_.hitTest(mouseX_, mouseY_));
        btnHard_.draw(btnHard_.hitTest(mouseX_, mouseY_));

        // Smart difficulty descriptions under each button
        settextcolor(RGB(100, 112, 130));
        settextstyle(S(15), 0, L"微软雅黑");
        RECT d1{S(58), S(320), S(252), S(390)};
        RECT d2{S(263), S(320), S(457), S(390)};
        RECT d3{S(468), S(320), S(662), S(390)};
        drawtext(L"1-9 牌面\n纯整数直观解 · 解法丰富", &d1, DT_CENTER | DT_WORDBREAK);
        drawtext(L"1-10 牌面\n纯整数解 · 需适度思考", &d2, DT_CENTER | DT_WORDBREAK);
        drawtext(L"A-K 牌面\n稀缺解 · 高频挑战分数解", &d3, DT_CENTER | DT_WORDBREAK);
    }

    void drawPokerCard(int index) const {
        const CardRect& rc = cardRects_[index];
        int val = engine_.cards()[index];
        Suit suit = engine_.suits()[index];
        bool used = engine_.cardUsed()[index];
        bool hovered = !used && rc.hitTest(mouseX_, mouseY_);

        std::wstring rank = cardToChar(val);
        std::wstring pip = suitSymbol(suit);
        bool red = isRedSuit(suit);

        setfillcolor(RGB(218, 224, 235));
        setlinecolor(RGB(218, 224, 235));
        fillroundrect(rc.x + S(3), rc.y + S(4), rc.x + rc.w + S(3), rc.y + rc.h + S(4), S(12), S(12));

        COLORREF bg = used ? RGB(230, 233, 238) : (hovered ? RGB(250, 252, 255) : RGB(255, 255, 255));
        COLORREF border = used ? RGB(195, 200, 210) : (hovered ? RGB(65, 115, 225) : RGB(175, 184, 200));
        COLORREF ink = used ? RGB(155, 160, 170) : (red ? RGB(212, 42, 48) : RGB(28, 34, 46));

        setfillcolor(bg);
        setlinecolor(border);
        setlinestyle(PS_SOLID, hovered ? S(2) : 1);
        fillroundrect(rc.x, rc.y, rc.x + rc.w, rc.y + rc.h, S(12), S(12));
        setlinestyle(PS_SOLID, 1);

        setbkmode(TRANSPARENT);
        settextcolor(ink);

        settextstyle(S(18), 0, L"微软雅黑");
        RECT tlRank{rc.x + S(8), rc.y + S(6), rc.x + S(42), rc.y + S(26)};
        drawtext(rank.c_str(), &tlRank, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        settextstyle(S(16), 0, L"Segoe UI Symbol");
        RECT tlSuit{rc.x + S(8), rc.y + S(24), rc.x + S(34), rc.y + S(42)};
        drawtext(pip.c_str(), &tlSuit, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        settextstyle(S(16), 0, L"Segoe UI Symbol");
        RECT brSuit{rc.x + rc.w - S(34), rc.y + rc.h - S(42), rc.x + rc.w - S(8), rc.y + rc.h - S(24)};
        drawtext(pip.c_str(), &brSuit, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

        settextstyle(S(18), 0, L"微软雅黑");
        RECT brRank{rc.x + rc.w - S(42), rc.y + rc.h - S(26), rc.x + rc.w - S(8), rc.y + rc.h - S(6)};
        drawtext(rank.c_str(), &brRank, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

        settextstyle(S(40), 0, L"微软雅黑");
        RECT centerRank{rc.x, rc.y + S(14), rc.x + rc.w, rc.y + rc.h - S(26)};
        drawtext(rank.c_str(), &centerRank, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        settextstyle(S(22), 0, L"Segoe UI Symbol");
        RECT centerSuit{rc.x, rc.y + rc.h - S(44), rc.x + rc.w, rc.y + rc.h - S(16)};
        drawtext(pip.c_str(), &centerSuit, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    void drawGameUI() {
        setbkmode(TRANSPARENT);

        const UserRecord& rec = scoreStore_.getOrCreate(currentUserName_);
        settextcolor(RGB(42, 52, 68));
        settextstyle(S(18), 0, L"微软雅黑");

        std::wstring statusLeft = L"用户：" + rec.name +
                                  L"  |  " + difficultyLabel(engine_.difficulty()) +
                                  (engine_.currentHandRequiresFraction() ? L"·分数题" : L"·整数题") +
                                  L"  |  累计：" + std::to_wstring(rec.completedQuestions) + L" 题";
        RECT leftRc{S(30), S(16), S(540), S(48)};
        drawtext(statusLeft.c_str(), &leftRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        int sec = currentRoundSeconds();
        wchar_t timeBuf[64];
        swprintf_s(timeBuf, L"本局：%02d:%02d", sec / 60, sec % 60);
        RECT timeRc{S(540), S(16), S(BASE_W - 28), S(48)};
        drawtext(timeBuf, &timeRc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

        for (int i = 0; i < 4; ++i) {
            drawPokerCard(i);
        }

        for (const auto& opBtn : opButtons_) {
            opBtn.draw(opBtn.hitTest(mouseX_, mouseY_));
        }

        btnHint_.draw(btnHint_.hitTest(mouseX_, mouseY_));
        btnNextSol_.enabled = (engine_.solutions().size() > 1);
        btnNextSol_.draw(btnNextSol_.hitTest(mouseX_, mouseY_));
        btnBoard_.draw(btnBoard_.hitTest(mouseX_, mouseY_));
        btnDifficulty_.draw(btnDifficulty_.hitTest(mouseX_, mouseY_));
        btnExit_.draw(btnExit_.hitTest(mouseX_, mouseY_));

        setfillcolor(RGB(255, 255, 255));
        setlinecolor(RGB(125, 148, 188));
        fillroundrect(S(60), S(334), S(668), S(378), S(8), S(8));

        settextstyle(S(21), 0, L"微软雅黑");
        settextcolor(RGB(48, 55, 68));
        RECT labelRc{S(74), S(334), S(138), S(378)};
        drawtext(L"输入：", &labelRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        std::wstring expr = engine_.currentExpression();
        RECT exprRc{S(138), S(334), S(654), S(378)};
        if (expr.empty()) {
            settextcolor(RGB(145, 155, 174));
            settextstyle(S(17), 0, L"微软雅黑");
            drawtext(L"点击卡片或键盘盲打：A / 2-9 / 0(10) / J / Q / K + - * / ( )，Enter 提交",
                     &exprRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        } else {
            settextcolor(RGB(28, 72, 198));
            settextstyle(S(22), 0, L"微软雅黑");
            drawtext(expr.c_str(), &exprRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }

        btnReset_.draw(btnReset_.hitTest(mouseX_, mouseY_));
        btnDelete_.draw(btnDelete_.hitTest(mouseX_, mouseY_));
        btnSubmit_.label = roundScored_ ? L"下一题 (Enter)" : L"提 交 (Enter)";
        btnSubmit_.draw(btnSubmit_.hitTest(mouseX_, mouseY_));
        btnRules_.draw(btnRules_.hitTest(mouseX_, mouseY_));
        btnNext_.draw(btnNext_.hitTest(mouseX_, mouseY_));

        setfillcolor(RGB(255, 255, 255));
        setlinecolor(RGB(205, 213, 226));
        fillroundrect(S(60), S(448), S(668), S(556), S(10), S(10));

        settextstyle(S(18), 0, L"微软雅黑");
        int textY = 458;

        if (engine_.answerSubmitted()) {
            settextcolor(engine_.answerCorrect() ? RGB(24, 145, 58) : RGB(212, 42, 48));
            std::wstring msg = engine_.feedback();
            if (engine_.answerCorrect()) {
                msg += L"  （按 Enter 进入下一题）";
            }
            if (!engine_.lastSteps().empty()) {
                msg += L"\n步骤：" + engine_.lastSteps();
            }
            RECT fbRc{S(76), S(textY), S(652), S(textY + 46)};
            drawtext(msg.c_str(), &fbRc, DT_LEFT | DT_WORDBREAK);
            textY += 50;
        }

        const SolutionStep* sol = engine_.activeSolution();
        if (engine_.hintLevel() > 0 && sol != nullptr) {
            settextcolor(RGB(156, 102, 14));
            std::wstring hintText;
            if (engine_.hintLevel() == 1) {
                hintText = L"提示（关键一步）：" + sol->firstHint + L"    （再按 H 或点「提示」查看完整解）";
            } else {
                std::wstring idxTag = std::to_wstring(engine_.currentSolutionIndex() + 1) +
                                      L"/" + std::to_wstring(engine_.solutions().size());
                hintText = L"参考解 [" + idxTag + L"]：" + sol->expr + L" = 24\n步骤：" + sol->steps;
            }
            RECT hintRc{S(76), S(textY), S(652), S(548)};
            drawtext(hintText.c_str(), &hintRc, DT_LEFT | DT_WORDBREAK);
        } else if (!engine_.answerSubmitted()) {
            settextcolor(RGB(128, 138, 156));
            std::wstring info = L"当前牌组共有 " + std::to_wstring(engine_.solutions().size()) +
                                L" 种去重参考解（按直觉最优排序）。按 H 获取提示，按 N 换新牌。";
            RECT idleRc{S(76), S(464), S(652), S(542)};
            drawtext(info.c_str(), &idleRc, DT_LEFT | DT_WORDBREAK);
        }
    }
};

}  // namespace

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    double dpiScale = enableHighDpiAndGetScale();
    Calc24App app(dpiScale);
    app.run();
    return 0;
}
