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

#include "ui/SmartSectorEditor.h"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>

#include "mdl/EntityNodeBase.h"
#include "mdl/Map_Entities.h"
#include "ui/MapDocument.h"

#include "kd/string_utils.h"

#include <limits>

namespace tb::ui
{
SmartSectorEditor::SmartSectorEditor(MapDocument& document, QWidget* parent)
  : SmartPropertyEditor{document, parent}
  , m_slider{new QSlider{Qt::Horizontal}}
  , m_brightness{new QSpinBox{}}
  , m_priority{new QSpinBox{}}
{
  m_slider->setRange(0, 255);
  m_slider->setTracking(false);
  m_brightness->setRange(0, 255);
  m_priority->setObjectName("sectorPriority");
  m_priority->setRange(std::numeric_limits<int>::min(), std::numeric_limits<int>::max());
  m_priority->setToolTip(
    tr("Higher priority wins overlaps. The first BSP entity wins ties."));

  auto* row = new QHBoxLayout{};
  row->addWidget(m_slider);
  row->addWidget(m_brightness);
  auto* layout = new QFormLayout{this};
  layout->addRow(tr("Brightness"), row);
  layout->addRow(tr("Priority"), m_priority);

  connect(m_slider, &QSlider::valueChanged, m_brightness, &QSpinBox::setValue);
  const auto bind = [this](QSpinBox* spin, const std::string& key) {
    spin->setKeyboardTracking(false);
    connect(spin, &QSpinBox::valueChanged, this, [this, key](const int value) {
      setEntityProperty(this->document().map(), key, std::to_string(value));
    });
  };
  bind(m_brightness, "light");
  bind(m_priority, "priority");
}

void SmartSectorEditor::doUpdateVisual(const std::vector<mdl::EntityNodeBase*>& nodes)
{
  const auto& entity = nodes.front()->entity();
  const auto read = [&](const std::string& key, const int fallback) {
    const auto* value = entity.property(key);
    return value ? kdl::str_to_int(*value).value_or(fallback) : fallback;
  };

  const auto blockBrightness = QSignalBlocker{m_brightness};
  const auto blockPriority = QSignalBlocker{m_priority};
  m_brightness->setValue(read("light", 255));
  m_slider->setValue(m_brightness->value());
  m_priority->setValue(read("priority", 0));
}
} // namespace tb::ui
