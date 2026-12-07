# CLAUDE.md | Ladybird fork

This is Scott's fork of LadybirdBrowser/ladybird. Upstream only takes changes from its maintainers, so features built here stay in the fork. They have to keep working as upstream changes underneath them, around 350 commits a day.

## Fork workflow

- `master` is Scott's Ladybird: upstream plus Scott's features, and the source of Scott's everyday browser. Upstream's `master` is merged into it each week. Never rebase or rewrite it, since it is pushed.
- Bring `master` up to date with the `sync-upstream` skill instead of asking Scott to pull. It fetches upstream over HTTPS, which works from the sandbox.
- Build each feature on its own branch off `master`. When it is finished, rebase it onto `master`, fast-forward `master` to it and delete the branch.
- Pushing to `origin` goes over SSH, which the sandbox blocks. Give Scott the push command.
- Keep each feature cheap to merge with upstream. Prefer new files to large edits of upstream files, keep edits to upstream files small and contained, and touch nothing the feature does not need.
- This file, `FORK.md` and `.claude/skills/` are committed on `master`, with the category `Fork` in commit titles. Commit a change to any of them as soon as it is made, because the weekly update skips a checkout with uncommitted changes. The sandbox cannot write to `.claude/skills/`, so draft skill changes elsewhere, give Scott a command to copy them in, then commit.
- `FORK.md` explains the branches, the release build, profiles and the weekly update. Keep it current when any of those change.

## Language

**Ladybird's human language policy in `CONTRIBUTING.md` applies to everything written into the repository.** That covers code, identifiers, comments, user facing strings, debug logging, tests, documentation and commit messages. For that text it takes precedence over the writing style and Australian spelling in Scott's global CLAUDE.md and the writing-as-scott skill. Replies to Scott in conversation keep the global style.

User facing text in the browser interface also follows `Documentation/HumanInterfaceGuidelines/Text.md` and the Writing section of `Documentation/UI/QuietDesign.md`.

## Code

Read the project's guide for an area before writing code in it. Then match the nearest similar code, which is the best example of the style in practice.

| Working on | Read |
|---|---|
| Anything | `Documentation/CodePolicy.md` |
| C++ | `Documentation/CodingStyle.md`, `Documentation/Patterns.md`, `Documentation/SmartPointers.md`, `Documentation/StringFormatting.md` |
| LibWeb or LibJS | `Documentation/LibWebPatterns.md` |
| The browser interface in `UI/` | `Documentation/UI/QuietDesign.md` |
| Tests | `Documentation/Testing.md` |

The spec link and step by step spec comments that `LibWebPatterns.md` requires override the global rule against code comments.

New files start with this header, in the comment style of neighbouring files:

```
/*
 * Copyright (c) <year>, Scott McMullan
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */
```

Leave the headers of upstream files alone, even after substantial changes. A copyright line added there conflicts on every rebase.

## Before committing

- Add or update tests where `CodePolicy.md` asks for them.
- Run `Meta/lint-ci.sh` with the changed files as arguments. It runs clang-format, `cargo fmt`, clippy and the project's own linters.
- Write the message to the rules in `CodePolicy.md`, which `Meta/lint-commit.sh` checks. The attribution line and `Co-Authored-By` trailer from the global CLAUDE.md still apply.
