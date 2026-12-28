#pragma once

#include <random>
#include <string>
#include <vector>

namespace calc24 {

// Exact rational number — eliminates floating-point precision issues
struct Fraction {
    long long num = 0;
    long long den = 1;

    Fraction() = default;
    explicit Fraction(long long n) : num(n), den(1) {}
    Fraction(long long n, long long d);

    void normalize();

    bool isZero() const { return num == 0; }
    bool isInteger() const { return den == 1; }
    bool isNegative() const { return num < 0; }

    Fraction operator+(const Fraction& rhs) const;
    Fraction operator-(const Fraction& rhs) const;
    Fraction operator*(const Fraction& rhs) const;
    Fraction operator/(const Fraction& rhs) const;

    bool operator==(const Fraction& rhs) const { return num == rhs.num && den == rhs.den; }
    bool operator!=(const Fraction& rhs) const { return !(*this == rhs); }

    std::wstring toString() const;
    std::wstring toOperandString() const;
};

inline const Fraction TARGET_VALUE(24, 1);

enum class Difficulty {
    EASY = 0,    // Rich integer solutions, minimal parentheses (1-9)
    MEDIUM = 1,  // Moderate integer solutions (1-10)
    HARD = 2     // Scarce solutions or mandatory fraction puzzles (1-13 / A-K)
};

enum class Suit {
    Spade = 0,
    Heart = 1,
    Club = 2,
    Diamond = 3
};

std::wstring suitSymbol(Suit s);
bool isRedSuit(Suit s);
std::wstring cardToChar(int num);
std::wstring difficultyLabel(Difficulty d);

struct SolutionStep {
    std::wstring expr;
    std::wstring steps;
    std::wstring firstHint;
    int fractionSteps = 0;
    int negativeSteps = 0;
    int parenCount = 0;
    int divCount = 0;
    int opComplexity = 0;
};

struct InputToken {
    std::wstring text;
    int cardIndex = -1;  // >= 0 means one of the 4 cards; -1 means operator/paren
};

struct EvalResult {
    bool valid = false;
    bool cardsMatch = false;
    Fraction value;
    std::wstring steps;
    std::wstring errorMsg;
};

namespace utf8 {
std::string encode(const std::wstring& wstr);
std::wstring decode(const std::string& str);
}  // namespace utf8

// Core expression & solver APIs
bool checkCardsUsed(const std::wstring& expr, const std::vector<int>& cards);
EvalResult evaluateExpression(const std::wstring& expr, const std::vector<int>& cards);
void findSolutions(const std::vector<int>& numbers, std::vector<SolutionStep>& solutions);

// Smart difficulty classification based on solution richness and fraction requirement
bool matchesSmartDifficulty(const std::vector<int>& cards,
                            const std::vector<SolutionStep>& rankedSolutions,
                            Difficulty targetDifficulty);
bool requiresFractionSolution(const std::vector<SolutionStep>& rankedSolutions);

// User persistence & local leaderboard (UTF-8 TSV)
struct UserRecord {
    std::wstring name = L"游客";
    int completedQuestions = 0;
    int totalSeconds = 0;
    int bestRoundSeconds = -1;  // -1 means no solved rounds yet
};

class ScoreStore {
public:
    explicit ScoreStore(std::wstring filePath = L"scores.tsv");

    void setFilePath(const std::wstring& path) { filePath_ = path; }
    const std::wstring& filePath() const { return filePath_; }

    bool load();
    bool save() const;

    UserRecord& getOrCreate(const std::wstring& rawName);
    void recordWin(const std::wstring& name, int roundSeconds);
    void addElapsedTime(const std::wstring& name, int extraSeconds);
    std::vector<UserRecord> leaderboard() const;

private:
    std::wstring filePath_;
    std::vector<UserRecord> records_;

    static std::wstring sanitizeName(const std::wstring& raw);
};

// Game engine managing smart card dealing, suits, token buffer, and multi-solution hints
class GameEngine {
public:
    GameEngine();
    explicit GameEngine(unsigned int fixedSeed);

    void setDifficulty(Difficulty diff) { difficulty_ = diff; }
    Difficulty difficulty() const { return difficulty_; }

    void generateCards();
    void loadCustomCards(const std::vector<int>& customCards);
    void resetRoundState();

    bool appendCard(int cardIndex);
    bool appendCardByValue(int value);
    void appendOperator(const std::wstring& op);
    bool deleteLastToken();
    void clearInput();

    std::wstring currentExpression() const;
    bool submitAnswer();

    void advanceHint();
    void nextSolution();
    const SolutionStep* activeSolution() const;

    const std::vector<int>& cards() const { return cards_; }
    const std::vector<Suit>& suits() const { return suits_; }
    const std::vector<bool>& cardUsed() const { return cardUsed_; }
    const std::vector<SolutionStep>& solutions() const { return solutions_; }
    int hintLevel() const { return hintLevel_; }
    size_t currentSolutionIndex() const { return currentSolutionIdx_; }
    bool answerSubmitted() const { return answerSubmitted_; }
    bool answerCorrect() const { return answerCorrect_; }
    const std::wstring& feedback() const { return feedback_; }
    const std::wstring& lastSteps() const { return lastSteps_; }
    bool currentHandRequiresFraction() const { return requiresFractionSolution(solutions_); }

private:
    std::mt19937 rng_;
    Difficulty difficulty_ = Difficulty::EASY;
    std::vector<int> cards_{1, 2, 3, 4};
    std::vector<Suit> suits_{Suit::Spade, Suit::Heart, Suit::Club, Suit::Diamond};
    std::vector<bool> cardUsed_{false, false, false, false};
    std::vector<InputToken> tokens_;
    std::vector<SolutionStep> solutions_;
    int hintLevel_ = 0;  // 0 = none, 1 = first step hint, 2 = full solution
    size_t currentSolutionIdx_ = 0;
    bool answerSubmitted_ = false;
    bool answerCorrect_ = false;
    std::wstring feedback_;
    std::wstring lastSteps_;

    void shuffleSuits();
};

}  // namespace calc24
