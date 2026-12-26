#!/usr/bin/env bash
# Prepare a workspace-only Nix C/C++ extension for the current PSPlayer folder.
# Run with --prepare in VS Code, --check for diagnostics, or no flag to open it.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
mode="${1:-open}"
case "$mode" in
    --prepare|--check|open) ;;
    *) echo "Usage: $0 [--prepare|--check]" >&2; exit 2 ;;
esac

# The cache link pins the Nix package. No user profile needs an installation.
package="$PWD/.cache/vscode/cpptools"
if [[ "$mode" != --check ]]; then
    mkdir -p .cache/vscode .vscode/extensions
    if [[ ! -f "$package/share/vscode/extensions/ms-vscode.cpptools/package.json" ]]; then
        NIXPKGS_ALLOW_UNFREE=1 nix-build '<nixpkgs>' \
            -A vscode-extensions.ms-vscode.cpptools -o "$package"
    fi
    # IntelliSense needs the same PSP declarations as the container build.
    if [[ ! -f .pspsdk/psp/sdk/include/pspkernel.h ]]; then
        ./scripts/sync-pspsdk-headers.sh
    fi
fi

# VS Code checks the literal entry filename for a workspace extension. The
# packaged manifest can omit .js because Node normally resolves that suffix.
python3 - "$package" "$mode" <<'PY'
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile

extension = "ms-vscode.cpptools"
source = Path(sys.argv[1]) / "share/vscode/extensions" / extension
target = Path(".vscode/extensions") / extension
if not (source / "package.json").is_file():
    sys.exit("Missing Nix package. Run ./scripts/project-code.sh --prepare.")
manifest = json.loads((source / "package.json").read_text())
if not manifest["main"].endswith(".js"):
    manifest["main"] += ".js"

# Prepare outside the watched directory. A single rename publishes a complete
# recommendation. Never overwrite another installation at the same location.
if sys.argv[2] != "--check" and not target.exists() and not target.is_symlink():
    with tempfile.TemporaryDirectory(dir=".vscode") as staging:
        ready = Path(staging) / extension
        ready.mkdir()
        for asset in source.iterdir():
            if asset.name == "package.json":
                (ready / asset.name).write_text(json.dumps(manifest, indent=2) + "\n")
            elif asset.name == "dist":
                # Keep the JS inside the extension so VS Code can identify
                # the owner of its hover provider and debugger registrations.
                local_code = ready / asset.name
                shutil.copytree(asset, local_code)
                # Nix directories are read-only. Allow the owner to remove
                # this generated copy later without changing the Nix store.
                for folder, _, _ in os.walk(local_code):
                    Path(folder).chmod(0o755)
            else:
                # Share the large Nix binaries and assets. Relative paths
                # are calculated from the final directory after the rename.
                (ready / asset.name).symlink_to(os.path.relpath(asset, target))
        ready.rename(target)

# Check the files without changing workspace trust or extension enablement.
entry = target / manifest["main"]
if not (target / "package.json").is_file():
    sys.exit("Missing workspace extension. Run ./scripts/project-code.sh --prepare.")
if (json.loads((target / "package.json").read_text()) != manifest
        or not entry.is_file() or not entry.resolve().is_relative_to(target.resolve())
        or target.is_symlink()):
    sys.exit(f"Incompatible extension at {target}. Move it aside before running --prepare.")
for binary in ("bin/cpptools", "bin/cpptools-srv", "debugAdapters/bin/OpenDebugAD7"):
    if not os.access(target / binary, os.X_OK) or not (target / binary).samefile(source / binary):
        sys.exit(f"Missing or mismatched Nix binary at {target / binary}")
if not Path(".pspsdk/psp/sdk/include/pspkernel.h").is_file():
    sys.exit("Missing SDK headers. Run ./scripts/project-code.sh --prepare.")
print(f"{extension}@{manifest['version']}")
PY

if [[ "$mode" == --check ]]; then
    exit 0
fi
echo 'In Extensions, search @recommended. Under Workspace Recommendations, choose Install Workspace Extension for C/C++ once.'
# An editor task needs no new window. From a terminal, open the folder with
# the usual VS Code instance so it keeps the workspace association.
if [[ "$mode" == open ]]; then
    exec code "$PWD"
fi
