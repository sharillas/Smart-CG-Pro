# Teste de ponta a ponta: uma imagem SVG numa cena desenha-se no tamanho a que sai, vai para o ar com a cor
# certa, e um SVG partido é recusado com 422 sem tocar no que está no ar.
param(
  [string]$Engine = "$PSScriptRoot\..\..\build\engine\smartcg-engine.exe",
  [string]$Exemplos = "$PSScriptRoot\..\..\exemplos"
)
. "$PSScriptRoot\comum.ps1"
Assert-Qt $Engine
Add-Type -AssemblyName System.Drawing

$workspace = New-Workspace -Exemplos $Exemplos
$port = Get-FreePort
$engineProcess = $null
$failure = $null

function Get-Pixel {
  param([string]$Path, [int]$X, [int]$Y)
  $bytes = Invoke-Api -Port $port -Method "GET" -Path "$Path`?width=1920"
  $bitmap = New-Object System.Drawing.Bitmap (New-Object IO.MemoryStream (,$bytes))
  try {
    $pixel = $bitmap.GetPixel($X, $Y)
    return "#{0:X2}{1:X2}{2:X2}" -f $pixel.R, $pixel.G, $pixel.B
  } finally {
    $bitmap.Dispose()
  }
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

function New-SceneJson {
  param([string]$Id, [string]$File)
  return '{"format":"smartcg.scene","version":1,"id":"' + $Id + '","name":"Logo","width":1920,"height":1080,"defaultLayer":14,"fields":[],' +
    '"nodes":[{"id":"logo","kind":"image","x":100,"y":800,"width":400,"height":200,"file":"' + $File + '"}],' +
    '"segments":{"in":{"duration":0,"tracks":[]},"out":{"duration":0,"tracks":[]}}}'
}

try {
  $arguments = @("--workspace", (Quote-Argument $workspace), "--port", "$port", "--warp", "--output", "null:50")
  $engineProcess = Start-Process -FilePath $Engine -ArgumentList $arguments -PassThru -WindowStyle Hidden
  $null = $engineProcess.Handle
  if (-not (Wait-Until { Get-StateOrNull -Port $port } 20)) { throw "o motor não arrancou" }

  $created = Send-ApiJson -Port $port -Path "/api/scenes" -Body '{"command":"create","name":"Logo","width":1920,"height":1080}'
  $id = $created.id
  $assets = Join-Path $workspace "cenas\$id\assets"
  New-Item -ItemType Directory -Path $assets -Force | Out-Null
  # Um SVG de 100x50 com um quadrado vermelho que ocupa o lado esquerdo; a cena estica-o para 400x200.
  $svg = '<svg xmlns="http://www.w3.org/2000/svg" width="100" height="50" viewBox="0 0 100 50"><rect x="0" y="0" width="50" height="50" fill="#C4302B"/></svg>'
  [IO.File]::WriteAllText((Join-Path $assets "logo.svg"), $svg)
  [IO.File]::WriteAllText((Join-Path $assets "partido.svg"), '<svg xmlns="http://www.w3.org/2000/svg" width="100" height="50"><rect')

  # Rascunho: o quadrado ocupa metade da largura do elemento (x de 100 a 300) e o resto fica transparente.
  $scene = New-SceneJson -Id $id -File "assets/logo.svg"
  $draft = Send-ApiJson -Port $port -Path "/api/editor" -Body ('{"command":"show","id":"' + $id + '","scene":' + $scene + ',"segment":"hold","t":0}')
  $box = @($draft.nodes | Where-Object { $_.id -eq "logo" })[0]
  if ($box.width -ne 400 -or $box.height -ne 200) { throw "a caixa do logo devia ser 400x200 e é $($box.width)x$($box.height)" }
  if (-not (Wait-Until { (Get-Pixel "/api/editor.png" 200 900) -eq "#C4302B" } 5)) { throw "o SVG não aparece no palco: $(Get-Pixel '/api/editor.png' 200 900)" }
  if ((Get-Pixel "/api/editor.png" 400 900) -eq "#C4302B") { throw "o SVG não devia cobrir a metade direita" }
  # Uma aresta nítida: o SVG foi desenhado ao tamanho final, não esticado a partir de 100 px.
  if ((Get-Pixel "/api/editor.png" 297 900) -ne "#C4302B") { throw "a aresta do quadrado devia estar em x=300" }
  if ((Get-Pixel "/api/editor.png" 303 900) -eq "#C4302B") { throw "a aresta do quadrado passou de x=300" }

  # No ar.
  $null = Send-ApiJson -Port $port -Path "/api/scenes" -Body ('{"command":"save","id":"' + $id + '","scene":' + $scene + '}')
  $null = Send-ApiJson -Port $port -Path "/api/playout" -Body ('{"command":"play","scene":"' + $id + '"}')
  if (-not (Wait-Until { (Get-LayerState (Get-StateOrNull -Port $port) 14) -eq "hold" } 5)) { throw "a camada 14 não chegou a permanência" }
  if ((Get-Pixel "/api/program.png" 200 900) -ne "#C4302B") { throw "o SVG não aparece no programa" }

  # Um SVG partido é recusado e o programa fica como estava.
  $broken = New-SceneJson -Id $id -File "assets/partido.svg"
  $status = Get-PostStatus "/api/editor" ('{"command":"show","id":"' + $id + '","scene":' + $broken + '}')
  if ($status -ne 422) { throw "um SVG partido devia dar 422 e deu $status" }
  if ((Get-Pixel "/api/program.png" 200 900) -ne "#C4302B") { throw "o SVG partido mexeu no programa" }

  $state = Get-ApiJson -Port $port -Path "/api/state"
  if ($state.frames.dropped -ne 0) { throw "perderam-se $($state.frames.dropped) frames" }
  $null = Send-ApiJson -Port $port -Path "/api/shutdown"
  if (-not $engineProcess.WaitForExit(5000)) { throw "o motor não fechou depois do pedido" }
} catch {
  $failure = $_
} finally {
  if ($engineProcess -and -not $engineProcess.HasExited) { Stop-Process -Id $engineProcess.Id -Force -ErrorAction SilentlyContinue }
  Start-Sleep -Milliseconds 300
  Remove-Item -Recurse -Force $workspace -ErrorAction SilentlyContinue
}

if ($failure) {
  Write-Host "FALHOU (svg): $failure"
  exit 1
}
Write-Host "OK (svg): o SVG desenha-se ao tamanho final, vai para o ar e um SVG partido é recusado"
exit 0
