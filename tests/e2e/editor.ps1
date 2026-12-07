# Teste de ponta a ponta: o que o editor faz, pela API. Cria uma cena, desenha-a em rascunho no palco sem tocar
# no programa, grava-a, põe-na no ar com as cores certas, duplica-a e apaga a cópia.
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

# A cor "#RRGGBB" do píxel (x, y) de uma imagem do motor pedida com 1920 de largura.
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

# O código HTTP com que o motor responde a um POST (200 se correr bem).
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

function Get-SceneIds { return @((Get-ApiJson -Port $port -Path "/api/scenes").scenes | ForEach-Object { $_.id }) }

# A cena que o editor escreveria: uma barra azul, uma bola vermelha, um texto ligado a um campo e apertado a
# 400 px, e a barra a revelar-se da esquerda na entrada.
function New-SceneJson {
  param([string]$Id, [string]$Fill = "#12355B")
  return @"
{"format":"smartcg.scene","version":1,"id":"$Id","name":"Rodapé de teste","width":1920,"height":1080,"defaultLayer":14,
 "fields":[{"id":"f0","title":"Texto","type":"text","default":"Última hora"}],
 "nodes":[
  {"id":"barra","kind":"rect","name":"Barra","x":100,"y":900,"width":800,"height":100,"fill":"$Fill","editor":{"in":{"preset":"reveal-from-left","duration":0.3,"delay":0,"ease":"easeOut","distance":80}}},
  {"id":"bola","kind":"ellipse","x":1000,"y":900,"width":100,"height":100,"fill":"#C4302B"},
  {"id":"texto","kind":"text","x":120,"y":920,"field":"f0","text":"Última hora","fontFamily":"Arial","fontSize":48,"fontWeight":700,"color":"#FFFFFF","maxWidth":400},
  {"id":"escondido","kind":"rect","visible":false,"x":0,"y":0,"width":1920,"height":1080,"fill":"#00FF00"}],
 "segments":{"in":{"duration":0.3,"tracks":[{"node":"barra","property":"clipRight","keys":[{"t":0,"v":1},{"t":0.3,"v":0,"ease":"easeOut"}]}]},
             "out":{"duration":0,"tracks":[]}}}
"@
}

try {
  $arguments = @("--workspace", (Quote-Argument $workspace), "--port", "$port", "--warp", "--output", "null:50")
  $engineProcess = Start-Process -FilePath $Engine -ArgumentList $arguments -PassThru -WindowStyle Hidden
  $null = $engineProcess.Handle
  if (-not (Wait-Until { Get-StateOrNull -Port $port } 20)) { throw "o motor não arrancou" }

  # 1. Criar: a cena nasce vazia, com a resolução pedida, e aparece na lista.
  $created = Send-ApiJson -Port $port -Path "/api/scenes" -Body '{"command":"create","name":"Rodapé de teste","width":1920,"height":1080}'
  $id = $created.id
  if ($id -ne "rodape-de-teste") { throw "a cena nova ficou com o id '$id'" }
  $listed = @((Get-ApiJson -Port $port -Path "/api/scenes").scenes | Where-Object { $_.id -eq $id })
  if ($listed.Count -ne 1 -or $listed[0].width -ne 1920 -or $listed[0].height -ne 1080) { throw "a cena nova não aparece na lista com o seu tamanho" }
  $stored = Get-ApiJson -Port $port -Path "/api/scene?id=$id"
  if (@($stored.nodes).Count -ne 0) { throw "a cena nova não nasceu vazia" }

  # 2. Rascunho: o palco mostra a cena, o motor devolve as caixas, e o programa não muda.
  $scene = New-SceneJson -Id $id
  $draft = Send-ApiJson -Port $port -Path "/api/editor" -Body ('{"command":"show","id":"' + $id + '","scene":' + $scene + ',"segment":"hold","t":0}')
  if ($draft.width -ne 1920 -or $draft.height -ne 1080) { throw "o rascunho veio com $($draft.width)x$($draft.height)" }
  $bar = @($draft.nodes | Where-Object { $_.id -eq "barra" })[0]
  if ($bar.x -ne 100 -or $bar.y -ne 900 -or $bar.width -ne 800 -or $bar.height -ne 100) { throw "a caixa da barra não é a da cena: $($bar | ConvertTo-Json -Compress)" }
  $text = @($draft.nodes | Where-Object { $_.id -eq "texto" })[0]
  if ($text.width -le 0 -or $text.width -gt 400.5) { throw "o texto devia caber na largura máxima de 400 e tem $($text.width)" }
  if (-not (Wait-Until { (Get-Pixel "/api/editor.png" 800 980) -eq "#12355B" } 5)) { throw "o palco não mostra a barra: $(Get-Pixel '/api/editor.png' 800 980)" }
  if ((Get-Pixel "/api/editor.png" 1050 950) -ne "#C4302B") { throw "o palco não mostra a elipse" }
  $hidden = Get-Pixel "/api/editor.png" 1500 300
  if ($hidden -eq "#00FF00") { throw "um elemento escondido foi desenhado" }
  $state = Get-ApiJson -Port $port -Path "/api/state"
  if (@($state.layers).Count -ne 0) { throw "o rascunho pôs alguma coisa no ar" }
  $program = Get-Pixel "/api/program.png" 800 980
  if ($program -eq "#12355B") { throw "o rascunho apareceu no programa" }

  # 3. A meio da entrada a barra ainda só se revelou em parte: o lado direito está por aparecer.
  $null = Send-ApiJson -Port $port -Path "/api/editor" -Body ('{"command":"show","id":"' + $id + '","scene":' + $scene + ',"segment":"in","t":0}')
  if (-not (Wait-Until { (Get-Pixel "/api/editor.png" 800 980) -ne "#12355B" } 5)) { throw "no princípio da entrada a barra já estava toda à vista" }

  # 4. Uma cena com erros é recusada com 422 e o palco fica como estava.
  $broken = $scene.Replace('"field":"f0"', '"field":"nao-existe"')
  $status = Get-PostStatus "/api/editor" ('{"command":"show","id":"' + $id + '","scene":' + $broken + '}')
  if ($status -ne 422) { throw "uma cena com erros devia dar 422 e deu $status" }
  $status = Get-PostStatus "/api/scenes" ('{"command":"save","id":"' + $id + '","scene":' + $broken + '}')
  if ($status -ne 422) { throw "gravar uma cena com erros devia dar 422 e deu $status" }
  if (@((Get-ApiJson -Port $port -Path "/api/scene?id=$id").nodes).Count -ne 0) { throw "uma gravação recusada mexeu no ficheiro" }

  # 5. Gravar: fica em disco tal como foi enviada, com o que o editor lá guardou.
  $null = Send-ApiJson -Port $port -Path "/api/scenes" -Body ('{"command":"save","id":"' + $id + '","scene":' + $scene + '}')
  $file = Join-Path $workspace "cenas\$id\scene.json"
  if (-not (Test-Path $file)) { throw "a cena não ficou gravada em disco" }
  $stored = Get-ApiJson -Port $port -Path "/api/scene?id=$id"
  if (@($stored.nodes).Count -ne 4) { throw "a cena gravada tem $(@($stored.nodes).Count) elementos" }
  if ($stored.nodes[0].editor.in.preset -ne "reveal-from-left") { throw "o que o editor guarda para si perdeu-se ao gravar" }

  # 6. Pôr no ar: a cena gravada entra na sua camada, com o texto que o operador der.
  $null = Send-ApiJson -Port $port -Path "/api/playout" -Body ('{"command":"play","scene":"' + $id + '","fields":{"f0":"Golo"}}')
  if (-not (Wait-Until { (Get-LayerState (Get-StateOrNull -Port $port) 14) -eq "hold" } 5)) { throw "a cena gravada não chegou a permanência na camada 14" }
  if (-not (Wait-Until { (Get-Pixel "/api/program.png" 800 980) -eq "#12355B" } 5)) { throw "a barra não se vê no programa" }
  if ((Get-Pixel "/api/program.png" 1050 950) -ne "#C4302B") { throw "a elipse não se vê no programa" }

  # 7. Editar com a cena no ar: o rascunho de outra cor muda o palco e não o programa; só ao gravar e voltar a
  #    pôr no ar é que o programa muda.
  $green = New-SceneJson -Id $id -Fill "#1F7A3D"
  $null = Send-ApiJson -Port $port -Path "/api/editor" -Body ('{"command":"show","id":"' + $id + '","scene":' + $green + '}')
  if (-not (Wait-Until { (Get-Pixel "/api/editor.png" 800 980) -eq "#1F7A3D" } 5)) { throw "o palco não mostra a cor nova" }
  if ((Get-Pixel "/api/program.png" 800 980) -ne "#12355B") { throw "editar mexeu no que está no ar" }
  $null = Send-ApiJson -Port $port -Path "/api/scenes" -Body ('{"command":"save","id":"' + $id + '","scene":' + $green + '}')
  Start-Sleep -Milliseconds 200
  if ((Get-Pixel "/api/program.png" 800 980) -ne "#12355B") { throw "gravar mudou o grafismo que já estava no ar" }
  $null = Send-ApiJson -Port $port -Path "/api/playout" -Body ('{"command":"play","scene":"' + $id + '"}')
  if (-not (Wait-Until { (Get-Pixel "/api/program.png" 800 980) -eq "#1F7A3D" } 5)) { throw "a cena gravada de novo não entrou com a cor nova" }
  $null = Send-ApiJson -Port $port -Path "/api/clear"

  # 8. Duplicar e apagar: a cópia aparece e desaparece; apagar manda para a pasta "lixo".
  $copy = (Send-ApiJson -Port $port -Path "/api/scenes" -Body ('{"command":"duplicate","id":"' + $id + '"}')).id
  if (-not $copy -or $copy -eq $id) { throw "duplicar não devolveu um id novo" }
  if ((Get-SceneIds) -notcontains $copy) { throw "a cópia não aparece na lista" }
  if ((Get-ApiJson -Port $port -Path "/api/scene?id=$copy").name -ne "Rodapé de teste (cópia)") { throw "a cópia não ficou com o nome esperado" }
  $null = Send-ApiJson -Port $port -Path "/api/scenes" -Body ('{"command":"delete","id":"' + $copy + '"}')
  if ((Get-SceneIds) -contains $copy) { throw "a cópia apagada continua na lista" }
  if (@(Get-ChildItem (Join-Path $workspace "lixo") -ErrorAction SilentlyContinue).Count -lt 1) { throw "a cena apagada não foi para a pasta lixo" }

  # 9. Limpar o palco e fechar.
  $null = Send-ApiJson -Port $port -Path "/api/editor" -Body '{"command":"clear"}'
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
  Write-Host "FALHOU (editor): $failure"
  exit 1
}
Write-Host "OK (editor): cena criada, desenhada em rascunho sem tocar no ar, gravada, posta no ar, duplicada e apagada"
exit 0
