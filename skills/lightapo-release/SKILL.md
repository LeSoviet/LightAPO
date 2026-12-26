---
name: lightapo-release
description: 'Prepare and publish a LightAPO release - bump version, build, test, package, update backup, install locally, commit, tag, push and publish GitHub release assets. Use when the user asks to prepare/publish a release or push a release tag. Plain compilation is not a release; use the engineering/UI workflow instead.'
---

# LightAPO Release

## Steps

1. **Bump version** in `src/common/app_version.h` only:
   - `LIGHTAPO_VERSION_MAJOR/MINOR/PATCH`
   - `LIGHTAPO_VERSION_ANSI` (e.g. `"1.2.4"`)
   - `LIGHTAPO_VERSION_WIDE` (e.g. `L"1.2.4"`)
   The GUI title, setup VERSIONINFO and uninstall registry version all consume this header.
2. **Build + test + package + local install**:
   ```powershell
   .\scripts\release-local.ps1 -BackupDir <backup-directory>
   ```
   This runs `scripts\build.bat`, `build\test_engine.exe` and `build\test_com.exe`, creates `LightAPO-v<version>-win64.zip`, `LightAPO-Setup.exe` and their `.sha256` files in the backup directory, syncs source/docs/build into it, and installs the exact build locally (accept UAC). The script verifies the installed executable hash matches the build.
   - Use `-NoInstall` if local installation is not wanted.
   - Without `-BackupDir`, package output goes to `dist/`.
3. **Verify**:
   - Installed executable matches `build\LightAPO.exe` hash.
   - Window title shows `LightAPO v<version>`.
   - Installed uninstaller version matches `<version>`.
   - `git status` only contains intended release changes.
4. **Commit, tag, publish** (only when explicitly requested):
   ```powershell
   git status --porcelain   # must list ONLY the intended release paths; stop and sort out anything else first
   git add src\common\app_version.h src\setup\setup.manifest   # plus any other intended release files, listed explicitly — never `git add -A`
   git commit -m "chore(release): v<version>"   # Conventional Commits, English, imperative, lowercase
   git tag v<version>
   git push origin main   # explicit release request authorizes the direct-to-main push (exception to the branch-first git rule)
   git push origin v<version>
   ```
   Pushing the tag triggers `.github/workflows/release.yml`, which builds, tests, signs (when secrets exist), attests and publishes the release assets. It is idempotent: if the release already exists (for example a local upload), it uploads the workflow-built assets with `--clobber` instead of failing. Prefer letting the workflow publish; if publishing locally before the workflow runs, use the same asset names so the workflow can replace them.
5. Confirm `git status` is clean, the Release workflow run for the tag succeeds and release assets exist (`gh release view v<version>`).

## Pitfalls

- Rebuilding without reinstalling leaves the previous version on the user's machine; always use `release-local.ps1` or rerun the setup.
- Setup embeds `scripts\install.ps1`, `scripts\uninstall.ps1`, all bundled profiles and version resources at build time; edit/recompile in the right order. `scripts\build.bat setup` compiles `src\setup\setup.cpp` with `src\gui\ui_text.cpp` and `src\setup\setup.manifest`; keep `setup.manifest` version in sync with `app_version.h`.
- Installer UI must stay asInvoker and auto-continue after UAC via internal `--auto-install` / `--auto-uninstall` (elevated process runs and shows Done directly; no second Install click). The app launches unelevated only on the Finish click of a successful Done page (not from `perform_install`, not on Done X-close, never in `--quiet`/unattended). Injection target (`-Target all|selected`) is persisted in `HKLM\SOFTWARE\LightAPO`; do not make it decorative.
- Do not add personal presets to `resources\profiles`.
- Do not put local user paths, backup drive paths or machine-specific directories in repo files or release notes.
