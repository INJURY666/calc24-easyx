#include "calc24_core.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cwctype>
#include <fstream>
#include <numeric>
#include <unordered_set>
#include <utility>

namespace calc24 {

// ============================================================================
// Fraction implementation
// ============================================================================
Fraction::Fraction(long long n, long long d) : num(n), den(d) {
    normalize();
}

void Fraction::normalize() {
    if (den == 0) return;
    if (den < 0) {
        num = -num;
        den = -den;
    }
    if (num == 0) {
        den = 1;
        return;
    }
    long long g = std::gcd(std::llabs(num), den);
    if (g > 1) {
        num /= g;
        den /= g;
    }
}

Fraction Fraction::operator+(const Fraction& rhs) const {
    long long g = std::gcd(den, rhs.den);
    long long n = num * (rhs.den / g) + rhs.num * (den / g);
    long long d = (den / g) * rhs.den;
    return Fraction(n, d);
}

Fraction Fraction::operator-(const Fraction& rhs) const {
    long long g = std::gcd(den, rhs.den);
    long long n = num * (rhs.den / g) - rhs.num * (den / g);
    long long d = (den / g) * rhs.den;
    return Fraction(n, d);
}

Fraction Fraction::operator*(const Fraction& rhs) const {
    long long g1 = std::gcd(std::llabs(num), rhs.den);
    long long g2 = std::gcd(std::llabs(rhs.num), den);
    return Fraction((num / g1) * (rhs.num / g2), (den / g2) * (rhs.den / g1));
}

Fraction Fraction::operator/(const Fraction& rhs) const {
    long long g1 = std::gcd(std::llabs(num), std::llabs(rhs.num));
    long long g2 = std::gcd(den, rhs.den);
    return Fraction((num / g1) * (rhs.den / g2), (den / g2) * (rhs.num / g1));
}

std::wstring Fraction::toString() const {
    if (den == 1) return std::to_wstring(num);
    return std::to_wstring(num) + L"/" + std::to_wstring(den);
}

std::wstring Fraction::toOperandString() const {
    if (!isInteger() || isNegative()) {
        return L"(" + toString() + L")";
    }
    return toString();
}

// ============================================================================
// Card / Suit / Difficulty display helpers
// ============================================================================
std::wstring suitSymbol(Suit s) {
    switch (s) {
        case Suit::Spade:   return L"♠";
        case Suit::Heart:   return L"♥";
        case Suit::Club:    return L"♣";
        case Suit::Diamond: return L"♦";
    }
    return L"♠";
}

bool isRedSuit(Suit s) {
    return s == Suit::Heart || s == Suit::Diamond;
}

std::wstring cardToChar(int num) {
    switch (num) {
        case 1:  return L"A";
        case 11: return L"J";
        case 12: return L"Q";
        case 13: return L"K";
        default: return std::to_wstring(num);
    }
}

std::wstring difficultyLabel(Difficulty d) {
    switch (d) {
        case Difficulty::EASY:   return L"简单";
        case Difficulty::MEDIUM: return L"中等";
        case Difficulty::HARD:   return L"困难";
    }
    return L"简单";
}

// ============================================================================
// Portable UTF-8 <-> std::wstring helpers
// ============================================================================
namespace utf8 {

std::string encode(const std::wstring& wstr) {
    std::string out;
    out.reserve(wstr.size() * 2);
    for (size_t i = 0; i < wstr.size(); ++i) {
        uint32_t cp = static_cast<uint32_t>(wstr[i]);
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < wstr.size()) {
            uint32_t low = static_cast<uint32_t>(wstr[i + 1]);
            if (low >= 0xDC00 && low <= 0xDFFF) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                ++i;
            }
        }
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }
    return out;
}

std::wstring decode(const std::string& str) {
    std::wstring out;
    size_t i = 0;
    const size_t n = str.size();
    while (i < n) {
        unsigned char c = static_cast<unsigned char>(str[i]);
        uint32_t cp = 0;
        if (c < 0x80) {
            cp = c;
            ++i;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < n) {
            cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(str[i + 1]) & 0x3F);
            i += 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < n) {
            cp = ((c & 0x0F) << 12) |
                 ((static_cast<unsigned char>(str[i + 1]) & 0x3F) << 6) |
                 (static_cast<unsigned char>(str[i + 2]) & 0x3F);
            i += 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < n) {
            cp = ((c & 0x07) << 18) |
                 ((static_cast<unsigned char>(str[i + 1]) & 0x3F) << 12) |
                 ((static_cast<unsigned char>(str[i + 2]) & 0x3F) << 6) |
                 (static_cast<unsigned char>(str[i + 3]) & 0x3F);
            i += 4;
        } else {
            ++i;
            continue;
        }
        if (cp <= 0xFFFF) {
            out.push_back(static_cast<wchar_t>(cp));
        } else {
            cp -= 0x10000;
            out.push_back(static_cast<wchar_t>(0xD800 | (cp >> 10)));
            out.push_back(static_cast<wchar_t>(0xDC00 | (cp & 0x3FF)));
        }
    }
    return out;
}

}  // namespace utf8

// ============================================================================
// Recursive-Descent Expression Evaluator & Minimal-Paren DFS Solver
// ============================================================================
namespace {

enum class TokType { Number, Plus, Minus, Mul, Div, LParen, RParen, End };

struct Tok {
    TokType type = TokType::End;
    int numVal = 0;
};

bool tokenize(const std::wstring& expr, std::vector<Tok>& outTokens, std::vector<int>& outNumbers, std::wstring& err) {
    outTokens.clear();
    outNumbers.clear();
    size_t i = 0;
    const size_t n = expr.size();

    while (i < n) {
        wchar_t ch = expr[i];
        if (std::iswspace(ch)) {
            ++i;
            continue;
        }
        if (ch == L'+') {
            outTokens.push_back({TokType::Plus, 0});
            ++i;
        } else if (ch == L'-') {
            outTokens.push_back({TokType::Minus, 0});
            ++i;
        } else if (ch == L'*' || ch == L'×') {
            outTokens.push_back({TokType::Mul, 0});
            ++i;
        } else if (ch == L'/' || ch == L'÷') {
            outTokens.push_back({TokType::Div, 0});
            ++i;
        } else if (ch == L'(' || ch == L'（') {
            outTokens.push_back({TokType::LParen, 0});
            ++i;
        } else if (ch == L')' || ch == L'）') {
            outTokens.push_back({TokType::RParen, 0});
            ++i;
        } else if (ch == L'A' || ch == L'a') {
            outTokens.push_back({TokType::Number, 1});
            outNumbers.push_back(1);
            ++i;
        } else if (ch == L'J' || ch == L'j') {
            outTokens.push_back({TokType::Number, 11});
            outNumbers.push_back(11);
            ++i;
        } else if (ch == L'Q' || ch == L'q') {
            outTokens.push_back({TokType::Number, 12});
            outNumbers.push_back(12);
            ++i;
        } else if (ch == L'K' || ch == L'k') {
            outTokens.push_back({TokType::Number, 13});
            outNumbers.push_back(13);
            ++i;
        } else if (std::iswdigit(ch)) {
            int val = 0;
            size_t start = i;
            while (i < n && std::iswdigit(expr[i])) {
                val = val * 10 + (expr[i] - L'0');
                ++i;
                if (val > 100) {
                    err = L"表达式包含非法数字";
                    return false;
                }
            }
            if ((i - start > 1 && expr[start] == L'0') || val < 1 || val > 13) {
                err = L"数字超出扑克牌范围(1-13)";
                return false;
            }
            outTokens.push_back({TokType::Number, val});
            outNumbers.push_back(val);
        } else {
            err = L"表达式包含非法字符";
            return false;
        }
    }

    outTokens.push_back({TokType::End, 0});
    return true;
}

class Parser {
public:
    explicit Parser(const std::vector<Tok>& tokens) : tokens_(tokens) {}

    bool parse(Fraction& outVal, std::wstring& outSteps, std::wstring& err) {
        if (peek().type == TokType::End) {
            err = L"表达式不能为空";
            return false;
        }
        Fraction val;
        if (!parseExpr(val, err)) return false;
        if (peek().type != TokType::End) {
            err = L"表达式语法错误（多余括号或缺少运算符）";
            return false;
        }
        outVal = val;
        outSteps = steps_;
        return true;
    }

private:
    const std::vector<Tok>& tokens_;
    size_t pos_ = 0;
    std::wstring steps_;

    const Tok& peek() const { return tokens_[pos_]; }
    const Tok& advance() { return tokens_[pos_++]; }

    void appendStep(const Fraction& a, wchar_t op, const Fraction& b, const Fraction& res) {
        if (!steps_.empty()) steps_ += L"; ";
        steps_ += a.toOperandString() + L" " + op + L" " + b.toOperandString() + L" = " + res.toString();
    }

    bool parseExpr(Fraction& out, std::wstring& err) {
        if (!parseTerm(out, err)) return false;
        while (peek().type == TokType::Plus || peek().type == TokType::Minus) {
            TokType op = advance().type;
            Fraction rhs;
            if (!parseTerm(rhs, err)) return false;
            Fraction res = (op == TokType::Plus) ? (out + rhs) : (out - rhs);
            appendStep(out, (op == TokType::Plus) ? L'+' : L'-', rhs, res);
            out = res;
        }
        return true;
    }

    bool parseTerm(Fraction& out, std::wstring& err) {
        if (!parseFactor(out, err)) return false;
        while (peek().type == TokType::Mul || peek().type == TokType::Div) {
            TokType op = advance().type;
            Fraction rhs;
            if (!parseFactor(rhs, err)) return false;
            if (op == TokType::Div) {
                if (rhs.isZero()) {
                    err = L"运算中出现除数为 0";
                    return false;
                }
                Fraction res = out / rhs;
                appendStep(out, L'/', rhs, res);
                out = res;
            } else {
                Fraction res = out * rhs;
                appendStep(out, L'*', rhs, res);
                out = res;
            }
        }
        return true;
    }

    bool parseFactor(Fraction& out, std::wstring& err) {
        if (peek().type == TokType::Number) {
            out = Fraction(advance().numVal);
            return true;
        }
        if (peek().type == TokType::LParen) {
            advance();
            if (!parseExpr(out, err)) return false;
            if (peek().type != TokType::RParen) {
                err = L"括号不匹配：缺少右括号";
                return false;
            }
            advance();
            return true;
        }
        err = L"表达式语法错误（缺少数字或运算符位置不当）";
        return false;
    }
};

struct SearchItem {
    Fraction value;
    std::wstring expr;
    int prec = 3;  // 3 = atomic, 2 = * or /, 1 = + or -
};

std::wstring wrapIf(const SearchItem& item, bool needParen) {
    return needParen ? (L"(" + item.expr + L")") : item.expr;
}

int countParens(const std::wstring& s) {
    int c = 0;
    for (wchar_t ch : s) {
        if (ch == L'(') ++c;
    }
    return c;
}

void solveDFS(
    const std::vector<SearchItem>& items,
    std::vector<std::wstring>& stepTrace,
    int fracSteps,
    int negSteps,
    int divCount,
    int opComplexity,
    std::unordered_set<std::wstring>& seenExprs,
    std::vector<SolutionStep>& solutions
) {
    if (items.size() == 1) {
        if (items[0].value == TARGET_VALUE) {
            const std::wstring& finalExpr = items[0].expr;
            if (seenExprs.insert(finalExpr).second) {
                std::wstring joinedSteps;
                for (size_t k = 0; k < stepTrace.size(); ++k) {
                    if (k > 0) joinedSteps += L"; ";
                    joinedSteps += stepTrace[k];
                }
                SolutionStep sol;
                sol.expr = finalExpr;
                sol.steps = joinedSteps;
                sol.firstHint = stepTrace.empty() ? finalExpr : stepTrace[0];
                sol.fractionSteps = fracSteps;
                sol.negativeSteps = negSteps;
                sol.parenCount = countParens(finalExpr);
                sol.divCount = divCount;
                sol.opComplexity = opComplexity;
                solutions.push_back(std::move(sol));
            }
        }
        return;
    }

    const size_t n = items.size();
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = i + 1; j < n; ++j) {
            std::vector<SearchItem> rest;
            rest.reserve(n - 1);
            for (size_t k = 0; k < n; ++k) {
                if (k != i && k != j) rest.push_back(items[k]);
            }

            const SearchItem& a = items[i];
            const SearchItem& b = items[j];

            auto tryCombine = [&](const Fraction& res, const std::wstring& expr, int prec, wchar_t op,
                                  const Fraction& lhsVal, const Fraction& rhsVal) {
                std::wstring step = lhsVal.toOperandString() + L" " + op + L" " +
                                    rhsVal.toOperandString() + L" = " + res.toString();
                int nextFrac = fracSteps + (res.isInteger() ? 0 : 1);
                int nextNeg = negSteps + (res.isNegative() ? 1 : 0);
                int nextDiv = divCount + (op == L'/' ? 1 : 0);
                int opCost = (op == L'+') ? 0 : (op == L'-' ? 1 : (op == L'*' ? 2 : 4));

                rest.push_back({res, expr, prec});
                stepTrace.push_back(step);
                solveDFS(rest, stepTrace, nextFrac, nextNeg, nextDiv, opComplexity + opCost, seenExprs, solutions);
                stepTrace.pop_back();
                rest.pop_back();
            };

            tryCombine(a.value + b.value, a.expr + L" + " + b.expr, 1, L'+', a.value, b.value);

            tryCombine(a.value * b.value,
                       wrapIf(a, a.prec == 1) + L" * " + wrapIf(b, b.prec == 1),
                       2, L'*', a.value, b.value);

            tryCombine(a.value - b.value,
                       a.expr + L" - " + wrapIf(b, b.prec == 1),
                       1, L'-', a.value, b.value);

            if (a.value != b.value) {
                tryCombine(b.value - a.value,
                           b.expr + L" - " + wrapIf(a, a.prec == 1),
                           1, L'-', b.value, a.value);
            }

            if (!b.value.isZero()) {
                tryCombine(a.value / b.value,
                           wrapIf(a, a.prec == 1) + L" / " + wrapIf(b, b.prec <= 2),
                           2, L'/', a.value, b.value);
            }

            if (!a.value.isZero() && a.value != b.value) {
                tryCombine(b.value / a.value,
                           wrapIf(b, b.prec == 1) + L" / " + wrapIf(a, a.prec <= 2),
                           2, L'/', b.value, a.value);
            }
        }
    }
}

}  // namespace

bool checkCardsUsed(const std::wstring& expr, const std::vector<int>& cards) {
    std::vector<Tok> tokens;
    std::vector<int> used;
    std::wstring err;
    if (!tokenize(expr, tokens, used, err)) return false;
    if (used.size() != cards.size()) return false;
    std::vector<int> expected = cards;
    std::sort(used.begin(), used.end());
    std::sort(expected.begin(), expected.end());
    return used == expected;
}

EvalResult evaluateExpression(const std::wstring& expr, const std::vector<int>& cards) {
    EvalResult result;
    std::vector<Tok> tokens;
    std::vector<int> used;
    if (!tokenize(expr, tokens, used, result.errorMsg)) {
        return result;
    }

    std::vector<int> sortedUsed = used;
    std::vector<int> sortedCards = cards;
    std::sort(sortedUsed.begin(), sortedUsed.end());
    std::sort(sortedCards.begin(), sortedCards.end());
    if (sortedUsed != sortedCards) {
        result.cardsMatch = false;
        result.errorMsg = L"必须恰好使用全部 4 张卡片且每张仅用一次";
        return result;
    }
    result.cardsMatch = true;

    Parser parser(tokens);
    if (!parser.parse(result.value, result.steps, result.errorMsg)) {
        return result;
    }

    result.valid = true;
    return result;
}

void findSolutions(const std::vector<int>& numbers, std::vector<SolutionStep>& solutions) {
    solutions.clear();
    if (numbers.empty()) return;

    std::vector<SearchItem> initial;
    initial.reserve(numbers.size());
    for (int num : numbers) {
        initial.push_back({Fraction(num), cardToChar(num), 3});
    }

    std::vector<std::wstring> stepTrace;
    std::unordered_set<std::wstring> seenExprs;
    solveDFS(initial, stepTrace, 0, 0, 0, 0, seenExprs, solutions);

    std::sort(solutions.begin(), solutions.end(), [](const SolutionStep& x, const SolutionStep& y) {
        if (x.fractionSteps != y.fractionSteps) return x.fractionSteps < y.fractionSteps;
        if (x.negativeSteps != y.negativeSteps) return x.negativeSteps < y.negativeSteps;
        if (x.parenCount != y.parenCount) return x.parenCount < y.parenCount;
        if (x.divCount != y.divCount) return x.divCount < y.divCount;
        if (x.opComplexity != y.opComplexity) return x.opComplexity < y.opComplexity;
        if (x.expr.size() != y.expr.size()) return x.expr.size() < y.expr.size();
        return x.expr < y.expr;
    });
}

// ============================================================================
// Smart Difficulty Classification
// ============================================================================
bool requiresFractionSolution(const std::vector<SolutionStep>& rankedSolutions) {
    return !rankedSolutions.empty() && rankedSolutions[0].fractionSteps > 0;
}

bool matchesSmartDifficulty(const std::vector<int>& cards,
                            const std::vector<SolutionStep>& rankedSolutions,
                            Difficulty targetDifficulty) {
    if (rankedSolutions.empty()) return false;
    const SolutionStep& best = rankedSolutions[0];

    bool hasFaceCard = false;
    for (int c : cards) {
        if (c >= 11) hasFaceCard = true;
    }

    switch (targetDifficulty) {
        case Difficulty::EASY:
            // Must have intuitive pure-integer, non-negative solution with abundant paths
            // Prevents nasty fraction-only puzzles like {1, 3, 4, 6} from leaking into EASY!
            return best.fractionSteps == 0 &&
                   best.negativeSteps == 0 &&
                   best.parenCount <= 1 &&
                   rankedSolutions.size() >= 6;

        case Difficulty::MEDIUM:
            // Solvable with integers, moderate solution count (requires real thought, not trivial)
            return best.fractionSteps == 0 &&
                   rankedSolutions.size() >= 2 &&
                   rankedSolutions.size() <= 14;

        case Difficulty::HARD:
            // Either requires fraction intermediates (like 3,3,8,8 or 1,3,4,6),
            // OR has scarce solutions (<= 4) with face cards / parentheses / division
            if (best.fractionSteps > 0) return true;
            return rankedSolutions.size() <= 4 && (hasFaceCard || best.parenCount >= 1 || best.divCount >= 1);
    }
    return true;
}

// ============================================================================
// ScoreStore implementation
// ============================================================================
ScoreStore::ScoreStore(std::wstring filePath) : filePath_(std::move(filePath)) {}

std::wstring ScoreStore::sanitizeName(const std::wstring& raw) {
    std::wstring out;
    for (wchar_t ch : raw) {
        if (ch == L'\t' || ch == L'\r' || ch == L'\n') continue;
        out.push_back(ch);
    }
    while (!out.empty() && std::iswspace(out.front())) out.erase(out.begin());
    while (!out.empty() && std::iswspace(out.back())) out.pop_back();
    return out;
}

bool ScoreStore::load() {
    records_.clear();
    std::ifstream ifs(filePath_, std::ios::binary);
    if (!ifs.is_open()) return false;

    std::string line;
    while (std::getline(ifs, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;

        std::vector<std::string> cols;
        size_t start = 0;
        while (true) {
            size_t tab = line.find('\t', start);
            if (tab == std::string::npos) {
                cols.push_back(line.substr(start));
                break;
            }
            cols.push_back(line.substr(start, tab - start));
            start = tab + 1;
        }
        if (cols.size() < 4) continue;

        try {
            UserRecord rec;
            rec.name = utf8::decode(cols[0]);
            rec.completedQuestions = std::stoi(cols[1]);
            rec.totalSeconds = std::stoi(cols[2]);
            rec.bestRoundSeconds = std::stoi(cols[3]);
            if (!rec.name.empty()) {
                records_.push_back(std::move(rec));
            }
        } catch (...) {
            continue;
        }
    }
    return true;
}

bool ScoreStore::save() const {
    std::ofstream ofs(filePath_, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return false;
    ofs << "# name\tcompleted\ttotal_sec\tbest_sec\n";
    for (const auto& rec : records_) {
        std::wstring cleanName = sanitizeName(rec.name);
        ofs << utf8::encode(cleanName) << '\t'
            << rec.completedQuestions << '\t'
            << rec.totalSeconds << '\t'
            << rec.bestRoundSeconds << '\n';
    }
    return ofs.good();
}

UserRecord& ScoreStore::getOrCreate(const std::wstring& rawName) {
    std::wstring clean = sanitizeName(rawName);
    if (clean.empty()) clean = L"游客";
    for (auto& rec : records_) {
        if (rec.name == clean) return rec;
    }
    records_.push_back({clean, 0, 0, -1});
    return records_.back();
}

void ScoreStore::recordWin(const std::wstring& name, int roundSeconds) {
    if (roundSeconds < 0) roundSeconds = 0;
    UserRecord& rec = getOrCreate(name);
    rec.completedQuestions += 1;
    rec.totalSeconds += roundSeconds;
    if (rec.bestRoundSeconds < 0 || roundSeconds < rec.bestRoundSeconds) {
        rec.bestRoundSeconds = roundSeconds;
    }
    save();
}

void ScoreStore::addElapsedTime(const std::wstring& name, int extraSeconds) {
    if (extraSeconds <= 0) return;
    UserRecord& rec = getOrCreate(name);
    rec.totalSeconds += extraSeconds;
    save();
}

std::vector<UserRecord> ScoreStore::leaderboard() const {
    std::vector<UserRecord> sorted = records_;
    std::sort(sorted.begin(), sorted.end(), [](const UserRecord& a, const UserRecord& b) {
        if (a.completedQuestions != b.completedQuestions) {
            return a.completedQuestions > b.completedQuestions;
        }
        int bestA = (a.bestRoundSeconds < 0) ? 1000000000 : a.bestRoundSeconds;
        int bestB = (b.bestRoundSeconds < 0) ? 1000000000 : b.bestRoundSeconds;
        if (bestA != bestB) return bestA < bestB;
        if (a.totalSeconds != b.totalSeconds) return a.totalSeconds < b.totalSeconds;
        return a.name < b.name;
    });
    return sorted;
}

// ============================================================================
// GameEngine implementation
// ============================================================================
GameEngine::GameEngine() {
    std::random_device rd;
    auto seed = static_cast<unsigned long long>(rd()) ^
                static_cast<unsigned long long>(
                    std::chrono::high_resolution_clock::now().time_since_epoch().count());
    rng_.seed(static_cast<unsigned int>(seed));
}

GameEngine::GameEngine(unsigned int fixedSeed) : rng_(fixedSeed) {}

void GameEngine::generateCards() {
    int maxVal = 9;
    if (difficulty_ == Difficulty::MEDIUM) maxVal = 10;
    else if (difficulty_ == Difficulty::HARD) maxVal = 13;

    // In HARD mode, occasionally target a true fraction-only puzzle (~30%)
    bool preferFractionOnly = false;
    if (difficulty_ == Difficulty::HARD) {
        std::uniform_int_distribution<int> pct(0, 99);
        preferFractionOnly = (pct(rng_) < 30);
    }

    std::uniform_int_distribution<int> dist(1, maxVal);
    std::vector<int> candidate(4);
    std::vector<SolutionStep> found;

    std::vector<int> fallbackCards;
    std::vector<SolutionStep> fallbackSols;

    for (int attempt = 0; attempt < 2500; ++attempt) {
        for (int i = 0; i < 4; ++i) candidate[i] = dist(rng_);
        if (candidate == cards_ && attempt < 200) continue;

        findSolutions(candidate, found);
        if (found.empty()) continue;

        if (fallbackCards.empty() && matchesSmartDifficulty(candidate, found, difficulty_)) {
            fallbackCards = candidate;
            fallbackSols = found;
        }

        if (preferFractionOnly && attempt < 800) {
            if (requiresFractionSolution(found)) {
                cards_ = candidate;
                solutions_ = std::move(found);
                shuffleSuits();
                resetRoundState();
                return;
            }
            continue;
        }

        if (matchesSmartDifficulty(candidate, found, difficulty_)) {
            cards_ = candidate;
            solutions_ = std::move(found);
            shuffleSuits();
            resetRoundState();
            return;
        }
    }

    if (!fallbackCards.empty()) {
        cards_ = std::move(fallbackCards);
        solutions_ = std::move(fallbackSols);
        shuffleSuits();
        resetRoundState();
    }
}

void GameEngine::loadCustomCards(const std::vector<int>& customCards) {
    cards_ = customCards;
    findSolutions(cards_, solutions_);
    shuffleSuits();
    resetRoundState();
}

void GameEngine::resetRoundState() {
    tokens_.clear();
    cardUsed_.assign(cards_.size(), false);
    hintLevel_ = 0;
    currentSolutionIdx_ = 0;
    answerSubmitted_ = false;
    answerCorrect_ = false;
    feedback_.clear();
    lastSteps_.clear();
}

bool GameEngine::appendCard(int cardIndex) {
    if (cardIndex < 0 || cardIndex >= static_cast<int>(cards_.size())) return false;
    if (cardUsed_[cardIndex]) return false;
    cardUsed_[cardIndex] = true;
    tokens_.push_back({cardToChar(cards_[cardIndex]), cardIndex});
    answerSubmitted_ = false;
    return true;
}

bool GameEngine::appendCardByValue(int value) {
    for (int i = 0; i < static_cast<int>(cards_.size()); ++i) {
        if (!cardUsed_[i] && cards_[i] == value) {
            return appendCard(i);
        }
    }
    return false;
}

void GameEngine::appendOperator(const std::wstring& op) {
    tokens_.push_back({op, -1});
    answerSubmitted_ = false;
}

bool GameEngine::deleteLastToken() {
    if (tokens_.empty()) return false;
    InputToken last = tokens_.back();
    tokens_.pop_back();
    if (last.cardIndex >= 0 && last.cardIndex < static_cast<int>(cardUsed_.size())) {
        cardUsed_[last.cardIndex] = false;
    }
    answerSubmitted_ = false;
    return true;
}

void GameEngine::clearInput() {
    tokens_.clear();
    cardUsed_.assign(cards_.size(), false);
    answerSubmitted_ = false;
}

std::wstring GameEngine::currentExpression() const {
    std::wstring expr;
    for (const auto& t : tokens_) {
        expr += t.text;
    }
    return expr;
}

bool GameEngine::submitAnswer() {
    answerSubmitted_ = true;
    std::wstring expr = currentExpression();
    EvalResult res = evaluateExpression(expr, cards_);
    if (!res.valid) {
        answerCorrect_ = false;
        feedback_ = res.errorMsg;
        lastSteps_.clear();
        return false;
    }
    lastSteps_ = res.steps;
    if (res.value == TARGET_VALUE) {
        answerCorrect_ = true;
        feedback_ = L"回答正确！结果精确等于 24";
        return true;
    }
    answerCorrect_ = false;
    feedback_ = L"计算结果为 " + res.value.toString() + L"，不等于 24";
    return false;
}

void GameEngine::advanceHint() {
    if (solutions_.empty()) return;
    if (hintLevel_ < 2) {
        ++hintLevel_;
    } else if (solutions_.size() > 1) {
        currentSolutionIdx_ = (currentSolutionIdx_ + 1) % solutions_.size();
    }
}

void GameEngine::nextSolution() {
    if (solutions_.empty()) return;
    if (hintLevel_ < 2) {
        hintLevel_ = 2;
    } else if (solutions_.size() > 1) {
        currentSolutionIdx_ = (currentSolutionIdx_ + 1) % solutions_.size();
    }
}

const SolutionStep* GameEngine::activeSolution() const {
    if (solutions_.empty()) return nullptr;
    return &solutions_[currentSolutionIdx_ % solutions_.size()];
}

void GameEngine::shuffleSuits() {
    suits_ = {Suit::Spade, Suit::Heart, Suit::Club, Suit::Diamond};
    std::shuffle(suits_.begin(), suits_.end(), rng_);
}

}  // namespace calc24
