#!/bin/sh
# usage: tests/run.sh <dir containing gdr/ headers> <official calculator.js>
# Every section runs twice, optimised and under ASan+UBSan, four processes at a time.
set -e; cd "$(dirname "$0")/.."; O=${OUT:-build-tests}; mkdir -p $O
g++ -w -std=c++23 -O2 -I "$1" tests/test_core.cpp core/*.cpp -o $O/test & a=$!
g++ -w -std=c++23 -O2 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -I "$1" tests/test_core.cpp core/*.cpp -o $O/test_asan & b=$!
g++ -std=c++20 -O2 tests/nandl_cli.cpp core/nandl.cpp -o $O/nandl & c=$!
g++ -w -fno-access-control -std=c++23 -O2 -I tests/fake tests/test_recorder.cpp core/*.cpp -o $O/rec & d=$!
wait $a; wait $b; wait $c; wait $d
g++ -w -fno-access-control -std=c++23 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -I tests/fake tests/test_recorder.cpp core/*.cpp -o $O/rec_asan
$O/rec; $O/rec_asan > $O/rec_asan.log 2>&1 || { tail -20 $O/rec_asan.log; exit 1; }
node tests/compare_official.mjs "$2" $O/nandl
for s in brute modes incremental numbers physics tight special fine macros panel files gameplay paths triggers follow rules relations ends again portals measured tapes repairs; do for v in test test_asan; do echo "$v $s"; done; done |
  xargs -P 4 -L 1 sh -c "$O/\$0 \$1 > $O/\$0.\$1.log 2>&1 || echo \"FAILED \$0 \$1\" >> $O/failed" 
for s in numbers physics brute tight modes special incremental files fine macros panel gameplay paths triggers follow rules relations ends again portals measured tapes repairs; do cat $O/test.$s.log; done
grep -h "took" $O/test_asan.*.log | sed 's/^/  sanitized/'
if [ -f $O/failed ]; then cat $O/failed; rm $O/failed; exit 1; fi; echo "all sections pass, sanitizers clean"
