/*
 * Copyright (c) 2026, Scott McMullan
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <AK/AllOf.h>
#include <AK/AnyOf.h>
#include <AK/QuickSort.h>
#include <AK/Random.h>
#include <AK/TemporaryChange.h>
#include <UI/Qt/Application.h>
#include <UI/Qt/BrowserWindow.h>
#include <UI/Qt/ChromeStyle.h>
#include <UI/Qt/Menu.h>
#include <UI/Qt/Popover.h>
#include <UI/Qt/RemoteView.h>
#include <UI/Qt/StringUtils.h>
#include <UI/Qt/Tab.h>
#include <UI/Qt/TabBar.h>
#include <UI/Qt/TabGroupPopover.h>
#include <UI/Qt/TabGroupStore.h>
#include <UI/Qt/TabGroups.h>
#include <UI/Qt/Theme.h>

#include <QFontMetricsF>
#include <QHash>
#include <QIcon>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QTimer>
#include <QtMath>

namespace Ladybird {

static TabGroupId s_next_tab_group_id = 1;

// The tabs of a group are drawn on an inset card, and the line beside them runs in the room left of it.
static constexpr int TAB_GROUP_LINE_INSET = 1;
static constexpr int TAB_GROUP_LINE_WIDTH = 3;
static constexpr int TAB_GROUP_LINE_END_INSET = 4;
static constexpr qreal TAB_GROUP_PILL_HEIGHT = 22;
static constexpr qreal TAB_GROUP_PILL_RADIUS = 5;
static constexpr qreal TAB_GROUP_PILL_PADDING = 8;
// A header's pill lines up with the tab cards below it.
static constexpr int TAB_GROUP_HEADER_PILL_INSET = 5;
// Where a header's name starts, level with the favicons of the tabs below it.
static constexpr int TAB_GROUP_HEADER_LEADING_INSET = 15;
static constexpr int TAB_GROUP_HEADER_TRAILING_INSET = 13;
static constexpr qreal TAB_GROUP_CHEVRON_SIZE = 8;
static constexpr qreal TAB_GROUP_RAIL_PILL_WIDTH = 34;
static constexpr qreal TAB_GROUP_RAIL_PILL_HEIGHT = 18;
static constexpr qreal TAB_GROUP_RAIL_PILL_PADDING = 6;
static constexpr qreal TAB_GROUP_RAIL_CHEVRON_SIZE = 6;
// A chip keeps clear of the feet of the selected tab beside it.
static constexpr int TAB_GROUP_CHIP_MARGIN = 8;
static constexpr qreal TAB_GROUP_CHIP_MAX_NAME_WIDTH = 120;
static constexpr qreal TAB_GROUP_DOT_SIZE = 10;

StringView tab_group_color_name(TabGroupColor color)
{
    switch (color) {
    case TabGroupColor::Gray:
        return "Gray"sv;
    case TabGroupColor::Blue:
        return "Blue"sv;
    case TabGroupColor::Red:
        return "Red"sv;
    case TabGroupColor::Yellow:
        return "Yellow"sv;
    case TabGroupColor::Green:
        return "Green"sv;
    case TabGroupColor::Pink:
        return "Pink"sv;
    case TabGroupColor::Purple:
        return "Purple"sv;
    case TabGroupColor::Cyan:
        return "Cyan"sv;
    case TabGroupColor::Orange:
        return "Orange"sv;
    }
    VERIFY_NOT_REACHED();
}

QColor tab_group_color(TabGroupColor color, bool dark)
{
    switch (color) {
    case TabGroupColor::Gray:
        return dark ? QColor(0xbdc1c6) : QColor(0x5f6368);
    case TabGroupColor::Blue:
        return dark ? QColor(0x7fb0f5) : QColor(0x1a6fd8);
    case TabGroupColor::Red:
        return dark ? QColor(0xf28b82) : QColor(0xc9342d);
    case TabGroupColor::Yellow:
        return dark ? QColor(0xf5c94f) : QColor(0x946800);
    case TabGroupColor::Green:
        return dark ? QColor(0x7ccb91) : QColor(0x1e7f3a);
    case TabGroupColor::Pink:
        return dark ? QColor(0xf48fb1) : QColor(0xc2185b);
    case TabGroupColor::Purple:
        return dark ? QColor(0xc9a2f7) : QColor(0x8e44d6);
    case TabGroupColor::Cyan:
        return dark ? QColor(0x6fd3e0) : QColor(0x00838f);
    case TabGroupColor::Orange:
        return dark ? QColor(0xf7a865) : QColor(0xb54f05);
    }
    VERIFY_NOT_REACHED();
}

QColor tab_group_ink(TabGroupColor, bool dark)
{
    // NB: The light appearance's colors are all deep enough for white, and the dark appearance's light enough for black.
    return dark ? QColor(0x1c1c1e) : QColor(Qt::white);
}

VerticalTabRows VerticalTabRows::uniform(int first_index, int tab_count, int row_height)
{
    VerticalTabRows rows;
    rows.m_first_index = first_index;
    rows.m_row_height = row_height;
    rows.m_is_uniform = true;
    rows.m_height = max(0, tab_count - first_index) * row_height;
    return rows;
}

VerticalTabRows VerticalTabRows::lay_out(int first_index, Vector<TabGroup const*> const& groups, int row_height)
{
    VerticalTabRows rows;
    rows.m_first_index = first_index;
    rows.m_row_height = row_height;

    int top = 0;
    TabGroup const* previous_group = nullptr;
    for (auto const* group : groups) {
        if (group && group != previous_group) {
            rows.m_headers.append({ group->id, top, top + row_height });
            top += row_height;
        }
        previous_group = group;

        if (group && group->collapsed) {
            rows.m_tab_tops.append({});
            continue;
        }
        rows.m_tab_tops.append(top);
        top += row_height;
        if (group)
            rows.m_headers.last().bottom = top;
    }
    rows.m_height = top;
    return rows;
}

Optional<int> VerticalTabRows::tab_top(int index) const
{
    auto offset = index - m_first_index;
    if (offset < 0)
        return {};
    if (m_is_uniform)
        return offset * m_row_height;
    if (static_cast<size_t>(offset) >= m_tab_tops.size())
        return m_height + ((offset - static_cast<int>(m_tab_tops.size())) * m_row_height);
    return m_tab_tops[offset];
}

Optional<int> VerticalTabRows::tab_index_at(int y) const
{
    if (y < 0 || y >= m_height || m_row_height <= 0)
        return {};
    if (m_is_uniform)
        return m_first_index + (y / m_row_height);
    for (size_t offset = 0; offset < m_tab_tops.size(); ++offset) {
        auto top = m_tab_tops[offset];
        if (top.has_value() && y >= *top && y < *top + m_row_height)
            return m_first_index + static_cast<int>(offset);
    }
    return {};
}

Optional<TabGroupId> VerticalTabRows::header_at(int y) const
{
    for (auto const& header : m_headers) {
        if (y >= header.top && y < header.top + m_row_height)
            return header.group_id;
    }
    return {};
}

Optional<VerticalTabRows::Header> VerticalTabRows::header(TabGroupId group_id) const
{
    for (auto const& header : m_headers) {
        if (header.group_id == group_id)
            return header;
    }
    return {};
}

HorizontalTabPlaces HorizontalTabPlaces::lay_out(Vector<TabGroup const*> const& groups, Vector<qreal> const& tab_widths, Function<qreal(TabGroup const&)> const& chip_width)
{
    HorizontalTabPlaces places;
    qreal left = 0;
    TabGroup const* previous_group = nullptr;
    for (size_t position = 0; position < tab_widths.size(); ++position) {
        auto const* group = position < groups.size() ? groups[position] : nullptr;
        if (group && group != previous_group) {
            auto width = chip_width(*group);
            places.m_chips.append({ group->id, left, width, left + width });
            left += width;
        }
        previous_group = group;

        auto width = group && group->collapsed ? 0 : tab_widths[position];
        places.m_tab_lefts.append(left);
        places.m_tab_widths.append(width);
        left += width;
        if (group)
            places.m_chips.last().right = left;
    }
    places.m_width = left;
    return places;
}

Optional<HorizontalTabPlaces::Chip> HorizontalTabPlaces::chip(TabGroupId group_id) const
{
    for (auto const& chip : m_chips) {
        if (chip.group_id == group_id)
            return chip;
    }
    return {};
}

static QFont tab_group_name_font()
{
    auto font = ChromeStyle::chrome_title_font();
    font.setPixelSize(12);
    font.setWeight(QFont::Medium);
    return font;
}

int tab_group_chip_width(TabGroup const& group)
{
    auto name = group.name.trimmed();
    if (name.isEmpty())
        return qCeil(TAB_GROUP_DOT_SIZE) + (2 * TAB_GROUP_CHIP_MARGIN);

    // NB: The tab bar asks for the chips' widths for each tab it lays out, so each name's width is measured once.
    static constexpr qsizetype MAXIMUM_REMEMBERED_CHIP_WIDTHS = 256;
    static QHash<QString, int> s_chip_widths;
    static QString s_chip_font_key;
    auto font = tab_group_name_font();
    if (auto font_key = font.key(); font_key != s_chip_font_key) {
        s_chip_widths.clear();
        s_chip_font_key = font_key;
    }
    if (auto width = s_chip_widths.constFind(name); width != s_chip_widths.constEnd())
        return *width;

    auto name_width = min(QFontMetricsF(font).horizontalAdvance(name), TAB_GROUP_CHIP_MAX_NAME_WIDTH);
    auto width = qCeil(name_width + (2 * TAB_GROUP_PILL_PADDING)) + (2 * TAB_GROUP_CHIP_MARGIN);
    if (s_chip_widths.size() >= MAXIMUM_REMEMBERED_CHIP_WIDTHS)
        s_chip_widths.clear();
    s_chip_widths.insert(name, width);
    return width;
}

static void paint_tab_group_bar(QPainter& painter, QPalette const& palette, QRectF const& bar, TabGroup const& group)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(tab_group_color(group.color, Theme::is_dark(palette)));
    painter.drawRoundedRect(bar, TAB_GROUP_LINE_WIDTH / 2.0, TAB_GROUP_LINE_WIDTH / 2.0);
    painter.restore();
}

void paint_tab_group_underline(QPainter& painter, QPalette const& palette, QRect const& chip, qreal end, qreal bottom, TabGroup const& group)
{
    auto left = static_cast<qreal>(chip.left() + TAB_GROUP_CHIP_MARGIN);
    if (end <= left)
        return;
    paint_tab_group_bar(painter, palette, { left, bottom - TAB_GROUP_LINE_WIDTH, end - left, TAB_GROUP_LINE_WIDTH }, group);
}

static void paint_chevron(QPainter& painter, QPointF center, qreal size, bool points_down, QColor const& color)
{
    auto half = size / 2;
    auto quarter = size / 4;
    painter.setPen(QPen(color, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    if (points_down) {
        QPointF points[] { center + QPointF(-half, -quarter), center + QPointF(0, quarter), center + QPointF(half, -quarter) };
        painter.drawPolyline(points, 3);
    } else {
        QPointF points[] { center + QPointF(-quarter, -half), center + QPointF(quarter, 0), center + QPointF(-quarter, half) };
        painter.drawPolyline(points, 3);
    }
}

void paint_tab_group_header(QPainter& painter, QPalette const& palette, QRect const& row, TabGroup const& group, TabGroupHeaderStyle style, qreal text_opacity)
{
    auto dark = Theme::is_dark(palette);
    auto fill = tab_group_color(group.color, dark);
    auto ink = tab_group_ink(group.color, dark);
    auto center_y = QRectF(row).center().y();

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);

    auto font = tab_group_name_font();
    painter.setFont(font);

    if (style == TabGroupHeaderStyle::Chip) {
        // The chip shows the group's name, or a dot of its color for a group without one, between the chip's margins.
        QRectF pill = QRectF(row).adjusted(TAB_GROUP_CHIP_MARGIN, 0, -TAB_GROUP_CHIP_MARGIN, 0);
        auto name = group.name.trimmed();
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        if (name.isEmpty()) {
            painter.drawEllipse(QRectF(pill.left(), center_y - (TAB_GROUP_DOT_SIZE / 2), TAB_GROUP_DOT_SIZE, TAB_GROUP_DOT_SIZE));
            painter.restore();
            return;
        }
        pill.setTop(center_y - (TAB_GROUP_PILL_HEIGHT / 2));
        pill.setHeight(TAB_GROUP_PILL_HEIGHT);
        painter.drawRoundedRect(pill, TAB_GROUP_PILL_RADIUS, TAB_GROUP_PILL_RADIUS);
        auto text = QFontMetricsF(font).elidedText(name, Qt::ElideRight, max(0.0, pill.width() - (2 * TAB_GROUP_PILL_PADDING)));
        painter.setPen(ink);
        painter.drawText(pill, Qt::AlignCenter, text);
        painter.restore();
        return;
    }

    if (style == TabGroupHeaderStyle::Rail) {
        // The rail has no room for the name, so it shows the name's first letter before the chevron, and the whole name in
        // its tooltip.
        QRectF pill { QRectF(row).center().x() - (TAB_GROUP_RAIL_PILL_WIDTH / 2), center_y - (TAB_GROUP_RAIL_PILL_HEIGHT / 2), TAB_GROUP_RAIL_PILL_WIDTH, TAB_GROUP_RAIL_PILL_HEIGHT };
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.drawRoundedRect(pill, TAB_GROUP_PILL_RADIUS, TAB_GROUP_PILL_RADIUS);
        auto name = group.name.trimmed();
        QPointF chevron_center { pill.right() - TAB_GROUP_RAIL_PILL_PADDING - (TAB_GROUP_RAIL_CHEVRON_SIZE / 2), center_y };
        if (name.isEmpty())
            chevron_center.setX(pill.center().x());
        paint_chevron(painter, chevron_center, TAB_GROUP_RAIL_CHEVRON_SIZE, !group.collapsed, ink);
        if (!name.isEmpty()) {
            QRectF letter_rect { pill.left() + TAB_GROUP_RAIL_PILL_PADDING, pill.top(), chevron_center.x() - (TAB_GROUP_RAIL_CHEVRON_SIZE / 2) - pill.left() - TAB_GROUP_RAIL_PILL_PADDING, pill.height() };
            painter.setPen(ink);
            painter.drawText(letter_rect, Qt::AlignCenter, name.left(1).toUpper());
        }
        painter.restore();
        return;
    }

    // The header spans the width of the tab cards below it, whatever the length of the name.
    QRectF pill = QRectF(row).adjusted(TAB_GROUP_HEADER_PILL_INSET, 0, -TAB_GROUP_HEADER_PILL_INSET, 0);
    pill.setTop(center_y - (TAB_GROUP_PILL_HEIGHT / 2));
    pill.setHeight(TAB_GROUP_PILL_HEIGHT);
    painter.setPen(Qt::NoPen);
    painter.setBrush(fill);
    painter.drawRoundedRect(pill, TAB_GROUP_PILL_RADIUS, TAB_GROUP_PILL_RADIUS);
    painter.setOpacity(painter.opacity() * text_opacity);

    QPointF chevron_center { row.right() + 1 - TAB_GROUP_HEADER_TRAILING_INSET - (TAB_GROUP_CHEVRON_SIZE / 2), center_y };
    paint_chevron(painter, chevron_center, TAB_GROUP_CHEVRON_SIZE, !group.collapsed, ink);

    if (auto name = group.name.trimmed(); !name.isEmpty()) {
        auto left = static_cast<qreal>(row.left() + TAB_GROUP_HEADER_LEADING_INSET);
        auto right = chevron_center.x() - (TAB_GROUP_CHEVRON_SIZE / 2) - TAB_GROUP_PILL_PADDING;
        QRectF text_rect { left, pill.top(), max(0.0, right - left), pill.height() };
        auto text = QFontMetricsF(font).elidedText(name, Qt::ElideRight, text_rect.width());
        painter.setPen(ink);
        painter.drawText(text_rect, Qt::AlignLeft | Qt::AlignVCenter, text);
    }
    painter.restore();
}

void paint_tab_group_line(QPainter& painter, QPalette const& palette, QRect const& rows, TabGroup const& group)
{
    auto line_height = rows.height() - (2 * TAB_GROUP_LINE_END_INSET);
    if (line_height <= 0)
        return;
    paint_tab_group_bar(painter, palette, { static_cast<qreal>(rows.left() + TAB_GROUP_LINE_INSET), static_cast<qreal>(rows.top() + TAB_GROUP_LINE_END_INSET), TAB_GROUP_LINE_WIDTH, static_cast<qreal>(line_height) }, group);
}

TabGroups& TabWidget::tab_groups()
{
    if (!m_tab_groups)
        m_tab_groups = new TabGroups(*this);
    return *m_tab_groups;
}

TabGroups::TabGroups(TabWidget& tab_widget)
    : QObject(&tab_widget)
    , m_tab_widget(tab_widget)
{
    QObject::connect(m_tab_widget.tab_bar(), &QTabBar::tabMoved, this, [this](int from, int to) { did_move_tab(from, to); });
    QObject::connect(&m_tab_widget, &TabWidget::current_tab_changed, this, [this](int) { did_change_current_tab(); });
}

TabGroup const* TabGroups::group(TabGroupId group_id) const
{
    for (auto const& group : m_groups) {
        if (group.id == group_id)
            return &group;
    }
    return nullptr;
}

TabGroup* TabGroups::mutable_group(TabGroupId group_id)
{
    for (auto& group : m_groups) {
        if (group.id == group_id)
            return &group;
    }
    return nullptr;
}

TabGroup const* TabGroups::group_of(Tab const& tab) const
{
    auto group_id = tab.tab_group_id();
    if (!group_id.has_value() || tab.is_pinned())
        return nullptr;
    return group(*group_id);
}

Vector<TabGroup const*> TabGroups::groups_in_order() const
{
    Vector<TabGroup const*> groups;
    for (int index = 0; index < m_tab_widget.count(); ++index) {
        auto* tab = m_tab_widget.tab(index);
        auto const* group = tab ? group_of(*tab) : nullptr;
        if (group && !groups.contains_slow(group))
            groups.append(group);
    }
    return groups;
}

Vector<Tab*> TabGroups::tabs_of(TabGroupId group_id) const
{
    Vector<Tab*> tabs;
    for (int index = 0; index < m_tab_widget.count(); ++index) {
        auto* tab = m_tab_widget.tab(index);
        if (tab && !tab->is_pinned() && tab->tab_group_id() == group_id)
            tabs.append(tab);
    }
    return tabs;
}

BrowserWindow* TabGroups::window() const
{
    return qobject_cast<BrowserWindow*>(m_tab_widget.window());
}

bool TabGroups::is_selected(Tab const& tab) const
{
    if (m_tab_widget.tab(m_tab_widget.current_index()) == &tab)
        return true;
    for (auto const& selected : m_selection) {
        if (selected == &tab)
            return true;
    }
    return false;
}

bool TabGroups::has_several_selected() const
{
    return selected_tabs().size() > 1;
}

Vector<Tab*> TabGroups::selected_tabs() const
{
    Vector<Tab*> tabs;
    for (auto const& selected : m_selection) {
        if (selected && m_tab_widget.index_of(selected) >= 0 && !tabs.contains_slow(selected.data()))
            tabs.append(selected.data());
    }
    if (auto* current = m_tab_widget.tab(m_tab_widget.current_index()); current && !tabs.contains_slow(current))
        tabs.prepend(current);
    return tabs;
}

void TabGroups::toggle_selected(Tab& tab)
{
    auto* current = m_tab_widget.tab(m_tab_widget.current_index());
    if (&tab == current)
        return;

    if (m_selection.is_empty() && current)
        m_selection.append(current);
    auto removed = m_selection.remove_all_matching([&](auto const& selected) { return selected == &tab; });
    if (!removed)
        m_selection.append(&tab);
    m_selection_anchor = &tab;
    m_tab_widget.tab_bar()->update();
}

void TabGroups::select_range_to(Tab& tab)
{
    auto anchor_index = m_selection_anchor ? m_tab_widget.index_of(m_selection_anchor) : -1;
    if (anchor_index < 0)
        anchor_index = m_tab_widget.current_index();
    auto tab_index = m_tab_widget.index_of(&tab);
    if (anchor_index < 0 || tab_index < 0)
        return;

    m_selection.clear();
    auto step = tab_index >= anchor_index ? 1 : -1;
    for (auto index = anchor_index;; index += step) {
        if (auto* selected = m_tab_widget.tab(index))
            m_selection.append(selected);
        if (index == tab_index)
            break;
    }
    m_tab_widget.tab_bar()->update();
}

void TabGroups::reset_selection()
{
    m_selection_anchor = nullptr;
    if (m_selection.is_empty())
        return;
    m_selection.clear();
    m_tab_widget.tab_bar()->update();
}

Vector<Tab*> TabGroups::tabs_for_menu(Tab& tab) const
{
    if (is_selected(tab) && has_several_selected())
        return selected_tabs();
    return { &tab };
}

Vector<TabGroupColor> least_used_tab_group_colors(Vector<TabGroupColor> const& used_colors)
{
    Array<size_t, ALL_TAB_GROUP_COLORS.size()> uses {};
    for (auto color : used_colors)
        ++uses[to_underlying(color)];

    auto fewest = uses[0];
    for (auto count : uses)
        fewest = min(fewest, count);

    Vector<TabGroupColor> candidates;
    for (auto color : ALL_TAB_GROUP_COLORS) {
        if (uses[to_underlying(color)] == fewest)
            candidates.append(color);
    }
    return candidates;
}

TabGroupColor TabGroups::least_used_color() const
{
    Vector<TabGroupColor> used_colors;
    for (auto const* group : groups_in_order())
        used_colors.append(group->color);
    auto candidates = least_used_tab_group_colors(used_colors);
    return candidates[get_random_uniform(candidates.size())];
}

void TabGroups::move_tabs_after(Vector<Tab*> const& tabs, int index)
{
    auto* browser_window = window();
    if (!browser_window)
        return;

    TemporaryChange arranging { m_is_arranging_tabs, true };
    for (auto* tab : tabs) {
        auto from = m_tab_widget.index_of(tab);
        if (from < 0)
            continue;
        // Taking out a tab that was before the index moves the slot after it back by one.
        auto to = from > index ? index + 1 : index;
        if (from != to)
            browser_window->move_tab(from, to);
        index = m_tab_widget.index_of(tab);
    }
}

// Moves the tabs of each group that have come apart back after the group's first tab.
void TabGroups::gather_groups()
{
    for (auto const* group : groups_in_order()) {
        auto tabs = tabs_of(group->id);
        if (tabs.size() < 2)
            continue;
        auto* first = tabs.take_first();
        move_tabs_after(tabs, m_tab_widget.index_of(first));
    }
}

static Vector<Tab*> sorted_by_index(TabWidget& tab_widget, Vector<Tab*> tabs)
{
    quick_sort(tabs, [&](auto* a, auto* b) { return tab_widget.index_of(a) < tab_widget.index_of(b); });
    return tabs;
}

void TabGroups::group_tabs(Vector<Tab*> const& tabs)
{
    Vector<Tab*> groupable;
    for (auto* tab : tabs) {
        if (!tab->is_pinned())
            groupable.append(tab);
    }
    if (groupable.is_empty())
        return;

    TabGroup new_group {
        .id = s_next_tab_group_id++,
        .name = groupable.first()->title().trimmed().left(MAXIMUM_TAB_GROUP_NAME_LENGTH),
        .color = least_used_color(),
        .collapsed = false,
    };
    auto group_id = new_group.id;
    reset_selection();
    adopt_group(AK::move(new_group), groupable);
    show_editor(group_id, JustCreated::Yes);
}

void TabGroups::add_tabs_to_group(Vector<Tab*> const& tabs, TabGroupId group_id)
{
    auto group_tabs = tabs_of(group_id);
    if (group_tabs.is_empty())
        return;

    // The tabs join the end of the group.
    Vector<Tab*> joining;
    for (auto* tab : sorted_by_index(m_tab_widget, tabs)) {
        if (!tab->is_pinned() && tab->tab_group_id() != group_id)
            joining.append(tab);
    }
    if (joining.is_empty())
        return;

    {
        TemporaryChange arranging { m_is_arranging_tabs, true };
        move_tabs_after(joining, m_tab_widget.index_of(group_tabs.last()));
        for (auto* tab : joining)
            tab->set_tab_group_id(group_id);
        gather_groups();
    }

    reset_selection();
    did_change_groups();
}

void TabGroups::remove_tabs_from_groups(Vector<Tab*> const& tabs)
{
    {
        TemporaryChange arranging { m_is_arranging_tabs, true };
        // A tab leaves its group past the group's last tab, so the rest of the group stays together.
        for (auto* tab : sorted_by_index(m_tab_widget, tabs).in_reverse()) {
            auto group_id = tab->tab_group_id();
            if (!group_id.has_value())
                continue;
            auto group_tabs = tabs_of(*group_id);
            if (!group_tabs.is_empty() && group_tabs.last() != tab)
                move_tabs_after({ tab }, m_tab_widget.index_of(group_tabs.last()));
            tab->set_tab_group_id({});
        }
    }

    reset_selection();
    did_change_groups();
}

void TabGroups::ungroup(TabGroupId group_id)
{
    for (auto* tab : tabs_of(group_id))
        tab->set_tab_group_id({});
    m_groups.remove_all_matching([&](auto const& group) { return group.id == group_id; });
    did_change_groups();
}

void TabGroups::close_group(TabGroupId group_id)
{
    auto* browser_window = window();
    if (!browser_window)
        return;

    if (!m_closing_groups.contains_slow(group_id))
        m_closing_groups.append(group_id);
    auto tabs = tabs_of(group_id);
    for (auto* tab : tabs.in_reverse()) {
        if (auto index = m_tab_widget.index_of(tab); index >= 0)
            browser_window->request_to_close_tab(index);
    }
}

void TabGroups::close_other_tabs(TabGroupId group_id)
{
    auto* browser_window = window();
    auto tabs = tabs_of(group_id);
    if (!browser_window || tabs.is_empty())
        return;

    // As with the tab menu's item, a tab that stays open becomes current first if the current tab is among those closing.
    if (auto* current = m_tab_widget.tab(m_tab_widget.current_index()); current && !current->is_pinned() && current->tab_group_id() != group_id)
        browser_window->activate_tab(m_tab_widget.index_of(tabs.first()));
    for (auto index = m_tab_widget.count() - 1; index >= 0; --index) {
        auto* tab = m_tab_widget.tab(index);
        if (tab && !tab->is_pinned() && tab->tab_group_id() != group_id)
            browser_window->request_to_close_tab(index);
    }
}

void TabGroups::reload_group(TabGroupId group_id)
{
    for (auto* tab : tabs_of(group_id)) {
        if (tab->is_loaded())
            tab->view().reload();
    }
}

void TabGroups::set_group_muted(TabGroupId group_id, bool muted)
{
    auto mute_state = muted ? Web::HTML::MuteState::Muted : Web::HTML::MuteState::Unmuted;
    for (auto* tab : tabs_of(group_id)) {
        if (tab->is_loaded() && tab->view().page_mute_state() != mute_state)
            tab->view().toggle_page_mute_state();
    }
}

void TabGroups::duplicate_group(TabGroupId group_id)
{
    auto const* group = this->group(group_id);
    auto* browser_window = window();
    if (!group || !browser_window)
        return;

    // NB: The group is copied first, because opening tabs can move the groups about in memory.
    TabGroup copy {
        .id = s_next_tab_group_id++,
        .name = group->name,
        .color = group->color,
        .collapsed = group->collapsed,
    };
    auto tabs = tabs_of(group_id);

    // Each tab's copy opens just after it, so the copies gather after the group once they are all open.
    Vector<Tab*> tab_copies;
    for (auto* tab : tabs) {
        browser_window->duplicate_tab(*tab, Web::HTML::ActivateTab::No);
        if (auto* tab_copy = m_tab_widget.tab(m_tab_widget.index_of(tab) + 1))
            tab_copies.append(tab_copy);
    }

    auto copy_id = copy.id;
    m_groups.append(AK::move(copy));
    {
        TemporaryChange arranging { m_is_arranging_tabs, true };
        for (auto* tab_copy : tab_copies)
            tab_copy->set_tab_group_id(copy_id);
        move_tabs_after(tab_copies, m_tab_widget.index_of(tabs.last()));
    }
    did_change_groups();
}

bool TabGroups::can_move_group_to_new_window(TabGroupId group_id) const
{
    auto tab_count = tabs_of(group_id).size();
    return tab_count > 0 && tab_count < static_cast<size_t>(m_tab_widget.count());
}

// NB: A moved group is copied before its tabs move, because the group goes away once its last tab leaves.
static TabGroup copy_of_moved_group(TabGroup const& group)
{
    return {
        .id = s_next_tab_group_id++,
        .name = group.name,
        .color = group.color,
        .collapsed = false,
    };
}

BrowserWindow* TabGroups::move_group_to_new_window(TabGroupId group_id, Optional<QPoint> global_position, NewWindowFollowsPointer follows_pointer)
{
    auto const* group = this->group(group_id);
    auto* browser_window = window();
    if (!group || !browser_window || !can_move_group_to_new_window(group_id))
        return nullptr;

    auto moved_group = copy_of_moved_group(*group);
    auto tabs = tabs_of(group_id);
    auto* current = m_tab_widget.tab(m_tab_widget.current_index());
    auto current_index_in_group = tabs.find_first_index(current).value_or(0);

    auto position = global_position.value_or(browser_window->mapToGlobal(QPoint(browser_window->width() / 4, browser_window->height() / 4)));
    auto detached_window_follows_pointer = follows_pointer == NewWindowFollowsPointer::Yes ? BrowserWindow::DetachedWindowFollowsPointer::Yes : BrowserWindow::DetachedWindowFollowsPointer::No;
    auto& new_window = browser_window->detach_tab_to_new_window(m_tab_widget.index_of(tabs.first()), position, detached_window_follows_pointer);
    for (size_t i = 1; i < tabs.size(); ++i)
        browser_window->move_tab_to_window(m_tab_widget.index_of(tabs[i]), new_window, new_window.tab_count());

    new_window.tab_widget().tab_groups().adopt_group(AK::move(moved_group), tabs);
    new_window.activate_tab(static_cast<int>(current_index_in_group));
    return &new_window;
}

void TabGroups::move_group_to_window(TabGroupId group_id, BrowserWindow& target_window, int target_index)
{
    auto const* group = this->group(group_id);
    auto* browser_window = window();
    if (!group || !browser_window || &target_window == browser_window || browser_window->is_private() != target_window.is_private())
        return;

    auto moved_group = copy_of_moved_group(*group);
    auto tabs = tabs_of(group_id);
    auto* current = m_tab_widget.tab(m_tab_widget.current_index());
    auto* current_in_group = tabs.contains_slow(current) ? current : tabs.first();

    // NB: Moving the window's last tab away closes the window, so nothing of this window is used once the tabs move.
    for (size_t i = 0; i < tabs.size(); ++i)
        browser_window->move_tab_to_window(m_tab_widget.index_of(tabs[i]), target_window, target_index + static_cast<int>(i));

    target_window.tab_widget().tab_groups().adopt_group(AK::move(moved_group), tabs);
    target_window.activate_tab(target_window.tab_index(current_in_group));
}

void TabGroups::adopt_group(TabGroup group, Vector<Tab*> const& tabs)
{
    if (tabs.is_empty())
        return;

    auto group_id = group.id;
    m_groups.append(AK::move(group));
    auto ordered = sorted_by_index(m_tab_widget, tabs);
    {
        TemporaryChange arranging { m_is_arranging_tabs, true };
        for (auto* tab : ordered)
            tab->set_tab_group_id(group_id);
        auto* first = ordered.take_first();
        move_tabs_after(ordered, m_tab_widget.index_of(first));
        gather_groups();
    }
    did_change_groups();
}

void TabGroups::set_collapsed(TabGroupId group_id, bool collapsed)
{
    auto* group = mutable_group(group_id);
    auto* browser_window = window();
    if (!group || !browser_window || group->collapsed == collapsed)
        return;

    // The current tab never hides in a collapsed group, so another tab takes its place: the first after the group, or
    // the last before it, or a new tab.
    if (collapsed) {
        auto tabs = tabs_of(group_id);
        auto* current = m_tab_widget.tab(m_tab_widget.current_index());
        if (current && tabs.contains_slow(current)) {
            if (auto replacement = shown_tab_index_beside(shown_tabs(), m_tab_widget.index_of(tabs.first()), m_tab_widget.index_of(tabs.last())); replacement.has_value())
                browser_window->activate_tab(*replacement);
            else
                browser_window->new_tab_from_url(Application::settings().new_tab_page_url(), Web::HTML::ActivateTab::Yes, BrowserWindow::TabLocation::end());
        }
    }

    // NB: Activating another tab may have expanded a group, so the group is looked up again.
    if (auto* changed_group = mutable_group(group_id)) {
        changed_group->collapsed = collapsed;
        // In the horizontal strip, the group's tabs shrink into its chip, or grow out of it.
        if (auto* tab_bar = m_tab_widget.tab_bar())
            tab_bar->animate_next_layout_change();
        did_change_groups();
    }
}

void TabGroups::open_new_tab_in_group(TabGroupId group_id)
{
    auto* browser_window = window();
    auto tabs = tabs_of(group_id);
    if (!browser_window || tabs.is_empty())
        return;

    if (auto* group = mutable_group(group_id))
        group->collapsed = false;
    auto& tab = browser_window->new_tab_from_url(Application::settings().new_tab_page_url(), Web::HTML::ActivateTab::Yes, BrowserWindow::TabLocation::after_tab(*tabs.last()));
    tab.set_tab_group_id(group_id);
    did_change_groups();
}

void TabGroups::rename_group(TabGroupId group_id, QString const& name)
{
    auto short_name = name.left(MAXIMUM_TAB_GROUP_NAME_LENGTH);
    if (auto* group = mutable_group(group_id); group && group->name != short_name) {
        group->name = short_name;
        did_change_groups();
    }
}

void TabGroups::recolor_group(TabGroupId group_id, TabGroupColor color)
{
    if (auto* group = mutable_group(group_id); group && group->color != color) {
        group->color = color;
        did_change_groups();
    }
}

void TabGroups::show_editor(TabGroupId group_id)
{
    show_editor(group_id, JustCreated::No);
}

void TabGroups::show_editor(TabGroupId group_id, JustCreated just_created)
{
    auto const* group = this->group(group_id);
    auto* browser_window = window();
    if (!group || !browser_window)
        return;

    if (!m_editor) {
        m_editor = new TabGroupPopover(browser_window);
        m_editor->on_name_change = [this](TabGroupId id, QString const& name) { rename_group(id, name); };
        m_editor->on_color_change = [this](TabGroupId id, TabGroupColor color) { recolor_group(id, color); };
        m_editor->on_ungroup = [this](TabGroupId id) { ungroup(id); };
    }
    m_editor->update_chrome_style(m_tab_widget.palette());
    m_editor->set_group(*group, just_created == JustCreated::Yes ? TabGroupPopover::JustCreated::Yes : TabGroupPopover::JustCreated::No);

    auto& tab_bar = *m_tab_widget.tab_bar();
    auto header = tab_bar.group_header_rect(group_id);
    Optional<QRect> anchor_rect;
    if (!header.isEmpty())
        anchor_rect = header;
    move_popover_below(*m_editor, tab_bar, PopoverAlignment::Leading, anchor_rect);
    m_editor->show();
    move_popover_below(*m_editor, tab_bar, PopoverAlignment::Leading, anchor_rect);
}

static QIcon tab_group_icon(TabGroupColor color, bool dark)
{
    QPixmap pixmap(32, 32);
    pixmap.setDevicePixelRatio(2);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(tab_group_color(color, dark));
    painter.drawEllipse(QRectF(3, 3, 10, 10));
    return QIcon(pixmap);
}

void TabGroups::show_menu(TabGroupId group_id, QPoint global_position)
{
    auto const* group = this->group(group_id);
    if (!group)
        return;

    auto tabs = tabs_of(group_id);
    // A tab that has not loaded has no page to reload or mute yet.
    auto any_loaded = any_of(tabs, [](auto* tab) { return tab->is_loaded(); });
    auto all_muted = any_loaded && all_of(tabs, [](auto* tab) { return !tab->is_loaded() || tab->view().page_mute_state() == Web::HTML::MuteState::Muted; });
    auto has_other_tabs = any_of(tabs_in_order(), [&](auto* tab) { return !tab->is_pinned() && tab->tab_group_id() != group_id; });

    auto* menu = new QMenu("Tab group", window());
    QObject::connect(menu->addAction("&Edit Group…"), &QAction::triggered, this, [this, group_id] { show_editor(group_id); });
    auto* color_menu = menu->addMenu("Co&lor");
    auto dark = Theme::is_dark(m_tab_widget);
    for (auto color : ALL_TAB_GROUP_COLORS) {
        auto* action = color_menu->addAction(tab_group_icon(color, dark), qstring_from_ak_string(tab_group_color_name(color)));
        action->setCheckable(true);
        action->setChecked(color == group->color);
        QObject::connect(action, &QAction::triggered, this, [this, group_id, color] { recolor_group(group_id, color); });
    }
    menu->addSeparator();

    QObject::connect(menu->addAction("&New Tab in Group"), &QAction::triggered, this, [this, group_id] { open_new_tab_in_group(group_id); });
    auto* reload_action = menu->addAction("&Reload Group");
    reload_action->setEnabled(any_loaded);
    QObject::connect(reload_action, &QAction::triggered, this, [this, group_id] { reload_group(group_id); });
    QObject::connect(menu->addAction("&Duplicate Group"), &QAction::triggered, this, [this, group_id] { duplicate_group(group_id); });
    auto* mute_action = menu->addAction(all_muted ? "Un&mute Group" : "&Mute Group");
    mute_action->setEnabled(any_loaded);
    QObject::connect(mute_action, &QAction::triggered, this, [this, group_id, all_muted] { set_group_muted(group_id, !all_muted); });
    auto collapsed = group->collapsed;
    QObject::connect(menu->addAction(collapsed ? "E&xpand Group" : "Colla&pse Group"), &QAction::triggered, this, [this, group_id, collapsed] { set_collapsed(group_id, !collapsed); });
    auto* move_action = menu->addAction("Move Group to New &Window");
    move_action->setEnabled(can_move_group_to_new_window(group_id));
    QObject::connect(move_action, &QAction::triggered, this, [this, group_id] { move_group_to_new_window(group_id); });
    menu->addSeparator();

    QObject::connect(menu->addAction("&Ungroup"), &QAction::triggered, this, [this, group_id] { ungroup(group_id); });
    auto* close_others_action = menu->addAction("Cl&ose Other Tabs");
    close_others_action->setEnabled(has_other_tabs);
    QObject::connect(close_others_action, &QAction::triggered, this, [this, group_id] { close_other_tabs(group_id); });
    QObject::connect(menu->addAction("&Close Group"), &QAction::triggered, this, [this, group_id] { close_group(group_id); });
    execute_context_menu_later(m_menu, *menu, global_position);
}

bool TabGroups::show_selection_menu(Tab& tab, QPoint global_position)
{
    auto* browser_window = window();
    if (!browser_window || !is_selected(tab) || !has_several_selected())
        return false;

    // NB: The menu's items look the selected tabs up again, since tabs can close or move while it is open.
    auto selected_in_order = [this] { return sorted_by_index(m_tab_widget, selected_tabs()); };
    auto tabs = selected_in_order();
    auto any_loaded = any_of(tabs, [](auto* other) { return other->is_loaded(); });
    auto all_pinned = all_of(tabs, [](auto* other) { return other->is_pinned(); });
    auto all_muted = any_loaded && all_of(tabs, [](auto* other) { return !other->is_loaded() || other->view().page_mute_state() == Web::HTML::MuteState::Muted; });
    auto has_other_tabs = any_of(tabs_in_order(), [&](auto* other) { return !other->is_pinned() && !tabs.contains_slow(other); });

    auto* menu = new QMenu("Selected tabs", browser_window);
    add_tab_group_actions(*menu, tab);
    menu->addSeparator();

    auto* reload_action = menu->addAction("&Reload Tabs");
    reload_action->setEnabled(any_loaded);
    QObject::connect(reload_action, &QAction::triggered, this, [selected_in_order] {
        for (auto* other : selected_in_order()) {
            if (other->is_loaded())
                other->view().reload();
        }
    });
    QObject::connect(menu->addAction("&Duplicate Tabs"), &QAction::triggered, this, [this, selected_in_order] {
        auto* source_window = window();
        for (auto* other : source_window ? selected_in_order() : Vector<Tab*> {})
            source_window->duplicate_tab(*other, Web::HTML::ActivateTab::No);
    });
    QObject::connect(menu->addAction(all_pinned ? "Un&pin Tabs" : "&Pin Tabs"), &QAction::triggered, this, [this, selected_in_order, all_pinned] {
        // NB: A pinned tab goes after the other pinned tabs, and an unpinned one before the other unpinned tabs, so the
        //     tabs keep their order by being pinned first to last, and unpinned last to first.
        auto* source_window = window();
        if (!source_window)
            return;
        auto ordered = selected_in_order();
        if (all_pinned) {
            for (auto* other : ordered.in_reverse())
                source_window->unpin_tab(*other);
        } else {
            for (auto* other : ordered) {
                if (!other->is_pinned())
                    source_window->pin_tab(*other);
            }
        }
    });
    auto* mute_action = menu->addAction(all_muted ? "Un&mute Tabs" : "&Mute Tabs");
    mute_action->setEnabled(any_loaded);
    QObject::connect(mute_action, &QAction::triggered, this, [selected_in_order, all_muted] {
        auto mute_state = all_muted ? Web::HTML::MuteState::Unmuted : Web::HTML::MuteState::Muted;
        for (auto* other : selected_in_order()) {
            if (other->is_loaded() && other->view().page_mute_state() != mute_state)
                other->view().toggle_page_mute_state();
        }
    });
    menu->addSeparator();

    auto* move_action = menu->addAction("Move Tabs to New &Window");
    move_action->setEnabled(tabs.size() < static_cast<size_t>(m_tab_widget.count()));
    QObject::connect(move_action, &QAction::triggered, this, [this, selected_in_order] {
        auto ordered = selected_in_order();
        auto* source_window = window();
        if (ordered.is_empty() || !source_window || ordered.size() >= static_cast<size_t>(m_tab_widget.count()))
            return;
        auto position = source_window->mapToGlobal(QPoint(source_window->width() / 4, source_window->height() / 4));
        auto& new_window = source_window->detach_tab_to_new_window(m_tab_widget.index_of(ordered.first()), position);
        for (size_t i = 1; i < ordered.size(); ++i)
            source_window->move_tab_to_window(m_tab_widget.index_of(ordered[i]), new_window, new_window.tab_count());
    });
    menu->addSeparator();

    QObject::connect(menu->addAction("&Close Tabs"), &QAction::triggered, this, [this, selected_in_order] {
        auto ordered = selected_in_order();
        auto* source_window = window();
        if (ordered.is_empty() || !source_window)
            return;
        // As with closing other tabs, a tab that stays open becomes current first, since the current tab is among those
        // closing, and choosing a tab that has not loaded loads it.
        auto first = m_tab_widget.index_of(ordered.first());
        auto last = m_tab_widget.index_of(ordered.last());
        auto stays_open = [&](int index) { return !ordered.contains_slow(m_tab_widget.tab(index)); };
        Optional<int> replacement;
        for (auto index = last + 1; index < m_tab_widget.count() && !replacement.has_value(); ++index) {
            if (stays_open(index))
                replacement = index;
        }
        for (auto index = first - 1; index >= 0 && !replacement.has_value(); --index) {
            if (stays_open(index))
                replacement = index;
        }
        if (replacement.has_value())
            source_window->activate_tab(*replacement);
        for (auto* other : ordered.in_reverse()) {
            if (auto index = m_tab_widget.index_of(other); index >= 0)
                source_window->request_to_close_tab(index);
        }
    });
    auto* close_others_action = menu->addAction("Cl&ose Other Tabs");
    close_others_action->setEnabled(has_other_tabs);
    QObject::connect(close_others_action, &QAction::triggered, this, [this, selected_in_order] {
        auto ordered = selected_in_order();
        auto* source_window = window();
        if (!source_window)
            return;
        for (auto index = m_tab_widget.count() - 1; index >= 0; --index) {
            auto* other = m_tab_widget.tab(index);
            if (other && !other->is_pinned() && !ordered.contains_slow(other))
                source_window->request_to_close_tab(index);
        }
    });

    execute_context_menu_later(m_menu, *menu, global_position);
    return true;
}

void TabGroups::did_insert_tab(int index)
{
    update_group_of_tab_at(index);
    did_change_tab_text(index);
    // NB: The groups are saved as runs of tabs by their places, which every tab put in or taken out moves.
    save_soon();
}

void TabGroups::will_remove_tab(int index)
{
    if (!has_groups() || index != m_tab_widget.current_index())
        return;

    // NB: The tab bar chooses the tab after the taken one, or else the one before it, whether or not a collapsed group
    //     hides it.
    auto next_index = index + 1 < m_tab_widget.count() ? index + 1 : index - 1;
    if (next_index < 0 || is_shown(next_index))
        return;
    if (auto replacement = shown_tab_index_beside(shown_tabs(), index, index); replacement.has_value())
        m_tab_widget.set_current_index(*replacement);
}

void TabGroups::did_remove_tab()
{
    did_change_groups();
}

void TabGroups::did_pin_tab(Tab& tab)
{
    if (!tab.tab_group_id().has_value())
        return;
    tab.set_tab_group_id({});
    did_change_groups();
}

void TabGroups::did_open_tab_from(Tab& tab, Tab const& opener)
{
    auto const* group = group_of(opener);
    auto index = m_tab_widget.index_of(&tab);
    if (!group || index < 0 || tab.is_pinned() || tab.tab_group_id() == group->id)
        return;

    // NB: A tab joins only from beside the group, so the group's tabs stay together.
    auto group_id = group->id;
    auto is_in_group = [&](int other_index) {
        auto const* other_group = group_at(other_index);
        return other_group && other_group->id == group_id;
    };
    if (!is_in_group(index - 1) && !is_in_group(index + 1))
        move_tabs_after({ &tab }, m_tab_widget.index_of(tabs_of(group_id).last()));

    tab.set_tab_group_id(group_id);
    did_change_groups();
}

void TabGroups::did_open_tab_from_view(Tab& tab, Optional<u64> source_view_id)
{
    auto* browser_window = window();
    auto* view = source_view_id.has_value() ? RemoteView::find(*source_view_id) : nullptr;
    if (!browser_window || !view)
        return;
    if (auto* opener = browser_window->tab_for_view(*view); opener && opener != &tab)
        did_open_tab_from(tab, *opener);
}

void TabGroups::did_move_tab(int, int to)
{
    save_soon();
    if (m_is_arranging_tabs)
        return;
    update_group_of_tab_at(to);
}

// A tab put between two tabs of a group joins it, and one put away from its own group leaves it, so each group's tabs
// stay together.
Vector<TabGroup const*> tab_group_choices_between(TabGroup const* before, TabGroup const* after, TabGroup const* own, bool is_only_tab_of_own)
{
    if (before && before == after)
        return { before };
    if (own && is_only_tab_of_own)
        return { own };

    Vector<TabGroup const*> choices;
    auto add = [&](TabGroup const* group) {
        if (!choices.contains_slow(group))
            choices.append(group);
    };
    add(own && (before == own || after == own) ? own : nullptr);
    if (before)
        add(before);
    if (after)
        add(after);
    add(nullptr);
    return choices;
}

Vector<int> tab_group_places(Vector<TabGroup const*> const& groups, int first_index)
{
    Vector<int> places;
    for (auto place = max(0, first_index); static_cast<size_t>(place) <= groups.size(); ++place) {
        auto const* before = place > 0 ? groups[place - 1] : nullptr;
        auto const* after = static_cast<size_t>(place) < groups.size() ? groups[place] : nullptr;
        if (!before || before != after)
            places.append(place);
    }
    return places;
}

TabGroup const* TabGroups::group_at(int index) const
{
    if (index < 0 || index >= m_tab_widget.count())
        return nullptr;
    auto* tab = m_tab_widget.tab(index);
    return tab ? group_of(*tab) : nullptr;
}

void TabGroups::update_group_of_tab_at(int index)
{
    auto* tab = m_tab_widget.tab(index);
    if (!tab)
        return;

    TabGroup const* new_group = nullptr;
    if (!tab->is_pinned()) {
        auto const* own_group = group_of(*tab);
        new_group = tab_group_choices_between(group_at(index - 1), group_at(index + 1), own_group, own_group && tabs_of(own_group->id).size() == 1).first();
    }

    Optional<TabGroupId> new_group_id;
    if (new_group)
        new_group_id = new_group->id;
    if (new_group_id != tab->tab_group_id()) {
        tab->set_tab_group_id(new_group_id);
        did_change_groups();
    }
}

Vector<Tab*> TabGroups::tabs_in_order() const
{
    Vector<Tab*> tabs;
    for (int index = 0; index < m_tab_widget.count(); ++index)
        tabs.append(m_tab_widget.tab(index));
    return tabs;
}

Vector<Tab*> TabGroups::tabs_with_move(Optional<int> moved_from, int slot) const
{
    auto tabs = tabs_in_order();
    Tab* moved_tab = nullptr;
    if (moved_from.has_value() && *moved_from >= 0 && static_cast<size_t>(*moved_from) < tabs.size())
        moved_tab = tabs.take(*moved_from);
    tabs.insert(clamp(slot, 0, static_cast<int>(tabs.size())), moved_tab);
    return tabs;
}

Vector<Tab*> TabGroups::tabs_with_group_at(TabGroupId group_id, int place) const
{
    auto const* moved_group = group(group_id);
    Vector<Tab*> others;
    Vector<Tab*> group_tabs;
    for (auto* tab : tabs_in_order()) {
        if (moved_group && tab && group_of(*tab) == moved_group)
            group_tabs.append(tab);
        else
            others.append(tab);
    }
    auto index = static_cast<size_t>(clamp(place, 0, static_cast<int>(others.size())));
    for (auto* tab : group_tabs)
        others.insert(index++, tab);
    return others;
}

TabGroup const* TabGroups::shown_group_at(int index) const
{
    auto const* tab_group = group_at(index);
    return tab_group ? shown_group(tab_group->id) : nullptr;
}

Vector<TabGroup const*> TabGroups::shown_groups_of(Vector<Tab*> const& tabs, int first_index) const
{
    Vector<TabGroup const*> groups;
    for (auto index = static_cast<size_t>(max(0, first_index)); index < tabs.size(); ++index) {
        auto const* group = tabs[index] ? group_of(*tabs[index]) : nullptr;
        groups.append(group ? shown_group(group->id) : nullptr);
    }
    return groups;
}

Vector<TabGroup const*> TabGroups::groups_of_tabs_from(int first_index) const
{
    return shown_groups_of(tabs_in_order(), first_index);
}

Vector<TabGroup const*> TabGroups::groups_of_tabs_from(int first_index, Optional<int> moved_from, TabDrop const& drop) const
{
    auto groups = shown_groups_of(tabs_with_move(moved_from, drop.slot), first_index);
    if (drop.slot >= first_index && static_cast<size_t>(drop.slot - first_index) < groups.size())
        groups[drop.slot - first_index] = drop.group_id.has_value() ? shown_group(*drop.group_id) : nullptr;
    return groups;
}

Vector<TabDrop> TabGroups::drops_at(Optional<int> moved_from, int slot) const
{
    auto tabs = tabs_with_move(moved_from, slot);
    slot = clamp(slot, 0, static_cast<int>(tabs.size()) - 1);
    auto* moved_tab = tabs[slot];
    if (moved_tab && moved_tab->is_pinned())
        return { TabDrop { .slot = slot, .group_id = {} } };

    auto group_in_order = [&](int index) -> TabGroup const* {
        if (index < 0 || static_cast<size_t>(index) >= tabs.size() || !tabs[index])
            return nullptr;
        return group_of(*tabs[index]);
    };
    auto const* own_group = moved_tab ? group_of(*moved_tab) : nullptr;
    auto choices = tab_group_choices_between(group_in_order(slot - 1), group_in_order(slot + 1), own_group, own_group && tabs_of(own_group->id).size() == 1);

    Vector<TabDrop> drops;
    for (auto const* choice : choices) {
        TabDrop drop { .slot = slot, .group_id = {} };
        if (choice)
            drop.group_id = choice->id;
        drops.append(drop);
    }
    return drops;
}

void TabGroups::did_drop_tab(Tab& tab, Optional<TabGroupId> group_id)
{
    auto index = m_tab_widget.index_of(&tab);
    if (index < 0 || tab.is_pinned() || tab.tab_group_id() == group_id)
        return;

    // NB: A tab joins a group only from beside it, and never leaves one from between two of its tabs, so each group's
    //     tabs stay together.
    auto const* before = group_at(index - 1);
    auto const* after = group_at(index + 1);
    if (group_id.has_value()) {
        auto const* joined_group = group(*group_id);
        if (!joined_group || (before != joined_group && after != joined_group))
            return;
    }
    if (before && before == after && (!group_id.has_value() || before->id != *group_id))
        return;

    tab.set_tab_group_id(group_id);
    did_change_groups();
}

Optional<TabGroupId> TabGroups::dragged_group_id() const
{
    if (!m_dragged_group.has_value())
        return {};
    return m_dragged_group->id;
}

void TabGroups::set_dragged_group(Optional<TabGroupId> group_id)
{
    m_dragged_group.clear();
    if (auto const* dragged = group_id.has_value() ? group(*group_id) : nullptr) {
        m_dragged_group = *dragged;
        m_dragged_group->collapsed = true;
    }
    if (auto* tab_bar = m_tab_widget.tab_bar())
        tab_bar->refresh_tab_layout();
}

TabGroup const* TabGroups::shown_group(TabGroupId group_id) const
{
    if (m_dragged_group.has_value() && m_dragged_group->id == group_id)
        return &*m_dragged_group;
    return group(group_id);
}

Vector<int> TabGroups::places_for_group(TabGroupId group_id) const
{
    auto const* moved_group = group(group_id);
    if (!moved_group)
        return {};

    Vector<TabGroup const*> groups_of_others;
    int pinned_count = 0;
    for (auto* tab : tabs_in_order()) {
        auto const* tab_group = tab ? group_of(*tab) : nullptr;
        if (tab_group == moved_group)
            continue;
        if (tab && tab->is_pinned())
            ++pinned_count;
        groups_of_others.append(tab_group);
    }
    return tab_group_places(groups_of_others, pinned_count);
}

int TabGroups::place_of_group(TabGroupId group_id) const
{
    auto tabs = tabs_of(group_id);
    return tabs.is_empty() ? 0 : m_tab_widget.index_of(tabs.first());
}

void TabGroups::move_group(TabGroupId group_id, int place)
{
    auto tabs = tabs_of(group_id);
    if (tabs.is_empty() || place == place_of_group(group_id) || !places_for_group(group_id).contains_slow(place))
        return;

    // The group's tabs go after the tab that is before the place among the other tabs.
    auto order = tabs_with_group_at(group_id, place);
    auto first = order.find_first_index(tabs.first());
    auto after_index = -1;
    if (first.has_value() && *first > 0)
        after_index = m_tab_widget.index_of(order[*first - 1]);
    move_tabs_after(tabs, after_index);
    did_change_groups();
}

void TabGroups::did_change_current_tab()
{
    // NB: Taking or moving a tab before the current one changes the current index, but not the current tab.
    auto* current = m_tab_widget.tab(m_tab_widget.current_index());
    if (current == m_current_tab)
        return;
    m_current_tab = current;
    reset_selection();

    // A tab chosen from a collapsed group, such as with the keyboard or the all-tabs list, brings its group open.
    if (!current || !current->tab_group_id().has_value())
        return;
    if (auto* group = mutable_group(*current->tab_group_id()); group && group->collapsed && !current->is_pinned()) {
        group->collapsed = false;
        did_change_groups();
        // NB: The tab bar scrolled to the tab before its group opened, while the tab had no place of its own.
        if (auto* tab_bar = m_tab_widget.tab_bar())
            tab_bar->ensure_tab_visible(m_tab_widget.current_index());
    }
}

bool TabGroups::is_shown(int index) const
{
    auto* tab = m_tab_widget.tab(index);
    if (!tab)
        return false;
    auto const* tab_group = group_of(*tab);
    return !tab_group || !tab_group->collapsed;
}

Vector<bool> TabGroups::shown_tabs() const
{
    Vector<bool> shown;
    for (int index = 0; index < m_tab_widget.count(); ++index)
        shown.append(is_shown(index));
    return shown;
}

Optional<int> shown_tab_index_beside(Vector<bool> const& shown, int first, int last)
{
    auto count = static_cast<int>(shown.size());
    for (auto index = max(0, last + 1); index < count; ++index) {
        if (shown[index])
            return index;
    }
    for (auto index = min(count, first) - 1; index >= 0; --index) {
        if (shown[index])
            return index;
    }
    return {};
}

Optional<int> first_shown_tab_index_from(Vector<bool> const& shown, int index, int step)
{
    auto count = static_cast<int>(shown.size());
    if (count == 0 || step == 0)
        return {};
    for (int offset = 0; offset < count; ++offset) {
        auto candidate = (((index + (offset * step)) % count) + count) % count;
        if (shown[candidate])
            return candidate;
    }
    return {};
}

int TabGroups::shown_tab_index_from(int index, int step) const
{
    if (!has_groups())
        return index;
    return first_shown_tab_index_from(shown_tabs(), index, step).value_or(index);
}

void TabGroups::did_change_groups()
{
    // A group whose tabs all closed or left is gone.
    m_groups.remove_all_matching([&](auto const& group) { return tabs_of(group.id).is_empty(); });
    m_closing_groups.remove_all_matching([&](auto group_id) { return !group(group_id); });

    if (auto* tab_bar = m_tab_widget.tab_bar())
        tab_bar->refresh_tab_layout();
    update_accessible_tab_names();
    m_tab_widget.update_all_tabs_entries_soon();
    save_soon();
}

// A group without a name goes by its color.
static QString tab_group_label(TabGroup const& group)
{
    if (auto name = group.name.trimmed(); !name.isEmpty())
        return name;
    return qformatted("{} group", tab_group_color_name(group.color));
}

void TabGroups::did_change_tab_text(int index)
{
    auto* tab_bar = m_tab_widget.tab_bar();
    auto* tab = m_tab_widget.tab(index);
    if (!tab_bar || !tab || index >= tab_bar->count())
        return;
    auto const* tab_group = group_of(*tab);
    tab_bar->setAccessibleTabName(index, tab_group ? qformatted("{}, in {}", tab_bar->tabText(index), tab_group_label(*tab_group)) : QString {});
}

void TabGroups::update_accessible_tab_names()
{
    for (int index = 0; index < m_tab_widget.count(); ++index)
        did_change_tab_text(index);
}

QString TabGroups::detail_for_all_tabs_list(Tab const& tab, QString const& detail) const
{
    auto const* tab_group = group_of(tab);
    if (!tab_group)
        return detail;
    if (detail.isEmpty())
        return tab_group_label(*tab_group);
    return qformatted("{} · {}", tab_group_label(*tab_group), detail);
}

void TabGroups::save_soon()
{
    if (m_save_is_pending)
        return;
    m_save_is_pending = true;
    QTimer::singleShot(0, this, [this] { save(); });
}

void TabGroups::save()
{
    m_save_is_pending = false;

    // NB: A private window's session is not saved, and its ids are not the saved windows' ids.
    auto* store = TabGroupStore::the();
    auto* browser_window = window();
    if (!store || !browser_window || browser_window->is_private() == WebView::IsPrivate::Yes)
        return;
    auto window_id = browser_window->session_window_id();
    if (!window_id.has_value())
        return;

    Vector<SavedTabGroup> saved_groups;
    auto pinned_count = browser_window->pinned_tab_count();
    for (auto const* group : groups_in_order()) {
        auto tabs = tabs_of(group->id);
        saved_groups.append({
            .name = ak_string_from_qstring(group->name),
            .color = group->color,
            .collapsed = group->collapsed,
            .first_tab_ordinal = m_tab_widget.index_of(tabs.first()) - pinned_count,
            .tab_count = static_cast<i64>(tabs.size()),
        });
    }
    if (saved_groups.is_empty() && !m_has_saved_groups)
        return;

    if (auto result = store->save(*window_id, saved_groups); result.is_error()) {
        dbgln("Unable to save the window's tab groups: {}", result.error());
        return;
    }
    m_has_saved_groups = !saved_groups.is_empty();
}

void TabGroups::restore_saved_groups(i64 saved_window_id)
{
    Vector<Tab*> unpinned_tabs;
    for (auto* tab : tabs_in_order()) {
        if (tab && !tab->is_pinned())
            unpinned_tabs.append(tab);
    }
    restore_saved_groups_of(saved_window_id, unpinned_tabs);
}

void TabGroups::restore_saved_groups(i64 saved_window_id, Vector<Tab*> const& reopened_tabs)
{
    Vector<Tab*> unpinned_tabs;
    for (auto* tab : reopened_tabs) {
        if (tab && !tab->is_pinned())
            unpinned_tabs.append(tab);
    }
    restore_saved_groups_of(saved_window_id, unpinned_tabs);
}

void TabGroups::restore_saved_groups_of(i64 saved_window_id, Vector<Tab*> const& unpinned_tabs)
{
    auto* store = TabGroupStore::the();
    auto* browser_window = window();
    if (!store || !browser_window)
        return;
    auto saved_groups = store->load(saved_window_id);
    if (saved_groups.is_error()) {
        dbgln("Unable to load the window's tab groups: {}", saved_groups.error());
        return;
    }
    if (saved_groups.value().is_empty())
        return;
    if (browser_window->session_window_id() == saved_window_id)
        m_has_saved_groups = true;

    // A run that no longer matches the tabs, such as one whose tabs were pinned, did not come back, or are no longer side
    // by side, is left out.
    for (auto const& saved_group : saved_groups.value()) {
        auto first = saved_group.first_tab_ordinal;
        auto end = first + saved_group.tab_count;
        if (saved_group.tab_count <= 0 || first < 0 || end > static_cast<i64>(unpinned_tabs.size()))
            continue;

        Vector<Tab*> tabs;
        for (auto ordinal = first; ordinal < end; ++ordinal) {
            auto* tab = unpinned_tabs[static_cast<size_t>(ordinal)];
            auto index = m_tab_widget.index_of(tab);
            if (index < 0 || tab->is_pinned() || group_of(*tab) || (!tabs.is_empty() && index != m_tab_widget.index_of(tabs.last()) + 1))
                break;
            tabs.append(tab);
        }
        if (static_cast<i64>(tabs.size()) != saved_group.tab_count)
            continue;

        TabGroup group {
            .id = s_next_tab_group_id++,
            .name = qstring_from_ak_string(saved_group.name).left(MAXIMUM_TAB_GROUP_NAME_LENGTH),
            .color = saved_group.color,
            .collapsed = saved_group.collapsed,
        };
        for (auto* tab : tabs)
            tab->set_tab_group_id(group.id);
        m_groups.append(AK::move(group));
    }

    // The current tab never hides in a collapsed group.
    if (auto* current = m_tab_widget.tab(m_tab_widget.current_index()); current && current->tab_group_id().has_value()) {
        if (auto* group = mutable_group(*current->tab_group_id()))
            group->collapsed = false;
    }
    did_change_groups();
}

struct ClosedTabOfGroup {
    SessionStore const* session { nullptr };
    SessionWindowId closed_unit_id { 0 };
    TabGroups::ClosingTab closing_tab;
};

static constexpr size_t MAXIMUM_CLOSED_TABS_OF_GROUPS = 500;
static Vector<ClosedTabOfGroup> s_closed_tabs_of_groups;
// While a group closed as a whole reopens, the tabs that its other closed tabs bring back.
static Optional<Vector<Tab*>> s_reopened_tabs_of_group;

Optional<TabGroups::ClosingTab> TabGroups::will_close_tab(Tab const& tab) const
{
    // NB: A private window's session store goes away with its private session, and its ids are used again after.
    auto const* tab_group = group_of(tab);
    auto* browser_window = window();
    if (!tab_group || !browser_window || browser_window->is_private() == WebView::IsPrivate::Yes)
        return {};

    Optional<SessionWindowId> previous_closed_unit_id;
    if (auto units = browser_window->session().recently_closed_units(1); !units.is_empty())
        previous_closed_unit_id = units.first().id;
    return ClosingTab {
        .group = *tab_group,
        .window = browser_window,
        .closes_with_group = m_closing_groups.contains_slow(tab_group->id),
        .previous_closed_unit_id = previous_closed_unit_id,
    };
}

void TabGroups::did_close_tab(ClosingTab closing_tab)
{
    if (!closing_tab.window)
        return;

    // A tab closed without being kept for reopening leaves no closed unit of its own.
    auto& session = closing_tab.window->session();
    auto units = session.recently_closed_units(1);
    if (units.is_empty() || (closing_tab.previous_closed_unit_id.has_value() && *closing_tab.previous_closed_unit_id == units.first().id))
        return;

    if (s_closed_tabs_of_groups.size() >= MAXIMUM_CLOSED_TABS_OF_GROUPS)
        s_closed_tabs_of_groups.remove(0);
    s_closed_tabs_of_groups.append({ &session, units.first().id, AK::move(closing_tab) });
}

void TabGroups::did_reopen_closed_tab(SessionStore const& session, SessionWindowId closed_unit_id, Vector<Tab*> const& tabs)
{
    auto record_index = s_closed_tabs_of_groups.find_first_index_if([&](auto const& record) {
        return record.session == &session && record.closed_unit_id == closed_unit_id;
    });
    if (!record_index.has_value())
        return;
    auto record = s_closed_tabs_of_groups.take(*record_index);
    if (tabs.size() != 1)
        return;
    auto* tab = tabs.first();
    if (s_reopened_tabs_of_group.has_value()) {
        s_reopened_tabs_of_group->append(tab);
        return;
    }

    auto* browser_window = as_if<BrowserWindow>(tab->window());
    if (!browser_window || tab->is_pinned())
        return;
    auto& groups = browser_window->tab_widget().tab_groups();
    auto const& closed_group = record.closing_tab.group;
    TabGroup reopened_group {
        .id = s_next_tab_group_id++,
        .name = closed_group.name,
        .color = closed_group.color,
        .collapsed = false,
    };

    // A tab closed on its own goes back into its group, or brings its group back if the group has gone since.
    if (!record.closing_tab.closes_with_group) {
        if (record.closing_tab.window != browser_window || !groups.group(closed_group.id)) {
            groups.adopt_group(AK::move(reopened_group), { tab });
            return;
        }
        // Back in its place at the edge of its group, the tab joins it there, and anywhere else at its end.
        groups.did_drop_tab(*tab, closed_group.id);
        if (tab->tab_group_id() != closed_group.id)
            groups.add_tabs_to_group({ tab }, closed_group.id);
        return;
    }

    // NB: The group's tabs closed from its last to its first, so its other tabs that are still closed reopen most recently
    //     closed first, each at its place after the one before.
    Vector<SessionWindowId> other_closed_unit_ids;
    for (auto const& unit : session.recently_closed_units(NumericLimits<size_t>::max())) {
        auto is_other_tab_of_group = any_of(s_closed_tabs_of_groups, [&](auto const& other) {
            return other.session == &session && other.closed_unit_id == unit.id && other.closing_tab.closes_with_group && other.closing_tab.group.id == closed_group.id;
        });
        if (is_other_tab_of_group)
            other_closed_unit_ids.append(unit.id);
    }

    s_reopened_tabs_of_group = Vector<Tab*> {};
    for (auto unit_id : other_closed_unit_ids)
        Application::the().reopen_recently_closed_tab(browser_window, unit_id);
    auto other_tabs = s_reopened_tabs_of_group.release_value();

    Vector<Tab*> group_tabs { tab };
    for (auto* other_tab : other_tabs) {
        if (other_tab->window() == browser_window && !other_tab->is_pinned())
            group_tabs.append(other_tab);
    }
    groups.adopt_group(AK::move(reopened_group), group_tabs);
    if (auto index = browser_window->tab_index(tab); index >= 0)
        browser_window->activate_tab(index);
}

static QString tab_group_menu_name(TabGroup const& group, Vector<Tab*> const& tabs)
{
    if (auto name = group.name.trimmed(); !name.isEmpty())
        return name;
    // A group without a name goes by its first tab's title.
    if (!tabs.is_empty())
        return tabs.first()->title();
    return qstring_from_ak_string(tab_group_color_name(group.color));
}

// NB: A tab can move to another window, so its window's groups are looked up each time.
static TabGroups* tab_groups_of(Tab& tab)
{
    auto* browser_window = as_if<BrowserWindow>(tab.window());
    return browser_window ? &browser_window->tab_widget().tab_groups() : nullptr;
}

void add_tab_group_actions(QMenu& menu, Tab& tab)
{
    auto* separator = menu.addSeparator();
    auto* new_group_action = menu.addAction("Add Tab to &New Group");
    auto* group_menu = new QMenu("Add Tab to &Group", &menu);
    auto* group_menu_action = menu.addMenu(group_menu);
    auto* remove_action = menu.addAction("Remo&ve from Group");

    QObject::connect(new_group_action, &QAction::triggered, &tab, [&tab] {
        if (auto* groups = tab_groups_of(tab))
            groups->group_tabs(groups->tabs_for_menu(tab));
    });
    QObject::connect(remove_action, &QAction::triggered, &tab, [&tab] {
        if (auto* groups = tab_groups_of(tab))
            groups->remove_tabs_from_groups(groups->tabs_for_menu(tab));
    });

    QObject::connect(&menu, &QMenu::aboutToShow, &tab, [&tab, separator, new_group_action, group_menu, group_menu_action, remove_action] {
        auto* groups = tab_groups_of(tab);
        auto tabs = groups ? groups->tabs_for_menu(tab) : Vector<Tab*> {};
        auto several = tabs.size() > 1;

        // Pinned tabs stay out of groups.
        auto any_groupable = any_of(tabs, [](auto* other) { return !other->is_pinned(); });
        auto any_grouped = any_of(tabs, [&](auto* other) { return groups->group_of(*other) != nullptr; });
        separator->setVisible(any_groupable);
        new_group_action->setVisible(any_groupable);
        new_group_action->setText(several ? "Add Tabs to &New Group" : "Add Tab to &New Group");
        remove_action->setVisible(any_grouped);
        remove_action->setText(several ? "Remo&ve Tabs from Groups" : "Remo&ve from Group");

        group_menu->clear();
        group_menu->setTitle(several ? "Add Tabs to &Group" : "Add Tab to &Group");
        if (groups) {
            auto dark = Theme::is_dark(tab);
            for (auto const* group : groups->groups_in_order()) {
                // A group that already holds every tab is no place to move them.
                if (all_of(tabs, [&](auto* other) { return other->tab_group_id() == group->id; }))
                    continue;
                auto group_id = group->id;
                auto* action = group_menu->addAction(tab_group_icon(group->color, dark), tab_group_menu_name(*group, groups->tabs_of(group_id)));
                QObject::connect(action, &QAction::triggered, &tab, [&tab, group_id] {
                    if (auto* target_groups = tab_groups_of(tab))
                        target_groups->add_tabs_to_group(target_groups->tabs_for_menu(tab), group_id);
                });
            }
        }
        group_menu_action->setVisible(any_groupable && !group_menu->isEmpty());
    });
}

}
