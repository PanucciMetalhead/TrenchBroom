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

#include "render/SectorLighting.h"

#include "mdl/Brush.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushNode.h"
#include "mdl/EntityNode.h"
#include "mdl/GroupNode.h"
#include "mdl/LayerNode.h"
#include "mdl/WorldNode.h"

#include "kd/string_utils.h"

#include "vm/vec_io.h"

#include <algorithm>
#include <string_view>

namespace tb::render
{
namespace
{
// Stock worldspawn patterns, sampled at Delta's default 10 Hz without smoothing.
constexpr std::string_view Patterns[] = {
  "",
  "mmnmmommommnonmmonqnmmo",
  "abcdefghijklmnopqrstuvwxyzyxwvutsrqponmlkjihgfedcba",
  "mmmmmaaaaammmmmaaaaaabcdefgabcdefg",
  "mamamamamama",
  "jklmnopqrstuvwxyzyxwvutsrqponmlkj",
  "nmonqnmomnmomomno",
  "mmmaaaabcdefgmmmmaaaammmaamm",
  "mmmaaammmaaammmabcdefaaaammmmabcdefmmmaaaa",
  "aaaaaaaazzzzzzzz",
  "mmamammmmammamamaaamammma",
  "abcdefghijklmnopqrrqponmlkjihgfedcba"};

int styleIndex(const std::string& value)
{
  if (value == "flicker")
  {
    return 1;
  }
  if (value == "strobe")
  {
    return 9;
  }
  if (value == "pulse")
  {
    return 11;
  }
  return kdl::str_to_int(value).value_or(0);
}

struct Sector
{
  const mdl::EntityNode* node;
  int priority;
};

void collect(const mdl::Node& parent, std::vector<Sector>& sectors)
{
  for (const auto* child : parent.children())
  {
    if (sectors.size() >= 1024)
    {
      return;
    }
    if (const auto* group = dynamic_cast<const mdl::GroupNode*>(child))
    {
      collect(*group, sectors);
    }
    else if (
      const auto* node = dynamic_cast<const mdl::EntityNode*>(child);
      node && node->entity().classname() == "light_sector" && !node->children().empty())
    {
      const auto* priority = node->entity().property("priority");
      sectors.push_back({node, priority ? kdl::str_to_int(*priority).value_or(0) : 0});
    }
  }
}
} // namespace

SectorLighting::SectorLighting(const mdl::WorldNode& world)
{
  auto sectors = std::vector<Sector>{};
  for (const auto* layer : world.allLayers())
  {
    if (!layer->layer().omitFromExport())
    {
      collect(*layer, sectors);
    }
  }
  std::stable_sort(sectors.begin(), sectors.end(), [](const auto& a, const auto& b) {
    return a.priority > b.priority;
  });

  for (const auto& sector : sectors)
  {
    const auto& entity = sector.node->entity();
    const auto* light = entity.property("light");
    const auto* tint = entity.property("_color");
    const auto* style = entity.property("style");
    const auto index = style ? styleIndex(*style) : 0;
    const auto brightness = light ? kdl::str_to_float(*light).value_or(255.f) : 255.f;
    const auto white = vm::vec3f{255, 255, 255};
    auto color = tint ? vm::parse<float, 3>(*tint).value_or(white) : white;
    color = vm::clamp(color, vm::vec3f{}, white)
            * (std::clamp(brightness, 0.f, 255.f) / (255.f * 255.f));

    for (const auto* child : sector.node->children())
    {
      const auto* node = dynamic_cast<const mdl::BrushNode*>(child);
      if (!node)
      {
        continue;
      }
      const auto& brush = node->brush();
      const auto end = m_words.size() + 3 + brush.faces().size();
      if (end > 65536)
      {
        m_words.clear();
        m_animations.clear();
        return;
      }

      // One convex piece per brush. The first word points past its plane list.
      m_words.emplace_back(brush.bounds().min, static_cast<float>(end));
      m_words.emplace_back(brush.bounds().max, 0.f);
      if (index > 0 && index < int(std::size(Patterns)))
      {
        m_animations.push_back({m_words.size(), color, index});
      }
      m_words.emplace_back(color, 0.f);
      for (const auto& face : brush.faces())
      {
        const auto& plane = face.boundary();
        m_words.emplace_back(plane.normal, static_cast<float>(plane.distance));
      }
    }
  }
  m_size = m_words.size();
  m_words.resize(((m_size + Width - 1) / Width) * Width);
}

bool SectorLighting::animated() const
{
  return !m_animations.empty();
}

void SectorLighting::update(const size_t tick, const bool animate)
{
  for (const auto& animation : m_animations)
  {
    const auto pattern = Patterns[animation.style];
    const auto scale =
      animate ? float(pattern[tick % pattern.size()] - 'a') * 22.f / 256.f : 1.f;
    m_words[animation.offset] = vm::vec4f{animation.color * scale, 0.f};
  }
}

size_t SectorLighting::size() const
{
  return m_size;
}
const std::vector<vm::vec4f>& SectorLighting::words() const
{
  return m_words;
}
} // namespace tb::render
