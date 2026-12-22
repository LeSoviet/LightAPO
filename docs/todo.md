# LightAPO - Pending Work Checklist

Actionable list of open items discussed for LightAPO and related Light apps. Check items off as they land on `main`.

## In flight

- [x] PR #49 merged: accurate preset action feedback (`Done` / `Cancelled` / `Failed`), separate release test steps, and `$env:SIGN_PFX_BASE64` fix.
- [ ] PR #48 recorder flat tap: add the silence-gap reset fix for `FlatFallback` (local branch `fix/recorder-flat-silence-reset`, commit `bc58655`), re-verify `test_engine` + `test_com` after syncing with `main`, update PR #48 and merge.

## Installer security (Jokz follow-up)

- [ ] Before any elevated write, reject `%ProgramData%\LightAPO` if it is a reparse point / junction or if its owner is not Administrators or SYSTEM; fail with a clear message.
- [ ] Preserve legitimate upgrade folders created by previous installations (owner/ACL check must not reject them).
- [ ] Move `install.log` (transcript) to a path only an administrator can modify.
- [ ] Test fresh install, upgrade from the previous version, and malicious pre-created junction/symlink rejection.
- [ ] Review Jokz's private fix when ready before publishing.

## Presets = complete profile (product decision)

- [ ] Keep the limiter / normalizer inside the preset as part of the complete sound profile: EQ + preamp + bands + limiter/normalizer.
- [ ] Persist limiter/normalizer changes to the active profile so they survive an app restart (or make the unsaved state explicit and prompt to save).
- [ ] Give every bundled preset explicit limiter/normalizer defaults so switching presets is deterministic.
- [ ] Migrate/ignore legacy preset files missing limiter fields without resetting the current limiter unexpectedly on upgrade.
- [ ] Update README / compatibility notes once the preset schema behavior is settled.

## Mixer integration and UI

- [ ] Add a **Mixer** button in the main window (best placement in the header/action area) that opens the existing mixer window; keep tray `Mixer...` entry.
- [ ] Rework the mixer window UI to match the main app theme: palette, typography/text hierarchy, 4/8/12/16 spacing, cards, buttons, combos and sliders.
- [ ] Inspect a mixer screenshot in light and dark themes before finishing.

## LightAPM follow-up (separate repo)

- [ ] Redesign sessions/history so a session is a real play block: start on first action, auto-split after 5 minutes idle, ignore trivial sessions.
- [ ] Store duration from first to last action, active average APM, peak, action totals, and foreground game/process name.
- [ ] Show history summary (best/last/session count) plus recent per-game sessions; highlight new bests.
- [ ] Optional later: full scrollable history window with per-session delete and CSV export.
