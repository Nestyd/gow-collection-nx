# Compila los juegos desde tu copia y deja una carpeta lista para copiar a la SD. Lo lanza "Compilar (Windows).bat".
# Compatible con Windows PowerShell 5.1. -SoloComprobar valida los requisitos y termina.
param([string]$Juego, [string]$Salida, [int]$Procesos = 0, [switch]$SoloComprobar, [switch]$SinPreguntas)
$ErrorActionPreference = 'Stop'
$Repo = Split-Path $PSScriptRoot -Parent
if (-not $Salida) { $Salida = Join-Path $Repo 'LISTO_PARA_LA_SD' }
$Imagen = 'gow-nx-build:1'

class Aviso : System.Exception { Aviso([string]$m) : base($m) {} }
function Falla([string]$m) { throw [Aviso]::new($m) }
function Ok([string]$m) { Write-Host "  [bien] $m" -ForegroundColor Green }

function Test-Docker { cmd /d /c 'docker info >nul 2>&1'; return $LASTEXITCODE -eq 0 }

function Confirm-Docker {
  if (-not (Get-Command docker -ErrorAction SilentlyContinue)) {
    Falla "No encuentro Docker Desktop, que es gratis y hace falta para compilar.`nInstalalo desde https://www.docker.com/products/docker-desktop, reinicia el PC y vuelve a abrir este archivo."
  }
  if (Test-Docker) { Ok 'Docker esta en marcha'; return }
  $exe = Join-Path $env:ProgramFiles 'Docker\Docker\Docker Desktop.exe'
  if (Test-Path $exe) {
    Write-Host '  Docker esta cerrado: lo abro. Puede tardar un par de minutos...'
    Start-Process $exe
    for ($i = 0; $i -lt 60; $i++) { Start-Sleep 3; if (Test-Docker) { Ok 'Docker esta en marcha'; return } }
  }
  Falla "Docker no responde. Abre Docker Desktop, espera a que ponga 'Engine running' y vuelve a intentarlo."
}

function Select-Juego {
  Add-Type -AssemblyName System.Windows.Forms
  $d = New-Object System.Windows.Forms.OpenFileDialog
  $d.Title = 'Elige el zip de tu copia de God of War Collection (PCSA00126)'
  $d.Filter = 'Copia del juego (*.zip)|*.zip'
  if ($d.ShowDialog() -ne 'OK') { Falla 'No has elegido ningun archivo.' }
  return $d.FileName
}

# Lee TITLE_ID de un param.sfo
function Get-TitleId([byte[]]$b) {
  if ($b.Length -lt 20 -or [BitConverter]::ToUInt32($b, 0) -ne 0x46535000) { return '' }
  $k = [BitConverter]::ToInt32($b, 8); $v = [BitConverter]::ToInt32($b, 12); $n = [BitConverter]::ToInt32($b, 16)
  for ($i = 0; $i -lt $n; $i++) {
    $e = 20 + 16 * $i
    $p = $k + [BitConverter]::ToUInt16($b, $e); $q = $p; while ($b[$q]) { $q++ }
    if ([Text.Encoding]::ASCII.GetString($b, $p, $q - $p) -eq 'TITLE_ID') {
      $len = [BitConverter]::ToInt32($b, $e + 4); $o = $v + [BitConverter]::ToInt32($b, $e + 12)
      return [Text.Encoding]::ASCII.GetString($b, $o, $len).Trim([char]0)
    }
  }
  return ''
}

function Confirm-Juego([string]$ruta) {
  if (-not (Test-Path -LiteralPath $ruta)) { Falla "No existe: $ruta" }
  $sfo = $null
  if (Test-Path -LiteralPath $ruta -PathType Container) {
    $f = Get-ChildItem -LiteralPath $ruta -Recurse -Filter gow1.self -File | Select-Object -First 1
    if (-not $f) { Falla "En esa carpeta no esta God of War Collection (falta gow1.self)." }
    $raiz = $f.DirectoryName
    $licencia = Test-Path -LiteralPath (Join-Path $raiz 'sce_sys\package\work.bin')
    $s = Join-Path $raiz 'sce_sys\param.sfo'; if (Test-Path -LiteralPath $s) { $sfo = [IO.File]::ReadAllBytes($s) }
  } else {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    try { $z = [IO.Compression.ZipFile]::OpenRead($ruta) }
    catch { Falla "No puedo abrir ese archivo como zip: esta danado, incompleto o es de otro tipo.`nSi es .rar, .7z o .vpk, descomprimelo y usa la carpeta." }
    try {
      $n = $z.Entries | ForEach-Object { $_.FullName.Replace('\', '/') }
      if (-not ($n -match '(^|/)gow1\.self$')) { Falla "Ese zip no contiene God of War Collection (falta gow1.self)." }
      $licencia = [bool]($n -match '(^|/)sce_sys/package/work\.bin$')
      $e = $z.Entries | Where-Object { $_.FullName.Replace('\', '/') -match '(^|/)sce_sys/param\.sfo$' } | Select-Object -First 1
      if ($e) { $m = New-Object IO.MemoryStream; $st = $e.Open(); $st.CopyTo($m); $st.Close(); $sfo = $m.ToArray() }
    } finally { $z.Dispose() }
  }
  if (-not $licencia) { Falla "A tu copia le falta la licencia (sce_sys/package/work.bin). Sin ella no se puede descifrar.`nVuelve a volcar el juego desde tu Vita incluyendo la licencia." }
  $id = if ($sfo) { Get-TitleId $sfo } else { '' }
  if ($id -and $id -ne 'PCSA00126') { Falla "Tu copia es la version $id y este port solo funciona con la americana, PCSA00126." }
  Ok 'La copia del juego es la correcta'
}

function Confirm-Disco {
  New-Item -ItemType Directory -Force $Salida | Out-Null
  $u = [IO.Path]::GetPathRoot((Resolve-Path -LiteralPath $Salida).Path)
  if ($u -match '^[A-Za-z]:') {
    $g = [math]::Round((New-Object IO.DriveInfo $u).AvailableFreeSpace / 1GB, 1)
    if ($g -lt 12) { Falla "Quedan $g GB libres en $u y hacen falta unos 12. Libera espacio y vuelve a intentarlo." }
    Ok "Espacio libre: $g GB"
  }
}

# Lanza un comando de docker con toda su salida al registro y va mostrando los pasos
function Invoke-Paso([string]$orden, [string]$registro, [string]$texto) {
  $p = New-Object Diagnostics.Process
  $p.StartInfo.FileName = $env:ComSpec
  $p.StartInfo.Arguments = '/d /s /c "' + $orden + ' >> "' + $registro + '" 2>&1"'
  $p.StartInfo.UseShellExecute = $false
  [void]$p.Start()
  $t = [Diagnostics.Stopwatch]::StartNew(); $ultimo = $texto
  Write-Host "  $texto"
  while (-not $p.WaitForExit(1500)) {
    $fs = [IO.File]::Open($registro, 'Open', 'Read', 'ReadWrite'); $r = New-Object IO.StreamReader $fs
    $m = [regex]::Matches($r.ReadToEnd(), '(?m)^=== (\d/\d [^\r\n(]+)'); $r.Close()
    if ($m.Count) {
      $a = 'Paso ' + $m[$m.Count - 1].Groups[1].Value.Trim()
      if ($a -ne $ultimo) { $ultimo = $a; Write-Host "  $a" }
    }
    Write-Progress -Activity 'Compilando God of War' -Status $ultimo -CurrentOperation ('{0:mm\:ss}' -f $t.Elapsed)
  }
  Write-Progress -Activity 'Compilando God of War' -Completed
  return $p.ExitCode
}

$registro = $null; $codigo = 1
try {
  Write-Host "`nGod of War Collection para Switch - compilador`n" -ForegroundColor Cyan
  Write-Host 'Comprobando...'
  if (-not $Juego) { if ($SinPreguntas) { Falla 'Falta indicar la copia del juego.' }; $Juego = Select-Juego }
  Confirm-Juego $Juego
  Confirm-Disco
  Confirm-Docker
  if ($SoloComprobar) { Write-Host "`nTodo listo para compilar." -ForegroundColor Green; $codigo = 0; return }

  $Juego = (Resolve-Path -LiteralPath $Juego).ProviderPath; $Salida = (Resolve-Path -LiteralPath $Salida).ProviderPath
  $registro = Join-Path $Salida 'registro.txt'; Set-Content -LiteralPath $registro -Value (Get-Date) -Encoding UTF8
  Write-Host "`nCompilando. La primera vez tarda bastante mas, porque descarga las herramientas. Puedes seguir usando el PC."
  $c = Invoke-Paso "docker build -t $Imagen `"$PSScriptRoot`"" $registro 'Preparando las herramientas...'
  if ($c) { Falla "No se pudieron preparar las herramientas. Casi siempre es la conexion a internet: vuelve a intentarlo." }
  $j = if ($Procesos) { "-e JOBS=$Procesos " } else { '' }
  $c = Invoke-Paso ("docker run --rm --network none -v `"${Repo}:/repo:ro`" -v `"${Salida}:/out`" -v `"${Juego}:/input/game:ro`" " +
    "-e `"GAMES=gow1 gow2`" -e PGO=repo -e LTO=0 $j$Imagen bash -c `"tr -d '\r' < /repo/android-base/scripts/container_build.sh | bash`"") $registro 'Empezando...'
  $sd = Join-Path $Salida 'sd'; $nx = Join-Path $sd 'switch\gow-nx'
  if ($c) {
    $e = Select-String -LiteralPath $registro -Pattern '^(error|ERROR)[: ]' | Select-Object -Last 1
    if ($c -eq 137) { Falla 'El PC se quedo sin memoria. Cierra programas, o abre la terminal y usa -Procesos 2.' }
    Falla ("La compilacion fallo" + $(if ($e) { ": $($e.Line)" } else { '.' }))
  }
  foreach ($f in 'gow1.nro', 'gow2.nro', 'shaders\shaders.pak', 'shaders\shaders_dk.pak') {
    if (-not (Test-Path -LiteralPath (Join-Path $nx $f))) { Falla "La compilacion termino, pero falta $f." }
  }
  # En /switch aparecen solos en el Homebrew Menu. Se mueven, no se copian: dentro de gow-nx pisarian los del launcher
  # original de quien ya lo tenga.
  Move-Item -LiteralPath (Join-Path $nx 'gow1.nro') (Join-Path $sd 'switch\God of War.nro') -Force
  Move-Item -LiteralPath (Join-Path $nx 'gow2.nro') (Join-Path $sd 'switch\God of War II.nro') -Force
  Set-Content -LiteralPath (Join-Path $Salida 'LEEME.txt') -Encoding UTF8 -Value @'
COMO INSTALARLO
1. Conecta la tarjeta SD de tu Switch al PC.
2. Copia la carpeta "switch" (esta dentro de "sd") a la raiz de la tarjeta y acepta combinar carpetas.
3. En la Switch, manten pulsado R mientras abres cualquier juego para entrar en el Homebrew Menu. No lo abras desde
   el Album: ahi no hay memoria suficiente.
4. Elige "God of War" o "God of War II".

NO COMPARTAS ESTA CARPETA: contiene el juego de tu copia.
'@
  Write-Host "`nTERMINADO." -ForegroundColor Green
  Write-Host "Copia la carpeta 'switch' a la tarjeta SD. Las instrucciones estan en LEEME.txt."
  if (-not $SinPreguntas) { Start-Process explorer.exe $Salida }
  $codigo = 0
} catch [Aviso] {
  Write-Host "`nNO SE PUEDE CONTINUAR" -ForegroundColor Yellow
  Write-Host $_.Exception.Message
  if ($registro) { Write-Host "Detalles en: $registro" }
} catch {
  Write-Host "`nERROR INESPERADO: $($_.Exception.Message)" -ForegroundColor Red
  Write-Host $_.InvocationInfo.PositionMessage
} finally {
  if (-not $SinPreguntas) { Write-Host ''; [void](Read-Host 'Pulsa Intro para cerrar') }
  exit $codigo
}
