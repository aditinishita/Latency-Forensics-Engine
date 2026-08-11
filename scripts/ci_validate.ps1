param(
  [int]$StressConcurrent = 10,
  [int]$StressSequential = 25,
  [int]$StressOrders = 1500,
  [int]$StressSettleSeconds = 45,
  [int]$SoakRuns = 100,
  [int]$SoakOrders = 1000,
  [switch]$SkipNativeBuild,
  [switch]$SkipBrowser,
  [switch]$RunSoak
)

$ErrorActionPreference = "Stop"
$Root = Resolve-Path (Join-Path $PSScriptRoot "..")
Set-Location $Root

$ComposeProjectName = if ($env:COMPOSE_PROJECT_NAME) { $env:COMPOSE_PROJECT_NAME } else { "latency-forensics" }
$Network = if ($env:NETWORK) { $env:NETWORK } else { "${ComposeProjectName}_default" }

Write-Host "[ci] building frontend"
Push-Location frontend
npm.cmd ci
npm.cmd run build
Pop-Location

if (-not $SkipNativeBuild) {
  Write-Host "[ci] building native runner in Docker-compatible environment"
  docker run --rm -v "${PWD}:/work" -w /work ubuntu:24.04 bash -lc "apt-get update >/tmp/apt.log && apt-get install -y --no-install-recommends build-essential cmake libsqlite3-dev libssl-dev ca-certificates >/tmp/install.log && bash scripts/build_release.sh"
}

Write-Host "[ci] starting docker compose stack"
$env:COMPOSE_PROJECT_NAME = $ComposeProjectName
docker compose up -d --build

Write-Host "[ci] waiting for backend/frontend health"
$deadline = (Get-Date).AddSeconds(120)
$pending = @("http://localhost:8000/health", "http://localhost:5173")
while ((Get-Date) -lt $deadline -and $pending.Count -gt 0) {
  $stillPending = @()
  foreach ($url in $pending) {
    try {
      $response = Invoke-WebRequest -Uri $url -UseBasicParsing -TimeoutSec 3
      if ($response.StatusCode -lt 200 -or $response.StatusCode -ge 500) {
        $stillPending += $url
      }
    } catch {
      $stillPending += $url
    }
  }
  $pending = $stillPending
  if ($pending.Count -gt 0) { Start-Sleep -Seconds 2 }
}
if ($pending.Count -gt 0) {
  throw "Timed out waiting for stack endpoints: $($pending -join ', ')"
}
Write-Host "[ci] stack is ready"

Write-Host "[ci] running concurrency stress validator"
docker run --rm `
  --network $Network `
  -v "${PWD}:/work" `
  -w /work `
  "${ComposeProjectName}-backend" `
  python scripts/stress_validate.py `
    --base-url http://backend:8000/api/v1 `
    --concurrent $StressConcurrent `
    --sequential $StressSequential `
    --orders $StressOrders `
    --settle-seconds $StressSettleSeconds

if ($RunSoak) {
  Write-Host "[ci] running long-duration soak validator"
  docker run --rm `
    --network $Network `
    -v "${PWD}:/work" `
    -w /work `
    "${ComposeProjectName}-backend" `
    python scripts/soak_validate.py `
      --base-url http://backend:8000/api/v1 `
      --health-url http://backend:8000/health `
      --runs $SoakRuns `
      --orders $SoakOrders `
      --db-path /work/latency.db `
      --log-dir /work/logs
}

if (-not $SkipBrowser) {
  Write-Host "[ci] installing Playwright Chromium and running browser regression"
  Push-Location frontend
  npx playwright install chromium
  npm.cmd run test:e2e
  Pop-Location
}

Write-Host "[ci] validation complete"
