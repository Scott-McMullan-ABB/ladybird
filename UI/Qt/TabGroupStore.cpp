/*
 * Copyright (c) 2026, Scott McMullan
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <AK/Array.h>
#include <AK/ByteString.h>
#include <AK/Enumerate.h>
#include <AK/OwnPtr.h>
#include <LibDatabase/ResultRow.h>
#include <UI/Qt/TabGroupStore.h>

namespace Ladybird {

static constexpr u32 TAB_GROUPS_SCHEMA_BASELINE_VERSION = 1u;
static constexpr size_t MAXIMUM_TAB_GROUP_NAME_BYTES = 4096;
static constexpr size_t MAXIMUM_TAB_GROUPS_PER_WINDOW = 1000;

static OwnPtr<TabGroupStore> s_the;

static ErrorOr<Database::MigrationOutcome> migrate_schema(Database::Database& database)
{
    // NB: The groups live in the session database, beside the windows they belong to, but nothing ties their rows to the
    //     session store's own: A window's rows go once the session store no longer has the window.
    auto migrations = to_array<Database::Migration>({
        {
            .version = TAB_GROUPS_SCHEMA_BASELINE_VERSION,
            .sql = R"#(
                CREATE TABLE IF NOT EXISTS TabGroups (
                    window_id INTEGER NOT NULL,
                    group_ordinal INTEGER NOT NULL,
                    name TEXT NOT NULL,
                    color INTEGER NOT NULL,
                    collapsed INTEGER NOT NULL,
                    first_tab_ordinal INTEGER NOT NULL,
                    tab_count INTEGER NOT NULL,
                    PRIMARY KEY (window_id, group_ordinal)
                );
            )#"sv,
        },
    });

    return database.migrate("TabGroups"sv, migrations);
}

void TabGroupStore::open(Database::Database& database)
{
    auto store = [&]() -> ErrorOr<NonnullOwnPtr<TabGroupStore>> {
        if (TRY(migrate_schema(database)) != Database::MigrationOutcome::Success)
            return Error::from_string_literal("Tab groups were saved by a newer Ladybird version");
        return create(database);
    }();
    if (store.is_error()) {
        dbgln("Tab groups will not be saved this session: {}", store.error());
        return;
    }
    s_the = store.release_value();
}

void TabGroupStore::close()
{
    s_the = nullptr;
}

TabGroupStore* TabGroupStore::the()
{
    return s_the.ptr();
}

ErrorOr<NonnullOwnPtr<TabGroupStore>> TabGroupStore::create(Database::Database& database)
{
    Statements statements {};
    statements.delete_window_groups = TRY(database.prepare_statement("DELETE FROM TabGroups WHERE window_id = :window_id;"sv));
    statements.insert_group = TRY(database.prepare_statement("INSERT INTO TabGroups (window_id, group_ordinal, name, color, collapsed, first_tab_ordinal, tab_count) VALUES (:window_id, :group_ordinal, :name, :color, :collapsed, :first_tab_ordinal, :tab_count);"sv));
    // NB: A name is cut to the length the interface keeps names to, so a long one cannot keep the window's groups from
    //     loading.
    auto select_window_groups = ByteString::formatted("SELECT substr(name, 1, {}) AS name, color, collapsed, first_tab_ordinal, tab_count FROM TabGroups WHERE window_id = :window_id ORDER BY group_ordinal;", MAXIMUM_TAB_GROUP_NAME_LENGTH);
    statements.select_window_groups = TRY(database.prepare_statement(select_window_groups.view()));
    statements.delete_groups_of_closed_windows = TRY(database.prepare_statement("DELETE FROM TabGroups WHERE window_id NOT IN (SELECT id FROM Sessions);"sv));

    auto store = adopt_own(*new TabGroupStore(database, statements));

    // The windows that the session store let go of since the groups were saved, such as closed windows it no longer keeps
    // for reopening, take their groups with them.
    if (auto result = database.try_execute_bound_statement(statements.delete_groups_of_closed_windows, [](auto&) -> ErrorOr<void> { return {}; }); result.is_error())
        dbgln("Unable to remove the tab groups of closed windows: {}", result.error());

    return store;
}

TabGroupStore::TabGroupStore(NonnullRefPtr<Database::Database> database, Statements statements)
    : m_database(move(database))
    , m_statements(statements)
{
}

ErrorOr<Vector<SavedTabGroup>> TabGroupStore::load(SessionWindowId window_id)
{
    return m_database->try_collect_bound_statement<SavedTabGroup>(
        m_statements.select_window_groups, MAXIMUM_TAB_GROUPS_PER_WINDOW,
        [&](auto& bind) -> ErrorOr<void> {
            return bind("window_id"sv, window_id);
        },
        [](Database::ResultRow& row) -> ErrorOr<SavedTabGroup> {
            auto color = TRY(row.read_integer<i64>("color"sv));
            if (color < 0 || static_cast<size_t>(color) >= ALL_TAB_GROUP_COLORS.size())
                color = 0;
            return SavedTabGroup {
                .name = TRY(row.read_text("name"sv, MAXIMUM_TAB_GROUP_NAME_BYTES)),
                .color = ALL_TAB_GROUP_COLORS[color],
                .collapsed = TRY(row.read_integer<i64>("collapsed"sv)) != 0,
                .first_tab_ordinal = TRY(row.read_integer<i64>("first_tab_ordinal"sv)),
                .tab_count = TRY(row.read_integer<i64>("tab_count"sv)),
            };
        });
}

ErrorOr<void> TabGroupStore::save(SessionWindowId window_id, Vector<SavedTabGroup> const& groups)
{
    return m_database->transaction([&]() -> ErrorOr<void> {
        TRY(m_database->try_execute_bound_statement(m_statements.delete_window_groups, [&](auto& bind) -> ErrorOr<void> {
            return bind("window_id"sv, window_id);
        }));
        for (auto [group_ordinal, group] : enumerate(groups)) {
            TRY(m_database->try_execute_bound_statement(m_statements.insert_group, [&](auto& bind) -> ErrorOr<void> {
                TRY(bind("window_id"sv, window_id));
                TRY(bind("group_ordinal"sv, static_cast<i64>(group_ordinal)));
                TRY(bind("name"sv, group.name));
                TRY(bind("color"sv, static_cast<i64>(to_underlying(group.color))));
                TRY(bind("collapsed"sv, static_cast<i64>(group.collapsed ? 1 : 0)));
                TRY(bind("first_tab_ordinal"sv, group.first_tab_ordinal));
                TRY(bind("tab_count"sv, group.tab_count));
                return {};
            }));
        }
        return {};
    });
}

}
