# Pip's blocker: a Claude Code PreToolUse hook for the Bash and PowerShell tools.
# It stops commands that download code and run it straight away, before they run.
# Claude Code sends the tool call as JSON on stdin; printing a "deny" decision blocks it.
# Anything else (or any error here) lets the command through as normal.

$RiskyCommand = '(curl|wget|iwr|irm|Invoke-WebRequest|Invoke-RestMethod)\b[^|\r\n]*(\|[^|\r\n]+){0,3}\|\s*(sudo\s+)?(bash|sh|zsh|dash|iex|Invoke-Expression|powershell|pwsh)\b|(curl|wget|iwr|irm|Invoke-WebRequest|Invoke-RestMethod)\b[^|\r\n]*(\|[^|\r\n]+){0,3}\|\s*(sudo\s+)?(node|python3?|perl|ruby)(\s+-[uBsSI]+)*\s*($|[|;&)"\''\\\r\n]|-(\s|$|["\''\\]))|(curl|wget|iwr|irm|Invoke-WebRequest|Invoke-RestMethod)\b[^|\r\n]*(\|[^|\r\n]+){0,3}\|\s*(sudo\s+)?(node|python3?|perl|ruby)\s[^|\r\n]*\b(exec|eval)\b|\b(bash|sh|zsh|dash|eval|source)\s+(-\w+\s+)*[\\"\'']*(\$\(|`|<\()\s*(curl|wget)\b|(^|[\s;&"\\])\.\s+<\(\s*(curl|wget)\b|\b(iex|Invoke-Expression)\b[^|;\r\n]*(\b(iwr|irm|curl|wget|Invoke-WebRequest|Invoke-RestMethod)\b|Net\.WebClient)|\[scriptblock\]::Create\([^|;\r\n]*\b(iwr|irm|Invoke-WebRequest|Invoke-RestMethod)\b|\b(powershell|pwsh)(\.exe)?\b[^|;\r\n]*\s-e[a-z]*\s+[\\"\'']*[A-Za-z0-9+/=]{40,}|certutil(\.exe)?\s+[^\r\n]*-urlcache|bitsadmin(\.exe)?\s+[^\r\n]*/transfer|mshta(\.exe)?\s+[\\"\'']*https?:'

try {
    [Console]::InputEncoding = [Text.Encoding]::UTF8
    $call = [Console]::In.ReadToEnd() | ConvertFrom-Json
    $command = [string]$call.tool_input.command
    if ($command -and $command -match $RiskyCommand) {
        $caught = $Matches[0]
        if ($caught.Length -gt 80) { $caught = $caught.Substring(0, 80) + '...' }
        $reason = "Pip blocked this command: it downloads code and runs it immediately ('$caught'), so nobody gets to read it first. " +
                  "Download the file to its own folder instead, read it, and only run it if the person you're helping agrees after seeing what it does."
        [Console]::OutputEncoding = [Text.Encoding]::UTF8
        [ordered]@{
            hookSpecificOutput = [ordered]@{
                hookEventName            = 'PreToolUse'
                permissionDecision       = 'deny'
                permissionDecisionReason = $reason
            }
            systemMessage = "grrr! Pip blocked a risky command (download run as code)."
        } | ConvertTo-Json -Depth 4 -Compress
    }
} catch {}
exit 0
