# How this fork works

This is Scott's Ladybird: a fork of LadybirdBrowser/ladybird with Scott's own features on top. Upstream only takes changes from its maintainers, so the features stay here. A release build of `master` is the browser in `/Applications`.

## Branches and remotes

| Remote | Points at | From Claude's sandbox |
|---|---|---|
| `upstream` | `https://github.com/LadybirdBrowser/ladybird.git`, push disabled | Fetch works |
| `origin` | The fork on GitHub, over SSH | Blocked, so Scott pushes |

| Branch | What it is |
|---|---|
| `master` | Upstream plus every finished feature. Upstream's `master` is merged into it each week. It is never rebased or force-pushed. |
| Feature branches | Work in progress, one per feature, branched from `master`. A finished feature is rebased onto `master`, fast-forwarded into it and deleted. |

`git log --no-merges upstream/master..master` lists every commit that is the fork's own. `git diff upstream/master master` shows everything the fork changes.

Upstream lands around 350 commits a day. Features stay cheap to merge by living in new files where possible and keeping edits to upstream files small.

## The automatic weekly update

Every Sunday at 3am, macOS wakes the Mac and launchd runs `.claude/skills/daily-build/scripts/weekly-update.py`. It does the whole weekly update without anyone there:

1. Merges upstream's `master` into `master`.
2. Pushes `master`.
3. Builds the app in the build worktree, unless the installed app already has the same code.
4. Installs it. If Ladybird is open, the script waits until the Mac has been idle for 15 minutes, quits Ladybird with SIGTERM, installs the new app and opens it again. Ladybird saves its session on SIGTERM, and "Restore previous session" brings every window and tab back.

When it finishes or stops, it posts a notification. Its log is in `Build/weekly-update/` in this checkout. Each run's log has an `upstream: <old>..<new>` line, which is what Claude needs to write release notes afterwards.

It stops and changes nothing when the merge conflicts, when this checkout or the worktree has uncommitted changes, or when the worktree has `master` checked out. The manual update below then takes over. Feature branches in progress are left alone. A failed push or build leaves the merge in place and the installed app as it was.

The Mac has to be plugged in for the scheduled wake. A MacBook with its lid closed and no external display may not wake. When the Mac sleeps through 3am, launchd runs the update the next time it wakes.

To run it now, or to watch a run:

```bash
launchctl kickstart gui/$(id -u)/local.ladybird.weekly-update
```

```bash
tail -f "$(/bin/ls -t ~/Projects/ladybird/Build/weekly-update/*.log | head -1)"
```

To install it, copy the job definition into place, load it and schedule the wake. `pmset repeat` replaces any other repeating wake:

```bash
cp ~/Projects/ladybird/.claude/skills/daily-build/scripts/local.ladybird.weekly-update.plist ~/Library/LaunchAgents/ && launchctl bootstrap gui/$(id -u) ~/Library/LaunchAgents/local.ladybird.weekly-update.plist && sudo pmset repeat wakeorpoweron U 03:00:00
```

To remove it:

```bash
launchctl bootout gui/$(id -u)/local.ladybird.weekly-update && rm ~/Library/LaunchAgents/local.ladybird.weekly-update.plist && sudo pmset repeat cancel
```

The job runs through a login shell, so it finds Homebrew and the same `python3` as Terminal. Pushing needs the GitHub SSH key to work without a prompt, as it does when the key is in the macOS keychain. A push that would prompt fails instead, and the notification says so.

## The manual weekly update

Use this when the automatic update stops, or to update outside the schedule.

1. Ask Claude to sync the fork. The `sync-upstream` skill merges upstream into `master`, resolves conflicts it can, rebases feature branches in progress, writes release notes, and gives the push command.
2. Run the push command.
3. Ask Claude to build the daily browser. The `daily-build` skill checks `master` and gives two commands.
4. Run the build command. Ladybird can stay open while it runs.
5. Quit Ladybird, then run the install command.

The build command, run from anywhere:

```bash
cd ~/Projects/ladybird-daily && git checkout --detach master && LADYBIRD_SOURCE_DIR="$PWD" LADYBIRD_MAIN_SOURCE_DIR="$HOME/Projects/ladybird" cmake -B Build/release -DLADYBIRD_VERSION="$(date +%G.%V).0" && rm -rf Build/install && ./Meta/ladybird.py install && python3 Meta/package-macos-test-bundle.py --build-dir Build/release --install-dir Build/install --output Build/Ladybird.tar.gz
```

The install command. It does nothing while Ladybird is running:

```bash
! pgrep -f /Applications/Ladybird.app/ > /dev/null && rm -rf /Applications/Ladybird.app && ditto ~/Projects/ladybird-daily/Build/install/bundle/Ladybird.app /Applications/Ladybird.app && echo Installed
```

The packaging script prints nothing for a few minutes, then a summary. The first build after a large sync recompiles most of the browser.

## The build worktree

The release build lives in a second checkout at `~/Projects/ladybird-daily`, a git worktree of this repository. Its `Build/release` is separate from the development build in this checkout, so either can be rebuilt without disturbing the other. Both share the vcpkg tree and binary cache in this checkout's `Build`.

The worktree sits on a detached `HEAD` at whatever `master` was when it last built. Detached, it leaves `master` free to be checked out here. Claude cannot write to the worktree, so the build and install commands are run by hand or by the weekly script.

Running `cmake` directly in the worktree needs `LADYBIRD_SOURCE_DIR` and `LADYBIRD_MAIN_SOURCE_DIR` set as in the build command. Without them, `Meta/CMake/environment.cmake` looks for vcpkg inside the worktree. `Meta/ladybird.py` sets both itself.

## Release build settings

These are cached in `Build/release/CMakeCache.txt`. The weekly build only changes the version.

| Setting | Why |
|---|---|
| `LADYBIRD_VERSION=<ISO year>.<ISO week>.0` | Any version makes it a release build. It uses the `default` profile instead of `developer`, takes the bundle identifier `org.ladybird.Ladybird` instead of `org.ladybird.Ladybird.Development`, and drops the profile badge from the Dock icon. |
| `LADYBIRD_ENABLE_UPDATE_CHECK=OFF` | Stops update checks against upstream's release feed. It also turns off Sparkle, which would otherwise replace the fork's build with an official release. |
| `BUILD_TESTING=OFF` | The install target builds everything. The tests need a Python environment whose `pip` install fails on networks that inspect HTTPS. Skipping them also makes the build shorter. |
| `CMAKE_INSTALL_PREFIX=~/Projects/ladybird-daily/Build/install` | Keeps the install inside the worktree until it is copied to `/Applications`. |

`cmake --install` on macOS leaves absolute library paths and an invalid code signature in the app. `Meta/package-macos-test-bundle.py` copies the libraries into the bundle, rewrites their paths, signs the app again and checks the signature.

## Profiles

| Build | Profile |
|---|---|
| `/Applications/Ladybird.app` | `default` |
| `./Meta/ladybird.py run` in this checkout | `developer` |

Each profile keeps its data in `~/Library/Application Support/Ladybird/Profiles/<name>` and its settings, bookmarks and site permissions in `~/Library/Preferences/Ladybird/Profiles/<name>`. Passkeys are in the login keychain under "Ladybird Passkeys", shared by every profile. An official Ladybird release would also use the `default` profile, and would replace the fork's app.

The `default` profile started as a copy of `developer`. To copy it again, quit every Ladybird first. This replaces everything in `default`:

```bash
! pgrep -f 'MacOS/ladybird' > /dev/null && rm -rf ~/Library/Application\ Support/Ladybird/Profiles/default ~/Library/Preferences/Ladybird/Profiles/default && rsync -a --exclude 'Ladybird.pid*' --exclude startup.lock --exclude CrashReports ~/Library/Application\ Support/Ladybird/Profiles/developer/ ~/Library/Application\ Support/Ladybird/Profiles/default/ && rsync -a ~/Library/Preferences/Ladybird/Profiles/developer/ ~/Library/Preferences/Ladybird/Profiles/default/ && echo Copied
```

## Adding a feature

1. Branch from `master`. Build and test with `./Meta/ladybird.py run`.
2. Commit as you go. Push the branch with `git push -u origin <branch>` to back it up while it is in progress.
3. When it is finished, rebase it onto `master`, fast-forward `master` to it, and delete the branch locally and on `origin`.
4. Push `master`. The next weekly update builds the feature into the installed browser, or ask Claude to build daily straight away.

## This guide, CLAUDE.md and the skills

This file, `CLAUDE.md` and `.claude/skills/` are committed on `master` with the code. `CLAUDE.md` holds the rules Claude follows in this fork. The `sync-upstream` skill covers merging upstream and writing release notes. The `daily-build` skill covers building, installing and troubleshooting, and holds the weekly script and its launchd job.

Commit a change to any of them straight away. The weekly update skips a checkout with uncommitted changes.

Claude's sandbox cannot write to `.claude/skills/`. Claude drafts skill changes elsewhere and gives a command to copy them in.

## Setting it up again

On a new machine, clone the fork and add `upstream`. This guide, `CLAUDE.md` and the skills come with the clone:

```bash
git clone git@github.com:Scott-McMullan-ABB/ladybird.git ~/Projects/ladybird && git -C ~/Projects/ladybird remote add upstream https://github.com/LadybirdBrowser/ladybird.git && git -C ~/Projects/ladybird remote set-url --push upstream no_push
```

Then create the build worktree:

```bash
git -C ~/Projects/ladybird worktree add --detach ~/Projects/ladybird-daily master && cd ~/Projects/ladybird-daily && ./Meta/ladybird.py build LibCore && LADYBIRD_SOURCE_DIR="$PWD" LADYBIRD_MAIN_SOURCE_DIR="$HOME/Projects/ladybird" cmake -B Build/release -DLADYBIRD_VERSION="$(date +%G.%V).0" -DLADYBIRD_ENABLE_UPDATE_CHECK=OFF -DBUILD_TESTING=OFF -DCMAKE_INSTALL_PREFIX="$PWD/Build/install"
```

The first `Meta/ladybird.py` build creates `Build/release` with the standard settings and sets up vcpkg. The `cmake` call then switches it to a release build. After that, follow the manual weekly update from step 4, then install the automatic weekly update.
