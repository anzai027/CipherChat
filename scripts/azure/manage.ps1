#requires -Version 7.5
param(
    [ValidateSet('Check','Status','Logs','Start','Stop','Restart','Update')]
    [string]$Action = 'Status',
    [string]$Directory = "$env:LOCALAPPDATA\CipherChat-Azure",
    [string]$Bundle
)
$ErrorActionPreference = 'Stop'
$ssh = Join-Path $env:SystemRoot 'System32\OpenSSH\ssh.exe'
$scp = Join-Path $env:SystemRoot 'System32\OpenSSH\scp.exe'
$config = Join-Path $Directory 'ssh.config'
$site = Get-Content -Raw -LiteralPath (Join-Path $Directory 'azure.local.json') | ConvertFrom-Json
$ip = [ipaddress]::Parse($site.Address)
if ($ip.AddressFamily -ne 'InterNetwork' -or $site.Port -ne 18443) { throw 'Invalid site' }
$options = @('-F',$config,'-o','StrictHostKeyChecking=yes','-o','BatchMode=yes','-o','IdentitiesOnly=yes')
$target = 'cipherchat-vm'
$settings = & $ssh @options -G $target
if ($LASTEXITCODE -or $settings -notcontains "hostname $ip" -or $settings -notcontains 'port 22') {
    throw 'Check the pinned SSH configuration'
}
function Invoke-ChatCommand([string]$Command) {
    & $ssh @options $target $Command
    if ($LASTEXITCODE) { throw "SSH command failed ($LASTEXITCODE)" }
}

if ($Action -in 'Check','Update') {
    if ($Bundle) {
        $path = (Resolve-Path -LiteralPath $Bundle).Path
        $files = @('chat_server','libcipherchat_crypto.so','cipherchat.service','install.sh')
        $manifest = Join-Path $path 'SHA256SUMS'
        $lines = @(Get-Content -LiteralPath $manifest)
        if ($lines.Count -ne $files.Count) { throw 'Unexpected manifest' }
        foreach ($file in $files) {
            $sum = (Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $path $file)).Hash
            if ($lines -notcontains "$sum  $file") { throw "Checksum failed for $file" }
        }
        'Bundle checksums verified'
    } elseif ($Action -eq 'Update') {
        throw 'Update requires -Bundle'
    }
    if ($Action -eq 'Check') {
        & python.exe "$PSScriptRoot\probe.py" $Directory
        if ($LASTEXITCODE) { throw 'Public TLS verification failed' }
        return
    }
    # 只上传校验过的程序、单元文件和安装脚本。
    $stage = 'cipherchat-' + [guid]::NewGuid().ToString('N')
    Invoke-ChatCommand "umask 077 && mkdir $stage"
    $upload = @($manifest) + @($files | ForEach-Object { Join-Path $path $_ })
    & $scp @options @upload "${target}:$stage/"
    if ($LASTEXITCODE) { throw 'SCP failed' }
    $sum = (Get-FileHash -Algorithm SHA256 -LiteralPath $manifest).Hash.ToLowerInvariant()
    Invoke-ChatCommand "cd $stage && echo '$sum  SHA256SUMS' | sha256sum -c --strict - && sha256sum -c --strict SHA256SUMS && sudo -n bash install.sh"
    & python.exe "$PSScriptRoot\probe.py" $Directory
    if ($LASTEXITCODE) { throw 'Update applied but public TLS verification failed' }
    return
}
$commands = @{
    Status = 'sudo -n systemctl status cipherchat --no-pager'
    Logs = 'sudo -n journalctl -u cipherchat -n 50 --no-pager'
    Start = 'sudo -n systemctl start cipherchat'
    Stop = 'sudo -n systemctl stop cipherchat'
    Restart = 'sudo -n systemctl restart cipherchat'
}
Invoke-ChatCommand $commands[$Action]
