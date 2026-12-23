#include <GLFW/glfw3.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <numbers>
#include <optional>

import Application.Input.PlatformInput;
import ClientState;
import Extern.Glm;
import Gameplay.WeaponMenu;
import Shared.Core.Entities.Soldier;
import Shared.Core.Types.WeaponType;
import Shared.Core.World;
import Testing.Framework.Shared.MapBuilder;
import WeaponMenuAnimation;

namespace
{
using namespace Soldank;

glm::vec2 OffsetFor(std::size_t segment, std::size_t count, float distance = 0.7F)
{
    const float angle = GetWeaponMenuSegmentAngle(segment, count);
    return { std::sin(angle) * distance, std::cos(angle) * distance };
}

WeaponMenu MakeOpenMenu()
{
    WeaponMenu menu;
    menu.ObserveSoldier(true, true, 1);
    return menu;
}

TEST(WeaponMenuTest, CategoriesHoldEveryValidChoice)
{
    const WeaponMenu menu;
    ASSERT_EQ(menu.GetCategories().size(), 2);
    const auto& primary = menu.GetCategories().at(0).weapons;
    const auto& secondary = menu.GetCategories().at(1).weapons;
    EXPECT_TRUE(std::ranges::all_of(primary, IsPrimaryWeaponChoice));
    EXPECT_TRUE(std::ranges::all_of(secondary, IsSecondaryWeaponChoice));
    EXPECT_EQ(primary.front(), WeaponType::DesertEagles);
    EXPECT_EQ(primary.back(), WeaponType::Minigun);
    EXPECT_EQ(secondary.front(), WeaponType::USSOCOM);
    EXPECT_EQ(secondary.back(), WeaponType::LAW);
}

TEST(WeaponMenuTest, OpensOnDeathAndStaysOpenThroughRespawn)
{
    WeaponMenu menu;
    menu.ObserveSoldier(true, false, 1);
    EXPECT_FALSE(menu.IsVisible());
    menu.ObserveSoldier(true, true, 1);
    EXPECT_TRUE(menu.IsVisible());
    menu.ObserveSoldier(true, false, 2);
    EXPECT_TRUE(menu.IsVisible());
}

TEST(WeaponMenuTest, TabPreferenceControlsLaterDeaths)
{
    auto menu = MakeOpenMenu();
    menu.Toggle();
    EXPECT_FALSE(menu.IsVisible());
    EXPECT_FALSE(menu.IsEnabled());
    menu.ObserveSoldier(true, true, 1);
    EXPECT_FALSE(menu.IsVisible());
    menu.ObserveSoldier(true, false, 2);
    menu.ObserveSoldier(true, true, 2);
    EXPECT_FALSE(menu.IsVisible());

    menu.Toggle();
    EXPECT_TRUE(menu.IsVisible());
    EXPECT_TRUE(menu.IsEnabled());
    ASSERT_TRUE(menu.Select(1, WeaponType::DesertEagles));
    ASSERT_TRUE(menu.Select(1, WeaponType::USSOCOM));
    EXPECT_FALSE(menu.IsVisible());
    menu.ObserveSoldier(true, false, 3);
    menu.ObserveSoldier(true, true, 3);
    EXPECT_TRUE(menu.IsVisible());
}

TEST(WeaponMenuTest, DoesNotReopenAfterSelectionOrDeathCorrectionInTheSameLife)
{
    auto menu = MakeOpenMenu();
    ASSERT_TRUE(menu.Select(1, WeaponType::DesertEagles));
    ASSERT_TRUE(menu.Select(1, WeaponType::USSOCOM));
    menu.ObserveSoldier(true, true, 1);
    menu.ObserveSoldier(true, false, 1);
    menu.ObserveSoldier(true, true, 1);
    EXPECT_FALSE(menu.IsVisible());
}

TEST(WeaponMenuTest, UnavailableSoldierHidesMenuWithoutChangingPreference)
{
    auto menu = MakeOpenMenu();
    menu.ObserveSoldier(false, true, 1);
    EXPECT_FALSE(menu.IsVisible());
    menu.Toggle();
    EXPECT_FALSE(menu.IsVisible());
    EXPECT_TRUE(menu.IsEnabled());
}

TEST(WeaponMenuTest, EveryAngleSelectsItsSegmentOutsideTheDeadZone)
{
    auto menu = MakeOpenMenu();
    const auto count = menu.GetCategory().weapons.size();
    for (std::size_t segment = 0; segment < count; ++segment) {
        menu.PointAt(OffsetFor(segment, count));
        EXPECT_EQ(menu.GetHighlightedSegment(), segment);
        menu.PointAt(OffsetFor(segment, count, 3.0F));
        EXPECT_EQ(menu.GetHighlightedSegment(), segment);
        menu.PointAt(OffsetFor(segment, count, 0.05F));
        EXPECT_FALSE(menu.GetHighlightedSegment());
    }
    EXPECT_TRUE(menu.IsVisible());
}

TEST(WeaponMenuTest, LayoutIsCenteredAndFitsEveryAspectRatio)
{
    for (const glm::vec2 window :
         { glm::vec2(640.0F, 480.0F), glm::vec2(3440.0F, 1440.0F), glm::vec2(720.0F, 1280.0F) }) {
        const auto layout = MakeWeaponMenuLayout(window);
        EXPECT_FLOAT_EQ(layout.center.x, window.x * 0.5F);
        EXPECT_FLOAT_EQ(layout.center.y, window.y * 0.5F);
        EXPECT_LT(layout.radius * 1.2F, std::min(window.x, window.y) * 0.5F);
    }
}

TEST(WeaponMenuTest, ScrollCyclesCategoriesWithoutSelectingOrClosing)
{
    auto menu = MakeOpenMenu();
    menu.PointAt(OffsetFor(3, menu.GetCategory().weapons.size()));
    menu.Scroll(1.0F);
    EXPECT_EQ(menu.GetCategory().slot, WeaponMenuSlot::Secondary);
    EXPECT_EQ(menu.GetCategoryDirection(), 1);
    EXPECT_FALSE(menu.GetHighlightedSegment());
    menu.Scroll(1.0F);
    EXPECT_EQ(menu.GetCategory().slot, WeaponMenuSlot::Primary);
    menu.Scroll(-1.0F);
    EXPECT_EQ(menu.GetCategory().slot, WeaponMenuSlot::Secondary);
    EXPECT_EQ(menu.GetCategoryDirection(), -1);
    menu.Scroll(0.5F);
    EXPECT_EQ(menu.GetCategory().slot, WeaponMenuSlot::Secondary);
    menu.Scroll(0.5F);
    EXPECT_EQ(menu.GetCategory().slot, WeaponMenuSlot::Primary);
    EXPECT_TRUE(menu.IsVisible());
}

TEST(WeaponMenuTest, PrimaryChoiceLeadsToSecondaryAndSecondaryChoiceCloses)
{
    auto menu = MakeOpenMenu();
    menu.PointAt(OffsetFor(2, menu.GetCategory().weapons.size()));
    const auto primary = menu.Select(2, WeaponType::DesertEagles);
    ASSERT_TRUE(primary);
    EXPECT_EQ(primary->slot, WeaponMenuSlot::Primary);
    EXPECT_EQ(primary->weapon, WeaponType::Ak74);
    EXPECT_TRUE(menu.IsVisible());
    EXPECT_EQ(menu.GetCategory().slot, WeaponMenuSlot::Secondary);
    EXPECT_FALSE(menu.GetHighlightedSegment());

    const auto secondary = menu.Select(1, WeaponType::USSOCOM);
    ASSERT_TRUE(secondary);
    EXPECT_EQ(secondary->slot, WeaponMenuSlot::Secondary);
    EXPECT_EQ(secondary->weapon, WeaponType::Knife);
    EXPECT_FALSE(menu.IsVisible());
    EXPECT_FALSE(menu.Select(3, WeaponType::USSOCOM));

    menu.ObserveSoldier(true, true, 2);
    EXPECT_EQ(menu.GetCategory().slot, WeaponMenuSlot::Primary);
}

TEST(WeaponMenuTest, KeepingBothWeaponsLeavesMenuOpen)
{
    auto menu = MakeOpenMenu();
    EXPECT_FALSE(menu.Select(0, WeaponType::DesertEagles));
    EXPECT_EQ(menu.GetCategory().slot, WeaponMenuSlot::Secondary);
    EXPECT_FALSE(menu.Select(0, WeaponType::USSOCOM));
    EXPECT_TRUE(menu.IsVisible());
}

TEST(WeaponMenuTest, KeepingTheSecondaryClosesAfterAPrimaryChange)
{
    auto menu = MakeOpenMenu();
    ASSERT_TRUE(menu.Select(2, WeaponType::DesertEagles));
    EXPECT_FALSE(menu.Select(0, WeaponType::USSOCOM));
    EXPECT_FALSE(menu.IsVisible());
}

TEST(WeaponMenuTest, NumberKeysFollowSegmentOrder)
{
    EXPECT_EQ(GetWeaponMenuKeyLabel(0), '1');
    EXPECT_EQ(GetWeaponMenuKeyLabel(9), '0');
    EXPECT_EQ(GetWeaponMenuKeyLabel(10), '\0');
}

TEST(WeaponMenuTest, SelectionIsEquippedAfterRespawn)
{
    World world;
    world.GetStateManager()->OverrideMap(*SoldankTesting::MapBuilder::Empty()->Build());
    world.CreateSoldier(1);
    world.SpawnSoldier(1, glm::vec2{});
    ClientState client;
    world.KillSoldier(1);
    const auto& soldier = world.GetSoldier(1);
    client.weapon_menu.ObserveSoldier(true, soldier.dead_meat, soldier.life_sequence);
    client.weapon_menu.Scroll(1.0F);
    const auto selection =
      client.weapon_menu.Select(3, client.GetWeaponChoice(WeaponMenuSlot::Secondary));
    ASSERT_TRUE(selection);
    client.SetWeaponChoice(selection->slot, selection->weapon);
    client.SetWeaponChoice(WeaponMenuSlot::Primary, WeaponType::Barrett);
    world.UpdateWeaponChoices(
      1, client.primary_weapon_type_choice, client.secondary_weapon_type_choice);
    world.SpawnSoldier(1, glm::vec2{});
    EXPECT_EQ(soldier.weapons.at(0).GetWeaponParameters().kind, WeaponType::Barrett);
    EXPECT_EQ(soldier.weapons.at(1).GetWeaponParameters().kind, WeaponType::LAW);
}

TEST(WeaponMenuTest, SuppressedClickNeedsANewPressAndKeepsMovement)
{
    PlatformInput input;
    input.OnKey(GLFW_KEY_D, GLFW_PRESS, 0);
    input.OnMouseButton(GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS);
    input.SuppressHeldButton(GLFW_MOUSE_BUTTON_LEFT);
    EXPECT_FALSE(input.Button(GLFW_MOUSE_BUTTON_LEFT));
    EXPECT_TRUE(input.Key(GLFW_KEY_D));
    input.OnMouseButton(GLFW_MOUSE_BUTTON_LEFT, GLFW_RELEASE);
    input.OnMouseButton(GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS);
    EXPECT_TRUE(input.Button(GLFW_MOUSE_BUTTON_LEFT));
}

TEST(WeaponMenuAnimationTest, HighlightAndVisibilityMoveSmoothlyWithElapsedTime)
{
    auto menu = MakeOpenMenu();
    menu.Scroll(1.0F);
    menu.PointAt(OffsetFor(2, menu.GetCategory().weapons.size()));
    WeaponMenuAnimation single;
    WeaponMenuAnimation split;
    single.Update(menu, 0.05F);
    for (int step = 0; step < 5; ++step) {
        split.Update(menu, 0.01F);
    }
    EXPECT_GT(single.GetVisibility(), 0.0F);
    EXPECT_LT(single.GetVisibility(), 1.0F);
    EXPECT_GT(single.GetHighlight(2), 0.0F);
    EXPECT_LT(single.GetHighlight(2), 1.0F);
    EXPECT_NEAR(single.GetHighlight(2), split.GetHighlight(2), 0.001F);
    EXPECT_NEAR(single.GetVisibility(), split.GetVisibility(), 0.001F);
    EXPECT_FLOAT_EQ(single.GetHighlight(1), 0.0F);

    ASSERT_TRUE(menu.Select(2, WeaponType::USSOCOM));
    const float before_closing = single.GetVisibility();
    single.Update(menu, 0.01F);
    EXPECT_GT(single.GetVisibility(), 0.0F);
    EXPECT_LT(single.GetVisibility(), before_closing);
}

TEST(WeaponMenuAnimationTest, CategoryChangeRestartsItsTransition)
{
    auto menu = MakeOpenMenu();
    WeaponMenuAnimation animation;
    for (int step = 0; step < 10; ++step) {
        animation.Update(menu, 0.1F);
    }
    EXPECT_FLOAT_EQ(animation.GetCategoryProgress(), 1.0F);
    menu.Scroll(1.0F);
    animation.Update(menu, 0.01F);
    EXPECT_LT(animation.GetCategoryProgress(), 0.1F);
    EXPECT_FLOAT_EQ(animation.GetVisibility(), 1.0F);
}

TEST(WeaponMenuAnimationTest, SpritesGrowWithoutReachingNeighboringSegments)
{
    for (const std::size_t count : { 2, 4, 10, 14 }) {
        const glm::vec2 icon(270.0F, 81.0F);
        const auto idle = FitWeaponMenuSprite(icon, count, 0.0F);
        const auto selected = FitWeaponMenuSprite(icon, count, 1.0F);
        EXPECT_GT(selected.x, idle.x);
        EXPECT_NEAR(selected.x / selected.y, icon.x / icon.y, 0.001F);
        const float edge_distance = WeaponMenuGeometry::SPRITE_RADIUS *
                                    std::sin(std::numbers::pi_v<float> / static_cast<float>(count));
        EXPECT_LT(glm::length(selected) * 0.5F, edge_distance);
    }
}
} // namespace
