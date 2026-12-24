# Instructions for Claude

This repository is the Flight Radar project by Maarten (@Remotev2) and Mick (@MVelden1): a live ADS-B aircraft radar on a Waveshare ESP32-S3-Touch-LCD-2.1 round display. See README.md for the overview and the project board for planned work.

## Rules

- Never add `Co-Authored-By` trailers or any other Claude attribution to commits or pull requests. Commits must be authored by the person who asked.
- Never push directly to `main`. Work on a branch and open a pull request.
- Link pull requests to their issue with `Closes #nr` in the description.
- When you have changed files for an issue, open the pull request yourself with `gh pr create` (not as a draft): an English title, a short summary of what changed and `Closes #nr`. First check with `gh pr list` whether a PR for that issue already exists; if so, push to its branch instead of opening a new one.
- Do not push a branch or open a pull request when nothing changed.
- Never commit secrets. Wi-Fi credentials and API keys only go in `firmware/include/secrets.h`, which is ignored by Git.
- Only use the hardware that is on the board itself. No extra sensors or modules.
- Write code, comments, commit messages and documentation in English.
- Do not use em dashes or en dashes in any text. Use a comma, colon or period instead.
- @claude on GitHub cannot change `.github/workflows`. If a change there is needed in such a run, put the full file content in the pull request description and say where it must go, so the user can apply it by hand. This limit applies only to @claude on GitHub: a Claude Code session on Mick's or Maarten's own PC can change workflow files.

## Plain-language summary in every pull request

Mick and Maarten steer the project but do not read C++. Every pull request description starts with a short plain-language explanation in Dutch (the only exception to the English rule). Do not put a heading above it; just start with the text:

- What you can now see or do that you could not before, in two to four short sentences.
- How it works in broad lines, without code, function names or jargon. If a technical term is unavoidable, explain it in a few words.
- What they should check in the preview or on the board.

Also do this when you reply on an issue or pull request after finishing a task.

## UI code and the browser preview

The UI runs in a simulator (`simulator/`) that is published as a browser preview for every pull request. To keep that working:

- Code in `firmware/src/ui` must not include `Arduino.h` or use Arduino types such as `String`. Screens get their data as plain structs, for example `Aircraft` from `model/aircraft.h`.
- Add every new UI source file to `UI_SOURCES` in `simulator/CMakeLists.txt`.
- When a screen needs data that only exists on the board, give the simulator mock data in `simulator/main.cpp`, so the screen shows something realistic in the preview.
- Mention in the Dutch explanation what to look at in the preview.

## Using @claude on GitHub

Mention `@claude` in an issue, a PR comment or a PR review. The workflow in `.github/workflows/claude.yml` runs on the Claude subscription of whoever wrote the comment. How each of us adds a token is in README.md, section "Using @claude on GitHub".

## When a story is done, board tests and unverified work

A story (issue) is done when everything that can be checked on a PC is checked: it builds in CI, the native tests pass and, for UI work, it looks right in the browser preview or the simulator.

Checks that need the real board are not part of the story. They go into a board test task:

- A board test task is an issue with the label `testen-op-bord`, no milestone, and a title `Tnn <onderwerp>` in Dutch, where `nn` is the order in which to test (T01 is flashing and booting the board). There is one task per area (for example Wi-Fi, time sync), not one per story.
- It lists the stories it belongs to under `## Hoort bij`, links its section in `docs/system-testing.md` and has a checklist under `## Checks`.
- The project board view "Testen op het bord" shows these tasks in order.

Claude has no memory between runs. Only what is in the repository or in an issue exists for the next run, so follow these rules whenever something could not be checked (no `pio run`, no board, no radio, no display):

1. Every new feature, and every check that could not be done, gets an entry in `docs/system-testing.md` in the same pull request: what to test, how to test it, the expected result and the board test task it belongs to.
2. Run `gh issue list --label testen-op-bord` first. If a task for that area exists, add the checks to its checklist and the story to `## Hoort bij`. Otherwise create a new task in the format above, with the next free `T` number. Never create duplicates.
3. Update the related documentation (`README.md`, `docs/`) in the same pull request, so code and docs merge together.
4. State in the pull request description what was and was not verified, and which board test task covers the rest.
5. When a check is verified on the board, tick it in the task and remove it from the document. Close the task when all its checks pass.

## Releases

- `main` is always the next release. A release in testing has a branch `release/vX.Y`, such as `release/v0.1`. Only fixes for that release go there, through a pull request with that branch as base, and each fix is merged back into `main` (as in #210). The build and native tests also run for those pull requests (`.github/workflows/build.yml`).
- The milestone of an issue says in which release it goes: see "Roadmap" in README.md. Work on issues of the next release first. Give a new issue the milestone of the release it belongs to, and ask Mick or Maarten when that is not clear. Board test tasks (`Tnn`) get no milestone; list them in the release issue instead.
- Before a release, go through its release issue (title `Release vX.Y.Z`): the checklist and the board tests in it must be done, or moved to a later release by Mick or Maarten.
- A release tag must be on `main` or on a `release/*` branch. `.github/workflows/release.yml` refuses other tags.
