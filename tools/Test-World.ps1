param(
    [string]$Standalone,
    [switch]$Guest,
    [switch]$Replay,
    [switch]$Cinema,
    [switch]$Opening,
    [switch]$Campaign,
    [ValidateSet('4','5')][string[]]$Route=@('4','5'),
    [string]$Python
)
$ErrorActionPreference='Stop'
if (!$Python) {
    $venv = "$PSScriptRoot/../.venv/Scripts/python.exe"
    $config = "$PSScriptRoot/../local/python.txt"
    $Python = if (Test-Path $venv) { $venv }
              elseif (Test-Path $config) { (Get-Content -Raw $config).Trim() }
              else { 'python' }
}
Add-Type -AssemblyName System.Windows.Forms
$screens = [System.Windows.Forms.Screen]::AllScreens
$second = $screens | Where-Object { !$_.Primary } | Select-Object -First 1
if(!$second){ throw "No secondary display. QA stopped to keep the primary display free." }
$rect = $second.WorkingArea
$index = [Array]::IndexOf($screens,$second)
$qa = (Resolve-Path "$PSScriptRoot/../local/qa").Path
$profiles = @("$qa\doors\azahar.exe","$qa\cold\azahar.exe")
if($Standalone){
  $profiles=@("$qa\clean\azahar.exe","$qa\guest\azahar.exe")
  $Route=if($Guest){@("5")}else{@("4")}
}
if($Campaign){$profiles=@($profiles[1])}elseif($Opening -or $Cinema -or $Replay){$profiles=@($profiles[0])}else{$profiles=@($Route | ForEach-Object { $profiles[([int]$_ - 4)] })}
if(Get-Process -Name azahar -ErrorAction SilentlyContinue | Where-Object { $_.Path -in $profiles }){
    throw 'A QA profile is already running.'
}
$launchArgs=if($Campaign){@("5","--campaign")}elseif($Opening){@("4","--opening")}elseif($Cinema){@("4","--cinema")}elseif($Replay){@("4","--replay")}else{$Route}
if ($Standalone){$launchArgs=@([string]$Route,"--standalone",(Resolve-Path -LiteralPath $Standalone).Path)}
& $Python "$PSScriptRoot/qa_layout.py" $index $second.Bounds.Width $rect.X $rect.Y $rect.Width $rect.Height --launch @launchArgs
if($LASTEXITCODE){throw 'QA launcher failed.'}
