add_library(movement_scenarios_lib)
target_sources(movement_scenarios_lib PUBLIC
    FILE_SET movement_scenario_modules TYPE CXX_MODULES FILES
    ScenarioId.cpp ScenarioDefinition.cpp ScenarioRunner.cpp ScenarioExport.cpp ScenarioCatalog.cpp)
target_link_libraries(movement_scenarios_lib PUBLIC shared_lib)
# Reuse the JSON implementation shipped with the pinned toml++ dependency.
target_include_directories(movement_scenarios_lib PRIVATE "${tomlplusplus_SOURCE_DIR}/vendor")
target_compile_definitions(movement_scenarios_lib PRIVATE
    MOVEMENT_SCENARIO_BUILD_ID="${CMAKE_CXX_COMPILER_ID}-${CMAKE_CXX_COMPILER_VERSION}-${CMAKE_BUILD_TYPE}")

function(stage_movement_assets target_name)
    foreach(asset_directory IN ITEMS
            anims custom-interfaces gostek-gfx interface-gfx maps objects objects-gfx
            scenery-gfx sfx sparks-gfx textures txt weapons-gfx)
        add_custom_command(TARGET ${target_name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${spp_assets_SOURCE_DIR}/${asset_directory}"
                "$<TARGET_FILE_DIR:${target_name}>/${asset_directory}"
            VERBATIM)
    endforeach()
    add_custom_command(TARGET ${target_name} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${spp_assets_SOURCE_DIR}/gostek.po"
            "${spp_assets_SOURCE_DIR}/icon.bmp"
            "${spp_assets_SOURCE_DIR}/mod.ini"
            "${spp_assets_SOURCE_DIR}/play-regular.ttf"
            "${spp_assets_SOURCE_DIR}/weapons.ini"
            "${spp_assets_SOURCE_DIR}/weapons_realistic.ini"
            "$<TARGET_FILE_DIR:${target_name}>"
        VERBATIM)
endfunction()
