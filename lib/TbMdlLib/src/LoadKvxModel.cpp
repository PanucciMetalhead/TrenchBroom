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

#include "mdl/LoadKvxModel.h"

#include "fs/ReaderException.h"
#include "gl/IndexRangeMap.h"
#include "gl/Texture.h"
#include "gl/TextureResource.h"

#include "kd/path_utils.h"
#include "kd/vector_utils.h"

#include <array>
#include <bit>
#include <cstdint>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

namespace tb::mdl
{
namespace
{

constexpr auto MipHeaderSize = size_t{24};
constexpr auto PaletteWidth = size_t{16};
constexpr auto PaletteSize = PaletteWidth * PaletteWidth * 3;
constexpr auto SideMask = uint8_t{0x0F};

template <typename T>
T readLittleEndian(fs::Reader& reader)
{
  auto bytes = std::array<unsigned char, sizeof(T)>{};
  reader.read(bytes.data(), bytes.size());

  auto value = uint32_t{0};
  for (size_t i = 0; i < bytes.size(); ++i)
  {
    value |= uint32_t{bytes[i]} << (8 * i);
  }
  return std::bit_cast<T>(static_cast<std::make_unsigned_t<T>>(value));
}

gl::Material readPalette(const std::string& name, fs::Reader reader)
{
  auto pixels = gl::TextureBuffer{PaletteWidth * PaletteWidth * 4};
  auto sum = vm::vec3f{};
  for (size_t i = 0; i < PaletteWidth * PaletteWidth; ++i)
  {
    for (size_t channel = 0; channel < 3; ++channel)
    {
      const auto value = reader.read<unsigned char, unsigned int>();
      if (value > 63)
      {
        throw fs::ReaderException{"Invalid KVX palette component"};
      }
      const auto expanded = (value << 2) | (value >> 4);
      pixels.data()[4 * i + channel] = static_cast<unsigned char>(expanded);
      sum[channel] += float(expanded);
    }
    pixels.data()[4 * i + 3] = 255;
  }

  const auto average = sum / float(255 * PaletteWidth * PaletteWidth);
  auto texture = gl::Texture{
    PaletteWidth,
    PaletteWidth,
    Color{RgbaF{average.x(), average.y(), average.z(), 1.0f}},
    GL_RGBA,
    gl::NoEmbeddedDefaults{},
    std::move(pixels)};
  return gl::Material{name, gl::createTextureResource(std::move(texture))};
}

struct KvxMesh
{
  vm::vec3f pivot;
  std::vector<EntityModelVertex> vertices;

  void addFace(
    vm::vec3f min,
    vm::vec3f max,
    const size_t axis,
    const bool positive,
    const uint8_t color)
  {
    const auto u = (axis + 1) % 3;
    const auto v = (axis + 2) % 3;
    min[axis] = max[axis] = positive ? max[axis] : min[axis];

    auto alongU = min;
    auto alongV = min;
    alongU[u] = max[u];
    alongV[v] = max[v];

    // Sample the center of a palette texel for the entire face.
    const auto uv = vm::vec2f{
      (float(color % PaletteWidth) + 0.5f) / float(PaletteWidth),
      (float(color / PaletteWidth) + 0.5f) / float(PaletteWidth)};

    // TrenchBroom uses clockwise winding. Flipping Y and Z preserves it.
    for (const auto& corner :
         std::array{min, positive ? alongV : alongU, max, positive ? alongU : alongV})
    {
      const auto pos = corner - pivot;
      vertices.emplace_back(vm::vec3f{pos.x(), -pos.y(), -pos.z()}, uv);
    }
  }

  void addSlab(
    const size_t x,
    const size_t y,
    const size_t z,
    const uint8_t faces,
    const std::span<const uint8_t> colors)
  {
    const auto min = vm::vec3f{float(x), float(y), float(z)};
    const auto max = vm::vec3f{float(x + 1), float(y + 1), float(z + colors.size())};
    if (faces & 0x10)
    {
      addFace(min, max, 2, false, colors.front());
    }
    if (faces & 0x20)
    {
      addFace(min, max, 2, true, colors.back());
    }
    if (!(faces & SideMask))
    {
      return;
    }

    // A vertical run of the same color can share one quad on each exposed side.
    auto start = size_t{0};
    while (start < colors.size())
    {
      const auto color = colors[start];
      auto end = start + 1;
      while (end < colors.size() && colors[end] == color)
      {
        ++end;
      }
      const auto runMin = vm::vec3f{min.x(), min.y(), float(z + start)};
      const auto runMax = vm::vec3f{max.x(), max.y(), float(z + end)};
      for (size_t side = 0; side < 4; ++side)
      {
        if (faces & (1u << side))
        {
          addFace(runMin, runMax, side / 2, side % 2 != 0, color);
        }
      }
      start = end;
    }
  }
};

void readColumn(
  fs::Reader column, const size_t x, const size_t y, const size_t height, KvxMesh* mesh)
{
  auto colors = std::array<uint8_t, 255>{};
  auto previousEnd = size_t{0};
  while (!column.eof())
  {
    const auto z = column.readSize<uint8_t>();
    const auto length = column.readSize<uint8_t>();
    const auto faces = column.read<uint8_t, uint8_t>();
    if (!length || z < previousEnd || z + length > height || (faces & 0xC0))
    {
      throw fs::ReaderException{"Invalid KVX slab"};
    }

    if (mesh)
    {
      column.read(colors.data(), length);
      mesh->addSlab(x, y, z, faces, std::span{colors}.first(length));
    }
    else
    {
      column.seekForward(length);
    }
    previousEnd = z + length;
  }
}

void readMip(fs::Reader mip, KvxMesh* mesh)
{
  const auto width = readLittleEndian<uint32_t>(mip);
  const auto depth = readLittleEndian<uint32_t>(mip);
  const auto height = readLittleEndian<uint32_t>(mip);
  if (!width || !depth || !height || height > 256)
  {
    throw fs::ReaderException{"Invalid KVX dimensions"};
  }

  auto pivot = vm::vec3f{};
  for (size_t axis = 0; axis < 3; ++axis)
  {
    pivot[axis] = float(readLittleEndian<int32_t>(mip)) / 256.0f;
  }
  if (mesh)
  {
    mesh->pivot = pivot;
  }

  // X offsets are relative to the start of the offset tables. Y offsets are
  // relative to the first slab byte for their X slice.
  const auto dataSize = mip.size() - MipHeaderSize;
  const auto xTableSize = (uint64_t{width} + 1) * 4;
  const auto yRowSize = (uint64_t{depth} + 1) * 2;
  if (xTableSize > dataSize || width > (dataSize - xTableSize) / yRowSize)
  {
    throw fs::ReaderException{"Truncated KVX offset tables"};
  }

  auto data = mip.subReaderFromCurrent(dataSize);
  auto xOffsets = data.subReaderFromBegin(0, size_t(xTableSize));
  auto yOffsets = data.subReaderFromBegin(size_t(xTableSize), size_t(width * yRowSize));
  auto xStart = size_t(readLittleEndian<uint32_t>(xOffsets));
  if (xStart != xTableSize + width * yRowSize)
  {
    throw fs::ReaderException{"Invalid KVX slab data offset"};
  }

  for (size_t x = 0; x < width; ++x)
  {
    const auto xEnd = size_t(readLittleEndian<uint32_t>(xOffsets));
    auto yStart = size_t(readLittleEndian<uint16_t>(yOffsets));
    if (xEnd < xStart || xEnd > dataSize || yStart != 0)
    {
      throw fs::ReaderException{"Invalid KVX slice offset"};
    }

    for (size_t y = 0; y < depth; ++y)
    {
      const auto yEnd = size_t(readLittleEndian<uint16_t>(yOffsets));
      if (yEnd < yStart || yEnd > xEnd - xStart)
      {
        throw fs::ReaderException{"Invalid KVX column offset"};
      }
      if (yEnd != yStart)
      {
        readColumn(
          data.subReaderFromBegin(xStart + yStart, yEnd - yStart), x, y, height, mesh);
      }
      yStart = yEnd;
    }
    if (yStart != xEnd - xStart)
    {
      throw fs::ReaderException{"Invalid KVX slice size"};
    }
    xStart = xEnd;
  }
  if (xStart != dataSize)
  {
    throw fs::ReaderException{"Invalid KVX mip size"};
  }
}

} // namespace

bool canLoadKvxModel(const std::filesystem::path& path)
{
  return kdl::path_has_extension(kdl::path_to_lower(path), ".kvx");
}

Result<EntityModelData> loadKvxModel(const std::string& name, fs::Reader reader)
{
  try
  {
    if (reader.size() < sizeof(uint32_t) + MipHeaderSize + PaletteSize)
    {
      return Error{"Truncated KVX file"};
    }
    const auto mipDataSize = reader.size() - PaletteSize;
    auto mipData = reader.subReaderFromBegin(0, mipDataSize);
    auto material =
      readPalette(name, reader.subReaderFromBegin(mipDataSize, PaletteSize));

    auto mesh = KvxMesh{};
    auto mip = size_t{0};
    while (!mipData.eof())
    {
      const auto size = readLittleEndian<uint32_t>(mipData);
      if (size < MipHeaderSize || size > mipData.size() - mipData.position())
      {
        return Error{"Invalid KVX mip size"};
      }
      readMip(mipData.subReaderFromCurrent(size), mip == 0 ? &mesh : nullptr);
      mipData.seekForward(size);
      ++mip;
    }

    const auto bounds =
      vm::bbox3f::build(mesh.vertices | std::views::transform([](const auto& vertex) {
                          return gl::getVertexComponent<0>(vertex);
                        }));
    if (!bounds)
    {
      return Error{"KVX model has no visible faces"};
    }

    auto model = EntityModelData{PitchType::Normal, Orientation::Oriented};
    auto& frame = model.addFrame(name, *bounds);
    auto& surface = model.addSurface(name, 1);
    surface.setSkins(kdl::vec_from(std::move(material)));
    auto indices = gl::IndexRangeMap{gl::PrimType::Quads, 0, mesh.vertices.size()};
    surface.addMesh(frame, std::move(mesh.vertices), std::move(indices));
    return model;
  }
  catch (const fs::ReaderException& e)
  {
    return Error{e.what()};
  }
}

} // namespace tb::mdl
