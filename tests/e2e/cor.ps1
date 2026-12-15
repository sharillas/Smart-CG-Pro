# Teste de ponta a ponta: cor e osciloscópios. Com um retângulo branco no ar, a forma de onda mostra o traço
# no topo (e sem nada no ar, em baixo); a parada e o vectorscópio respondem; o motor recusa normas e gamas
# que não conhece, e um osciloscópio que não existe; as saídas dizem a sua norma e gama.
param(
  [string]$Engine = "$PSScriptRoot\..\..\build\engine\smartcg-engine.exe"
)
. "$PSScriptRoot\comum.ps1"
Assert-Qt $Engine
Add-Type -AssemblyName System.Drawing

$workspace = Join-Path ([IO.Path]::GetTempPath()) ("smartcg-e2e-" + [Guid]::NewGuid().ToString("N"))
$port = Get-FreePort
$engineProcess = $null
$failure = $null

function Get-Scope {
  param([string]$Query)
  $bytes = Invoke-Api -Port $port -Method "GET" -Path "/api/scope.png?$Query"
  return New-Object System.Drawing.Bitmap (New-Object IO.MemoryStream (,$bytes))
}

# A linha do ponto mais brilhante de uma coluna: onde o traço da forma de onda está.
function Get-BrightestRow {
  param($Bitmap, [int]$Column)
  $best = -1
  $bestSum = -1
  for ($y = 0; $y -lt $Bitmap.Height; $y++) {
    $pixel = $Bitmap.GetPixel($Column, $y)
    $sum = [int]$pixel.R + [int]$pixel.G + [int]$pixel.B
    if ($sum -gt $bestSum) { $bestSum = $sum; $best = $y }
  }
  return $best
}

function Get-PostStatus {
  param([string]$Path, [string]$Body)
  try {
    $null = Invoke-Api -Port $port -Method "POST" -Path $Path -Body $Body
    return 200
  } catch {
    $response = $_.Exception.InnerException.Response
    if (-not $response) { $response = $_.Exception.Response }
    if ($response) { return [int]$response.StatusCode }
    throw
  }
}

function Get-GetStatus {
  param([string]$Path)
  try {
    $null = Invoke-Api -Port $port -Method "GET" -Path $Path
    return 200
  } catch {
    $response = $_.Exception.InnerException.Response
    if (-not $response) { $response = $_.Exception.Response }
    if ($response) { return [int]$response.StatusCode }
    throw
  }
}

try {
  $scene = Join-Path $workspace "cenas\cor-teste"
  New-Item -ItemType Directory -Path $scene -Force | Out-Null
  $json = '{"format":"smartcg.scene","version":1,"id":"cor-teste","name":"Cor de teste","width":1920,"height":1080,"defaultLayer":12,' +
    '"nodes":[{"id":"branco","kind":"rect","x":0,"y":0,"width":1920,"height":1080,"fill":"#FFFFFF"}]}'
  [IO.File]::WriteAllText((Join-Path $scene "scene.json"), $json, (New-Object Text.UTF8Encoding $false))

  $arguments = @("--workspace", (Quote-Argument $workspace), "--port", "$port", "--warp", "--output", "null:50")
  $engineProcess = Start-Process -FilePath $Engine -ArgumentList $arguments -PassThru -WindowStyle Hidden
  $null = $engineProcess.Handle
  if (-not (Wait-Until { Get-StateOrNull -Port $port } 20)) { throw "o motor não arrancou" }

  # 1. Sem nada no ar, o programa é preto: o traço da forma de onda está em baixo.
  $empty = Get-Scope "mode=waveform&width=640"
  if ($empty.Width -ne 640) { throw "a forma de onda devia ter 640 de largura e tem $($empty.Width)" }
  $rowBlack = Get-BrightestRow $empty 320
  $empty.Dispose()

  # 2. Com o retângulo branco no ar, o traço sobe para o topo.
  $null = Send-ApiJson -Port $port -Path "/api/playout" -Body '{"command":"play","scene":"cor-teste"}'
  $rowWhite = -1
  $found = Wait-Until {
    $scope = Get-Scope "mode=waveform&width=640"
    try { $script:rowWhite = Get-BrightestRow $scope 320 } finally { $scope.Dispose() }
    return ($script:rowWhite -ge 0 -and $script:rowWhite -lt $rowBlack - 100)
  } 8
  if (-not $found) { throw "a forma de onda não mostrou o branco: traço na linha $rowWhite, sem nada no ar estava na $rowBlack" }

  # 3. A parada e o vectorscópio respondem (o vectorscópio é quadrado) e um modo desconhecido é recusado.
  $parade = Get-Scope "mode=parade&width=480"
  if ($parade.Width -ne 480) { throw "a parada devia ter 480 de largura e tem $($parade.Width)" }
  $parade.Dispose()
  $vector = Get-Scope "mode=vector&width=360"
  if ($vector.Width -ne $vector.Height) { throw "o vectorscópio devia ser quadrado e é $($vector.Width)x$($vector.Height)" }
  $vector.Dispose()
  $status = Get-GetStatus "/api/scope.png?mode=histograma"
  if ($status -ne 400) { throw "um osciloscópio desconhecido devia dar 400 e deu $status" }

  # 4. Norma de cor e gama desconhecidas são recusadas antes de abrir fosse o que fosse.
  $status = Get-PostStatus "/api/outputs" '{"outputs":[{"display":1,"content":"fill","color":"cinema"}]}'
  if ($status -ne 422) { throw "uma norma de cor desconhecida devia dar 422 e deu $status" }
  $status = Get-PostStatus "/api/outputs" '{"outputs":[{"display":1,"content":"fill","range":"larga"}]}'
  if ($status -ne 422) { throw "uma gama desconhecida devia dar 422 e deu $status" }

  # 5. As saídas ativas dizem a norma e a gama: a saída nula é Rec. 709, gama completa.
  $state = Get-ApiJson -Port $port -Path "/api/state"
  $output = $state.outputs | Select-Object -First 1
  if (-not $output) { throw "o estado não lista nenhuma saída" }
  if ($output.color -ne "rec709" -or $output.range -ne "full") { throw "a saída devia ser rec709/full e é $($output.color)/$($output.range)" }
  if ($state.frames.dropped -ne 0) { throw "perderam-se $($state.frames.dropped) frames" }

  $null = Send-ApiJson -Port $port -Path "/api/shutdown"
  if (-not $engineProcess.WaitForExit(5000)) { throw "o motor não fechou depois do pedido" }
  if ($engineProcess.ExitCode -ne 0) { throw "o motor saiu com o código $($engineProcess.ExitCode)" }
} catch {
  $failure = $_
} finally {
  if ($engineProcess -and -not $engineProcess.HasExited) { Stop-Process -Id $engineProcess.Id -Force -ErrorAction SilentlyContinue }
  Start-Sleep -Milliseconds 300
  Remove-Item -Recurse -Force $workspace -ErrorAction SilentlyContinue
}

if ($failure) {
  Write-Host "FALHOU (cor): $failure"
  exit 1
}
Write-Host "OK (cor): osciloscópios respondem e mostram o branco, normas e gamas desconhecidas são recusadas, a saída diz rec709/full"
exit 0
