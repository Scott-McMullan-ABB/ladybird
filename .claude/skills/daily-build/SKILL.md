---
name: daily-build
description: Build and install Scott's everyday Ladybird browser from the fork's master branch. Checks master is ready, gives Scott the commands that build the release app in ~/Projects/ladybird-daily and install it in /Applications, and sorts out problems with the build, the installed app or the automatic weekly update. Use whenever Scott asks to build, rebuild, update or install the daily, everyday or release browser, the Ladybird in /Applications, wants a newly finished feature or the latest upstream changes in the browser Scott uses, or says the weekly update stopped, failed or did something odd.
---

# Daily build

Scott's everyday browser is a release build of `master`, installed at `/Applications/Ladybird.app`. `FORK.md` at the repo root explains the whole setup and why each build setting exists.

The app is built in `~/Projects/ladybird-daily`, a worktree on a detached `HEAD`, and installed in `/Applications`. The sandbox can write to neither, so Claude checks things over and Scott runs the commands.

## The automatic weekly update

`scripts/weekly-update.py` does the update unattended. Every Sunday at 3am launchd runs it, using `scripts/local.ladybird.weekly-update.plist`. It merges upstream into `master`, pushes, builds and installs. It stops without changing anything when the merge conflicts or a checkout has uncommitted changes. The automatic update section of `FORK.md` covers what it does and how to install it.

- When Scott says it stopped or failed, read the newest log in `Build/weekly-update/` first. Its last line is the notification Scott saw. A merge conflict is a job for `sync-upstream`. A build or install problem is one for the table at the end.
- Its build and install steps match the commands in step 2. When one changes, change the others and `FORK.md` with it.

## 1. Check master is ready

- If Scott just finished a feature, check it has landed on `master` with `git log --oneline -5 master`.
- If `master` hasn't been synced in this conversation, run `git fetch upstream` and check `git merge-base --is-ancestor upstream/master master`. If that fails, `master` is behind upstream. Offer to run `sync-upstream` first, since the build takes a while.
- If the worktree doesn't exist in `git worktree list --porcelain`, point Scott to "Setting it up again" in `FORK.md` and stop.

Uncommitted changes in this checkout don't matter. The build uses `master` as committed.

## 2. Hand over

Give the two commands. The build command checks out `master`, sets this week's version and builds the app. Ladybird can stay open while it runs:

```bash
cd ~/Projects/ladybird-daily && git checkout --detach master && LADYBIRD_SOURCE_DIR="$PWD" LADYBIRD_MAIN_SOURCE_DIR="$HOME/Projects/ladybird" cmake -B Build/release -DLADYBIRD_VERSION="$(date +%G.%V).0" && rm -rf Build/install && ./Meta/ladybird.py install && python3 Meta/package-macos-test-bundle.py --build-dir Build/release --install-dir Build/install --output Build/Ladybird.tar.gz
```

Warn Scott that the packaging script prints nothing for a few minutes, then a summary, and that the first build after a big sync recompiles most of the browser.

The install command, once the build has finished and Ladybird is quit. It does nothing while any part of Ladybird is running, and prints `Installed` when it's done:

```bash
! pgrep -f /Applications/Ladybird.app/ > /dev/null && rm -rf /Applications/Ladybird.app && ditto ~/Projects/ladybird-daily/Build/install/bundle/Ladybird.app /Applications/Ladybird.app && echo Installed
```

`%G.%V` is the ISO year and week, so the version stays right across New Year. Keep these commands identical to the ones in `FORK.md`.

## When something goes wrong

| What Scott sees | Cause | Fix |
|---|---|---|
| `pip` certificate errors while creating a `venv`, during the build | `BUILD_TESTING` is on, and the tests need a Python environment | `cmake -B Build/release -DBUILD_TESTING=OFF` in the worktree, with the two variables from the build command |
| Configure can't find vcpkg or its toolchain under `ladybird-daily/Build` | `cmake` ran without `LADYBIRD_SOURCE_DIR` and `LADYBIRD_MAIN_SOURCE_DIR` | Run it again with both, as in the build command |
| The app won't open, macOS calls it damaged, or `dyld` can't load a library from `Build/` | The packaging step was skipped or failed | Run the build command again. `codesign --verify --deep --strict /Applications/Ladybird.app` should pass, and `otool -l /Applications/Ladybird.app/Contents/MacOS/ladybird` should list only `@executable_path/../lib` and `@executable_path/../Frameworks` as rpaths |
| The app has a profile badge on its Dock icon, or opens the `developer` profile | `LADYBIRD_VERSION` is empty, so it's a development build | Check `grep LADYBIRD_VERSION Build/release/CMakeCache.txt` in the worktree, then run the build command again |
| The app opens with none of the usual tabs, bookmarks or history | It's on the `default` profile, which is empty or was replaced | The profile section of `FORK.md` has the copy command. Confirm with Scott first, because it replaces `default` |
| An official Ladybird release replaced the app | The update check is on | Check `LADYBIRD_ENABLE_UPDATE_CHECK` is `OFF` in the cache, then rebuild and install |
| `git checkout --detach master` fails over local changes | Something edited files in the worktree | Ask Scott. The worktree should never have changes of its own |
| The weekly notification says pushing failed | The GitHub SSH key needs a prompt, which a background job can't answer | Scott runs `git -C ~/Projects/ladybird push origin master`. Adding the key to the macOS keychain fixes it for good |
| No weekly update happened | The job isn't loaded, or the Mac was unplugged and stayed asleep | `launchctl print gui/$(id -u)/local.ladybird.weekly-update` shows the job and its last exit code. `pmset -g sched` shows the repeating wake |

The sandbox can read the worktree and the logs, so read `Build/release/CMakeCache.txt`, the newest log in `Build/weekly-update/` and anything Scott pastes before suggesting a fix.
