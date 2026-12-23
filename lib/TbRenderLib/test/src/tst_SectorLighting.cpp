/*
 Copyright (C) 2010 Kristian Duske

 This file is part of TrenchBroom.

 TrenchBroom is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 TrenchBroom is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with TrenchBroom. If not, see <http://www.gnu.org/licenses/>.
 */

#include "mdl/Brush.h"
#include "mdl/BrushBuilder.h"
#include "mdl/BrushNode.h"
#include "mdl/EntityNode.h"
#include "mdl/Layer.h"
#include "mdl/LayerNode.h"
#include "mdl/MapFormat.h"
#include "mdl/WorldNode.h"
#include "render/SectorLighting.h"

#include "kd/result.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::render
{
TEST_CASE("SectorLighting")
{
  auto world = mdl::WorldNode{{}, {}, mdl::MapFormat::Standard};
  auto builder = mdl::BrushBuilder{mdl::MapFormat::Standard, vm::bbox3d{4096}};
  const auto addBrush = [&](mdl::EntityNode& node) {
    auto brush = builder.createCuboid(vm::bbox3d{32.0}, "stone") | kdl::value();
    node.addChild(std::make_unique<mdl::BrushNode>(std::move(brush)));
  };
  const auto addSector = [&](
                           const std::string& light,
                           const std::string& priority,
                           const std::string& style,
                           const std::string& tint = "255 255 255") -> mdl::EntityNode& {
    auto& node = world.defaultLayer()->addChild(
      std::make_unique<mdl::EntityNode>(mdl::Entity{
        {{"classname", "light_sector"},
         {"light", light},
         {"priority", priority},
         {"style", style},
         {"_color", tint}}}));
    addBrush(node);
    return node;
  };

  SECTION("Empty map")
  {
    CHECK(SectorLighting{world}.size() == 0);
  }

  SECTION("Priority, file order, multiple brushes and clamping")
  {
    addSector("80", "0", "0");
    addSector("240", "0", "0");
    addBrush(addSector("300", "1", "0", "255 45 -3"));
    const auto lighting = SectorLighting{world};
    CHECK_FALSE(lighting.animated());
    REQUIRE(lighting.size() == 36);
    const auto& words = lighting.words();
    CHECK(words.size() == SectorLighting::Width);
    CHECK(words[0] == vm::vec4f{-32, -32, -32, 9});
    CHECK(words[1] == vm::vec4f{32, 32, 32, 0});
    CHECK(words[2] == vm::vec4f{1, 45.f / 255.f, 0, 0});
    CHECK(words[11] == words[2]);
    CHECK(words[20].x() == 80.f / 255.f);
    CHECK(words[29].x() == 240.f / 255.f);
    for (size_t i = 3; i < 9; ++i)
    {
      CHECK(words[i].w() == 32.f);
    }
  }

  SECTION("Sloped faces and omitted layers")
  {
    auto layer = mdl::Layer{"Helpers"};
    layer.setOmitFromExport(true);
    auto& helpers = world.addChild(std::make_unique<mdl::LayerNode>(layer));
    auto& omitted = helpers.addChild(
      std::make_unique<mdl::EntityNode>(mdl::Entity{{{"classname", "light_sector"}}}));
    addBrush(omitted);
    auto& sector = world.defaultLayer()->addChild(
      std::make_unique<mdl::EntityNode>(mdl::Entity{{{"classname", "light_sector"}}}));
    auto tetrahedron =
      builder.createBrush(
        std::vector<vm::vec3d>{{0, 0, 0}, {64, 0, 0}, {0, 64, 0}, {0, 0, 64}}, "stone")
      | kdl::value();
    sector.addChild(std::make_unique<mdl::BrushNode>(std::move(tetrahedron)));
    const auto lighting = SectorLighting{world};
    REQUIRE(lighting.size() == 7);
    CHECK(lighting.words()[2] == vm::vec4f{1, 1, 1, 0});
    const auto inside = [&](const vm::vec3f& p) {
      for (size_t i = 3; i < lighting.size(); ++i)
      {
        const auto& plane = lighting.words()[i];
        if (vm::dot(plane.xyz(), p) > plane.w() + 0.03125f)
        {
          return false;
        }
      }
      return true;
    };
    CHECK(inside({16, 16, 32}));
    CHECK_FALSE(inside({16, 16, 33}));
  }

  SECTION("Animated aliases and synchronized ticks")
  {
    const auto style = GENERATE("strobe", "9");
    addSector("255", "0", style);
    addSector("255", "0", "9");
    addSector("255", "0", "40");
    auto lighting = SectorLighting{world};
    REQUIRE(lighting.animated());
    lighting.update(0, true);
    CHECK(lighting.words()[2].x() == 0.f);
    lighting.update(8, true);
    CHECK(lighting.words()[2].x() == 25.f * 22.f / 256.f);
    CHECK(lighting.words()[11] == lighting.words()[2]);
    CHECK(lighting.words()[20].x() == 1.f);
    lighting.update(16, true);
    CHECK(lighting.words()[2].x() == 0.f);
    lighting.update(16, false);
    CHECK(lighting.words()[2].x() == 1.f);
  }

  SECTION("Flicker and pulse")
  {
    addSector("255", "0", "flicker");
    addSector("255", "0", "pulse");
    auto lighting = SectorLighting{world};
    lighting.update(2, true);
    CHECK(lighting.words()[2].x() == 13.f * 22.f / 256.f);
    CHECK(lighting.words()[11].x() == 2.f * 22.f / 256.f);
  }
}
} // namespace tb::render
