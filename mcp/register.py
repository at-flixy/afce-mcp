"""Install a packaged AFCE and register one user-level stdio client."""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys


BUNDLE = Path(__file__).resolve().parent
MAC = sys.platform == "darwin"
TOOL = Path.home() / ("Library/Application Support/afce-mcp" if MAC else ".codex/tools/afce-mcp")
APP = TOOL / "AFCE"
PYTHON = TOOL / ("venv/bin/python" if MAC else "venv/Scripts/python.exe")
SERVER = APP / "afce_mcp.py"
BIN = Path("afce.app/Contents/MacOS") if MAC else Path()
EDITOR = BIN / ("afce" if MAC else "afce.exe")
ENGINE = BIN / ("afce-render" if MAC else "afce-render.exe")


def registration(client: str, cli: str) -> dict | None:
    if client == "claude":
        # 'claude mcp get' can launch an existing server. Only inspect the
        # user-scoped entry and always leave config writes to Claude Code.
        config = Path(os.environ.get("CLAUDE_CONFIG_DIR") or Path.home()) / ".claude.json"
        if not config.exists():
            return None
        return json.loads(config.read_text(encoding="utf-8-sig")).get("mcpServers", {}).get("afce")

    result = subprocess.run([cli, "mcp", "get", "afce", "--json"], capture_output=True)
    if result.returncode:
        if b"No MCP server named" in result.stderr + result.stdout:
            return None
        raise SystemExit("Could not read Codex settings. Check 'codex mcp get afce --json'.")
    entry = json.loads(result.stdout)
    if not entry.get("enabled", True):
        raise SystemExit("The afce server is disabled in Codex. Check your settings.")
    return entry["transport"]


def install_bundle() -> None:
    for path in (EDITOR, ENGINE, "afce_mcp.py", "requirements.txt"):
        if not (BUNDLE / path).is_file():
            raise SystemExit(f"Missing {path}. Run the installer from the unpacked AFCE-MCP archive.")
    if not PYTHON.is_file():
        subprocess.run([sys.executable, "-I", "-m", "venv", TOOL / "venv"], check=True)
    subprocess.run([PYTHON, "-I", "-m", "pip", "install", "--disable-pip-version-check",
                    "--prefer-binary", "--quiet", "-r", BUNDLE / "requirements.txt"], check=True)

    APP.mkdir(parents=True, exist_ok=True)
    if BUNDLE != APP:
        files = ["afce_mcp.py", "requirements.txt", "MCP.md", "CODE-IMPORT.md", "LICENSE", "THIRD-PARTY.md",
                 "examples", "licenses"]
        if MAC:
            # Preserve the signed bundle, including framework symlinks.
            subprocess.run(["/usr/bin/ditto", BUNDLE / "afce.app", APP / "afce.app"], check=True)
        else:
            files.extend(["afce.exe", "afce-render.exe", "qt.conf", "generators", "help",
                          "locale", "platforms", "imageformats", "printsupport", "iconengines", "styles"])
            files.extend(dll.name for dll in BUNDLE.glob("*.dll"))
        for name in files:
            src = BUNDLE / name
            if src.is_dir():
                shutil.copytree(src, APP / name, dirs_exist_ok=True)
            else:
                shutil.copy2(src, APP / name)

    subprocess.run([PYTHON, "-I", "-X", "utf8", SERVER, "--help"],
                   check=True, stdout=subprocess.DEVNULL)
    probe = subprocess.run([APP / ENGINE], input=b'{"source":"int f(){return 1;}","formats":["svg"]}',
                           cwd=APP, stdout=subprocess.PIPE, check=True, timeout=20)
    if not json.loads(probe.stdout).get("svg"):
        raise SystemExit("AFCE could not render a test diagram. Check the Qt runtime.")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", choices=["codex", "claude"], default="codex")
    parser.add_argument("--workspace", type=Path, default=BUNDLE)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    if sys.version_info < (3, 10) or sys.platform not in ("darwin", "win32"):
        parser.error("Use Python 3.10+ on Windows or macOS. Python 3.12 is recommended.")
    cli = shutil.which(args.client)
    if not cli:
        parser.error(f"Install the {args.client} CLI and add it to PATH first.")
    workspace = args.workspace.expanduser().resolve()
    if not workspace.is_dir():
        parser.error(f"Workspace directory does not exist: {workspace}")
    output = (args.output or workspace / "outputs/flowcharts").expanduser().resolve()
    params = ["-I", "-X", "utf8", str(SERVER), "--workspace", str(workspace), "--output", str(output)]
    expected = {"type": "stdio", "command": str(PYTHON), "args": params}
    current = registration(args.client, cli)
    if current is not None and any(current.get(k) != v for k, v in expected.items()):
        parser.error(f"A different afce registration exists. Check '{args.client} mcp get afce'.")

    install_bundle()
    if current is None:
        flags = ["--transport", "stdio", "--scope", "user"] if args.client == "claude" else []
        subprocess.run([cli, "mcp", "add", *flags, "afce", "--", PYTHON, *params], check=True)
        saved = registration(args.client, cli)
        if not saved or any(saved.get(k) != v for k, v in expected.items()):
            raise SystemExit(f"Could not verify registration. Check '{args.client} mcp get afce'.")
    print(f"AFCE ready for {args.client}.\nWorkspace: {workspace}\nOutput: {output}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, subprocess.SubprocessError, ValueError) as exc:
        raise SystemExit(f"AFCE setup failed: {exc}") from exc
