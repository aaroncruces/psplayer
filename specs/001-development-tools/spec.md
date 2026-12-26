# 001 · Development tools and prototype cleanup

Status — Complete for the current Nix computer and PSP-3000.
The [test record](tasks.md) covers the GDB detach limitation, optional
RemoteJoy investigation and deferred second laptop.

## Goal

Start from VS Code Run and Debug on either Nix machine. Automate the first
test in PPSSPP, then run the build manually on the PSP-3000 via PSPLink.
Keep shell commands behind the VS Code actions. Stop each session without
disturbing another project. The [prototype review](../prototype-review.md) records
the current behavior and the failures already reproduced.

## Acceptance checks

| ID | Scenario | Expected behavior |
| --- | --- | --- |
| 001-A | Build from a fresh checkout with the documented prerequisites. | The CLI and VS Code paths produce an EBOOT, PRX, ELF, and matching default graphics for both runtime folders. No previous local assets are required. |
| 001-B | Change a shared header, build, then build again without changes. | All dependent objects rebuild on the first run. The second run skips compilation and unchanged asset conversion. |
| 001-C | Edit runtime settings and add a custom theme, then rebuild. | Both survive unchanged. Missing default files are supplied. |
| 001-D | Reload a PSPLink session with a missing or abandoned command pipe. | Reload fails within a documented timeout, reports how to restart the session, and leaves unrelated processes running. |
| 001-E | Start and stop a session with stale process IDs or an unrelated process using the expected display or port. | The tools leave unrelated processes alone and explain any resource conflict. Repeating Stop is safe. |
| 001-F | Launch and reload in PPSSPP. | The wrapper window stays open, the rebuilt app displays the reference graphics, and explicit Stop closes the owned processes. |
| 001-G | Launch and reload on the PSP-3000 through PSPLink, then test debugging separately. | The PRX runs from the host, manual reload shows the rebuilt app, and GDB stops at a source breakpoint. Saving a file alone does not reload. |
| 001-H | Remove the unused demo from the build and follow the updated instructions. | Home and Files still work in the prototype. Documented commands and controls match the running build. |
| 001-I | Choose the automated test from Run and Debug. | Build and check Home → Cross → Files → Circle → Home in PPSSPP. Save screenshots, fail on incorrect navigation or timeout, and leave the connected PSP alone. |
| 001-J | Opt into RemoteJoy for a separate hardware session. | VS Code loads the selected module and offers individual USB button presses. The normal PSPLink flow still works without RemoteJoy or manual shell commands. |
| 001-K | Run the USB input test PRX on the PSP-3000. | Each VS Code tap gets a matching receipt or a visible failure. Cross opens Files and Circle returns to Home. The regular PRX and EBOOT stay unchanged. |
| 001-L | Open the folder in the usual VS Code window and install the [workspace C/C++ extension](../../README.md#vs-code). | A trusted checkout provides hover documentation for a function, variable and macro without installing C/C++ in the user's profile. |

## Scope boundaries

Keep the current Home and Files screens as a visual reference. The new
player UI, final texture atlas format, and audio implementation belong to
later features. Preserve the manual PSPLink helpers for compatibility.

See the [technical plan](plan.md) and [implementation checklist](tasks.md).
