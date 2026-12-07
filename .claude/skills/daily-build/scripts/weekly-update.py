#!/usr/bin/env python3
#
# Copyright (c) 2026, Scott McMullan
#
# SPDX-License-Identifier: BSD-2-Clause
#
# Runs the fork's weekly update unattended: merge upstream into master, push, then build and install the app.

from __future__ import annotations

import argparse
import datetime
import fcntl
import os
import re
import shutil
import signal
import subprocess
import sys
import time

from pathlib import Path

APP = Path("/Applications/Ladybird.app")
APP_EXECUTABLE = APP / "Contents/MacOS/ladybird"
IDLE_BEFORE_QUIT = 15 * 60
IDLE_CHECK_INTERVAL = 5 * 60
LONGEST_WAIT_FOR_IDLE = 12 * 60 * 60
LONGEST_WAIT_FOR_QUIT = 2 * 60


class Stop(Exception):
    pass


class Update:
    def __init__(self, repo: Path, log):
        self.repo = repo
        self.worktree = repo.with_name(repo.name + "-daily")
        self.state_dir = repo / "Build/weekly-update"
        self.log = log
        self.notes = []

    def say(self, message: str):
        self.log.write(f"[{datetime.datetime.now():%H:%M:%S}] {message}\n")
        self.log.flush()

    def run(self, command, cwd=None, check=True, env=None) -> subprocess.CompletedProcess:
        self.say("$ " + " ".join(str(part) for part in command))
        result = subprocess.run(command, cwd=cwd or self.repo, env=env, text=True, capture_output=True)
        for output in (result.stdout, result.stderr):
            if output.strip():
                self.log.write(output if output.endswith("\n") else output + "\n")
        self.log.flush()
        if check and result.returncode != 0:
            raise Stop(f"`{' '.join(str(part) for part in command)}` failed")
        return result

    def run_streamed(self, command, cwd, env):
        self.say("$ " + " ".join(str(part) for part in command))
        if subprocess.run(command, cwd=cwd, env=env, stdout=self.log, stderr=subprocess.STDOUT).returncode != 0:
            raise Stop(
                f"The build failed at `{' '.join(str(part) for part in command)}`. The installed app is unchanged."
            )

    def git(self, *args, check=True, cwd=None) -> str:
        return self.run(["git", *args], cwd=cwd, check=check).stdout.strip()

    def git_succeeds(self, *args) -> bool:
        return self.run(["git", *args], check=False).returncode == 0

    def ref_exists(self, ref: str) -> bool:
        return self.git_succeeds("rev-parse", "-q", "--verify", ref)

    def operation_in_progress(self) -> str | None:
        git_dir = Path(self.git("rev-parse", "--absolute-git-dir"))
        for marker, operation in (
            ("rebase-merge", "rebase"),
            ("rebase-apply", "rebase"),
            ("CHERRY_PICK_HEAD", "cherry-pick"),
            ("MERGE_HEAD", "merge"),
            ("REVERT_HEAD", "revert"),
        ):
            if (git_dir / marker).exists():
                return operation
        return None

    def check_safe_to_start(self):
        if self.git("status", "--porcelain", "--untracked-files=no"):
            raise Stop(f"Skipped: {self.repo} has uncommitted changes.")
        if operation := self.operation_in_progress():
            raise Stop(f"Skipped: a {operation} is in progress in {self.repo}.")

        worktrees = self.git("worktree", "list", "--porcelain").split("\n\n")
        build_worktree = next((entry for entry in worktrees if entry.startswith(f"worktree {self.worktree}\n")), None)
        if build_worktree is None:
            raise Stop(f"Skipped: there is no worktree at {self.worktree}.")
        if "\nbranch refs/heads/master" in build_worktree:
            raise Stop(
                f"Skipped: {self.worktree} has master checked out. Run `git -C {self.worktree} checkout --detach`."
            )
        if self.git("status", "--porcelain", "--untracked-files=no", cwd=self.worktree):
            raise Stop(f"Skipped: {self.worktree} has uncommitted changes.")

    def merge_upstream(self):
        self.original_head = self.git("symbolic-ref", "-q", "--short", "HEAD", check=False) or self.git(
            "rev-parse", "HEAD"
        )
        self.old_master = self.git("rev-parse", "master")
        self.git("fetch", "upstream")
        old_upstream = self.git("merge-base", "master", "upstream/master")
        new_upstream = self.git("rev-parse", "upstream/master")
        self.upstream_commits = int(self.git("rev-list", "--count", f"{old_upstream}..{new_upstream}"))
        self.say(f"upstream: {old_upstream}..{new_upstream}, {self.upstream_commits} commits")
        if self.upstream_commits == 0:
            return

        try:
            if self.original_head != "master":
                self.git("checkout", "-q", "master")
            if not self.git_succeeds("merge", "--no-edit", "upstream/master"):
                raise Stop("Stopped: upstream conflicts with your changes. Nothing changed. Ask Claude to sync.")
        except BaseException:
            self.say("Putting master back as it was")
            if operation := self.operation_in_progress():
                self.git(operation, "--abort", check=False)
            self.git("checkout", "-q", "-f", "--detach", check=False)
            self.git("update-ref", "refs/heads/master", self.old_master, check=False)
            self.git("checkout", "-q", "-f", self.original_head, check=False)
            raise
        if self.original_head != "master":
            self.git("checkout", "-q", self.original_head)

    def push(self):
        env = os.environ | {"GIT_SSH_COMMAND": "ssh -o BatchMode=yes -o ConnectTimeout=30"}
        if self.run(["git", "push", "origin", "master"], check=False, env=env).returncode != 0:
            self.notes.append("Pushing to GitHub failed, so the fork on GitHub is behind. The log has the error.")
        else:
            self.say("Pushed master")

    def installed_tree_file(self) -> Path:
        return self.state_dir / "installed-tree"

    def needs_build(self) -> bool:
        master_tree = self.git("rev-parse", "master^{tree}")
        file = self.installed_tree_file()
        return not (APP.exists() and file.exists() and file.read_text().strip() == master_tree)

    def build(self):
        self.git("checkout", "-q", "--detach", "master", cwd=self.worktree)
        self.built_tree = self.git("rev-parse", "HEAD^{tree}", cwd=self.worktree)
        year, week, _ = datetime.date.today().isocalendar()
        self.version = f"{year}.{week:02d}.0"
        env = os.environ | {"LADYBIRD_SOURCE_DIR": str(self.worktree), "LADYBIRD_MAIN_SOURCE_DIR": str(self.repo)}
        self.run_streamed(["cmake", "-B", "Build/release", f"-DLADYBIRD_VERSION={self.version}"], self.worktree, env)
        shutil.rmtree(self.worktree / "Build/install", ignore_errors=True)
        self.run_streamed(["./Meta/ladybird.py", "install"], self.worktree, env)
        self.run_streamed(
            [
                sys.executable,
                "Meta/package-macos-test-bundle.py",
                "--build-dir",
                "Build/release",
                "--install-dir",
                "Build/install",
                "--output",
                "Build/Ladybird.tar.gz",
            ],
            self.worktree,
            env,
        )

    def ladybird_processes(self) -> list[tuple[int, str]]:
        processes = []
        for line in subprocess.run(["ps", "-axo", "pid=,args="], text=True, capture_output=True).stdout.splitlines():
            pid, _, arguments = line.strip().partition(" ")
            executable = arguments.strip().split(" ", 1)[0]
            if executable.startswith(f"{APP}/"):
                processes.append((int(pid), executable))
        return processes

    def idle_seconds(self) -> int:
        output = subprocess.run(["ioreg", "-c", "IOHIDSystem"], text=True, capture_output=True).stdout
        match = re.search(r'"HIDIdleTime" = (\d+)', output)
        return int(match.group(1)) // 1_000_000_000 if match else 0

    def install(self):
        install_command = f"rm -rf {APP} && ditto {self.worktree}/Build/install/bundle/Ladybird.app {APP}"
        was_running = bool(self.ladybird_processes())
        if was_running:
            # A run that macOS delayed until the Mac woke may find Scott at the keyboard, so wait until the Mac is idle.
            give_up_at = time.monotonic() + LONGEST_WAIT_FOR_IDLE
            while self.ladybird_processes() and self.idle_seconds() < IDLE_BEFORE_QUIT:
                if time.monotonic() > give_up_at:
                    raise Stop(f"Built, but Ladybird stayed in use. Quit it, then run `{install_command}`.")
                self.say("Waiting for the Mac to be idle before quitting Ladybird")
                time.sleep(IDLE_CHECK_INTERVAL)
            was_running = bool(self.ladybird_processes())

        if was_running:
            # Ladybird saves its session on SIGTERM, and restores it on the next launch.
            for pid, executable in self.ladybird_processes():
                if executable == str(APP_EXECUTABLE):
                    self.say(f"Sending SIGTERM to {pid}")
                    os.kill(pid, signal.SIGTERM)
            give_up_at = time.monotonic() + LONGEST_WAIT_FOR_QUIT
            while self.ladybird_processes():
                if time.monotonic() > give_up_at:
                    raise Stop(f"Built, but Ladybird did not quit. Quit it, then run `{install_command}`.")
                time.sleep(2)

        self.say(f"Installing {APP}")
        shutil.rmtree(APP, ignore_errors=True)
        self.run(["ditto", self.worktree / "Build/install/bundle/Ladybird.app", APP])
        self.installed_tree_file().write_text(self.built_tree + "\n")
        if was_running:
            self.run(["open", APP], check=False)

    def update(self, merge_only: bool) -> str:
        self.check_safe_to_start()
        self.merge_upstream()

        if self.upstream_commits:
            summary = f"Merged {self.upstream_commits} upstream commits."
        else:
            summary = "Upstream had nothing new."
        if merge_only:
            return summary

        self.push()
        if not self.needs_build():
            return summary + " The installed app already has this code."
        self.build()
        self.install()
        return summary + f" Installed {self.version}."


def notify(message: str):
    def quoted(text: str) -> str:
        return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'

    subprocess.run(
        ["osascript", "-e", f'display notification {quoted(message)} with title "Ladybird weekly update"'],
        capture_output=True,
    )


def main() -> int:
    parser = argparse.ArgumentParser(description="Run the fork's weekly update.")
    parser.add_argument(
        "--merge-only", action="store_true", help="merge upstream into master, then stop before pushing"
    )
    args = parser.parse_args()

    script_dir = Path(__file__).resolve().parent
    repo = Path(
        subprocess.run(
            ["git", "rev-parse", "--show-toplevel"], cwd=script_dir, text=True, capture_output=True, check=True
        ).stdout.strip()
    )
    state_dir = repo / "Build/weekly-update"
    state_dir.mkdir(parents=True, exist_ok=True)

    lock = open(state_dir / "lock", "w")
    try:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        print("Another weekly update is running.", file=sys.stderr)
        return 1

    log_path = state_dir / f"{datetime.datetime.now():%Y-%m-%d-%H%M}.log"
    with open(log_path, "w") as log:
        update = Update(repo, log)
        try:
            summary = update.update(args.merge_only)
            status = 0
        except Stop as stop:
            summary = str(stop)
            status = 1
        except Exception as error:
            update.say(f"Unexpected error: {error!r}")
            summary = f"Failed unexpectedly. See {log_path}."
            status = 1
        message = " ".join([summary, *update.notes])
        update.say(message)

    print(message)
    notify(message)
    return status


if __name__ == "__main__":
    sys.exit(main())
