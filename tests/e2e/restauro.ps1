# Teste de ponta a ponta: a guarda relança o motor morto à força e o que estava no ar volta, já em
# permanência; se o motor cair vezes demais, a guarda desiste.
param(
  [string]$Engine = "$PSScriptRoot\..\..\build\engine\smartcg-engine.exe",
  [string]$Guard = "$PSScriptRoot\..\..\build\guard\smartcg-guard.exe",
  [string]$Exemplos = "$PSScriptRoot\..\..\exemplos"
)
. "$PSScriptRoot\comum.ps1"
Assert-Qt $Engine

$workspace = New-Workspace -Exemplos $Exemplos
$port = Get-FreePort
$guardProcess = $null
$failure = $null

# O processo do motor lançado por esta guarda, ou $null.
function Get-EngineProcess {
  $found = Get-CimInstance Win32_Process -Filter "ParentProcessId = $($guardProcess.Id) AND Name = 'smartcg-engine.exe'" | Select-Object -First 1
  if ($found) { return Get-Process -Id $found.ProcessId -ErrorAction SilentlyContinue }
  return $null
}

try {
  $arguments = @("--engine", (Quote-Argument $Engine), "--log-dir", (Quote-Argument (Join-Path $workspace "registos")), "--",
                 "--workspace", (Quote-Argument $workspace), "--port", "$port", "--warp", "--output", "null:50")
  $guardProcess = Start-Process -FilePath $Guard -ArgumentList $arguments -PassThru -WindowStyle Hidden
  $null = $guardProcess.Handle   # para o código de saída ficar disponível depois

  if (-not (Wait-Until { Get-StateOrNull -Port $port } 20)) { throw "o motor não arrancou" }

  $ana = '{"command":"play","scene":"oraculo-de-exemplo","layer":10,"fields":{"f0":"Ana Sousa"}}'
  $rui = '{"command":"play","scene":"oraculo-de-exemplo","layer":12,"fields":{"f0":"Rui Conceição"}}'
  $null = Send-ApiJson -Port $port -Path "/api/playout" -Body $ana
  $null = Send-ApiJson -Port $port -Path "/api/playout" -Body $rui
  $bothHold = { $s = Get-StateOrNull -Port $port; (Get-LayerState $s 10) -eq "hold" -and (Get-LayerState $s 12) -eq "hold" }
  if (-not (Wait-Until $bothHold 5)) { throw "as camadas 10 e 12 não chegaram a permanência" }
  Start-Sleep -Milliseconds 300   # o diário grava-se até 50 ms depois de cada mudança

  # 1. Morte à força: a guarda relança e as camadas voltam.
  $engineProcess = Get-EngineProcess
  if (-not $engineProcess) { throw "não encontrei o processo do motor" }
  $firstId = $engineProcess.Id
  Stop-Process -Id $firstId -Force

  $restored = $null
  $back = { $script:restored = Get-StateOrNull -Port $port; $script:restored -ne $null }
  if (-not (Wait-Until $back 5)) { throw "o motor não voltou em 5 segundos" }
  $second = Get-EngineProcess
  if (-not $second -or $second.Id -eq $firstId) { throw "quem respondeu não foi um motor novo" }
  # A primeira resposta do motor novo já tem as duas camadas em permanência: não passam pela entrada.
  if ((Get-LayerState $restored 10) -ne "hold" -or (Get-LayerState $restored 12) -ne "hold") {
    throw "as camadas não voltaram em permanência: $($restored.layers | ConvertTo-Json -Compress)"
  }
  $fields10 = (@($restored.layers) | Where-Object { $_.layer -eq 10 }).fields.f0
  $fields12 = (@($restored.layers) | Where-Object { $_.layer -eq 12 }).fields.f0
  if ($fields10 -ne "Ana Sousa" -or $fields12 -ne "Rui Conceição") { throw "os campos não voltaram iguais: '$fields10' e '$fields12'" }

  # 2. Mais cinco mortes seguidas: à sexta saída num minuto, a guarda desiste e sai com 1.
  $lastId = $firstId
  for ($kill = 1; $kill -le 5; $kill++) {
    $next = $null
    $appeared = { $script:next = Get-EngineProcess; $script:next -and $script:next.Id -ne $lastId }
    if (-not (Wait-Until $appeared 5)) { throw "o motor não foi relançado antes da morte número $($kill + 1)" }
    $lastId = $next.Id
    Stop-Process -Id $lastId -Force
  }
  if (-not $guardProcess.WaitForExit(5000)) { throw "a guarda não desistiu" }
  if ($guardProcess.ExitCode -ne 1) { throw "a guarda saiu com $($guardProcess.ExitCode) em vez de 1" }
  Start-Sleep -Milliseconds 800
  if (Get-StateOrNull -Port $port) { throw "ficou um motor a correr depois de a guarda desistir" }

  $log = Get-Content (Join-Path $workspace "registos\guarda-*.log") -Encoding UTF8
  if (@($log | Where-Object { $_ -match "motor lançado" }).Count -ne 6) { throw "o registo da guarda devia ter 6 arranques: `n$($log -join "`n")" }
  if (-not ($log | Where-Object { $_ -match "desisto" })) { throw "o registo da guarda não diz que desistiu" }
} catch {
  $failure = $_
} finally {
  if ($guardProcess -and -not $guardProcess.HasExited) {
    $leftover = Get-EngineProcess
    Stop-Process -Id $guardProcess.Id -Force -ErrorAction SilentlyContinue
    if ($leftover) { Stop-Process -Id $leftover.Id -Force -ErrorAction SilentlyContinue }
  }
  Start-Sleep -Milliseconds 300
  Remove-Item -Recurse -Force $workspace -ErrorAction SilentlyContinue
}

if ($failure) {
  Write-Host "FALHOU (restauro): $failure"
  exit 1
}
Write-Host "OK (restauro): o motor foi relançado com as camadas em permanência e a guarda desistiu à sexta queda"
exit 0
