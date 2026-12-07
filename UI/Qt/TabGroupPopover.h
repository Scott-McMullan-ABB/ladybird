/*
 * Copyright (c) 2026, Scott McMullan
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/Function.h>
#include <UI/Qt/Popover.h>
#include <UI/Qt/TabGroups.h>

class QLabel;
class QLineEdit;

namespace Ladybird {

// A row of the group colors to choose from. The chosen one is ringed and checked.
class TabGroupColorPicker final : public QWidget {
public:
    AK_ALLOC_WITH_KMALLOC;

    explicit TabGroupColorPicker(QWidget* parent);

    void set_color(TabGroupColor);

    Function<void(TabGroupColor)> on_color_change;

    virtual QSize sizeHint() const override;

private:
    virtual void paintEvent(QPaintEvent*) override;
    virtual void mousePressEvent(QMouseEvent*) override;
    virtual void keyPressEvent(QKeyEvent*) override;
    virtual void focusInEvent(QFocusEvent*) override;
    virtual void focusOutEvent(QFocusEvent*) override;

    QRectF swatch_rect(size_t index) const;
    void choose(TabGroupColor);

    TabGroupColor m_color { TabGroupColor::Gray };
    bool m_has_keyboard_focus { false };
};

// The name and color of a tab group, opened from its header. Changes show on the header as they are made.
class TabGroupPopover final : public Popover {
public:
    AK_ALLOC_WITH_KMALLOC;

    explicit TabGroupPopover(QWidget* parent);

    enum class JustCreated : u8 {
        No,
        Yes,
    };
    void set_group(TabGroup const&, JustCreated);
    void update_chrome_style(QPalette const&);

    Function<void(TabGroupId, QString const&)> on_name_change;
    Function<void(TabGroupId, TabGroupColor)> on_color_change;
    Function<void(TabGroupId)> on_ungroup;

private:
    virtual void showEvent(QShowEvent*) override;

    TabGroupId m_group_id { 0 };
    QLabel* m_title_label { nullptr };
    QLineEdit* m_name_field { nullptr };
    TabGroupColorPicker* m_color_picker { nullptr };
};

}
