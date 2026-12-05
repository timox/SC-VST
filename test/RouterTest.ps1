$ErrorActionPreference='Stop'
. "$PSScriptRoot/../session/session.ps1" -Mode Functions -ApiPort 52525
. "$PSScriptRoot/../session/router.ps1"
function Assert($ok,$message) {if (!$ok){throw $message}}
function Apply-Change($payload) {$script:applied=$payload}
$bridge=@{pid=44;processName='powershell.exe';routingInstance='slot4'}
$app=@{pid=50;processName='Synth.exe';routingInstance='slot1';inputChannels=1,2;outputChannels=3,4}
$windows=@{processId=71;creationTime='1234';displayName='Player';imagePath='C:\Apps\Player.exe'}
$other=@{id='existing';sourceEndpointId='x';destinationEndpointId='y';mute=$false;gainDb=0}
$state=@{virtualDrivers=@(@{id='TimoxVasio';clients=@($bridge,$app)});
    configuredRoutes=@($other);routes=@($other);configuredWasapiBridges=@();engine=@{sampleRate=48000;bufferFrames=512};configurationRevision=19}
$ports=@(Get-RouterPorts $state 43 44 @($windows) 'abc')
Assert ($ports.Count -eq 3) 'Expected ASIO send, ASIO return and Windows process capture.'
$source=$ports | Where-Object {$_.leg -eq 'receive' -and !$_.capture}
$dest=$ports | Where-Object leg -eq 'send'
$win=$ports | Where-Object capture
$outgoing=@(Router-Cables $ports @('-',$dest.key) $bridge 'test.')
$both=@(Router-Cables $ports @($source.key,$dest.key) $bridge 'test.')
$capture=@(Router-Cables $ports @($win.key,'-') $bridge 'test.')
Assert ($outgoing.Count -eq 2 -and $both.Count -eq 4 -and $capture.Count -eq 2) 'Independent stereo legs.'
Assert ($outgoing[1].source -eq 'virtual:TimoxVasio:44:output:2' -and $outgoing[1].destination -eq 'virtual:TimoxVasio:50:input:2') 'Send channel order.'
Assert ($both[0].source -eq 'virtual:TimoxVasio:50:output:3' -and $both[0].destination -eq 'virtual:TimoxVasio:44:input:1') 'Return channel order.'
Switch-RouterRoutes $state @() $both
Assert ($applied.routes.Count -eq 5 -and $applied.expectedConfigurationRevision -eq 19) 'Preserve unrelated routes.'
$state.configuredRoutes=$applied.routes
Switch-RouterRoutes $state $both $capture
Assert ($applied.routes.Count -eq 3 -and $applied.wasapiBridges.Count -eq 1 -and $applied.wasapiBridges[0].processId -eq 71) 'Atomic replace and process capture.'
$state.configuredWasapiBridges=$applied.wasapiBridges
$state.configuredRoutes=$applied.routes
Switch-RouterRoutes $state $capture @()
Assert ($applied.routes.Count -eq 1 -and $applied.routes[0].id -eq 'existing' -and $applied.wasapiBridges.Count -eq 0) 'Remove instance resources only.'
$state.configuredRoutes=@($other,@{id='busy';sourceEndpointId='z';destinationEndpointId=$dest.stable[0]})
try {Switch-RouterRoutes $state @() $outgoing; throw 'Unexpected success.'}
catch {if ($_ -notmatch 'Input already routed by busy'){throw}}
'Passed stereo receive, send, duplex, conflict, capture and cleanup.'

$peer=@{pid=61;processName='scsynth.exe';routingInstance='slot6'}
$patch=@(Chain-Cables $ports @($win.key,$dest.key) $bridge $null 'chain.')
Assert ($patch.Count -eq 2 -and $patch[0].capture.processId -eq 71 -and $patch[1].destination -eq $dest.live[1]) 'Direct stereo patch.'
$wet=@(Chain-Cables $ports @($source.key,$dest.key) $bridge $peer 'chain.')
Assert ($wet.Count -eq 4 -and $wet[0].source -eq $source.live[0] -and $wet[0].destination -eq 'virtual:TimoxVasio:61:input:1' -and $wet[3].source -eq 'virtual:TimoxVasio:61:output:2' -and $wet[3].destination -eq $dest.live[1]) 'Processed external chain.'
$hostLoop=@(Chain-Cables $ports @('-','-') $bridge $peer 'chain.')
Assert ($hostLoop[0].leg -eq 'send' -and $hostLoop[1].leg -eq 'receive') 'Processed track loop.'
Assert (@(Chain-Cables $ports @('-','-') $bridge $null 'chain.').Count -eq 0) 'Dry track uses no routes.'
