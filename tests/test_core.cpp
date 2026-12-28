#include "calc24_core.h"

#include <cstdio>
#include <iostream>
#include <set>
#include <string>
#include <vector>

using namespace calc24;

static int g_passed = 0;
static int g_failed = 0;

#define CHECK(cond, msg)                                                      \
    do {                                                                      \
        if (cond) {                                                           \
            ++g_passed;                                                       \
        } else {                                                              \
            ++g_failed;                                                       \
            std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")\n";  \
        }                                                                     \
    } while (0)

void testFractionExactArithmetic() {
    Fraction a(8, 3);
    Fraction b = Fraction(3) - a;
    CHECK(b.num == 1 && b.den == 3, "3 - 8/3 must be exact 1/3");
    CHECK(b.toString() == L"1/3", "1/3 string format");
    Fraction c = Fraction(8) / b;
    CHECK(c == TARGET_VALUE && c.isInteger(), "8 / (1/3) must be exact 24");

    Fraction neg(-6, 4);
    CHECK(neg.num == -3 && neg.den == 2 && neg.isNegative(), "-6/4 reduces to -3/2");
    CHECK(neg.toOperandString() == L"(-3/2)", "negative fraction operand wraps in parens");
}

void testDuplicateCardsAndReverseDiv() {
    std::vector<SolutionStep> sols;
    findSolutions({3, 3, 8, 8}, sols);
    CHECK(!sols.empty(), "3,3,8,8 must be solvable");
    if (!sols.empty()) {
        auto eval = evaluateExpression(sols[0].expr, {3, 3, 8, 8});
        CHECK(eval.valid && eval.value == TARGET_VALUE, "3,3,8,8 solution evaluates to exact 24");
        CHECK(sols[0].expr == L"8 / (3 - 8 / 3)", "3,3,8,8 minimal paren formatting");
        CHECK(sols[0].steps.find(L"8/3") != std::wstring::npos, "steps display exact fraction 8/3");
        CHECK(sols[0].steps.find(L"1/3") != std::wstring::npos, "steps display exact fraction 1/3");
    }

    findSolutions({6, 6, 6, 6}, sols);
    CHECK(!sols.empty(), "6,6,6,6 must be solvable");
    if (!sols.empty()) {
        CHECK(sols[0].expr == L"6 + 6 + 6 + 6", "6,6,6,6 best solution has zero redundant parens");
        CHECK(sols[0].parenCount == 0 && sols[0].fractionSteps == 0, "6,6,6,6 zero parens and integer-only");
    }

    findSolutions({1, 3, 4, 6}, sols);
    CHECK(!sols.empty(), "1,3,4,6 must be solvable");
    CHECK(requiresFractionSolution(sols), "1,3,4,6 must be detected as fraction-required");

    findSolutions({1, 4, 5, 6}, sols);
    CHECK(!sols.empty(), "1,4,5,6 must be solvable");
    CHECK(requiresFractionSolution(sols), "1,4,5,6 must be detected as fraction-required");
}

void testSmartDifficultyClassification() {
    // 1,3,4,6 is fraction-only: must NEVER qualify as EASY or MEDIUM, MUST qualify as HARD!
    std::vector<SolutionStep> hardSols;
    findSolutions({1, 3, 4, 6}, hardSols);
    CHECK(!matchesSmartDifficulty({1, 3, 4, 6}, hardSols, Difficulty::EASY),
          "1,3,4,6 must NOT leak into EASY");
    CHECK(!matchesSmartDifficulty({1, 3, 4, 6}, hardSols, Difficulty::MEDIUM),
          "1,3,4,6 must NOT leak into MEDIUM");
    CHECK(matchesSmartDifficulty({1, 3, 4, 6}, hardSols, Difficulty::HARD),
          "1,3,4,6 MUST qualify as HARD");

    // Generated hands across all 3 difficulties must strictly obey their difficulty rules
    GameEngine engine(2025);

    engine.setDifficulty(Difficulty::EASY);
    for (int i = 0; i < 10; ++i) {
        engine.generateCards();
        CHECK(!engine.currentHandRequiresFraction(), "EASY hand must never require fractions");
        CHECK(matchesSmartDifficulty(engine.cards(), engine.solutions(), Difficulty::EASY),
              "EASY hand matches EASY criteria");
    }

    engine.setDifficulty(Difficulty::MEDIUM);
    for (int i = 0; i < 10; ++i) {
        engine.generateCards();
        CHECK(!engine.currentHandRequiresFraction(), "MEDIUM hand must be solvable with integers");
        CHECK(matchesSmartDifficulty(engine.cards(), engine.solutions(), Difficulty::MEDIUM),
              "MEDIUM hand matches MEDIUM criteria");
    }

    engine.setDifficulty(Difficulty::HARD);
    int fractionHardCount = 0;
    for (int i = 0; i < 15; ++i) {
        engine.generateCards();
        CHECK(matchesSmartDifficulty(engine.cards(), engine.solutions(), Difficulty::HARD),
              "HARD hand matches HARD criteria");
        if (engine.currentHandRequiresFraction()) ++fractionHardCount;
    }
    CHECK(fractionHardCount >= 1, "HARD mode should regularly deal true fraction puzzles");
}

void testIntuitiveRankingAndTreeParens() {
    std::vector<SolutionStep> sols;
    findSolutions({1, 2, 3, 5}, sols);
    CHECK(sols.size() >= 2, "1,2,3,5 should have multiple solutions");
    if (!sols.empty()) {
        CHECK(sols[0].fractionSteps == 0, "Best solution avoids fractions");
        CHECK(sols[0].negativeSteps == 0, "Best solution avoids negative intermediates");
    }
    bool foundTree = false;
    for (const auto& s : sols) {
        if (s.expr.find(L") * (") != std::wstring::npos) {
            foundTree = true;
            break;
        }
    }
    CHECK(foundTree, "1,2,3,5 includes (a op b) * (c op d) tree solutions");

    findSolutions({1, 1, 1, 1}, sols);
    CHECK(sols.empty(), "1,1,1,1 must be unsolvable");
}

void testExpressionEvaluator() {
    auto r1 = evaluateExpression(L"(10+2)*(Q/6)", {10, 2, 12, 6});
    CHECK(r1.valid && r1.value == TARGET_VALUE, "(10+2)*(Q/6) == 24");

    auto r2 = evaluateExpression(L"8/(3-8/3)", {3, 3, 8, 8});
    CHECK(r2.valid && r2.value == TARGET_VALUE, "8/(3-8/3) == exact 24");
    CHECK(r2.steps.find(L"8/3") != std::wstring::npos, "evaluator steps use exact fraction");

    auto rZero = evaluateExpression(L"(6-6)/2+4", {6, 6, 2, 4});
    CHECK(rZero.valid && rZero.value == Fraction(4), "0 / 2 must be valid");

    CHECK(!evaluateExpression(L"8/(3-3)+6", {8, 3, 3, 6}).valid, "Division by zero rejected");
    CHECK(!evaluateExpression(L"", {1, 2, 3, 4}).valid, "Empty expression rejected");
    CHECK(!evaluateExpression(L"()", {1, 2, 3, 4}).valid, "Empty parens rejected");
    CHECK(!evaluateExpression(L")1+2+3+4(", {1, 2, 3, 4}).valid, "Reversed parens rejected");
    CHECK(!evaluateExpression(L"1++2+3+4", {1, 2, 3, 4}).valid, "Double operator rejected");
    CHECK(!evaluateExpression(L"(1+2)(3+4)", {1, 2, 3, 4}).valid, "Missing operator rejected");
}

void testKeyboardCardSelectionAndAtomicDelete() {
    GameEngine engine(42);
    engine.loadCustomCards({10, 2, 12, 6});

    std::set<Suit> suitSet(engine.suits().begin(), engine.suits().end());
    CHECK(suitSet.size() == 4, "Each hand has 4 distinct suits");

    CHECK(engine.appendCardByValue(10), "Select 10 by value");
    CHECK(!engine.appendCardByValue(10), "Cannot select 10 twice when only one 10 exists");
    CHECK(engine.currentExpression() == L"10", "Expression should be 10");

    CHECK(engine.deleteLastToken(), "Delete 10 atomically");
    CHECK(engine.currentExpression().empty(), "Expression empty after deleting 10");
    CHECK(engine.appendCardByValue(10), "Card 10 unlocked after delete");

    engine.loadCustomCards({1, 2, 3, 5});
    engine.advanceHint();
    CHECK(engine.hintLevel() == 1, "Hint level 1");
    engine.advanceHint();
    CHECK(engine.hintLevel() == 2 && engine.currentSolutionIndex() == 0, "Hint level 2, solution 0");
    engine.nextSolution();
    CHECK(engine.currentSolutionIndex() == 1, "Cycles to solution 1");
}

void testScoreStorePersistenceAndLeaderboard() {
    const std::wstring testFile = L"_test_scores_tmp.tsv";
    std::remove("_test_scores_tmp.tsv");

    {
        ScoreStore store(testFile);
        store.recordWin(L"测试玩家", 15);
        store.recordWin(L"测试玩家", 9);
        store.recordWin(L"Alice", 12);
        store.recordWin(L"Bob", 20);
        store.recordWin(L"Bob", 8);
    }

    {
        ScoreStore reloaded(testFile);
        CHECK(reloaded.load(), "ScoreStore reloads saved TSV");
        auto board = reloaded.leaderboard();
        CHECK(board.size() == 3, "Leaderboard has 3 players");
        if (board.size() == 3) {
            CHECK(board[0].name == L"Bob" && board[0].completedQuestions == 2 && board[0].bestRoundSeconds == 8,
                  "Bob ranks #1");
            CHECK(board[1].name == L"测试玩家" && board[1].completedQuestions == 2 && board[1].bestRoundSeconds == 9,
                  "CJK username round-trips and ranks #2");
            CHECK(board[2].name == L"Alice" && board[2].completedQuestions == 1,
                  "Alice ranks #3");
        }
    }

    std::remove("_test_scores_tmp.tsv");
}

void testRapidResets() {
    GameEngine engine;
    std::set<std::vector<int>> uniqueHands;
    for (int i = 0; i < 15; ++i) {
        engine.generateCards();
        uniqueHands.insert(engine.cards());
        CHECK(!engine.solutions().empty(), "Generated hand always solvable");
    }
    CHECK(uniqueHands.size() >= 8, "Rapid resets produce varied hands");
}

int main() {
    testFractionExactArithmetic();
    testDuplicateCardsAndReverseDiv();
    testSmartDifficultyClassification();
    testIntuitiveRankingAndTreeParens();
    testExpressionEvaluator();
    testKeyboardCardSelectionAndAtomicDelete();
    testScoreStorePersistenceAndLeaderboard();
    testRapidResets();

    std::cout << "Unit tests finished: " << g_passed << " passed, " << g_failed << " failed.\n";
    return (g_failed == 0) ? 0 : 1;
}
