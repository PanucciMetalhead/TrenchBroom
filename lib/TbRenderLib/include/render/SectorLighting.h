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

#pragma once

#include "vm/vec.h"

#include <cstddef>
#include <vector>

namespace tb
{
namespace mdl
{
class WorldNode;
}

namespace render
{
class SectorLighting
{
private:
  struct Animation
  {
    size_t offset;
    vm::vec3f color;
    int style;
  };
  std::vector<Animation> m_animations;
  std::vector<vm::vec4f> m_words;
  size_t m_size = 0;

public:
  static constexpr size_t Width = 256;
  explicit SectorLighting(const mdl::WorldNode& world);

  bool animated() const;
  void update(size_t tick, bool animate);
  size_t size() const;
  const std::vector<vm::vec4f>& words() const;
};
} // namespace render
} // namespace tb
