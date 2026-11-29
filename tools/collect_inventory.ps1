param(
    [string]$Root = (Split-Path $PSScriptRoot -Parent),
    [int]$HashLimit = 120
)

$ErrorActionPreference = 'Continue'
$install = 'D:\software\Cadence\SPB_25.1'
$apps = Import-Csv (Join-Path $Root 'catalog\applications.csv')
$rows = @()
$hashes = @()
$i = 0
foreach ($app in $apps) {
    $i++
    $path = Join-Path $install ($app.relative_path -replace '/','\')
    $version = ''
    $product = ''
    $company = ''
    if (Test-Path -LiteralPath $path) {
        $vi = (Get-Item -LiteralPath $path).VersionInfo
        $version = $vi.FileVersion
        $product = $vi.ProductName
        $company = $vi.CompanyName
    }
    $rows += [pscustomobject]@{
        app_id = $app.app_id
        application = $app.application
        relative_path = $app.relative_path
        category = $app.category
        size_bytes = $app.size_bytes
        file_version = $version
        product_name = $product
        company = $company
        purpose = $app.purpose
    }
    if ($i -le $HashLimit -and (Test-Path -LiteralPath $path)) {
        $hashes += [pscustomobject]@{
            app_id = $app.app_id
            application = $app.application
            relative_path = $app.relative_path
            size_bytes = (Get-Item -LiteralPath $path).Length
            sha256 = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
        }
    }
}
$rows | Export-Csv -NoTypeInformation -Encoding UTF8 (Join-Path $Root 'catalog\applications-enriched.csv')
$hashes | Export-Csv -NoTypeInformation -Encoding UTF8 (Join-Path $Root 'catalog\application-hashes.csv')
Write-Output "enriched $($rows.Count) applications; hashed $($hashes.Count)"
