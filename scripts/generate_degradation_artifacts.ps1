param(
    [string]$Db = "latency.db",
    [string]$OutDir = ".",
    [int]$CounterfactualRunId = 0
)

$ErrorActionPreference = "Stop"

function Resolve-Python {
    $candidates = @("python3", "python", "py")
    foreach ($candidate in $candidates) {
        $cmd = Get-Command $candidate -ErrorAction SilentlyContinue
        if ($cmd) {
            return $candidate
        }
    }
    throw "No Python runtime found. Install Python or run this from WSL, then rerun scripts/generate_degradation_artifacts.ps1."
}

$python = Resolve-Python

& $python scripts/degradation_benchmark.py --db $Db --out-dir $OutDir
& $python scripts/degradation_evidence_report.py --db $Db --out-dir $OutDir

if ($CounterfactualRunId -gt 0) {
    & $python scripts/degradation_counterfactual_replayer.py --run-id $CounterfactualRunId --db $Db --out-dir $OutDir
}

Write-Host "Generated degradation evidence artifacts in $OutDir"

