# VISE compatibility checks

These changes use the existing inventory service and virtual filesystem.
They do not inspect mod names, interpret application events or require any
specific phone plugin. The supported SDK revision is pinned in dependencies.sh.

## Scope

| VISE interface | Behaviour |
| --- | --- |
| _ADD_CASH | Read, deposit or spend wallet and BuckMe funds. Returns the resulting balance. The stash bucket is unavailable. |
| _BANK_DEBIT | Returns the amount committed, zero for insufficient funds, or -1 on refusal or a pending debit. |
| _BANK_CREDIT | Returns the actual deposit, capped by room in the account. |
| _BANK_ROOM | Returns available BuckMe capacity. |
| gameui.save_get / save_set | One persistent loader profile, 16 names and 4096 bytes per name. Binary values and present but empty values are distinct from absent ones. |
| gameui.phone | Open state, app creation and removal. App IDs use FNV-1a over the name. Native presenters can listen for phone_select. |

The script call path retains the loader's normal tick and capability checks.
The native GameUI table is exposed via vise_core_get_gameui_api and bound to
the Luau runtime before it watches scripts. Unsupported callbacks remain null
as allowed by the partial Luau bridge contract. The table is sized through
save_data_set.

The profile is scripts/.data/vise-blobs.bin in the VFS. The loader persists
it under its normal saves directory. It is shared across story slots and
characters and stays at generation zero. This host has no story save/load
notification API. Never rely on a story reload to undo a mod purchase.
The game's inventory and the VFS are saved independently. Back up both.
Invalid snapshots return a negative presence flag and reject writes.
Account selection follows the loader's existing BuckMe inventory service.
It does not distinguish individual savings stacks.

## Host test

From the repository root with the pinned ref/vise checkout and a 64-bit
MinGW-w64 toolchain available, run `python tests/check_vise.py`. The test
syntax-checks the core and compiles the actual money registry, GameUI bridge
and VFS for both supported build headers. It provides mock inventory and
phone functions and runs a fresh process to check persistence and handling
of truncated files. Outputs stay under out/vise-compat.

For a hardware test, build the loader from this branch following the
repository README. The prebuilt beta 0.35 ELF predates these changes.
Check the GameUI binding result in the log, exercise a debit and credit in
story free roam, check ATM behaviour and reload the mod profile after a
restart. The host test cannot cover those game interactions.
