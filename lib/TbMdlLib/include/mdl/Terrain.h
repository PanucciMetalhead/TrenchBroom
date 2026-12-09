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

#pragma once

#include <cstdint>
#include <string>

namespace tb::mdl
{

enum class TerrainAlgorithm
{
  DiamondSquare,
  FaultFormation,
  Hill,
  ParticleDeposition,
};

enum class TerrainSurface
{
  Sloped,
  Voxel,
};

struct TerrainOptions
{
  TerrainAlgorithm algorithm = TerrainAlgorithm::DiamondSquare;
  TerrainSurface surface = TerrainSurface::Sloped;
  int cellSize = 16;
  int detail = 50;
  uint32_t seed = 0;
  bool smooth = false;
  std::string topMaterial;
  std::string sideMaterial;
  std::string bottomMaterial;

  bool operator==(const TerrainOptions&) const = default;
};

} // namespace tb::mdl
