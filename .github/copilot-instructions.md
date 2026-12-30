# Copilot Instructions for C++ DLL Build Reviews (workspace/src)

These instructions guide Copilot reviews for C/C++ changes under this source tree.

## Read first: this repo is a submodule
- This repository (`coldice-remastered`) is checked out as the `workspace/src` submodule of the parent `hl-mods` repo. It is a separate git repository, and its pull requests contain only game code.
- Context docs (`workspace/ai/*.md`, `workspace/plan/*.md`), `redist/` files (readme, changelog, `server_commands.txt`, `settings.scr`, titles, manifests), localization overlays, assets and the Grave Bot live in other repositories. They change in a separate parent PR that also bumps this submodule's pointer. You cannot see that PR.
- So never flag a PR here for missing doc, readme, changelog, manifest, localization or bot changes. Do not ask for them to be "added to this PR" and do not ask whether they exist. Where a checklist below names a parent-repo file, review only the parts of it that are in this tree.
- The opposite mistake happens in parent PRs: a reviewer that sees only docs and a one-line `Subproject commit` change for `workspace/src` asks whether the code was included. That one-line change is the code. The parent repo's instructions cover it; it never needs a comment in this repo.

## Primary Objective
- Ensure C++ changes build and link cleanly for both game binaries:
  - client DLL (`cl_dll`),
  - server/game DLL (`dlls`).
- Prevent behavior regressions caused by client/server drift.
- This source tree is the `workspace/src` submodule of the larger `hl-mods` repository (see "Read first" above).

## Required Review Focus
1. Dual-target build impact
- Treat every shared or gameplay-related C++ change as potentially affecting both targets.
- Verify headers, symbols, macros, and includes are valid for each build target.
- Flag target-specific compile or link risks early.

2. Client/server parity
- Check that logic touching prediction, HUD/events, weapons, player state, networking, and rules remains consistent between `cl_dll` and `dlls`.
- Call out mismatched constants, enums, message formats, or conditional code paths.

3. ABI and interface stability
- Highlight changes to shared structs, serialization/network payloads, exported interfaces, and virtual class layouts.
- Flag any ordering/packing changes that can break compatibility.
- Exception: renumbering `MUTATOR_*` IDs in `common/const.h` and `INSTANT_*` values in `dlls/gamerules.cpp` to keep them alphabetical is intended (see item 6).

4. C++ correctness and safety
- Prioritize null safety, bounds checks, lifetime ownership, initialization order, and error handling.
- Watch for undefined behavior, implicit narrowing, sign issues, and unsafe casts.

5. Build system and project files
- Review updates in project/build config files to ensure both DLL targets are still included and configured.
- Flag missing source additions/removals that could cause one target to silently diverge.
- Project files of record: `projects/vs2019/hldll.vcxproj` + `.filters`, `projects/vs2019/hl_cdll.vcxproj` + `.filters`, `linux/Makefile.hldll`, `linux/Makefile.hl_cdll`. A new `.cpp` must appear in the matching `.vcxproj`, `.vcxproj.filters` and Linux makefile.
- `vs2019` is the only Visual Studio project set (`projects/vs2010` was removed). Legacy MSVC 6 `.dsp`/`.dsw` files are not maintained; do not request updates to them.

6. Mutator IDs and mode filters
- Mutator IDs are renumbered on purpose. `MUTATOR_*` IDs follow alphabetical order, so a new mutator is inserted at its alphabetical place and every later ID shifts by one. Do not flag the shift or ask to restore old values and append the new mutator at the end. Numeric IDs (`sv_addmutator <number>`, `gmsgAddMutator`, vote numbers, the `startspot` mirror, grave_bot) only have to agree within one release: client, server and bot ship together, and configs should use mutator names.
- Instead, check that the lists in this tree moved in lockstep: `common/const.h`, `g_szMutators[]` (`dlls/gamerules.cpp`), `sMutators[]` (`cl_dll/vgui_TeamFortressViewport.cpp`) and `MAX_MUTATORS` / `MAX_MUTATORS_CL`. The bot's `const.h`, `settings.scr` and docs live in the parent `workspace/` repo.
- A new mutator (full `MUTATOR_*` or instant `INSTANT_*`) must come with a review of every game mode's filter: `CHalfLifeMultiplay::MutatorAllowed` (base), `CHalfLifeRules::MutatorAllowed` (single player) and each `*_gamerules.cpp` override. Modes without an override inherit the base.
- Blocks follow `if (strstr(mutator, g_szMutators[MUTATOR_X - 1]) || atoi(mutator) == MUTATOR_X) return FALSE;` placed before the base-class chain. `strstr` also matches longer names that contain the blocked one.
- Instants have no `MutatorAllowed` path; mode restrictions must be gates inside the instant itself.
- Instant indices (`instant_mutator_e` in `dlls/gamerules.cpp`, used by `sv_addinstantmutator <index>`) are also renumbered on purpose: they follow the alphabetical (ASCII) order of the name in the trailing comment on each enum line, so a new instant is inserted at its alphabetical place and every later value shifts by one. Do not ask to append it at the end; flag an entry that is out of order or missing its name comment, or a `case` in the `AddInstantMutator` switch that is not in enum order. The index lists in `server_commands.txt`, `settings.scr`, `readme.txt` and the docs live in the parent `workspace/` repo.
- Flag a new mutator with no recorded review ("Mode filters" line in `workspace/ai/mutator_system.md`).
- Mutator name strings in `g_szMutators[]` are frozen even when they differ from the define (`MUTATOR_MEGASPEED` is "megarun", `MUTATOR_SNOWBALL` is "snowballs"). Flag any "fix" to a name, because it breaks server configs. `sv_addmutator` must resolve exact names or IDs (`sscanf` + `stricmp`), never `strstr` on raw input.

7. Known fragile patterns (each has shipped as a bug; flag on sight)
- Shared code built into both DLLs. Weapon and item files in `dlls/` also compile into `hl_cdll`. Server-only symbols need `#ifndef CLIENT_DLL`: `UTIL_TraceLine` with `IGNORE_GLASS`, `EHANDLE` to `CBaseEntity*` conversion (client `LNK2001`), `CSoundEnt`, decals. The client `UTIL_TraceLine` in `cl_dll/hl/hl_weapons.cpp` is a stub that always returns `flFraction = 1.0`, so it must not gate predicted fire or reload.
- Weapon prediction. A field predicted through `weapon_data_t` must touch three sites: the server `GetWeaponData` (`dlls/client.cpp`), the read and write-back in `HUD_WeaponsPostThink` (`cl_dll/hl/hl_weapons.cpp`), and the `weapon_data_t` block in `network/delta.lst`. The read and the write-back must use the same units: the server sends time remaining, so write back time remaining, not an absolute time. Check the delta bit width and sign before reusing a field.
- Predicted code must not read server-only cvars (`CVAR_GET_FLOAT("sv_*")`): the callback can be null during client prediction. Reload dispatch in `ItemPostFrame` must match between `dlls/weapons.cpp` and `cl_dll/hl/hl_weapons.cpp`. A held `IN_RELOAD` re-enters `Reload()` every frame, so one-shot reload modes need a press-edge (`m_afButtonPressed`) or cooldown gate.
- Server and client keep mirrored copies of some tables (the triplebang helpers, `WeaponMultipler()` and the client burst multiplier). Flag a change to one copy without the other.
- Damage callbacks. `PlayerKilled` and `TakeDamage` run inside the attacker's weapon `Fire()`. Changing the killer's inventory or respawning or converting a player there must be deferred to the gamerules `Think()` or `PlayerDeathThink` through a pending flag, re-validated when drained. `Spawn()` does not clear `pev->nextthink`. A pending flag set before damage lands must be cleared when the victim survives or a mutator vetoes the kill. Code that kills and then acts must re-check `IsAlive()`, because the `headshot` mutator can veto `Killed()`.
- `g_pGameRules->FPlayerCanTakeDamage` has side effects in Shidden, Prop Hunt and KTS. Flag any use as a pure query (targeting, homing, proximity scans); use `PlayerRelationship` plus `ShouldAutoAim` instead.
- Entity lifetime. An edict cached across frames (`pev->enemy`, `pev->owner`) can be freed and reused by another class. Use an `EHANDLE` or verify the classname before casting or calling `DispatchTouch`. Handlers specific to one class (for example `CRune::RuneTouch`) should guard their own class.
- A new `CBasePlayer` member must be reset in `ClientPutInServer` (per connection) or `CBasePlayer::Spawn()` (per life), because player edicts are reused.
- Spawn protection is cancelled only through `CBasePlayer::ExpireSpawnProtection`.
- Runes: new code that creates a rune must decide whether it honors `AllowRuneSpawn`. Rune precaching in `CWorld::Precache` must stay unconditional.
- Entities using `models/w_items.mdl` must set both `pev->body` and the matching `pev->sequence`.
- A new `LINK_ENTITY_TO_CLASS` needs `LINK_ENTITY_TO_FUNC` in the bot's `dlls/linkfunc.cpp` (grave_bot repo).
- Networking. `REG_USER_MSG` names stay at 10 characters or fewer, and a message stays at about 192 bytes or fewer; larger payloads are chunked (`SendMapListToClient` pattern). Sounds and announcements that must arrive use `MSG_ALL`, not `MSG_BROADCAST`.
- `pm_shared`: test limbo with `iuser3 > 0`, never non-zero, because committed players carry -1. `PM_CheckVelocity` must sanitize `basevelocity` as well as `velocity`. Any `pm_shared` change needs both DLLs rebuilt.
- GCC portability, which MSVC does not catch: in `CBasePlayer::PostThink` (`dlls/player.cpp`), a local declared with an initializer between a `goto pt_end` and the label does not compile. A `.cpp` reading a global cvar must `#include "game.h"`.
- Client. VGUI1 code must not allocate per frame (`new LineBorder` in a paint or think path leaks). 2D GL overlays must restore `GL_TEXTURE_2D`, depth test and `glColor4f(1,1,1,1)`. Check `gHUD.GetSpriteIndex` for -1 before use. Use `IN_*` macros from `common/in_buttons.h`, never literal bits (values are non-standard). Use `M_PI`, never a literal (the `negativepi` mutator redefines it). Use bounded `snprintf` sized from `MAX_MUTATORS` for list strings. Function-static client state survives map changes. Client `PlaySound` paths are relative to `sound/`.

## Validation Expectations
- Require practical validation notes for non-trivial changes:
  - build client DLL,
  - build server DLL,
  - run a basic in-game smoke test that exercises changed behavior.
- If a full build was not verified, explicitly state that as a risk.
- The canonical build runs from the parent repo: `workspace/Build-Windows.ps1 -ConfigFile steam`. `projects/vs2019/hldll.vcxproj` takes `$(GrapplingHook);$(Weapons);$(BuildValues)` from MSBuild `/p:` properties passed by the parent's `powershell/Compile-DLL.psm1`, so a bare MSBuild of `hldll` drops the weapon defines. Linux builds use `linux/Makefile.hldll` and `linux/Makefile.hl_cdll` through the parent's `build-linux.sh`.
- Behavior changes are documented in the parent repo's `workspace/ai/` (spoke index: `workspace/ai/cir.md`) in the parent PR, which you cannot see. Do not flag a missing doc update here.

## Review Output Format
- Report findings first, ordered by severity: Critical, High, Medium, Low.
- For each finding include:
  - issue summary,
  - why it matters for client/server stability,
  - affected file(s),
  - concrete fix guidance.
- If no major issues are found, say so explicitly and list unverified build/test areas.

## Scope
- Prioritize C/C++ source under `workspace/src`, especially:
  - `cl_dll/`,
  - `dlls/`,
  - shared headers and shared game logic.
- Avoid requesting broad refactors unless they are needed for correctness, build health, or parity.

## Baseline Evolution
As review history grows, add:
- known fragile modules,
- required smoke-test scenarios,
- branch-specific build gates,
- recurring compiler/linker failure patterns.
