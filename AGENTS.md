# Head unit safety

**NEVER run `/sbin/shutdown` on the BMW NBT head unit.** This applies to humans and agents, whether working over
SSH, on the serial console, or through scripts or automation. The command causes a boot lock that can only be cleared
by disconnecting the vehicle battery.

To reset the head unit, **use the vehicle's ZGW (central gateway)** to send the diagnostic reset to the NBT.
Follow the [documented NBT reset procedure](src/idrive/reboot/README.md).

## Optional F11 integration workspace

For coordinated F11 work, Codex and Antigravity should read the local sibling file
`../f11-project/AGENTS.md` when available and follow its shared workflow.
Keep these head unit safety rules in force. Never infer the installed build from Git HEAD.

Before starting coordinated development, check ownership and run the sibling
`../f11-project/Sync-Workspace.ps1` from PowerShell. Resolve BLOCKED or REVIEW
before starting new work. Recheck after pushing component changes.
