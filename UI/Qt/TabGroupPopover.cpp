/*
 * Copyright (c) 2026, Scott McMullan
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <UI/Qt/ChromeStyle.h>
#include <UI/Qt/StringUtils.h>
#include <UI/Qt/TabGroupPopover.h>
#include <UI/Qt/Theme.h>

#include <QFocusEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

namespace Ladybird {

static constexpr int POPOVER_WIDTH = 320;
static constexpr qreal SWATCH_SIZE = 22;
static constexpr qreal SWATCH_GAP = 8;
// The chosen swatch's ring stands this far outside it.
static constexpr qreal SWATCH_RING_OFFSET = 3;
static constexpr qreal SWATCH_RING_WIDTH = 2;

TabGroupColorPicker::TabGroupColorPicker(QWidget* parent)
    : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName("Color");
    setAccessibleDescription(qstring_from_ak_string(tab_group_color_name(m_color)));
}

// The chosen swatch's ring, and its focus ring, need this much room around the swatches.
static constexpr qreal SWATCH_MARGIN = SWATCH_RING_OFFSET + SWATCH_RING_WIDTH;

QSize TabGroupColorPicker::sizeHint() const
{
    auto count = static_cast<qreal>(ALL_TAB_GROUP_COLORS.size());
    auto width = (count * SWATCH_SIZE) + ((count - 1) * SWATCH_GAP) + (2 * SWATCH_MARGIN);
    return { static_cast<int>(ceil(width)), static_cast<int>(ceil(SWATCH_SIZE + (2 * SWATCH_MARGIN))) };
}

QRectF TabGroupColorPicker::swatch_rect(size_t index) const
{
    auto x = SWATCH_MARGIN + (static_cast<qreal>(index) * (SWATCH_SIZE + SWATCH_GAP));
    return { x, (height() - SWATCH_SIZE) / 2.0, SWATCH_SIZE, SWATCH_SIZE };
}

void TabGroupColorPicker::set_color(TabGroupColor color)
{
    m_color = color;
    setAccessibleDescription(qstring_from_ak_string(tab_group_color_name(color)));
    update();
}

void TabGroupColorPicker::choose(TabGroupColor color)
{
    if (color == m_color)
        return;
    set_color(color);
    if (on_color_change)
        on_color_change(color);
}

void TabGroupColorPicker::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    auto dark = Theme::is_dark(*this);

    for (size_t index = 0; index < ALL_TAB_GROUP_COLORS.size(); ++index) {
        auto color = ALL_TAB_GROUP_COLORS[index];
        auto fill = tab_group_color(color, dark);
        auto rect = swatch_rect(index);

        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.drawEllipse(rect);

        if (color != m_color)
            continue;

        auto ring_rect = rect.adjusted(-SWATCH_RING_OFFSET, -SWATCH_RING_OFFSET, SWATCH_RING_OFFSET, SWATCH_RING_OFFSET);
        painter.setPen(QPen(fill, SWATCH_RING_WIDTH));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(ring_rect);

        // The check is drawn on a 16 px grid, scaled into the middle of the swatch, so the choice never rests on color
        // alone.
        painter.save();
        painter.translate(rect.center());
        painter.scale(11.0 / 16, 11.0 / 16);
        painter.translate(-8, -8);
        painter.setPen(QPen(tab_group_ink(color, dark), 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        QPointF check[] { { 3.5, 8.5 }, { 6.5, 11.5 }, { 12.5, 4.5 } };
        painter.drawPolyline(check, 3);
        painter.restore();

        if (hasFocus() && m_has_keyboard_focus)
            ChromeStyle::paint_focus_ring(painter, ring_rect, ring_rect.height() / 2);
    }
}

void TabGroupColorPicker::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }

    for (size_t index = 0; index < ALL_TAB_GROUP_COLORS.size(); ++index) {
        auto rect = swatch_rect(index).adjusted(-SWATCH_GAP / 2, -SWATCH_RING_OFFSET, SWATCH_GAP / 2, SWATCH_RING_OFFSET);
        if (rect.contains(event->position())) {
            choose(ALL_TAB_GROUP_COLORS[index]);
            return;
        }
    }
}

void TabGroupColorPicker::keyPressEvent(QKeyEvent* event)
{
    auto step = 0;
    if (event->key() == Qt::Key_Left)
        step = layoutDirection() == Qt::RightToLeft ? 1 : -1;
    else if (event->key() == Qt::Key_Right)
        step = layoutDirection() == Qt::RightToLeft ? -1 : 1;
    if (step == 0) {
        QWidget::keyPressEvent(event);
        return;
    }

    auto count = static_cast<int>(ALL_TAB_GROUP_COLORS.size());
    auto index = (static_cast<int>(m_color) + step + count) % count;
    choose(ALL_TAB_GROUP_COLORS[index]);
}

// Focus that came from a click is not ringed.
static bool is_keyboard_focus_reason(Qt::FocusReason reason)
{
    return reason == Qt::TabFocusReason || reason == Qt::BacktabFocusReason || reason == Qt::ShortcutFocusReason;
}

void TabGroupColorPicker::focusInEvent(QFocusEvent* event)
{
    m_has_keyboard_focus = is_keyboard_focus_reason(event->reason());
    QWidget::focusInEvent(event);
    update();
}

void TabGroupColorPicker::focusOutEvent(QFocusEvent* event)
{
    m_has_keyboard_focus = false;
    QWidget::focusOutEvent(event);
    update();
}

TabGroupPopover::TabGroupPopover(QWidget* parent)
    : Popover(parent)
{
    setAccessibleName("Tab Group");
    // NB: The popover looks like the bookmark popover, so it shares that popover's style sheet and the names it styles.
    card().setObjectName("LadybirdBookmarkPopover");
    card().setFixedWidth(POPOVER_WIDTH);

    auto* layout = new QVBoxLayout(&card());
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(12);

    m_title_label = new QLabel(&card());
    m_title_label->setObjectName("LadybirdBookmarkPopoverTitle");
    layout->addWidget(m_title_label);

    auto add_field = [&](QString const& label_text, QWidget* field) {
        auto* row = new QWidget(&card());
        auto* row_layout = new QVBoxLayout(row);
        row_layout->setContentsMargins(0, 0, 0, 0);
        row_layout->setSpacing(5);
        auto* label = new QLabel(label_text, row);
        label->setObjectName("LadybirdBookmarkPopoverLabel");
        label->setBuddy(field);
        row_layout->addWidget(label);
        field->setParent(row);
        row_layout->addWidget(field, 0, Qt::AlignLeft);
        layout->addWidget(row);
    };

    m_name_field = new QLineEdit;
    m_name_field->setObjectName("LadybirdBookmarkPopoverName");
    // NB: The style sheet draws the field's focus, so the native focus ring is not drawn over it.
    m_name_field->setAttribute(Qt::WA_MacShowFocusRect, false);
    m_name_field->setAccessibleName("Name");
    m_name_field->setMinimumWidth(POPOVER_WIDTH - 28);
    m_name_field->setMaxLength(MAXIMUM_TAB_GROUP_NAME_LENGTH);
    QObject::connect(m_name_field, &QLineEdit::textEdited, this, [this](QString const& text) {
        if (on_name_change)
            on_name_change(m_group_id, text.trimmed());
    });
    QObject::connect(m_name_field, &QLineEdit::returnPressed, this, [this] { close(); });
    add_field("Name", m_name_field);

    m_color_picker = new TabGroupColorPicker(nullptr);
    m_color_picker->on_color_change = [this](TabGroupColor color) {
        if (on_color_change)
            on_color_change(m_group_id, color);
    };
    add_field("Color", m_color_picker);

    auto* buttons = new QHBoxLayout;
    buttons->setContentsMargins(0, 2, 0, 0);
    buttons->setSpacing(8);
    auto* ungroup_button = new QPushButton("Ungroup", &card());
    ungroup_button->setObjectName("LadybirdBookmarkPopoverRemove");
    // NB: The platform style lays out a push button by a frame of its own rather than by the button, which would make it
    //     overlap its neighbors.
    ungroup_button->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    QObject::connect(ungroup_button, &QPushButton::clicked, this, [this] {
        auto group_id = m_group_id;
        close();
        if (on_ungroup)
            on_ungroup(group_id);
    });
    buttons->addWidget(ungroup_button);
    buttons->addStretch(1);
    auto* done_button = new QPushButton("Done", &card());
    done_button->setObjectName("LadybirdBookmarkPopoverDone");
    done_button->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    done_button->setDefault(true);
    QObject::connect(done_button, &QPushButton::clicked, this, [this] { close(); });
    buttons->addWidget(done_button);
    layout->addLayout(buttons);
}

void TabGroupPopover::set_group(TabGroup const& group, JustCreated just_created)
{
    m_group_id = group.id;
    m_title_label->setText(just_created == JustCreated::Yes ? "Group created" : "Edit group");
    m_name_field->setText(group.name);
    m_color_picker->set_color(group.color);
    adjustSize();
}

void TabGroupPopover::showEvent(QShowEvent* event)
{
    Popover::showEvent(event);
    m_name_field->setFocus();
    m_name_field->selectAll();
}

void TabGroupPopover::update_chrome_style(QPalette const& palette)
{
    setPalette(palette);
    setStyleSheet(ChromeStyle::bookmark_popover_style_sheet(palette));
}

}
