#!/bin/sh
[ -n "$BASH_VERSION" ] || exec bash "$0" "$@"
set -euo pipefail
cd "$(dirname "$0")"
root=$PWD
tmp=$(mktemp -d)
pid=''
cleanup(){
    if [[ -n $pid ]]; then
        kill -TERM "$pid" 2>/dev/null || :
        sleep .3
        kill -KILL "$pid" 2>/dev/null || :
        wait "$pid" 2>/dev/null || :
    fi
    rm -f "$tmp/start.log" "$tmp/chat.log" "$tmp/README.md"
    rmdir "$tmp"
}
trap cleanup EXIT
trap 'exit 1' INT TERM
trap 'echo "FAIL line $LINENO" >&2' ERR
make -B all
cp README.md "$tmp/"
cd "$tmp"
"$root/mq_demo"
echo "PASS queue"
start(){
    port=$((20000+RANDOM))
    (trap - INT; exec "$root/$1" "$port") >start.log 2>&1 &
    pid=$!
    for ((i=0;i<60;i++)); do
        if grep -q 'workers=' start.log && kill -0 "$pid"; then return 0; fi
        sleep .05
    done
    cat start.log >&2
    return 1
}
expect(){
    local line
    IFS= read -r -t 4 -u "$1" line || { echo "Timeout: $2" >&2; return 1; }
    [[ $line == *"$2"* ]] || { echo "Expected $2, got $line" >&2; return 1; }
}
set -m
start prefork_server
kids=$(cat "/proc/$pid/task/$pid/children")
set -- $kids
[[ $# == 3 ]]
timeout 12 "$root/pool_demo" "$port"
kill -INT "$pid"
for ((i=0;i<50;i++)); do
    kill -0 "$pid" 2>/dev/null || break
    sleep .1
done
if kill -0 "$pid" 2>/dev/null; then echo 'FAIL SIGINT'; exit 1; fi
wait "$pid"
pid=''
for k in $kids; do [[ ! -d /proc/$k ]]; done
echo "PASS prefork + pool + SIGINT"
start server
exec 3<>/dev/tcp/127.0.0.1/$port
echo Alice >&3
expect 3 'commands: /who /msg'
echo /who >&3
expect 3 'online: Alice'
echo /stats >&3
expect 3 'online=1'
exec 4<>/dev/tcp/127.0.0.1/$port
echo Bob >&4
expect 4 'commands:'
expect 3 'Bob joined'
exec 5<>/dev/tcp/127.0.0.1/$port
echo Eve >&5
expect 5 'commands:'
expect 3 'Eve joined'
expect 4 'Eve joined'
printf '/msg Bo' >&3
sleep .1
printf 'b private-test\n/msg Missing nope\n' >&3
expect 4 'DM-FROM Alice private-test'
expect 3 'DM-OK Bob private-test'
expect 3 'DM-ERROR'
echo /ping >&5
expect 5 '/pong'
grep -q 'Alice joined' chat.log
if grep -q private-test chat.log; then echo 'FAIL log'; exit 1; fi
echo "PASS private routing + observer isolation + log exclusion"
echo /quit >&4
expect 4 bye
# Bob closes his TCP endpoint after the goodbye, allowing server recv to return EOF.
exec 4>&-
expect 3 'Bob left'
expect 5 'Bob left'
echo /stats >&3
expect 3 'online=2 '
exec 3>&- 5>&-
echo "PASS chat handshake + who + stats + ping + quit"
echo "ALL TESTS PASSED"
