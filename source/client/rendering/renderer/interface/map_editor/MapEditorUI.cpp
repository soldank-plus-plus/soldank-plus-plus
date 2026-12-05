module;

#include <GLFW/glfw3.h>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include <algorithm>
#include <array>
#include <filesystem>
#include <memory>
#include <ranges>
#include <string>
#include <string_view>

export module MapEditorUI;

import Extern.Glm;

import ClientState;
import MapEditor.EditorAssetBrowser;
import MapEditor.EditorUiOptions;
import MapEditorToolDetailsWindow;
import MapEditorState;
import Application.Input.Shortcut;

import Shared.Core.State.StateManager;
import Shared.Core.Map.PMSConstants;
import Shared.Core.Map.PMSEnums;
import Shared.Core.Map.PMSStructs;
import Shared.Core.Map.Map;

export namespace Soldank::MapEditorUI
{
void Render(const StateManager& game_state_manager, ClientState& client_state);
void RenderFrameContents(const StateManager& game_state_manager, ClientState& client_state);
void RenderPlayTestEscapeMenu(ClientState& client_state);
} // namespace Soldank::MapEditorUI

namespace Soldank::MapEditorUI
{
ImGuiWindowFlags GetDefaultWindowFlags()
{
    return ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_AlwaysAutoResize |
           ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollWithMouse |
           ImGuiWindowFlags_NoCollapse;
}

void ApplyUiScale(float ui_scale)
{
    static const ImGuiStyle DEFAULT_STYLE = ImGui::GetStyle();
    static float applied_ui_scale = 0.0F;

    if (applied_ui_scale == ui_scale) {
        return;
    }

    ImGuiStyle& style = ImGui::GetStyle();
    style = DEFAULT_STYLE;
    style.ScaleAllSizes(ui_scale);
    ImGui::GetIO().FontGlobalScale = ui_scale;
    applied_ui_scale = ui_scale;
}

void BeginFrame(ClientState& client_state, bool is_gameplay_menu = false)
{
    ApplyUiScale(client_state.map_editor_state.ui_scale);

    ImGuiIO& io = ImGui::GetIO();
    const float mouse_y = is_gameplay_menu ? client_state.input.window_height -
                                               client_state.input.mouse_screen_position.y
                                           : client_state.input.mouse_screen_position.y;
    io.AddMousePosEvent(client_state.input.mouse_screen_position.x, mouse_y);
    io.MouseDrawCursor = false;
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    client_state.map_editor_state.is_mouse_hovering_over_ui = io.WantCaptureMouse;
    client_state.map_editor_state.is_modal_or_popup_open = false;
}

void EndFrame()
{
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

std::string GetShortcutModifierPrefix(int modifiers)
{
    return Soldank::GetShortcutModifierPrefix(modifiers);
}

std::string GetShortcutName(int shortcut)
{
    return Soldank::GetShortcutDisplayName(shortcut);
}

bool RenderShortcutItem(const char* name, const std::string& shortcut, bool is_selected)
{
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    const bool was_selected = ImGui::Selectable(name,
                                                is_selected,
                                                ImGuiSelectableFlags_AllowDoubleClick |
                                                  ImGuiSelectableFlags_SpanAllColumns);
    ImGui::TableSetColumnIndex(1);
    const float shortcut_width = ImGui::CalcTextSize(shortcut.c_str()).x;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() +
                         std::max(0.0F, ImGui::GetContentRegionAvail().x - shortcut_width));
    ImGui::TextUnformatted(shortcut.c_str());
    return was_selected;
}

void RenderMainMenuBar(const StateManager& game_state_manager, ClientState& client_state)
{
    if (!ImGui::BeginMainMenuBar()) {
        return;
    }

    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem(
              "New",
              GetShortcutName(GetShortcut(client_state.map_editor_state.shortcut_bindings,
                                          ShortcutId::MapEditorNew))
                .c_str())) {
            client_state.map_editor_state.event_create_document_tab.Notify();
        }
        if (ImGui::MenuItem(
              "Open...",
              GetShortcutName(GetShortcut(client_state.map_editor_state.shortcut_bindings,
                                          ShortcutId::MapEditorOpen))
                .c_str())) {
            client_state.map_editor_state.should_open_open_map_modal = true;
        }
        ImGui::Separator();
        if (ImGui::MenuItem(
              "Save",
              GetShortcutName(GetShortcut(client_state.map_editor_state.shortcut_bindings,
                                          ShortcutId::MapEditorSave))
                .c_str())) {
            if (game_state_manager.GetConstMap().GetName()) {
                client_state.map_editor_state.event_save_map.Notify(
                  "maps/" + *game_state_manager.GetConstMap().GetName());
                client_state.map_editor_state.is_map_changed = false;
            } else {
                client_state.map_editor_state.should_open_save_as_modal = true;
            }
        }
        if (ImGui::MenuItem(
              "Close tab",
              GetShortcutName(GetShortcut(client_state.map_editor_state.shortcut_bindings,
                                          ShortcutId::MapEditorCloseTab))
                .c_str())) {
            if (const auto active_tab_id = client_state.map_editor_state.active_document_tab_id) {
                client_state.map_editor_state.event_close_document_tab.Notify(*active_tab_id);
            }
        }
        ImGui::Separator();
        if (ImGui::MenuItem(
              "Settings...",
              GetShortcutName(GetShortcut(client_state.map_editor_state.shortcut_bindings,
                                          ShortcutId::MapEditorSettings))
                .c_str())) {
            client_state.map_editor_state.should_open_settings_modal = true;
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit")) {
        if (ImGui::MenuItem(
              "Undo",
              GetShortcutName(GetShortcut(client_state.map_editor_state.shortcut_bindings,
                                          ShortcutId::MapEditorUndo))
                .c_str(),
              false,
              client_state.map_editor_state.is_undo_enabled)) {
            client_state.map_editor_state.event_pressed_undo.Notify();
        }
        if (ImGui::MenuItem(
              "Redo",
              GetShortcutName(GetShortcut(client_state.map_editor_state.shortcut_bindings,
                                          ShortcutId::MapEditorRedo))
                .c_str(),
              false,
              client_state.map_editor_state.is_redo_enabled)) {
            client_state.map_editor_state.event_pressed_redo.Notify();
        }
        ImGui::Separator();
        if (ImGui::MenuItem(
              "Map settings...",
              GetShortcutName(GetShortcut(client_state.map_editor_state.shortcut_bindings,
                                          ShortcutId::MapEditorMapSettings))
                .c_str())) {
            client_state.map_editor_state.should_open_map_settings_modal = true;
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Run")) {
        const std::string play_mode_shortcut =
          GetShortcutName(client_state.map_editor_state.GetPlayModeShortcut());
        if (ImGui::MenuItem("Play", play_mode_shortcut.c_str())) {
            client_state.map_editor_state.event_pressed_play.Notify();
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View")) {
        ImGui::MenuItem(
          "Snap to grid", nullptr, &client_state.map_editor_state.is_snap_to_grid_enabled);
        ImGui::MenuItem(
          "Snap to vertices", nullptr, &client_state.map_editor_state.is_snap_to_vertices_enabled);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Windows")) {
        if (ImGui::MenuItem("Show all")) {
            client_state.map_editor_state.is_tools_window_visible = true;
            client_state.map_editor_state.is_properties_window_visible = true;
            client_state.map_editor_state.is_display_window_visible = true;
            client_state.map_editor_state.is_palette_window_visible = true;
        }
        if (ImGui::MenuItem("Hide all")) {
            client_state.map_editor_state.is_tools_window_visible = false;
            client_state.map_editor_state.is_properties_window_visible = false;
            client_state.map_editor_state.is_display_window_visible = false;
            client_state.map_editor_state.is_palette_window_visible = false;
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Tools", "", client_state.map_editor_state.is_tools_window_visible)) {
            client_state.map_editor_state.is_tools_window_visible =
              !client_state.map_editor_state.is_tools_window_visible;
        }
        if (ImGui::MenuItem(
              "Properties", "", client_state.map_editor_state.is_properties_window_visible)) {
            client_state.map_editor_state.is_properties_window_visible =
              !client_state.map_editor_state.is_properties_window_visible;
        }
        if (ImGui::MenuItem(
              "Display", "", client_state.map_editor_state.is_display_window_visible)) {
            client_state.map_editor_state.is_display_window_visible =
              !client_state.map_editor_state.is_display_window_visible;
        }
        if (ImGui::MenuItem(
              "Palette", "", client_state.map_editor_state.is_palette_window_visible)) {
            client_state.map_editor_state.is_palette_window_visible =
              !client_state.map_editor_state.is_palette_window_visible;
        }
        ImGui::EndMenu();
    }
    const float close_button_width =
      ImGui::CalcTextSize("X").x + ImGui::GetStyle().FramePadding.x * 2.0F;
    ImGui::SetCursorPosX(ImGui::GetWindowWidth() - close_button_width -
                         ImGui::GetStyle().WindowPadding.x);
    if (ImGui::Button("X")) {
        client_state.map_editor_state.event_close_application_requested.Notify();
    }
    ImGui::EndMainMenuBar();
}

void RenderOpenMapModal(ClientState& client_state)
{
    if (client_state.map_editor_state.should_open_open_map_modal) {
        client_state.map_editor_state.should_open_open_map_modal = false;
        ImGui::OpenPopup("Open map...");
    }

    if (ImGui::BeginPopupModal("Open map...", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        client_state.map_editor_state.is_modal_or_popup_open = true;

        std::vector<std::filesystem::path> map_paths;
        const std::filesystem::path maps_directory = "maps";
        if (std::filesystem::is_directory(maps_directory)) {
            for (const auto& entry : std::filesystem::directory_iterator(maps_directory)) {
                if (entry.is_regular_file() && entry.path().extension() == ".pms") {
                    map_paths.push_back(entry.path());
                }
            }
        }
        std::ranges::sort(map_paths);

        ImGui::TextUnformatted("Select a map from maps/");
        ImGui::BeginChild("MapList", ImVec2(360.0F, 260.0F), true);
        for (const auto& map_path : map_paths) {
            const std::string map_name = map_path.filename().string();
            if (ImGui::Selectable(map_name.c_str())) {
                client_state.map_editor_state.event_open_map.Notify(map_path.string());
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndChild();

        if (ImGui::Button("Cancel")) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

template<std::size_t Size>
void CopyToInputBuffer(std::array<char, Size>& input_buffer, std::string_view value)
{
    input_buffer.fill(0);
    const std::size_t copy_size = std::min(value.size(), input_buffer.size() - 1);
    std::ranges::copy_n(value.begin(), copy_size, input_buffer.begin());
}

template<std::size_t Size>
std::string ReadInputBuffer(const std::array<char, Size>& input_buffer)
{
    std::string value(input_buffer.begin(), input_buffer.end());
    std::erase(value, 0);
    return value;
}

void RenderSaveAsModal(const StateManager& game_state_manager, ClientState& client_state)
{
    if (client_state.map_editor_state.should_open_save_as_modal) {
        client_state.map_editor_state.should_open_save_as_modal = false;
        client_state.map_editor_state.save_as_map_name_input.fill(0);
        if (game_state_manager.GetConstMap().GetName()) {
            CopyToInputBuffer(client_state.map_editor_state.save_as_map_name_input,
                              *game_state_manager.GetConstMap().GetName());
        }
        ImGui::OpenPopup("Save as...");
    }

    if (ImGui::BeginPopupModal("Save as...", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        client_state.map_editor_state.is_modal_or_popup_open = true;

        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) &&
            !ImGui::IsAnyItemActive() && !ImGui::IsMouseClicked(0)) {
            ImGui::SetKeyboardFocusHere(0);
        }
        ImGui::InputText("##NewMapNameInput",
                         client_state.map_editor_state.save_as_map_name_input.data(),
                         MAP_NAME_MAX_LENGTH);

        float cancel_button_width =
          ImGui::CalcTextSize("Cancel").x + ImGui::GetStyle().FramePadding.x * 2.F;
        float save_button_width =
          ImGui::CalcTextSize("Save").x + ImGui::GetStyle().FramePadding.x * 2.F;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x -
                             cancel_button_width - save_button_width -
                             ImGui::GetStyle().ItemSpacing.x);
        if (ImGui::Button("Cancel")) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Save")) {
            std::string new_map_name =
              ReadInputBuffer(client_state.map_editor_state.save_as_map_name_input);
            new_map_name += ".pms";
            client_state.map_editor_state.event_set_map_name.Notify(new_map_name);
            client_state.map_editor_state.event_save_map.Notify("maps/" + new_map_name);
            client_state.map_editor_state.is_map_changed = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void RenderToolsWindow(ClientState& client_state, ImGuiWindowFlags default_window_flags)
{
    if (!client_state.map_editor_state.is_tools_window_visible) {
        return;
    }

    ImGui::Begin("Tools", nullptr, default_window_flags);

    for (const auto& tool_option : EditorUiOptions::GetToolOptions()) {
        const std::string shortcut_name =
          GetShortcutName(client_state.map_editor_state.GetToolShortcut(
            static_cast<std::size_t>(tool_option.second)));
        const std::string tool_label =
          shortcut_name.empty() ? std::string(tool_option.first)
                                : std::string(tool_option.first) + " (" + shortcut_name + ")";
        if (std::ranges::contains(EditorUiOptions::GetDisabledToolTypes(), tool_option.second)) {
            ImGui::Selectable(tool_label.c_str(),
                              client_state.map_editor_state.selected_tool == tool_option.second,
                              ImGuiSelectableFlags_Disabled);
            ImGui::SetItemTooltip("This tool is not implemented yet. Coming soon!");
            continue;
        }

        if (ImGui::Selectable(tool_label.c_str(),
                              client_state.map_editor_state.selected_tool == tool_option.second)) {
            if (client_state.map_editor_state.selected_tool != tool_option.second) {
                client_state.map_editor_state.event_selected_new_tool.Notify(tool_option.second);
            }
            client_state.map_editor_state.selected_tool = tool_option.second;
        }
    }

    ImGui::End();
}

void RenderPropertiesWindow(const StateManager& game_state_manager,
                            ClientState& client_state,
                            ImGuiWindowFlags default_window_flags)
{
    if (!client_state.map_editor_state.is_properties_window_visible) {
        return;
    }

    ImGui::Begin("Properties", nullptr, default_window_flags);
    ImGui::Text("Polygons: %zu/%d",
                game_state_manager.GetConstMap().GetPolygons().size(),
                MAX_POLYGONS_COUNT);
    ImGui::Text("Sceneries: %zu/%d",
                game_state_manager.GetConstMap().GetSceneryInstances().size(),
                MAX_SCENERIES_COUNT);
    ImGui::Text("Spawns: %zu/%d",
                game_state_manager.GetConstMap().GetSpawnPoints().size(),
                MAX_SPAWN_POINTS_COUNT);
    ImGui::Text("Colliders: %zu/128", game_state_manager.GetConstMap().GetColliders().size());
    ImGui::Text("Waypoints: %zu/500", game_state_manager.GetConstMap().GetWayPoints().size());
    ImGui::Text("Connections: 0"); // TODO: Add connections of waypoints
    glm::vec2 map_dimensions;
    map_dimensions.x =
      game_state_manager.GetConstMap().GetBoundaries()[Map::MapBoundary::RightBoundary] -
      game_state_manager.GetConstMap().GetBoundaries()[Map::MapBoundary::LeftBoundary];
    map_dimensions.y =
      game_state_manager.GetConstMap().GetBoundaries()[Map::MapBoundary::BottomBoundary] -
      game_state_manager.GetConstMap().GetBoundaries()[Map::MapBoundary::TopBoundary];
    ImGui::Text("Dimensions: %.0fx%.0f", map_dimensions.x, map_dimensions.y);
    ImGui::End();
}

void RenderDisplayWindow(ClientState& client_state, ImGuiWindowFlags default_window_flags)
{
    if (!client_state.map_editor_state.is_display_window_visible) {
        return;
    }

    ImGui::Begin("Display", nullptr, default_window_flags);

    ImGui::Checkbox("Background", &client_state.world_render_options.draw_background);
    ImGui::Checkbox("Polygons", &client_state.world_render_options.draw_polygons);
    ImGui::Checkbox("Sceneries", &client_state.world_render_options.draw_sceneries);
    ImGui::Checkbox("Spawn points", &client_state.map_editor_state.draw_spawn_points);
    ImGui::Checkbox("Wireframe", &client_state.map_editor_state.draw_wireframe);
    ImGui::Checkbox("Grid", &client_state.map_editor_state.is_grid_visible);

    ImGui::End();
}

void RenderPaletteWindow(ClientState& client_state, ImGuiWindowFlags default_window_flags)
{
    if (!client_state.map_editor_state.is_palette_window_visible) {
        return;
    }

    const float palette_width = 204.0F * client_state.map_editor_state.ui_scale;
    int table_column_count = 12;

    ImGui::Begin("Palette", nullptr, default_window_flags);

    ImGui::SetNextItemWidth(palette_width);
    ImGui::ColorPicker4("##PaletteColorPicker",
                        client_state.map_editor_state.palette_current_color.data(),
                        ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_DisplayRGB |
                          ImGuiColorEditFlags_DisplayHex | ImGuiColorEditFlags_NoSidePreview);

    int opacity_percent = EditorUiOptions::AlphaToOpacityPercent(
      client_state.map_editor_state.palette_current_color.at(3));
    ImGui::SetNextItemWidth(palette_width);
    if (ImGui::DragInt("##PaletteOpacityPercent",
                       &opacity_percent,
                       1.0F,
                       0,
                       100,
                       "Opacity: %d%%",
                       ImGuiSliderFlags_AlwaysClamp)) {
        client_state.map_editor_state.palette_current_color.at(3) =
          EditorUiOptions::OpacityPercentToAlpha(opacity_percent);
    }

    ImVec2 cell_padding(0.0F, 0.0F);
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, cell_padding);
    if (ImGui::BeginTable("PaletteSavedColorsTable",
                          table_column_count,
                          ImGuiTableFlags_NoPadOuterX | ImGuiTableFlags_NoPadInnerX |
                            ImGuiTableFlags_BordersOuter)) {

        for (int i = 0; auto& saved_color : client_state.map_editor_state.palette_saved_colors) {

            if (i % table_column_count == 0) {
                ImGui::TableNextRow(ImGuiTableRowFlags_None, 1.0F);
            }
            ImGui::TableSetColumnIndex(i % table_column_count);

            ImVec4 im_color{ saved_color.x, saved_color.y, saved_color.z, saved_color.w };

            std::string label = "PaletteColorButton";
            label += std::to_string(i);

            ImVec2 size(palette_width / (float)table_column_count,
                        palette_width / (float)table_column_count);

            if (ImGui::ColorButton(label.c_str(),
                                   im_color,
                                   ImGuiColorEditFlags_AlphaPreview |
                                     ImGuiColorEditFlags_NoDragDrop | ImGuiColorEditFlags_NoBorder,
                                   size)) {
                client_state.map_editor_state.palette_current_color.at(0) = im_color.x;
                client_state.map_editor_state.palette_current_color.at(1) = im_color.y;
                client_state.map_editor_state.palette_current_color.at(2) = im_color.z;
                client_state.map_editor_state.palette_current_color.at(3) = im_color.w;
            }

            if (ImGui::IsItemHovered() && ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {
                saved_color.x = client_state.map_editor_state.palette_current_color.at(0);
                saved_color.y = client_state.map_editor_state.palette_current_color.at(1);
                saved_color.z = client_state.map_editor_state.palette_current_color.at(2);
                saved_color.w = client_state.map_editor_state.palette_current_color.at(3);
                client_state.map_editor_state.event_palette_saved_colors_changed.Notify();
            }
            ++i;
        }
        ImGui::EndTable();
    }
    ImGui::PopStyleVar();
    ImGui::End();
}

void RenderMapTabBar(ClientState& client_state)
{
    const ImGuiViewport* viewport = ImGui::GetMainViewport();

    ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x, viewport->Pos.y + ImGui::GetFrameHeight()));
    ImGui::SetNextWindowSize(ImVec2(viewport->Size.x, ImGui::GetFrameHeight()));

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoSavedSettings |
                             ImGuiWindowFlags_NoBringToFrontOnFocus |
                             ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_MenuBar;

    if (ImGui::Begin("MapTabBarWindow", nullptr, flags)) {
        if (ImGui::BeginMenuBar()) {
            auto& map_editor_state = client_state.map_editor_state;
            const auto document_tabs = map_editor_state.document_tabs;
            const bool is_document_tab_selection_synchronizing =
              map_editor_state.last_rendered_document_tab_id.has_value() &&
              map_editor_state.last_rendered_document_tab_id !=
                map_editor_state.active_document_tab_id;

            if (ImGui::BeginTabBar("#MapTabBar", ImGuiTabBarFlags_Reorderable)) {
                for (std::size_t index = 0; index < document_tabs.size(); ++index) {
                    const auto& tab = document_tabs.at(index);
                    std::string label = tab.name + "###MapTab" + std::to_string(tab.id);
                    ImGuiTabItemFlags tab_flags =
                      tab.is_dirty ? ImGuiTabItemFlags_UnsavedDocument : ImGuiTabItemFlags_None;
                    if (is_document_tab_selection_synchronizing &&
                        map_editor_state.active_document_tab_id == tab.id) {
                        tab_flags |= ImGuiTabItemFlags_SetSelected;
                    }

                    bool should_keep_tab_open = true;
                    const bool is_tab_active =
                      ImGui::BeginTabItem(label.c_str(), &should_keep_tab_open, tab_flags);
                    if (!is_document_tab_selection_synchronizing && should_keep_tab_open &&
                        is_tab_active && map_editor_state.active_document_tab_id != tab.id) {
                        map_editor_state.event_select_document_tab.Notify(tab.id);
                    }
                    if (is_tab_active) {
                        ImGui::EndTabItem();
                    }
                    if (!should_keep_tab_open) {
                        map_editor_state.event_close_document_tab.Notify(tab.id);
                    }
                }
                if (ImGui::TabItemButton(
                      "+##MapTabAdd", ImGuiTabItemFlags_NoReorder | ImGuiTabItemFlags_Trailing)) {
                    map_editor_state.event_create_document_tab.Notify();
                }
                ImGui::EndTabBar();
            }
            map_editor_state.last_rendered_document_tab_id =
              map_editor_state.active_document_tab_id;
            ImGui::EndMenuBar();
        }
        ImGui::End();
    }
}

void RenderStatusBar(const StateManager& game_state_manager, ClientState& client_state)
{
    const ImGuiViewport* viewport = ImGui::GetMainViewport();

    ImGui::SetNextWindowPos(
      ImVec2(viewport->Pos.x, viewport->Pos.y + viewport->Size.y - ImGui::GetFrameHeight()));
    ImGui::SetNextWindowSize(ImVec2(viewport->Size.x, ImGui::GetFrameHeight()));

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoSavedSettings |
                             ImGuiWindowFlags_NoBringToFrontOnFocus |
                             ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_MenuBar;

    if (ImGui::Begin("StatusBar", nullptr, flags)) {
        if (ImGui::BeginMenuBar()) {
            ImGui::Text("%s",
                        game_state_manager.GetConstMap().GetName().value_or("Untitled").c_str());
            ImGui::SameLine(0, viewport->Size.x / 10.0F);
            ImGui::Text("Zoom: %.0f%%",
                        // TODO: need to invert zoom on camera class level instead of this
                        (1.0F / client_state.camera.view.GetZoom()) * 100.0F);
            ImGui::SameLine(0, viewport->Size.x / 10.0F);
            ImGui::Text("%s",
                        client_state.map_editor_state.current_tool_action_description.c_str());
            ImGui::SameLine(0, viewport->Size.x / 10.0F);
            ImGui::Text("Mouse position: %.0f, %.0f",
                        client_state.input.mouse_map_position.x,
                        client_state.input.mouse_map_position.y);
            ImGui::EndMenuBar();
        }
        ImGui::End();
    }
}

void RenderSpawnPointPopup(ClientState& client_state)
{
    if (client_state.map_editor_state.should_open_spawn_point_type_popup) {
        ImGui::OpenPopup("SpawnPointPopupMenu");
        client_state.map_editor_state.should_open_spawn_point_type_popup = false;
    }
    if (ImGui::BeginPopup("SpawnPointPopupMenu", ImGuiWindowFlags_NoMove)) {
        client_state.map_editor_state.is_modal_or_popup_open = true;

        for (const auto& spawn_point_option : EditorUiOptions::GetSpawnPointOptions()) {
            if (ImGui::Selectable(spawn_point_option.first.data(),
                                  client_state.map_editor_state.selected_spawn_point_type ==
                                    spawn_point_option.second)) {
                client_state.map_editor_state.selected_spawn_point_type = spawn_point_option.second;
            }
        }
        ImGui::EndPopup();
    }
}

void RenderPolygonTypePopup(ClientState& client_state)
{
    if (client_state.map_editor_state.should_open_polygon_type_popup) {
        ImGui::OpenPopup("PolygonTypePopupMenu");
        client_state.map_editor_state.should_open_polygon_type_popup = false;
    }

    if (ImGui::BeginPopup("PolygonTypePopupMenu", ImGuiWindowFlags_NoMove)) {
        client_state.map_editor_state.is_modal_or_popup_open = true;

        for (const auto& polygon_type_option : EditorUiOptions::GetPolygonTypeOptions()) {
            if (ImGui::Selectable(polygon_type_option.first.data(),
                                  client_state.map_editor_state.polygon_tool_polygon_type ==
                                    polygon_type_option.second)) {
                client_state.map_editor_state.polygon_tool_polygon_type =
                  polygon_type_option.second;
            }
        }
        ImGui::EndPopup();
    }
}

void RenderSelectionContextMenu(ClientState& client_state)
{
    if (client_state.map_editor_state.should_open_selection_context_menu) {
        ImGui::OpenPopup("SelectionContextMenu");
        client_state.map_editor_state.should_open_selection_context_menu = false;
    }

    if (ImGui::BeginPopup("SelectionContextMenu")) {
        client_state.map_editor_state.is_modal_or_popup_open = true;
        const bool has_copyable_selection =
          !client_state.map_editor_state.selected_polygon_vertices.empty() ||
          !client_state.map_editor_state.selected_scenery_ids.empty() ||
          !client_state.map_editor_state.selected_spawn_point_ids.empty();

        if (ImGui::MenuItem("Bring To Front", nullptr, false, has_copyable_selection)) {
            client_state.map_editor_state.event_selection_layer_order_changed.Notify(
              SelectionLayerOrder::BringToFront);
        }
        if (ImGui::MenuItem("Bring Forward", nullptr, false, has_copyable_selection)) {
            client_state.map_editor_state.event_selection_layer_order_changed.Notify(
              SelectionLayerOrder::BringForward);
        }
        if (ImGui::MenuItem("Send Backward", nullptr, false, has_copyable_selection)) {
            client_state.map_editor_state.event_selection_layer_order_changed.Notify(
              SelectionLayerOrder::SendBackward);
        }
        if (ImGui::MenuItem("Send To Back", nullptr, false, has_copyable_selection)) {
            client_state.map_editor_state.event_selection_layer_order_changed.Notify(
              SelectionLayerOrder::SendToBack);
        }
        ImGui::Separator();

        if (ImGui::MenuItem("Copy", "CTRL+C", false, has_copyable_selection)) {
            client_state.map_editor_state.event_pressed_copy.Notify();
        }
        if (ImGui::MenuItem("Paste", "CTRL+V")) {
            client_state.map_editor_state.event_pressed_paste.Notify();
        }
        ImGui::EndPopup();
    }
}

void RenderSceneryPickerPopup(ClientState& client_state)
{
    if (client_state.map_editor_state.should_open_scenery_picker_popup) {
        client_state.map_editor_state.all_sceneries_in_directory =
          EditorAssetBrowser::LoadSceneryNames();

        if (client_state.map_editor_state.selected_scenery_to_place.empty() &&
            !client_state.map_editor_state.all_sceneries_in_directory.empty()) {

            client_state.map_editor_state.selected_scenery_to_place =
              client_state.map_editor_state.all_sceneries_in_directory.front();
        }

        client_state.map_editor_state.should_open_scenery_picker_popup = false;

        client_state.map_editor_state.scenery_search_filter.fill(0);
        ImGui::OpenPopup("SceneryPickerPopupMenu");
    }

    if (ImGui::BeginPopup("SceneryPickerPopupMenu")) {
        client_state.map_editor_state.is_modal_or_popup_open = true;

        ImGui::SeparatorText("Search:");
        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) &&
            !ImGui::IsAnyItemActive() && !ImGui::IsMouseClicked(0)) {
            ImGui::SetKeyboardFocusHere(0);
        }
        ImGui::InputText("##ScenerySearchInput",
                         client_state.map_editor_state.scenery_search_filter.data(),
                         client_state.map_editor_state.scenery_search_filter.size());
        std::string search_filter =
          ReadInputBuffer(client_state.map_editor_state.scenery_search_filter);
        ImGui::Separator();
        for (const auto& scenery_file_name :
             client_state.map_editor_state.all_sceneries_in_directory) {

            if (!search_filter.empty() &&
                scenery_file_name.find(search_filter) == std::string::npos) {
                continue;
            }

            if (ImGui::Selectable(scenery_file_name.c_str(),
                                  client_state.map_editor_state.selected_scenery_to_place ==
                                    scenery_file_name)) {
                client_state.map_editor_state.selected_scenery_to_place = scenery_file_name;
                client_state.map_editor_state.event_scenery_texture_changed.Notify(
                  scenery_file_name);
            }
        }
        ImGui::EndPopup();
    }
}

void RenderMapSettingsWeatherAndStep(const StateManager& game_state_manager,
                                     ClientState& client_state)
{
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    if (ImGui::BeginTable("weather_and_step_table", 2, ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::SeparatorText("Weather type");
        ImGui::TableSetColumnIndex(1);
        ImGui::SeparatorText("Step type");
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);

        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
        if (ImGui::BeginCombo("##WeatherInput",
                              game_state_manager.GetConstMap().GetWeatherTypeText().c_str())) {
            for (const auto& weather_option : EditorUiOptions::GetWeatherOptions()) {
                if (ImGui::Selectable(weather_option.first.data(),
                                      game_state_manager.GetConstMap().GetWeatherType() ==
                                        weather_option.second)) {
                    client_state.map_editor_state.event_set_map_weather_type.Notify(
                      weather_option.second);
                }
            }
            ImGui::EndCombo();
        }

        ImGui::TableSetColumnIndex(1);
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
        if (ImGui::BeginCombo("##StepsInput",
                              game_state_manager.GetConstMap().GetStepTypeText().c_str())) {
            for (const auto& step_option : EditorUiOptions::GetStepOptions()) {
                if (ImGui::Selectable(step_option.first.data(),
                                      game_state_manager.GetConstMap().GetStepType() ==
                                        step_option.second)) {
                    client_state.map_editor_state.event_set_map_step_type.Notify(
                      step_option.second);
                }
            }
            ImGui::EndCombo();
        }
        ImGui::EndTable();
    }
}

void RenderMapSettingsKits(const StateManager& game_state_manager,
                           ClientState& client_state,
                           std::string_view drag_int_tooltip)
{
    ImGui::Separator();
    float drag_int_width = ImGui::CalcTextSize("Medical kits: 99").x + 50.0F;
    int grenades_count = game_state_manager.GetConstMap().GetGrenadesCount();
    ImGui::SetNextItemWidth(drag_int_width);
    if (ImGui::DragInt("##GrenadesInput", &grenades_count, 0.1F, 0, 12, "Grenades: %d")) {
        if (grenades_count < 0) {
            grenades_count = 0;
        }
        if (grenades_count > 12) {
            grenades_count = 12;
        }
        client_state.map_editor_state.event_set_map_grenades_count.Notify(grenades_count);
    }
    ImGui::SetItemTooltip("%s", drag_int_tooltip.data());

    ImGui::SameLine();

    int medikits_count = game_state_manager.GetConstMap().GetMedikitsCount();
    ImGui::SetNextItemWidth(drag_int_width);
    if (ImGui::DragInt("##MedikitsInput", &medikits_count, 0.1F, 0, 12, "Medical kits: %d")) {
        if (medikits_count < 0) {
            medikits_count = 0;
        }
        if (medikits_count > 12) {
            medikits_count = 12;
        }
        client_state.map_editor_state.event_set_map_medikits_count.Notify(medikits_count);
    }
    ImGui::SetItemTooltip("%s", drag_int_tooltip.data());
}

void RenderMapSettingsJetFuel(const StateManager& game_state_manager,
                              ClientState& client_state,
                              std::string_view drag_int_tooltip)
{
    ImVec2 jet_fuel_buttons_size(ImGui::GetContentRegionAvail().x / 4.0F - 9.0F, 0);
    ImGui::SeparatorText("Jet fuel:");

    int option_index = 0;
    for (const auto& jet_fuel_option : EditorUiOptions::GetJetFuelOptions()) {
        if (option_index > 0 && option_index % 4 != 0) {
            ImGui::SameLine();
        }

        std::string button_label =
          std::string(jet_fuel_option.label) + "##JetFuelInput" + std::string(jet_fuel_option.id);
        if (ImGui::Button(button_label.c_str(), jet_fuel_buttons_size)) {
            client_state.map_editor_state.event_set_map_jet_count.Notify(jet_fuel_option.value);
        }
        ImGui::SetItemTooltip("Value: %d", jet_fuel_option.value);
        ++option_index;
    }

    int jet_count = game_state_manager.GetConstMap().GetJetCount();
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    if (ImGui::DragInt("##JetFuelCustomInput", &jet_count, 1.0F, 0, 25999)) {
        if (jet_count < 0) {
            jet_count = 0;
        }
        if (jet_count > 25999) {
            jet_count = 25999;
        }
        client_state.map_editor_state.event_set_map_jet_count.Notify(jet_count);
    }
    ImGui::SetItemTooltip("%s", drag_int_tooltip.data());
}

void RenderMapSettingsTextureAndBackground(const StateManager& game_state_manager,
                                           ClientState& client_state)
{
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    if (ImGui::BeginTable("texture_and_background_table", 2, ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::SeparatorText("Background");
        ImGui::TableSetColumnIndex(1);
        ImGui::SeparatorText("Texture");

        ImGui::TableNextRow();

        ImVec2 color_button_size(ImGui::GetContentRegionAvail().x,
                                 ImGui::GetContentRegionAvail().x / 2.0F + 15.0F);

        ImGui::TableSetColumnIndex(0);
        PMSColor top_background_color = game_state_manager.GetConstMap().GetBackgroundTopColor();
        ImVec4 im_top_background_color = ImVec4((float)top_background_color.red / 255.0F,
                                                (float)top_background_color.green / 255.0F,
                                                (float)top_background_color.blue / 255.0F,
                                                (float)top_background_color.alpha / 255.0F);
        if (ImGui::ColorButton("TopBackgroundColorButton",
                               im_top_background_color,
                               ImGuiColorEditFlags_NoLabel | ImGuiColorEditFlags_NoAlpha,
                               color_button_size)) {
            ImGui::OpenPopup("TopBackgroundColorPicker");
        }
        if (ImGui::BeginPopup("TopBackgroundColorPicker")) {
            if (ImGui::ColorPicker4("##topcolorpicker1",
                                    &im_top_background_color.x,
                                    ImGuiColorEditFlags_NoLabel | ImGuiColorEditFlags_NoAlpha)) {
                top_background_color.red = (unsigned char)(im_top_background_color.x * 255.0F);
                top_background_color.green = (unsigned char)(im_top_background_color.y * 255.0F);
                top_background_color.blue = (unsigned char)(im_top_background_color.z * 255.0F);
                top_background_color.alpha = (unsigned char)(im_top_background_color.w * 255.0F);
                client_state.map_editor_state.event_set_map_background_top_color.Notify(
                  top_background_color);
            }
            ImGui::EndPopup();
        }

        PMSColor bottom_background_color =
          game_state_manager.GetConstMap().GetBackgroundBottomColor();
        ImVec4 im_bottom_background_color = ImVec4((float)bottom_background_color.red / 255.0F,
                                                   (float)bottom_background_color.green / 255.0F,
                                                   (float)bottom_background_color.blue / 255.0F,
                                                   (float)bottom_background_color.alpha / 255.0F);
        if (ImGui::ColorButton("BottomBackgroundColorButton",
                               im_bottom_background_color,
                               ImGuiColorEditFlags_NoLabel | ImGuiColorEditFlags_NoAlpha,
                               color_button_size)) {
            ImGui::OpenPopup("BottomBackgroundColorPicker");
        }
        if (ImGui::BeginPopup("BottomBackgroundColorPicker")) {
            if (ImGui::ColorPicker4("##bottomcolorpicker1",
                                    &im_bottom_background_color.x,
                                    ImGuiColorEditFlags_NoLabel | ImGuiColorEditFlags_NoAlpha)) {
                bottom_background_color.red =
                  (unsigned char)(im_bottom_background_color.x * 255.0F);
                bottom_background_color.green =
                  (unsigned char)(im_bottom_background_color.y * 255.0F);
                bottom_background_color.blue =
                  (unsigned char)(im_bottom_background_color.z * 255.0F);
                bottom_background_color.alpha =
                  (unsigned char)(im_bottom_background_color.w * 255.0F);
                client_state.map_editor_state.event_set_map_background_bottom_color.Notify(
                  bottom_background_color);
            }
            ImGui::EndPopup();
        }

        ImGui::TableSetColumnIndex(1);
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
        if (ImGui::BeginCombo("##TextureComboPicker",
                              game_state_manager.GetConstMap().GetTextureName().c_str())) {

            if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) &&
                !ImGui::IsAnyItemActive() && !ImGui::IsMouseClicked(0)) {
                ImGui::SetKeyboardFocusHere(0);
            }
            ImGui::InputText("##TextureSearchFilterInput",
                             client_state.map_editor_state.texture_search_filter.data(),
                             client_state.map_editor_state.texture_search_filter.size());
            std::string search_filter =
              ReadInputBuffer(client_state.map_editor_state.texture_search_filter);
            ImGui::Separator();

            std::filesystem::path map_texture_in_png =
              game_state_manager.GetConstMap().GetTextureName();
            map_texture_in_png.replace_extension(".png");
            for (const auto& texture_file_name :
                 client_state.map_editor_state.all_textures_in_directory) {

                if (!search_filter.empty() &&
                    texture_file_name.find(search_filter) == std::string::npos) {
                    continue;
                }

                if (ImGui::Selectable(texture_file_name.c_str(),
                                      texture_file_name ==
                                          game_state_manager.GetConstMap().GetTextureName() ||
                                        texture_file_name == map_texture_in_png.string())) {

                    client_state.map_editor_state.event_set_map_texture_name.Notify(
                      texture_file_name);
                }
            }
            ImGui::EndCombo();
        }

        ImGui::Image((ImTextureID)(intptr_t)client_state.map_editor_state.polygon_texture_opengl_id,
                     { ImGui::GetContentRegionAvail().x, ImGui::GetContentRegionAvail().x });

        ImGui::EndTable();
    }
}

void RenderMapSettingsModal(const StateManager& game_state_manager, ClientState& client_state)
{
    if (client_state.map_editor_state.should_open_map_settings_modal) {
        client_state.map_editor_state.should_open_map_settings_modal = false;
        client_state.map_editor_state.all_textures_in_directory =
          EditorAssetBrowser::LoadTextureNames();

        client_state.map_editor_state.texture_search_filter.fill(0);

        ImGui::OpenPopup("Map settings");
    }

    if (ImGui::BeginPopupModal("Map settings", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        client_state.map_editor_state.is_modal_or_popup_open = true;

        constexpr std::string_view DRAG_INT_TOOLTIP =
          "Drag left or right to change.\n\nDouble-click to input text manually.";
        auto& description_input = client_state.map_editor_state.map_description_input;
        description_input.fill(0);
        const std::string map_description = game_state_manager.GetConstMap().GetDescription();
        std::ranges::copy(map_description | std::views::take(DESCRIPTION_MAX_LENGTH),
                          description_input.begin());
        ImGui::SeparatorText("Description");
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
        if (ImGui::InputText(
              "##DescriptionInput", description_input.data(), description_input.size())) {
            client_state.map_editor_state.event_set_map_description.Notify(
              std::string(description_input.data()));
        }

        RenderMapSettingsWeatherAndStep(game_state_manager, client_state);
        RenderMapSettingsKits(game_state_manager, client_state, DRAG_INT_TOOLTIP);
        RenderMapSettingsJetFuel(game_state_manager, client_state, DRAG_INT_TOOLTIP);
        RenderMapSettingsTextureAndBackground(game_state_manager, client_state);

        ImGui::Separator();

        float close_button_width =
          ImGui::CalcTextSize("CLOSE").x + ImGui::GetStyle().FramePadding.x * 2.F;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x -
                             close_button_width);
        if (ImGui::Button("CLOSE")) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void RenderSettingsModal(ClientState& client_state)
{
    if (client_state.map_editor_state.should_open_settings_modal) {
        client_state.map_editor_state.should_open_settings_modal = false;
        client_state.map_editor_state.selected_settings_section = SettingsSection::General;
        client_state.map_editor_state.selected_shortcut = ShortcutSelection::None;
        client_state.map_editor_state.selected_tool_shortcut_index = -1;
        client_state.map_editor_state.pending_ui_scale = client_state.map_editor_state.ui_scale;
        ImGui::OpenPopup("Settings");
    }

    const float ui_scale = client_state.map_editor_state.ui_scale;
    ImGui::SetNextWindowSize({ 480.0F * ui_scale, 275.0F * ui_scale }, ImGuiCond_Always);
    if (ImGui::BeginPopupModal("Settings", nullptr, ImGuiWindowFlags_NoResize)) {
        client_state.map_editor_state.is_modal_or_popup_open = true;

        const bool is_shortcuts_section =
          client_state.map_editor_state.selected_settings_section == SettingsSection::Shortcuts;
        const float settings_content_height = 170.0F * ui_scale;
        const float navigation_height =
          settings_content_height + ImGui::GetFrameHeightWithSpacing();
        ImGui::BeginChild("Settings navigation", { 130.0F * ui_scale, navigation_height }, true);
        if (ImGui::Selectable("General",
                              client_state.map_editor_state.selected_settings_section ==
                                SettingsSection::General)) {
            client_state.map_editor_state.selected_settings_section = SettingsSection::General;
        }
        if (ImGui::Selectable("Shortcuts",
                              client_state.map_editor_state.selected_settings_section ==
                                SettingsSection::Shortcuts)) {
            client_state.map_editor_state.selected_settings_section = SettingsSection::Shortcuts;
        }
        ImGui::EndChild();

        ImGui::SameLine();

        ImGui::BeginGroup();
        ImGui::BeginChild("Settings content", { 310.0F * ui_scale, settings_content_height }, true);
        if (client_state.map_editor_state.selected_settings_section == SettingsSection::General) {
            ImGui::SeparatorText("General");
            float ui_scale_percent = client_state.map_editor_state.pending_ui_scale * 100.0F;
            if (ImGui::SliderFloat("UI scale", &ui_scale_percent, 50.0F, 200.0F, "%.0f%%")) {
                client_state.map_editor_state.pending_ui_scale = ui_scale_percent / 100.0F;
            }
            if (ImGui::IsItemDeactivatedAfterEdit() &&
                client_state.map_editor_state.ui_scale !=
                  client_state.map_editor_state.pending_ui_scale) {
                client_state.map_editor_state.ui_scale =
                  client_state.map_editor_state.pending_ui_scale;
                client_state.map_editor_state.event_ui_scale_changed.Notify();
            }

            ImGui::Separator();
            if (ImGui::Button("Reset default settings",
                              { ImGui::GetContentRegionAvail().x, 0.0F })) {
                client_state.map_editor_state.ui_scale = 1.0F;
                client_state.map_editor_state.pending_ui_scale = 1.0F;
                client_state.map_editor_state.shortcut_bindings = GetDefaultShortcutBindings();
                client_state.map_editor_state.is_play_mode_shortcut_capture_active = false;
                client_state.map_editor_state.tool_shortcut_capture_index = -1;
                client_state.map_editor_state.shortcut_capture_modifiers = 0;
                client_state.map_editor_state.event_ui_scale_changed.Notify();
            }
        } else {
            const auto& shortcut_definitions = GetShortcutDefinitions();
            ImGui::SeparatorText(shortcut_definitions.front().category.data());
            const std::string shortcut_name =
              client_state.map_editor_state.is_play_mode_shortcut_capture_active
                ? GetShortcutModifierPrefix(
                    client_state.map_editor_state.shortcut_capture_modifiers) +
                    "Press a key..."
                : GetShortcutName(client_state.map_editor_state.GetPlayModeShortcut());
            if (ImGui::BeginTable("PlayTestShortcuts", 2, ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch, 0.55F);
                ImGui::TableSetupColumn("Shortcut", ImGuiTableColumnFlags_WidthStretch, 0.45F);
                if (RenderShortcutItem(shortcut_definitions.front().name.data(),
                                       shortcut_name,
                                       client_state.map_editor_state.selected_shortcut ==
                                         ShortcutSelection::PlayMode)) {
                    client_state.map_editor_state.selected_shortcut = ShortcutSelection::PlayMode;
                    client_state.map_editor_state.selected_tool_shortcut_index = -1;
                    client_state.map_editor_state.selected_shortcut_binding_index = -1;
                    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                        client_state.map_editor_state.is_play_mode_shortcut_capture_active = true;
                        client_state.map_editor_state.tool_shortcut_capture_index = -1;
                        client_state.map_editor_state.shortcut_capture_modifiers = 0;
                    }
                }
                ImGui::EndTable();
            }

            ImGui::SeparatorText(shortcut_definitions.at(1).category.data());
            if (ImGui::BeginTable("ToolShortcuts", 2, ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch, 0.55F);
                ImGui::TableSetupColumn("Shortcut", ImGuiTableColumnFlags_WidthStretch, 0.45F);
                for (std::size_t tool_index = 0;
                     tool_index < client_state.map_editor_state.GetToolShortcuts().size();
                     ++tool_index) {
                    const bool is_capturing =
                      client_state.map_editor_state.tool_shortcut_capture_index ==
                      static_cast<int>(tool_index);
                    const std::string tool_shortcut_name =
                      is_capturing ? GetShortcutModifierPrefix(
                                       client_state.map_editor_state.shortcut_capture_modifiers) +
                                       "Press a key..."
                                   : GetShortcutName(
                                       client_state.map_editor_state.GetToolShortcut(tool_index));
                    if (RenderShortcutItem(
                          shortcut_definitions.at(tool_index + 1).name.data(),
                          tool_shortcut_name,
                          client_state.map_editor_state.selected_shortcut ==
                              ShortcutSelection::Tool &&
                            client_state.map_editor_state.selected_tool_shortcut_index ==
                              static_cast<int>(tool_index))) {
                        client_state.map_editor_state.selected_shortcut = ShortcutSelection::Tool;
                        client_state.map_editor_state.selected_tool_shortcut_index =
                          static_cast<int>(tool_index);
                        client_state.map_editor_state.selected_shortcut_binding_index = -1;
                        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                            client_state.map_editor_state.is_play_mode_shortcut_capture_active =
                              false;
                            client_state.map_editor_state.tool_shortcut_capture_index =
                              static_cast<int>(tool_index);
                            client_state.map_editor_state.shortcut_capture_modifiers = 0;
                        }
                    }
                }
                ImGui::EndTable();
            }

            std::string_view previous_category;
            for (std::size_t shortcut_index = 12; shortcut_index < shortcut_definitions.size();
                 ++shortcut_index) {
                const auto& definition = shortcut_definitions[shortcut_index];
                if (definition.category != previous_category) {
                    ImGui::SeparatorText(definition.category.data());
                    previous_category = definition.category;
                }
                const bool is_capturing =
                  client_state.map_editor_state.shortcut_capture_binding_index ==
                  static_cast<int>(shortcut_index);
                const std::string shortcut_name =
                  is_capturing ? GetShortcutModifierPrefix(
                                   client_state.map_editor_state.shortcut_capture_modifiers) +
                                   "Press a key..."
                               : GetShortcutName(
                                   client_state.map_editor_state.shortcut_bindings[shortcut_index]);
                if (ImGui::BeginTable(
                      definition.config_key.data(), 2, ImGuiTableFlags_SizingStretchProp)) {
                    ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch, 0.55F);
                    ImGui::TableSetupColumn("Shortcut", ImGuiTableColumnFlags_WidthStretch, 0.45F);
                    if (RenderShortcutItem(
                          definition.name.data(),
                          shortcut_name,
                          client_state.map_editor_state.selected_shortcut_binding_index ==
                            static_cast<int>(shortcut_index))) {
                        client_state.map_editor_state.selected_shortcut_binding_index =
                          static_cast<int>(shortcut_index);
                        client_state.map_editor_state.selected_shortcut = ShortcutSelection::None;
                        client_state.map_editor_state.selected_tool_shortcut_index = -1;
                        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                            client_state.map_editor_state.shortcut_capture_binding_index =
                              static_cast<int>(shortcut_index);
                            client_state.map_editor_state.shortcut_capture_modifiers = 0;
                        }
                    }
                    ImGui::EndTable();
                }
            }
        }
        ImGui::EndChild();

        if (is_shortcuts_section) {
            const bool has_shortcut_selection =
              client_state.map_editor_state.selected_shortcut != ShortcutSelection::None ||
              client_state.map_editor_state.selected_shortcut_binding_index >= 0;
            ImGui::BeginDisabled(!has_shortcut_selection);
            const float shortcuts_button_width =
              (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2.0F;
            if (ImGui::Button("Assign shortcut", { shortcuts_button_width, 0.0F })) {
                client_state.map_editor_state.shortcut_capture_binding_index =
                  client_state.map_editor_state.selected_shortcut_binding_index;
                client_state.map_editor_state.tool_shortcut_capture_index = -1;
                client_state.map_editor_state.is_play_mode_shortcut_capture_active = false;

                if (client_state.map_editor_state.selected_shortcut_binding_index < 0) {
                    if (client_state.map_editor_state.selected_shortcut ==
                        ShortcutSelection::PlayMode) {
                        client_state.map_editor_state.is_play_mode_shortcut_capture_active = true;
                    } else {
                        client_state.map_editor_state.tool_shortcut_capture_index =
                          client_state.map_editor_state.selected_tool_shortcut_index;
                    }
                }
                client_state.map_editor_state.shortcut_capture_modifiers = 0;
            }
            ImGui::SameLine();
            if (ImGui::Button("Remove shortcut", { shortcuts_button_width, 0.0F })) {
                if (client_state.map_editor_state.selected_shortcut_binding_index >= 0) {
                    client_state.map_editor_state.shortcut_bindings.at(static_cast<std::size_t>(
                      client_state.map_editor_state.selected_shortcut_binding_index)) =
                      GLFW_KEY_UNKNOWN;
                    client_state.map_editor_state.event_shortcuts_changed.Notify();
                } else if (client_state.map_editor_state.selected_shortcut ==
                           ShortcutSelection::PlayMode) {
                    client_state.map_editor_state.GetPlayModeShortcut() = GLFW_KEY_UNKNOWN;
                    client_state.map_editor_state.event_shortcuts_changed.Notify();
                } else {
                    client_state.map_editor_state.GetToolShortcut(static_cast<std::size_t>(
                      client_state.map_editor_state.selected_tool_shortcut_index)) =
                      GLFW_KEY_UNKNOWN;
                    client_state.map_editor_state.event_shortcuts_changed.Notify();
                }
                client_state.map_editor_state.is_play_mode_shortcut_capture_active = false;
                client_state.map_editor_state.tool_shortcut_capture_index = -1;
                client_state.map_editor_state.shortcut_capture_binding_index = -1;
                client_state.map_editor_state.shortcut_capture_modifiers = 0;
                client_state.map_editor_state.selected_shortcut = ShortcutSelection::None;
                client_state.map_editor_state.selected_tool_shortcut_index = -1;
                client_state.map_editor_state.selected_shortcut_binding_index = -1;
            }
            ImGui::EndDisabled();
        }
        ImGui::EndGroup();

        ImGui::Separator();
        float close_button_width =
          ImGui::CalcTextSize("CLOSE").x + ImGui::GetStyle().FramePadding.x * 2.F;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x -
                             close_button_width);
        if (ImGui::Button("CLOSE")) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void RenderFrameContents(const StateManager& game_state_manager, ClientState& client_state)
{
    const ImGuiWindowFlags default_window_flags = GetDefaultWindowFlags();
    {
        RenderMainMenuBar(game_state_manager, client_state);
        RenderOpenMapModal(client_state);
        RenderSaveAsModal(game_state_manager, client_state);
        RenderMapSettingsModal(game_state_manager, client_state);
        RenderSettingsModal(client_state);
    }

    RenderToolsWindow(client_state, default_window_flags);
    RenderPropertiesWindow(game_state_manager, client_state, default_window_flags);
    RenderDisplayWindow(client_state, default_window_flags);
    RenderPaletteWindow(client_state, default_window_flags);

    if (client_state.map_editor_state.is_tool_details_window_visible) {
        MapEditorToolDetailsWindow::Render(game_state_manager, client_state);
    }

    RenderMapTabBar(client_state);
    RenderStatusBar(game_state_manager, client_state);
    RenderSpawnPointPopup(client_state);
    RenderPolygonTypePopup(client_state);
    RenderSceneryPickerPopup(client_state);
    RenderSelectionContextMenu(client_state);
}

void Render(const StateManager& game_state_manager, ClientState& client_state)
{
    BeginFrame(client_state);
    RenderFrameContents(game_state_manager, client_state);
    EndFrame();
}

void RenderPlayTestEscapeMenu(ClientState& client_state)
{
    BeginFrame(client_state, true);
    if (client_state.map_editor_state.is_play_test_escape_menu_open) {
        ImGui::OpenPopup("Main menu");
    }

    ImGui::SetNextWindowSize({ 220.0F, 100.0F }, ImGuiCond_Always);
    ImGui::SetNextWindowPos(
      ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, { 0.5F, 0.5F });
    if (ImGui::BeginPopupModal("Main menu", nullptr, ImGuiWindowFlags_NoResize)) {
        if (client_state.map_editor_state.is_play_test_escape_menu_open) {
            if (ImGui::Button("Exit game", { ImGui::GetContentRegionAvail().x, 0.0F })) {
                client_state.map_editor_state.event_close_application_requested.Notify();
            }
        } else {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    EndFrame();
}
} // namespace Soldank::MapEditorUI
