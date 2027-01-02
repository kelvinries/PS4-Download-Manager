#!/bin/bash
# Runs the tests already compiled (make test's binaries, ps4dm_host, view_host) three at a time, each alone in its own
# network namespace (they use the same ports). Temporary files go to the disk: /tmp is small. Logs in build/tlog.
#   bash tools/testa-tudo.sh [name...]      (no name: all)
cd "$(dirname "$0")/.." || exit 1
H=build/host; L=build/tlog; mkdir -p $L build/tmp; export TMPDIR=$PWD/build/tmp
ALL="arc espaco dl_local1 dl_local2 dl_local3 dl_lstat1 dl_lstat2 dl_lstat3 view features zip upload torbox_web auth theme dl_passive dl_daemon torbox auto parse resolve fs update usage settings pkgdel gcm x509 i18n"
one() {
    case $1 in
        dl_local?|dl_lstat?) P=${1: -1}; C="PS4DM_TEST_PART=$P/3 $H/test_${1%?}" ;;
        view) C="sh tests/view_e2e.sh $H/ps4dm_host $H/view_host" ;;
        arc|features|zip|upload|torbox_web|auth|theme|espaco) C="sh tests/$1_e2e.sh $H/ps4dm_host" ;;
        i18n) C="python3 tools/check_i18n.py" ;;
        x509) C="make -s test-x509" ;;
        *) C="$H/test_$1" ;;
    esac
    S=$(date +%s); unshare -rn sh -c "ip link set lo up; $C" > build/tlog/$1.log 2>&1; R=$?
    F=$(grep -cE '^ *(FAIL|not ok)|FAILED' build/tlog/$1.log)
    echo "$([ $R = 0 ] && [ "$F" = 0 ] && echo ok || echo PROBLEM) $1 exit=$R fail-lines=$F $(($(date +%s) - S))s | $(grep -E 'checks|passed|failure' build/tlog/$1.log | tail -1 | cut -c1-90)"
}
export -f one; export H
printf '%s\n' ${@:-$ALL} | xargs -P 3 -I{} bash -c 'one {}'
