# Teste de ponta a ponta: o motor verdadeiro como dispositivo MOS. Um NCS em UTF-16 (por TCP, como o ENPS) manda um
# alinhamento; outro em UTF-8 acrescenta-lhe uma história; aparece no projeto "MOS", sem nada no ar. Depois de reiniciar
# o motor, o NCS continua a poder mudar o alinhamento. Os erros voltam como NACK.
param(
  [string]$Engine = "$PSScriptRoot\..\..\build\engine\smartcg-engine.exe",
  [string]$Exemplos = "$PSScriptRoot\..\..\exemplos"
)
. "$PSScriptRoot\comum.ps1"
Assert-Qt $Engine

$workspace = New-Workspace -Exemplos $Exemplos
$port = Get-FreePort
$engineProcess = $null
$failure = $null

# O Windows entrega portas seguidas: a que o motor usa para a API (e a seguinte) tem de ficar de fora.
function Get-FreeTcpPort {
  param([int[]]$Avoid)
  for ($attempt = 0; $attempt -lt 50; $attempt++) {
    $listener = New-Object System.Net.Sockets.TcpListener ([System.Net.IPAddress]::Loopback, 0)
    $listener.Start()
    $found = $listener.LocalEndpoint.Port
    $listener.Stop()
    if ($Avoid -notcontains $found) { return $found }
  }
  throw "não encontrei uma porta TCP livre"
}

function Start-Engine {
  $arguments = @("--workspace", (Quote-Argument $workspace), "--port", "$port", "--warp", "--output", "null:50")
  $script:engineProcess = Start-Process -FilePath $Engine -ArgumentList $arguments -PassThru -WindowStyle Hidden
  $null = $script:engineProcess.Handle
  if (-not (Wait-Until { Get-StateOrNull -Port $port } 20)) { throw "o motor não arrancou" }
}

function Stop-Engine {
  $null = Send-ApiJson -Port $port -Path "/api/shutdown"
  if (-not $script:engineProcess.WaitForExit(5000)) { throw "o motor não fechou depois do pedido" }
}

# Manda uma mensagem MOS na codificação pedida e devolve a resposta (em texto), ou "" se não houver.
function Send-Mos {
  param([int]$MosPort, [string]$Xml, [string]$Encoding)
  $enc = if ($Encoding -eq "utf16") { New-Object System.Text.UnicodeEncoding $true, $false } else { New-Object System.Text.UTF8Encoding $false }
  $client = New-Object System.Net.Sockets.TcpClient
  $client.Connect("127.0.0.1", $MosPort)
  try {
    $stream = $client.GetStream()
    $stream.ReadTimeout = 5000
    $bytes = $enc.GetBytes($Xml)
    $stream.Write($bytes, 0, $bytes.Length)
    $received = New-Object System.IO.MemoryStream
    $buffer = New-Object byte[] 4096
    $deadline = [DateTime]::UtcNow.AddSeconds(5)
    while ([DateTime]::UtcNow -lt $deadline) {
      try { $count = $stream.Read($buffer, 0, $buffer.Length) } catch { break }
      if ($count -le 0) { break }
      $received.Write($buffer, 0, $count)
      if ($enc.GetString($received.ToArray()).Contains("</mos>")) { break }
    }
    return $enc.GetString($received.ToArray())
  } finally { $client.Close() }
}

function New-Mos {
  param([string]$Body)
  return "<mos><mosID>smartcg.mos</mosID><ncsID>enps</ncsID><messageID>1</messageID>$Body</mos>"
}

function New-MosItem {
  param([string]$Id, [string]$Text)
  return "<item><itemID>$Id</itemID><objID>mos-teste</objID><mosPayload><scene>mos-teste</scene><field id='f0'>$Text</field></mosPayload></item>"
}

function New-MosStory {
  param([string]$Id, [string]$Items)
  return "<story><storyID>$Id</storyID><storySlug>$Id</storySlug>$Items</story>"
}

function Get-MosRundowns {
  $projects = Get-ApiJson -Port $port -Path "/api/projects"
  $mos = $projects.projects | Where-Object { $_.name -eq "MOS" } | Select-Object -First 1
  if (-not $mos) { return @() }
  return @($mos.rundowns | Where-Object { $_.name -eq "Jornal das 20" })
}

try {
  $scene = Join-Path $workspace "cenas\mos-teste"
  New-Item -ItemType Directory -Path $scene -Force | Out-Null
  $json = '{"format":"smartcg.scene","version":1,"id":"mos-teste","name":"MOS de teste","width":1920,"height":1080,"defaultLayer":11,' +
    '"fields":[{"id":"f0","label":"Texto","default":""}],' +
    '"nodes":[{"id":"fundo","kind":"rect","x":0,"y":900,"width":1920,"height":120,"fill":"#12355B"}]}'
  [IO.File]::WriteAllText((Join-Path $scene "scene.json"), $json, (New-Object Text.UTF8Encoding $false))

  $upper = Get-FreeTcpPort -Avoid @($port, ($port + 1))
  $lower = Get-FreeTcpPort -Avoid @($port, ($port + 1), $upper)
  [IO.File]::WriteAllText((Join-Path $workspace "mos.json"), ('{"enabled":true,"upperPort":' + $upper + ',"lowerPort":' + $lower + '}'), (New-Object Text.UTF8Encoding $false))
  Start-Engine

  # 1. As duas portas estão abertas.
  $status = Get-ApiJson -Port $port -Path "/api/mos"
  if (-not $status.upper.listening -or -not $status.lower.listening) { throw "o MOS devia estar à escuta nas duas portas: $($status | ConvertTo-Json -Compress)" }

  # 2. Batimento e identificação, em UTF-16.
  $reply = Send-Mos $upper (New-Mos "<heartbeat><time>2026-12-15T15:00:00</time></heartbeat>") "utf16"
  if (-not $reply.Contains("<heartbeat>")) { throw "o batimento devia ter resposta: '$reply'" }
  $reply = Send-Mos $upper (New-Mos "<reqMachInfo/>") "utf16"
  if (-not $reply.Contains("<listMachInfo>")) { throw "a identificação devia ter resposta: '$reply'" }

  # 3. Um alinhamento em UTF-16: aparece no projeto MOS, com os dois itens, e sem nada no ar.
  $items = (New-MosItem "I1" "Ana Café") + (New-MosItem "I2" "Bruno")
  $reply = Send-Mos $upper (New-Mos ("<roCreate><roID>R1</roID><roSlug>Jornal das 20</roSlug>" + (New-MosStory "S1" $items) + "</roCreate>")) "utf16"
  if (-not $reply.Contains("<roStatus>OK</roStatus>")) { throw "o roCreate devia dar OK: '$reply'" }
  $rundown = @(Get-MosRundowns)
  if ($rundown.Count -ne 1 -or $rundown[0].items -ne 2) { throw "devia haver um alinhamento com 2 itens no projeto MOS: $($rundown | ConvertTo-Json -Compress)" }
  $state = Get-ApiJson -Port $port -Path "/api/state"
  if (@($state.layers).Count -ne 0) { throw "o MOS não põe nada no ar, mas há camadas: $(@($state.layers).Count)" }

  # 4. O operador abre-o; um NCS em UTF-8 acrescenta uma história e o alinhamento aberto muda.
  $project = (Get-ApiJson -Port $port -Path "/api/projects").projects | Where-Object { $_.name -eq "MOS" } | Select-Object -First 1
  $open = '{"command":"open","project":"' + $project.id + '","rundown":"' + $rundown[0].id + '"}'
  $null = Send-ApiJson -Port $port -Path "/api/projects" -Body $open
  $opened = Get-ApiJson -Port $port -Path "/api/rundown"
  if (@($opened.items).Count -ne 2 -or $opened.items[0].fields.f0 -ne "Ana Café") { throw "o alinhamento aberto devia ter 2 itens, o primeiro com Ana Café" }
  $reply = Send-Mos $upper (New-Mos ("<roStoryAppend><roID>R1</roID>" + (New-MosStory "S2" (New-MosItem "I3" "Carla")) + "</roStoryAppend>")) "utf8"
  if (-not $reply.Contains("<roStatus>OK</roStatus>")) { throw "o roStoryAppend devia dar OK: '$reply'" }
  $opened = Get-ApiJson -Port $port -Path "/api/rundown"
  if (@($opened.items).Count -ne 3 -or $opened.items[2].fields.f0 -ne "Carla") { throw "o alinhamento aberto devia ter agora 3 itens, o último a Carla" }

  # 5. Um alinhamento que não existe volta como erro, e a porta dos objetos não aceita alinhamentos.
  $reply = Send-Mos $upper (New-Mos ("<roStoryAppend><roID>NAO</roID>" + (New-MosStory "S9" (New-MosItem "I9" "x")) + "</roStoryAppend>")) "utf8"
  if ($reply.Contains("<roStatus>OK</roStatus>") -or -not $reply.Contains("roCreate")) { throw "um alinhamento desconhecido devia dar erro com o motivo: '$reply'" }
  $reply = Send-Mos $lower (New-Mos ("<roCreate><roID>R2</roID>" + (New-MosStory "S1" (New-MosItem "I1" "y")) + "</roCreate>")) "utf8"
  if ($reply.Contains("<roStatus>OK</roStatus>") -or -not $reply.Contains("$upper")) { throw "a porta dos objetos devia recusar o alinhamento e dizer a porta certa: '$reply'" }

  # 6. Depois de reiniciar o motor o NCS continua a poder mudar o alinhamento (o mapa de ids ficou gravado).
  Stop-Engine
  Start-Engine
  $reply = Send-Mos $upper (New-Mos "<roItemDelete><roID>R1</roID><storyID>S1</storyID><itemID>I1</itemID></roItemDelete>") "utf16"
  if (-not $reply.Contains("<roStatus>OK</roStatus>")) { throw "depois de reiniciar o roItemDelete devia dar OK: '$reply'" }
  $opened = Get-ApiJson -Port $port -Path "/api/rundown"
  if (@($opened.items).Count -ne 2) { throw "depois de reiniciar e apagar um item devia haver 2 itens e há $(@($opened.items).Count)" }

  Stop-Engine
  if ($engineProcess.ExitCode -ne 0) { throw "o motor saiu com o código $($engineProcess.ExitCode)" }
} catch {
  $failure = $_
} finally {
  if ($engineProcess -and -not $engineProcess.HasExited) { Stop-Process -Id $engineProcess.Id -Force -ErrorAction SilentlyContinue }
  Start-Sleep -Milliseconds 300
  Remove-Item -Recurse -Force $workspace -ErrorAction SilentlyContinue
}

if ($failure) {
  Write-Host "FALHOU (mos): $failure"
  exit 1
}
Write-Host "OK (mos): alinhamento por TCP em UTF-16 e UTF-8, projeto MOS sem nada no ar, erros como NACK, sobrevive ao reinício"
exit 0
