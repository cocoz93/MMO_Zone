#requires -Version 7
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$TestRoot,
    [string]$BuildDir='build-rollout',
    [string]$MySQLHome='C:\Program Files\MySQL\MySQL Server 8.0',
    [ValidateRange(2,1024)][int]$Users=12,
    [switch]$UseExistingBuilds,
    [string[]]$Cases=@('switch','web','relay','emergency','controloutage','fleetoutage','boundary','room','clear','field','respawn','trade','load')
)
$ErrorActionPreference='Stop'
$repo=(Resolve-Path "$PSScriptRoot\..\..").Path
$dd=(Resolve-Path -LiteralPath $TestRoot).Path
$cli=Join-Path $MySQLHome 'bin\mysql.exe'
$local=Join-Path $dd 'local.ini'
if($dd.StartsWith($repo,[StringComparison]::OrdinalIgnoreCase)){throw '시험 환경을 저장소 밖에 두세요.'}
$prior=@{}
foreach($name in 'Path','MYSQL_HOST','MYSQL_TCP_PORT','MYSQL_PWD','MMO_ROLLING','ROLL_TEST_DIR','ROLL_USERS','NODE_PATH','ROLL_GRACE_MS','ROLL_CLEAR','ROLL_RESPAWN','BREAK_RELAY'){
    $prior[$name]=[Environment]::GetEnvironmentVariable($name)
}
Push-Location $repo
try{
    $env:MMO_ROLLING=$null
    $env:Path="$MySQLHome\lib;$MySQLHome\bin;$env:Path"
    $check=& $cli "--defaults-file=$local" -N -B gamedb_test -e "SELECT @@port,@@datadir,COUNT(*) FROM information_schema.schemata WHERE schema_name IN ('gamedb_test','accountdb_test')"
    if($LASTEXITCODE){throw '시험 DB 조회 실패'}
    $port,$data,$count=($check -split "\t")
    $rootPrefix=[IO.Path]::TrimEndingDirectorySeparator($dd)+'\'
    if($count -ne 2 -or [int]$port -le 1024 -or $port -eq '3306' -or
       !(Resolve-Path -LiteralPath $data).Path.StartsWith($rootPrefix,[StringComparison]::OrdinalIgnoreCase)){
        throw '전용 시험 DB의 데이터 폴더와 포트, 스키마를 확인하세요.'
    }
    $env:MYSQL_PWD=((Get-Content -LiteralPath $local | Where-Object {$_ -cmatch '^password='}) -split '=',2)[1]
    if(!$env:MYSQL_PWD){throw 'local.ini의 시험용 접속 정보가 없습니다.'}
    $env:MYSQL_HOST='127.0.0.1'
    $env:MYSQL_TCP_PORT=$port
    $env:ROLL_TEST_DIR=$dd
    $env:ROLL_USERS=$Users
    $env:NODE_PATH=Join-Path $PSScriptRoot 'node_modules'
    if(!(Test-Path "$env:NODE_PATH\mysql2")){throw 'Tools/Rollout에서 npm ci를 먼저 실행하세요.'}
    $bin=Join-Path $dd 'bin'
    $null=New-Item -ItemType Directory -Force -Path $bin
    if(!$UseExistingBuilds){
        foreach($version in 1,2){
            cmake -S . -B $BuildDir -G 'Visual Studio 17 2022' -A x64 "-DMMO_ZONE_BUILD=$version" "-DBOTTEST_RUNBIN:PATH=$bin"
            if($LASTEXITCODE){throw 'CMake 구성 실패'}
            $target=if($version -eq 1){'rolling_check'}else{'MMOServer'}
            cmake --build $BuildDir --config Release --target $target -- /m:2 /v:q
            if($LASTEXITCODE){throw "빌드 실패 $version"}
            Copy-Item Run/bin/MMOServer.exe -Destination "$dd\version$version.exe" -Force
        }
        Get-ChildItem -File Run/bin | Where-Object { $_.Extension -in '.exe','.csv','.ini','.dll' -and $_.Name -notlike '*.local.ini' } | Copy-Item -Destination $bin -Force
        Copy-Item "$MySQLHome\lib\libmysql.dll" -Destination $bin -Force
        Get-ChildItem -LiteralPath $bin -Filter '*ServerConfig*.ini' | ForEach-Object {
            $s=[Text.Encoding]::Latin1.GetString([IO.File]::ReadAllBytes($_.FullName))
            $s=$s.Replace('Port=3306',"Port=$port").Replace('PasswordFile=DbPassword.local.ini',"PasswordFile=$local")
            [IO.File]::WriteAllBytes($_.FullName,[Text.Encoding]::Latin1.GetBytes($s))
        }
    }
    $resilience=@('holdfriend','holdread','holderase','holdroster','holdaccount','crashstage','crashdone','reauth','admit','parallelclaim','lockpause','lockauto')
    $review=@('lostenter','losttarget','earlyinput','noack','dropfailed','dropcommit','emergencysave')
    $injections=@('loadcommit','loadrollback','loadarrival','dropfailed','dropcommit','emergencysave','commitmove','commitlogout','saveerror','savelost','savedelay')
    if(!$UseExistingBuilds -and ($Cases | Where-Object {$_ -in $injections})){
        cmake -S . -B $BuildDir '-DMMO_ZONE_BUILD=1'
        if($LASTEXITCODE){throw '시험용 구성 실패'}
        cmake --build $BuildDir --config Release --target rollout_fault_server -- /m:2 /v:q
        if($LASTEXITCODE){throw '시험용 빌드 실패'}
        Copy-Item "$BuildDir\fault\rollout_fault_server.exe" -Destination "$dd\fault.exe" -Force
    }
    if(!$UseExistingBuilds -and 'forward' -in $Cases){
        cmake -S . -B $BuildDir '-DMMO_ZONE_BUILD=3'
        if($LASTEXITCODE){throw '세 번째 시험 버전 구성 실패'}
        cmake --build $BuildDir --config Release --target rollout_patch_server -- /m:2 /v:q
        if($LASTEXITCODE){throw '시험용 패치 빌드 실패'}
        Copy-Item "$BuildDir\patch\rollout_patch_server.exe" -Destination "$dd\version3.exe" -Force
    }
    if(!$UseExistingBuilds){
        cmake -S . -B $BuildDir '-DMMO_ZONE_BUILD=2'
        if($LASTEXITCODE){throw '일반 서버 구성 복귀 실패'}
    }
    $tamper=@('money','stock','enhance','reward')
    $handoffs=@('beforeclaim','afterclaim','expired','retryarrival','lostcomplete','lostnotice')
    $failed=@()
    foreach($case in $Cases){
        if($case -notin $resilience -and $case -notin $review -and $case -notin $injections -and $case -notin $tamper -and $case -notin $handoffs -and $case -notin 'balance','lastclear','latehit','pausedroom','mailbox','webroom','webquit','webfreeze','webcomplete','webreload','duration','durationcheck','switch','web','relay','emergency','controloutage','fleetoutage','boundary','room','clear','field','respawn','trade','load','adaptive','fleet','expand','webnext','control','fixed','paced','pressure','repeat','forward','partycap','burst','reservelock','reservestall','fleetlock','settle','prespawn','shortlock','maillock','timers','timerstay','castmove'){throw '시험 이름 확인 필요'}
        $test=$case
        $env:BREAK_RELAY=$null
        $env:ROLL_GRACE_MS=$null
        $env:ROLL_CLEAR=$null
        $env:ROLL_RESPAWN=$null
        if($case -in 'timerstay','castmove'){$test='timers'}
        if($case -eq 'webnext'){$test='webroom'}
        if($case -in 'expand','forward','partycap','settle','prespawn'){$test='fleet'}
        if($case -in 'control','fixed','paced','pressure'){$test='combat'}
        if($case -eq 'adaptive'){$test='load'}
        if($case -eq 'durationcheck'){$test='duration'; $env:ROLL_GRACE_MS='17500'}
        if($case -eq 'respawn'){$env:ROLL_RESPAWN='1'}
        if($case -eq 'webroom'){$env:ROLL_GRACE_MS='11500'}
        if($case -in 'webquit','webfreeze','webcomplete','webreload'){$test='web'}
        if($case -eq 'relay'){$test='web'; $env:BREAK_RELAY='1'}
        if($case -in 'pausedroom','lastclear','latehit'){$test='room'; $env:ROLL_GRACE_MS='7600'}
        if($case -in 'room','field'){$env:ROLL_GRACE_MS='7600'}
        if($case -eq 'fleetoutage'){$test='controloutage'}
        if($case -eq 'emergency'){$env:ROLL_GRACE_MS='2000'}
        if($case -eq 'clear'){$env:ROLL_CLEAR='1'; $test='room'; $env:ROLL_GRACE_MS='55000'}
        if($case -in $injections){$test='save'}
        if($case -in $tamper){$test='tamper'}
        if($case -in 'loadcommit','loadrollback','loadarrival'){$test='loadcommit'}
        if($case -in 'reservelock','reservestall','fleetlock','shortlock','maillock'){$test='ledgerlock'}
        if($case -in $handoffs){$test='handoff'}
        if($case -in $review){$test='review'}
        if($case -in $resilience){$test='resilience'}
        if($case -eq 'noack'){$env:ROLL_GRACE_MS='5200'}
        node "Tests/Rollout/$test.cjs" $case 2>&1 | Tee-Object -FilePath "$dd\$case.log"
        if($LASTEXITCODE){$failed+=$case}
    }
    if($failed.Count){throw "시험 실패 $failed"}
}finally{
    foreach($name in $prior.Keys){[Environment]::SetEnvironmentVariable($name,$prior[$name])}
    Pop-Location
}
