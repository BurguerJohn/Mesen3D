param(
    [Parameter(Mandatory = $true)]
    [string]$OutputPath
)

$ErrorActionPreference = 'Stop'

function Find-Fxc {
    $kitsBin = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\bin'
    if(-not (Test-Path -LiteralPath $kitsBin)) {
        throw 'Windows SDK bin directory was not found.'
    }
    $candidates = Get-ChildItem -LiteralPath $kitsBin -Directory |
        Sort-Object Name -Descending |
        ForEach-Object { Join-Path $_.FullName 'x64\fxc.exe' } |
        Where-Object { Test-Path -LiteralPath $_ }
    $fxc = $candidates | Select-Object -First 1
    if(-not $fxc) {
        throw 'The x64 DirectX shader compiler (fxc.exe) was not found.'
    }
    return $fxc
}

function Read-EmbeddedShader {
    param(
        [string]$Path,
        [string]$Variable
    )
    $text = [IO.File]::ReadAllText($Path)
    $prefix = 'const char ' + $Variable + '[] ='
    $start = $text.IndexOf($prefix, [StringComparison]::Ordinal)
    if($start -lt 0) {
        throw "Embedded shader '$Variable' was not found in '$Path'."
    }
    $cursor = $start + $prefix.Length
    $shader = New-Object Text.StringBuilder
    while($cursor -lt $text.Length) {
        $rawStart = $text.IndexOf('R"(', $cursor, [StringComparison]::Ordinal)
        if($rawStart -lt 0) {
            throw "Embedded shader '$Variable' is missing a raw string in '$Path'."
        }
        $payloadStart = $rawStart + 3
        $rawFinish = $text.IndexOf(')"', $payloadStart, [StringComparison]::Ordinal)
        if($rawFinish -lt 0) {
            throw "Embedded shader '$Variable' is missing a raw-string terminator in '$Path'."
        }
        [void]$shader.Append($text.Substring(
            $payloadStart,
            $rawFinish - $payloadStart
        ))
        $cursor = $rawFinish + 2
        while($cursor -lt $text.Length -and [char]::IsWhiteSpace($text[$cursor])) {
            $cursor++
        }
        if($cursor -lt $text.Length -and $text[$cursor] -eq ';') {
            return $shader.ToString()
        }
    }
    throw "Embedded shader '$Variable' is missing its declaration terminator in '$Path'."
}

$toolDirectory = Split-Path -Parent $MyInvocation.MyCommand.Path
$repository = Resolve-Path (Join-Path $toolDirectory '..')
$shaderDirectory = Join-Path $repository 'Windows\VoxelRenderer\Backend\Shaders'
$outputFullPath = [IO.Path]::GetFullPath($OutputPath)
$outputDirectory = Split-Path -Parent $outputFullPath
$workDirectory = Join-Path $outputDirectory 'VoxelShaderSources'
[IO.Directory]::CreateDirectory($outputDirectory) | Out-Null
[IO.Directory]::CreateDirectory($workDirectory) | Out-Null

$sourceDefinitions = @{
    InstancedVoxelShader = 'InstancedVoxelShader.inl'
    FxaaShader = 'FxaaShader.inl'
	VoxelGtaoShader = 'VoxelGtaoShader.inl'
	VoxelVolumetricShader = 'VoxelVolumetricShader.inl'
	VoxelEnhancedPresentShader = 'VoxelEnhancedPresentShader.inl'
    ModelSliceShader = 'ModelSliceShader.inl'
}
$generatorInputs = @($MyInvocation.MyCommand.Path) + @(
    $sourceDefinitions.Values | ForEach-Object { Join-Path $shaderDirectory $_ }
)
if(Test-Path -LiteralPath $outputFullPath) {
    $outputTimestamp = (Get-Item -LiteralPath $outputFullPath).LastWriteTimeUtc
    $latestInputTimestamp = ($generatorInputs |
        ForEach-Object { (Get-Item -LiteralPath $_).LastWriteTimeUtc } |
        Sort-Object -Descending |
        Select-Object -First 1)
    if($outputTimestamp -ge $latestInputTimestamp) {
        Write-Host "Precompiled voxel shaders are up to date: $outputFullPath"
        exit 0
    }
}
$sourcePaths = @{}
$utf8 = New-Object Text.UTF8Encoding($false)
foreach($sourceName in $sourceDefinitions.Keys) {
    $embeddedPath = Join-Path $shaderDirectory $sourceDefinitions[$sourceName]
    $hlslPath = Join-Path $workDirectory ($sourceName + '.hlsl')
    $hlsl = Read-EmbeddedShader -Path $embeddedPath -Variable $sourceName
    [IO.File]::WriteAllText($hlslPath, $hlsl, $utf8)
    $sourcePaths[$sourceName] = $hlslPath
}

$shaders = @(
    @{ Id = 'MainVS'; Entry = 'mainVS'; Profile = 'vs_5_0'; Source = 'InstancedVoxelShader' },
    @{ Id = 'CompactVS'; Entry = 'compactVS'; Profile = 'vs_5_0'; Source = 'InstancedVoxelShader' },
	@{ Id = 'EnhancedBlockVS'; Entry = 'enhancedBlockVS'; Profile = 'vs_5_0'; Source = 'InstancedVoxelShader' },
	@{ Id = 'DirectionalShadowBlockVS'; Entry = 'directionalShadowBlockVS'; Profile = 'vs_5_0'; Source = 'InstancedVoxelShader' },
    @{ Id = 'FaceVS'; Entry = 'faceVS'; Profile = 'vs_5_0'; Source = 'InstancedVoxelShader' },
    @{ Id = 'CompactCS'; Entry = 'compactCS'; Profile = 'cs_5_0'; Source = 'InstancedVoxelShader' },
	@{ Id = 'SourceVisibilityClearCS'; Entry = 'sourceVisibilityClearCS'; Profile = 'cs_5_0'; Source = 'InstancedVoxelShader' },
    @{ Id = 'FaceCountCS'; Entry = 'faceCountCS'; Profile = 'cs_5_0'; Source = 'InstancedVoxelShader' },
    @{ Id = 'FaceScanCS'; Entry = 'faceScanCS'; Profile = 'cs_5_0'; Source = 'InstancedVoxelShader' },
    @{ Id = 'FaceScanAddCS'; Entry = 'faceScanAddCS'; Profile = 'cs_5_0'; Source = 'InstancedVoxelShader' },
    @{ Id = 'FaceScatterCS'; Entry = 'faceScatterCS'; Profile = 'cs_5_0'; Source = 'InstancedVoxelShader' },
    @{ Id = 'FaceArgsCS'; Entry = 'faceArgsCS'; Profile = 'cs_5_0'; Source = 'InstancedVoxelShader' },
    @{ Id = 'MainPS'; Entry = 'mainPS'; Profile = 'ps_5_0'; Source = 'InstancedVoxelShader' },
	@{ Id = 'SourceVisibilityPrepassPS'; Entry = 'sourceVisibilityPrepassPS'; Profile = 'ps_5_0'; Source = 'InstancedVoxelShader' },
    @{ Id = 'EnhancedLinearPS'; Entry = 'enhancedLinearPS'; Profile = 'ps_5_0'; Source = 'InstancedVoxelShader' },
    @{ Id = 'EnhancedGBufferPS'; Entry = 'enhancedGBufferPS'; Profile = 'ps_5_0'; Source = 'InstancedVoxelShader' },
    @{ Id = 'FxaaVS'; Entry = 'fxaaVS'; Profile = 'vs_5_0'; Source = 'FxaaShader' },
    @{ Id = 'FxaaPS'; Entry = 'fxaaPS'; Profile = 'ps_5_0'; Source = 'FxaaShader' },
	@{ Id = 'GtaoCS'; Entry = 'gtaoCS'; Profile = 'cs_5_0'; Source = 'VoxelGtaoShader' },
	@{ Id = 'GtaoDenoiseCS'; Entry = 'gtaoDenoiseCS'; Profile = 'cs_5_0'; Source = 'VoxelGtaoShader' },
	@{ Id = 'VolumetricCS'; Entry = 'volumetricLightingCS'; Profile = 'cs_5_0'; Source = 'VoxelVolumetricShader' },
	@{ Id = 'VolumetricFilterCS'; Entry = 'volumetricFilterCS'; Profile = 'cs_5_0'; Source = 'VoxelVolumetricShader' },
	@{ Id = 'EnhancedPresentVS'; Entry = 'enhancedPresentVS'; Profile = 'vs_5_0'; Source = 'VoxelEnhancedPresentShader' },
    @{ Id = 'EnhancedComposePS'; Entry = 'enhancedComposePS'; Profile = 'ps_5_0'; Source = 'VoxelEnhancedPresentShader' },
    @{ Id = 'EnhancedBloomExtractPS'; Entry = 'enhancedBloomExtractPS'; Profile = 'ps_5_0'; Source = 'VoxelEnhancedPresentShader' },
    @{ Id = 'EnhancedBloomDownsamplePS'; Entry = 'enhancedBloomDownsamplePS'; Profile = 'ps_5_0'; Source = 'VoxelEnhancedPresentShader' },
    @{ Id = 'EnhancedBloomUpsamplePS'; Entry = 'enhancedBloomUpsamplePS'; Profile = 'ps_5_0'; Source = 'VoxelEnhancedPresentShader' },
    @{ Id = 'EnhancedPresentPS'; Entry = 'enhancedPresentPS'; Profile = 'ps_5_0'; Source = 'VoxelEnhancedPresentShader' },
    @{ Id = 'ModelVS'; Entry = 'modelVS'; Profile = 'vs_5_0'; Source = 'ModelSliceShader' },
    @{ Id = 'ModelPS'; Entry = 'modelPS'; Profile = 'ps_5_0'; Source = 'ModelSliceShader' },
	@{ Id = 'ModelSourceVisibilityPrepassPS'; Entry = 'modelSourceVisibilityPrepassPS'; Profile = 'ps_5_0'; Source = 'ModelSliceShader' },
    @{ Id = 'ModelEnhancedLinearPS'; Entry = 'modelEnhancedLinearPS'; Profile = 'ps_5_0'; Source = 'ModelSliceShader' },
	@{ Id = 'ModelEnhancedGBufferPS'; Entry = 'modelEnhancedGBufferPS'; Profile = 'ps_5_0'; Source = 'ModelSliceShader' },
	@{ Id = 'DirectionalShadowModelVS'; Entry = 'directionalShadowModelVS'; Profile = 'vs_5_0'; Source = 'ModelSliceShader' },
	@{ Id = 'DirectionalShadowModelPS'; Entry = 'directionalShadowModelPS'; Profile = 'ps_5_0'; Source = 'ModelSliceShader' }
)

$fxc = Find-Fxc
$builder = New-Object Text.StringBuilder
[void]$builder.AppendLine('// Generated by Tools/GenerateVoxelShaderBytecode.ps1. Do not edit.')
[void]$builder.AppendLine('// Reflection data is intentionally retained for Diligent resource binding.')
foreach($shader in $shaders) {
    $binaryPath = Join-Path $workDirectory ($shader.Id + '.cso')
    $arguments = @(
        '/nologo', '/Ges', '/WX', '/O3',
        '/E', $shader.Entry,
        '/T', $shader.Profile,
        '/Fo', $binaryPath,
        $sourcePaths[$shader.Source]
    )
    $compilerOutput = & $fxc @arguments 2>&1
    if($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $binaryPath)) {
        $compilerOutput | ForEach-Object { Write-Host $_ }
        throw "fxc failed for $($shader.Entry) ($($shader.Profile))."
    }
    $bytes = [IO.File]::ReadAllBytes($binaryPath)
    [void]$builder.AppendLine("alignas(4) const unsigned char VoxelShader$($shader.Id)[] = {")
    for($offset = 0; $offset -lt $bytes.Length; $offset += 16) {
        $count = [Math]::Min(16, $bytes.Length - $offset)
        $values = for($index = 0; $index -lt $count; $index++) {
            '0x{0:X2}' -f $bytes[$offset + $index]
        }
        [void]$builder.Append('    ')
        [void]$builder.Append(($values -join ', '))
        [void]$builder.AppendLine(',')
    }
    [void]$builder.AppendLine('};')
    [void]$builder.AppendLine()
}

$generated = $builder.ToString()
$unchanged = (Test-Path -LiteralPath $outputFullPath) -and
    ([IO.File]::ReadAllText($outputFullPath) -ceq $generated)
if(-not $unchanged) {
    $temporaryOutput = $outputFullPath + '.tmp.' + [Guid]::NewGuid().ToString('N')
    [IO.File]::WriteAllText($temporaryOutput, $generated, $utf8)
    Move-Item -LiteralPath $temporaryOutput -Destination $outputFullPath -Force
} else {
    # The bytecode can remain bit-identical after the generator itself changes.
    # Refresh the output timestamp so MSBuild's Inputs/Outputs check does not
    # repeat a successful validation on every incremental build.
    [IO.File]::SetLastWriteTimeUtc($outputFullPath, [DateTime]::UtcNow)
}

Write-Host "Generated $($shaders.Count) precompiled voxel shaders: $outputFullPath"
