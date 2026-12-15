# Teste de ponta a ponta: um elemento de vídeo no ar. Uma sequência de duas imagens (azul, depois branco
# translúcido) a 1 frame por segundo: o programa mostra primeiro o azul e, passado um segundo, o último frame.
# Confirma ainda que a importação (GET /api/media) responde e recusa o que não existe.
param(
  [string]$Engine = "$PSScriptRoot\..\..\build\engine\smartcg-engine.exe",
  [string]$Sequencia = "$PSScriptRoot\..\..\render\tests\data\seq"
)
. "$PSScriptRoot\comum.ps1"
Assert-Qt $Engine
Add-Type -AssemblyName System.Drawing

$workspace = Join-Path ([IO.Path]::GetTempPath()) ("smartcg-e2e-" + [Guid]::NewGuid().ToString("N"))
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

try {
  $scene = Join-Path $workspace "cenas\video-teste"
  New-Item -ItemType Directory -Path (Join-Path $scene "media\seq") -Force | Out-Null
  Copy-Item -Path (Join-Path $Sequencia "*.png") -Destination (Join-Path $scene "media\seq")
  $json = '{"format":"smartcg.scene","version":1,"id":"video-teste","name":"Vídeo de teste","width":1920,"height":1080,"defaultLayer":12,' +
    '"nodes":[{"id":"clip","kind":"video","file":"media/seq","fps":1,"x":100,"y":100,"width":400,"height":300}]}'
  [IO.File]::WriteAllText((Join-Path $scene "scene.json"), $json, (New-Object Text.UTF8Encoding $false))

  $arguments = @("--workspace", (Quote-Argument $workspace), "--port", "$port", "--warp", "--output", "null:50")
  $engineProcess = Start-Process -FilePath $Engine -ArgumentList $arguments -PassThru -WindowStyle Hidden
  $null = $engineProcess.Handle
  if (-not (Wait-Until { Get-StateOrNull -Port $port } 20)) { throw "o motor não arrancou" }

  # 1. No ar: o primeiro frame da sequência (azul opaco) enche a caixa do elemento.
  $null = Send-ApiJson -Port $port -Path "/api/playout" -Body '{"command":"play","scene":"video-teste"}'
  if (-not (Wait-Until { (Get-Pixel "/api/program.png" 300 250) -eq "#0000FF" } 5)) { throw "o primeiro frame do vídeo não se vê: $(Get-Pixel '/api/program.png' 300 250)" }
  if ((Get-Pixel "/api/program.png" 1500 800) -eq "#0000FF") { throw "o vídeo saiu da sua caixa" }

  # 2. Passado um segundo muda de frame e, sem ciclo, fica no último: já não é azul.
  if (-not (Wait-Until { (Get-Pixel "/api/program.png" 300 250) -ne "#0000FF" } 5)) { throw "o vídeo não avançou para o segundo frame" }
  Start-Sleep -Milliseconds 1500
  $last = Get-Pixel "/api/program.png" 300 250
  if ($last -eq "#0000FF") { throw "o vídeo voltou ao princípio sem ser em ciclo" }

  # 3. Tirar do ar e voltar a pôr: recomeça no primeiro frame.
  $null = Send-ApiJson -Port $port -Path "/api/clear"
  $null = Send-ApiJson -Port $port -Path "/api/playout" -Body '{"command":"play","scene":"video-teste"}'
  if (-not (Wait-Until { (Get-Pixel "/api/program.png" 300 250) -eq "#0000FF" } 5)) { throw "ao pôr de novo no ar o vídeo não recomeçou" }

  # 4. A importação: o motor diz se tem ffmpeg e recusa um ficheiro que não existe.
  $media = Get-ApiJson -Port $port -Path "/api/media"
  if ($null -eq $media.ffmpeg) { throw "GET /api/media não diz se há ffmpeg" }
  if ($media.ffmpeg) {
    $status = Get-PostStatus "/api/media" '{"scene":"video-teste","file":"C:/nao/existe.mov"}'
    if ($status -lt 400) { throw "importar um ficheiro que não existe devia ser recusado e deu $status" }
  }

  $state = Get-ApiJson -Port $port -Path "/api/state"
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
  Write-Host "FALHOU (video): $failure"
  exit 1
}
Write-Host "OK (video): sequência no ar, avança e fica no último frame, recomeça ao voltar a entrar, importação responde"
exit 0
