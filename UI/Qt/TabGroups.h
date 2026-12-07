/*
 * Copyright (c) 2026, Scott McMullan
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/Array.h>
#include <AK/Function.h>
#include <AK/Optional.h>
#include <AK/StringView.h>
#include <AK/Types.h>
#include <AK/Vector.h>
#include <AK/kmalloc.h>

#include <QColor>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QString>
#include <UI/Qt/SessionStore.h>
#include <UI/Qt/TabGroupId.h>

class QMenu;
class QPainter;
class QPalette;

namespace Ladybird {

class BrowserWindow;
class Tab;
class TabGroupPopover;
class TabWidget;

// A name is kept short enough to fit the space the session database gives it.
static constexpr int MAXIMUM_TAB_GROUP_NAME_LENGTH = 256;

enum class TabGroupColor : u8 {
    Gray,
    Blue,
    Red,
    Yellow,
    Green,
    Pink,
    Purple,
    Cyan,
    Orange,
};

static constexpr Array ALL_TAB_GROUP_COLORS {
    TabGroupColor::Gray,
    TabGroupColor::Blue,
    TabGroupColor::Red,
    TabGroupColor::Yellow,
    TabGroupColor::Green,
    TabGroupColor::Pink,
    TabGroupColor::Purple,
    TabGroupColor::Cyan,
    TabGroupColor::Orange,
};

StringView tab_group_color_name(TabGroupColor);

// Deep colors on the light chrome, and lighter ones on the dark chrome, so a group's line stays clear on either.
QColor tab_group_color(TabGroupColor, bool dark);

// The color of the text and glyphs drawn on a group's color.
QColor tab_group_ink(TabGroupColor, bool dark);

// A group of adjacent unpinned tabs in a window, shown under a header with its name and color.
struct TabGroup {
    TabGroupId id { 0 };
    QString name;
    TabGroupColor color { TabGroupColor::Gray };
    bool collapsed { false };
};

// Where the unpinned tabs' rows sit in vertical tabs, from the top of the first unpinned row. A group's header has a row
// of its own before the group's first tab, and the tabs of a collapsed group have none.
class VerticalTabRows {
public:
    struct Header {
        TabGroupId group_id { 0 };
        int top { 0 };
        // Where the group's last row ends: its last tab's, or the header's own while the group is collapsed.
        int bottom { 0 };
    };

    static VerticalTabRows uniform(int first_index, int tab_count, int row_height);
    // Lays out the tabs from the first index on, given the group of each of them in order.
    static VerticalTabRows lay_out(int first_index, Vector<TabGroup const*> const& groups, int row_height);

    // The row of a tab that shows, or of one more tab after the last.
    Optional<int> tab_top(int index) const;
    int height() const { return m_height; }
    Optional<int> tab_index_at(int y) const;
    Optional<TabGroupId> header_at(int y) const;
    Vector<Header> const& headers() const { return m_headers; }
    Optional<Header> header(TabGroupId) const;

private:
    int m_first_index { 0 };
    int m_row_height { 0 };
    int m_height { 0 };
    // Without groups, every tab has a row of the same height, so no row needs keeping.
    bool m_is_uniform { false };
    Vector<Optional<int>> m_tab_tops;
    Vector<Header> m_headers;
};

// Where the unpinned tabs sit along the horizontal strip, from where the first unpinned tab starts, given the width of
// each tab and its group in order. A group's chip comes just before its first tab, and the tabs of a collapsed group
// have no width.
class HorizontalTabPlaces {
public:
    struct Chip {
        TabGroupId group_id { 0 };
        qreal left { 0 };
        qreal width { 0 };
        // Where the group's last tab ends, or the chip itself while the group is collapsed.
        qreal right { 0 };
    };

    static HorizontalTabPlaces lay_out(Vector<TabGroup const*> const& groups, Vector<qreal> const& tab_widths, Function<qreal(TabGroup const&)> const& chip_width);

    size_t tab_count() const { return m_tab_lefts.size(); }
    qreal tab_left(size_t position) const { return m_tab_lefts[position]; }
    qreal tab_width(size_t position) const { return m_tab_widths[position]; }
    qreal width() const { return m_width; }
    Vector<Chip> const& chips() const { return m_chips; }
    Optional<Chip> chip(TabGroupId) const;

private:
    Vector<qreal> m_tab_lefts;
    Vector<qreal> m_tab_widths;
    Vector<Chip> m_chips;
    qreal m_width { 0 };
};

// How far a group's header and the end of its last tab move while tabs make way for a dragged tab: down in vertical
// tabs, and to the right in the horizontal strip.
struct TabGroupHeaderShift {
    TabGroupId group_id { 0 };
    qreal start_offset { 0 };
    qreal end_offset { 0 };
};

// Where a dragged tab lands: the index it ends up at, and the group it is in there.
struct TabDrop {
    int slot { 0 };
    Optional<TabGroupId> group_id;

    bool operator==(TabDrop const&) const = default;
};

// The groups a tab put between two others can be in. Between two tabs of a group, it is in that group. Otherwise it can
// be in the group before it, the group after it, or none, though the only tab of a group takes the group along. The
// first is the group that a tab moved there without a choice is in.
Vector<TabGroup const*> tab_group_choices_between(TabGroup const* before, TabGroup const* after, TabGroup const* own, bool is_only_tab_of_own);

// The places among tabs, given the group of each, where a group's tabs can go without splitting another group. Each
// place is the index that the group's first tab would have, from the first index on.
Vector<int> tab_group_places(Vector<TabGroup const*> const& groups, int first_index);

// The colors that the given groups use least, any of which suits a new group.
Vector<TabGroupColor> least_used_tab_group_colors(Vector<TabGroupColor> const& used_colors);

// Given whether each tab shows, rather than hiding in a collapsed group: the first tab that shows from an index on in
// the given direction, wrapping around.
Optional<int> first_shown_tab_index_from(Vector<bool> const& shown, int index, int step);
// The first tab that shows after a range of indices, or else the last one before it.
Optional<int> shown_tab_index_beside(Vector<bool> const& shown, int first, int last);

// Paints a group's header: the rail's narrow row, the sidebar's row with the group's name and a disclosure chevron, or
// the horizontal strip's chip with the group's name. The name and chevron fade by the given opacity, as tab titles do.
enum class TabGroupHeaderStyle : u8 {
    Rail,
    Row,
    Chip,
};
void paint_tab_group_header(QPainter&, QPalette const&, QRect const& row, TabGroup const&, TabGroupHeaderStyle, qreal text_opacity = 1);
// Paints the line beside the rows of a group's tabs, below its header.
void paint_tab_group_line(QPainter&, QPalette const&, QRect const& rows, TabGroup const&);
// The width that a group's chip takes in the horizontal strip, with the room around it.
int tab_group_chip_width(TabGroup const&);
// Paints the line under a group's chip and tabs in the horizontal strip, from the start of the chip to the given end.
void paint_tab_group_underline(QPainter&, QPalette const&, QRect const& chip, qreal end, qreal bottom, TabGroup const&);

// The tab groups of a window, and the tabs selected in it.
// NB: Group membership lives on each tab, so a tab keeps it through a crash or a discard. A tab whose group is not one
//     of its window's groups, such as one dragged in from another window, is in no group.
class TabGroups final : public QObject {
public:
    AK_ALLOC_WITH_KMALLOC;

    explicit TabGroups(TabWidget&);

    TabGroup const* group(TabGroupId) const;
    TabGroup const* group_of(Tab const&) const;
    // The groups that have tabs, in the order of their tabs.
    Vector<TabGroup const*> groups_in_order() const;
    bool has_groups() const { return !m_groups.is_empty(); }
    Vector<Tab*> tabs_of(TabGroupId) const;

    // The tabs in order, with a tab moved from an index to a slot. A tab from elsewhere, when there is none to move, is a
    // null tab at the slot.
    Vector<Tab*> tabs_with_move(Optional<int> moved_from, int slot) const;
    // The tabs in order, with a group's tabs moved to a place.
    Vector<Tab*> tabs_with_group_at(TabGroupId, int place) const;
    // The group of the tab at an index, as the tab bar shows it.
    TabGroup const* shown_group_at(int index) const;
    // The group of each of the tabs from the first index on, as the tab bar shows them.
    Vector<TabGroup const*> shown_groups_of(Vector<Tab*> const&, int first_index) const;
    Vector<TabGroup const*> groups_of_tabs_from(int first_index) const;
    // As a tab moved from an index, or a tab from elsewhere when there is none, would leave them by landing as dropped.
    Vector<TabGroup const*> groups_of_tabs_from(int first_index, Optional<int> moved_from, TabDrop const&) const;
    // Where a tab moved from an index, or a tab from elsewhere when there is none, can land at a slot. The first is
    // where a tab moved there without a choice lands.
    Vector<TabDrop> drops_at(Optional<int> moved_from, int slot) const;
    // A dropped tab joins the group it was dropped in, or leaves its own.
    void did_drop_tab(Tab&, Optional<TabGroupId>);

    // A group is dragged by its header, and shows collapsed until it is dropped, without its tabs being hidden.
    Optional<TabGroupId> dragged_group_id() const;
    void set_dragged_group(Optional<TabGroupId>);
    TabGroup const* shown_group(TabGroupId) const;
    // The places a group can move to, as the index its first tab would have.
    Vector<int> places_for_group(TabGroupId) const;
    int place_of_group(TabGroupId) const;
    void move_group(TabGroupId, int place);

    // The current tab is always selected. Other tabs join it with Cmd+click, or Shift+click from the tab last
    // Cmd+clicked or else the current tab.
    bool is_selected(Tab const&) const;
    bool has_several_selected() const;
    // The selected tabs, in the order they were selected, starting with the one that was current then.
    Vector<Tab*> selected_tabs() const;
    void toggle_selected(Tab&);
    void select_range_to(Tab&);
    void reset_selection();
    // A tab's menu acts on the selected tabs when it is one of them, and on the tab alone otherwise.
    Vector<Tab*> tabs_for_menu(Tab&) const;
    // A tab among several selected ones opens a menu of their own, which acts on all of them. Returns whether it did.
    bool show_selection_menu(Tab&, QPoint global_position);

    // The group is named after the first of the tabs, and given a color that the window's other groups use least.
    void group_tabs(Vector<Tab*> const&);
    void add_tabs_to_group(Vector<Tab*> const&, TabGroupId);
    void remove_tabs_from_groups(Vector<Tab*> const&);
    void ungroup(TabGroupId);
    void close_group(TabGroupId);
    // Closes the window's tabs outside the group, apart from the pinned ones.
    void close_other_tabs(TabGroupId);
    void reload_group(TabGroupId);
    void set_group_muted(TabGroupId, bool);
    // The copy follows the group, with the same name and color.
    void duplicate_group(TabGroupId);
    // A group that holds every tab of its window has nowhere to move from.
    bool can_move_group_to_new_window(TabGroupId) const;
    enum class NewWindowFollowsPointer : u8 {
        No,
        Yes,
    };
    // The group's tabs move to a new window, or another window at an index, as a group of the same name and color.
    BrowserWindow* move_group_to_new_window(TabGroupId, Optional<QPoint> global_position = {}, NewWindowFollowsPointer = NewWindowFollowsPointer::No);
    void move_group_to_window(TabGroupId, BrowserWindow&, int index);
    void set_collapsed(TabGroupId, bool);
    void open_new_tab_in_group(TabGroupId);
    void rename_group(TabGroupId, QString const&);
    void recolor_group(TabGroupId, TabGroupColor);

    void show_editor(TabGroupId);
    void show_menu(TabGroupId, QPoint global_position);

    // Brings back the groups saved for a window, once its tabs are back: every unpinned tab of the window at the start of
    // a session, or the unpinned ones among the tabs of a reopened window.
    void restore_saved_groups(i64 saved_window_id);
    void restore_saved_groups(i64 saved_window_id, Vector<Tab*> const& reopened_tabs);

    // The tab at an index, or the nearest after it in the given direction, wrapping around, that a collapsed group does
    // not hide. With none, the index itself.
    int shown_tab_index_from(int index, int step) const;

    // A closed tab of a group is kept with its group, so that reopening it brings it back in the group. Reopening a tab
    // of a group closed as a whole reopens the group's other closed tabs too.
    struct ClosingTab {
        TabGroup group;
        QPointer<BrowserWindow> window;
        bool closes_with_group { false };
        Optional<SessionWindowId> previous_closed_unit_id;
    };
    Optional<ClosingTab> will_close_tab(Tab const&) const;
    static void did_close_tab(ClosingTab);
    static void did_reopen_closed_tab(SessionStore const&, SessionWindowId closed_unit_id, Vector<Tab*> const& tabs);

    void did_insert_tab(int index);
    // The current tab, when it is taken, gives its place to a tab that a collapsed group does not hide.
    void will_remove_tab(int index);
    void did_remove_tab();
    // Pinned tabs stay out of groups.
    void did_pin_tab(Tab&);
    // A tab opened from a tab in a group, such as by a link or the tab's menu, joins the group, at its end if it opened
    // away from it.
    void did_open_tab_from(Tab& tab, Tab const& opener);
    void did_open_tab_from_view(Tab& tab, Optional<u64> source_view_id);
    // A grouped tab's name for assistive technology says its group, as its entry in the all-tabs list does.
    void did_change_tab_text(int index);
    QString detail_for_all_tabs_list(Tab const&, QString const& detail) const;

private:
    enum class JustCreated : u8 {
        No,
        Yes,
    };

    TabGroup* mutable_group(TabGroupId);
    TabGroup const* group_at(int index) const;
    Vector<Tab*> tabs_in_order() const;
    BrowserWindow* window() const;
    TabGroupColor least_used_color() const;
    bool is_shown(int index) const;
    Vector<bool> shown_tabs() const;
    void move_tabs_after(Vector<Tab*> const&, int index);
    void gather_groups();
    // The tabs gather after the first of them, as a group of the given name and color.
    void adopt_group(TabGroup, Vector<Tab*> const&);
    // A saved group's tabs are a run of the given unpinned tabs, by their places among them.
    void restore_saved_groups_of(i64 saved_window_id, Vector<Tab*> const& unpinned_tabs);
    void update_accessible_tab_names();
    void show_editor(TabGroupId, JustCreated);
    void did_move_tab(int from, int to);
    void update_group_of_tab_at(int index);
    void did_change_current_tab();
    void did_change_groups();
    void save_soon();
    void save();

    TabWidget& m_tab_widget;
    Vector<TabGroup> m_groups;
    Vector<QPointer<Tab>> m_selection;
    QPointer<Tab> m_selection_anchor;
    QPointer<Tab> m_current_tab;
    QPointer<TabGroupPopover> m_editor;
    QPointer<QMenu> m_menu;
    // The groups closed as a whole whose tabs have not all closed yet.
    Vector<TabGroupId> m_closing_groups;
    // The group being dragged, collapsed.
    Optional<TabGroup> m_dragged_group;
    // While the groups move tabs themselves, a moved tab keeps the group it was given.
    bool m_is_arranging_tabs { false };
    bool m_save_is_pending { false };
    // Whether the window's groups are saved, so that saving none clears them.
    bool m_has_saved_groups { false };
};

// Adds the tab menu's group items: a new group for the tab, an existing group, and leaving its group.
void add_tab_group_actions(QMenu&, Tab&);

}
