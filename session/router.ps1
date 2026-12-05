# One selectable entry describes both channels. Keys never use the display label.
function Route-Pair($Leg,$Label,$Left,$Right,$LiveLeft,$LiveRight) {
    $key=[Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes("$Left`n$Right"))
    [pscustomobject]@{leg=$Leg; label=($Label -replace '[\r\n\t]',' ');key=$key;
        stable=@($Left,$Right);live=@($LiveLeft,$LiveRight)}
}
function Device-Pairs($Ports,$Leg,$Label) {
    foreach ($left in $Ports) {
        if ($left.channel % 2 -ne 1) {continue}
        $right=$Ports | Where-Object channel -eq ($left.channel+1) | Select-Object -First 1
        if ($right) {Route-Pair $Leg "$Label - $($left.channel)/$($right.channel) $($left.name)" $left.id $right.id $left.id $right.id}
    }
}
function Get-RouterPorts($state,$ownerPidValue,$bridgePid,$apps,$instanceId) {
    $clients=($state.virtualDrivers | Where-Object id -eq TimoxVasio).clients
    foreach ($client in $clients) {
        if ($client.pid -in $ownerPidValue,$bridgePid) {continue}
        foreach ($leg in 'receive','send') {
            $direction=if ($leg -eq 'receive') {'output'} else {'input'}
            $channels=$client.("${direction}Channels")
            foreach ($ch in $channels) {
                if ($ch%2 -ne 1 -or $channels -notcontains ($ch+1)) {continue}
                Route-Pair $leg "$($client.processName) $($client.routingInstance) - $ch/$($ch+1)" (Endpoint $client $direction $ch $true) (Endpoint $client $direction ($ch+1) $true) (Endpoint $client $direction $ch $false) (Endpoint $client $direction ($ch+1) $false)
            }
        }
    }
    $driver=$state.physicalDrivers | Where-Object id -eq $state.engine.physicalDriverId
    Device-Pairs $driver.inputEndpoints receive $driver.name
    Device-Pairs $driver.outputEndpoints send $driver.name
    foreach ($app in $apps) {
        if (!$app.imagePath -or !$app.creationTime -or !$app.processId -or $app.processId -in $ownerPidValue,$bridgePid) {continue}
        $id="scfx_${instanceId}_$($app.processId)_$($app.creationTime)"
        $left="wasapi:${id}:input:1"; $right="wasapi:${id}:input:2"
        $pair=Route-Pair receive "Windows - $($app.displayName) (PID $($app.processId))" $left $right $left $right
        $pair.key=[Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes("process:$($app.processId):$($app.creationTime)"))
        $pair | Add-Member -NotePropertyName capture -NotePropertyValue @{
            id=$id;kind='processLoopback';enabled=$true;bufferDuration100ns=0
            processId=$app.processId;processCreationTime=[string]$app.creationTime;processImagePath=$app.imagePath
        }
        $pair
    }
    foreach ($device in $state.wasapiBridges) {
        if ($device.id -like "scfx_${instanceId}_*") {continue}
        Device-Pairs $device.inputEndpoints receive $device.id
        Device-Pairs $device.outputEndpoints send $device.id
    }
}
function Router-Cables($ports,$selection,$bridge,$prefix) {
    $legs=@('receive','send')
    for ($i=0;$i -lt 2;$i++) {
        $key=$selection[$i]
        if ($key -eq '-') {continue}
        $leg=$legs[$i]
        $pair=@($ports | Where-Object { $_.key -ceq $key -and $_.leg -eq $leg })
        if ($pair.Count -ne 1) {throw 'Port absent ou ambigu. Actualisez la selection.'}
        foreach ($side in 0,1) {
            $ch=$side+1
            if ($leg -eq 'receive') {
                $src=$pair[0].stable[$side]; $liveSrc=$pair[0].live[$side]
                $dst=Endpoint $bridge input $ch $true; $liveDst=Endpoint $bridge input $ch $false
            } else {
                $dst=$pair[0].stable[$side]; $liveDst=$pair[0].live[$side]
                $src=Endpoint $bridge output $ch $true; $liveSrc=Endpoint $bridge output $ch $false
            }
            [pscustomobject]@{leg=$leg;capture=$pair[0].capture;source=$liveSrc;destination=$liveDst;stable=@{id="$prefix$leg.$side";sourceEndpointId=$src;destinationEndpointId=$dst;gainDb=0;mute=$false}}
        }
    }
}
function Chain-Cables($ports,$selection,$bridge,$peer,$prefix) {
    $ends=@(Router-Cables $ports $selection $bridge $prefix)
    $inputs=@($ends | Where-Object leg -eq receive)
    $outputs=@($ends | Where-Object leg -eq send)
    if (!$peer -and (!$inputs.Count -or !$outputs.Count)) {return $ends}
    foreach ($side in 0,1) {
        $ch=$side+1
        $first=@{source=(Endpoint $bridge output $ch $false);stable=@{sourceEndpointId=(Endpoint $bridge output $ch $true)}}
        $last=@{destination=(Endpoint $bridge input $ch $false);stable=@{destinationEndpointId=(Endpoint $bridge input $ch $true)}}
        if ($inputs.Count) {$first=$inputs[$side]}
        if ($outputs.Count) {$last=$outputs[$side]}
        $legs=if ($peer) {@('in','out')} else {@('through')}
        foreach ($leg in $legs) {
            $src=$first.source; $srcId=$first.stable.sourceEndpointId; $capture=$first.capture
            $dst=$last.destination; $dstId=$last.stable.destinationEndpointId
            $bridgeLeg='patch'
            if ($leg -eq 'in') {
                $dst=Endpoint $peer input $ch $false; $dstId=Endpoint $peer input $ch $true
                if (!$inputs.Count) {$bridgeLeg='send'}
            } elseif ($leg -eq 'out') {
                $src=Endpoint $peer output $ch $false; $srcId=Endpoint $peer output $ch $true; $capture=$null
                if (!$outputs.Count) {$bridgeLeg='receive'}
            }
            [pscustomobject]@{leg=$bridgeLeg;capture=$capture;source=$src;destination=$dst;stable=@{
                id="$prefix$leg.$side";sourceEndpointId=$srcId;destinationEndpointId=$dstId;gainDb=0;mute=$false}}
        }
    }
}
function Switch-RouterRoutes($state,$old,$next) {
    # Plan removal and addition against the same revision, then commit both in one transaction.
    $keep={ $r=$_; !($old | Where-Object {$_.stable.id -eq $r.id -and (Owns $r $_)}) }
    $remaining=@($state.configuredRoutes | Where-Object $keep)
    $snapshot=@{configuredRoutes=$remaining;routes=@($state.routes | Where-Object $keep);
        configurationRevision=$state.configurationRevision;engine=$state.engine}
    $change=Get-Change $snapshot $next $false
    if (!$change -and $remaining.Count -lt @($state.configuredRoutes).Count) { $change=Get-Change $state $old $true }
    if (!$change) {return}
    $before=@($old | Where-Object capture | ForEach-Object {$_.capture.id} | Select-Object -Unique)
    $wanted=@($next | Where-Object capture | ForEach-Object {$_.capture} | Select-Object -First 1)
    if ($before.Count -or $wanted.Count) {
        $bridges=@(foreach ($existing in $state.configuredWasapiBridges) {
            if ($existing.id -in $before -and $existing.id -notin $wanted.id) {
                $stem="wasapi:$($existing.id):"
                if (!($change.routes | Where-Object {$_.sourceEndpointId.StartsWith($stem) -or $_.destinationEndpointId.StartsWith($stem)})) {continue}
            }
            $existing
        })
        foreach ($new in $wanted) {
            $existing=$bridges | Where-Object id -eq $new.id
            if (!$existing) {$bridges+=@($new)}
            elseif ($existing.processCreationTime -ne $new.processCreationTime -or $existing.processImagePath -ne $new.processImagePath) {throw 'Capture ID already in use.'}
        }
        $change.wasapiBridges=$bridges
    }
    Apply-Change $change
}
function Run-Router {
    $chain=Test-Path "$Session/chain"
    $last=''; $feedback=''; $tick=0; $apps=@()
    while ($true) {
        Check-Session
        try {
            $state=Get-State
            $bridge=Get-Client $state $PID powershell.exe
            if ($bridge.routingProcessStart -ne $bridgeBirth) {throw 'Instance TimoxVasio indisponible.'}
            if ($bridge.routingInstance -ne "slot$bridgeSlot") {
                Set-Instance $bridge $bridgeSlot
                continue
            }
            if ($state.capabilities.wasapiProcessLoopback -and ($tick++ % 10 -eq 0)) {
                $apps=@($state.windowsAudioApplications | Where-Object processId)
                $known=@($apps.processId)
                foreach ($process in Get-Process | Where-Object MainWindowTitle) {
                    if ($process.Id -in $known -or $process.Id -in $OwnerPid,$PID) {continue}
                    try {
                        if ($process.Path) {
                            $apps+=@([pscustomobject]@{processId=$process.Id;imagePath=$process.Path;
                                creationTime=$process.StartTime.ToUniversalTime().ToFileTimeUtc().ToString();
                                displayName=$process.ProcessName})
                        }
                    } catch {continue}
                }
            }
            $ports=@(Get-RouterPorts $state $OwnerPid $PID $apps $Instance.ToString('N'))
            if ($peer) {
                $current=Get-Client $state $peer.pid scsynth.exe
                if (!$current -or $current.routingProcessStart -ne $peerBirth -or $current.routingInstance -ne "slot$scSlot") {
                    throw 'SuperCollider indisponible.'
                }
                $ports=@($ports | Where-Object { !$_.live -or !$_.live[0].StartsWith("virtual:TimoxVasio:$($peer.pid):") })
            }
            Write-Session ports (($ports | ForEach-Object {"$($_.leg)`t$($_.key)`t$($_.label)"}) -join "`n")
            if (Test-Path "$Session/selection") {
                $request=[IO.File]::ReadAllText("$Session/selection")
                if ($request -and $request -ne $last) {
                    $parts=$request -split "`n"
                    if ($parts.Count -eq 3) {
                        try {
                            $keys=@($parts[1],$parts[2])
                            $next=if ($chain) {Chain-Cables $ports $keys $bridge $peer $prefix} else {Router-Cables $ports $keys $bridge $prefix}
                            $next=@($next | Where-Object {$_})
                            Switch-RouterRoutes $state $script:cables $next
                            $script:cables=$next; $feedback=''; $last=$request
                            $state=Get-State
                        } catch { $feedback=$_.Exception.Message; if ($feedback -notmatch 'CONFIGURATION_CONFLICT|Port absent ou ambigu') {$last=$request} }
                    }
                }
            }
            $flags=foreach ($leg in 'send','receive') {
                $confirmed=@(foreach ($c in $script:cables) {
                    if ($c.leg -eq $leg -and ($state.routes | Where-Object {$_.id -eq $c.stable.id -and !$_.mute -and (Owns $_ $c)})){1}
                })
                [int]($confirmed.Count -eq 2 -and $state.engine.sampleRate -eq $Rate)
            }
            if ($chain) {
                $missing=@($script:cables | Where-Object {
                    $c=$_; !($state.routes | Where-Object {$_.id -eq $c.stable.id -and !$_.mute -and (Owns $_ $c)})
                })
                $complete=!$missing.Count -and $state.engine.sampleRate -eq $Rate
                if (!$complete) {$flags=0,0}
            }
            Write-Session routing ($flags -join ' ')
            if ($feedback) {Write-Session status $feedback}
            elseif ($chain) {
                $stage=if ($peer) {'IN -> SuperCollider -> OUT'} else {'IN -> OUT'}
                $status=if (!$complete) {'route indisponible'} elseif (!$script:cables.Count) {'piste directe'} else {'routes actives dans TimoxVasio'}
                Write-Session status "$stage | $status"
            }
            else {Write-Session status ("Routage - reception {0}, envoi {1}" -f @('off','on')[$flags[1]],@('off','on')[$flags[0]])}
        } catch {Write-Session routing '0 0'; Write-Session status $_.Exception.Message}
        for($i=0;$i -lt 5;$i++){Start-Sleep -Milliseconds 150;Check-Session}
    }
}
