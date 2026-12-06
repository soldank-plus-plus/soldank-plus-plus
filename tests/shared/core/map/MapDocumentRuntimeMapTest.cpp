#include "gtest/gtest.h"

#include "core/math/Glm.hpp"

import std;
import Shared.Core.Map.MapDocument;
import Shared.Core.Map.Map;
import Shared.Core.Map.PMSEnums;
import Shared.Core.Map.PMSStructs;
import Shared.Core.Map.RuntimeMap;

namespace
{
Soldank::PMSPolygon CreateTestPolygon()
{
    Soldank::PMSPolygon polygon{};
    polygon.vertices.at(0).x = 100.0F;
    polygon.vertices.at(0).y = 100.0F;
    polygon.vertices.at(1).x = 200.0F;
    polygon.vertices.at(1).y = 100.0F;
    polygon.vertices.at(2).x = 100.0F;
    polygon.vertices.at(2).y = 200.0F;
    polygon.polygon_type = Soldank::PMSPolygonType::Normal;
    return polygon;
}
} // namespace

TEST(MapDocumentRuntimeMapTest, BuildRuntimeMapDoesNotMutateDocument)
{
    Soldank::MapDocument document;
    document.CreateEmptyMap();
    document.GetMutableMap().AddNewPolygon(CreateTestPolygon());

    const auto document_vertex_before = document.GetMap().GetPolygons().at(0).vertices.at(0);

    Soldank::RuntimeMap runtime_map = Soldank::RuntimeMap::BuildFromDocument(document);

    const auto document_vertex_after = document.GetMap().GetPolygons().at(0).vertices.at(0);
    EXPECT_FLOAT_EQ(document_vertex_after.x, document_vertex_before.x);
    EXPECT_FLOAT_EQ(document_vertex_after.y, document_vertex_before.y);

    const auto runtime_vertex = runtime_map.GetMap().GetPolygons().at(0).vertices.at(0);
    EXPECT_NE(runtime_vertex.x, document_vertex_before.x);
    EXPECT_NE(runtime_vertex.y, document_vertex_before.y);
    EXPECT_EQ(runtime_map.GetMap().GetSectorsCount(), 25);
    EXPECT_NE(runtime_map.GetDocumentToRuntimeOffset(), glm::vec2(0.0F, 0.0F));
}

TEST(MapDocumentRuntimeMapTest, ReplacingMapContentsNotifiesPolygonObservers)
{
    Soldank::Map source_map;
    source_map.CreateEmptyMap();
    source_map.AddNewPolygon(CreateTestPolygon());

    Soldank::Map destination_map;
    destination_map.CreateEmptyMap();

    int notifications = 0;
    destination_map.GetMapChangeEvents().modified_polygons.AddObserver(
      [&notifications](const std::vector<Soldank::PMSPolygon>& polygons) {
          ++notifications;
          ASSERT_EQ(polygons.size(), 1U);
          EXPECT_FLOAT_EQ(polygons.at(0).vertices.at(0).x, 100.0F);
          EXPECT_FLOAT_EQ(polygons.at(0).vertices.at(0).y, 100.0F);
      });

    destination_map.ReplaceContents(source_map);

    EXPECT_EQ(notifications, 1);
}

TEST(MapDocumentRuntimeMapTest, ReplacingMapContentsNotifiesSceneryTypeObservers)
{
    Soldank::Map source_map;
    source_map.CreateEmptyMap();
    source_map.AddNewScenery({}, "new.png");

    Soldank::Map destination_map;
    destination_map.CreateEmptyMap();
    destination_map.AddNewScenery({}, "old.png");

    std::vector<std::string> removed_scenery_type_names;
    std::vector<std::string> added_scenery_type_names;
    destination_map.GetMapChangeEvents().removed_scenery_types.AddObserver(
      [&removed_scenery_type_names](
        const std::vector<std::pair<unsigned short, Soldank::PMSSceneryType>>& scenery_types) {
          for (const auto& scenery_type : scenery_types) {
              removed_scenery_type_names.push_back(scenery_type.second.name);
          }
      });
    destination_map.GetMapChangeEvents().added_new_scenery_type.AddObserver(
      [&added_scenery_type_names](const Soldank::PMSSceneryType& scenery_type) {
          added_scenery_type_names.push_back(scenery_type.name);
      });

    destination_map.ReplaceContents(source_map);

    EXPECT_EQ(removed_scenery_type_names, (std::vector<std::string>{ "old.png" }));
    EXPECT_EQ(added_scenery_type_names, (std::vector<std::string>{ "new.png" }));
}

TEST(MapDocumentRuntimeMapTest, CollisionTestUsesTheCurrentMapCenterForSectorLookup)
{
    Soldank::Map map;
    map.CreateEmptyMap();
    map.AddNewPolygon(CreateTestPolygon());
    map.GenerateSectors();

    glm::vec2 perpendicular;

    EXPECT_TRUE(map.CollisionTest({ 125.0F, 125.0F }, perpendicular));
}
