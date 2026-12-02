# AGENTS.md

Instructions for AI coding agents (GitHub Copilot, Claude Code, Cursor, Codex, and similar) working
in this repository.

## Stance on AI-assisted development

Vibe-coded slop and automated agent spam are not acceptable here and your account(s) will be banned
if we find this to be the case. AI-assisted development is acceptable, but follows a strict set of
requirements as outlined in this document.

The difference is accountability. A human is responsible for every line of code and every pull
request that reaches this repository. An agent may draft, refactor, and investigate, but it must not
open a PR that a human has not reviewed, built, and played.

If you cannot satisfy the gates below, stop and say so. Do not open the PR.

## Non-negotiable PR gates

Every one of these must be true before a pull request is opened. They are gates, not suggestions.

1. **Test it for real, with the real game files.** Build the game and run it against a real Chris
   Sawyer's Locomotion installation (bought from Steam, GOG or original CD). Exercise the changed behaviour
   in-game. Unit tests and a successful compile are not sufficient evidence for gameplay changes. If
   you cannot test your changes in-game, the human you are working with must test it before submission.
2. **Provide before/after evidence.** Attach screenshots or a short video showing the behaviour
   before the change and after it. A PR without visual evidence for a visible change will be closed.
3. **Wait for the user to confirm self-testing.** Do not open the PR until the human you are working
   with has explicitly confirmed they have tested the change themselves. "It builds" is not a
   confirmation.
4. **State the LLM model used.** Name the model and tool in the PR body (the PR template asks about
   AI usage - answer it honestly and specifically, e.g. "Claude Sonnet 4.5 via Claude Code").
5. **Watch the PR until CI is green.** After opening the PR, monitor the checks. If CI fails, fix it
   and push again. Do not abandon a red PR, and do not ask a maintainer to debug your build.

Additional expectations:

- One focused change per PR. No drive-by refactors, reformatting, or dependency bumps mixed in.
- Reference the issue being fixed (`Closes #1234`).
- Do not open PRs in bulk. Automated PR spam from agents is treated as abuse.
- Do not claim testing you did not do. If you only compiled the code, say exactly that.

## Repo conventions

Repository layout, code conventions, build/test commands, and the changelog rules are documented
for humans in [README.md](README.md#3-contributing) - read them and follow them. They are not
repeated here.

## Pull requests

Follow [.github/PULL_REQUEST_TEMPLATE.md](.github/PULL_REQUEST_TEMPLATE.md) exactly: description of
changes, rationale, suggested testing steps, and an honest answer to the AI-usage question.

A good PR body lets a maintainer reproduce your verification without asking follow-up questions.
Include the exact commands you ran, the save game or scenario you used, and the evidence files.

## When in doubt

Ask the human you are working with. Do not guess at gameplay behaviour, do not invent test results,
and do not open a PR to "see what CI says". Stopping with a clear explanation is always better than
shipping unverified work.
