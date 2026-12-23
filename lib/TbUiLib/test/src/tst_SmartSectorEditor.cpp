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

#include <QComboBox>
#include <QSlider>
#include <QSpinBox>

#include "TestEnvironment.h"
#include "TestParserStatus.h"
#include "fs/DiskIO.h"
#include "fs/Reader.h"
#include "fs/TestEnvironment.h"
#include "mdl/AssetManager.h"
#include "mdl/BrushNode.h"
#include "mdl/EntityDefinitionManager.h"
#include "mdl/EntityNode.h"
#include "mdl/FgdParser.h"
#include "mdl/Map.h"
#include "mdl/Map_Entities.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Selection.h"
#include "mdl/ParseGameConfig.h"
#include "mdl/TestFactory.h"
#include "ui/AppControllerFixture.h"
#include "ui/CatchConfig.h"
#include "ui/ColorButton.h"
#include "ui/MapDocument.h"
#include "ui/MapDocumentFixture.h"
#include "ui/SmartChoiceEditor.h"
#include "ui/SmartColorEditor.h"
#include "ui/SmartPropertyEditorManager.h"

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
TEST_CASE("SmartSectorEditor")
{
  auto app = AppControllerFixture{};
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.create();
  auto& map = document.map();
  auto& definitions = map.assetManager().entityDefinitionManager();
  const auto path = getFixtureRoot() / "games/Quake/Quake.fgd";
  auto file = fs::Disk::openFile(path) | kdl::value();
  auto reader = file->reader().buffer();
  auto parser = mdl::FgdParser{reader.stringView(), RgbaF{1, 1, 1, 1}, path};
  auto status = TestParserStatus{};
  definitions.setDefinitions(parser.parseDefinitions(status) | kdl::value());
  const auto* definition = definitions.definition("light_sector");
  REQUIRE(definition);
  REQUIRE(mdl::getType(*definition) == mdl::EntityDefinitionType::Brush);

  auto* brush = mdl::addNode(map, mdl::parentForNodes(map), mdl::createBrushNode(map));
  mdl::selectNodes(map, {brush});
  auto* sector = mdl::createBrushEntity(map, *definition);
  REQUIRE(sector);
  auto manager = SmartPropertyEditorManager{document};
  const auto select = [&](const std::string& key) {
    manager.switchEditor(key, map.selection().allEntities());
    CHECK_FALSE(manager.isDefaultEditorActive());
  };

  SECTION("The Quake smart tag matches the sector brush")
  {
    const auto configPath = path.parent_path() / "GameConfig.cfg";
    auto configFile = fs::Disk::openFile(configPath) | kdl::value();
    auto configReader = configFile->reader().buffer();
    const auto config =
      mdl::parseGameConfig(configReader.stringView(), configPath) | kdl::value();
    CHECK(std::ranges::any_of(config.smartTags, [&](const auto& tag) {
      return tag.name() == "Light Sector" && tag.matches(*brush);
    }));
  }

  SECTION("Brightness and priority")
  {
    select("classname");
    auto* slider = manager.findChild<QSlider*>();
    REQUIRE(slider);
    CHECK(slider->value() == 255);
    slider->setValue(80);
    CHECK(sector->entity().hasProperty("light", "80"));
    map.undoCommand();
    CHECK(slider->value() == 255);
    select("priority");
    auto* priority = manager.findChild<QSpinBox*>("sectorPriority");
    REQUIRE(priority);
    CHECK(priority->value() == 0);
    priority->setValue(-2);
    CHECK(sector->entity().hasProperty("priority", "-2"));
    CHECK(slider->value() == 255);
    mdl::deselectAll(map);
    CHECK(manager.isDefaultEditorActive());
  }

  SECTION("Color and style")
  {
    select("_color");
    auto* colors = manager.findChild<SmartColorEditor*>();
    REQUIRE(colors);
    CHECK_FALSE(colors->isHidden());
    auto* picker = colors->findChild<ColorButton*>();
    REQUIRE(picker);
    picker->colorChangedByUser(QColor{255, 45, 20});
    CHECK(sector->entity().hasProperty("_color", "255 45 20"));
    select("style");
    auto* choices = manager.findChild<SmartChoiceEditor*>();
    REQUIRE(choices);
    CHECK_FALSE(choices->isHidden());
    auto* styles = choices->findChild<QComboBox*>();
    REQUIRE(styles);
    CHECK(styles->count() == 12);
    styles->setEditText("40");
    CHECK(sector->entity().hasProperty("style", "40"));

    auto env = fs::TestEnvironment{};
    REQUIRE(map.exportAs(
      mdl::MapExportOptions{env.dir() / "sector.map", true, std::nullopt, std::nullopt}));
    const auto exported = env.loadFile("sector.map");
    CHECK(exported.find(R"("classname" "light_sector")") != std::string::npos);
    CHECK(exported.find(R"("_color" "255 45 20")") != std::string::npos);
    CHECK(exported.find(R"("style" "40")") != std::string::npos);
    CHECK(exported.find("material") != std::string::npos);
  }
}
} // namespace tb::ui
