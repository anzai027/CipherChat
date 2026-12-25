#requires -Version 7.5
using namespace System.Security.Cryptography
using namespace System.Security.Cryptography.X509Certificates
param(
    [Parameter(Mandatory)][string]$Directory,
    [Parameter(Mandatory)][ipaddress]$Address,
    [switch]$Initialize
)
$ErrorActionPreference = 'Stop'
if (!$IsWindows) { throw 'Run under the Windows account that owns the CA' }
$root = (Resolve-Path -LiteralPath $Directory).Path
$repo = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
if ($root.StartsWith($repo,[StringComparison]::OrdinalIgnoreCase)) { throw 'Use a protected folder outside the repository' }
$ca = Join-Path $root 'ca.pem'
$store = Join-Path $root 'issuer.dpapi'
$csr = [IO.File]::ReadAllText((Join-Path $root 'server.csr'))
$sha = [HashAlgorithmName]::SHA256
$pad = [RSASignaturePadding]::Pkcs1
$request = [CertificateRequest]::LoadSigningRequestPem($csr,$sha,[CertificateRequestLoadOptions]::Default,$pad)
if ($request.PublicKey.Oid.Value -ne '1.2.840.113549.1.1.1' -or $request.PublicKey.GetRSAPublicKey().KeySize -lt 3072) {
    throw 'Expected a verified server RSA request (3072 bits or more)'
}
$now = [DateTimeOffset]::UtcNow
$rsa = [RSA]::Create(3072)
try {
    if ($Initialize) {
        if ((Test-Path $ca) -or (Test-Path $store)) { throw 'Refusing to replace an existing CA' }
        $name = [X500DistinguishedName]::new('CN=CipherChat Private Test Root')
        $req = [CertificateRequest]::new($name,$rsa,$sha,$pad)
        $req.CertificateExtensions.Add([X509BasicConstraintsExtension]::new($true,$true,0,$true))
        $req.CertificateExtensions.Add([X509KeyUsageExtension]::new('KeyCertSign, CrlSign',$true))
        $req.CertificateExtensions.Add([X509SubjectKeyIdentifierExtension]::new($req.PublicKey,$false))
        $issuer = $req.CreateSelfSigned($now.AddMinutes(-5),$now.AddYears(3))
        $bytes = $rsa.ExportPkcs8PrivateKey()
        [IO.File]::WriteAllBytes($store,[ProtectedData]::Protect($bytes,$null,'CurrentUser'))
        [IO.File]::WriteAllText($ca,$issuer.ExportCertificatePem()+[char]10)
    } else {
        $bytes = [ProtectedData]::Unprotect([IO.File]::ReadAllBytes($store),$null,'CurrentUser')
        $used = 0
        $rsa.ImportPkcs8PrivateKey($bytes,[ref]$used)
        $cert = [X509Certificate2]::CreateFromPem([IO.File]::ReadAllText($ca))
        $issuer = [RSACertificateExtensions]::CopyWithPrivateKey($cert,$rsa)
    }
    # 仅给指定 IP 签发服务器证书，不接受申请中的扩展。
    $names = [SubjectAlternativeNameBuilder]::new()
    $names.AddIpAddress($Address)
    $usage = [OidCollection]::new()
    [void]$usage.Add([Oid]::new('1.3.6.1.5.5.7.3.1'))
    $request.CertificateExtensions.Add($names.Build())
    $request.CertificateExtensions.Add([X509BasicConstraintsExtension]::new($false,$false,0,$true))
    $request.CertificateExtensions.Add([X509KeyUsageExtension]::new('DigitalSignature',$true))
    $request.CertificateExtensions.Add([X509EnhancedKeyUsageExtension]::new($usage,$false))
    $request.CertificateExtensions.Add([X509SubjectKeyIdentifierExtension]::new($request.PublicKey,$false))
    $request.CertificateExtensions.Add([X509AuthorityKeyIdentifierExtension]::CreateFromCertificate($issuer,$true,$false))
    $serial = [RandomNumberGenerator]::GetBytes(16)
    $leaf = $request.Create($issuer,$now.AddMinutes(-5),$now.AddDays(365),$serial)
    [IO.File]::WriteAllText((Join-Path $root 'server.pem'),$leaf.ExportCertificatePem()+[char]10)
    "Root SHA256 " + $issuer.GetCertHashString($sha)
    "Server expiry UTC " + $leaf.NotAfter.ToUniversalTime().ToString('u')
} finally {
    if ($bytes) { [array]::Clear($bytes) }
    $rsa.Dispose()
    if ($issuer) { $issuer.Dispose() }
}
