param(
    [Parameter(Mandatory)][string]$Profile,
    [ValidateRange(0,6)][int]$ResumeAt=0
)
# Run only against a dedicated portable QA installation after the A01 test.
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../local").Path
$qa=(Resolve-Path "$root/qa/$Profile").Path
if(!(Split-Path $qa -Parent).Equals((Resolve-Path "$root/qa").Path)){
    throw 'Select a single local/qa subdirectory'
}
$exe=(Resolve-Path "$qa/azahar.exe").Path
$game=(Resolve-Path "$root/999-Matrix.3dsx").Path
$log="$qa/user/log/azahar_log.txt"
if(!(Test-Path "$qa/user/sdmc/native999-test-a01-flow-04-*.bin")){
    throw 'Run the opening -TestRun through the door checkpoint first'
}
if(Get-Process -Name azahar -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $exe}){
    throw 'The test profile is already open'
}
$previous=$null
for($i=$ResumeAt;$i -le 6;$i++){
    $started=Get-Date
    $process=Start-Process -FilePath $exe -WorkingDirectory $qa -ArgumentList ('"'+$game+'"') -WindowStyle Hidden -PassThru
    try {
        $done=$false
        for($j=0;$j -lt 240;$j++){
            Start-Sleep 2
            if($process.HasExited){throw "Unexpected exit on pass $i"}
            if(!(Test-Path $log) -or (Get-Item $log).LastWriteTime -lt $started){continue}
            $text=Get-Content $log -Raw
            if($text -match 'campaign-failed|sd-write-failed|story-read-error|campaign-mismatch'){
                throw "Test failed on pass $i"
            }
            if($text -match 'campaign-(restart|matrix-passed) '){$done=$true;break}
        }
        if(!$done){throw "Timeout on pass $i"}
        if($text -notmatch "campaign-cold $i (\d+) "){throw 'Unexpected cold progress'}
        if($null -ne $previous -and $previous -ne [int]$Matches[1]){throw 'Node count changed after restart'}
        if($i -lt 6){
            if($text -notmatch "campaign-restart $($i+1) (\d+) (\d+) "){throw 'No new ending'}
            $previous=[int]$Matches[2]
            "Pass $i ending $($Matches[1]) nodes $previous"
        }else{
            if($text -notmatch 'campaign-matrix-passed 6 63 63 '){throw 'Missing matrix completion'}
            $pairs=[regex]::Matches($text,'campaign-landing (\d+ \d+) ') | ForEach-Object {$_.Groups[1].Value} | Sort-Object -Unique
            if($pairs.Count -ne 378){throw 'Incomplete landing coverage'}
            'All 378 ending/node pairs passed'
        }
    } finally {
        if(!$process.HasExited){Stop-Process -Id $process.Id; $process.WaitForExit()}
        if(Test-Path $log){Copy-Item $log "$qa/pass-$i.log" -Force}
    }
}
