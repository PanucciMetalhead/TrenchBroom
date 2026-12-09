/*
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

#include "base/Logger.h"
#include "fs/TestFileSystem.h"
#include "gl/Material.h"
#include "gl/Texture.h"
#include "mdl/CatchConfig.h"
#include "mdl/EntityModel.h"
#include "mdl/LoadEntityModel.h"

#include "vm/approx.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include <catch2/catch_test_macros.hpp>

namespace tb::mdl
{
namespace
{

constexpr auto PaletteSize = size_t{768};

void appendLittleEndian(std::vector<char>& bytes, const uint32_t value, const size_t size)
{
  for (size_t i = 0; i < size; ++i)
  {
    bytes.push_back(char((value >> (8 * i)) & 0xFF));
  }
}

std::vector<char> makeKvx(const bool includeLowerMip)
{
  auto bytes = std::vector<char>{};

  // Two occupied columns separated by a gap along X. Both start at Y = 1.
  // The first has two different colors stacked vertically.
  for (const auto value :
       std::array<uint32_t, 11>{67, 3, 2, 2, uint32_t(-128), 64, 384, 34, 39, 39, 43})
  {
    appendLittleEndian(bytes, value, 4);
  }
  for (const auto value : std::array{0, 0, 5, 0, 0, 0, 0, 0, 4})
  {
    appendLittleEndian(bytes, uint32_t(value), 2);
  }
  bytes.insert(bytes.end(), {0, 2, 63, 1, char(255), 0, 1, 63, 1});

  if (includeLowerMip)
  {
    for (const auto value : std::array{40, 1, 1, 1, 0, 0, 0, 12, 16})
    {
      appendLittleEndian(bytes, uint32_t(value), 4);
    }
    bytes.insert(bytes.end(), {0, 0, 4, 0, 0, 1, 63, 1});
  }

  const auto paletteOffset = bytes.size();
  bytes.resize(paletteOffset + PaletteSize);
  bytes[paletteOffset + 3] = 63;
  bytes[paletteOffset + 4] = 16;
  bytes[paletteOffset + 255 * 3 + 2] = 63;
  return bytes;
}

auto loadKvx(const std::vector<char>& bytes)
{
  auto buffer = std::make_unique<char[]>(bytes.size());
  std::ranges::copy(bytes, buffer.get());

  const auto path = std::string{"model.KVX"};
  auto fs = fs::TestFileSystem{
    fs::DirectoryEntry{
      "",
      {fs::FileEntry{
        path, std::make_shared<fs::OwningBufferFile>(std::move(buffer), bytes.size())}}},
    {}};
  auto logger = NullLogger{};
  const auto loadMaterial = [](const auto&) -> gl::Material {
    FAIL("KVX should use the embedded palette");
  };
  return loadEntityModelSync(fs, std::nullopt, path, loadMaterial, logger);
}

} // namespace

TEST_CASE("loadKvxModel")
{
  SECTION("Loads the full-resolution mip and its palette through the entity model loader")
  {
    const auto result = loadKvx(makeKvx(true));
    REQUIRE(result.is_success());
    const auto* model = result.value().data();
    REQUIRE(model != nullptr);
    CHECK(model->orientation() == Orientation::Oriented);
    REQUIRE(model->frameCount() == 1u);
    REQUIRE(model->surfaceCount() == 1u);

    const auto* frame = model->frame(0);
    REQUIRE(frame != nullptr);
    CHECK(frame->bounds() == vm::bbox3f{{0.5f, -1.75f, -0.5f}, {3.5f, -0.75f, 1.5f}});
    const auto down = vm::vec3f{0, 0, -1};
    CHECK(
      frame->intersect({{0.6f, -1.1f, 4}, down})
      == vm::optional_approx{std::optional{2.5f}});
    CHECK(
      frame->intersect({{1.4f, -1.6f, 4}, down})
      == vm::optional_approx{std::optional{2.5f}});
    CHECK(
      frame->intersect({{3.2f, -1.25f, 4}, down})
      == vm::optional_approx{std::optional{2.5f}});
    CHECK_FALSE(frame->intersect({{2.0f, -1.25f, 4}, down}));

    const auto& surface = model->surface(0);
    REQUIRE(surface.skinCount() == 1u);
    const auto* texture = getTexture(surface.skin(0));
    REQUIRE(texture != nullptr);
    REQUIRE(texture->width() == 16u);
    REQUIRE(texture->height() == 16u);
    const auto* pixels = texture->buffersIfLoaded().at(0).data();
    CHECK(std::equal(pixels + 4, pixels + 8, std::array{255, 65, 0, 255}.begin()));
    CHECK(
      std::equal(pixels + 255 * 4, pixels + 256 * 4, std::array{0, 0, 255, 255}.begin()));
  }

  SECTION("Uses slab face flags")
  {
    auto bytes = makeKvx(false);
    bytes[64] = 0x30; // Both caps, no sides, on the taller column.
    const auto result = loadKvx(bytes);
    REQUIRE(result.is_success());
    const auto* frame = result.value().data()->frame(0);
    REQUIRE(frame != nullptr);
    CHECK_FALSE(frame->intersect({{-1, -1.25f, 0}, {1, 0, 0}}));
    CHECK(
      frame->intersect({{1.0f, -1.25f, -2}, {0, 0, 1}})
      == vm::optional_approx{std::optional{1.5f}});
  }

  SECTION("Rejects a mip that extends into the palette")
  {
    auto bytes = makeKvx(false);
    bytes[0] = 68;
    CHECK(loadKvx(bytes).is_error());
  }

  SECTION("Rejects a column that crosses a slice boundary")
  {
    auto bytes = makeKvx(false);
    bytes[48] = 6;
    CHECK(loadKvx(bytes).is_error());
  }

  SECTION("Rejects a slab that extends beyond its column")
  {
    auto bytes = makeKvx(false);
    bytes[12] = 3; // Keep the slab inside the model height.
    bytes[63] = 3;
    CHECK(loadKvx(bytes).is_error());
  }

  SECTION("Rejects a truncated lower mip")
  {
    auto bytes = makeKvx(true);
    bytes.erase(bytes.end() - PaletteSize - 1);
    CHECK(loadKvx(bytes).is_error());
  }
}

} // namespace tb::mdl
