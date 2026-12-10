param(
    [ValidateSet('Launch','Run','Functions')][string]$Mode,
    [string]$Session, [int]$Send, [int]$ReturnPair, [int]$ApiPort, [int]$Preset,
    [int]$RenoisePid, [string]$RenoiseStart
)
$ErrorActionPreference = 'Stop'
$base = "http://127.0.0.1:$ApiPort/api/v1"
function Write-Session($Name, $Text) {
    [IO.File]::WriteAllText((Join-Path $Session $Name), [string]$Text, [Text.UTF8Encoding]::new($false))
}
function Get-State { Invoke-RestMethod "$base/state" -TimeoutSec 3 -UseBasicParsing }
function Get-Client($State, $Id, $Name) {
    $driver = $State.virtualDrivers | Where-Object id -eq TimoxVasio
    $driver.clients | Where-Object { $_.pid -eq $Id -and $_.processName -eq $Name }
}
function Endpoint($Client,$Direction,$Channel,[bool]$Stable) {
    $owner = [string]$Client.pid
    if ($Stable) {
        if (!$Client.processStart -or $Client.processStart -eq '0') {throw 'Missing TimoxVasio processStart.'}
        $owner += '@' + $Client.processStart
    }
    "virtual:TimoxVasio:${owner}:${Direction}:$Channel"
}
function Get-Cables($HostClient,$Peer,$Slot) {
    foreach ($side in 0,1) {
        foreach ($leg in 'send','return') {
            if ($leg -eq 'send') { $from=$HostClient; $to=$Peer; $out=$Send+$side; $inCh=1+$side }
            else { $from=$Peer; $to=$HostClient; $out=1+$side; $inCh=$ReturnPair+$side }
            if ($from.outputChannels -notcontains $out -or $to.inputChannels -notcontains $inCh) {
                throw "ASIO channel unavailable on $leg ($out -> $inCh)."
            }
            $stable=@{id="com.timoxvasio.scfx.$Slot.$leg.$side"; sourceEndpointId=(Endpoint $from output $out $true);
                destinationEndpointId=(Endpoint $to input $inCh $true); gainDb=0; mute=$false}
            [pscustomobject]@{stable=$stable; source=(Endpoint $from output $out $false); destination=(Endpoint $to input $inCh $false)}
        }
    }
}
function Owns($Route,$Cable) {
    ($Route.sourceEndpointId -eq $Cable.stable.sourceEndpointId -and $Route.destinationEndpointId -eq $Cable.stable.destinationEndpointId) -or
    ($Route.sourceEndpointId -eq $Cable.source -and $Route.destinationEndpointId -eq $Cable.destination)
}
function Get-Change($State,$Cables,[bool]$Remove) {
    $routes = [Collections.ArrayList]::new()
    foreach ($route in $State.configuredRoutes) {
        $owned = $Cables | Where-Object { $_.stable.id -eq $route.id -and (Owns $route $_) }
        if (!$Remove -or !$owned) { [void]$routes.Add($route) }
    }
    if (!$Remove) {
        foreach ($c in $Cables) {
            foreach ($r in @($State.configuredRoutes)+@($State.routes)) {
                if ($r.id -eq $c.stable.id) {
                    if (!(Owns $r $c)) { throw "Route ID already used: $($r.id)" }
                } elseif ($r.destinationEndpointId -in $c.destination,$c.stable.destinationEndpointId) {
                    throw "Input already routed by $($r.id)"
                }
            }
            if ($c.stable.id -notin $routes.id) { [void]$routes.Add($c.stable) }
        }
    }
    if ($routes.Count -ne $State.configuredRoutes.Count) {
        if ($null -eq $State.configurationRevision) {throw 'Configuration revision unavailable.'}
        @{routes=$routes.ToArray();expectedConfigurationRevision=$State.configurationRevision;physicalDriverId=$State.engine.physicalDriverId;
          sampleRate=$State.engine.sampleRate;bufferFrames=$State.engine.bufferFrames}
    }
}
function Apply-Change($Payload) {
    $ws=[Net.WebSockets.ClientWebSocket]::new()
    $deadline=[Threading.CancellationTokenSource]::new(8000)
    try {
        $ws.Options.AddSubProtocol('vasio.api.v1')
        [void]$ws.ConnectAsync("ws://127.0.0.1:$ApiPort/api/v1/ws",$deadline.Token).GetAwaiter().GetResult()
        $id=[guid]::NewGuid().ToString()
        $json=@{id=$id;command='configuration.apply';payload=$Payload} | ConvertTo-Json -Compress -Depth 15
        $data=[ArraySegment[byte]]::new([Text.Encoding]::UTF8.GetBytes($json))
        [void]$ws.SendAsync($data,'Text',$true,$deadline.Token).GetAwaiter().GetResult()
        $buf=[byte[]]::new(8192)
        do {
            $stream=[IO.MemoryStream]::new()
            try {
                do {
                    $part=$ws.ReceiveAsync([ArraySegment[byte]]::new($buf),$deadline.Token).GetAwaiter().GetResult()
                    if ($part.MessageType -eq 'Close' -or $stream.Length -gt 4194304){throw 'TimoxVasio connection closed or response too large.'}
                    $stream.Write($buf,0,$part.Count)
                } until ($part.EndOfMessage)
                $reply=[Text.Encoding]::UTF8.GetString($stream.ToArray()) | ConvertFrom-Json
            } finally { $stream.Dispose() }
        } until ($reply.id -eq $id)
        if (!$reply.success) {throw "$($reply.error.code): $($reply.error.message)"}
    } finally {$deadline.Dispose();$ws.Dispose()}
}
function Update-Routes($Cables,[bool]$Remove) {
    for ($i=0;$i -lt 3;$i++) {
        $change=Get-Change (Get-State) $Cables $Remove
        if (!$change) {return}
        try {Apply-Change $change;return} catch {if ($i -eq 2 -or $_ -notmatch 'CONFIGURATION_CONFLICT'){throw}}
    }
}
function Get-FreePort {
    $udp=[Net.Sockets.UdpClient]::new([Net.IPEndPoint]::new([Net.IPAddress]::Loopback,0))
    try {$udp.Client.LocalEndPoint.Port} finally {$udp.Dispose()}
}
function Check-Session {
    if ($owner.HasExited -or (Test-Path -LiteralPath "$Session/stop")) {throw 'Stopped.'}
    foreach ($child in $children) {if ($child.HasExited){throw "$($child.ProcessName) exited."}}
}
function Wait-For($Check,$TimeoutMessage) {
    $until=[DateTime]::UtcNow.AddSeconds(35)
    do {
        Check-Session
        $value=& $Check
        if ($value){return $value}
        Start-Sleep -Milliseconds 200
    } while ([DateTime]::UtcNow -lt $until)
    throw $TimeoutMessage
}
function Start-Hidden($Exe,$Argv,$Log) {
    $quoted=($Argv | ForEach-Object {'"'+$_+'"'}) -join ' '
    Start-Process -FilePath $Exe -WorkingDirectory (Split-Path $Exe) -ArgumentList $quoted -PassThru -WindowStyle Hidden -RedirectStandardOutput "$Session/$Log.log" -RedirectStandardError "$Session/$Log-error.log"
}
