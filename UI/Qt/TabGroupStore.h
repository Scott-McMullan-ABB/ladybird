/*
 * Copyright (c) 2026, Scott McMullan
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/Error.h>
#include <AK/NonnullOwnPtr.h>
#include <AK/NonnullRefPtr.h>
#include <AK/String.h>
#include <AK/Vector.h>
#include <LibDatabase/Database.h>
#include <UI/Qt/SessionStore.h>
#include <UI/Qt/TabGroups.h>

namespace Ladybird {

// A group as a window's saved tabs hold it: a run of tabs, counted from the window's first unpinned tab. Pinned tabs can
// come back apart from the others, such as in a window of their own, and are never in a group.
struct SavedTabGroup {
    String name;
    TabGroupColor color { TabGroupColor::Gray };
    bool collapsed { false };
    i64 first_tab_ordinal { 0 };
    i64 tab_count { 0 };
};

// Saves the tab groups of each window in the session database, so they come back with the window's tabs.
class TabGroupStore {
    AK_MAKE_NONCOPYABLE(TabGroupStore);
    AK_MAKE_NONMOVABLE(TabGroupStore);

public:
    AK_ALLOC_WITH_KMALLOC;

    // Opens the store in the session database, once the session store has recovered the last run's windows.
    static void open(Database::Database&);
    static void close();
    // The store, unless sessions are not saved.
    static TabGroupStore* the();

    ErrorOr<Vector<SavedTabGroup>> load(SessionWindowId);
    ErrorOr<void> save(SessionWindowId, Vector<SavedTabGroup> const&);

private:
    struct Statements {
        Database::StatementID delete_window_groups { 0 };
        Database::StatementID insert_group { 0 };
        Database::StatementID select_window_groups { 0 };
        Database::StatementID delete_groups_of_closed_windows { 0 };
    };

    static ErrorOr<NonnullOwnPtr<TabGroupStore>> create(Database::Database&);
    TabGroupStore(NonnullRefPtr<Database::Database>, Statements);

    NonnullRefPtr<Database::Database> m_database;
    Statements m_statements;
};

}
