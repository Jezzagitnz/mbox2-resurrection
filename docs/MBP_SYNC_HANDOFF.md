# MacBook Pro sync handoff

**Purpose:** Safely reconcile the GitHub-first Mbox 2 work with the existing MacBook Pro checkout when it is available again.

**Remote:** `git@github.com:Jezzagitnz/mbox2-resurrection.git`  
**Working branch:** `mbox2-matt-integration`  
**PR:** [#31 — draft, open, unmerged](https://github.com/Jezzagitnz/mbox2-resurrection/pull/31)

## Important: do not pull blindly

The MacBook checkout previously had local changes and at least one local commit not represented in the GitHub-first branch. This handoff intentionally starts with inspection only. Do not run `reset --hard`, `clean -fd`, force-push, or overwrite local files.

## 1. Inspect the existing checkout

From the repository directory:

```bash
git status --short --branch
git branch --show-current
git log --oneline --decorate -8
git remote -v
```

If the checkout is not the Mbox 2 resurrection repository, stop and locate the correct repository rather than applying these instructions to another project.

## 2. Fetch remote metadata without changing the worktree

```bash
git fetch origin
git status --short --branch
git log --oneline --left-right --graph HEAD...origin/mbox2-matt-integration
```

This fetches refs only; it does not merge, rebase, or overwrite local files.

## 3. Preserve local work before reconciliation

If `git status` reports modified or untracked files, inspect and make a separate backup before any integration. Do not assume those changes are represented on GitHub.

If the local branch contains commits not on the remote, preserve them on a clearly named backup branch before deciding how to integrate. Confirm the current branch and commit before creating that backup. Do not force-push the existing branch.

## 4. Review the remote changes

The GitHub-first work is on `mbox2-matt-integration`. Review PR #31 and compare the remote branch with the local branch before choosing merge, rebase, or cherry-pick. The PR remains draft and must not be merged as part of syncing.

Current work includes:
- C/C++ transport ABI and capture/playback ring primitives and tests;
- side-effect-free Mbox startup sequence model;
- strict Mavericks handshake response classification;
- source research, descriptor audit tooling, and original-driver static collection tooling.

## 5. Validate locally

After reconciliation, configure and build the host-independent protocol tests in a fresh build directory, then run CTest. Example:

```bash
cmake -S protocol -B /tmp/mbox2-protocol-build
cmake --build /tmp/mbox2-protocol-build
ctest --test-dir /tmp/mbox2-protocol-build --output-on-failure
```

This is a host-side protocol-core test only. It is not a macOS AudioServerPlugIn build, USB test, or hardware initialisation test.

## 6. Hardware boundary

Do not connect this sync step to USB operations. Do not change SIP or Startup Security. Do not use DriverKit, kernel extensions, USB seize, reset, or re-enumeration. Any future hardware test must be a separately reviewed step with explicit approval.

## Evidence boundary

The GitHub Actions results validate the CI jobs that actually ran. They do not establish that the code has been built on the M1 Pro MacBook, that the proprietary Mavericks binary has been freshly disassembled, or that the Mbox 2 has been initialised.

## 7. GitHub-first snapshot (15 December 2026)

At the time this handoff was refreshed:

- PR #31 is open, draft and unmerged.
- Branch head before this handoff refresh: `9209e0796a28ce157fb1cfe018d8a3e6f4c587d3`.
- The Protocol core tests pull-request workflow run #108 completed successfully.
- The Mbox 2 descriptor audit pull-request workflow run #151 completed successfully.
- The descriptor audit is a saved-descriptor parser check; it does not open the Mbox or verify a live descriptor capture.
- The protocol suite includes the C/C++ ABI checks, capture/playback ring tests, startup sequence tests, and the threaded ring stress tests.

The next commit created by refreshing this handoff will itself require its own Actions results. Re-check the PR head and latest run conclusions before treating this snapshot as current. Never use this recorded SHA as a reason to overwrite or reset the local checkout.
