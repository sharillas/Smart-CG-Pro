# Ajudas partilhadas pelos testes de ponta a ponta. Incluir com:  . "$PSScriptRoot\comum.ps1"
#
# Estes testes correm com scripts\test.bat. Para correr um à mão a partir da pasta build, as DLL do Qt
# têm de estar no PATH (scripts\env.bat trata disso); numa pasta instalada já estão ao lado dos programas.

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

# Confirma que o programa encontra as DLL do Qt (ao lado dele ou no PATH) antes de o lançar. Sem isto o
# Windows abre um pop-up "Erro do sistema" por cada DLL em falta, em vez de uma mensagem que se perceba.
function Assert-Qt {
  param([string]$Exe)
  $folders = @((Split-Path -Parent (Resolve-Path $Exe)).ToString()) + ($env:PATH -split ";" | Where-Object { $_ })
  foreach ($folder in $folders) { if (Test-Path (Join-Path $folder "Qt6Core.dll")) { return } }
  throw "as DLL do Qt não estão ao lado de $Exe nem no PATH: corre os testes com scripts\test.bat (ou chama scripts\env.bat antes)"
}

# Um pedido à API do motor. Devolve os bytes da resposta; lança se o motor não responder ou responder com erro.
function Invoke-Api {
  param([int]$Port, [string]$Method, [string]$Path, [string]$Body = "")
  $request = [System.Net.HttpWebRequest]::Create("http://127.0.0.1:$Port$Path")
  $request.Method = $Method
  $request.Proxy = $null
  $request.KeepAlive = $false
  $request.Timeout = 5000
  if ($Method -eq "POST") {
    $bytes = [Text.Encoding]::UTF8.GetBytes($Body)
    $request.ContentType = "application/json"
    $request.ContentLength = $bytes.Length
    $stream = $request.GetRequestStream()
    $stream.Write($bytes, 0, $bytes.Length)
    $stream.Close()
  }
  $response = $request.GetResponse()
  try {
    $memory = New-Object IO.MemoryStream
    $response.GetResponseStream().CopyTo($memory)
    return ,$memory.ToArray()
  } finally {
    $response.Close()
  }
}

function Get-ApiJson {
  param([int]$Port, [string]$Path)
  return [Text.Encoding]::UTF8.GetString((Invoke-Api -Port $Port -Method "GET" -Path $Path)) | ConvertFrom-Json
}

function Send-ApiJson {
  param([int]$Port, [string]$Path, [string]$Body = "")
  return [Text.Encoding]::UTF8.GetString((Invoke-Api -Port $Port -Method "POST" -Path $Path -Body $Body)) | ConvertFrom-Json
}

# O estado do motor, ou $null se ele não responder.
function Get-StateOrNull {
  param([int]$Port)
  try { return Get-ApiJson -Port $Port -Path "/api/state" } catch { return $null }
}

# Espera até a condição devolver verdadeiro. Devolve $false se o tempo acabar.
function Wait-Until {
  param([scriptblock]$Condition, [double]$Seconds = 5)
  $limit = [DateTime]::UtcNow.AddSeconds($Seconds)
  while ([DateTime]::UtcNow -lt $limit) {
    if (& $Condition) { return $true }
    Start-Sleep -Milliseconds 50
  }
  return $false
}

# O estado ("in", "hold", "out") de uma camada, ou "" se estiver vazia.
function Get-LayerState {
  param($State, [int]$Layer)
  if (-not $State) { return "" }
  foreach ($entry in @($State.layers)) { if ($entry.layer -eq $Layer) { return $entry.state } }
  return ""
}

# Duas portas livres seguidas (REST e WebSocket). Devolve a primeira.
function Get-FreePort {
  for ($attempt = 0; $attempt -lt 50; $attempt++) {
    $first = New-Object System.Net.Sockets.TcpListener ([System.Net.IPAddress]::Loopback, 0)
    $first.Start()
    $port = $first.LocalEndpoint.Port
    try {
      $second = New-Object System.Net.Sockets.TcpListener ([System.Net.IPAddress]::Loopback, ($port + 1))
      $second.Start()
      $second.Stop()
      return $port
    } catch {
    } finally {
      $first.Stop()
    }
  }
  throw "não encontrei duas portas livres seguidas"
}

# Uma pasta de trabalho temporária com as cenas de exemplo.
function New-Workspace {
  param([string]$Exemplos)
  $path = Join-Path ([IO.Path]::GetTempPath()) ("smartcg-e2e-" + [Guid]::NewGuid().ToString("N"))
  New-Item -ItemType Directory -Path $path | Out-Null
  Copy-Item -Recurse -Path (Join-Path $Exemplos "cenas") -Destination (Join-Path $path "cenas")
  return $path
}

# Põe um argumento entre aspas para Start-Process (que junta os argumentos sem as pôr).
function Quote-Argument {
  param([string]$Value)
  return '"' + $Value + '"'
}
