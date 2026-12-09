/*
 Copyright (C) 2026 Jackson Palmer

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

#include "mdl/Terrain.h"

#include "mdl/Brush.h"
#include "mdl/BrushBuilder.h"
#include "mdl/BrushFace.h"

#include "vm/bbox.h"
#include "vm/vec.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <numbers>
#include <random>
#include <utility>
#include <variant>
#include <vector>

namespace tb::mdl
{
namespace
{

constexpr auto MaxCellsPerAxis = 64;
constexpr auto MaxCells = 1024;

class HeightField
{
public:
  const int width;
  const int depth;
  std::vector<double> samples;

  HeightField(const int width_, const int depth_)
    : width{width_}
    , depth{depth_}
    , samples(size_t(width * depth), 0.0)
  {
  }

  bool contains(const int x, const int y) const
  {
    return x >= 0 && x < width && y >= 0 && y < depth;
  }

  double& at(const int x, const int y) { return samples[size_t(y * width + x)]; }
  double at(const int x, const int y) const { return samples[size_t(y * width + x)]; }
};

double randomUnit(std::mt19937& random)
{
  return double(random()) / (double(std::mt19937::max()) + 1.0);
}

void diamondSquare(HeightField& field, const int detail, std::mt19937& random)
{
  const auto side = int(std::bit_ceil(unsigned(std::max(field.width, field.depth) - 1)));
  auto square = HeightField{side + 1, side + 1};
  const auto displacement = [&](const double amplitude) {
    return (2.0 * randomUnit(random) - 1.0) * amplitude;
  };

  for (const auto y : {0, side})
  {
    for (const auto x : {0, side})
    {
      square.at(x, y) = displacement(1.0);
    }
  }

  auto amplitude = 1.0;
  const auto persistence = 0.35 + 0.5 * double(detail) / 100.0;
  for (auto step = side; step > 1; step /= 2)
  {
    const auto half = step / 2;
    for (auto y = half; y < side; y += step)
    {
      for (auto x = half; x < side; x += step)
      {
        square.at(x, y) =
          (square.at(x - half, y - half) + square.at(x + half, y - half)
           + square.at(x - half, y + half) + square.at(x + half, y + half))
            / 4.0
          + displacement(amplitude);
      }
    }

    for (auto y = 0; y <= side; y += half)
    {
      for (auto x = (y + half) % step; x <= side; x += step)
      {
        auto sum = 0.0;
        auto count = 0;
        for (const auto& [dx, dy] :
             {std::pair{-half, 0},
              std::pair{half, 0},
              std::pair{0, -half},
              std::pair{0, half}})
        {
          if (square.contains(x + dx, y + dy))
          {
            sum += square.at(x + dx, y + dy);
            ++count;
          }
        }
        square.at(x, y) = sum / double(count) + displacement(amplitude);
      }
    }
    amplitude *= persistence;
  }

  // Take a rectangular window of the square without stretching the samples.
  for (auto y = 0; y < field.depth; ++y)
  {
    for (auto x = 0; x < field.width; ++x)
    {
      field.at(x, y) = square.at(x, y);
    }
  }
}

void faultFormation(HeightField& field, const int detail, std::mt19937& random)
{
  const auto iterations = 4 + detail;
  for (auto i = 0; i < iterations; ++i)
  {
    const auto angle = randomUnit(random) * 2.0 * std::numbers::pi;
    const auto nx = std::cos(angle);
    const auto ny = std::sin(angle);
    const auto x0 = randomUnit(random) * double(field.width - 1);
    const auto y0 = randomUnit(random) * double(field.depth - 1);
    const auto amount = 1.0 - 0.85 * double(i) / double(iterations);

    for (auto y = 0; y < field.depth; ++y)
    {
      for (auto x = 0; x < field.width; ++x)
      {
        const auto side = (double(x) - x0) * nx + (double(y) - y0) * ny;
        field.at(x, y) += side >= 0.0 ? amount : -amount;
      }
    }
  }
}

void addHills(HeightField& field, const int detail, std::mt19937& random)
{
  const auto hills = 2 + detail / 2;
  const auto scale = double(std::min(field.width, field.depth));
  for (auto i = 0; i < hills; ++i)
  {
    const auto x0 = randomUnit(random) * double(field.width - 1);
    const auto y0 = randomUnit(random) * double(field.depth - 1);
    const auto radius = std::max(1.0, scale * (0.12 + 0.33 * randomUnit(random)));
    const auto height = 0.25 + 0.75 * randomUnit(random);

    for (auto y = 0; y < field.depth; ++y)
    {
      for (auto x = 0; x < field.width; ++x)
      {
        const auto dx = double(x) - x0;
        const auto dy = double(y) - y0;
        const auto distanceSquared = dx * dx + dy * dy;
        if (distanceSquared < radius * radius)
        {
          const auto falloff = 1.0 - distanceSquared / (radius * radius);
          field.at(x, y) += height * falloff * falloff;
        }
      }
    }
  }
}

void depositParticles(HeightField& field, const int detail, std::mt19937& random)
{
  constexpr auto offsets =
    std::array{std::pair{1, 0}, std::pair{0, 1}, std::pair{-1, 0}, std::pair{0, -1}};
  const auto sources = 2 + std::max(field.width, field.depth) / 8;
  const auto particlesPerSource = field.width * field.depth * (2 + detail / 5) / sources;
  for (auto source = 0; source < sources; ++source)
  {
    const auto sourceX = int(randomUnit(random) * double(field.width));
    const auto sourceY = int(randomUnit(random) * double(field.depth));
    for (auto particle = 0; particle < particlesPerSource; ++particle)
    {
      auto x = sourceX;
      auto y = sourceY;
      for (;;)
      {
        auto nextX = x;
        auto nextY = y;
        auto lowest = field.at(x, y) - 1.0;
        const auto start = random() % offsets.size();
        for (size_t i = 0; i < offsets.size(); ++i)
        {
          const auto [dx, dy] = offsets[(start + i) % offsets.size()];
          if (field.contains(x + dx, y + dy) && field.at(x + dx, y + dy) < lowest)
          {
            nextX = x + dx;
            nextY = y + dy;
            lowest = field.at(nextX, nextY);
          }
        }
        if (nextX == x && nextY == y)
        {
          ++field.at(x, y);
          break;
        }
        x = nextX;
        y = nextY;
      }
    }
  }
}

void smoothHeightField(HeightField& field)
{
  const auto source = field;
  for (auto y = 0; y < field.depth; ++y)
  {
    for (auto x = 0; x < field.width; ++x)
    {
      auto sum = 0.0;
      auto count = 0;
      for (auto dy = -1; dy <= 1; ++dy)
      {
        for (auto dx = -1; dx <= 1; ++dx)
        {
          if (source.contains(x + dx, y + dy))
          {
            sum += source.at(x + dx, y + dy);
            ++count;
          }
        }
      }
      field.at(x, y) = sum / double(count);
    }
  }
}

HeightField generateHeightField(
  const int width, const int depth, const TerrainOptions& options)
{
  auto field = HeightField{width, depth};
  auto random = std::mt19937{options.seed};
  const auto detail = std::clamp(options.detail, 0, 100);
  switch (options.algorithm)
  {
  case TerrainAlgorithm::DiamondSquare:
    diamondSquare(field, detail, random);
    break;
  case TerrainAlgorithm::FaultFormation:
    faultFormation(field, detail, random);
    break;
  case TerrainAlgorithm::Hill:
    addHills(field, detail, random);
    break;
  case TerrainAlgorithm::ParticleDeposition:
    depositParticles(field, detail, random);
    break;
  }

  if (options.smooth)
  {
    smoothHeightField(field);
  }
  return field;
}

} // namespace

Result<std::vector<Brush>> BrushBuilder::createTerrain(
  const vm::bbox3d& bounds,
  const TerrainOptions& options,
  const std::string& defaultMaterial) const
{
  if (options.cellSize <= 0)
  {
    return Error{"Terrain cell size must be positive"};
  }

  const auto cellSize = double(options.cellSize);
  const auto voxel = options.surface == TerrainSurface::Voxel;
  const auto heightStep = voxel ? cellSize : 1.0;
  const auto clipped = vm::intersect(bounds, m_worldBounds);
  if (clipped.is_empty())
  {
    return std::vector<Brush>{};
  }

  // Anchor the lattice at the world origin and keep every brush inside the input bounds.
  const auto x0 = std::ceil(clipped.min.x() / cellSize);
  const auto y0 = std::ceil(clipped.min.y() / cellSize);
  const auto z0 = std::ceil(clipped.min.z() / heightStep);
  const auto columns = std::floor(clipped.max.x() / cellSize) - x0;
  const auto rows = std::floor(clipped.max.y() / cellSize) - y0;
  const auto levels = std::floor(clipped.max.z() / heightStep) - z0;
  if (columns < 1.0 || rows < 1.0 || levels < 1.0)
  {
    return std::vector<Brush>{};
  }
  if (columns > MaxCellsPerAxis || rows > MaxCellsPerAxis || columns * rows > MaxCells)
  {
    return Error{
      "Terrain is limited to 64 cells per side and 1024 cells total. Increase the cell "
      "size."};
  }

  const auto width = int(columns);
  const auto depth = int(rows);
  auto heights = voxel ? generateHeightField(width, depth, options)
                       : generateHeightField(width + 1, depth + 1, options);
  const auto [min, max] = std::ranges::minmax(heights.samples);
  for (auto& height : heights.samples)
  {
    const auto normalized = max > min ? (height - min) / (max - min) : 0.0;
    height = 1.0 + std::round(normalized * (levels - 1.0));
  }

  const auto point = [&](const int x, const int y, const double height) {
    return vm::vec3d{
      (x0 + double(x)) * cellSize,
      (y0 + double(y)) * cellSize,
      (z0 + height) * heightStep};
  };
  const auto& top = options.topMaterial.empty() ? defaultMaterial : options.topMaterial;
  const auto& side =
    options.sideMaterial.empty() ? defaultMaterial : options.sideMaterial;
  const auto& bottom =
    options.bottomMaterial.empty() ? defaultMaterial : options.bottomMaterial;

  auto brushes = std::vector<Brush>{};
  brushes.reserve(size_t(width * depth) * (voxel ? 1u : 2u));
  for (auto y = 0; y < depth; ++y)
  {
    for (auto x = 0; x < width; ++x)
    {
      if (voxel)
      {
        const auto height = heights.at(x, y);
        if (height == 0.0)
        {
          continue;
        }

        // Merge equal-height columns into rectangles. Zero marks a consumed column.
        auto endX = x + 1;
        while (endX < width && heights.at(endX, y) == height)
        {
          ++endX;
        }
        auto endY = y + 1;
        while (endY < depth)
        {
          const auto first = heights.samples.begin() + endY * width + x;
          if (!std::ranges::all_of(
                first, first + (endX - x), [&](const double h) { return h == height; }))
          {
            break;
          }
          ++endY;
        }

        auto brush = createCuboid(
          vm::bbox3d{point(x, y, 0.0), point(endX, endY, height)},
          side,
          side,
          side,
          side,
          top,
          bottom);
        if (!brush)
        {
          return std::get<Error>(std::move(brush).error());
        }
        brushes.push_back(std::move(brush).value());

        for (auto row = y; row < endY; ++row)
        {
          const auto first = heights.samples.begin() + row * width + x;
          std::fill_n(first, endX - x, 0.0);
        }
      }
      else
      {
        const auto corners = std::array{
          std::pair{x, y},
          std::pair{x + 1, y},
          std::pair{x + 1, y + 1},
          std::pair{x, y + 1}};
        const auto triangles = (x + y) % 2 == 0
                                 ? std::array{std::array{0, 1, 2}, std::array{0, 2, 3}}
                                 : std::array{std::array{0, 1, 3}, std::array{1, 2, 3}};
        for (const auto& triangle : triangles)
        {
          auto vertices = std::vector<vm::vec3d>{};
          vertices.reserve(6);
          for (const auto corner : triangle)
          {
            const auto [cx, cy] = corners[size_t(corner)];
            vertices.push_back(point(cx, cy, 0.0));
            vertices.push_back(point(cx, cy, heights.at(cx, cy)));
          }
          auto brush = createBrush(vertices, side);
          if (!brush)
          {
            return std::get<Error>(std::move(brush).error());
          }
          auto piece = std::move(brush).value();
          for (auto& face : piece.faces())
          {
            if (face.normal().z() > 0.0)
            {
              face.setMaterialName(top);
            }
            else if (face.normal().z() < 0.0)
            {
              face.setMaterialName(bottom);
            }
          }
          brushes.push_back(std::move(piece));
        }
      }
    }
  }
  return brushes;
}

} // namespace tb::mdl
