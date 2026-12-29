# Snapshot named code entries from the supplied Dune CD IDA database.
$ErrorActionPreference = 'Stop'
$symbols = foreach ($begin in 0..15) {
    $lo = 0x10000+$begin*4096
    $hi = $lo+4096
    $python = @"
import idautils, ida_nalt, idc, ida_funcs
assert ida_nalt.retrieve_input_file_sha256().hex() == '5f30aeb84d67cf2e053a83c09c2890f010f2e25ee877ebec58ea15c5b30cfff9'
for ea,name in idautils.Names():
    if $lo <= ea < min($hi,0x1f4b0) and not name.startswith(('sub_','loc_','locret_','off_','unk_','word_','byte_','dword_','asc_','stru_','algn_','j_sub_')):
        func=ida_funcs.get_func(ea)
        kind='function' if func and func.start_ea==ea else 'label'
        print('%05X\t%s\t%s' % (ea,kind,name))
print('end')
"@
    $argsBody = @{jsonrpc='2.0';id=$lo;method='tools/call'
                  params=@{name='py_eval';arguments=@{code=$python}}} | ConvertTo-Json -Depth 6
    $reply = Invoke-RestMethod -Method Post -Uri 'http://127.0.0.1:13338/mcp' -ContentType 'application/json' -Body $argsBody
    $result = $reply.result.structuredContent
    if ($result.stderr -or $result.stdout -notmatch '(?m)^end\s*$') { throw "IDA export failed near $lo. $($result.stderr)" }
    $result.stdout -split '\r?\n' | Where-Object { $_ -match '^[0-9A-F]{5}\s' }
}
if ($symbols.Count -lt 500) { throw 'Incomplete Dune symbol table' }
@("address`tkind`tname") + $symbols | Set-Content -Encoding utf8 (Join-Path $PSScriptRoot '../docs/symbols.tsv')
Write-Output "$($symbols.Count) names exported"

