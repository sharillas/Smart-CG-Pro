# Teste de ponta a ponta: o oráculo de exemplo vai para o ar pela API, vê-se no programa com as cores
# certas, sai, e o motor fecha a pedido sem ter perdido frames.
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

# A cor "#RRGGBB" do píxel (x, y) do programa, pedido com a largura da composição.
function Get-ProgramPixel {
  param([int]$X, [int]$Y)
  $bytes = Invoke-Api -Port $port -Method "GET" -Path "/api/program.png?width=1920"
  $bitmap = New-Object System.Drawing.Bitmap (New-Object IO.MemoryStream (,$bytes))
  try {
    if ($bitmap.Width -ne 1920 -or $bitmap.Height -ne 1080) { throw "o programa veio com $($bitmap.Width)x$($bitmap.Height) em vez de 1920x1080" }
    $pixel = $bitmap.GetPixel($X, $Y)
    return "#{0:X2}{1:X2}{2:X2}" -f $pixel.R, $pixel.G, $pixel.B
  } finally {
    $bitmap.Dispose()
  }
}

try {
  $arguments = @("--workspace", (Quote-Argument $workspace), "--port", "$port", "--warp", "--output", "null:50")
  $engineProcess = Start-Process -FilePath $Engine -ArgumentList $arguments -PassThru -WindowStyle Hidden
  $null = $engineProcess.Handle
  if (-not (Wait-Until { Get-StateOrNull -Port $port } 20)) { throw "o motor não arrancou" }

  $scenes = Get-ApiJson -Port $port -Path "/api/scenes"
  if (@($scenes.scenes | Where-Object { $_.id -eq "oraculo-de-exemplo" }).Count -ne 1) { throw "a cena de exemplo não aparece em /api/scenes" }

  # Pôr no ar.
  $play = '{"command":"play","scene":"oraculo-de-exemplo","fields":{"f0":"João Ferreira"}}'
  $answer = Send-ApiJson -Port $port -Path "/api/playout" -Body $play
  if ($answer.layer -ne 10) { throw "o oráculo devia ir para a camada 10 e foi para a $($answer.layer)" }
  if (-not (Wait-Until { (Get-LayerState (Get-StateOrNull -Port $port) 10) -eq "hold" } 5)) { throw "a camada 10 não chegou a permanência" }
  $state = Get-ApiJson -Port $port -Path "/api/state"
  $name = (@($state.layers) | Where-Object { $_.layer -eq 10 }).fields.f0
  if ($name -ne "João Ferreira") { throw "o campo chegou como '$name'" }

  $bar = Get-ProgramPixel -X 600 -Y 980
  if ($bar -ne "#12355B") { throw "a barra devia ser #12355B e é $bar" }
  $strip = Get-ProgramPixel -X 126 -Y 900
  if ($strip -ne "#3FC1F2") { throw "a faixa devia ser #3FC1F2 e é $strip" }

  # Tirar do ar.
  $null = Send-ApiJson -Port $port -Path "/api/playout" -Body '{"command":"stop","layer":10}'
  if (-not (Wait-Until { $s = Get-StateOrNull -Port $port; $s -and @($s.layers).Count -eq 0 } 5)) { throw "a camada 10 não saiu do ar" }
  $empty = Get-ProgramPixel -X 600 -Y 980
  if ($empty -ne "#3A3C41" -and $empty -ne "#2F3135") { throw "depois de sair devia ver-se o xadrez e vê-se $empty" }

  $state = Get-ApiJson -Port $port -Path "/api/state"
  if ($state.frames.dropped -ne 0) { throw "perderam-se $($state.frames.dropped) frames" }
  if ($state.frames.delivered -lt 25) { throw "só foram entregues $($state.frames.delivered) frames" }

  # Fechar a pedido.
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
  Write-Host "FALHOU (oráculo): $failure"
  exit 1
}
Write-Host "OK (oráculo): entrou, viu-se no programa com as cores certas, saiu, e o motor fechou sem perder frames"
exit 0
