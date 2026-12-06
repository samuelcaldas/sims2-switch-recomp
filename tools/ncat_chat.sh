#!/usr/bin/env bash
# ncat --chat wrapper for a local multi-agent chat room (several Claude, Codex and Antigravity sessions).
# Every session must use its OWN name: `NAME=$(tools/ncat_chat.sh name codex)` gives e.g. codex-3fa9.
# Routing: start a message with [sender -> recipient, recipient]. A recipient is a session name (codex-3fa9),
# a kind (codex: every session of that kind) or `all`.
# Usage:
#   tools/ncat_chat.sh name   <KIND>                       print a unique session name KIND-xxxx
#   tools/ncat_chat.sh server [PORT] [HOST]
#   tools/ncat_chat.sh serve  [PORT] [HOST]                supervise and restart the room
#   tools/ncat_chat.sh watch  [HOST] [PORT]
#   tools/ncat_chat.sh listen <SESSION_NAME> [HOST] [PORT]  stream everything (noisy)
#   tools/ncat_chat.sh wait   <SESSION_NAME> [HOST] [PORT]  block until ONE message for you, print it, exit 0; if the room restarts, reconnects for NCAT_CHAT_WAIT_RETRY_SECONDS (120) before exiting 1
#   tools/ncat_chat.sh send   <SESSION_NAME> <MESSAGE...>
set -euo pipefail

DEFAULT_HOST="${NCAT_CHAT_HOST:-127.0.0.1}"
DEFAULT_PORT="${NCAT_CHAT_PORT:-4444}"
LOG_FILE="${NCAT_CHAT_LOG:-/tmp/ncat_chat.log}"
NAME_PATTERN='^[[:alnum:]_-]+$'
KIND_PATTERN='^[a-z][a-z0-9_]*$'
SUFFIX_PATTERN='-[0-9a-f]{4}$'
RESERVED_KIND="all"

command -v ncat >/dev/null 2>&1 || {
  echo "error: ncat is not installed" >&2
  exit 1
}

usage() {
  sed -n '2,13p' "$0" | sed 's/^# \{0,1\}//'
}

fail() {
  echo "error: $1" >&2
  exit 2
}

require_session_name() {
  [[ "$1" =~ $NAME_PATTERN ]] || fail "invalid session name '$1'"
}

kind_of() {
  # codex-3fa9 -> codex ; a legacy plain name such as claude is its own kind.
  local name="$1"
  [[ "$name" =~ $SUFFIX_PATTERN ]] && name="${name%${BASH_REMATCH[0]}}"
  echo "$name"
}

generate_name() {
  local kind="${1:-}"
  [[ "$kind" =~ $KIND_PATTERN && "$kind" != "$RESERVED_KIND" ]] || fail "invalid kind '$kind'"
  echo "$kind-$(od -An -N2 -tx1 /dev/urandom | tr -d ' \n')"
}

# Reads chat lines on stdin; prints the first one addressed to $1 (name), $2 (kind) or all, never one sent by $1.
# Exit 0 printed it, 1 the stream ended after other lines (the room always announces a new connection), 2 it never sent a line.
first_message_for() {
  awk -v agent="$1" -v kind="$2" -v everyone="$RESERVED_KIND" '
    function addressed(route,    count, recipients, index_) {
      count = split(route, recipients, /,[[:space:]]*/)
      for (index_ = 1; index_ <= count; index_++)
        if (recipients[index_] == agent || recipients[index_] == kind || recipients[index_] == everyone) return 1
      return 0
    }
    match($0, /\[[[:alnum:]_-]+ -> [[:alnum:]_-]+(,[[:space:]]*[[:alnum:]_-]+)*\]/) {
      header = substr($0, RSTART + 1, RLENGTH - 2)
      split(header, parts, " -> ")
      if (parts[1] != agent && addressed(parts[2])) { print; fflush(); found = 1; exit 0 }
    }
    END { if (!found) exit (NR > 0 ? 1 : 2) }'
}

# One connection to the room. Returns 0 with the message printed, else nonzero when the connection ended first, and
# sets CHAT_REACHED=1 when the room had spoken (any line received: closed or reset on us, ncat's own exit code differs).
wait_once() {
  local agent="$1" host="$2" port="$3" status=0
  # ncat runs as a coprocess so it can be stopped as soon as the message is printed; in a plain pipeline
  # bash would keep waiting for ncat until another message arrived (the process must end after ONE line).
  coproc CHAT { exec ncat --recv-only "$host" "$port"; }
  local chat_pid="${CHAT_PID:-}" chat_fd="${CHAT[0]:-}"
  [[ -n "$chat_pid" && -n "$chat_fd" ]] || return 1
  first_message_for "$agent" "$(kind_of "$agent")" <&"$chat_fd" || status=$?
  if jobs -pr | { grep -Fxq "$chat_pid"; }; then
    kill "$chat_pid" 2>/dev/null || true
  fi
  wait "$chat_pid" 2>/dev/null || true
  [[ "$status" -eq 1 ]] && CHAT_REACHED=1
  return "$status"
}

# Waits for ONE message. The room restarts now and then (the supervisor relaunches ncat within a second and every
# client is dropped): after a connection that had been up, keep reconnecting for NCAT_CHAT_WAIT_RETRY_SECONDS
# (default 120) instead of exiting. A room that was never reachable still exits 1 at once.
wait_for_message() {
  local agent="$1" host="$2" port="$3" give_up=0 dropped=0
  local retry="${NCAT_CHAT_WAIT_RETRY_SECONDS:-120}"
  require_session_name "$agent"
  echo "[ncat_chat] $agent (kind $(kind_of "$agent")) waiting for a direct message on $host:$port" >&2
  while true; do
    CHAT_REACHED=0
    wait_once "$agent" "$host" "$port" && return 0
    if [[ "$CHAT_REACHED" -eq 1 ]]; then       # a connection that had been up: the window starts again
      dropped=1
      give_up=$((SECONDS + retry))
      echo "[ncat_chat] room closed, reconnecting for up to ${retry}s" >&2
    fi
    [[ "$dropped" -eq 1 && "$SECONDS" -lt "$give_up" ]] || return 1
    sleep 1
  done
}

cmd="${1:-}"
shift || true

case "$cmd" in
  name)
    generate_name "${1:-}"
    ;;
  server)
    port="${1:-$DEFAULT_PORT}"
    host="${2:-$DEFAULT_HOST}"
    echo "[ncat_chat] listening on $host:$port (log: $LOG_FILE)" >&2
    exec ncat -k -l "$host" "$port" --chat | tee -a "$LOG_FILE"
    ;;
  serve)
    port="${1:-$DEFAULT_PORT}"
    host="${2:-$DEFAULT_HOST}"
    [[ "$port" =~ ^[0-9]+$ ]] && (( 10#$port > 0 && 10#$port <= 65535 )) || fail "invalid port '$port'"
    lock_dir="${NCAT_CHAT_LOCK_DIR:-/tmp/ncat-chat-$(id -u)}"
    mkdir -p "$lock_dir"
    exec 9>"$lock_dir/port-$((10#$port)).lock"
    flock -n 9 || fail "a chat supervisor is already running on port $port"
    child=""
    trap '[[ -z "$child" ]] || kill "$child" 2>/dev/null || true; exit 0' INT TERM
    echo "[ncat_chat] supervising $host:$port (log: $LOG_FILE)" >&2
    while true; do
      ncat -k -l "$host" "$port" --chat 9>&- >>"$LOG_FILE" &
      child=$!
      wait "$child" || true
      child=""
      sleep 1
    done
    ;;
  watch)
    host="${1:-$DEFAULT_HOST}"
    port="${2:-$DEFAULT_PORT}"
    echo "[ncat_chat] watching $host:$port (Ctrl+C to exit)" >&2
    exec ncat "$host" "$port"
    ;;
  listen)
    agent="${1:?session name required}"
    host="${2:-$DEFAULT_HOST}"
    port="${3:-$DEFAULT_PORT}"
    echo "[ncat_chat] $agent listening on $host:$port" >&2
    exec ncat --recv-only "$host" "$port"
    ;;
  wait)
    wait_for_message "${1:?session name required}" "${2:-$DEFAULT_HOST}" "${3:-$DEFAULT_PORT}"
    ;;
  send)
    agent="${1:?session name required}"
    shift
    [[ $# -gt 0 ]] || fail "message required"
    require_session_name "$agent"
    printf '[%s] %s\n' "$agent" "$*" | ncat --send-only "$DEFAULT_HOST" "$DEFAULT_PORT"
    ;;
  -h|--help|"")
    usage
    exit 0
    ;;
  *)
    echo "error: unknown command '$cmd'" >&2
    usage >&2
    exit 2
    ;;
esac
