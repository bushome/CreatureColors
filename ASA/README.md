# CreatureColors (ASA)

AsaApi plugin that lets players with one Permissions-plugin permission recolor tames owned by them or their tribe.

| Command | What it does |
|---|---|
| `/setcr <region> <color>` | Sets one region (0-5) on the creature you're aiming at. |
| `/savecrt <name>` | Saves the aimed creature's six regions as a template under your EOS ID. If the name exists you are asked to confirm with `/y` or `/n`. |
| `/setcrtaoe <name> [radius]` | Applies the template to your/your tribe's creatures of the same species within the radius (default 300). Larger requests run at `AOE.MaxRadius` with a notice; a radius that isn't a whole number above 0 shows usage. |
| `/listcrt [species]` | Lists your templates. Looking at a creature shows only that species' templates; `/listcrt rex` shows species whose short name contains "rex"; otherwise everything, grouped by species. Long lists are split across numbered chat messages (`List` in config). |
| `/delcrt <name>` | Deletes one of your templates. |

Valid color IDs are 1-100 and 128-254. Regions a species doesn't use (including regions still at 0, which ASA shows as a blank swatch) are stored as 255 and skipped when applying; a template never writes 0.

## Requirements

- AsaApi 2.11 or newer, with the Permissions plugin installed.
- Current Visual C++ runtime files (x64). The plugin is built with the latest Visual Studio and expects the matching runtime; an outdated `msvcp140.dll` can crash the server on the first template request. Updated ASA runtime files are kept at https://github.com/bushome/ASABinaries.

## Build

**Shared API checkout (optional):** the project builds against `extern\AsaApi` by default. To build several plugins against one shared AsaApi checkout instead, set the MSBuild property `AsaApiDir` to that folder, for example in a `Directory.Build.props` placed above the repo; the submodule then doesn't need to be checked out.

1. Clone with the AsaApi submodule: `git submodule add https://github.com/bushome/AsaApi.git extern/AsaApi` (or `git submodule update --init` if you cloned a repo that already has it).
2. Put `AsaApi.lib` in `extern\AsaApi\out_lib\` (from the [AsaApi release](https://github.com/bushome/AsaApi/releases) matching the submodule, or build `extern\AsaApi\AsaApi.sln`).
3. Nothing from Permissions is needed to build: `src\PermissionsApi.h` looks `IsPlayerHasPermission` up in the loaded
   `Permissions.dll` at runtime.
4. Make sure Visual Studio has vcpkg integrated (`vcpkg integrate install`). The manifest pulls `libmariadb`, `sqlite3` and `fmt` and links them statically.
5. Open `CreatureColors.sln`, Release | x64, build. Output lands in `out\`.

## Install

**VC++ runtime:** built with the v145 toolset (Visual Studio 2026) and `_DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR`, the same as AsaApi, so it also runs on servers with an older Visual C++ runtime. If the server crashes inside `std::mutex` or reports a missing `msvcp140.dll` entry point after installing, update the VC++ runtime DLLs in `ShooterGame\Binaries\Win64` (the latest files are in [ASABinaries](https://github.com/bushome/ASABinaries)) or install the current Visual C++ Redistributable (x64).

Each build assembles a ready-to-copy folder at `out\CreatureColors\` containing `CreatureColors.dll`, `CreatureColors.pdb`, `PluginInfo.json`, `config.json`, `config.commented.json`, `THIRD-PARTY-NOTICES.md` and `LICENSE-LGPL-2.1.txt`. Keep the notice file(s) with the DLL
when redistributing the plugin. Copy that folder to `ShooterGame\Binaries\Win64\ArkApi\Plugins\`, then fill in your MariaDB credentials in `config.json`. The plugin reads `config.json`, which has no comments; `config.commented.json` is an annotated copy that explains each setting.

Storage is chosen by `UseMysql`: `true` uses the MariaDB server in `Mysql` (create the database and grant the user access first); `false` uses a local SQLite file, `database\creaturecolors.db` inside the plugin folder by default, with nothing to set up. Either way the plugin creates its table on load.

Running a decay plugin with MariaDB? `docs/decay-cleanup.md` has an optional database trigger that deletes a player's templates when they decay.

**`CreatureColors.Reload`** (admin console as `cheat CreatureColors.Reload`, or RCON) applies a changed `config.json` without a restart:

- Everything is applied at once, also the chat command names and the database settings.
- If the file has a mistake, nothing changes and the reply shows the error.
- If the plugin didn't start because of a mistake in `config.json`, fix the file and reload to start it.
- With changed database settings, a reload while a template request is running is refused; try again a few seconds later. An open overwrite prompt is dropped. The log says whether the new database can be used.

Grant the permission named in `Permission` (set to `Patrons`) to the group(s) that should be able to color. `Permission` can also be a list, such as `["Patrons", "VIP"]`; having any one of them is enough. Only the player's own groups are checked, not tribe groups.

## Things to verify on a test server first

These depend on ASA internals that can shift between game patches:

- **Aim targeting** (`GetAimedActor` with `ECC_GameTraceChannel2`): `/setcr` should pick up the creature under your crosshair at normal interaction range.
- **Unused regions**: a region counts as unused when the game won't colorize it (`GetUsesColorizationRegion`) or it holds 0 (never given a color, shown as a blank swatch). Try `/setcr` on a freshly summoned Raptor's region 2; it should be rejected.
- **Color sync**: colors are written to `ColorSetIndices` and pushed with `ForceUpdateColorSets`. Check that other players see the change without relogging, and that it survives a cryopod round trip and a server restart.
