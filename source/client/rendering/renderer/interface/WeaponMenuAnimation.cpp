module;

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

export module WeaponMenuAnimation;

import Extern.Glm;
import Gameplay.WeaponMenu;

export namespace Soldank
{
// Wheel geometry in wheel radii.
namespace WeaponMenuGeometry
{
constexpr float SEGMENT_INNER_RADIUS = 0.62F;
constexpr float SEGMENT_OUTER_RADIUS = 1.0F;
// The highlighted segment grows outward by this distance.
constexpr float SEGMENT_GROWTH = 0.06F;
constexpr float SPRITE_RADIUS = 0.80F;
constexpr float SPRITE_MAXIMUM_RADIUS = 0.24F;
} // namespace WeaponMenuGeometry

// The sprite stays inside a circle between the segment sides, so it cannot reach a neighbor.
glm::vec2 FitWeaponMenuSprite(glm::vec2 sprite_size, std::size_t segment_count, float highlight)
{
    using namespace WeaponMenuGeometry;
    constexpr float IDLE_SCALE = 0.76F;
    constexpr float SELECTED_SCALE = 0.97F;
    const float diagonal = glm::length(sprite_size);
    if (diagonal <= 0.0F || segment_count == 0) {
        return {};
    }
    const float half_angle = std::numbers::pi_v<float> / static_cast<float>(segment_count);
    const float side_distance =
      segment_count > 2 ? SPRITE_RADIUS * std::sin(half_angle) : SPRITE_RADIUS;
    const float radius = std::min(side_distance, SPRITE_MAXIMUM_RADIUS);
    const float scale = IDLE_SCALE + ((SELECTED_SCALE - IDLE_SCALE) * highlight);
    return sprite_size * (2.0F * radius * scale / diagonal);
}

// Presentation time only. The simulation never reads these values.
class WeaponMenuAnimation
{
public:
    void Update(const WeaponMenu& menu, float delta_seconds)
    {
        constexpr float VISIBILITY_SECONDS = 0.18F;
        constexpr float CATEGORY_SECONDS = 0.22F;
        constexpr float HIGHLIGHT_RATE = 16.0F;
        delta_seconds = std::clamp(delta_seconds, 0.0F, 0.1F);

        const float visibility_step = delta_seconds / VISIBILITY_SECONDS;
        visibility_ = std::clamp(
          visibility_ + (menu.IsVisible() ? visibility_step : -visibility_step), 0.0F, 1.0F);

        const auto segment_count = menu.GetCategory().weapons.size();
        if (category_index_ != menu.GetCategoryIndex() || highlights_.size() != segment_count) {
            category_index_ = menu.GetCategoryIndex();
            category_progress_ = 0.0F;
            highlights_.assign(segment_count, 0.0F);
        }
        category_progress_ =
          std::min(1.0F, category_progress_ + (delta_seconds / CATEGORY_SECONDS));

        const float blend = 1.0F - std::exp(-HIGHLIGHT_RATE * delta_seconds);
        for (std::size_t index = 0; index < highlights_.size(); ++index) {
            const float target = menu.GetHighlightedSegment() == index ? 1.0F : 0.0F;
            highlights_.at(index) += (target - highlights_.at(index)) * blend;
        }
    }

    float GetVisibility() const { return Ease(visibility_); }
    float GetCategoryProgress() const { return Ease(category_progress_); }
    float GetHighlight(std::size_t segment) const { return highlights_.at(segment); }

private:
    static float Ease(float value) { return value * value * (3.0F - (2.0F * value)); }

    float visibility_{};
    float category_progress_{ 1.0F };
    std::size_t category_index_{};
    std::vector<float> highlights_;
};
} // namespace Soldank
