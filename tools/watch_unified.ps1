# Start Notepad first. Only named event signals are observed, never text or keys.
param(
    [int[]]$ProcessId,
    [ValidateRange(1, 600)][int]$Seconds = 60
)
$ErrorActionPreference = 'Stop'
if (!$ProcessId) {
    $ProcessId = @(Get-Process -Name Notepad -ErrorAction SilentlyContinue |
        Where-Object SessionId -EQ (Get-Process -Id $PID).SessionId |
        Select-Object -ExpandProperty Id)
}
if (!$ProcessId) { throw 'Start Notepad first.' }
$stages = @(
    'focus', 'stale', 'background', 'context_mismatch', 'disabled', 'protected',
    'no_selection', 'scope_error', 'notepad_body', 'composing', 'uninitialized', 'matched',
    'applied', 'apply_failed', 'published', 'publish_failed', 'request_failed'
)
$events = @{}
try {
    foreach ($id in $ProcessId) {
        $process = Get-Process -Id $id
        Write-Output "Watching $($process.ProcessName) PID $id for $Seconds seconds"
        foreach ($stage in $stages) {
            $name = "Local\Mimizc.Sync.$id.$stage"
            $events["$id $stage"] = [Threading.EventWaitHandle]::new(
                $false, [Threading.EventResetMode]::AutoReset, $name)
        }
    }
    # Repeated signals may coalesce. Report reasons, not counts or ordering.
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while ($timer.Elapsed.TotalSeconds -lt $Seconds) {
        foreach ($item in $events.GetEnumerator()) {
            if ($item.Value.WaitOne(0)) { Write-Output $item.Key }
        }
        Start-Sleep -Milliseconds 100
    }
} finally {
    foreach ($eventHandle in $events.Values) { $eventHandle.Dispose() }
}
