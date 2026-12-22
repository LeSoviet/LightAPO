# LightAPO - Pending Work Checklist

Actionable list of open items for LightAPO. Check items off as they land on `main`.

## In flight

- [x] PR #49 merged: accurate preset action feedback (`Done` / `Cancelled` / `Failed`), separate release test steps, and `$env:SIGN_PFX_BASE64` fix.
- [x] PR #48 merged: `fix(recorder): reset flat fallback after silence` (`bc58655`) included in `ab56058`; `test_engine` and `test_com` pass.

## Installer security (Jokz follow-up)

- [x] Before any elevated write, reject `%ProgramData%\LightAPO` if it is a reparse point / junction or if its owner is not Administrators or SYSTEM; fail with a clear message.
- [x] Preserve legitimate upgrade folders created by previous installations (owner/ACL check accepts the existing Administrators-owned folder).
- [x] Move `install.log` (transcript) to an administrator-only Windows Logs path; diagnostics reads the new path with legacy fallback.
- [x] Test fresh install, upgrade from the previous version, and malicious pre-created junction/symlink rejection. (Parser + helper checks; full elevated install smoke not run locally.)
- [x] Security report resolved locally; no need to wait for Jokz's private fix.

## Presets = complete profile (product decision)

- [x] Keep the limiter / normalizer inside the preset as part of the complete sound profile: EQ + preamp + bands + limiter/normalizer.
- [x] Limiter/normalizer edits follow the same explicit Save/Ignore flow as EQ changes (profile `*` marker + Save floppy writes the complete profile).
- [x] Give every bundled preset explicit limiter/normalizer defaults so switching presets is deterministic.
- [x] Legacy preset files missing limiter fields load the stable defaults without extra migration.
- [x] Update README feature description to state that presets are full profiles.

## Mixer integration and UI

- [x] Add a **Mixer** button in the main window peak meter card (left of the L/R bars, vertically centered) that opens the existing mixer window; tray `Mixer...` entry kept.
- [x] Rework the mixer window UI to match the main app theme: card header, variable fonts/text hierarchy, circular fader thumbs, 4/8/12/16 spacing, cards, buttons and theme colors.
- [x] Render app icons crisply with alpha transparency from the shell image list; show a desktop computer icon for System sounds.
- [x] Mixer uses the shared theme palette and reloads it on system theme changes via `mixer_set_theme`.
