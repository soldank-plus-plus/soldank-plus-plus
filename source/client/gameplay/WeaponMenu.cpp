module;

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string_view>
#include <vector>

export module Gameplay.WeaponMenu;

import Extern.Glm;
import Shared.Core.Types.WeaponType;

export namespace Soldank
{
// The loadout slot that a category fills. Each slot maps to an existing client weapon choice.
enum class WeaponMenuSlot : std::uint8_t
{
    Primary,
    Secondary,
};

struct WeaponMenuCategory
{
    std::string_view name;
    WeaponMenuSlot slot{};
    std::vector<WeaponType> weapons;
};

struct WeaponMenuSelection
{
    WeaponMenuSlot slot{};
    WeaponType weapon{};
};

// Screen placement shared by input and rendering. The origin is the bottom left window corner.
struct WeaponMenuLayout
{
    glm::vec2 center{};
    float radius{};
};

WeaponMenuLayout MakeWeaponMenuLayout(glm::vec2 window_size)
{
    constexpr float RADIUS_FRACTION = 0.18F;
    return { .center = window_size * 0.5F,
             .radius = std::min(window_size.x, window_size.y) * RADIUS_FRACTION };
}

// Angles are clockwise radians. Zero points up, where the first segment is centered.
float GetWeaponMenuSegmentAngle(std::size_t index, std::size_t count)
{
    return 2.0F * std::numbers::pi_v<float> * static_cast<float>(index) / static_cast<float>(count);
}

// The offset is relative to the wheel center and measured in wheel radii.
std::optional<std::size_t> GetWeaponMenuSegmentAt(glm::vec2 offset, std::size_t count)
{
    constexpr float DEAD_ZONE = 0.18F;
    if (count == 0 || !(glm::length(offset) >= DEAD_ZONE)) {
        return std::nullopt;
    }
    constexpr float FULL_TURN = 2.0F * std::numbers::pi_v<float>;
    const float turn = std::atan2(offset.x, offset.y) / FULL_TURN;
    const auto segments = static_cast<int>(count);
    const int nearest = static_cast<int>(std::lround(turn * static_cast<float>(count)));
    return static_cast<std::size_t>((nearest + segments) % segments);
}

// Number keys follow the segment order. Zero selects the tenth weapon.
char GetWeaponMenuKeyLabel(std::size_t segment)
{
    constexpr std::string_view LABELS = "1234567890";
    return segment < LABELS.size() ? LABELS.at(segment) : '\0';
}

// Menu state only. Weapon choices stay in ClientState and use the existing simulation flow.
class WeaponMenu
{
public:
    WeaponMenu()
    {
        categories_.push_back(
          { .name = "PRIMARY", .slot = WeaponMenuSlot::Primary, .weapons = {} });
        categories_.push_back(
          { .name = "SECONDARY", .slot = WeaponMenuSlot::Secondary, .weapons = {} });
        for (int index = 0; index <= static_cast<int>(WeaponType::ThrownKnife); ++index) {
            const auto weapon = static_cast<WeaponType>(index);
            if (IsPrimaryWeaponChoice(weapon)) {
                categories_.at(0).weapons.push_back(weapon);
            } else if (IsSecondaryWeaponChoice(weapon) && weapon != WeaponType::NoWeapon) {
                categories_.at(1).weapons.push_back(weapon);
            }
        }
    }

    bool IsVisible() const { return visible_; }
    bool IsEnabled() const { return enabled_; }
    const std::vector<WeaponMenuCategory>& GetCategories() const { return categories_; }
    std::size_t GetCategoryIndex() const { return category_index_; }
    const WeaponMenuCategory& GetCategory() const { return categories_.at(category_index_); }
    // Positive after moving to the next category and negative after moving to the previous one.
    int GetCategoryDirection() const { return category_direction_; }
    std::optional<std::size_t> GetHighlightedSegment() const { return highlighted_segment_; }

    // Opens once per death. The life sequence keeps corrected snapshots from reopening the menu.
    void ObserveSoldier(bool available, bool dead, std::uint32_t life_sequence)
    {
        available_ = available;
        if (!available) {
            visible_ = false;
            return;
        }
        if (dead && observed_death_ != life_sequence) {
            observed_death_ = life_sequence;
            if (enabled_) {
                Open();
            }
        }
    }

    // Hiding disables automatic opening. Showing enables it again.
    void Toggle()
    {
        if (!available_) {
            return;
        }
        enabled_ = !visible_;
        if (enabled_) {
            Open();
        } else {
            visible_ = false;
        }
    }

    void Scroll(float wheel_delta)
    {
        if (!visible_) {
            return;
        }
        // High resolution wheels report fractions of one notch.
        scroll_accumulator_ += wheel_delta;
        if (std::abs(scroll_accumulator_) < 1.0F) {
            return;
        }
        category_direction_ = scroll_accumulator_ > 0.0F ? 1 : -1;
        scroll_accumulator_ = 0.0F;
        const auto count = categories_.size();
        category_index_ = (category_index_ + (category_direction_ > 0 ? 1 : count - 1)) % count;
        highlighted_segment_.reset();
    }

    void PointAt(glm::vec2 offset)
    {
        if (visible_) {
            highlighted_segment_ = GetWeaponMenuSegmentAt(offset, GetCategory().weapons.size());
        }
    }

    // Each choice leads to the next category and the last one closes the menu. The menu stays open
    // when no choice changed since it opened. Only a changed choice is returned.
    std::optional<WeaponMenuSelection> Select(std::size_t segment, WeaponType current_choice)
    {
        const auto& category = GetCategory();
        if (!visible_ || segment >= category.weapons.size()) {
            return std::nullopt;
        }
        const WeaponMenuSelection selection{ .slot = category.slot,
                                             .weapon = category.weapons.at(segment) };
        const bool is_different = selection.weapon != current_choice;
        choice_changed_ = choice_changed_ || is_different;
        if (category_index_ + 1 < categories_.size()) {
            ++category_index_;
            category_direction_ = 1;
            scroll_accumulator_ = 0.0F;
            highlighted_segment_.reset();
        } else if (choice_changed_) {
            highlighted_segment_ = segment;
            visible_ = false;
        }
        return is_different ? std::optional(selection) : std::nullopt;
    }

private:
    void Open()
    {
        if (visible_) {
            return;
        }
        visible_ = true;
        choice_changed_ = false;
        category_index_ = 0;
        highlighted_segment_.reset();
        scroll_accumulator_ = 0.0F;
    }

    std::vector<WeaponMenuCategory> categories_;
    std::size_t category_index_{};
    int category_direction_{ 1 };
    std::optional<std::size_t> highlighted_segment_;
    std::optional<std::uint32_t> observed_death_;
    float scroll_accumulator_{};
    bool available_{};
    bool enabled_{ true };
    bool visible_{};
    bool choice_changed_{};
};
} // namespace Soldank
