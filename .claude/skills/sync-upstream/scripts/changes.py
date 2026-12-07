#!/usr/bin/env python3
import argparse
import collections
import subprocess
import sys


def git(*args):
    result = subprocess.run(["git", *args], capture_output=True, text=True)
    if result.returncode != 0:
        sys.exit(f"git {' '.join(args[:2])} failed: {result.stderr.strip()}")
    return result.stdout


def commits(old, new, paths=None):
    args = ["log", "--no-merges", "--reverse", "--format=%h%x09%cs%x09%s", f"{old}..{new}"]
    if paths:
        args += ["--", *paths]
    return [line.split("\t", 2) for line in git(*args).splitlines() if line]


def area_of(subject):
    area, separator, rest = subject.partition(": ")
    if not separator or not area or " " in area:
        return "Other", subject
    return area, rest


def print_limited(lines, limit):
    shown = lines if limit <= 0 else lines[:limit]
    for line in shown:
        print(line)
    if len(shown) < len(lines):
        print(f"... and {len(lines) - len(shown)} more")


def main():
    parser = argparse.ArgumentParser(
        description="Group the commits between two revisions by the area their subject names."
    )
    parser.add_argument("old")
    parser.add_argument("new")
    parser.add_argument(
        "--branch",
        action="append",
        default=[],
        help="Also list upstream commits that touch files this branch changes. Repeatable.",
    )
    parser.add_argument(
        "--max-per-area", type=int, default=0, help="List at most this many subjects per area. 0 lists all."
    )
    args = parser.parse_args()

    rows = commits(args.old, args.new)
    if not rows:
        print("No new commits.")
        return

    dates = sorted(date for _, date, _ in rows)
    print(f"Range: {git('rev-parse', '--short', args.old).strip()}..{git('rev-parse', '--short', args.new).strip()}")
    print(f"Commits: {len(rows)} ({dates[0]} to {dates[-1]})")

    old_time = int(git("log", "-1", "--format=%ct", args.old).strip())
    tags = git(
        "for-each-ref",
        "--sort=creatordate",
        "--format=%(creatordate:unix)%09%(creatordate:short)%09%(refname:short)",
        "refs/tags",
    )
    recent = [
        f"{name} ({date})"
        for stamp, date, name in (line.split("\t") for line in tags.splitlines() if line)
        if int(stamp) > old_time
    ]
    print(f"Release tags since then: {', '.join(recent) if recent else 'none'}")

    groups = collections.defaultdict(list)
    for sha, _, subject in rows:
        area, rest = area_of(subject)
        groups[area].append(f"{sha} {rest}")
    ordered = sorted(groups.items(), key=lambda item: (-len(item[1]), item[0]))

    print("\nCommits per area:")
    for area, lines in ordered:
        print(f"{len(lines):6}  {area}")

    for area, lines in ordered:
        print(f"\n== {area} ({len(lines)})")
        print_limited(lines, args.max_per_area)

    for branch in args.branch:
        base = git("merge-base", branch, args.new).strip()
        files = git("diff", "--name-only", base, branch).split()
        print(f"\n== Upstream commits touching files that {branch} changes ({len(files)} files)")
        if not files:
            print("The branch changes no files.")
            continue
        touching = commits(args.old, args.new, files)
        if not touching:
            print("None.")
            continue
        print_limited([f"{sha} {subject}" for sha, _, subject in touching], args.max_per_area)


if __name__ == "__main__":
    main()
