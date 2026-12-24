# CreatureColors (ASE)

ArkServerApi (3.56) plugin that lets players with one Permissions-plugin permission recolor tames owned by them or their tribe.

| Command | What it does |
|---|---|
| `/setcr <region> <color>` | Sets one region (0-5) on the creature you're aiming at. |
| `/savecrt <name>` | Saves the aimed creature's six regions as a template under your SteamID. If the name exists you are asked to confirm with `/y` or `/n`. |
| `/setcrtaoe <name> [radius]` | Applies the template to your/your tribe's creatures of the same species within the radius (default 300). Larger requests run at `AOE.MaxRadius` with a notice; a radius that isn't a whole number above 0 shows usage. |
| `/listcrt [species]` | Lists your templates. Looking at a creature shows only that species' templates; `/listcrt rex` shows species whose short name contains "rex"; otherwise everything, grouped by species. Long lists are split across numbered chat messages (`List` in config). |
| `/delcrt <name>` | Deletes one of your templates. |

Valid color IDs are 1-100 and 201-226. Color 227, which some mutated creatures carry, is kept when a template is saved and applied, but can't be set with `/setcr`. Regions a species doesn't use (flagged by the game, or still at 0 because the species never paints them) are stored as 255 and skipped when applying; a template never writes 0.

## Requirements

- ArkServerApi 3.56, with the Permissions plugin that ships with it.
- Current Visual C++ 2015-2022 runtime (x64), installed system-wide and in the server's `Win64` folder if it carries its own copies. The plugin is built with the latest Visual Studio and expects the matching runtime; an outdated `msvcp140.dll` can crash the server on the first template request.

## Build

**Shared API checkout (optional):** the project builds against `extern\AseApi` by default. To build several plugins against one shared AseApi checkout instead, set the MSBuild property `AseApiDir` to that folder, for example in a `Directory.Build.props` placed above the repo; the submodule then doesn't need to be checked out.

1. Put the AseApi source in `extern\AseApi`: `git clone https://github.com/bushome/AseApi-Aquatica.git extern/AseApi`. Its `out_lib\ArkApi.lib` is used as is; you don't build the API. (The fork's `main` branch is AseApi 3.56 for the Aquatica build.)
2. Nothing from Permissions is needed to build: `src\PermissionsApi.h` looks its functions up in the loaded `Permissions.dll`
   at runtime.
3. Make sure Visual Studio has vcpkg integrated (`vcpkg integrate install`). The manifest pulls `libmariadb` and `sqlite3` and links them statically. fmt isn't needed: ArkServerApi bundles its own.
4. Open `CreatureColors.sln`, Release | x64, build. Output lands in `out\`.

## Install

**VC++ runtime:** built with the v145 toolset (Visual Studio 2026) and `_DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR`, so it also runs on servers with an older Visual C++ runtime. If the server crashes inside `std::mutex` or reports a missing `msvcp140.dll` entry point after installing, install the current Visual C++ Redistributable (x64).

Each build assembles a ready-to-copy folder at `out\CreatureColors\` containing `CreatureColors.dll`, `CreatureColors.pdb`, `PluginInfo.json`, `config.json`, `config.commented.json`, `THIRD-PARTY-NOTICES.md` and `LICENSE-LGPL-2.1.txt`. Keep the notice file(s) with the DLL
when redistributing the plugin. Copy that folder to `ShooterGame\Binaries\Win64\ArkApi\Plugins\`, then fill in your MariaDB credentials in `config.json`. The plugin reads `config.json`, which has no comments; `config.commented.json` is an annotated copy that explains each setting.

Storage is chosen by `UseMysql`: `true` uses the MariaDB server in `Mysql` (create the database and grant the user access first); `false` uses a local SQLite file, `database\creaturecolors.db` inside the plugin folder by default, with nothing to set up. Either way the plugin creates its table on load.

Running a decay plugin with MariaDB? `docs/decay-cleanup.md` has an optional database trigger that deletes a player's templates when they decay.

**`CreatureColors.Reload`** (admin console as `cheat CreatureColors.Reload`, or RCON) applies a changed `config.json` without a restart:

- Everything is applied at once, also the chat command names and the database settings.
- If the file has a mistake, nothing changes and the reply shows the error.
- If the plugin didn't start because of a mistake in `config.json`, fix the file and reload to start it.
- With changed database settings, a reload while a template request is running is refused; try again a few seconds later. An open overwrite prompt is dropped. The log says whether the new database can be used.

Grant the permission named in `Permission` (set to `Patrons`) to the group(s) that should be able to color. `Permission` can also be a list, such as `["Patrons", "VIP"]`; having any one of them is enough. Only the player's own groups are checked, not tribe groups. On ASE the Permissions plugin reports a tribe's groups as the player's own, so the plugin leaves out any group the player's tribe is in; don't add tribes to the group that holds this permission.

## Things to verify on a test server first

- **Aim targeting** (`GetAimedActor` with `ECC_GameTraceChannel2`): `/setcr` should pick up the creature under your crosshair at normal interaction range.
- **Unused regions**: `/setcr 2 <color>` on an untouched Raptor should be refused (its region 2 holds 0).
- **Dye colors**: `/setcr 0 210` should apply (IDs above 127 are read and written unsigned).
- **Color sync**: other players see the change without relogging, and it survives a cryopod round trip.
- **Permission filter**: a player in `Patrons` personally can use the commands; a tribemate who isn't can't, even if the tribe were added to a group.
