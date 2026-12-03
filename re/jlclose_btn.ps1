# jlclose_btn.ps1 <name prefix>: prints "x y", the center of the first taskbar
# button whose UI Automation name starts with the prefix (Windows 11 names a
# button after the program, "jlclose.exe - 1 running window"), in physical
# pixels; nothing when there is none.  Companion of jlclose_test.c.
param([string]$Prefix)
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
Add-Type -Namespace J -Name D -MemberDefinition '[DllImport("user32.dll")] public static extern bool SetProcessDPIAware(); [DllImport("user32.dll")] public static extern System.IntPtr FindWindowA(string c, string t);'
[J.D]::SetProcessDPIAware() | Out-Null
$th = [J.D]::FindWindowA('Shell_TrayWnd', $null)
if ($th -eq [IntPtr]::Zero) { exit 1 }
$tray = [Windows.Automation.AutomationElement]::FromHandle($th)   # by handle: not always listed under the root
if (-not $tray) { exit 1 }
# The taskbar's accessibility tree is sometimes empty for a few seconds
# (seen 2026-11-21 on the host): retried for up to 10 s.
$btn = $null
for ($i = 0; $i -lt 20 -and -not $btn; $i++) {
    $btn = $tray.FindAll([Windows.Automation.TreeScope]::Descendants, [Windows.Automation.Condition]::TrueCondition) | Where-Object { $_.Current.Name -like "$Prefix*" } | Select-Object -First 1
    if (-not $btn) { Start-Sleep -Milliseconds 500 }
}
if (-not $btn) { exit 1 }
$r = $btn.Current.BoundingRectangle
'{0} {1}' -f [int]($r.X + $r.Width / 2), [int]($r.Y + $r.Height / 2)
