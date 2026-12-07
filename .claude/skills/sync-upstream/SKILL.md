---
name: sync-upstream
description: Sync this Ladybird fork with upstream LadybirdBrowser/ladybird. Fetches upstream, merges it into master and resolves conflicts, brings branches in progress up to date, gives Scott the command that updates the fork on GitHub, and writes plain English release notes of what changed upstream. Use whenever Scott asks to sync, update or catch up the fork, pull or merge from upstream, do the weekly update, deal with a weekly update that stopped on a conflict, or wants to know what changed upstream, even without the word "sync".
---

# Sync upstream

This repo is Scott's fork of LadybirdBrowser/ladybird. Its `master` is Scott's Ladybird: upstream plus Scott's features. Upstream's `master` is merged into it, never rebased onto, so `master` is never rewritten or force-pushed. Upstream lands around 350 commits a day, so one sync usually brings in hundreds or thousands of commits. `FORK.md` at the repo root explains the whole setup.

| Remote | URL | From the sandbox |
|---|---|---|
| `upstream` | `https://github.com/LadybirdBrowser/ladybird.git`, push URL `no_push` | Fetch works |
| `origin` | Scott's fork, over SSH | Blocked |

`gh` can't read the keychain from the sandbox either. So this skill never pushes. It ends by giving Scott one command that updates the fork.

A weekly script, `.claude/skills/daily-build/scripts/weekly-update.py`, merges upstream unattended every Sunday and stops on any conflict. This skill is for the weeks it stops, for syncing between runs, and for release notes.

## 1. Check it is safe to start

Work from the repo root. Stop at the first problem and tell Scott what you found.

- `git status --porcelain --untracked-files=no` must print nothing. Don't stash for Scott, because stashed work is easy to lose track of. Ask Scott to commit or stash it. The sandbox can't read files named `credentials*`, so git prints `Operation not permitted` for the `CredentialsContainer` files. Those lines aren't changes.
- No rebase, merge or cherry-pick can be in progress. `git status` says if one is.
- A build reads the source tree, and checkouts change it underneath. If there's any sign a build is running in this checkout, ask before going on.

Note the current branch with `git branch --show-current`, so you can return to it at the end.

## 2. Fetch

```bash
git fetch upstream && git merge-base master upstream/master && git rev-parse upstream/master
```

The merge base is OLD, the newest upstream commit already in `master`. The last hash is NEW. Shell variables don't survive between Bash calls, so keep both hashes in your notes.

If OLD equals NEW, `master` already has all of upstream. Say so and go on to step 4. When Scott wants release notes for a merge the weekly script made, take OLD and NEW from the `upstream: <old>..<new>` line of the newest log in `Build/weekly-update/`, then go to step 6.

## 3. Merge upstream into master

Check out `master` and record its tip with `git rev-parse master`, so Scott can undo with `git reset --hard <sha>` on `master` before pushing. Then merge:

```bash
git merge --no-edit upstream/master
```

### Resolving conflicts

For each file in `git diff --name-only --diff-filter=U`:

- See what Scott's changes do to it with `git log --no-merges -p OLD..HEAD -- <file>`.
- See what upstream changed and why with `git log --oneline OLD..MERGE_HEAD -- <file>`, then `git show` the relevant commits.
- Keep Scott's feature working on top of upstream's new code. Upstream's renames, moves and API changes win. Adapt Scott's change to them rather than undoing theirs.

Resolve it yourself when the intent of both sides is clear and they combine, such as edits next to each other, a renamed identifier, or code moved to another file. Otherwise leave the merge paused and stop. Explain to Scott in plain terms what upstream changed, what Scott's change does and the realistic options, then wait for Scott's call.

After resolving a file, check no conflict markers remain with `git diff --check`, then `git add` it. Once every file is resolved, finish with `git commit --no-edit`.

Keep a list of every file you resolved, with a one line note of what you did. Scott reviews these, and they're where a merge most often goes subtly wrong.

The sandbox can't run a full build, so a resolved conflict hasn't been compiled. Say so in the report.

## 4. Bring branches in progress up to date

Any branch other than `master` is a feature in progress that hasn't landed on `master` yet. List them with `git for-each-ref --format='%(refname:short)' refs/heads/`. Leave out `master`, and any branch checked out in another worktree, which `git worktree list --porcelain` shows as `branch refs/heads/<name>` under a path other than the repo root. Git won't check out a branch another worktree has, and the sandbox can't write to other worktrees.

For each branch:

1. If `git merge-base --is-ancestor <branch> master` succeeds, `master` already has all of it. Report it as ready to delete and move on. Don't delete it.
2. Record the old tip with `git rev-parse <branch>`, so Scott can undo with `git branch -f <branch> <sha>`.
3. Run `git rebase master <branch>`. Resolve conflicts as in step 3, using `git show REBASE_HEAD` for the commit being replayed, and continue with `GIT_EDITOR=true git rebase --continue`.

## 5. Go back

Check out the branch Scott was on at the start.

## 6. Write the release notes

Run the bundled script from this skill's directory:

```bash
python3 <skill dir>/scripts/changes.py <OLD> <NEW> --branch master
```

Add a `--branch` for each branch in progress. The script prints the commit count and dates, any release tags made since OLD, a count of commits per area, every commit subject grouped by area, and for each `--branch` the upstream commits that touched files the branch changes. For `master`, those are the files Scott's features change.

For more than about 2,000 commits, add `--max-per-area 150`. Then read the full list only for the areas Scott would notice, such as `UI/Qt`, `LibWebView`, `RequestServer` and `LibMedia`, with `git log --no-merges --format='%h %s' <OLD>..<NEW> -- <path>`.

Write the notes for someone who uses the browser, not someone who reads the code:

- **Heading:** `Upstream changes | <first date> to <last date>`, followed by the commit count.
- **Highlights:** three to eight bullets on what a person would notice. Think sites that now work or render better, new web features, interface changes, speed, and crash or security fixes.
- **Themed sections:** group by what changed for the person using the browser, such as pages and layout, JavaScript, networking and security, the browser interface, media and performance. Don't group by library name.
- **Under the hood:** one or two lines on refactors, tests and build changes, with rough counts.
- **New releases:** any release tags the script found.
- **Your features:** upstream changes to files Scott's features change. These can break a feature even when the merge was clean.

Translate commit subjects. "LibWeb: Size a flexed grid's rows against the height it's flexed to" becomes "Grid layouts that stretch to fill space now size their rows correctly." Name a web feature when it helps, such as WebGL 2 or a CSS property. Leave out commit hashes and library names unless they help. Aim for one or two screens, not a list of commits.

## 7. Report

Show the release notes in chat, then:

- **master:** merged OLD to NEW and how many commits, cleanly or with conflicts resolved (list the files and notes), or paused for Scott. Include the old tip.
- **Branches in progress:** rebased cleanly, rebased with conflicts resolved, paused, or ready to delete. Include each old tip.
- **Updating the fork:** one `&&` chain for Scott to run. Push `master` without force, since a merge only adds to it. Add each rebased branch in progress that is already on `origin`, meaning `refs/remotes/origin/<branch>` exists, with `--force-with-lease`. For example:

```bash
git push origin master && git push --force-with-lease origin my-feature
```

- **Rebuilding:** `./Meta/ladybird.py run` builds whichever branch is checked out, as a development build. The first build after a big sync recompiles a lot.
- **Installed browser:** the browser Scott uses every day doesn't have these changes until it's rebuilt. Offer to run `daily-build` next.
