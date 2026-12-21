# Enhancement process

Each enhancement gets a GitHub issue and a short design record in this folder.

## Steps

1. **Issue.** Open a GitHub issue with the `enhancement` label describing the problem and the proposed solution.
2. **Record.** Copy [TEMPLATE.md](./TEMPLATE.md) to `NNN-short-name.md` (next free number) and fill it in. Link the issue. Keep it short.
3. **Branch.** Simple enhancements go straight on `main`. Complex or risky enhancements use a `feature/NNN-short-name` branch. Merge back to `main` when the user has tested it. Delete the branch after merging.
4. **Version.** Bump `CT_FW_VERSION` in `lib/Globals/src/config.h`: minor for each enhancement (0.5.3 to 0.6.0), patch for fixes. Tag releases (`vX.Y.Z`).
5. **Logic and tests.** Put control logic in a pure library under `lib/` with no Arduino or ESP calls. Add Unity tests under `test/` and run the `native` environment.
6. **Log.** Add a row to `docs/decisions.md` (decision, alternatives, reason, what is still unverified) and update `docs/design.md` where the design changed.
7. **Verify.** Build the firmware with zero project warnings. Record what was compiled, unit tested, and verified on hardware. The user flashes the board.
8. **Commit.** Commit only when the user asks. Reference the enhancement number and issue in the message.
9. **Close the issue.** Put `Closes #NNN` in the commit message (for `main`) or in the pull request description (for a `feature/` branch). GitHub closes the issue when that commit or PR reaches `main`. Keywords on other branches do nothing. The issue must be in the same repository, and the keyword must sit directly before the number. Check the message before pushing, because the push triggers the close.

## Template

See [TEMPLATE.md](./TEMPLATE.md).
