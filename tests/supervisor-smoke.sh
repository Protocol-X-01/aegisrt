#!/bin/sh
# Run on a disposable QNX guest: sh supervisor-smoke.sh /path/to/supervisor
# The only worker prints its PID to a private file and then sleeps.
set -eu
umask 077
test "$#" -eq 1 && test -x "$1" || { echo "Usage: sh supervisor-smoke.sh /path/to/supervisor" >&2; exit 2; }
base="${SMOKE_TMPDIR:-/data}/supervisor-smoke-$$"
mkdir "$base"
sup=
first=
second=
cleanup() {
    if test -n "$sup"; then
        kill -TERM "$sup" 2>/dev/null || :
        wait "$sup" 2>/dev/null || :
    fi
    if test -f "$base/starts"; then
        while IFS= read -r worker_pid; do
            case "$worker_pid" in ''|*[!0-9]*) continue;; esac
            kill -TERM "$worker_pid" 2>/dev/null || :
        done < "$base/starts"
    fi
    rm -f "$base/worker" "$base/starts" "$base/log"
    rmdir "$base"
}
trap cleanup 0
trap 'exit 1' HUP INT TERM
cat > "$base/worker" <<'WORKER'
#!/bin/sh
echo "$$" >> "$SMOKE_STARTS"
exec sleep 300
WORKER
chmod 700 "$base/worker"
SMOKE_STARTS="$base/starts"; export SMOKE_STARTS
"$1" "$base/worker" > "$base/log" 2>&1 &
sup=$!
await_pid() {
    n=0
    while test "$n" -lt 12; do
        if test -s "$base/starts"; then
            v=$(sed -n "${1}p" "$base/starts")
            case "$v" in ''|*[!0-9]*) ;; *) printf '%s\n' "$v"; return 0;; esac
        fi
        sleep 1; n=$((n+1))
    done
    return 1
}
first=$(await_pid 1) || { echo "FAIL first worker never started"; exit 1; }
kill -0 "$sup"
kill -0 "$first"
kill -KILL "$first"
second=$(await_pid 2) || { echo "FAIL second worker never started"; exit 1; }
test "$first" != "$second"
kill -0 "$sup"
kill -0 "$second"
if kill -0 "$first" 2>/dev/null; then echo "FAIL first worker still present"; exit 1; fi
echo "Supervisor PID $sup survived; worker PID $first was replaced by worker PID $second."
echo "PASS disposable worker recovery"
