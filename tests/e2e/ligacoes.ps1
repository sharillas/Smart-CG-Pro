# Teste de ponta a ponta: o motor verdadeiro, com uma fonte de dados em CSV e os três leitores de rede ligados.
# Um disparo OSC põe um item no ar com o valor da folha; mudar a folha atualiza o ar; um RossTalk e um tally
# (enviados por sockets verdadeiros) tiram-no e põem-no outra vez pela tecla F.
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

function Get-FreeUdpPort {
  $udp = New-Object System.Net.Sockets.UdpClient (New-Object System.Net.IPEndPoint ([System.Net.IPAddress]::Loopback, 0))
  $found = $udp.Client.LocalEndPoint.Port
  $udp.Close()
  return $found
}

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

# Uma mensagem OSC sem argumentos: o endereço e a lista de tipos vazia, cada um acabado em zeros até múltiplo de 4.
function New-OscPacket {
  param([string]$Address)
  $bytes = New-Object System.Collections.Generic.List[byte]
  foreach ($text in @($Address, ",")) {
    $bytes.AddRange([Text.Encoding]::ASCII.GetBytes($text))
    $bytes.Add(0)
    while ($bytes.Count % 4 -ne 0) { $bytes.Add(0) }
  }
  return ,$bytes.ToArray()
}

function Send-Udp {
  param([int]$To, [byte[]]$Bytes)
  $client = New-Object System.Net.Sockets.UdpClient
  try { $null = $client.Send($Bytes, $Bytes.Length, "127.0.0.1", $To) } finally { $client.Close() }
}

function Send-Tcp {
  param([int]$To, [string]$Text)
  $client = New-Object System.Net.Sockets.TcpClient
  try {
    $client.Connect("127.0.0.1", $To)
    $bytes = [Text.Encoding]::ASCII.GetBytes($Text)
    $client.GetStream().Write($bytes, 0, $bytes.Length)
    $client.GetStream().Flush()
    Start-Sleep -Milliseconds 100
  } finally { $client.Close() }
}

# Um pacote TSL UMD 3.1: 18 bytes, endereço com o bit 7 ligado, controlo (bit 0 = lâmpada 1) e 16 letras.
function New-TslPacket {
  param([int]$Address, [int]$Control)
  $bytes = New-Object byte[] 18
  $bytes[0] = 0x80 + $Address
  $bytes[1] = $Control
  for ($i = 2; $i -lt 18; $i++) { $bytes[$i] = 0x20 }
  return ,$bytes
}

function Get-Field {
  param([int]$Layer, [string]$Field)
  $state = Get-StateOrNull -Port $port
  if (-not $state) { return "" }
  foreach ($entry in @($state.layers)) { if ($entry.layer -eq $Layer) { return [string]$entry.fields.$Field } }
  return ""
}

try {
  $oscPort = Get-FreeUdpPort
  $tallyPort = Get-FreeUdpPort
  $rossPort = Get-FreeTcpPort -Avoid @($port, ($port + 1), ($port + 2))
  $csv = Join-Path $workspace "placar.csv"
  [IO.File]::WriteAllText($csv, "casa,fora`nBenfica,Porto`n")
  $fontes = @{ sources = @(@{ id = "placar"; kind = "file"; location = ($csv -replace '\\', '/'); interval = 1 }) }
  [IO.File]::WriteAllText((Join-Path $workspace "fontes.json"), ($fontes | ConvertTo-Json -Depth 5))
  $ligacoes = @{
    osc = @{ enabled = $true; port = $oscPort }
    rosstalk = @{ enabled = $true; port = $rossPort }
    tally = @{ enabled = $true; port = $tallyPort }
    bindings = @(
      @{ when = @{ rosstalk = "GPI 7" }; do = @{ command = "key"; key = "F2" } },
      @{ when = @{ tally = @{ source = 5; state = "on" } }; do = @{ command = "key"; key = "F2" } }
    )
  }
  [IO.File]::WriteAllText((Join-Path $workspace "ligacoes.json"), ($ligacoes | ConvertTo-Json -Depth 8))

  $arguments = @("--workspace", (Quote-Argument $workspace), "--port", "$port", "--warp", "--output", "null:50")
  $engineProcess = Start-Process -FilePath $Engine -ArgumentList $arguments -PassThru -WindowStyle Hidden
  $null = $engineProcess.Handle
  if (-not (Wait-Until { Get-StateOrNull -Port $port } 20)) { throw "o motor não arrancou" }

  $null = Wait-Until { $l = Get-ApiJson -Port $port -Path "/api/links"; $l.osc.listening -and $l.rosstalk.listening -and $l.tally.listening } 5
  $links = Get-ApiJson -Port $port -Path "/api/links"
  if (-not ($links.osc.listening -and $links.rosstalk.listening -and $links.tally.listening)) { throw "os três leitores deviam estar à escuta: $($links | ConvertTo-Json -Depth 6 -Compress)" }
  if (-not (Wait-Until { (Get-ApiJson -Port $port -Path "/api/data").sources[0].state -eq "ok" } 5)) { throw "a fonte de dados não leu a folha" }

  $null = Send-ApiJson -Port $port -Path "/api/rundown" -Body '{"command":"add","scene":"oraculo-de-exemplo","fields":{"f0":"{{placar.casa}}"},"key":"F2"}'

  # OSC: pôr no ar o item da antevisão. O texto que chega ao ar leva o valor da folha.
  Send-Udp -To $oscPort -Bytes (New-OscPacket "/smartcg/take")
  if (-not (Wait-Until { (Get-LayerState (Get-StateOrNull -Port $port) 10) -eq "hold" } 5)) { throw "o OSC não pôs o item no ar" }
  if ((Get-Field 10 "f0") -ne "Benfica") { throw "o campo devia ser Benfica e é '$(Get-Field 10 'f0')'" }

  # A folha muda e o ar acompanha, sem ninguém pedir.
  [IO.File]::WriteAllText($csv, "casa,fora`nSporting,Braga`n")
  if (-not (Wait-Until { (Get-Field 10 "f0") -eq "Sporting" } 8)) { throw "o ar não acompanhou a folha: '$(Get-Field 10 'f0')'" }

  # RossTalk, por TCP: GPI 7 carrega na tecla F2, que tira o item.
  Send-Tcp -To $rossPort -Text "GPI 7`r`n"
  if (-not (Wait-Until { (Get-LayerState (Get-StateOrNull -Port $port) 10) -eq "" } 5)) { throw "o RossTalk não tirou o item" }

  # Tally: a lâmpada da fonte 5 acende e a tecla F2 volta a pôr o item no ar. Repetir o pacote não repete o disparo.
  Send-Udp -To $tallyPort -Bytes (New-TslPacket -Address 5 -Control 1)
  if (-not (Wait-Until { (Get-LayerState (Get-StateOrNull -Port $port) 10) -eq "hold" } 5)) { throw "o tally não pôs o item no ar" }
  Send-Udp -To $tallyPort -Bytes (New-TslPacket -Address 5 -Control 1)
  Start-Sleep -Milliseconds 400
  if ((Get-LayerState (Get-StateOrNull -Port $port) 10) -ne "hold") { throw "um tally repetido não devia tirar o item" }

  $links = Get-ApiJson -Port $port -Path "/api/links"
  if ($links.osc.received -lt 1 -or $links.rosstalk.received -lt 1 -or $links.tally.received -lt 1) { throw "os contadores não contaram os disparos" }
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
  Write-Host "FALHOU (ligacoes): $failure"
  exit 1
}
Write-Host "OK (ligacoes): OSC, RossTalk e tally disparam o alinhamento, e a folha de dados atualiza o que está no ar"
exit 0
