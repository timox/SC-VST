param([string]$Repo)
$ErrorActionPreference='Stop'
. "$Repo/session/session.ps1" -Mode Functions -Session $PSScriptRoot -Send 1 -ReturnPair 1 -ApiPort 52525
. "$Repo/session/router.ps1"
$global:applied=$null
function Apply-Change($Payload) { $global:applied=$Payload }
$state=Get-Content "$PSScriptRoot/state.json" -Raw | ConvertFrom-Json
$P='com.timoxvasio.scfx.vst.abc.'
$bridge=Get-Client $state 200 'scfx-relay.exe'
$peer=Get-Client $state 400 'scsynth.exe'
$apps=@($state.windowsAudioApplications)
$ports=@(Get-RouterPorts $state 100 200 $apps 'abc')
function Key($leg,$label){ ($ports | Where-Object {$_.leg -eq $leg -and $_.label -eq $label}).key }
$rx=Key receive 'RME - 1/2 Mic'; $tx=Key send 'RME - 1/2 Main'; $app=Key receive 'Windows - Lecteur (PID 555)'
function Cab($c){ @($c | ForEach-Object {[ordered]@{leg=$_.leg;capture=$_.capture;source=$_.source;destination=$_.destination;stable=$_.stable}}) }
function WithRoutes($s,$cables){ $n=$s | ConvertTo-Json -Depth 20 | ConvertFrom-Json
  $n.configuredRoutes=@($n.configuredRoutes)+@($cables | ForEach-Object {[pscustomobject]$_.stable}); $n.routes=@($n.routes)+@($cables | ForEach-Object {[pscustomobject]$_.stable}); $n }
function Sw($s,$old,$next){ $global:applied=$null; Switch-RouterRoutes $s $old $next; $global:applied }
$out=[ordered]@{}
$out.ports=@($ports | ForEach-Object {[ordered]@{leg=$_.leg;label=$_.label;key=$_.key;stable=@($_.stable);live=@($_.live);capture=$_.capture}})
$router=@(Router-Cables $ports @($rx,$tx) $bridge $P)
$routerApp=@(Router-Cables $ports @($app,'-') $bridge $P)
$out.router_full=Cab $router
$out.router_app=Cab $routerApp
$out.chain_nopeer=Cab @(Chain-Cables $ports @($rx,$tx) $bridge $null $P)
$out.chain_nopeer_half=Cab @(Chain-Cables $ports @($rx,'-') $bridge $null $P)
$out.chain_peer=Cab @(Chain-Cables $ports @($rx,$tx) $bridge $peer $P)
$out.chain_peer_noin=Cab @(Chain-Cables $ports @('-',$tx) $bridge $peer $P)
$out.chain_peer_noout=Cab @(Chain-Cables $ports @($rx,'-') $bridge $peer $P)
$out.chain_peer_none=Cab @(Chain-Cables $ports @('-','-') $bridge $peer $P)
$out.chain_peer_app=Cab @(Chain-Cables $ports @($app,$tx) $bridge $peer $P)
$insert=@(Get-Cables $bridge $peer 9)
foreach($c in $insert){$c.stable.id=$P+($c.stable.id -replace '^com\.timoxvasio\.scfx\.\d+\.','')}
$out.insert=Cab $insert
$add=Get-Change $state $insert $false
$out.change_add=$add
$s2=WithRoutes $state $insert
$out.change_noop=Get-Change $s2 $insert $false
$out.change_remove=Get-Change $s2 $insert $true
$s3=WithRoutes $state $router
$out.switch_a=Sw $s3 $router $routerApp
$out.switch_b=Sw $state @() $routerApp
$out.switch_c=Sw $s3 $router @()
$out.switch_same=Sw $s3 $router $router
$s4=WithRoutes $state $routerApp
$s4.configuredWasapiBridges=@($s4.configuredWasapiBridges)+@([pscustomobject]$routerApp[0].capture)
$out.switch_leave_capture=Sw $s4 $routerApp $router
$s3.routes[2].mute=$true
$flags=foreach ($leg in 'send','receive') {
    $confirmed=@(foreach ($c in $router) {
        if ($c.leg -eq $leg -and ($s3.routes | Where-Object {$_.id -eq $c.stable.id -and !$_.mute -and (Owns $_ $c)})){1}
    })
    [int]($confirmed.Count -eq 2 -and $s3.engine.sampleRate -eq 48000)
}
$out.flags_muted=@($flags)
$out | ConvertTo-Json -Depth 20 | Set-Content "$PSScriptRoot/ps.json"
