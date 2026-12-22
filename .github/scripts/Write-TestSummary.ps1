# Turns CTest's JUnit results into the Markdown summary shown on the GitHub
# Actions run page, and saves it to -OutFile for the pull request comment.
# Prints to the console when run outside GitHub Actions.
param(
    [Parameter(Mandatory)][string]$ResultsPath,
    [string]$OutFile
)

$ErrorActionPreference = 'Stop'

# GitHub rejects comments over 65,536 characters, so failure output is capped.
$maxOutput  = 5000
$maxDetails = 50000

if (Test-Path -LiteralPath $ResultsPath) {
    $xml = [System.Xml.XmlDocument]::new()
    $xml.Load((Resolve-Path -LiteralPath $ResultsPath).ProviderPath)

    $tests   = @($xml.SelectNodes('//testcase'))
    $passed  = @($tests | Where-Object { $_.GetAttribute('status') -eq 'run' })
    $failed  = @($tests | Where-Object { $_.GetAttribute('status') -eq 'fail' })
    $skipped = $tests.Count - $passed.Count - $failed.Count

    $seconds = 0.0
    foreach ($t in $tests) {
        $seconds += [double]::Parse($t.GetAttribute('time'), [cultureinfo]::InvariantCulture)
    }
    $time = $seconds.ToString('0.00', [cultureinfo]::InvariantCulture)

    $title = if ($failed.Count) { "Tests: $($failed.Count) of $($tests.Count) failed" }
             elseif (-not $passed.Count) { 'Tests: none ran' }
             else { "Tests: $($passed.Count) passed" }

    $lines = @(
        "## $title", '',
        '| Passed | Failed | Skipped | Time |',
        '| ---: | ---: | ---: | ---: |',
        "| $($passed.Count) | $($failed.Count) | $skipped | $time s |"
    )
    $detailsLength = 0
    $shown = 0
    foreach ($t in $failed) {
        $name   = [System.Security.SecurityElement]::Escape($t.GetAttribute('name'))
        $output = $t.SelectSingleNode('system-out')
        $text   = if ($output) { $output.InnerText.Trim() } else { '' }
        if ($text.Length -gt $maxOutput) { $text = $text.Substring(0, $maxOutput) + "`n... (cut, see the log)" }
        $text   = [System.Security.SecurityElement]::Escape($text)

        $detailsLength += $name.Length + $text.Length + 100
        if ($detailsLength -gt $maxDetails) { break }
        $lines += @('', "<details open><summary>$name</summary>", '', "<pre>$text</pre>", '', '</details>')
        $shown++
    }
    if ($shown -lt $failed.Count) {
        $lines += @('', "$($failed.Count - $shown) more failed tests are not shown. See the log for details.")
    }
} else {
    $lines = @('## Tests did not run', '', 'An earlier step failed. See the log for details.')
}

$markdown = $lines -join "`n"
if ($OutFile) {
    $fullPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutFile)
    [System.IO.File]::WriteAllText($fullPath, "$markdown`n")
}
if ($env:GITHUB_STEP_SUMMARY) {
    $markdown | Out-File -FilePath $env:GITHUB_STEP_SUMMARY -Append -Encoding utf8
} else {
    $markdown
}
