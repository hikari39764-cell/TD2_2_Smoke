#include "RankingBoard.h"

#include <algorithm>
#include <cmath>
#include <string_view>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Game/Ui.h"
#include "HIKARI/Project/ActionViews.h"
#include "../Flow/BattleClock.h"
#include "../Ui/SpriteFont.h"
#include "../Ui/SpriteText.h"

namespace Project_TD2_2 {
namespace {

constexpr float kScreenWidth = 1920.0f;
constexpr float kScreenHeight = 1080.0f;
constexpr std::string_view kNavigateAction = "UI.Navigate";
constexpr std::string_view kSubmitAction = "UI.Submit";
constexpr std::string_view kCancelAction = "UI.Cancel";
constexpr float kNavigatePress = 0.5f;
constexpr float kNavigateRelease = 0.3f;

// 字の表：10 列 × 4 行。1〜3 行目と 4 行目の左 6 マスに A〜Z・0〜9、4 行目の右に「消す」（2 マス）と「決定」（2 マス）。
constexpr std::string_view kChars = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
constexpr int kColumns = 10;
constexpr int kRows = 4;
constexpr int kEraseItem = 36;
constexpr int kDoneItem = 37;
constexpr int kEraseColumn = 6;
constexpr int kDoneColumn = 8;
constexpr int kWideCells = 2;
// 選んでいるマスの字の下の線の太さと、字の下からの間 (px)。名前の枠の下の線の太さ。
constexpr float kUnderlineHeight = 3.0f;
constexpr float kUnderlineGap = 6.0f;
constexpr float kSlotLineHeight = 2.0f;
constexpr float kSlotInset = 8.0f;

HIKARI::Color Faded(HIKARI::Color color, float alpha) {
    color.a *= alpha;
    return color;
}

void Centered(SpriteFont& font, std::string_view text, float x, float middle, float size, HIKARI::Color color) {
    SpriteText::Draw(font, text, x - SpriteText::Measure(font, text, size) * 0.5f, middle - size * 0.5f, size, color);
}

void RightAligned(SpriteFont& font, std::string_view text, float right, float middle, float size, HIKARI::Color color) {
    SpriteText::Draw(font, text, right - SpriteText::Measure(font, text, size), middle - size * 0.5f, size, color);
}

int ItemAt(int column, int row) {
    if (row < kRows - 1 || column < kEraseColumn)
        return row * kColumns + column;
    return column < kDoneColumn ? kEraseItem : kDoneItem;
}

// 項目の左上のマス（列・行）と、幅のマス数。
void ItemCell(int item, int& column, int& row, int& cells) {
    cells = 1;
    if (item == kEraseItem || item == kDoneItem) {
        column = item == kEraseItem ? kEraseColumn : kDoneColumn;
        row = kRows - 1;
        cells = kWideCells;
        return;
    }
    column = item % kColumns;
    row = item / kColumns;
}

struct Rect {
    float x = 0.0f, y = 0.0f, width = 0.0f, height = 0.0f;
};

Rect ItemRect(const RankingBoard& board, int item) {
    int column = 0, row = 0, cells = 1;
    ItemCell(item, column, row, cells);
    const float left = board.centerX - board.cellWidth * static_cast<float>(kColumns) * 0.5f;
    return {left + board.cellWidth * static_cast<float>(column),
            board.gridTopY + board.cellHeight * (static_cast<float>(row) - 0.5f),
            board.cellWidth * static_cast<float>(cells), board.cellHeight};
}

std::string_view ItemText(const RankingBoard& board, int item) {
    if (item == kEraseItem)
        return board.eraseText;
    if (item == kDoneItem)
        return board.doneText;
    return kChars.substr(static_cast<size_t>(item), 1);
}

// 幅の広い項目の中では、左端のマスに寄せる（そこから左右へ動く）。
void Snap(NameEntry::State& state) {
    int column = 0, row = 0, cells = 1;
    ItemCell(ItemAt(state.column, state.row), column, row, cells);
    state.column = column;
}

void Navigate(NameEntry::State& state) {
    const HIKARI::Vec3 move = HIKARI::Input::Move(kNavigateAction);
    const float strength = std::max(std::abs(move.x), std::abs(move.z));
    if (state.navigateHeld) {
        if (strength <= kNavigateRelease)
            state.navigateHeld = false;
        return;
    }
    if (strength < kNavigatePress)
        return;
    state.navigateHeld = true;
    if (std::abs(move.x) > std::abs(move.z)) {
        const int step = move.x > 0.0f ? 1 : -1;
        const int before = ItemAt(state.column, state.row);
        do {
            state.column = (state.column + step + kColumns) % kColumns;
        } while (ItemAt(state.column, state.row) == before);
    } else {
        // 上へ倒すと前の行（Move の z は上が正）。
        state.row = (state.row + (move.z > 0.0f ? kRows - 1 : 1)) % kRows;
    }
    Snap(state);
}

} // namespace

namespace RankingBoardDraw {

void Table(const RankingBoard& board, SpriteFont& font, const std::vector<RankingEntry>& entries, int highlight,
           float headingY, float rowTopY, float alpha) {
    Centered(font, board.headingText, board.centerX, headingY, board.headingSize, Faded(board.headingColor, alpha));
    if (entries.empty()) {
        Centered(font, board.emptyText, board.centerX, rowTopY, board.textSize, Faded(board.textColor, alpha));
        return;
    }
    const int count = std::min(static_cast<int>(entries.size()), RankingStore::kMaxEntries);
    for (int i = 0; i < count; ++i) {
        const float middle = rowTopY + board.rowGap * static_cast<float>(i);
        const HIKARI::Color color = Faded(i == highlight ? board.ownColor : board.textColor, alpha);
        const std::string rank = std::to_string(i + 1);
        const RankingEntry& entry = entries[static_cast<size_t>(i)];
        RightAligned(font, rank, board.rankRightX, middle, board.textSize, color);
        SpriteText::Draw(font, entry.name, board.nameX, middle - board.textSize * 0.5f, board.textSize, color);
        RightAligned(font, BattleClock::Format(entry.seconds), board.timeRightX, middle, board.textSize, color);
    }
}

} // namespace RankingBoardDraw

namespace NameEntry {

bool Control(const RankingBoard& board, State& state) {
    Navigate(state);
    HIKARI::GameProjectPointerState pointer{};
    const bool hasPointer = HIKARI::Extend::CurrentWorld().GetInput().GetPointerState(pointer) && pointer.valid != 0u;
    const float pointerX = pointer.normalizedX * kScreenWidth;
    const float pointerY = pointer.normalizedY * kScreenHeight;
    int pressed = -1;
    for (int item = 0; item <= kDoneItem; ++item) {
        const Rect rect = ItemRect(board, item);
        if (hasPointer && pointerX >= rect.x && pointerX < rect.x + rect.width && pointerY >= rect.y &&
            pointerY < rect.y + rect.height) {
            int cells = 1;
            ItemCell(item, state.column, state.row, cells);
        }
        if (HIKARI::Ui::Button("", rect.x, rect.y, rect.width, rect.height))
            pressed = item;
    }
    if (pressed < 0 && HIKARI::Input::Pressed(kSubmitAction))
        pressed = ItemAt(state.column, state.row);
    if (pressed < 0 && HIKARI::Input::Pressed(kCancelAction))
        pressed = kEraseItem;
    if (pressed == kEraseItem) {
        if (!state.name.empty())
            state.name.pop_back();
    } else if (pressed == kDoneItem) {
        return !state.name.empty();
    } else if (pressed >= 0 && static_cast<int>(state.name.size()) < RankingStore::kMaxNameLength) {
        state.name += kChars[static_cast<size_t>(pressed)];
        // 埋まったら決定へ移る。
        if (static_cast<int>(state.name.size()) == RankingStore::kMaxNameLength) {
            state.column = kDoneColumn;
            state.row = kRows - 1;
        }
    }
    return false;
}

void Draw(const RankingBoard& board, SpriteFont& font, const State& state, float alpha) {
    // 「名前」と 8 字の枠を 1 行に、全体が真ん中に来るよう並べる。入れる所の枠の線は印の色にする。
    const float labelWidth = SpriteText::Measure(font, board.nameText, board.cellTextSize);
    const float slotsWidth = board.slotWidth * static_cast<float>(RankingStore::kMaxNameLength);
    const float left = board.centerX - (labelWidth + board.labelGap + slotsWidth) * 0.5f;
    SpriteText::Draw(font, board.nameText, left, board.nameY - board.cellTextSize * 0.5f, board.cellTextSize,
                     Faded(board.textColor, alpha));
    const float slotsLeft = left + labelWidth + board.labelGap;
    const float lineY = board.nameY + board.nameSize * 0.5f + kUnderlineGap;
    for (int i = 0; i < RankingStore::kMaxNameLength; ++i) {
        const float slotLeft = slotsLeft + board.slotWidth * static_cast<float>(i);
        const bool next = i == static_cast<int>(state.name.size());
        SpriteText::Box(font, slotLeft + kSlotInset * 0.5f, lineY, board.slotWidth - kSlotInset,
                        next ? kUnderlineHeight : kSlotLineHeight,
                        Faded(next ? board.markColor : board.slotColor, alpha));
        if (i < static_cast<int>(state.name.size()))
            Centered(font, std::string_view(state.name).substr(static_cast<size_t>(i), 1),
                     slotLeft + board.slotWidth * 0.5f, board.nameY, board.nameSize, Faded(board.selectedColor, alpha));
    }
    // 字の表。選んでいるマスは明るい字にし、字の下に線を引く。
    const int current = ItemAt(state.column, state.row);
    for (int item = 0; item <= kDoneItem; ++item) {
        const Rect rect = ItemRect(board, item);
        const std::string_view text = ItemText(board, item);
        const float middleX = rect.x + rect.width * 0.5f;
        const float middleY = rect.y + rect.height * 0.5f;
        const bool selected = item == current;
        Centered(font, text, middleX, middleY, board.cellTextSize,
                 Faded(selected ? board.selectedColor : board.textColor, alpha));
        if (!selected)
            continue;
        const float width = SpriteText::Measure(font, text, board.cellTextSize) + kUnderlineGap * 2.0f;
        SpriteText::Box(font, middleX - width * 0.5f, middleY + board.cellTextSize * 0.5f + kUnderlineGap, width,
                        kUnderlineHeight, Faded(board.markColor, alpha));
    }
}

} // namespace NameEntry

} // namespace Project_TD2_2
