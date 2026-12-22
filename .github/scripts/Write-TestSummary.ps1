# Turns CTest's JUnit results into the Markdown summary shown on the GitHub
# Actions run page. Prints to the console when run outside GitHub Actions.
param([Parameter(Mandatory)][string]$ResultsPath)

$ErrorActionPreference = 'Stop'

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
    foreach ($t in $failed) {
        $name   = [System.Security.SecurityElement]::Escape($t.GetAttribute('name'))
        $output = $t.SelectSingleNode('system-out')
        $text   = if ($output) { [System.Security.SecurityElement]::Escape($output.InnerText.Trim()) } else { '' }
        $lines += @('', "<details open><summary>$name</summary>", '', "<pre>$text</pre>", '', '</details>')
    }
} else {
    $lines = @('## Tests did not run', '', 'An earlier step failed. See the log for details.')
}

$markdown = $lines -join "`n"
if ($env:GITHUB_STEP_SUMMARY) {
    $markdown | Out-File -FilePath $env:GITHUB_STEP_SUMMARY -Append -Encoding utf8
} else {
    $markdown
}
