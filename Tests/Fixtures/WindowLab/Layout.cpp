#include "Layout.h"

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <stdexcept>
#include <variant>

namespace Kawai::Tests::WindowLab
{
namespace
{
enum class Axis : std::uint8_t
{
    Horizontal,
    Vertical
};

enum class Slot : std::uint8_t
{
    Resizable,
    Fixed,
    Borderless
};

struct Split;
using Node = std::variant<Slot, const Split*>;

struct Split
{
    Axis m_axis;
    Node m_first;
    Node m_second;
};

void placeNode(const Node& node, Rect area, int gap, std::array<Rect, 3>& placements)
{
    if (const auto* slot = std::get_if<Slot>(&node))
    {
        placements[static_cast<std::size_t>(*slot)] = area;
        return;
    }
    const auto& split = *std::get<const Split*>(node);
    Rect first = area;
    Rect second = area;
    if (split.m_axis == Axis::Horizontal)
    {
        first.m_right = std::midpoint(area.m_left, area.m_right - gap);
        second.m_left = first.m_right + gap;
    }
    else
    {
        first.m_bottom = std::midpoint(area.m_top, area.m_bottom - gap);
        second.m_top = first.m_bottom + gap;
    }
    placeNode(split.m_first, first, gap, placements);
    placeNode(split.m_second, second, gap, placements);
}
} // namespace

std::array<Rect, 3> calculateLayout(Rect work, Arrangement arrangement)
{
    const auto shorter = std::min(static_cast<std::int64_t>(work.m_right) - work.m_left,
                                  static_cast<std::int64_t>(work.m_bottom) - work.m_top);
    if (shorter < 2)
    {
        throw std::invalid_argument("Work area too small for two splits");
    }
    const int gap = static_cast<int>(shorter / 32);
    const Rect inner{work.m_left + gap, work.m_top + gap, work.m_right - gap, work.m_bottom - gap};
    const Split pair{Axis::Vertical, Slot::Fixed, Slot::Borderless};
    const Split root = arrangement == Arrangement::MainLeft
                           ? Split{Axis::Horizontal, Slot::Resizable, &pair}
                           : Split{Axis::Horizontal, &pair, Slot::Resizable};
    std::array<Rect, 3> placements{};
    placeNode(&root, inner, gap, placements);
    return placements;
}

std::optional<std::size_t> findSlot(const Slots& slots, int x, int y)
{
    for (std::size_t index = 0; index < slots.size(); ++index)
    {
        const auto& slot = slots[index];
        if (x >= slot.m_left && x < slot.m_right && y >= slot.m_top && y < slot.m_bottom)
        {
            return index;
        }
    }
    return std::nullopt;
}

std::array<std::size_t, 3> SplitState::getVisiblePanels() const
{
    return {m_stack.at(m_selected), m_side[0], m_side[1]};
}

void SplitState::swapPanels(std::size_t source, std::size_t target)
{
    const auto getPanel = [&](std::size_t slot) -> std::size_t& {
        return slot == 0 ? m_stack.at(m_selected) : m_side.at(slot - 1);
    };
    std::swap(getPanel(source), getPanel(target));
}
} // namespace Kawai::Tests::WindowLab
