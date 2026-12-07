/*
 * Copyright (c) 2026, Scott McMullan
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <LibDatabase/Database.h>
#include <LibTest/TestCase.h>
#include <UI/Qt/SessionStore.h>
#include <UI/Qt/TabGroupStore.h>
#include <UI/Qt/TabGroups.h>

using namespace Ladybird;

static constexpr int ROW_HEIGHT = 31;

TEST_CASE(rows_without_groups_are_uniform)
{
    auto rows = VerticalTabRows::uniform(2, 5, ROW_HEIGHT);

    EXPECT_EQ(rows.height(), 3 * ROW_HEIGHT);
    EXPECT_EQ(rows.tab_top(1), Optional<int> {});
    EXPECT_EQ(rows.tab_top(2), Optional<int> { 0 });
    EXPECT_EQ(rows.tab_top(4), Optional<int> { 2 * ROW_HEIGHT });
    EXPECT_EQ(rows.tab_top(5), Optional<int> { 3 * ROW_HEIGHT });
    EXPECT_EQ(rows.tab_index_at(ROW_HEIGHT + 5), Optional<int> { 3 });
    EXPECT_EQ(rows.tab_index_at(3 * ROW_HEIGHT), Optional<int> {});
    EXPECT_EQ(rows.tab_index_at(-1), Optional<int> {});
    EXPECT_EQ(rows.header_at(0), Optional<TabGroupId> {});
    EXPECT(rows.headers().is_empty());
}

TEST_CASE(groups_have_header_rows_and_collapsed_groups_hide_their_tabs)
{
    TabGroup expanded { .id = 1, .name = "Expanded", .color = TabGroupColor::Blue, .collapsed = false };
    TabGroup collapsed { .id = 2, .name = "Collapsed", .color = TabGroupColor::Red, .collapsed = true };
    Vector<TabGroup const*> groups { nullptr, &expanded, &expanded, &collapsed, &collapsed, nullptr };

    auto rows = VerticalTabRows::lay_out(0, groups, ROW_HEIGHT);

    EXPECT_EQ(rows.tab_top(0), Optional<int> { 0 });
    EXPECT_EQ(rows.tab_top(1), Optional<int> { 2 * ROW_HEIGHT });
    EXPECT_EQ(rows.tab_top(2), Optional<int> { 3 * ROW_HEIGHT });
    EXPECT_EQ(rows.tab_top(3), Optional<int> {});
    EXPECT_EQ(rows.tab_top(4), Optional<int> {});
    EXPECT_EQ(rows.tab_top(5), Optional<int> { 5 * ROW_HEIGHT });
    EXPECT_EQ(rows.tab_top(6), Optional<int> { 6 * ROW_HEIGHT });
    EXPECT_EQ(rows.height(), 6 * ROW_HEIGHT);

    EXPECT_EQ(rows.headers().size(), 2u);
    auto expanded_header = rows.header(1);
    EXPECT(expanded_header.has_value());
    EXPECT_EQ(expanded_header->top, ROW_HEIGHT);
    EXPECT_EQ(expanded_header->bottom, 4 * ROW_HEIGHT);
    auto collapsed_header = rows.header(2);
    EXPECT(collapsed_header.has_value());
    EXPECT_EQ(collapsed_header->top, 4 * ROW_HEIGHT);
    EXPECT_EQ(collapsed_header->bottom, 5 * ROW_HEIGHT);

    EXPECT_EQ(rows.header_at(ROW_HEIGHT + 1), Optional<TabGroupId> { 1 });
    EXPECT_EQ(rows.header_at((4 * ROW_HEIGHT) + 1), Optional<TabGroupId> { 2 });
    EXPECT_EQ(rows.header_at((2 * ROW_HEIGHT) + 1), Optional<TabGroupId> {});
    EXPECT_EQ(rows.tab_index_at(ROW_HEIGHT + 1), Optional<int> {});
    EXPECT_EQ(rows.tab_index_at((2 * ROW_HEIGHT) + 1), Optional<int> { 1 });
    EXPECT_EQ(rows.tab_index_at((5 * ROW_HEIGHT) + 1), Optional<int> { 5 });
    EXPECT_EQ(rows.tab_index_at(-1), Optional<int> {});
    EXPECT_EQ(rows.tab_index_at(6 * ROW_HEIGHT), Optional<int> {});
    EXPECT_EQ(rows.header_at(-1), Optional<TabGroupId> {});
    EXPECT_EQ(rows.header_at(6 * ROW_HEIGHT), Optional<TabGroupId> {});
}

TEST_CASE(adjacent_groups_each_have_a_header)
{
    TabGroup first { .id = 1, .name = "First", .color = TabGroupColor::Green, .collapsed = false };
    TabGroup second { .id = 2, .name = "Second", .color = TabGroupColor::Cyan, .collapsed = false };
    Vector<TabGroup const*> groups { &first, &second };

    auto rows = VerticalTabRows::lay_out(1, groups, ROW_HEIGHT);

    EXPECT_EQ(rows.tab_top(0), Optional<int> {});
    EXPECT_EQ(rows.tab_top(1), Optional<int> { ROW_HEIGHT });
    EXPECT_EQ(rows.tab_top(2), Optional<int> { 3 * ROW_HEIGHT });
    EXPECT_EQ(rows.height(), 4 * ROW_HEIGHT);
    EXPECT_EQ(rows.headers().size(), 2u);
}

TEST_CASE(horizontal_places_put_a_chip_before_each_group_and_hide_collapsed_tabs)
{
    TabGroup expanded { .id = 1, .name = "Expanded", .color = TabGroupColor::Blue, .collapsed = false };
    TabGroup collapsed { .id = 2, .name = "Collapsed", .color = TabGroupColor::Red, .collapsed = true };
    Vector<TabGroup const*> groups { nullptr, &expanded, &expanded, &collapsed, &collapsed, nullptr };
    Vector<qreal> widths { 100, 80, 60, 90, 70, 50 };

    auto places = HorizontalTabPlaces::lay_out(groups, widths, [](TabGroup const& group) { return group.id == 1 ? 30.0 : 40.0; });

    EXPECT_EQ(places.tab_count(), 6u);
    EXPECT_EQ(places.tab_left(0), 0.0);
    EXPECT_EQ(places.tab_left(1), 130.0);
    EXPECT_EQ(places.tab_left(2), 210.0);
    EXPECT_EQ(places.tab_left(3), 310.0);
    EXPECT_EQ(places.tab_width(3), 0.0);
    EXPECT_EQ(places.tab_left(4), 310.0);
    EXPECT_EQ(places.tab_width(4), 0.0);
    EXPECT_EQ(places.tab_left(5), 310.0);
    EXPECT_EQ(places.tab_width(5), 50.0);
    EXPECT_EQ(places.width(), 360.0);

    EXPECT_EQ(places.chips().size(), 2u);
    auto expanded_chip = places.chip(1);
    EXPECT(expanded_chip.has_value());
    EXPECT_EQ(expanded_chip->left, 100.0);
    EXPECT_EQ(expanded_chip->width, 30.0);
    EXPECT_EQ(expanded_chip->right, 270.0);
    auto collapsed_chip = places.chip(2);
    EXPECT(collapsed_chip.has_value());
    EXPECT_EQ(collapsed_chip->left, 270.0);
    EXPECT_EQ(collapsed_chip->right, 310.0);
}

TEST_CASE(horizontal_places_treat_tabs_past_the_known_groups_as_ungrouped)
{
    TabGroup group { .id = 1, .name = "Group", .color = TabGroupColor::Blue, .collapsed = false };
    Vector<TabGroup const*> groups { &group };
    Vector<qreal> widths { 10, 20, 30 };

    auto places = HorizontalTabPlaces::lay_out(groups, widths, [](TabGroup const&) { return 5.0; });

    EXPECT_EQ(places.tab_count(), 3u);
    EXPECT_EQ(places.tab_left(0), 5.0);
    EXPECT_EQ(places.tab_left(1), 15.0);
    EXPECT_EQ(places.tab_left(2), 35.0);
    EXPECT_EQ(places.width(), 65.0);
    EXPECT_EQ(places.chips().size(), 1u);
    EXPECT_EQ(places.chip(1)->right, 15.0);
}

TEST_CASE(a_tab_between_two_tabs_of_a_group_is_in_the_group)
{
    TabGroup group { .id = 1, .name = "Group", .color = TabGroupColor::Blue, .collapsed = false };
    TabGroup other { .id = 2, .name = "Other", .color = TabGroupColor::Red, .collapsed = false };

    EXPECT_EQ(tab_group_choices_between(&group, &group, nullptr, false), (Vector<TabGroup const*> { &group }));
    EXPECT_EQ(tab_group_choices_between(&group, &group, &other, true), (Vector<TabGroup const*> { &group }));
}

TEST_CASE(a_tab_beside_a_group_can_be_inside_or_outside_it)
{
    TabGroup single { .id = 1, .name = "Single", .color = TabGroupColor::Blue, .collapsed = false };
    TabGroup next { .id = 2, .name = "Next", .color = TabGroupColor::Red, .collapsed = false };

    // After the only tab of a group, as at the end of the strip.
    EXPECT_EQ(tab_group_choices_between(&single, nullptr, nullptr, false), (Vector<TabGroup const*> { nullptr, &single }));
    // Before the first tab of a group.
    EXPECT_EQ(tab_group_choices_between(nullptr, &single, nullptr, false), (Vector<TabGroup const*> { nullptr, &single }));
    // Between two groups.
    EXPECT_EQ(tab_group_choices_between(&single, &next, nullptr, false), (Vector<TabGroup const*> { nullptr, &single, &next }));
    // Away from every group.
    EXPECT_EQ(tab_group_choices_between(nullptr, nullptr, nullptr, false), (Vector<TabGroup const*> { nullptr }));
}

TEST_CASE(a_tab_stays_in_its_group_only_beside_it)
{
    TabGroup own { .id = 1, .name = "Own", .color = TabGroupColor::Blue, .collapsed = false };
    TabGroup next { .id = 2, .name = "Next", .color = TabGroupColor::Red, .collapsed = false };

    EXPECT_EQ(tab_group_choices_between(&own, &next, &own, false), (Vector<TabGroup const*> { &own, &next, nullptr }));
    EXPECT_EQ(tab_group_choices_between(nullptr, &next, &own, false), (Vector<TabGroup const*> { nullptr, &next }));
    // Just before the first tab of its own group.
    EXPECT_EQ(tab_group_choices_between(nullptr, &own, &own, false), (Vector<TabGroup const*> { &own, nullptr }));
    // The only tab of a group takes the group along.
    EXPECT_EQ(tab_group_choices_between(nullptr, &next, &own, true), (Vector<TabGroup const*> { &own }));
}

TEST_CASE(a_group_moves_only_to_places_between_other_groups)
{
    TabGroup first { .id = 1, .name = "First", .color = TabGroupColor::Blue, .collapsed = false };
    TabGroup second { .id = 2, .name = "Second", .color = TabGroupColor::Red, .collapsed = true };
    Vector<TabGroup const*> groups { nullptr, &first, &first, nullptr, &second, &second };

    EXPECT_EQ(tab_group_places(groups, 1), (Vector<int> { 1, 3, 4, 6 }));
    EXPECT_EQ(tab_group_places(groups, 0), (Vector<int> { 0, 1, 3, 4, 6 }));
    EXPECT_EQ(tab_group_places({}, 0), (Vector<int> { 0 }));
    EXPECT(tab_group_places(groups, 10).is_empty());
}

TEST_CASE(new_groups_take_the_least_used_colors)
{
    EXPECT_EQ(least_used_tab_group_colors({}).size(), ALL_TAB_GROUP_COLORS.size());

    Vector<TabGroupColor> all_but_red;
    for (auto color : ALL_TAB_GROUP_COLORS) {
        if (color != TabGroupColor::Red)
            all_but_red.append(color);
    }
    EXPECT_EQ(least_used_tab_group_colors(all_but_red), (Vector<TabGroupColor> { TabGroupColor::Red }));

    Vector<TabGroupColor> twice_but_blue;
    for (auto color : ALL_TAB_GROUP_COLORS) {
        twice_but_blue.append(color);
        if (color != TabGroupColor::Blue)
            twice_but_blue.append(color);
    }
    EXPECT_EQ(least_used_tab_group_colors(twice_but_blue), (Vector<TabGroupColor> { TabGroupColor::Blue }));
}

TEST_CASE(switching_tabs_skips_tabs_in_collapsed_groups)
{
    Vector<bool> shown { true, false, false, true, false };

    EXPECT_EQ(first_shown_tab_index_from(shown, 1, 1), Optional<int> { 3 });
    EXPECT_EQ(first_shown_tab_index_from(shown, 4, 1), Optional<int> { 0 });
    EXPECT_EQ(first_shown_tab_index_from(shown, 2, -1), Optional<int> { 0 });
    EXPECT_EQ(first_shown_tab_index_from(shown, -1, -1), Optional<int> { 3 });
    EXPECT_EQ(first_shown_tab_index_from(shown, 3, 1), Optional<int> { 3 });
    EXPECT_EQ(first_shown_tab_index_from(shown, 1, 0), Optional<int> {});
    EXPECT_EQ(first_shown_tab_index_from({ false, false }, 0, 1), Optional<int> {});
    EXPECT_EQ(first_shown_tab_index_from({}, 0, 1), Optional<int> {});
}

TEST_CASE(closing_tabs_activates_a_shown_tab_beside_them)
{
    Vector<bool> shown { true, false, true, false, false };

    EXPECT_EQ(shown_tab_index_beside(shown, 1, 1), Optional<int> { 2 });
    EXPECT_EQ(shown_tab_index_beside(shown, 2, 2), Optional<int> { 0 });
    EXPECT_EQ(shown_tab_index_beside(shown, 3, 4), Optional<int> { 2 });
    EXPECT_EQ(shown_tab_index_beside(shown, 0, 4), Optional<int> {});
    EXPECT_EQ(shown_tab_index_beside(shown, 7, 9), Optional<int> { 2 });
    EXPECT_EQ(shown_tab_index_beside({}, 0, 0), Optional<int> {});
}

static NonnullRefPtr<Database::Database> create_session_database()
{
    auto database = MUST(Database::Database::create_memory_backed({ .foreign_keys = Database::Database::ForeignKeys::Yes }));
    MUST(SessionStore::migrate_schema(*database));
    return database;
}

static Vector<SavedTabGroup> example_groups()
{
    return {
        { .name = "Research"_string, .color = TabGroupColor::Purple, .collapsed = true, .first_tab_ordinal = 0, .tab_count = 3 },
        { .name = ""_string, .color = TabGroupColor::Orange, .collapsed = false, .first_tab_ordinal = 4, .tab_count = 1 },
    };
}

TEST_CASE(saved_groups_load_back_in_order)
{
    auto database = create_session_database();
    auto session_store = TRY_OR_FAIL(SessionStore::create(*database));
    auto window = TRY_OR_FAIL(session_store->window_opened());

    TabGroupStore::open(*database);
    auto* store = TabGroupStore::the();
    EXPECT(store != nullptr);

    TRY_OR_FAIL(store->save(window, example_groups()));
    auto loaded = TRY_OR_FAIL(store->load(window));
    EXPECT_EQ(loaded.size(), 2u);
    EXPECT_EQ(loaded[0].name, "Research"_string);
    EXPECT_EQ(loaded[0].color, TabGroupColor::Purple);
    EXPECT(loaded[0].collapsed);
    EXPECT_EQ(loaded[0].first_tab_ordinal, 0);
    EXPECT_EQ(loaded[0].tab_count, 3);
    EXPECT_EQ(loaded[1].name, ""_string);
    EXPECT_EQ(loaded[1].color, TabGroupColor::Orange);
    EXPECT(!loaded[1].collapsed);
    EXPECT_EQ(loaded[1].first_tab_ordinal, 4);
    EXPECT_EQ(loaded[1].tab_count, 1);

    TabGroupStore::close();
}

TEST_CASE(long_group_names_load_back_shortened)
{
    auto database = create_session_database();
    auto session_store = TRY_OR_FAIL(SessionStore::create(*database));
    auto window = TRY_OR_FAIL(session_store->window_opened());

    TabGroupStore::open(*database);
    auto* store = TabGroupStore::the();
    EXPECT(store != nullptr);

    auto groups = example_groups();
    groups[0].name = TRY_OR_FAIL(String::repeated('a', 5000));
    TRY_OR_FAIL(store->save(window, groups));

    auto loaded = TRY_OR_FAIL(store->load(window));
    EXPECT_EQ(loaded.size(), 2u);
    EXPECT_EQ(loaded[0].name, TRY_OR_FAIL(String::repeated('a', MAXIMUM_TAB_GROUP_NAME_LENGTH)));

    TabGroupStore::close();
}

TEST_CASE(unknown_stored_colors_load_back_as_gray)
{
    auto database = create_session_database();
    auto session_store = TRY_OR_FAIL(SessionStore::create(*database));
    auto window = TRY_OR_FAIL(session_store->window_opened());

    TabGroupStore::open(*database);
    auto* store = TabGroupStore::the();
    EXPECT(store != nullptr);

    TRY_OR_FAIL(store->save(window, example_groups()));
    auto set_unknown_color = TRY_OR_FAIL(database->prepare_statement("UPDATE TabGroups SET color = 99;"sv));
    database->execute_statement(set_unknown_color, {});

    auto loaded = TRY_OR_FAIL(store->load(window));
    EXPECT_EQ(loaded.size(), 2u);
    EXPECT_EQ(loaded[0].color, TabGroupColor::Gray);
    EXPECT_EQ(loaded[1].color, TabGroupColor::Gray);

    TabGroupStore::close();
}

TEST_CASE(saving_replaces_a_windows_groups)
{
    auto database = create_session_database();
    auto session_store = TRY_OR_FAIL(SessionStore::create(*database));
    auto window = TRY_OR_FAIL(session_store->window_opened());
    auto other_window = TRY_OR_FAIL(session_store->window_opened());

    TabGroupStore::open(*database);
    auto* store = TabGroupStore::the();
    EXPECT(store != nullptr);

    TRY_OR_FAIL(store->save(window, example_groups()));
    TRY_OR_FAIL(store->save(other_window, example_groups()));
    TRY_OR_FAIL(store->save(window, {}));

    EXPECT(TRY_OR_FAIL(store->load(window)).is_empty());
    EXPECT_EQ(TRY_OR_FAIL(store->load(other_window)).size(), 2u);

    TabGroupStore::close();
}

TEST_CASE(groups_of_windows_the_session_store_let_go_of_are_removed)
{
    auto database = create_session_database();
    auto session_store = TRY_OR_FAIL(SessionStore::create(*database));
    auto window = TRY_OR_FAIL(session_store->window_opened());
    SessionWindowId window_without_session = window + 100;

    TabGroupStore::open(*database);
    TRY_OR_FAIL(TabGroupStore::the()->save(window, example_groups()));
    TRY_OR_FAIL(TabGroupStore::the()->save(window_without_session, example_groups()));
    TabGroupStore::close();

    TabGroupStore::open(*database);
    EXPECT_EQ(TRY_OR_FAIL(TabGroupStore::the()->load(window)).size(), 2u);
    EXPECT(TRY_OR_FAIL(TabGroupStore::the()->load(window_without_session)).is_empty());
    TabGroupStore::close();
}
