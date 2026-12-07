# Teste de ponta a ponta: preparar e operar um alinhamento pela API, matar o motor à força e confirmar que a
# guarda o relança no mesmo alinhamento, na mesma posição, com o item que estava no ar ligado à sua camada.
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

function Get-EngineProcess {
  $found = Get-CimInstance Win32_Process -Filter "ParentProcessId = $($guardProcess.Id) AND Name = 'smartcg-engine.exe'" | Select-Object -First 1
  if ($found) { return Get-Process -Id $found.ProcessId -ErrorAction SilentlyContinue }
  return $null
}

function Get-Rundown { return Get-ApiJson -Port $port -Path "/api/rundown" }
function Send-Rundown { param([string]$Body) return Send-ApiJson -Port $port -Path "/api/rundown" -Body $Body }
function Get-ItemStatus {
  param([string]$Id)
  foreach ($entry in @((Get-Rundown).items)) { if ($entry.id -eq $Id) { return $entry.status } }
  return "?"
}

try {
  $arguments = @("--engine", (Quote-Argument $Engine), "--log-dir", (Quote-Argument (Join-Path $workspace "registos")), "--",
                 "--workspace", (Quote-Argument $workspace), "--port", "$port", "--warp", "--output", "null:50")
  $guardProcess = Start-Process -FilePath $Guard -ArgumentList $arguments -PassThru -WindowStyle Hidden
  $null = $guardProcess.Handle
  if (-not (Wait-Until { Get-StateOrNull -Port $port } 20)) { throw "o motor não arrancou" }

  # 1. Um motor novo abre o projeto "Evento" com um alinhamento vazio.
  $rundown = Get-Rundown
  if ($rundown.project.name -ne "Evento" -or @($rundown.items).Count -ne 0) { throw "o alinhamento inicial não é o esperado: $($rundown | ConvertTo-Json -Compress -Depth 5)" }

  # 2. Preparar: dois oráculos na camada 10 e um terceiro na 12, com tecla e a sair sozinho.
  $ana = (Send-Rundown '{"command":"add","scene":"oraculo-de-exemplo","fields":{"f0":"Ana Sousa","f1":"Realizadora"}}').item
  $rui = (Send-Rundown '{"command":"add","scene":"oraculo-de-exemplo","fields":{"f0":"Rui Conceição"}}').item
  $extra = (Send-Rundown '{"command":"add","scene":"oraculo-de-exemplo","layer":12,"key":"F5","duration":1.2,"name":"Convidado","fields":{"f0":"Convidado"}}').item
  $null = Send-Rundown ('{"command":"cursor","item":"' + $ana + '"}')
  if (-not (Test-Path (Join-Path $workspace "projetos\evento\alinhamentos\alinhamento.json"))) { throw "o alinhamento não ficou gravado em disco" }

  # 3. Operar: Espaço (take) põe a Ana no ar e passa a antevisão ao Rui.
  $null = Send-Rundown '{"command":"take"}'
  if (-not (Wait-Until { (Get-LayerState (Get-StateOrNull -Port $port) 10) -eq "hold" } 5)) { throw "a camada 10 não chegou a permanência" }
  $rundown = Get-Rundown
  if ($rundown.cursor -ne $rui -or $rundown.lastTaken -ne $ana) { throw "depois de pôr no ar: antevisão em '$($rundown.cursor)', último '$($rundown.lastTaken)'" }
  if ((Get-ItemStatus $ana) -ne "onair") { throw "a Ana devia estar marcada como no ar" }

  # 4. A tecla do terceiro item põe-no no ar noutra camada, sem mexer na antevisão; sai sozinho ao fim do seu tempo.
  $null = Send-Rundown ('{"command":"toggle","item":"' + $extra + '"}')
  if (-not (Wait-Until { (Get-LayerState (Get-StateOrNull -Port $port) 12) -ne "" } 3)) { throw "a tecla não pôs o item no ar" }
  if ((Get-Rundown).cursor -ne $rui) { throw "a tecla mexeu na antevisão" }
  if (-not (Wait-Until { (Get-LayerState (Get-StateOrNull -Port $port) 12) -eq "" } 6)) { throw "o item com tempo no ar não saiu sozinho" }
  if (-not (Wait-Until { (Get-ItemStatus $extra) -eq "" } 3)) { throw "o item que saiu sozinho continua marcado como no ar" }
  Start-Sleep -Milliseconds 300   # a sessão e o diário gravam-se logo a seguir a cada mudança

  # 5. Morte à força: a guarda relança o motor, e tudo volta.
  $engineProcess = Get-EngineProcess
  if (-not $engineProcess) { throw "não encontrei o processo do motor" }
  $firstId = $engineProcess.Id
  Stop-Process -Id $firstId -Force
  $back = { $p = Get-EngineProcess; $p -and $p.Id -ne $firstId -and (Get-StateOrNull -Port $port) }
  if (-not (Wait-Until $back 8)) { throw "o motor não voltou" }

  $state = Get-StateOrNull -Port $port
  if ((Get-LayerState $state 10) -ne "hold") { throw "a camada 10 não voltou em permanência" }
  $rundown = Get-Rundown
  if (@($rundown.items).Count -ne 3) { throw "o alinhamento voltou com $(@($rundown.items).Count) itens" }
  if ($rundown.cursor -ne $rui -or $rundown.lastTaken -ne $extra) { throw "a posição não voltou: antevisão '$($rundown.cursor)', último '$($rundown.lastTaken)'" }
  $air = @($rundown.onAir)
  if ($air.Count -ne 1 -or $air[0].item -ne $ana -or $air[0].layer -ne 10) { throw "a Ana não voltou ligada à camada 10: $($rundown.onAir | ConvertTo-Json -Compress)" }
  if ((Get-ItemStatus $ana) -ne "onair") { throw "a Ana não voltou marcada como no ar" }

  # 6. Continua a operar como se nada fosse: o Rui substitui a Ana na mesma camada e depois sai.
  $null = Send-Rundown '{"command":"take"}'
  $ruiOnAir = { $s = Get-StateOrNull -Port $port; (Get-LayerState $s 10) -eq "hold" -and (@($s.layers) | Where-Object { $_.layer -eq 10 }).fields.f0 -eq "Rui Conceição" }
  if (-not (Wait-Until $ruiOnAir 5)) { throw "o Rui não substituiu a Ana na camada 10" }
  if ((Get-ItemStatus $ana) -ne "" -or (Get-ItemStatus $rui) -ne "onair") { throw "os estados dos itens não acompanharam a troca" }
  $null = Send-Rundown '{"command":"out"}'
  if (-not (Wait-Until { @((Get-StateOrNull -Port $port).layers).Count -eq 0 } 5)) { throw "tirar do ar não esvaziou o programa" }
  if (-not (Wait-Until { @((Get-Rundown).onAir).Count -eq 0 } 3)) { throw "o alinhamento ainda dá um item como no ar" }

  # 7. Fecho a pedido: o motor sai com 0 e a guarda também, sem o relançar.
  $null = Send-ApiJson -Port $port -Path "/api/shutdown"
  if (-not $guardProcess.WaitForExit(8000)) { throw "a guarda não saiu depois do fecho a pedido" }
  if ($guardProcess.ExitCode -ne 0) { throw "a guarda saiu com $($guardProcess.ExitCode) em vez de 0" }
  $session = Get-Content (Join-Path $workspace "estado\sessao.json") -Raw -Encoding UTF8 | ConvertFrom-Json
  if ($session.project -ne "evento" -or @($session.onAir).Count -ne 0) { throw "a sessão gravada no fecho não é a esperada" }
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
  Write-Host "FALHOU (alinhamento): $failure"
  exit 1
}
Write-Host "OK (alinhamento): preparado, operado, reposto depois de uma morte à força e fechado a pedido"
exit 0
