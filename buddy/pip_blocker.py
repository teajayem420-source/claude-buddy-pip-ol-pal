#!/usr/bin/env python3
"""Pip's blocker for macOS and Linux: a Claude Code PreToolUse hook for the Bash tool.
It stops commands that download code and run it straight away. Anything else (or any error) lets the command through."""
import json
import re
import sys

RISKY = re.compile(r"""(curl|wget|iwr|irm|Invoke-WebRequest|Invoke-RestMethod)\b[^|\r\n]*(\|[^|\r\n]+){0,3}\|\s*(sudo\s+)?(bash|sh|zsh|dash|iex|Invoke-Expression|powershell|pwsh)\b"""
                   r"""|(curl|wget|iwr|irm|Invoke-WebRequest|Invoke-RestMethod)\b[^|\r\n]*(\|[^|\r\n]+){0,3}\|\s*(sudo\s+)?(node|python3?|perl|ruby)(\s+-[uBsSI]+)*\s*($|[|;&)"\'\\\r\n]|-(\s|$|["\'\\]))"""
                   r"""|(curl|wget|iwr|irm|Invoke-WebRequest|Invoke-RestMethod)\b[^|\r\n]*(\|[^|\r\n]+){0,3}\|\s*(sudo\s+)?(node|python3?|perl|ruby)\s[^|\r\n]*\b(exec|eval)\b"""
                   r"""|\b(bash|sh|zsh|dash|eval|source)\s+(-\w+\s+)*[\\"\']*(\$\(|`|<\()\s*(curl|wget)\b"""
                   r"""|(^|[\s;&"\\])\.\s+<\(\s*(curl|wget)\b"""
                   r"""|\b(iex|Invoke-Expression)\b[^|;\r\n]*(\b(iwr|irm|curl|wget|Invoke-WebRequest|Invoke-RestMethod)\b|Net\.WebClient)"""
                   r"""|\[scriptblock\]::Create\([^|;\r\n]*\b(iwr|irm|Invoke-WebRequest|Invoke-RestMethod)\b"""
                   r"""|\b(powershell|pwsh)(\.exe)?\b[^|;\r\n]*\s-e[a-z]*\s+[\\"\']*[A-Za-z0-9+/=]{40,}"""
                   r"""|certutil(\.exe)?\s+[^\r\n]*-urlcache"""
                   r"""|bitsadmin(\.exe)?\s+[^\r\n]*/transfer"""
                   r"""|mshta(\.exe)?\s+[\\"\']*https?:""", re.I)

try:
    call = json.loads(sys.stdin.read())
    command = str((call.get("tool_input") or {}).get("command") or "")
    m = RISKY.search(command)
    if m:
        caught = m.group(0)
        if len(caught) > 80:
            caught = caught[:80] + "..."
        print(json.dumps({
            "hookSpecificOutput": {
                "hookEventName": "PreToolUse",
                "permissionDecision": "deny",
                "permissionDecisionReason": "Pip blocked this command: it downloads code and runs it immediately ('%s'), so nobody gets to read it first. "
                                            "Download the file to its own folder instead, read it, and only run it if the person you're helping agrees after seeing what it does." % caught,
            },
            "systemMessage": "grrr! Pip blocked a risky command (download run as code).",
        }))
except Exception:
    pass
sys.exit(0)
