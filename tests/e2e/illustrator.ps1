# Teste de ponta a ponta: a cena que o script do Illustrator escreve (SVG de camadas e um campo de texto) é
# lida pelo motor, vai para o ar e vê-se no programa com as cores certas.
param(
  [string]$Engine = "$PSScriptRoot\..\..\build\engine\smartcg-engine.exe",
  [string]$Exemplos = "$PSScriptRoot\..\..\exemplos",
  [string]$Node = "node"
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

try {
  & $Node (Join-Path $PSScriptRoot "..\..\ferramentas\illustrator\testes\gerar-cena.js") $workspace
  if ($LASTEXITCODE -ne 0) { throw "o gerador da cena do Illustrator falhou ($LASTEXITCODE)" }

  $arguments = @("--workspace", (Quote-Argument $workspace), "--port", "$port", "--warp", "--output", "null:50")
  $engineProcess = Start-Process -FilePath $Engine -ArgumentList $arguments -PassThru -WindowStyle Hidden
  $null = $engineProcess.Handle
  if (-not (Wait-Until { Get-StateOrNull -Port $port } 20)) { throw "o motor não arrancou" }

  $listed = @((Get-ApiJson -Port $port -Path "/api/scenes").scenes | Where-Object { $_.id -eq "ilustrador" })
  if ($listed.Count -ne 1) { throw "a cena do Illustrator não aparece em /api/scenes" }
  $scene = Get-ApiJson -Port $port -Path "/api/scene?id=ilustrador"
  if (@($scene.fields).Count -ne 1 -or $scene.fields[0].id -ne "nome" -or $scene.fields[0].default -ne "Maria Lopes") { throw "o campo #Nome não ficou como campo de texto" }

  $null = Send-ApiJson -Port $port -Path "/api/playout" -Body '{"command":"play","scene":"ilustrador","fields":{"nome":"Ana Reis"}}'
  if (-not (Wait-Until { (Get-LayerState (Get-StateOrNull -Port $port) 10) -eq "hold" } 5)) { throw "a camada 10 não chegou a permanência" }
  $state = Get-ApiJson -Port $port -Path "/api/state"
  if ((@($state.layers) | Where-Object { $_.layer -eq 10 }).fields.nome -ne "Ana Reis") { throw "o campo chegou ao motor com outro valor" }

  $fundo = Get-Pixel "/api/program.png" 450 990
  if ($fundo -ne "#12355B") { throw "o fundo devia ser #12355B e é $fundo" }
  $bola = Get-Pixel "/api/program.png" 650 900
  if ($bola -ne "#C4302B") { throw "a bola devia ser #C4302B e é $bola" }
  if ((Get-Pixel "/api/program.png" 602 852) -eq "#C4302B") { throw "o canto da bola devia estar vazio (é um círculo)" }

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
  Write-Host "FALHOU (illustrator): $failure"
  exit 1
}
Write-Host "OK (illustrator): a cena do script do Illustrator foi lida pelo motor, foi para o ar e vê-se com as cores certas"
exit 0
