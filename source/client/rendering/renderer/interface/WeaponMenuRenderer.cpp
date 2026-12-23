module;

#include "rendering/shaders/ShaderSources.hpp"

#include <glad/glad.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <map>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

export module WeaponMenuRenderer;

import Extern.Glm;
import Extern.Spdlog;

import ClientState;
import Gameplay.WeaponMenu;
import Renderer;
import Rendering.Gpu.GpuBuffer;
import Shader;
import TextRenderer;
import Texture;
import WeaponMenuAnimation;

import Shared.Core.Entities.WeaponParametersFactory;
import Shared.Core.Types.WeaponType;

export namespace Soldank
{
// Draws the menu state. Selection rules live in WeaponMenu and input lives in its controller.
class WeaponMenuRenderer
{
public:
    WeaponMenuRenderer();
    ~WeaponMenuRenderer();

    WeaponMenuRenderer(const WeaponMenuRenderer&) = delete;
    WeaponMenuRenderer& operator=(const WeaponMenuRenderer&) = delete;
    WeaponMenuRenderer(WeaponMenuRenderer&&) = delete;
    WeaponMenuRenderer& operator=(WeaponMenuRenderer&&) = delete;

    void Render(const ClientState& client_state, bool realistic);

private:
    // All distances are in wheel radii, so the wheel keeps its shape at every resolution.
    struct Sector
    {
        float inner_radius{};
        float outer_radius{};
        float angle{};
        float half_angle{};
        float gap{};
        glm::vec4 inner_color{};
        glm::vec4 outer_color{};
    };

    void DrawSector(glm::vec2 offset, const Sector& sector);
    void DrawText(const std::string& text,
                  glm::vec2 offset,
                  float height,
                  float maximum_width,
                  const glm::vec4& color);
    void DrawShadowedText(const std::string& text,
                          glm::vec2 offset,
                          float height,
                          float maximum_width,
                          const glm::vec4& color);
    void DrawSprite(const Texture::TextureData& texture,
                    glm::vec2 offset,
                    glm::vec2 size,
                    const glm::vec4& color);
    void DrawSegments(const ClientState& client_state);
    void DrawCaption(const ClientState& client_state, bool realistic);

    Shader sector_shader_;
    Shader sprite_shader_;
    TextRenderer text_renderer_;
    GpuBuffer sector_vbo_;
    GpuBuffer sprite_vbo_;
    std::map<WeaponType, Texture::TextureData> weapon_textures_;
    WeaponMenuAnimation animation_;
    std::optional<std::chrono::steady_clock::time_point> last_frame_;

    glm::vec2 viewport_{};
    glm::vec2 center_{};
    float radius_{};
    float opacity_{};
};
} // namespace Soldank

namespace Soldank
{
namespace
{
constexpr float FONT_HEIGHT = 40.0F;
// The chat window colors: message text and window background.
constexpr glm::vec3 LIGHT{ 239.0F / 255.0F, 254.0F / 255.0F, 234.0F / 255.0F };
constexpr glm::vec3 PANEL{ 0.045F, 0.055F, 0.075F };
constexpr float SEGMENT_GAP = 0.022F;

const char* GetWeaponIconName(WeaponType weapon)
{
    switch (weapon) {
        case WeaponType::DesertEagles:
            return "1";
        case WeaponType::MP5:
            return "2";
        case WeaponType::Ak74:
            return "3";
        case WeaponType::SteyrAUG:
            return "4";
        case WeaponType::Spas12:
            return "5";
        case WeaponType::Ruger77:
            return "6";
        case WeaponType::M79:
            return "7";
        case WeaponType::Barrett:
            return "8";
        case WeaponType::Minimi:
            return "9";
        case WeaponType::Minigun:
            return "0";
        case WeaponType::USSOCOM:
            return "10";
        case WeaponType::Knife:
            return "knife";
        case WeaponType::Chainsaw:
            return "chainsaw";
        case WeaponType::LAW:
            return "law";
        default:
            return nullptr;
    }
}

glm::vec2 GetDirection(float angle)
{
    return { std::sin(angle), std::cos(angle) };
}
} // namespace

WeaponMenuRenderer::WeaponMenuRenderer()
    : sector_shader_(ShaderSources::CIRCLE_VERTEX_SHADER_SOURCE,
                     ShaderSources::RADIAL_SECTOR_FRAGMENT_SHADER_SOURCE)
    , sprite_shader_(ShaderSources::DYNAMIC_COLOR_VERTEX_SHADER_SOURCE,
                     ShaderSources::DYNAMIC_COLOR_FRAGMENT_SHADER_SOURCE)
    , text_renderer_("play-regular.ttf", static_cast<unsigned int>(FONT_HEIGHT))
{
    // clang-format off
    sector_vbo_ = GpuBuffer::CreateArrayBuffer({
        -1.0F, -1.0F, 0.0F,   1.0F, -1.0F, 0.0F,   -1.0F, 1.0F, 0.0F,
         1.0F, -1.0F, 0.0F,   1.0F,  1.0F, 0.0F,   -1.0F, 1.0F, 0.0F,
    }, GL_STATIC_DRAW);
    sprite_vbo_ = GpuBuffer::CreateArrayBuffer({
        -0.5F, -0.5F, 0.0F, 0.0F, 0.0F,   0.5F, -0.5F, 0.0F, 1.0F, 0.0F,
        -0.5F,  0.5F, 0.0F, 0.0F, 1.0F,   0.5F, -0.5F, 0.0F, 1.0F, 0.0F,
         0.5F,  0.5F, 0.0F, 1.0F, 1.0F,  -0.5F,  0.5F, 0.0F, 0.0F, 1.0F,
    }, GL_STATIC_DRAW);
    // clang-format on

    const WeaponMenu menu;
    for (const auto& category : menu.GetCategories()) {
        for (const auto weapon : category.weapons) {
            const char* icon_name = GetWeaponIconName(weapon);
            if (icon_name == nullptr) {
                continue;
            }
            const auto path = std::string("interface-gfx/guns/") + icon_name + ".png";
            const auto texture = Texture::Load(path.c_str());
            if (!texture.has_value()) {
                Spdlog::error("Weapon menu icon not found: {}", path);
                continue;
            }
            // Icons change size smoothly, so nearest neighbor sampling would shimmer.
            Renderer::BindTexture(texture->opengl_id);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            weapon_textures_.emplace(weapon, *texture);
        }
    }
}

WeaponMenuRenderer::~WeaponMenuRenderer()
{
    for (const auto& [weapon, texture] : weapon_textures_) {
        Texture::Delete(texture.opengl_id);
    }
}

void WeaponMenuRenderer::Render(const ClientState& client_state, bool realistic)
{
    const auto now = std::chrono::steady_clock::now();
    const float delta_seconds =
      last_frame_ ? std::chrono::duration<float>(now - *last_frame_).count() : 0.0F;
    last_frame_ = now;
    animation_.Update(client_state.weapon_menu, delta_seconds);

    opacity_ = animation_.GetVisibility();
    viewport_ = { client_state.input.window_width, client_state.input.window_height };
    if (opacity_ <= 0.0F || viewport_.x <= 0.0F || viewport_.y <= 0.0F) {
        return;
    }
    const auto layout = MakeWeaponMenuLayout(viewport_);
    center_ = layout.center;
    radius_ = layout.radius * (0.86F + (0.14F * opacity_));

    DrawSegments(client_state);
    DrawCaption(client_state, realistic);
}

void WeaponMenuRenderer::DrawSegments(const ClientState& client_state)
{
    using namespace WeaponMenuGeometry;
    const auto& menu = client_state.weapon_menu;
    const auto& category = menu.GetCategory();
    const auto count = category.weapons.size();
    const float half_angle = std::numbers::pi_v<float> / static_cast<float>(count);
    const float progress = animation_.GetCategoryProgress();
    // A new category turns into place while it fades in.
    const float turn = static_cast<float>(menu.GetCategoryDirection()) * (progress - 1.0F) * 0.35F;
    const auto current_choice = client_state.GetWeaponChoice(category.slot);

    for (std::size_t index = 0; index < count; ++index) {
        const float highlight = animation_.GetHighlight(index);
        const float angle = GetWeaponMenuSegmentAngle(index, count) + turn;
        const auto direction = GetDirection(angle);
        const float outer_radius = SEGMENT_OUTER_RADIUS + (SEGMENT_GROWTH * highlight);

        DrawSector({},
                   { .inner_radius = SEGMENT_INNER_RADIUS,
                     .outer_radius = outer_radius,
                     .angle = angle,
                     .half_angle = half_angle,
                     .gap = SEGMENT_GAP,
                     .inner_color = glm::vec4(glm::mix(PANEL, LIGHT, highlight),
                                              (0.42F - (0.24F * highlight)) * progress),
                     .outer_color = glm::vec4(glm::mix(PANEL, LIGHT, highlight),
                                              (0.42F + (0.08F * highlight)) * progress) });
        // The rim is dark, or light for the chosen weapon. Highlighting makes it light and thicker.
        const bool is_current = category.weapons.at(index) == current_choice;
        const auto rim_color = glm::mix(is_current ? glm::vec4(LIGHT, 0.85F * progress)
                                                   : glm::vec4(PANEL, 0.55F * progress),
                                        glm::vec4(LIGHT, progress),
                                        highlight);
        DrawSector({},
                   { .inner_radius = outer_radius - (0.02F + (0.025F * highlight)),
                     .outer_radius = outer_radius,
                     .angle = angle,
                     .half_angle = half_angle,
                     .gap = SEGMENT_GAP,
                     .inner_color = rim_color,
                     .outer_color = rim_color });

        const auto position = direction * (SPRITE_RADIUS + (SEGMENT_GROWTH * 0.4F * highlight));
        if (const auto texture = weapon_textures_.find(category.weapons.at(index));
            texture != weapon_textures_.end()) {
            const auto size = FitWeaponMenuSprite(
              { texture->second.width, texture->second.height }, count, highlight);
            DrawSprite(texture->second,
                       position + glm::vec2(0.0F, 0.03F),
                       size,
                       glm::vec4(glm::vec3(0.85F + (0.15F * highlight)),
                                 (0.88F + (0.12F * highlight)) * progress));
        }

        if (const auto label = GetWeaponMenuKeyLabel(index); label != '\0') {
            DrawShadowedText(std::string(1, label),
                             position - glm::vec2(0.0F, 0.13F),
                             0.10F,
                             0.10F,
                             glm::vec4(LIGHT, progress));
        }
    }
}

void WeaponMenuRenderer::DrawCaption(const ClientState& client_state, bool realistic)
{
    const auto& menu = client_state.weapon_menu;
    const auto& category = menu.GetCategory();
    const float progress = animation_.GetCategoryProgress();
    const auto highlighted = menu.GetHighlightedSegment();
    const auto weapon =
      highlighted ? category.weapons.at(*highlighted) : client_state.GetWeaponChoice(category.slot);
    const std::string name = WeaponParametersFactory::GetParameters(weapon, realistic).name;

    // The middle of the ring stays clear because the cursor starts there.
    DrawShadowedText(name, { 0.0F, 0.32F }, 0.13F, 1.0F, glm::vec4(LIGHT, progress));
    constexpr float CATEGORY_Y = 0.17F;
    DrawShadowedText(
      std::string(category.name), { 0.0F, CATEGORY_Y }, 0.10F, 0.56F, glm::vec4(LIGHT, progress));
}

// Text without a solid panel behind it needs a shadow to stay readable on every map.
void WeaponMenuRenderer::DrawShadowedText(const std::string& text,
                                          glm::vec2 offset,
                                          float height,
                                          float maximum_width,
                                          const glm::vec4& color)
{
    constexpr glm::vec2 SHADOW_OFFSET{ 0.01F, -0.01F };
    DrawText(text, offset + SHADOW_OFFSET, height, maximum_width, glm::vec4(PANEL, color.w));
    DrawText(text, offset, height, maximum_width, color);
}

void WeaponMenuRenderer::DrawSector(glm::vec2 offset, const Sector& sector)
{
    // One pixel of feathering antialiases every edge.
    const float softness = 0.75F / radius_;
    const float extent = sector.outer_radius + softness;
    auto transform = glm::ortho(0.0F, viewport_.x, 0.0F, viewport_.y);
    transform = glm::translate(transform, glm::vec3(center_ + (offset * radius_), 0.0F));
    transform = glm::scale(transform, glm::vec3(extent * radius_, extent * radius_, 1.0F));

    auto inner_color = sector.inner_color;
    auto outer_color = sector.outer_color;
    inner_color.w *= opacity_;
    outer_color.w *= opacity_;

    sector_shader_.Use();
    Renderer::SetupVertexArray(sector_vbo_.GetId(), std::nullopt, false, false);
    sector_shader_.SetMatrix4("transform", transform);
    sector_shader_.SetFloat("extent", extent);
    sector_shader_.SetFloat("innerRadius", sector.inner_radius);
    sector_shader_.SetFloat("outerRadius", sector.outer_radius);
    sector_shader_.SetFloat("sectorAngle", sector.angle);
    sector_shader_.SetFloat("sectorHalfAngle", sector.half_angle);
    sector_shader_.SetFloat("gap", sector.gap);
    sector_shader_.SetFloat("softness", softness);
    sector_shader_.SetVec4("innerColor", inner_color);
    sector_shader_.SetVec4("outerColor", outer_color);
    Renderer::DrawArrays(GL_TRIANGLES, 0, 6);
}

void WeaponMenuRenderer::DrawText(const std::string& text,
                                  glm::vec2 offset,
                                  float height,
                                  float maximum_width,
                                  const glm::vec4& color)
{
    float scale = height * radius_ / FONT_HEIGHT;
    const float width = text_renderer_.GetWidth(text);
    if (width <= 0.0F) {
        return;
    }
    scale = std::min(scale, maximum_width * radius_ / width);
    // Capital letters reach about 0.7 of the font height above the baseline.
    const auto position =
      center_ + (offset * radius_) - (glm::vec2(width * 0.5F, FONT_HEIGHT * 0.35F) * scale);
    text_renderer_.Render(text,
                          std::round(position.x),
                          std::round(position.y),
                          scale,
                          { color.x, color.y, color.z },
                          viewport_,
                          color.w * opacity_);
}

void WeaponMenuRenderer::DrawSprite(const Texture::TextureData& texture,
                                    glm::vec2 offset,
                                    glm::vec2 size,
                                    const glm::vec4& color)
{
    auto transform = glm::ortho(0.0F, viewport_.x, 0.0F, viewport_.y);
    transform = glm::translate(transform, glm::vec3(center_ + (offset * radius_), 0.0F));
    transform = glm::scale(transform, glm::vec3(size * radius_, 1.0F));
    sprite_shader_.Use();
    Renderer::SetupVertexArray(sprite_vbo_.GetId(), std::nullopt, false, true);
    sprite_shader_.SetMatrix4("transform", transform);
    sprite_shader_.SetVec4("color", { color.x, color.y, color.z, color.w * opacity_ });
    Renderer::BindTexture(texture.opengl_id);
    Renderer::DrawArrays(GL_TRIANGLES, 0, 6);
}
} // namespace Soldank
